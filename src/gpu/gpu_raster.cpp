#include "gpu/gpu_raster.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <new>
#include <thread>
#include <vector>

#include "core/tiles.h"
#include "gpu/ae_span_ptx.h"
#include "gpu/fast_raster_ptx.h"

namespace rnd {

namespace {

// ---- CUDA driver API (subset of cuda.h), loaded from nvcuda.dll
typedef int CUresult;
typedef unsigned long long CUdeviceptr;
typedef void* CUcontext;
typedef void* CUmodule;
typedef void* CUfunction;
typedef void* CUstream;
typedef int CUdevice;

struct Api {
    CUresult(__stdcall* init)(unsigned);
    CUresult(__stdcall* deviceGet)(CUdevice*, int);
    CUresult(__stdcall* ctxCreate)(CUcontext*, unsigned, CUdevice);
    CUresult(__stdcall* ctxDestroy)(CUcontext);
    CUresult(__stdcall* ctxPush)(CUcontext);
    CUresult(__stdcall* ctxPop)(CUcontext*);
    CUresult(__stdcall* moduleLoadData)(CUmodule*, const void*);
    CUresult(__stdcall* moduleGetFunction)(CUfunction*, CUmodule, const char*);
    CUresult(__stdcall* moduleUnload)(CUmodule);
    CUresult(__stdcall* memAlloc)(CUdeviceptr*, size_t);
    CUresult(__stdcall* memFree)(CUdeviceptr);
    CUresult(__stdcall* htod)(CUdeviceptr, const void*, size_t);
    CUresult(__stdcall* dtoh)(void*, CUdeviceptr, size_t);
    CUresult(__stdcall* htodAsync)(CUdeviceptr, const void*, size_t, CUstream);
    CUresult(__stdcall* launch)(CUfunction, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned,
                                CUstream, void**, void**);
    CUresult(__stdcall* streamSync)(CUstream);
    // for the host-image path (merge): optional, checked where used
    CUresult(__stdcall* primaryRetain)(CUcontext*, CUdevice);
    CUresult(__stdcall* streamCreate)(CUstream*, unsigned);
    CUresult(__stdcall* memAllocHost)(void**, size_t);
    CUresult(__stdcall* memFreeHost)(void*);
    CUresult(__stdcall* dtohAsync)(void*, CUdeviceptr, size_t, CUstream);
    bool ok = false;
};

const Api& Cuda()
{
    static Api api = [] {
        Api a = {};
        HMODULE m = LoadLibraryA("nvcuda.dll");
        if (!m) return a;
        auto get = [m](const char* n) { return GetProcAddress(m, n); };
        a.init = (decltype(a.init))get("cuInit");
        a.deviceGet = (decltype(a.deviceGet))get("cuDeviceGet");
        a.ctxCreate = (decltype(a.ctxCreate))get("cuCtxCreate_v2");
        a.ctxDestroy = (decltype(a.ctxDestroy))get("cuCtxDestroy_v2");
        a.ctxPush = (decltype(a.ctxPush))get("cuCtxPushCurrent_v2");
        a.ctxPop = (decltype(a.ctxPop))get("cuCtxPopCurrent_v2");
        a.moduleLoadData = (decltype(a.moduleLoadData))get("cuModuleLoadData");
        a.moduleGetFunction = (decltype(a.moduleGetFunction))get("cuModuleGetFunction");
        a.moduleUnload = (decltype(a.moduleUnload))get("cuModuleUnload");
        a.memAlloc = (decltype(a.memAlloc))get("cuMemAlloc_v2");
        a.memFree = (decltype(a.memFree))get("cuMemFree_v2");
        a.htod = (decltype(a.htod))get("cuMemcpyHtoD_v2");
        a.dtoh = (decltype(a.dtoh))get("cuMemcpyDtoH_v2");
        a.htodAsync = (decltype(a.htodAsync))get("cuMemcpyHtoDAsync_v2");
        a.launch = (decltype(a.launch))get("cuLaunchKernel");
        a.streamSync = (decltype(a.streamSync))get("cuStreamSynchronize");
        a.primaryRetain = (decltype(a.primaryRetain))get("cuDevicePrimaryCtxRetain");
        a.streamCreate = (decltype(a.streamCreate))get("cuStreamCreate");
        a.memAllocHost = (decltype(a.memAllocHost))get("cuMemAllocHost_v2");
        a.memFreeHost = (decltype(a.memFreeHost))get("cuMemFreeHost");
        a.dtohAsync = (decltype(a.dtohAsync))get("cuMemcpyDtoHAsync_v2");
        a.ok = a.init && a.deviceGet && a.ctxCreate && a.ctxDestroy && a.ctxPush && a.ctxPop && a.moduleLoadData &&
               a.moduleGetFunction && a.memAlloc && a.memFree && a.htod && a.dtoh && a.htodAsync && a.launch &&
               a.streamSync;
        return a;
    }();
    return api;
}

void (*g_log)(const char*, ...) = nullptr;
#define GpuLog(...) \
    do {                     \
        if (g_log) g_log(__VA_ARGS__); \
    } while (0)

// Must match GCopy in fast_raster.cu.
struct GCopy {
    float h[9];
    float opacity;
    float nearIz;
    int rank;
    int cx0, cy0, cx1, cy1;  // the src buffer px it reads (RasterCopy's clip, or the whole src)
};
static_assert(sizeof(GCopy) == 64, "GCopy layout is shared with the kernel");

// Must match GOcc in fast_raster.cu (a 3D layer that hides copies: core/raster.h RasterOccluder).
struct GOcc {
    float h[9];
    float l[9];
    int texOffset, texPitch, texW, texH;
    float opacity;
    int pad;
};
static_assert(sizeof(GOcc) == 96, "GOcc layout is shared with the kernel");

// Tile rows per launch: one launch stays short (well under the driver's ~2 s timeout) and AE's abort is asked
// between launches.
constexpr int kBandTileRows = 8;
// Copy-list entries the GPU path takes (128 MB of indices per frame); past it the CPU draws (host memory).
constexpr size_t kGpuMaxEntries = (size_t)1 << 25;

// A kernel load or launch failed in this process: the fast mode stops offering the GPU (sticky).
std::atomic<bool> g_failed{false};
std::atomic<bool> g_testFail{false};
thread_local int t_launches = 0;

// The kernel, loaded once per context (AE may use several GPUs / contexts). A failed load is cached too (null),
// so a driver that cannot run the PTX does not retry it on every frame under the lock.
struct Loaded {
    CUmodule mod = nullptr;
    CUfunction fn = nullptr;
    CUfunction toF = nullptr, fromF = nullptr;  // the merge's pixel conversions (null: that path draws on the CPU)
    CUfunction finish = nullptr;                // motion blur's mean (null: motion blur draws on the CPU)
};
std::mutex g_moduleMutex;
std::map<CUcontext, Loaded> g_functions;

// The calling thread has ctx current.
const Loaded& LoadedFor(CUcontext ctx)
{
    std::lock_guard<std::mutex> lk(g_moduleMutex);
    auto it = g_functions.find(ctx);
    if (it != g_functions.end()) return it->second;
    const Api& cu = Cuda();
    Loaded l;
    CUresult r = cu.moduleLoadData(&l.mod, kFastRasterPtx);
    if (!r) r = cu.moduleGetFunction(&l.fn, l.mod, "FastRaster");
    if (r) {
        if (l.mod && cu.moduleUnload) cu.moduleUnload(l.mod);
        l = Loaded{};
        g_failed = true;
        GpuLog("gpu raster: kernel load failed (CUresult %d): the fast mode draws on the CPU", (int)r);
    } else {
        if (cu.moduleGetFunction(&l.toF, l.mod, "ArgbToBgraF") || cu.moduleGetFunction(&l.fromF, l.mod, "BgraFToArgb"))
            l.toF = l.fromF = nullptr;
        if (cu.moduleGetFunction(&l.finish, l.mod, "AccumFinish")) l.finish = nullptr;
    }
    return g_functions[ctx] = l;  // std::map: the reference stays valid until the entry is erased
}
CUfunction FunctionFor(CUcontext ctx) { return LoadedFor(ctx).fn; }

// The context of the calling thread for the duration of a scope.
struct CtxScope {
    bool pushed = false;
    explicit CtxScope(CUcontext c) { pushed = c && Cuda().ctxPush(c) == 0; }
    ~CtxScope()
    {
        CUcontext old = nullptr;
        if (pushed) Cuda().ctxPop(&old);
    }
};

struct DevBuf {
    CUdeviceptr p = 0;
    const GpuAllocator* al = nullptr;
    explicit DevBuf(const GpuAllocator* a) : al(a) {}
    ~DevBuf()
    {
        if (!p) return;
        if (al) al->free((void*)p);
        else Cuda().memFree(p);
    }
    bool Put(const void* host, size_t bytes, CUstream stream)
    {
        // never a zero-sized allocation; nothing to copy then
        const size_t sz = bytes ? bytes : 4;
        if (al) p = (CUdeviceptr)al->alloc(sz);
        else if (Cuda().memAlloc(&p, sz)) p = 0;
        return p && (!host || !bytes || Cuda().htodAsync(p, host, bytes, stream) == 0);
    }
};

}  // namespace

bool GpuRasterAvailable() { return Cuda().ok; }
bool GpuRasterUsable() { return Cuda().ok && !g_failed.load(); }
void GpuRasterSetLog(void (*fn)(const char*, ...)) { g_log = fn; }

bool GpuRasterPrepare(void* cuContext)
{
    if (!Cuda().ok || !cuContext) return false;
    CtxScope scope((CUcontext)cuContext);
    if (!scope.pushed) return false;
    return FunctionFor((CUcontext)cuContext) != nullptr;
}

void GpuRasterForget(void* cuContext)
{
    std::lock_guard<std::mutex> lk(g_moduleMutex);
    auto it = g_functions.find((CUcontext)cuContext);
    if (it == g_functions.end()) return;
    // the context is still alive at setdown: unload its module (best effort)
    if (it->second.mod && Cuda().moduleUnload) {
        CtxScope scope((CUcontext)cuContext);
        if (scope.pushed) Cuda().moduleUnload(it->second.mod);
    }
    g_functions.erase(it);
}

void GpuRasterTestFail(bool fail) { g_testFail = fail; }
void GpuRasterTestReset() { g_failed = false; }
int GpuRasterLastLaunches() { return t_launches; }
int GpuRasterCachedContexts()
{
    std::lock_guard<std::mutex> lk(g_moduleMutex);
    return (int)g_functions.size();
}

GpuRasterStatus GpuRasterize(void* cuContext, void* cuStream, const GpuImage& src, const GpuImage& dst,
                             const RasterCopy* copies, int n, double dsX, double dsY, const std::function<bool()>& abort,
                             const GpuAllocator* alloc)
{
    RasterSample one = {const_cast<RasterCopy*>(copies), n, nullptr, 0};
    return GpuRasterizeSamples(cuContext, cuStream, src, dst, &one, 1, dsX, dsY, abort, alloc);
}

GpuRasterStatus GpuRasterizeSamples(void* cuContext, void* cuStream, const GpuImage& src, const GpuImage& dst,
                                    const RasterSample* samples, int ns, double dsX, double dsY,
                                    const std::function<bool()>& abort, const GpuAllocator* alloc)
{
    t_launches = 0;
    const Api& cu = Cuda();
    if (!cu.ok) return kGpuFailed;
    if (!dst.devPtr || dst.width <= 0 || dst.height <= 0) return kGpuOk;
    const bool haveSrc = (dsX > 0) && (dsY > 0) && src.devPtr;
    const RasterSample none = {nullptr, 0, nullptr, 0};
    if (ns < 1) samples = &none, ns = 1;
    // buffer <-> full-resolution px, folded into each homography (in double, then float):
    // screen = (buffer + origin + 0.5) / ds + shift, src buffer = src px * ds - 0.5 - src origin
    const double M[9] = {1 / dsX, 0, 0, 0, 1 / dsY, 0, (dst.originX + 0.5) / dsX + dst.screenShiftX,
                         (dst.originY + 0.5) / dsY + dst.screenShiftY, 1};
    const double N[9] = {dsX, 0, 0, 0, dsY, 0, -0.5 - src.originX, -0.5 - src.originY, 1};
    auto mul3 = [](const double* a, const double* b, double* out) {
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) out[r * 3 + c] = a[r * 3] * b[c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c];
    };
    // the 3D layers' textures (host ARGB, shared by the samples): each once, converted on the GPU into one buffer
    struct TexAt {
        const void* data;
        int offset;
    };
    std::vector<TexAt> texAt;
    std::vector<const RasterOccluder*> texSrc;
    size_t texTotal = 0;
    for (int i = 0; i < ns; i++)
        for (int k = 0; k < samples[i].nOcc; k++) {
            const RasterOccluder& o = samples[i].occ[k];
            bool have = false;
            for (const TexAt& t : texAt) have |= t.data == o.data;
            if (have || !o.data || o.width <= 0 || o.height <= 0) continue;
            texAt.push_back({o.data, (int)texTotal});
            texSrc.push_back(&o);
            texTotal += (size_t)o.width * o.height;
        }
    if (texTotal > ((size_t)1 << 27)) return kGpuFailed;  // 2 GB of textures: the CPU draws
    CtxScope scope((CUcontext)cuContext);
    if (cuContext && !scope.pushed) return kGpuFailed;
    const Loaded fns = LoadedFor((CUcontext)cuContext);
    if (!fns.fn || (!texAt.empty() && !fns.toF) || (ns > 1 && !fns.finish)) return kGpuFailed;
    CUstream stream = (CUstream)cuStream;
    DevBuf btex(alloc), bacc(alloc);  // freed before the context is popped
    if (!btex.Put(nullptr, texTotal * 16, stream) ||
        (ns > 1 && !bacc.Put(nullptr, (size_t)(dst.rowBytes / 16) * dst.height * 16, stream))) {
        GpuLog("gpu raster: device allocation failed (textures %zu px): this frame on the CPU", texTotal);
        return kGpuFailed;
    }
    for (size_t t = 0; t < texSrc.size(); t++) {
        const RasterOccluder& o = *texSrc[t];
        DevBuf raw(alloc);
        if (!raw.Put(o.data, (size_t)o.rowBytes * o.height, stream)) return kGpuFailed;
        CUdeviceptr in = raw.p, out = btex.p + (CUdeviceptr)texAt[t].offset * 16;
        int pitchB = (int)o.rowBytes, w = o.width, h = o.height, bpc = o.bpc, fPitch = o.width;
        void* a[] = {&in, &pitchB, &w, &h, &bpc, &out, &fPitch};
        if (cu.launch(fns.toF, (unsigned)((w + 15) / 16), (unsigned)((h + 15) / 16), 1, 16, 16, 1, 0, stream, a, nullptr) ||
            cu.streamSync(stream))  // (raw is freed at the end of this iteration)
            return g_failed = true, kGpuFailed;
    }
    for (int si = 0; si < ns; si++) {
        const RasterSample& smp = samples[si];
        RasterImage s = {nullptr, src.width, src.height, src.rowBytes, 32, src.originX, src.originY};
        RasterImage d = {nullptr, dst.width, dst.height, dst.rowBytes, 32, dst.originX, dst.originY};
        d.screenShiftX = dst.screenShiftX;
        d.screenShiftY = dst.screenShiftY;
        PreparedCopies pc;
        try {
            PrepareCopies(s, smp.copies, haveSrc ? smp.n : 0, dsX, dsY, d, 16, &pc);
        } catch (const std::bad_alloc&) {
            return kGpuFailed;  // too many entries: the CPU fallback decides (it refuses the same way)
        }
        if (pc.tiles.index.size() > kGpuMaxEntries) return kGpuFailed;
        std::vector<GCopy> g(pc.copies.size());
        for (size_t i = 0; i < g.size(); i++) {
            double MH[9], F[9];
            mul3(M, pc.copies[i].screenToSrc, MH);
            mul3(MH, N, F);
            for (int k = 0; k < 9; k++) g[i].h[k] = (float)F[k];
            g[i].opacity = (float)pc.copies[i].opacity;
            g[i].nearIz = pc.nearIz[i];
            g[i].rank = pc.rank[i];
            const RasterCopy& rc = pc.copies[i];
            const bool clip = rc.clipX1 >= 0;
            g[i].cx0 = clip ? rc.clipX0 : 0, g[i].cy0 = clip ? rc.clipY0 : 0;
            g[i].cx1 = clip ? rc.clipX1 : src.width, g[i].cy1 = clip ? rc.clipY1 : src.height;
        }
        // the sample's 3D layers: dst buffer px -> layer px (w = 1 / z), layer px -> texture px - 0.5
        std::vector<GOcc> go;
        const double T[9] = {1, 0, 0, 0, 1, 0, -0.5, -0.5, 1};
        for (int k = 0; k < smp.nOcc && (int)go.size() < kMaxOccluders; k++) {
            const RasterOccluder& o = smp.occ[k];
            int off = -1;
            for (const TexAt& t : texAt)
                if (t.data == o.data) off = t.offset;
            if (off < 0 || !(o.bpc == 8 || o.bpc == 16 || o.bpc == 32)) continue;
            GOcc q{};
            double H[9], L[9];
            mul3(M, o.screenToLayer, H);
            mul3(o.layerToTex, T, L);
            for (int j = 0; j < 9; j++) q.h[j] = (float)H[j], q.l[j] = (float)L[j];
            q.texOffset = off, q.texPitch = o.width, q.texW = o.width, q.texH = o.height, q.opacity = (float)o.opacity;
            go.push_back(q);
        }
        DevBuf bc(alloc), bs(alloc), bi(alloc), bo(alloc);
        if (!bc.Put(g.data(), g.size() * sizeof(GCopy), stream) ||
            !bs.Put(pc.tiles.start.data(), pc.tiles.start.size() * sizeof(int), stream) ||
            !bi.Put(pc.tiles.index.empty() ? nullptr : pc.tiles.index.data(), pc.tiles.index.size() * sizeof(int), stream) ||
            !bo.Put(go.empty() ? nullptr : go.data(), go.size() * sizeof(GOcc), stream)) {
            // out of device memory (not a broken driver): this frame only
            GpuLog("gpu raster: device allocation failed (%zu entries): this frame on the CPU", pc.tiles.index.size());
            return kGpuFailed;
        }
        CUdeviceptr srcPtr = (CUdeviceptr)src.devPtr, dstPtr = (CUdeviceptr)dst.devPtr;
        int srcPitch = (int)(src.rowBytes / 16), srcW = haveSrc && smp.n ? src.width : 0, srcH = haveSrc && smp.n ? src.height : 0;
        int dstPitch = (int)(dst.rowBytes / 16), dstW = dst.width, dstH = dst.height, tilesX = pc.tiles.tilesX;
        CUdeviceptr pCopies = bc.p, pStart = bs.p, pIndex = bi.p, pOcc = bo.p, pTex = btex.p, pAcc = bacc.p;
        int nOcc = (int)go.size(), accumMode = ns > 1 ? (si == 0 ? 1 : 2) : 0;
        float accumW = 1.f / ns;
        int tileY0 = 0;
        void* args[] = {&srcPtr, &srcPitch, &srcW, &srcH, &dstPtr, &dstPitch, &dstW, &dstH, &pCopies, &pStart, &pIndex,
                        &tilesX, &tileY0, &pOcc, &nOcc, &pTex, &pAcc, &accumMode, &accumW};
        for (; tileY0 < pc.tiles.tilesY; tileY0 += kBandTileRows) {
            if ((tileY0 > 0 || si > 0) && abort && abort()) {
                cu.streamSync(stream);  // the launched bands still read the lists
                return kGpuAborted;
            }
            const int rows = std::min(kBandTileRows, pc.tiles.tilesY - tileY0);
            CUresult r = g_testFail ? 1 : cu.launch(fns.fn, (unsigned)tilesX, (unsigned)rows, 1, 16, 16, 1, 0, stream, args, nullptr);
            // one band at a time: the next abort check comes after this band has run
            if (!r) r = cu.streamSync(stream);
            t_launches++;
            if (r) {
                g_failed = true;
                GpuLog("gpu raster: launch failed (CUresult %d): the fast mode draws on the CPU from now on", (int)r);
                cu.streamSync(stream);
                return kGpuFailed;
            }
        }
    }
    if (ns > 1) {
        CUdeviceptr pAcc = bacc.p, dstPtr = (CUdeviceptr)dst.devPtr;
        int pitch = (int)(dst.rowBytes / 16), w = dst.width, h = dst.height;
        void* a[] = {&pAcc, &dstPtr, &pitch, &w, &h};
        if (cu.launch(fns.finish, (unsigned)((w + 15) / 16), (unsigned)((h + 15) / 16), 1, 16, 16, 1, 0, stream, a, nullptr) ||
            cu.streamSync(stream))
            return g_failed = true, kGpuFailed;
    }
    return kGpuOk;
}

