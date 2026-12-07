// DupliX 2: Hidden by 3D Layers' textures (dx2_occ.h). As DupliX's bee_hooks.cpp (HookTex / OccKeep), the texture
// entry points only.
#include "v2/dx2_occ.h"

#include <Windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include "hook/bee_abi.h"

namespace dx2 {

void Log(const char* fmt, ...);

namespace {

namespace bee = rnd::bee;

typedef int (*TexFn)(void*, void*, unsigned, double*, double*, void**, double*);
typedef int (*TexRcFn)(void*, void*, unsigned, short, double*, double*, void*, void*, void**, double*);
typedef int (*LayerGetIdFn)(const void*);
typedef const void* (*LayerGetCompFn)(const void*);
typedef const int& (*ItemGetIdFn)(const void*);

TexFn g_nextTex = nullptr;      // what the entry point held before (AE's, or DupliX's replacement)
TexRcFn g_nextTexRc = nullptr;
LayerGetIdFn g_layerGetId = nullptr;
LayerGetCompFn g_layerGetComp = nullptr;
ItemGetIdFn g_itemGetId = nullptr;
SPBasicSuite* g_occPica = nullptr;
AEGP_PluginID g_occPluginId = 0;
std::atomic<bool> g_on{false};

thread_local bool t_capture = false;
thread_local OccFrame t_frame;  // the frame t_capture keeps for
thread_local std::vector<OccTexture> t_kept;

AEGP_WorldSuite3* WorldSuite()
{
    static AEGP_WorldSuite3* ws = nullptr;
    static std::once_flag once;
    std::call_once(once, [] {
        if (g_occPica && g_occPica->AcquireSuite(kAEGPWorldSuite, kAEGPWorldSuiteVersion3, (const void**)&ws)) ws = nullptr;
    });
    return ws;
}

// a new world with src's pixels (null on failure)
AEGP_WorldH CopyOfWorld(AEGP_WorldH src)
{
    AEGP_WorldSuite3* ws = WorldSuite();
    if (!ws || !src) return nullptr;
    AEGP_WorldType type = AEGP_WorldType_NONE;
    A_long w = 0, h = 0;
    A_u_long rb = 0, orb = 0;
    if (ws->AEGP_GetType(src, &type) || ws->AEGP_GetSize(src, &w, &h) || ws->AEGP_GetRowBytes(src, &rb) || w <= 0 || h <= 0)
        return nullptr;
    const int bpp = type == AEGP_WorldType_8 ? 4 : type == AEGP_WorldType_16 ? 8 : type == AEGP_WorldType_32 ? 16 : 0;
    if (!bpp) return nullptr;
    AEGP_WorldH out = nullptr;
    if (ws->AEGP_New(g_occPluginId, type, w, h, &out) || !out) return nullptr;
    auto base = [&](AEGP_WorldH wh) -> unsigned char* {
        if (type == AEGP_WorldType_8) {
            PF_Pixel8* p = nullptr;
            return ws->AEGP_GetBaseAddr8(wh, &p) ? nullptr : (unsigned char*)p;
        }
        if (type == AEGP_WorldType_16) {
            PF_Pixel16* p = nullptr;
            return ws->AEGP_GetBaseAddr16(wh, &p) ? nullptr : (unsigned char*)p;
        }
        PF_PixelFloat* p = nullptr;
        return ws->AEGP_GetBaseAddr32(wh, &p) ? nullptr : (unsigned char*)p;
    };
    const unsigned char* s = base(src);
    unsigned char* d = base(out);
    if (!s || !d || ws->AEGP_GetRowBytes(out, &orb)) {
        ws->AEGP_Dispose(out);
        return nullptr;
    }
    for (A_long y = 0; y < h; y++) std::memcpy(d + (size_t)y * orb, s + (size_t)y * rb, (size_t)w * bpp);
    return out;
}

// a layer's own texture (not a sub-layer's) while a render of this effect on this thread wants them
void Keep(void* trace, void** world, const double* m3)
{
    if (OccTrace() && trace) {
        char* tv = *(char**)((char*)trace + bee::kTraceArtLayer);
        const void* tl = tv ? *(void**)(tv + bee::kArtLayerToLayer) : nullptr;
        const void* tc = tl ? g_layerGetComp(tl) : nullptr;
        Log("occ trace: texture layer %d comp %d sub %d world %d capture %d thread %lu", tl ? g_layerGetId(tl) : -1,
            tc ? g_itemGetId(tc) : -1, tv ? *(int*)(tv + bee::kArtLayerToSubIndex) : -9, (int)(world && *world), (int)t_capture,
            GetCurrentThreadId());
    }
    if (!t_capture || !trace || !world || !*world || !m3) return;
    char* v = *(char**)((char*)trace + bee::kTraceArtLayer);
    const void* layer = v ? *(void**)(v + bee::kArtLayerToLayer) : nullptr;
    if (!layer || *(int*)(v + bee::kArtLayerToSubIndex) >= 0) return;
    const void* comp = g_layerGetComp(layer);
    if (!comp) return;
    OccTexture t;
    t.compItemId = g_itemGetId(comp), t.layerId = g_layerGetId(layer);
    std::memcpy(t.m3, m3, sizeof(t.m3));
    t.world = CopyOfWorld((AEGP_WorldH)*world);
    if (!t.world) return;
    for (OccTexture& x : t_kept)
        if (x.layerId == t.layerId && x.compItemId == t.compItemId) {  // asked again (motion blur, ...): the last
            AEGP_WorldSuite3* ws = WorldSuite();
            if (ws && x.world) ws->AEGP_Dispose(x.world);
            x = t;
            return;
        }
    t_kept.push_back(t);
    // AE took this layer's frame from its cache (no SmartRender to take them): stop keeping until the next PreRender
    if (t_kept.size() >= 64) {
        OccDispose(t_kept);
        t_capture = false;
    }
}

void TraceEnter(void* trace)
{
    if (!OccTrace() || !trace) return;
    char* tv = *(char**)((char*)trace + bee::kTraceArtLayer);
    const void* tl = tv ? *(void**)(tv + bee::kArtLayerToLayer) : nullptr;
    Log("occ trace: texture enter layer %d capture %d thread %lu", tl ? g_layerGetId(tl) : -1, (int)t_capture, GetCurrentThreadId());
}

int HookTex(void* ctx, void* trace, unsigned u, double* v2, double* rect, void** world, double* m3)
{
    TraceEnter(trace);
    const int r = g_nextTex(ctx, trace, u, v2, rect, world, m3);
    if (!r) Keep(trace, world, m3);
    return r;
}

int HookTexRc(void* ctx, void* trace, unsigned u, short sh, double* v2, double* rect, void* opts, void* mrect, void** world,
              double* m3)
{
    TraceEnter(trace);
    const int r = g_nextTexRc(ctx, trace, u, sh, v2, rect, opts, mrect, world, m3);
    if (!r) Keep(trace, world, m3);
    return r;
}

void** FindImportSlot(HMODULE mod, const char* dll, const char* name)
{
    auto base = (unsigned char*)mod;
    auto dos = (IMAGE_DOS_HEADER*)base;
    auto nt = (IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; d++) {
        if (_stricmp((const char*)(base + d->Name), dll)) continue;
        auto names = (IMAGE_THUNK_DATA64*)(base + d->OriginalFirstThunk);
        auto iat = (IMAGE_THUNK_DATA64*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, iat++) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            auto ibn = (IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData);
            if (!std::strcmp((const char*)ibn->Name, name)) return (void**)&iat->u1.Function;
        }
    }
    return nullptr;
}

bool WritePtr(void** where, void* value)
{
    DWORD old = 0;
    if (!VirtualProtect(where, sizeof(void*), PAGE_READWRITE, &old)) return false;
    *where = value;
    VirtualProtect(where, sizeof(void*), old, &old);
    return true;
}

}  // namespace

