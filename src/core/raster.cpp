#include "core/raster.h"

#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <emmintrin.h>
#include <map>
#include <thread>
#include <vector>

#include "core/tiles.h"

namespace rnd {

namespace {

struct P8 { uint8_t c[4]; };
struct P16 { uint16_t c[4]; };
struct PF { float c[4]; };

// Load: the 4 channels as floats in the pixel's own units. Store: from 0..1 floats, rounded (+0.5) and clamped.
template <class P> struct Traits;
template <> struct Traits<P8> {
    static constexpr float kMax = 255.f;
    static __m128 Load(const P8* p)
    {
        __m128i z = _mm_setzero_si128();
        __m128i v = _mm_cvtsi32_si128(*(const int*)p);
        return _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(v, z), z));
    }
    static void Store(P8& p, __m128 v)
    {
        v = _mm_add_ps(_mm_mul_ps(v, _mm_set1_ps(kMax)), _mm_set1_ps(0.5f));
        v = _mm_min_ps(_mm_max_ps(v, _mm_setzero_ps()), _mm_set1_ps(kMax));
        __m128i i = _mm_cvttps_epi32(v);
        i = _mm_packs_epi32(i, i);
        i = _mm_packus_epi16(i, i);
        *(int*)&p = _mm_cvtsi128_si32(i);
    }
};
template <> struct Traits<P16> {
    static constexpr float kMax = 32768.f;
    static __m128 Load(const P16* p)
    {
        __m128i v = _mm_loadl_epi64((const __m128i*)p);
        return _mm_cvtepi32_ps(_mm_unpacklo_epi16(v, _mm_setzero_si128()));
    }
    static void Store(P16& p, __m128 v)
    {
        v = _mm_add_ps(_mm_mul_ps(v, _mm_set1_ps(kMax)), _mm_set1_ps(0.5f));
        v = _mm_min_ps(_mm_max_ps(v, _mm_setzero_ps()), _mm_set1_ps(kMax));
        alignas(16) int32_t o[4];
        _mm_store_si128((__m128i*)o, _mm_cvttps_epi32(v));
        for (int k = 0; k < 4; k++) p.c[k] = (uint16_t)o[k];
    }
};
template <> struct Traits<PF> {
    static constexpr float kMax = 1.f;
    static __m128 Load(const PF* p) { return _mm_loadu_ps(p->c); }
    static void Store(PF& p, __m128 v) { _mm_storeu_ps(p.c, v); }
};

// One copy's contribution to one pixel.
struct alignas(16) Frag {
    __m128 c;   // premultiplied colour x opacity, 0..1 (lane 0 = alpha)
    float iz;   // 1 / camera z at this pixel (larger = nearer)
    int rank;   // the copy's far-to-near rank: equal depths put the higher rank on top
};

constexpr int kTile = 16;
constexpr int kTilePx = kTile * kTile;
// Fragment k of a pixel is kFragStride fragments after fragment k - 1: not kTilePx (8 KB, a power of two), whose
// fragments of one pixel all fell in the same cache sets and evicted one another. With tens of semi-transparent
// copies on a pixel (2000 copies of random opacity) a frame took 1.7 s (12/07, tests/ae/run_dx2_vs_v1_perf.ps1).
constexpr int kFragStride = kTilePx + 2;

// Per-thread working memory for one tile: kMaxFrags fragments per pixel, fragment k of pixel p at
// frags[k * kFragStride + p] (most pixels hold few fragments: their first ones stay together in the cache).
struct TileScratch {
    std::unique_ptr<Frag[]> frags{new Frag[(size_t)kFragStride * kMaxFrags]};  // not initialised (written before read)
    int count[kTilePx];
    // the nearest fully opaque fragment so far (1 / z, 0: none; and its rank): anything behind it is hidden, and so is
    // anything at the same 1 / z with a lower rank (copies on one plane: DupliX 2's grid; without the rank none was
    // dropped and every copy's fragment was kept: 289 copies took 1.7 s instead of 37 ms, 12/08, Duplix2 test.aep)
    float opaqueIz[kTilePx];
    int opaqueRank[kTilePx];
    __m128 back[kTilePx];     // fragments evicted past kMaxFrags, composited under one another
    float backNear[kTilePx];  // the nearest 1 / z in back (0: empty): anything farther also goes under it
    // the occluders at this tile's pixels: 1 / z (0: none there) and premultiplied colour x Opacity (0..1, lane 0 =
    // alpha), occluder k at [k * kTilePx + p]
    float occIz[kMaxOccluders * kTilePx];
    __m128 occP[kMaxOccluders * kTilePx];
};