GpuRasterStatus GpuRasterizeOnCpu(void* cuContext, void* cuStream, const GpuImage& src, const GpuImage& dst,
                                  const RasterCopy* copies, int n, double dsX, double dsY,
                                  const std::function<bool()>& abort)
{
    RasterSample one = {const_cast<RasterCopy*>(copies), n, nullptr, 0};
    return GpuRasterizeSamplesOnCpu(cuContext, cuStream, src, dst, &one, 1, dsX, dsY, abort);
}

GpuRasterStatus GpuRasterizeSamplesOnCpu(void* cuContext, void* cuStream, const GpuImage& src, const GpuImage& dst,
                                         const RasterSample* samples, int ns, double dsX, double dsY,
                                         const std::function<bool()>& abort)
{
    const Api& cu = Cuda();
    if (!cu.ok) return kGpuFailed;
    if (!dst.devPtr || dst.width <= 0 || dst.height <= 0) return kGpuOk;
    CtxScope scope((CUcontext)cuContext);
    if (cuContext && !scope.pushed) return kGpuFailed;
    CUstream stream = (CUstream)cuStream;
    if (cu.streamSync(stream)) return kGpuFailed;  // AE's work on src is done
    struct F4 {
        float c[4];
    };
    // src: BGRA (device) -> ARGB (the CPU's 32 bpc pixel)
    std::vector<F4> s;
    const bool haveSrc = src.devPtr && src.width > 0 && src.height > 0;
    if (haveSrc) {
        std::vector<char> raw((size_t)src.rowBytes * src.height);
        if (cu.dtoh(raw.data(), (CUdeviceptr)src.devPtr, raw.size())) return kGpuFailed;
        s.resize((size_t)src.width * src.height);
        for (int y = 0; y < src.height; y++) {
            const F4* row = (const F4*)(raw.data() + (size_t)y * src.rowBytes);
            for (int x = 0; x < src.width; x++) {
                const float* p = row[x].c;
                s[(size_t)y * src.width + x] = {{p[3], p[2], p[1], p[0]}};
            }
        }
    }
    std::vector<F4> d((size_t)dst.width * dst.height);
    RasterImage si = {haveSrc ? s.data() : nullptr, haveSrc ? src.width : 0, haveSrc ? src.height : 0,
                      (long)(src.width * sizeof(F4)), 32, src.originX, src.originY};
    RasterImage di = {d.data(), dst.width, dst.height, (long)(dst.width * sizeof(F4)), 32, dst.originX, dst.originY};
    di.screenShiftX = dst.screenShiftX;
    di.screenShiftY = dst.screenShiftY;
    // the lists as given (copies sorted in place by the rasterizer: copies of them); the 3D layers' textures (the
    // project's bit depth) as 32 bpc floats, the depth of these buffers
    std::vector<std::vector<RasterCopy>> cps;
    std::vector<std::vector<RasterOccluder>> ocs;
    std::map<const void*, std::vector<F4>> asFloat;
    std::vector<RasterSample> ss;
    for (int i = 0; i < ns; i++) {
        cps.emplace_back(samples[i].copies, samples[i].copies + (samples[i].n > 0 ? samples[i].n : 0));
        ocs.emplace_back();
        for (int k = 0; k < samples[i].nOcc; k++) {
            RasterOccluder o = samples[i].occ[k];
            if (o.bpc != 32 && o.data) {
                std::vector<F4>& f = asFloat[o.data];
                if (f.empty()) {
                    f.resize((size_t)o.width * o.height);
                    const float mx = o.bpc == 8 ? 255.f : 32768.f;
                    for (int y = 0; y < o.height; y++)
                        for (int x = 0; x < o.width; x++) {
                            float v[4];
                            if (o.bpc == 8) {
                                const unsigned char* p = (const unsigned char*)o.data + (size_t)y * o.rowBytes + (size_t)x * 4;
                                for (int c = 0; c < 4; c++) v[c] = p[c] / mx;
                            } else {
                                const unsigned short* p = (const unsigned short*)((const char*)o.data + (size_t)y * o.rowBytes) + (size_t)x * 4;
                                for (int c = 0; c < 4; c++) v[c] = p[c] / mx;
                            }
                            f[(size_t)y * o.width + x] = {{v[0], v[1], v[2], v[3]}};
                        }
                }
                o.data = f.data(), o.rowBytes = (long)(o.width * sizeof(F4)), o.bpc = 32;
            }
            ocs.back().push_back(o);
        }
    }
    for (int i = 0; i < ns; i++) ss.push_back({cps[i].data(), (int)cps[i].size(), ocs[i].data(), (int)ocs[i].size()});
    unsigned hw = std::thread::hardware_concurrency();
    if (!RasterizeSamples(si, ss.data(), (int)ss.size(), dsX, dsY, di, hw ? (int)hw : 4, abort)) return kGpuAborted;
    // dst: ARGB -> BGRA rows at the device pitch
    std::vector<char> raw((size_t)dst.rowBytes * dst.height, 0);
    for (int y = 0; y < dst.height; y++) {
        F4* row = (F4*)(raw.data() + (size_t)y * dst.rowBytes);
        for (int x = 0; x < dst.width; x++) {
            const float* p = d[(size_t)y * dst.width + x].c;
            row[x] = {{p[3], p[2], p[1], p[0]}};
        }
    }
    return cu.htod((CUdeviceptr)dst.devPtr, raw.data(), raw.size()) ? kGpuFailed : kGpuOk;
}