bool InstallOccHooks(SPBasicSuite* pica, AEGP_PluginID pluginId)
{
    if (g_on) return true;
    g_occPica = pica, g_occPluginId = pluginId;
    HMODULE beeDll = GetModuleHandleA("BEE.dll");
    HMODULE drv = GetModuleHandleA(bee::kAEGPDriverModule);
    if (!beeDll || !drv) {
        Log("occ: BEE.dll %p, AEGPDriver %p: Hidden by 3D Layers is off", (void*)beeDll, (void*)drv);
        return false;
    }
    g_layerGetId = (LayerGetIdFn)GetProcAddress(beeDll, bee::kLayerGetID);
    g_layerGetComp = (LayerGetCompFn)GetProcAddress(beeDll, bee::kLayerGetParentComp);
    g_itemGetId = (ItemGetIdFn)GetProcAddress(beeDll, bee::kItemGetID);
    void** t1 = FindImportSlot(drv, "BEE.dll", bee::kRenderTextureForArtisan);
    void** t2 = FindImportSlot(drv, "BEE.dll", bee::kRenderTextureForArtisanWithReceipt);
    if (!g_layerGetId || !g_layerGetComp || !g_itemGetId || !t1 || !t2) {
        Log("occ: helpers %d, entry points %p %p: Hidden by 3D Layers is off", (int)(g_layerGetId && g_layerGetComp && g_itemGetId),
            (void*)t1, (void*)t2);
        return false;
    }
    // what is there now (AE's, or DupliX's replacement when DupliX was set up first): called in turn
    g_nextTex = (TexFn)*t1;
    g_nextTexRc = (TexRcFn)*t2;
    const bool ok = WritePtr(t1, (void*)&HookTex) && WritePtr(t2, (void*)&HookTexRc);
    g_on = ok;
    Log("occ: texture entry points %s (before: %p %p)", ok ? "replaced" : "NOT replaced", (void*)g_nextTex, (void*)g_nextTexRc);
    return ok;
}

bool OccHooksOn() { return g_on; }

bool OccTrace()
{
    static const bool on = GetEnvironmentVariableA("DUPLIX_OCC_TRACE", nullptr, 0) > 0;
    return on;
}

void OccDispose(std::vector<OccTexture>& v)
{
    AEGP_WorldSuite3* ws = WorldSuite();
    for (OccTexture& t : v)
        if (ws && t.world) ws->AEGP_Dispose(t.world);
    v.clear();
}

void OccCaptureBegin(const OccFrame& frame)
{
    if (!(t_capture && t_frame == frame)) OccDispose(t_kept);
    t_frame = frame;
    t_capture = true;
}

void OccCaptureTake(std::vector<OccTexture>* out)
{
    *out = std::move(t_kept);
    t_kept.clear();
    t_capture = false;
}

}  // namespace dx2