struct Occluders {
    const RasterOccluder* o = nullptr;
    int n = 0;
};

// an occluder's premultiplied colour (0..1, lane 0 = alpha) at texture px (tx, ty): bilinear, outside its texture
// transparent
template <class P>
__m128 OccSample(const RasterOccluder& o, double tx, double ty)
{
    const double bx = tx - 0.5, by = ty - 0.5;
    if (!(bx > -1 && by > -1 && bx < o.width && by < o.height)) return _mm_setzero_ps();
    const int ix = (int)(bx + 1.0) - 1, iy = (int)(by + 1.0) - 1;
    const float fx = (float)(bx - ix), fy = (float)(by - iy);
    const float ws[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
    const float inv = 1.f / Traits<P>::kMax;
    __m128 s = _mm_setzero_ps();
    for (int q = 0; q < 2; q++)
        for (int i2 = 0; i2 < 2; i2++) {
            const int qx = ix + i2, qy = iy + q;
            if (qx < 0 || qy < 0 || qx >= o.width || qy >= o.height) continue;
            const P* pp = (const P*)((const char*)o.data + (size_t)qy * o.rowBytes) + qx;
            const __m128 v = Traits<P>::Load(pp);
            const float a = _mm_cvtss_f32(v) * inv;  // straight -> premultiplied, 0..1
            const __m128 pm = _mm_mul_ps(v, _mm_set_ps(a * inv, a * inv, a * inv, inv));
            s = _mm_add_ps(s, _mm_mul_ps(pm, _mm_set1_ps(ws[q * 2 + i2])));
        }
    return _mm_min_ps(_mm_max_ps(s, _mm_setzero_ps()), _mm_set1_ps(1.f));
}

// the occluders' 1 / z and premultiplied colour at the tile's pixels
template <class P>
void OccludersAtTile(const Occluders& oc, int px0, int py0, int pw, int ph, double dsX, double dsY, const RasterImage& dst,
                     TileScratch& sc)
{
    for (int k = 0; k < oc.n; k++) {
        const RasterOccluder& o = oc.o[k];
        const double* H = o.screenToLayer;
        const double* L = o.layerToTex;
        for (int yy = 0; yy < ph; yy++)
            for (int xx = 0; xx < pw; xx++) {
                const int p = yy * kTile + xx;
                const double sx = (px0 + xx + dst.originX + 0.5) / dsX + dst.screenShiftX;
                const double sy = (py0 + yy + dst.originY + 0.5) / dsY + dst.screenShiftY;
                const double a = sx * H[0] + sy * H[3] + H[6], b = sx * H[1] + sy * H[4] + H[7], w = sx * H[2] + sy * H[5] + H[8];
                float iz = 0.f;
                __m128 pc = _mm_setzero_ps();
                if (w > 0) {
                    const double u = a / w, v = b / w;
                    const double ta = u * L[0] + v * L[3] + L[6], tb = u * L[1] + v * L[4] + L[7], tw = u * L[2] + v * L[5] + L[8];
                    if (tw != 0) {
                        pc = _mm_mul_ps(OccSample<P>(o, ta / tw, tb / tw), _mm_set1_ps((float)o.opacity));
                        if (_mm_cvtss_f32(pc) > 0.f) iz = (float)w;
                    }
                }
                sc.occIz[k * kTilePx + p] = iz;
                sc.occP[k * kTilePx + p] = pc;
            }
    }
}

std::atomic<bool> g_testFailWorkerScratch{false};

// Scratch blocks reused across calls (each about 0.5 MB: 256 px x 64 fragments x 32 bytes): taken by a worker for
// one call, then returned. At most kScratchKeep are kept (about two per hardware thread).
std::mutex g_scratchMutex;
std::vector<std::unique_ptr<TileScratch>> g_scratchFree;
const size_t kScratchKeep = std::max<size_t>(8, 2 * (size_t)std::thread::hardware_concurrency());
std::unique_ptr<TileScratch> TakeScratch()
{
    {
        std::lock_guard<std::mutex> lk(g_scratchMutex);
        if (!g_scratchFree.empty()) {
            auto s = std::move(g_scratchFree.back());
            g_scratchFree.pop_back();
            return s;
        }
    }
    return std::unique_ptr<TileScratch>(new TileScratch);
}
void ReturnScratch(std::unique_ptr<TileScratch> s)
{
    std::lock_guard<std::mutex> lk(g_scratchMutex);
    if (g_scratchFree.size() < kScratchKeep) g_scratchFree.push_back(std::move(s));
}

inline __m128 Over(__m128 front, __m128 behind)
{
    return _mm_add_ps(front, _mm_mul_ps(behind, _mm_sub_ps(_mm_set1_ps(1.f), _mm_shuffle_ps(front, front, 0))));
}

// Draws one tile. Copies come nearest first; per pixel the fragments are kept (at most kMaxFrags), those behind
// an opaque fragment dropped, then composited far to near by the depth AT THAT PIXEL (copies seen at an angle
// overlap in an order no per-copy depth gives; the user's orbiting camera, 11/24), equal depths by rank.
template <class P>
void DrawTile(const RasterImage& src, const PreparedCopies& pc, int tile, double dsX, double dsY,
              const RasterImage& dst, TileScratch& sc, const Occluders& oc)
{
    const TileLists& tl = pc.tiles;
    const int tx = tile % tl.tilesX, ty = tile / tl.tilesX;
    const int px0 = tx * kTile, py0 = ty * kTile;
    const int pw = std::min(kTile, dst.width - px0), ph = std::min(kTile, dst.height - py0);
    if (tl.start[tile] == tl.start[tile + 1]) {  // no copy here: transparent
        for (int yy = 0; yy < ph; yy++)
            std::memset((char*)dst.data + (size_t)(py0 + yy) * dst.rowBytes + (size_t)px0 * sizeof(P), 0,
                        (size_t)pw * sizeof(P));
        return;
    }
    for (int i = 0; i < kTilePx; i++)
        sc.count[i] = 0, sc.opaqueIz[i] = 0.f, sc.opaqueRank[i] = INT_MIN, sc.back[i] = _mm_setzero_ps(), sc.backNear[i] = 0.f;
    if (oc.n) OccludersAtTile<P>(oc, px0, py0, pw, ph, dsX, dsY, dst, sc);
    const float inv = 1.f / Traits<P>::kMax;
    const __m128 invv = _mm_set1_ps(inv), ones = _mm_set1_ps(1.f);
    auto Premul = [invv, ones](__m128 v) {
        __m128 m = _mm_move_ss(_mm_mul_ps(_mm_shuffle_ps(v, v, 0), invv), ones);  // (1, a, a, a) / max
        return _mm_mul_ps(v, m);
    };
    const int sw = src.width, sh = src.height;
    const char* base = (const char*)src.data;
    const double stepX = 1.0 / dsX;
    Frag* frags = sc.frags.get();
    float tileMinOpaque = 0.f;  // min of opaqueIz over the tile's pixels (0 while any pixel has none)
    int tileMinRank = INT_MIN;  // min of opaqueRank over the tile's pixels
    int opaquePx = 0;
    for (int j = tl.start[tile]; j < tl.start[tile + 1]; j++) {
        const int ci = tl.index[j];
        // behind every pixel's opaque front; or no nearer than it anywhere and under it on its plane (copies on one plane)
        if (opaquePx == pw * ph &&
            (pc.nearIz[ci] < tileMinOpaque || (pc.nearIz[ci] <= tileMinOpaque && pc.rank[ci] < tileMinRank)))
            continue;
        const RasterCopy& cp = pc.copies[ci];
        // the part of src this copy reads (an atlas: RasterCopy's clip)
        const bool clipped = cp.clipX1 >= 0;
        const int cx0 = clipped ? cp.clipX0 : 0, cy0 = clipped ? cp.clipY0 : 0;
        const int cx1 = clipped ? cp.clipX1 : sw, cy1 = clipped ? cp.clipY1 : sh;
        const int rank = pc.rank[ci];
        const double* H = cp.screenToSrc;
        const float op = (float)cp.opacity * inv;
        bool newOpaque = false;
        for (int yy = 0; yy < ph; yy++) {
            const double sy = (py0 + yy + dst.originY + 0.5) / dsY + dst.screenShiftY;
            const double sx0 = (px0 + dst.originX + 0.5) / dsX + dst.screenShiftX;
            double ha = sx0 * H[0] + sy * H[3] + H[6], hb = sx0 * H[1] + sy * H[4] + H[7], hw = sx0 * H[2] + sy * H[5] + H[8];
            const double da = H[0] * stepX, db = H[1] * stepX, dw = H[2] * stepX;
            for (int xx = 0; xx < pw; xx++, ha += da, hb += db, hw += dw) {
                if (!(hw > 0)) continue;
                const int p = yy * kTile + xx;
                const float iz = (float)hw;
                // hidden behind this pixel's opaque fragment (or under it on its plane)
                if (iz < sc.opaqueIz[p] || (iz == sc.opaqueIz[p] && rank < sc.opaqueRank[p])) continue;
                const double iw = 1.0 / hw;
                const double bx = ha * iw * dsX - 0.5 - src.originX, by = hb * iw * dsY - 0.5 - src.originY;
                if (!(bx > cx0 - 1 && by > cy0 - 1 && bx < cx1 && by < cy1)) continue;
                const int ix = (int)(bx + 1.0) - 1, iy = (int)(by + 1.0) - 1;  // floor; bx, by > -1
                const float fx = (float)(bx - ix), fy = (float)(by - iy);
                const float ws[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
                __m128 s;
                if (ix >= cx0 && iy >= cy0 && ix + 1 < cx1 && iy + 1 < cy1) {
                    const P* r0 = (const P*)(base + (size_t)iy * src.rowBytes) + ix;
                    const P* r1 = (const P*)(base + (size_t)(iy + 1) * src.rowBytes) + ix;
                    s = _mm_add_ps(_mm_add_ps(_mm_mul_ps(Premul(Traits<P>::Load(r0)), _mm_set1_ps(ws[0])),
                                              _mm_mul_ps(Premul(Traits<P>::Load(r0 + 1)), _mm_set1_ps(ws[1]))),
                                   _mm_add_ps(_mm_mul_ps(Premul(Traits<P>::Load(r1)), _mm_set1_ps(ws[2])),
                                              _mm_mul_ps(Premul(Traits<P>::Load(r1 + 1)), _mm_set1_ps(ws[3]))));
                } else {
                    s = _mm_setzero_ps();
                    for (int q = 0; q < 2; q++)
                        for (int i2 = 0; i2 < 2; i2++) {
                            int qx = ix + i2, qy = iy + q;
                            if (qx < cx0 || qy < cy0 || qx >= cx1 || qy >= cy1) continue;
                            const P* pp = (const P*)(base + (size_t)qy * src.rowBytes) + qx;
                            s = _mm_add_ps(s, _mm_mul_ps(Premul(Traits<P>::Load(pp)), _mm_set1_ps(ws[q * 2 + i2])));
                        }
                }
                s = _mm_mul_ps(s, _mm_set1_ps(op));  // premultiplied source x opacity, 0..1
                if (_mm_movemask_ps(_mm_cmpneq_ps(s, _mm_setzero_ps())) == 0) continue;
                if (oc.n) {
                    // the 3D layers nearer than this copy here, composited over it, farthest first: the fragment keeps
                    // its alpha c and becomes c * (layers over the copy) (RasterOccluder)
                    int idx[kMaxOccluders], m = 0;
                    for (int k = 0; k < oc.n; k++)
                        if (sc.occIz[k * kTilePx + p] > iz) {
                            int j = m++;
                            for (; j > 0 && sc.occIz[idx[j - 1] * kTilePx + p] > sc.occIz[k * kTilePx + p]; j--) idx[j] = idx[j - 1];
                            idx[j] = k;
                        }
                    const float c = _mm_cvtss_f32(s);
                    if (m && c > 0.f) {
                        __m128 x = _mm_move_ss(_mm_mul_ps(s, _mm_set1_ps(1.f / c)), _mm_set1_ps(1.f));  // (1, copy colour)
                        for (int j = 0; j < m; j++) x = Over(sc.occP[idx[j] * kTilePx + p], x);
                        s = _mm_mul_ps(x, _mm_set1_ps(c));
                    }
                }
                Frag* fp = frags + p;  // this pixel's fragment k is fp[k * kFragStride]
                int& n = sc.count[p];
                const bool opaque = _mm_cvtss_f32(s) >= kOpaqueAlpha;
                if (opaque || n == kMaxFrags) {
                    // drop what is now hidden (behind an opaque fragment, this one included; on its plane, a lower rank)
                    float cut = sc.opaqueIz[p];
                    int cutRank = sc.opaqueRank[p];
                    if (opaque && (iz > cut || (iz == cut && rank > cutRank))) cut = iz, cutRank = rank;
                    int m = 0;
                    for (int k = 0; k < n; k++) {
                        const Frag& f = fp[(k) * kFragStride];
                        if (f.iz > cut || (f.iz == cut && f.rank >= cutRank)) fp[(m++) * kFragStride] = f;
                    }
                    n = m;
                }
                // farther than something already under the back: it goes under the back too (never above a
                // nearer evicted fragment)
                bool toBack = iz < sc.backNear[p];
                if (!toBack && n == kMaxFrags) {  // still full: the farthest (lowest rank on a tie) goes under
                    int far = 0;
                    for (int k = 1; k < n; k++)
                        if (fp[(k) * kFragStride].iz < fp[(far) * kFragStride].iz || (fp[(k) * kFragStride].iz == fp[(far) * kFragStride].iz && fp[(k) * kFragStride].rank < fp[(far) * kFragStride].rank)) far = k;
                    const Frag& f = fp[(far) * kFragStride];
                    if (iz < f.iz || (iz == f.iz && rank < f.rank)) {
                        toBack = true;  // this one is the farthest
                    } else {
                        sc.back[p] = Over(sc.back[p], f.c);
                        sc.backNear[p] = std::max(sc.backNear[p], f.iz);
                        fp[(far) * kFragStride] = fp[(--n) * kFragStride];
                    }
                }
                if (toBack) {
                    sc.back[p] = Over(sc.back[p], s);
                    sc.backNear[p] = std::max(sc.backNear[p], iz);
                } else {
                    fp[(n) * kFragStride].c = s;
                    fp[(n) * kFragStride].iz = iz;
                    fp[(n) * kFragStride].rank = rank;
                    n++;
                }
                if (opaque && (iz > sc.opaqueIz[p] || (iz == sc.opaqueIz[p] && rank > sc.opaqueRank[p]))) {
                    if (sc.opaqueIz[p] == 0.f) opaquePx++;
                    sc.opaqueIz[p] = iz;
                    sc.opaqueRank[p] = rank;
                    newOpaque = true;
                }
            }
        }
        if (newOpaque && opaquePx == pw * ph) {
            tileMinOpaque = sc.opaqueIz[0], tileMinRank = sc.opaqueRank[0];
            for (int yy = 0; yy < ph; yy++)
                for (int xx = 0; xx < pw; xx++) {
                    tileMinOpaque = std::min(tileMinOpaque, sc.opaqueIz[yy * kTile + xx]);
                    tileMinRank = std::min(tileMinRank, sc.opaqueRank[yy * kTile + xx]);
                }
        }
    }
    // resolve: per pixel, far to near (insertion sort; the lists are short)
    for (int yy = 0; yy < ph; yy++) {
        P* out = (P*)((char*)dst.data + (size_t)(py0 + yy) * dst.rowBytes) + px0;
        for (int xx = 0; xx < pw; xx++) {
            const int p = yy * kTile + xx;
            Frag* fp = frags + p;  // this pixel's fragment k is fp[k * kFragStride]
            int n = sc.count[p];
            // the copies came nearest first: reversed, the list is about in order (far to near) for the insertion
            // sort; as they came it was its worst case, n * n / 2 moves (2000 copies of random opacity: the resolve
            // 3.8 times as long, 12/07). The order (1 / z, then rank) comes out the same.
            for (int a = 0, b = n - 1; a < b; a++, b--) std::swap(fp[a * kFragStride], fp[b * kFragStride]);
            for (int k = 1; k < n; k++) {
                Frag t = fp[(k) * kFragStride];
                int j = k;
                for (; j > 0 && (fp[(j - 1) * kFragStride].iz > t.iz || (fp[(j - 1) * kFragStride].iz == t.iz && fp[(j - 1) * kFragStride].rank > t.rank)); j--)
                    fp[(j) * kFragStride] = fp[(j - 1) * kFragStride];
                fp[(j) * kFragStride] = t;
            }
            __m128 acc = sc.back[p];
            const float cut = sc.opaqueIz[p];
            const int cutRank = sc.opaqueRank[p];
            for (int k = 0; k < n; k++) {
                const Frag& f = fp[(k) * kFragStride];
                if (f.iz > cut || (f.iz == cut && f.rank >= cutRank)) acc = Over(f.c, acc);
            }
            // back to straight alpha (transparent: colour 0)
            const float al = _mm_cvtss_f32(acc);
            const float kk = al > 0.f ? 1.f / al : 0.f;
            Traits<P>::Store(out[xx], _mm_mul_ps(acc, _mm_set_ps(kk, kk, kk, 1.f)));
        }
    }
}

template <class P>
bool Run(const RasterImage& src, const PreparedCopies& pc, double dsX, double dsY, const RasterImage& dst,
         int threads, const std::function<bool()>& abort, const Occluders& oc)
{
    const int tiles = pc.tiles.tilesX * pc.tiles.tilesY;
    std::atomic<int> next{0};
    std::atomic<bool> stop{false};
    auto worker = [&](bool caller) {
        std::unique_ptr<TileScratch> scp;
        try {
            if (!caller && g_testFailWorkerScratch) throw std::bad_alloc();
            scp = TakeScratch();
        } catch (const std::bad_alloc&) {
            // a worker without memory stops (an exception leaving a std::thread would end AE); the calling
            // thread passes it on after the others are joined
            if (caller) throw;
            return;
        }
        TileScratch& sc = *scp;
        for (int k; !stop.load(std::memory_order_relaxed) && (k = next.fetch_add(1)) < tiles;) {
            // AE's abort callback is only asked on the calling (render) thread
            if (caller && abort && (k & 15) == 0 && abort()) {
                stop = true;
                break;
            }
            DrawTile<P>(src, pc, k, dsX, dsY, dst, sc, oc);
        }
        ReturnScratch(std::move(scp));
    };
    int t = std::max(1, std::min(threads, tiles));
    std::vector<std::thread> pool;
    try {
        for (int i = 1; i < t; i++) pool.emplace_back(worker, false);
    } catch (...) {
        // no more threads: the ones already started and this one take all the tiles
    }
    try {
        worker(true);
    } catch (...) {
        stop = true;
        for (auto& th : pool) th.join();
        throw;
    }
    for (auto& th : pool) th.join();
    return !stop.load();
}

}  // namespace

void RasterTestFailWorkerScratch(bool fail) { g_testFailWorkerScratch = fail; }

namespace {
// a sample's picture (straight) added premultiplied to acc (4 floats a pixel: alpha, then the colour lanes, 0..1)
template <class P>
void AddPremultiplied(const RasterImage& im, std::vector<float>& acc)
{
    const float inv = 1.f / Traits<P>::kMax;
    for (int y = 0; y < im.height; y++) {
        const P* row = (const P*)((const char*)im.data + (size_t)y * im.rowBytes);
        float* a = acc.data() + (size_t)y * im.width * 4;
        for (int x = 0; x < im.width; x++, a += 4) {
            float v[4];
            _mm_storeu_ps(v, Traits<P>::Load(row + x));
            const float al = v[0] * inv;
            a[0] += al, a[1] += v[1] * inv * al, a[2] += v[2] * inv * al, a[3] += v[3] * inv * al;
        }
    }
}
// the samples' mean back to straight alpha, stored as RasterizeCopies stores
template <class P>
void StoreMean(const std::vector<float>& acc, int n, const RasterImage& dst)
{
    for (int y = 0; y < dst.height; y++) {
        P* row = (P*)((char*)dst.data + (size_t)y * dst.rowBytes);
        const float* a = acc.data() + (size_t)y * dst.width * 4;
        for (int x = 0; x < dst.width; x++, a += 4) {
            const float al = a[0] / n, k = a[0] > 0 ? 1.f / a[0] : 0.f;  // colour = sum(premultiplied) / sum(alpha)
            Traits<P>::Store(row[x], _mm_set_ps(a[3] * k, a[2] * k, a[1] * k, al));
        }
    }
}
template <class P>
bool Samples(const RasterImage& src, RasterSample* s, int ns, double dsX, double dsY, RasterImage& dst, int threads,
             const std::function<bool()>& abort)
{
    std::vector<P> tmp((size_t)dst.width * dst.height);
    std::vector<float> acc((size_t)dst.width * dst.height * 4, 0.f);
    RasterImage one = dst;
    one.data = tmp.data(), one.rowBytes = (long)(dst.width * sizeof(P));
    for (int i = 0; i < ns; i++) {
        if (!RasterizeCopies(src, s[i].copies, s[i].n, dsX, dsY, one, threads, abort, s[i].occ, s[i].nOcc)) return false;
        AddPremultiplied<P>(one, acc);
    }
    StoreMean<P>(acc, ns, dst);
    return true;
}
}  // namespace

namespace {
// an 8 / 16 bpc image as 32 bpc floats (0..1)
template <class P>
std::vector<PF> AsFloat(const void* data, int w, int h, long rowBytes)
{
    std::vector<PF> f((size_t)w * h);
    const __m128 inv = _mm_set1_ps(1.f / Traits<P>::kMax);
    for (int y = 0; y < h; y++) {
        const P* row = (const P*)((const char*)data + (size_t)y * rowBytes);
        for (int x = 0; x < w; x++) Traits<PF>::Store(f[(size_t)y * w + x], _mm_mul_ps(Traits<P>::Load(row + x), inv));
    }
    return f;
}
// motion blur at 8 / 16 bpc: the samples drawn in 32 bpc floats and averaged there (as the GPU does), rounded once
// into dst (11/30: rounding every sample made the CPU differ from the GPU by up to 2 levels)
template <class P>
bool SamplesViaFloat(const RasterImage& src, RasterSample* s, int ns, double dsX, double dsY, RasterImage& dst, int threads,
                     const std::function<bool()>& abort)
{
    std::vector<PF> srcF;
    if (src.data && src.width > 0 && src.height > 0) srcF = AsFloat<P>(src.data, src.width, src.height, src.rowBytes);
    RasterImage sf = src;
    sf.data = srcF.empty() ? nullptr : srcF.data(), sf.rowBytes = (long)(src.width * sizeof(PF)), sf.bpc = 32;
    std::map<const void*, std::vector<PF>> texF;
    std::vector<std::vector<RasterOccluder>> occF(ns);
    std::vector<RasterSample> ss(ns);
    for (int i = 0; i < ns; i++) {
        for (int k = 0; k < s[i].nOcc; k++) {
            RasterOccluder o = s[i].occ[k];
            if (o.bpc != dst.bpc || !o.data) continue;  // as RasterizeCopies: another depth is not read
            std::vector<PF>& t = texF[o.data];
            if (t.empty()) t = AsFloat<P>(o.data, o.width, o.height, o.rowBytes);
            o.data = t.data(), o.rowBytes = (long)(o.width * sizeof(PF)), o.bpc = 32;
            occF[i].push_back(o);
        }
        ss[i] = {s[i].copies, s[i].n, occF[i].data(), (int)occF[i].size()};
    }
    std::vector<PF> outF((size_t)dst.width * dst.height);
    RasterImage df = dst;
    df.data = outF.data(), df.rowBytes = (long)(dst.width * sizeof(PF)), df.bpc = 32;
    if (!Samples<PF>(sf, ss.data(), ns, dsX, dsY, df, threads, abort)) return false;
    for (int y = 0; y < dst.height; y++) {
        P* row = (P*)((char*)dst.data + (size_t)y * dst.rowBytes);
        for (int x = 0; x < dst.width; x++) Traits<P>::Store(row[x], Traits<PF>::Load(&outF[(size_t)y * dst.width + x]));
    }
    return true;
}
}  // namespace

bool RasterizeSamples(const RasterImage& src, RasterSample* samples, int ns, double dsX, double dsY, RasterImage& dst,
                      int threads, const std::function<bool()>& abort)
{
    if (ns <= 1) {
        RasterSample none = {nullptr, 0, nullptr, 0};
        const RasterSample& s = ns == 1 ? samples[0] : none;
        return RasterizeCopies(src, s.copies, s.n, dsX, dsY, dst, threads, abort, s.occ, s.nOcc);
    }
    if (dst.width <= 0 || dst.height <= 0 || !dst.data) return true;
    if (src.data && src.bpc != dst.bpc) {
        RasterImage none = src;
        none.data = nullptr;  // as RasterizeCopies: a source of another depth is not drawn
        return RasterizeSamples(none, samples, ns, dsX, dsY, dst, threads, abort);
    }
    switch (dst.bpc) {
    case 8: return SamplesViaFloat<P8>(src, samples, ns, dsX, dsY, dst, threads, abort);
    case 16: return SamplesViaFloat<P16>(src, samples, ns, dsX, dsY, dst, threads, abort);
    case 32: return Samples<PF>(src, samples, ns, dsX, dsY, dst, threads, abort);
    default: return true;
    }
}

bool RasterizeCopies(const RasterImage& src, RasterCopy* copies, int n, double dsX, double dsY, RasterImage& dst,
                     int threads, const std::function<bool()>& abort, const RasterOccluder* occ, int nOcc)
{
    if (dst.width <= 0 || dst.height <= 0 || !dst.data) return true;
    if (!(dsX > 0) || !(dsY > 0) || src.bpc != dst.bpc || !src.data) n = 0;
    PreparedCopies pc;
    PrepareCopies(src, copies, n, dsX, dsY, dst, kTile, &pc);
    Occluders oc;
    // an occluder of another pixel depth than dst is not read (its pixels would be misread)
    std::vector<RasterOccluder> same;
    for (int k = 0; occ && k < nOcc && (int)same.size() < kMaxOccluders; k++)
        if (occ[k].bpc == dst.bpc && occ[k].data && occ[k].width > 0 && occ[k].height > 0) same.push_back(occ[k]);
    oc.o = same.data(), oc.n = (int)same.size();
    switch (dst.bpc) {
    case 8: return Run<P8>(src, pc, dsX, dsY, dst, threads, abort, oc);
    case 16: return Run<P16>(src, pc, dsX, dsY, dst, threads, abort, oc);
    case 32: return Run<PF>(src, pc, dsX, dsY, dst, threads, abort, oc);
    default: return true;
    }
}

}  // namespace rnd