// ---- host images (the merge's group textures: AE's CPU worlds)
namespace {

// One context (the device's primary one), one non-blocking stream and grow-only device buffers, used by one
// thread at a time (render threads take turns: the GPU part is short). AE's pixels travel as they are (8 bpc is a
// quarter of the float size) and are converted on the GPU.
struct HostPath {
    std::mutex mu;
    bool tried = false;
    CUcontext ctx = nullptr;
    CUstream stream = nullptr;
    CUdeviceptr rawSrc = 0, fSrc = 0, fDst = 0, rawDst = 0;
    size_t rawSrcCap = 0, fSrcCap = 0, fDstCap = 0, rawDstCap = 0;
};
HostPath g_host;

// The calling thread has the context current.
bool GrowDev(CUdeviceptr* p, size_t* cap, size_t need)
{
    if (*cap >= need && *p) return true;
    if (*p) Cuda().memFree(*p);
    *p = 0, *cap = 0;
    if (Cuda().memAlloc(p, need ? need : 4)) return *p = 0, false;
    *cap = need;
    return true;
}

bool LaunchConvert(CUfunction fn, CUstream stream, void** args, int w, int h)
{
    return Cuda().launch(fn, (unsigned)((w + 15) / 16), (unsigned)((h + 15) / 16), 1, 16, 16, 1, 0, stream, args,
                         nullptr) == 0;
}

}  // namespace

