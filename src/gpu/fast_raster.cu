// DupliX: the fast mode's rasterizer on the GPU. Built into PTX by tools/build_ptx.ps1 (nvcc -ptx) and loaded
// at run time with the CUDA driver API (src/gpu/gpu_raster.cpp). The same drawing as src/core/raster.cpp
// (DrawTile): copies nearest first, per pixel at most MAX_FRAGS fragments, those behind an opaque fragment
// dropped, past the limit the farthest (and anything farther than what is already there) goes under a back
// accumulator, then far to near by the depth at the
// pixel (equal depths by rank), bilinear sampling, straight alpha in and out.
// One block = one 16x16 tile, one thread = one pixel; one launch = a band of tile rows.

#define MAX_FRAGS 64
#define OPAQUE_ALPHA (1.f - 1.f / 1024.f)

// Must match GCopy in gpu_raster.cpp.
struct GCopy {
    float h[9];     // dst buffer px (x + 0.5 folded in) -> src buffer px, homogeneous; h[2], h[5], h[8]: 1 / z
    float opacity;  // 0..1
    float nearIz;   // unused here (the CPU's tile skip)
    int rank;       // far-to-near rank: equal depths put the higher rank on top
    int cx0, cy0, cx1, cy1;  // the src buffer px it reads (core/raster.h RasterCopy's clip; the whole src when not set)
};

// A 3D layer that hides the copies behind it (Hidden by 3D Layers; core/raster.h RasterOccluder). Must match GOcc in
// gpu_raster.cpp.
struct GOcc {
    float h[9];     // dst buffer px (x + 0.5 folded in) -> its full-resolution layer px, homogeneous; w = 1 / z
    float l[9];     // its layer px -> its texture px (the - 0.5 of sampling folded in), homogeneous
    int texOffset;  // its texture in occTex (BGRA float, straight)
    int texPitch, texW, texH;
    float opacity;
    int pad;
};
#define MAX_OCC 16

__device__ __forceinline__ float4 Premul(float4 p)  // BGRA straight -> premultiplied (w = alpha)
{
    return make_float4(p.x * p.w, p.y * p.w, p.z * p.w, p.w);
}
__device__ __forceinline__ float4 Over(float4 f, float4 b)
{
    float k = 1.f - f.w;
    return make_float4(f.x + b.x * k, f.y + b.y * k, f.z + b.z * k, f.w + b.w * k);
}