GpuRasterStatus GpuRasterizeHost(const RasterImage& src, const RasterCopy* copies, int n, double dsX, double dsY,
                                 RasterImage& dst, double* msOut)
{
    const Api& cu = Cuda();
    if (!cu.ok || g_failed.load() || !cu.primaryRetain || !cu.streamCreate || !cu.dtohAsync) return kGpuFailed;
    if (!dst.data || dst.width <= 0 || dst.height <= 0) return kGpuFailed;
    std::lock_guard<std::mutex> lk(g_host.mu);
    if (!g_host.tried) {
        g_host.tried = true;
        CUdevice dev = 0;
        if (cu.init(0) || cu.deviceGet(&dev, 0) || cu.primaryRetain(&g_host.ctx, dev)) {
            g_host.ctx = nullptr;
            GpuLog("gpu raster: no context for the merge (the merge draws on the CPU)");
        } else {
            CtxScope scope(g_host.ctx);
            if (!scope.pushed || cu.streamCreate(&g_host.stream, 1 /* CU_STREAM_NON_BLOCKING */)) {
                g_host.ctx = nullptr;
                GpuLog("gpu raster: no stream for the merge (the merge draws on the CPU)");
            }
        }
    }
    if (!g_host.ctx) return kGpuFailed;
    auto now = [] {
        LARGE_INTEGER v;
        QueryPerformanceCounter(&v);
        return v.QuadPart;
    };
    long long t[5];
    t[0] = now();
    CtxScope scope(g_host.ctx);
    if (!scope.pushed) return kGpuFailed;
    const Loaded fns = LoadedFor(g_host.ctx);  // a copy: an entry may be erased by AE's setdown of the same context
    if (!fns.fn || !fns.toF || !fns.fromF) return kGpuFailed;
    const bool haveSrc = src.data && src.width > 0 && src.height > 0 && n > 0;
    const size_t srcRaw = haveSrc ? (size_t)src.rowBytes * src.height : 0;
    const size_t srcF = haveSrc ? (size_t)src.width * src.height * 16 : 0;
    const size_t dstF = (size_t)dst.width * dst.height * 16, dstRaw = (size_t)dst.rowBytes * dst.height;
    if ((haveSrc && (!GrowDev(&g_host.rawSrc, &g_host.rawSrcCap, srcRaw) || !GrowDev(&g_host.fSrc, &g_host.fSrcCap, srcF))) ||
        !GrowDev(&g_host.fDst, &g_host.fDstCap, dstF) || !GrowDev(&g_host.rawDst, &g_host.rawDstCap, dstRaw)) {
        GpuLog("gpu raster: merge buffers not allocated (%zu + %zu bytes): this frame on the CPU", srcRaw + srcF, dstF + dstRaw);
        return kGpuFailed;
    }
    CUstream stream = g_host.stream;
    if (haveSrc) {
        if (cu.htodAsync(g_host.rawSrc, src.data, srcRaw, stream)) return kGpuFailed;
        int pitchB = (int)src.rowBytes, w = src.width, h = src.height, bpc = src.bpc, fPitch = src.width;
        CUdeviceptr in = g_host.rawSrc, out = g_host.fSrc;
        void* a[] = {&in, &pitchB, &w, &h, &bpc, &out, &fPitch};
        if (!LaunchConvert(fns.toF, stream, a, w, h)) return g_failed = true, kGpuFailed;
    }
    cu.streamSync(stream);
    t[1] = now();
    GpuImage gs = {haveSrc ? (void*)g_host.fSrc : nullptr, haveSrc ? src.width : 0, haveSrc ? src.height : 0,
                   (long)(haveSrc ? src.width * 16 : 0), src.originX, src.originY};
    GpuImage gd = {(void*)g_host.fDst, dst.width, dst.height, (long)(dst.width * 16), dst.originX, dst.originY};
    gd.screenShiftX = dst.screenShiftX;
    gd.screenShiftY = dst.screenShiftY;
    GpuRasterStatus st = GpuRasterize(g_host.ctx, stream, gs, gd, copies, haveSrc ? n : 0, dsX, dsY);
    if (st != kGpuOk) return st;
    t[2] = now();
    {
        int fPitch = dst.width, w = dst.width, h = dst.height, bpc = dst.bpc, pitchB = (int)dst.rowBytes;
        CUdeviceptr in = g_host.fDst, out = g_host.rawDst;
        void* a[] = {&in, &fPitch, &w, &h, &bpc, &out, &pitchB};
        if (!LaunchConvert(fns.fromF, stream, a, w, h)) return g_failed = true, kGpuFailed;
    }
    cu.streamSync(stream);
    t[3] = now();
    if (cu.dtohAsync(dst.data, g_host.rawDst, dstRaw, stream) || cu.streamSync(stream)) {
        GpuLog("gpu raster: merge download failed: this frame on the CPU");
        return kGpuFailed;
    }
    t[4] = now();
    LARGE_INTEGER qf;
    QueryPerformanceFrequency(&qf);
    auto ms = [&](int a, int b) { return (t[b] - t[a]) * 1000.0 / qf.QuadPart; };
    if (msOut) *msOut = ms(0, 4);
    static std::atomic<int> logged{0};
    if (++logged <= 12)
        GpuLog("gpu raster: merge %dx%d bpc %d: upload+convert %.1f, draw %.1f, convert %.1f, download %.1f ms", dst.width,
               dst.height, dst.bpc, ms(0, 1), ms(1, 2), ms(2, 3), ms(3, 4));
    return kGpuOk;
}

// ---- AE's span drawing (classic 3D copies drawn by DupliX with AE's arithmetic)
namespace {

struct AeHost {
    std::mutex mu;
    bool tried = false;
    CUcontext ctx = nullptr;
    CUstream stream = nullptr;
    CUmodule mod = nullptr;
    CUfunction fn = nullptr, fnOrdered = nullptr, fnWalk = nullptr, fnTiles = nullptr, fnPixels = nullptr, fnMbuf = nullptr;
    CUdeviceptr tex = 0, rcp = 0, region = 0, rows = 0, states = 0;
    size_t texCap = 0, regionCap = 0, rowsCap = 0, statesCap = 0;
    unsigned long long texKey = ~0ull;
    std::vector<unsigned char> shadow;  // the pixels of the texture on the GPU (host copy)
    int shadowW = 0, shadowH = 0, shadowRb = 0;
    double opaque = 0;  // the share of the texture's texels with alpha 0xFF (chooses the culling)
    float rcpHost[256] = {};
    bool rcpSet = false;
    unsigned char* stage = nullptr;  // pinned: the region on its way to and from the GPU
    size_t stageCap = 0;
};
AeHost g_ae;
// the culling's threshold: the share of opaque texels (AeHost::opaque) from which it is on. Low: where it does not
// help it costs little (Test C's flower, 0 % opaque: 16 -> 24 ms), where it helps it saves hundreds of ms (11/27,
// bigS3271 with a cut-out 1920x1080: 50 % opaque 352 -> 19 ms, 78 % 352 -> 7 ms, 100 % 816 -> 10 ms)
constexpr double kCullOpaque = 0.1;

bool GrowHost(unsigned char** p, size_t* cap, size_t need)
{
    if (*cap >= need && *p) return true;
    if (*p) Cuda().memFreeHost(*p);
    *p = nullptr, *cap = 0;
    void* q = nullptr;
    if (Cuda().memAllocHost(&q, need ? need : 4)) return false;
    *p = (unsigned char*)q, *cap = need;
    return true;
}

// the context, stream and kernels (once; g_ae.mu held)
bool AeInit()
{
    const Api& cu = Cuda();
    if (!g_ae.tried) {
        g_ae.tried = true;
        CUdevice dev = 0;
        if (cu.init(0) || cu.deviceGet(&dev, 0) || cu.primaryRetain(&g_ae.ctx, dev)) {
            g_ae.ctx = nullptr;
        } else {
            CtxScope scope(g_ae.ctx);
            CUresult r = !scope.pushed ? 1 : cu.streamCreate(&g_ae.stream, 1 /* CU_STREAM_NON_BLOCKING */);
            if (!r) r = cu.moduleLoadData(&g_ae.mod, kAeSpanPtx);
            if (!r) r = cu.moduleGetFunction(&g_ae.fn, g_ae.mod, "AeSpanRows");
            if (!r) r = cu.moduleGetFunction(&g_ae.fnOrdered, g_ae.mod, "AeSpanRowsOrdered");
            if (!r && cu.moduleGetFunction(&g_ae.fnWalk, g_ae.mod, "AeSpanWalk")) g_ae.fnWalk = nullptr;
            if (!r && cu.moduleGetFunction(&g_ae.fnTiles, g_ae.mod, "AeSpanTiles")) g_ae.fnTiles = nullptr;
            if (!r && cu.moduleGetFunction(&g_ae.fnPixels, g_ae.mod, "AeSpanPixels")) g_ae.fnPixels = nullptr;
            if (!r && cu.moduleGetFunction(&g_ae.fnMbuf, g_ae.mod, "AeMbufSpans")) g_ae.fnMbuf = nullptr;
            if (r) {
                GpuLog("gpu ae span: not available (CUresult %d): copies drawn on the CPU", (int)r);
                g_ae.ctx = nullptr;
            }
        }
    }
    return g_ae.ctx != nullptr;
}
// the job's texture on the GPU (uploaded unless its key or its pixels are those there already; g_ae.mu held, the
// context current). *texMs: the time it took
bool AeTexture(const GpuAeSpanJob& j, double* texMs)
{
    const Api& cu = Cuda();
    const size_t texBytes = (size_t)j.tex.rowbytes * j.tex.height;
    if (g_ae.texKey != j.texKey || !g_ae.tex) {
        LARGE_INTEGER qf, ta, tb;
        QueryPerformanceFrequency(&qf);
        QueryPerformanceCounter(&ta);
        // the same pixels as the texture on the GPU (the copies of one layer share one texture): no upload
        // (each row's pixels only: the padding after them differs between textures and is never read)
        bool same = g_ae.tex && g_ae.shadow.size() == texBytes && g_ae.shadowW == j.tex.width &&
                    g_ae.shadowH == j.tex.height && g_ae.shadowRb == j.tex.rowbytes;
        for (int y = 0; same && y < j.tex.height; y++)
            same = !std::memcmp(g_ae.shadow.data() + (size_t)y * j.tex.rowbytes, j.tex.data + (size_t)y * j.tex.rowbytes,
                                (size_t)j.tex.width * 4);
        if (!same) {
            if (!GrowDev(&g_ae.tex, &g_ae.texCap, texBytes) || cu.htod(g_ae.tex, j.tex.data, texBytes)) {
                g_ae.texKey = ~0ull;
                g_ae.shadow.clear();
                return false;
            }
            g_ae.shadow.assign(j.tex.data, j.tex.data + texBytes);
            g_ae.shadowW = j.tex.width, g_ae.shadowH = j.tex.height, g_ae.shadowRb = j.tex.rowbytes;
            long long nOpaque = 0;
            for (int y = 0; y < j.tex.height; y++) {
                const unsigned char* p = j.tex.data + (size_t)y * j.tex.rowbytes;
                for (int x = 0; x < j.tex.width; x++) nOpaque += p[4 * (size_t)x] == 0xFF;
            }
            g_ae.opaque = j.tex.width > 0 && j.tex.height > 0 ? (double)nOpaque / ((double)j.tex.width * j.tex.height) : 0;
            static std::atomic<int> logged{0};
            if (++logged <= 8) GpuLog("gpu ae span: texture %dx%d, %.1f%% opaque", j.tex.width, j.tex.height, 100.0 * g_ae.opaque);
        }
        g_ae.texKey = j.texKey;
        QueryPerformanceCounter(&tb);
        if (texMs) *texMs = (double)(tb.QuadPart - ta.QuadPart) * 1000.0 / (double)qf.QuadPart;
    }
    return true;
}

}  // namespace