// accumMode (motion blur): 0 dst gets the straight picture; 1 / 2 accum gets / adds the premultiplied picture x accumW
// (AccumFinish then writes dst)
extern "C" __global__ void FastRaster(const float4* __restrict__ src, int srcPitch, int srcW, int srcH,
                                      float4* __restrict__ dst, int dstPitch, int dstW, int dstH,
                                      const GCopy* __restrict__ copies, const int* __restrict__ tileStart,
                                      const int* __restrict__ tileIndex, int tilesX, int tileY0,
                                      const GOcc* __restrict__ occ, int nOcc, const float4* __restrict__ occTex,
                                      float4* __restrict__ accum, int accumMode, float accumW)
{
    // one launch draws a band of tile rows starting at tileY0
    const int ty = blockIdx.y + tileY0;
    const int tile = ty * tilesX + blockIdx.x;
    const int x = blockIdx.x * 16 + threadIdx.x, y = ty * 16 + threadIdx.y;
    if (x >= dstW || y >= dstH) return;
    // the 3D layers at this pixel: 1 / z (0: none) and premultiplied colour x Opacity (core/raster.cpp OccludersAtTile)
    float oz[MAX_OCC];
    float4 ocol[MAX_OCC];
    for (int k = 0; k < nOcc; k++) {
        const GOcc& o = occ[k];
        const float px0 = (float)x, py0 = (float)y;
        const float a = px0 * o.h[0] + py0 * o.h[3] + o.h[6], b = px0 * o.h[1] + py0 * o.h[4] + o.h[7],
                    w = px0 * o.h[2] + py0 * o.h[5] + o.h[8];
        oz[k] = 0.f;
        ocol[k] = make_float4(0.f, 0.f, 0.f, 0.f);
        if (!(w > 0.f)) continue;
        const float u = a / w, v = b / w;
        const float tw = u * o.l[2] + v * o.l[5] + o.l[8];
        if (tw == 0.f) continue;
        const float bx = (u * o.l[0] + v * o.l[3] + o.l[6]) / tw, by = (u * o.l[1] + v * o.l[4] + o.l[7]) / tw;
        if (!(bx > -1.f && by > -1.f && bx < (float)o.texW && by < (float)o.texH)) continue;
        const int ix = (int)(bx + 1.f) - 1, iy = (int)(by + 1.f) - 1;
        const float fx = bx - ix, fy = by - iy;
        const float ws[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
        float4 s = make_float4(0.f, 0.f, 0.f, 0.f);
        for (int q = 0; q < 4; q++) {
            const int qx = ix + (q & 1), qy = iy + (q >> 1);
            if (qx < 0 || qy < 0 || qx >= o.texW || qy >= o.texH) continue;
            const float4 p = Premul(occTex[o.texOffset + qy * o.texPitch + qx]);
            s.x += p.x * ws[q], s.y += p.y * ws[q], s.z += p.z * ws[q], s.w += p.w * ws[q];
        }
        s.x = fminf(fmaxf(s.x, 0.f), 1.f) * o.opacity, s.y = fminf(fmaxf(s.y, 0.f), 1.f) * o.opacity;
        s.z = fminf(fmaxf(s.z, 0.f), 1.f) * o.opacity, s.w = fminf(fmaxf(s.w, 0.f), 1.f) * o.opacity;
        ocol[k] = s;
        if (s.w > 0.f) oz[k] = w;
    }
    float4 fc[MAX_FRAGS];
    float fz[MAX_FRAGS];
    int fr[MAX_FRAGS];
    int n = 0;
    // the nearest opaque fragment (1 / z and rank): behind it, or on its plane with a lower rank, is hidden (raster.cpp)
    float opaqueIz = 0.f;
    int opaqueRank = -2147483647 - 1;  // below every rank (no headers in this kernel)
    float4 back = make_float4(0.f, 0.f, 0.f, 0.f);
    float backNear = 0.f;  // the nearest 1 / z under the back: anything farther goes under it too
    const float px = (float)x, py = (float)y;
    const int j1 = tileStart[tile + 1];
    for (int j = tileStart[tile]; j < j1; j++) {
        const GCopy& c = copies[tileIndex[j]];
        const float hw = px * c.h[2] + py * c.h[5] + c.h[8];
        if (!(hw > 0.f) || hw < opaqueIz || (hw == opaqueIz && c.rank < opaqueRank)) continue;
        const float iw = 1.f / hw;
        const float bx = (px * c.h[0] + py * c.h[3] + c.h[6]) * iw, by = (px * c.h[1] + py * c.h[4] + c.h[7]) * iw;
        if (!(bx > (float)c.cx0 - 1.f && by > (float)c.cy0 - 1.f && bx < (float)c.cx1 && by < (float)c.cy1)) continue;
        const int ix = (int)(bx + 1.f) - 1, iy = (int)(by + 1.f) - 1;
        const float fx = bx - ix, fy = by - iy;
        const float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
        float4 s = make_float4(0.f, 0.f, 0.f, 0.f);
        const float ws[4] = {w00, w10, w01, w11};
        for (int q = 0; q < 4; q++) {
            const int qx = ix + (q & 1), qy = iy + (q >> 1);
            if (qx < c.cx0 || qy < c.cy0 || qx >= c.cx1 || qy >= c.cy1) continue;
            const float4 p = Premul(src[qy * srcPitch + qx]);
            s.x += p.x * ws[q], s.y += p.y * ws[q], s.z += p.z * ws[q], s.w += p.w * ws[q];
        }
        s.x *= c.opacity, s.y *= c.opacity, s.z *= c.opacity, s.w *= c.opacity;
        if (s.x == 0.f && s.y == 0.f && s.z == 0.f && s.w == 0.f) continue;
        if (nOcc) {
            // the 3D layers nearer than this copy here composited over it, farthest first: the fragment keeps its alpha
            // c and becomes c * (layers over the copy) (core/raster.h RasterOccluder)
            int idx[MAX_OCC], m = 0;
            for (int k = 0; k < nOcc; k++)
                if (oz[k] > hw) {
                    int j = m++;
                    for (; j > 0 && oz[idx[j - 1]] > oz[k]; j--) idx[j] = idx[j - 1];
                    idx[j] = k;
                }
            const float cc = s.w;
            if (m && cc > 0.f) {
                const float ic = 1.f / cc;
                float4 X = make_float4(s.x * ic, s.y * ic, s.z * ic, 1.f);
                for (int j = 0; j < m; j++) X = Over(ocol[idx[j]], X);
                s = make_float4(X.x * cc, X.y * cc, X.z * cc, cc);
            }
        }
        const bool opaque = s.w >= OPAQUE_ALPHA;
        if (opaque || n == MAX_FRAGS) {
            float cut = opaqueIz;
            int cutRank = opaqueRank;
            if (opaque && (hw > cut || (hw == cut && c.rank > cutRank))) cut = hw, cutRank = c.rank;
            int m = 0;
            for (int k = 0; k < n; k++)
                if (fz[k] > cut || (fz[k] == cut && fr[k] >= cutRank)) fc[m] = fc[k], fz[m] = fz[k], fr[m] = fr[k], m++;
            n = m;
        }
        bool toBack = hw < backNear;
        if (!toBack && n == MAX_FRAGS) {
            int far = 0;
            for (int k = 1; k < n; k++)
                if (fz[k] < fz[far] || (fz[k] == fz[far] && fr[k] < fr[far])) far = k;
            if (hw < fz[far] || (hw == fz[far] && c.rank < fr[far])) {
                toBack = true;  // this one is the farthest
            } else {
                back = Over(back, fc[far]);
                backNear = fmaxf(backNear, fz[far]);
                n--;
                fc[far] = fc[n], fz[far] = fz[n], fr[far] = fr[n];
            }
        }
        if (toBack) {
            back = Over(back, s);
            backNear = fmaxf(backNear, hw);
        } else {
            fc[n] = s, fz[n] = hw, fr[n] = c.rank;
            n++;
        }
        if (opaque && (hw > opaqueIz || (hw == opaqueIz && c.rank > opaqueRank))) opaqueIz = hw, opaqueRank = c.rank;
    }
    // the copies came nearest first: reversed, about in order for the insertion sort (as raster.cpp's DrawTile)
    for (int a = 0, b = n - 1; a < b; a++, b--) {
        const float4 tc = fc[a];
        const float tz = fz[a];
        const int tr = fr[a];
        fc[a] = fc[b], fz[a] = fz[b], fr[a] = fr[b];
        fc[b] = tc, fz[b] = tz, fr[b] = tr;
    }
    for (int k = 1; k < n; k++) {
        const float4 tc = fc[k];
        const float tz = fz[k];
        const int tr = fr[k];
        int j = k;
        for (; j > 0 && (fz[j - 1] > tz || (fz[j - 1] == tz && fr[j - 1] > tr)); j--)
            fc[j] = fc[j - 1], fz[j] = fz[j - 1], fr[j] = fr[j - 1];
        fc[j] = tc, fz[j] = tz, fr[j] = tr;
    }
    float4 acc = back;
    for (int k = 0; k < n; k++)
        if (fz[k] > opaqueIz || (fz[k] == opaqueIz && fr[k] >= opaqueRank)) acc = Over(fc[k], acc);
    if (accumMode) {
        float4& a = accum[y * dstPitch + x];
        const float4 w4 = make_float4(acc.x * accumW, acc.y * accumW, acc.z * accumW, acc.w * accumW);
        a = accumMode == 1 ? w4 : make_float4(a.x + w4.x, a.y + w4.y, a.z + w4.z, a.w + w4.w);
        return;
    }
    const float inv = acc.w > 0.f ? 1.f / acc.w : 0.f;
    dst[y * dstPitch + x] = make_float4(acc.x * inv, acc.y * inv, acc.z * inv, acc.w);
}

// motion blur: the samples' premultiplied mean (accum) back to straight alpha in dst
extern "C" __global__ void AccumFinish(const float4* __restrict__ accum, float4* __restrict__ dst, int pitch, int w, int h)
{
    const int x = blockIdx.x * 16 + threadIdx.x, y = blockIdx.y * 16 + threadIdx.y;
    if (x >= w || y >= h) return;
    const float4 a = accum[y * pitch + x];
    const float inv = a.w > 0.f ? 1.f / a.w : 0.f;
    dst[y * pitch + x] = make_float4(a.x * inv, a.y * inv, a.z * inv, a.w);
}

// ---- the merge's host images (AE's CPU worlds): their pixels <-> the rasterizer's, on the GPU
// AE's ARGB (8 bpc: 0..255, 16 bpc: 0..32768, 32 bpc: float) rows of srcPitchBytes -> BGRA float 0..1.
extern "C" __global__ void ArgbToBgraF(const unsigned char* __restrict__ src, int srcPitchBytes, int w, int h, int bpc,
                                       float4* __restrict__ dst, int dstPitch)
{
    const int x = blockIdx.x * 16 + threadIdx.x, y = blockIdx.y * 16 + threadIdx.y;
    if (x >= w || y >= h) return;
    const unsigned char* row = src + (size_t)y * srcPitchBytes;
    float4 o;
    if (bpc == 8) {
        const uchar4 p = ((const uchar4*)row)[x];  // a, r, g, b
        o = make_float4(p.w / 255.f, p.z / 255.f, p.y / 255.f, p.x / 255.f);
    } else if (bpc == 16) {
        const ushort4 p = ((const ushort4*)row)[x];
        o = make_float4(p.w / 32768.f, p.z / 32768.f, p.y / 32768.f, p.x / 32768.f);
    } else {
        const float4 p = ((const float4*)row)[x];
        o = make_float4(p.w, p.z, p.y, p.x);
    }
    dst[(size_t)y * dstPitch + x] = o;
}

__device__ __forceinline__ float Quant(float v, float mx)  // like raster.cpp's Store: v * max + 0.5, clamped, truncated
{
    return truncf(fminf(fmaxf(v * mx + 0.5f, 0.f), mx));
}

// BGRA float 0..1 -> AE's ARGB rows of dstPitchBytes.
extern "C" __global__ void BgraFToArgb(const float4* __restrict__ src, int srcPitch, int w, int h, int bpc,
                                       unsigned char* __restrict__ dst, int dstPitchBytes)
{
    const int x = blockIdx.x * 16 + threadIdx.x, y = blockIdx.y * 16 + threadIdx.y;
    if (x >= w || y >= h) return;
    const float4 p = src[(size_t)y * srcPitch + x];
    unsigned char* row = dst + (size_t)y * dstPitchBytes;
    if (bpc == 8) {
        ((uchar4*)row)[x] = make_uchar4((unsigned char)Quant(p.w, 255.f), (unsigned char)Quant(p.z, 255.f),
                                        (unsigned char)Quant(p.y, 255.f), (unsigned char)Quant(p.x, 255.f));
    } else if (bpc == 16) {
        ((ushort4*)row)[x] = make_ushort4((unsigned short)Quant(p.w, 32768.f), (unsigned short)Quant(p.z, 32768.f),
                                          (unsigned short)Quant(p.y, 32768.f), (unsigned short)Quant(p.x, 32768.f));
    } else {
        ((float4*)row)[x] = make_float4(p.w, p.z, p.y, p.x);
    }
}