namespace {
bool AeSpansImpl(const GpuAeSpanJob* jobs, int nJobs, double* msOut, GpuAeSpanTimes* times);
}
bool GpuAeSpans(const GpuAeSpanJob& j, double* msOut, GpuAeSpanTimes* times) { return AeSpansImpl(&j, 1, msOut, times); }
// DUPLIX_BATCH_DUMP=<file> (tests): the first batch of 1000 jobs or more is written to the file (the texture, the
// table, every job's core and rows) for tests/gpu to replay without AE
void DumpBatch(const GpuAeSpanJob* jobs, int n)
{
    static std::atomic<bool> done{false};
    char path[MAX_PATH] = {0};
    if (n < 1000 || done.load() || GetEnvironmentVariableA("DUPLIX_BATCH_DUMP", path, sizeof(path)) <= 0) return;
    long long spans = 0;
    for (int q = 0; q < n; q++) spans += jobs[q].nRows;
    if (spans < 100000) return;  // a full frame's batch (AE draws a viewer frame at a lower resolution first)
    if (done.exchange(true)) return;
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    const AeTex8& t = jobs[0].tex;
    const int hdr[4] = {n, t.width, t.height, t.rowbytes};
    fwrite(hdr, sizeof(hdr), 1, f);
    fwrite(t.data, 1, (size_t)t.rowbytes * t.height, f);
    fwrite(jobs[0].rcp, sizeof(float), 256, f);
    for (int q = 0; q < n; q++) {
        fwrite(&jobs[q].core, sizeof(AeSpanCore), 1, f);
        fwrite(&jobs[q].nRows, sizeof(int), 1, f);
        fwrite(jobs[q].rows, sizeof(int), 3 * (size_t)jobs[q].nRows, f);
    }
    fclose(f);
    GpuLog("gpu ae span: batch of %d jobs written to %s", n, path);
}
bool GpuAeSpansBatch(const GpuAeSpanJob* jobs, int n, double* msOut)
{
    DumpBatch(jobs, n);
    return n > 0 && AeSpansImpl(jobs, n, msOut, nullptr);
}
namespace {
bool AeSpansImpl(const GpuAeSpanJob* jobs, int nJobs, double* msOut, GpuAeSpanTimes* times)
{
    const GpuAeSpanJob& j = jobs[0];
    LARGE_INTEGER qf;
    QueryPerformanceFrequency(&qf);
    auto nowMs = [&]() {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return (double)t.QuadPart * 1000.0 / (double)qf.QuadPart;
    };
    const Api& cu = Cuda();
    if (!cu.ok || g_failed.load() || !cu.primaryRetain || !cu.streamCreate || !cu.dtohAsync || !cu.memAllocHost) return false;
    if (j.nRows <= 0 || !j.target || !j.tex.data) return false;
    LARGE_INTEGER t0;
    QueryPerformanceCounter(&t0);
    std::lock_guard<std::mutex> lk(g_ae.mu);
    if (!AeInit()) return false;
    CtxScope scope(g_ae.ctx);
    if (!scope.pushed) return false;
    CUstream st = g_ae.stream;
    const GpuAeSpanJob* js = jobs;
    const int nj = nJobs;
    // one target, one texture, one table for all the jobs (else the caller draws them one by one)
    for (int q = 1; q < nj; q++)
        if (js[q].target != j.target || js[q].targetRowbytes != j.targetRowbytes || js[q].tex.width != j.tex.width ||
            js[q].tex.height != j.tex.height || js[q].tex.rowbytes != j.tex.rowbytes || std::memcmp(js[q].rcp, j.rcp, 256 * sizeof(float)))
            return false;
    for (int q = 1; q < nj; q++)
        if (js[q].tex.data != j.tex.data)
            for (int y = 0; y < j.tex.height; y++)
                if (std::memcmp(js[q].tex.data + (size_t)y * j.tex.rowbytes, j.tex.data + (size_t)y * j.tex.rowbytes,
                                (size_t)j.tex.width * 4))
                    return false;
    const double hp0 = nowMs();
    // every row span of every job grouped by target row (a counting sort by y: within a row, the jobs' order = AE's)
    struct Seg {
        int y, x0, x1, off;
    };
    int yMin = INT_MAX, yMax = INT_MIN;
    size_t allRows = 0;
    for (int q = 0; q < nj; q++)
        for (int i = 0; i < js[q].nRows; i++) {
            const int* r = js[q].rows + 3 * i;
            if (r[2] <= r[1]) continue;
            yMin = std::min(yMin, r[0]), yMax = std::max(yMax, r[0]);
            allRows++;
        }
    if (!allRows) return true;  // nothing to draw
    const int nY = yMax - yMin + 1;
    std::vector<int> start((size_t)nY + 1, 0);
    for (int q = 0; q < nj; q++)
        for (int i = 0; i < js[q].nRows; i++) {
            const int* r = js[q].rows + 3 * i;
            if (r[2] > r[1]) start[(size_t)(r[0] - yMin) + 1]++;
        }
    for (int k = 0; k < nY; k++) start[(size_t)k + 1] += start[k];
    // (y, x0, x1, segment x, segment offset, job, first kept state, 0) per span (ae_span.cu)
    std::vector<int> packed(allRows * 8);
    {
        std::vector<int> fill(start.begin(), start.end() - 1);
        for (int q = 0; q < nj; q++)
            for (int i = 0; i < js[q].nRows; i++) {
                const int* r = js[q].rows + 3 * i;
                if (r[2] <= r[1]) continue;
                int* o = &packed[(size_t)fill[r[0] - yMin]++ * 8];
                o[0] = r[0], o[1] = r[1], o[2] = r[2], o[3] = 0, o[4] = 0, o[5] = q, o[6] = 0, o[7] = 0;
            }
    }
    const double hp1 = nowMs();
    // the target's touched pixels: each row's spans merged into segments, packed one after another; a block per row
    // rows on several threads (each its own segments), then the offsets in row order, then the spans' segments
    std::vector<std::vector<Seg>> rowSegs((size_t)nY);
    auto mergeRows = [&](int k0, int k1) {
        std::vector<std::pair<int, int>> iv;
        for (int k = k0; k < k1; k++) {
            const int a = start[k], b = start[(size_t)k + 1];
            if (a == b) continue;
            iv.clear();
            for (int e = a; e < b; e++) iv.push_back({packed[(size_t)e * 8 + 1], packed[(size_t)e * 8 + 2]});
            std::sort(iv.begin(), iv.end());
            std::vector<Seg>& rs = rowSegs[k];
            for (const auto& v : iv) {
                if (!rs.empty() && v.first <= rs.back().x1) rs.back().x1 = std::max(rs.back().x1, v.second);
                else rs.push_back({k + yMin, v.first, v.second, 0});
            }
        }
    };
    const int nth = allRows >= 20000 ? std::max(1, std::min(8, (int)std::thread::hardware_concurrency())) : 1;
    auto parallel = [&](auto&& f) {
        if (nth == 1) return f(0, nY);
        std::vector<std::thread> ts;
        for (int t = 1; t < nth; t++) ts.emplace_back(f, nY * t / nth, nY * (t + 1) / nth);
        f(0, nY / nth);
        for (std::thread& t : ts) t.join();
    };
    parallel(mergeRows);
    std::vector<Seg> segs;
    std::vector<int> gStart;
    size_t regionBytes = 0;
    for (int k = 0; k < nY; k++) {
        if (start[k] == start[(size_t)k + 1]) continue;
        gStart.push_back(start[k]);
        for (Seg& sg : rowSegs[k]) sg.off = (int)regionBytes, regionBytes += (size_t)(sg.x1 - sg.x0) * 4, segs.push_back(sg);
    }
    parallel([&](int k0, int k1) {
        for (int k = k0; k < k1; k++) {
            const std::vector<Seg>& rs = rowSegs[k];
            for (int e = start[k]; e < start[(size_t)k + 1]; e++) {
                int* o = &packed[(size_t)e * 8];
                // the row's segment starting at or before x0 holds the span
                size_t lo = 0, hi = rs.size();
                while (hi - lo > 1) {
                    const size_t mid = (lo + hi) / 2;
                    if (rs[mid].x0 <= o[1]) lo = mid;
                    else hi = mid;
                }
                o[3] = rs[lo].x0, o[4] = rs[lo].off;
            }
        }
    });
    const double hp2 = nowMs();
    const int nGroups = (int)gStart.size();
    gStart.push_back((int)allRows);
    // the tiled drawing: each span's kept states (every x0 < x < x1 with x % 8 == 0) and each row's x range
    constexpr int kTile = 8;  // AE_TILE
    long long nStates = 0;
    for (size_t e = 0; e < allRows; e++) {
        int* o = &packed[e * 8];
        o[6] = (int)nStates;
        nStates += (o[2] - 1) / kTile - o[1] / kTile;
    }
    std::vector<int> gSpan((size_t)nGroups * 2);
    for (int g = 0; g < nGroups; g++) {
        int x0 = INT_MAX, x1 = INT_MIN;
        for (int e = gStart[g]; e < gStart[(size_t)g + 1]; e++) x0 = std::min(x0, packed[(size_t)e * 8 + 1]), x1 = std::max(x1, packed[(size_t)e * 8 + 2]);
        gSpan[2 * (size_t)g] = x0, gSpan[2 * (size_t)g + 1] = x1;
    }
    std::vector<AeSpanCore> cores((size_t)nj);
    for (int q = 0; q < nj; q++) cores[q] = js[q].core;
    const size_t rowsBytes = packed.size() * 4, coresBytes = cores.size() * sizeof(AeSpanCore),
                 gBytes = gStart.size() * 4 + gSpan.size() * 4;
    const size_t texBytes = (size_t)j.tex.rowbytes * j.tex.height;
    if (!GrowDev(&g_ae.region, &g_ae.regionCap, regionBytes) || !GrowDev(&g_ae.states, &g_ae.statesCap, (size_t)nStates * 24 + 8) ||
        !GrowDev(&g_ae.rows, &g_ae.rowsCap, rowsBytes + coresBytes + gBytes) ||
        !GrowHost(&g_ae.stage, &g_ae.stageCap, regionBytes + rowsBytes + coresBytes + gBytes)) {
        GpuLog("gpu ae span: buffers not allocated (%zu bytes): this copy on the CPU", regionBytes);
        return false;
    }
    if (times) times->regionPx = (long long)(regionBytes / 4);
    if (GetEnvironmentVariableA("DUPLIX_GPU_KTIME", nullptr, 0) > 0)
        GpuLog("gpu ae span host: checks %.2f, sort %.2f, segments %.2f, states and buffers %.2f ms", hp0 - (double)t0.QuadPart * 1000.0 / (double)qf.QuadPart, hp1 - hp0, hp2 - hp1, nowMs() - hp2);
    {
        double texMs = 0;
        if (!AeTexture(j, &texMs)) return false;
        if (times) times->texMs = texMs;
    }
    if (!g_ae.rcpSet || std::memcmp(g_ae.rcpHost, j.rcp, sizeof(g_ae.rcpHost))) {
        if (!g_ae.rcp && cu.memAlloc(&g_ae.rcp, sizeof(g_ae.rcpHost))) return false;
        if (cu.htod(g_ae.rcp, j.rcp, sizeof(g_ae.rcpHost))) return false;
        std::memcpy(g_ae.rcpHost, j.rcp, sizeof(g_ae.rcpHost));
        g_ae.rcpSet = true;
    }
    // the region and the rows into pinned memory, then one copy each way
    const double tsA = nowMs();
    for (const Seg& sg : segs)
        std::memcpy(g_ae.stage + sg.off, j.target + (ptrdiff_t)sg.y * j.targetRowbytes + 4 * (ptrdiff_t)sg.x0,
                    (size_t)(sg.x1 - sg.x0) * 4);
    std::memcpy(g_ae.stage + regionBytes, packed.data(), rowsBytes);
    std::memcpy(g_ae.stage + regionBytes + rowsBytes, cores.data(), coresBytes);
    std::memcpy(g_ae.stage + regionBytes + rowsBytes + coresBytes, gStart.data(), gStart.size() * 4);
    std::memcpy(g_ae.stage + regionBytes + rowsBytes + coresBytes + gStart.size() * 4, gSpan.data(), gSpan.size() * 4);
    const double tg = nowMs();
    if (cu.htodAsync(g_ae.region, g_ae.stage, regionBytes, st) ||
        cu.htodAsync(g_ae.rows, g_ae.stage + regionBytes, rowsBytes + coresBytes + gBytes, st))
        return false;
    // the tiled drawing (a thread per span walks it, then a thread per 8 pixels of a row draws them, every span in
    // order), or DUPLIX_GPU_TILES=0: a block per target row, its spans one after another
    {
        static const bool s_tiles = [] {
            char v[4] = {0};
            return !(GetEnvironmentVariableA("DUPLIX_GPU_TILES", v, sizeof(v)) > 0 && v[0] == '0');
        }();
        CUdeviceptr coresD = g_ae.rows + rowsBytes, texD = g_ae.tex, rcpD = g_ae.rcp, regD = g_ae.region, rowsD = g_ae.rows,
                    gD = g_ae.rows + rowsBytes + coresBytes, gsD = gD + gStart.size() * 4, stD = g_ae.states;
        int texRb = j.tex.rowbytes, texW = j.tex.width, texH = j.tex.height, n = nGroups, ns = (int)allRows;
        CUresult lr = (CUresult)0;
        if (s_tiles && g_ae.fnWalk && g_ae.fnTiles) {
            // DUPLIX_GPU_KTIME=1 (diagnostics): each step waited for and timed
            static const bool s_kt = GetEnvironmentVariableA("DUPLIX_GPU_KTIME", nullptr, 0) > 0;
            const double k0 = s_kt && !cu.streamSync(st) ? nowMs() : 0;
            void* wargs[] = {&coresD, &rowsD, &ns, &stD};
            lr = cu.launch(g_ae.fnWalk, (unsigned)((ns + 127) / 128), 1, 1, 128, 1, 1, 0, st, wargs, nullptr);
            const double k1 = s_kt && !cu.streamSync(st) ? nowMs() : 0;
            // culling of the pixels covered by a later opaque span (exact: the same pixels either way): on for a
            // mostly opaque texture (a photo: one sample where hundreds of copies overlap; 11/27, 1920x1080 x 3271
            // copies 816 -> 10 ms), off for one with soft edges (AE's averaging seldom reaches 0xFF there, and the
            // backward pass only costs: Test C's flower 15 -> 24 ms). DUPLIX_GPU_CULL=0 / 1 forces it off / on
            // (diagnostics: 2 = no pixel drawn, only the spans' steps; 3 = both)
            static const int s_cull = [] {
                char v[4] = {0};
                return GetEnvironmentVariableA("DUPLIX_GPU_CULL", v, sizeof(v)) > 0 ? atoi(v) : -1;
            }();
            int cull = s_cull >= 0 ? s_cull : (g_ae.opaque >= kCullOpaque ? 1 : 0);
            // the tiles' span sets: the largest row's (words), at most 4096 words (16 KB; larger rows check every span)
            int bitsWords = 0;
            for (int q = 0; q < nGroups; q++) {
                const int w = (gStart[(size_t)q + 1] - gStart[q] + 31) / 32, t = (gSpan[2 * (size_t)q + 1] - 1) / 8 - gSpan[2 * (size_t)q] / 8 + 1;
                if ((long long)w * t <= 4096) bitsWords = std::max(bitsWords, w * t);
            }
            void* targs[] = {&coresD, &texD, &texRb, &texW, &texH, &rcpD, &regD, &rowsD, &gD, &gsD, &n, &stD, &cull, &bitsWords};
            // a thread per pixel (AeSpanPixels), or DUPLIX_GPU_PIXELS=0: per 8 pixels (AeSpanTiles). The same pixels;
            // 11/27 in the viewer: a 1920x1080 image shrunk to 217 px, 380 single copies 656 -> 268 ms a frame;
            // Test C's flower, 3271 copies in a group: the GPU 16 -> 19 ms
            static const int s_pixels = [] {
                char v[4] = {0};
                return GetEnvironmentVariableA("DUPLIX_GPU_PIXELS", v, sizeof(v)) > 0 ? atoi(v) : 1;
            }();
            const bool pixels = g_ae.fnPixels && s_pixels != 0;
            if (!lr)
                lr = cu.launch(pixels ? g_ae.fnPixels : g_ae.fnTiles, (unsigned)n, 1, 1, pixels ? 128 : 64, 1, 1,
                               (unsigned)bitsWords * 4, st, targs, nullptr);
            if (s_kt && !cu.streamSync(st)) GpuLog("gpu ae span: upload %.2f, walk %.2f, tiles %.2f ms", k0 - tg, k1 - k0, nowMs() - k1);
        } else {
            void* args[] = {&coresD, &texD, &texRb, &texW, &texH, &rcpD, &regD, &rowsD, &gD, &n};
            lr = cu.launch(g_ae.fnOrdered, (unsigned)n, 1, 1, 64, 1, 1, 0, st, args, nullptr);
        }
        if (lr) {
            g_failed = true;
            GpuLog("gpu ae span: launch failed: copies drawn on the CPU from now on");
            return false;
        }
    }
    if (cu.dtohAsync(g_ae.stage, g_ae.region, regionBytes, st) || cu.streamSync(st)) {
        g_failed = true;
        GpuLog("gpu ae span: the kernel failed: copies drawn on the CPU from now on");
        return false;
    }
    const double tsB = nowMs();
    for (const Seg& sg : segs)
        std::memcpy(j.target + (ptrdiff_t)sg.y * j.targetRowbytes + 4 * (ptrdiff_t)sg.x0, g_ae.stage + sg.off,
                    (size_t)(sg.x1 - sg.x0) * 4);
    if (times) times->gpuMs = tsB - tg, times->stageMs = (tg - tsA) + (nowMs() - tsB);
    if (nj > 1) {
        static std::atomic<int> logged{0};
        if (++logged <= 12) {
            LARGE_INTEGER tq;
            QueryPerformanceCounter(&tq);
            GpuLog("gpu ae span batch: %d jobs %d target rows %zu spans %zu segments %.0f KB: before staging %.2f, staging %.2f, "
                   "gpu %.2f, back %.2f ms",
                   nj, nGroups, allRows, segs.size(), regionBytes / 1024.0, tsA - (double)t0.QuadPart * 1000.0 / (double)qf.QuadPart,
                   tg - tsA, tsB - tg, nowMs() - tsB);
        }
    }
    if (msOut) {
        LARGE_INTEGER t1, f;
        QueryPerformanceCounter(&t1);
        QueryPerformanceFrequency(&f);
        *msOut = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart;
    }
    return true;
}
}  // namespace

bool GpuAeMbufSpans(const GpuAeSpanJob* jobs, int nJobs, unsigned char* col, float* depth, double* msOut)
{
    const Api& cu = Cuda();
    if (!cu.ok || g_failed.load() || !cu.primaryRetain || !cu.streamCreate || !cu.dtohAsync || !cu.memAllocHost) return false;
    if (nJobs <= 0 || !jobs[0].tex.data) return false;
    const GpuAeSpanJob& j = jobs[0];
    // one texture for all the jobs (the same size; the caller gives the same pixels)
    for (int q = 1; q < nJobs; q++)
        if (jobs[q].tex.width != j.tex.width || jobs[q].tex.height != j.tex.height || jobs[q].tex.rowbytes != j.tex.rowbytes)
            return false;
    LARGE_INTEGER qf, t0;
    QueryPerformanceFrequency(&qf);
    QueryPerformanceCounter(&t0);
    // (y, x0, x1, 0, the span's first pixel in col / depth, its job, its first kept state, 0) per span (ae_span.cu)
    std::vector<int> packed;
    long long px = 0, nStates = 0;
    for (int q = 0; q < nJobs; q++)
        for (int i = 0; i < jobs[q].nRows; i++) {
            const int* r = jobs[q].rows + 3 * i;
            if (r[2] <= r[1]) continue;
            const int o[8] = {r[0], r[1], r[2], 0, (int)px, q, (int)nStates, 0};
            packed.insert(packed.end(), o, o + 8);
            px += r[2] - r[1], nStates += (r[2] - 1) / 8 - r[1] / 8;
        }
    if (packed.empty()) return true;
    std::lock_guard<std::mutex> lk(g_ae.mu);
    if (!AeInit() || !g_ae.fnWalk || !g_ae.fnMbuf) return false;
    CtxScope scope(g_ae.ctx);
    if (!scope.pushed || !AeTexture(j, nullptr)) return false;
    CUstream st = g_ae.stream;
    const size_t rowsBytes = packed.size() * 4, coreBytes = sizeof(AeSpanCore) * (size_t)nJobs, outBytes = (size_t)px * 8;
    if (!GrowDev(&g_ae.region, &g_ae.regionCap, outBytes) || !GrowDev(&g_ae.states, &g_ae.statesCap, (size_t)nStates * 24 + 8) ||
        !GrowDev(&g_ae.rows, &g_ae.rowsCap, rowsBytes + coreBytes) ||
        !GrowHost(&g_ae.stage, &g_ae.stageCap, std::max(outBytes, rowsBytes + coreBytes)))
        return false;
    std::memcpy(g_ae.stage, packed.data(), rowsBytes);
    for (int q = 0; q < nJobs; q++) std::memcpy(g_ae.stage + rowsBytes + sizeof(AeSpanCore) * (size_t)q, &jobs[q].core, sizeof(AeSpanCore));
    if (cu.htodAsync(g_ae.rows, g_ae.stage, rowsBytes + coreBytes, st)) return false;
    CUdeviceptr coresD = g_ae.rows + rowsBytes, texD = g_ae.tex, rowsD = g_ae.rows, stD = g_ae.states, colD = g_ae.region,
                depD = g_ae.region + (size_t)px * 4;
    int texRb = j.tex.rowbytes, texW = j.tex.width, texH = j.tex.height, ns = (int)(packed.size() / 8);
    void* wargs[] = {&coresD, &rowsD, &ns, &stD};
    CUresult lr = cu.launch(g_ae.fnWalk, (unsigned)((ns + 127) / 128), 1, 1, 128, 1, 1, 0, st, wargs, nullptr);
    void* margs[] = {&coresD, &texD, &texRb, &texW, &texH, &colD, &depD, &rowsD, &ns, &stD};
    if (!lr) lr = cu.launch(g_ae.fnMbuf, (unsigned)ns, 1, 1, 64, 1, 1, 0, st, margs, nullptr);
    if (lr) {
        g_failed = true;
        GpuLog("gpu ae mbuf: launch failed: copies drawn on the CPU from now on");
        return false;
    }
    if (cu.dtohAsync(g_ae.stage, g_ae.region, outBytes, st) || cu.streamSync(st)) {
        g_failed = true;
        GpuLog("gpu ae mbuf: the kernel failed: copies drawn on the CPU from now on");
        return false;
    }
    std::memcpy(col, g_ae.stage, (size_t)px * 4);
    std::memcpy(depth, g_ae.stage + (size_t)px * 4, (size_t)px * 4);
    if (msOut) {
        LARGE_INTEGER t1;
        QueryPerformanceCounter(&t1);
        *msOut = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)qf.QuadPart;
    }
    return true;
}

namespace cu {
bool Init() { return Cuda().ok && Cuda().init(0) == 0; }
void* CreateContext()
{
    CUdevice dev = 0;
    CUcontext ctx = nullptr;
    if (Cuda().deviceGet(&dev, 0) || Cuda().ctxCreate(&ctx, 0, dev)) return nullptr;
    return ctx;  // current on this thread
}
void DestroyContext(void* ctx)
{
    if (ctx) Cuda().ctxDestroy((CUcontext)ctx);
}
void* Alloc(size_t bytes)
{
    CUdeviceptr p = 0;
    return Cuda().memAlloc(&p, bytes) ? nullptr : (void*)p;
}
void Free(void* p)
{
    if (p) Cuda().memFree((CUdeviceptr)p);
}
bool Upload(void* dev, const void* host, size_t bytes) { return Cuda().htod((CUdeviceptr)dev, host, bytes) == 0; }
bool Download(void* host, const void* dev, size_t bytes) { return Cuda().dtoh(host, (CUdeviceptr)dev, bytes) == 0; }
}  // namespace cu

}  // namespace rnd
