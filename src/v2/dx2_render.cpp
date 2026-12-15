// DupliX 2 (design v4): the render. PreRender evaluates the graph (src/graph) at the frame's time with the macro
// values and checks out the layers; SmartRender draws each element as its Source (Layer 1..8 or this layer) turned,
// scaled and faded, as DupliX's Fast (2D) draws its copies (the user, 12/01: all of DupliX's Fast (2D) in DupliX 2):
// planes in the comp seen through its camera (src/core/fast_plane.h), far to near, on a comp-sized image in this
// layer's px (the layer, 2D in its initial state, shows it 1:1). Render Mode 3D Layers draws the same for now
// (design v4 P6).
//
// Coordinates: the graph's positions are layer pixels from the layer's centre at full resolution (z away from the
// viewer). A copy's Source pixel at the Source layer's centre goes to the element's position. The copies sit on a
// virtual 3D layer in its initial state (this layer's anchor at the comp's centre, z 0), as DupliX's Fast does.
// Several Sources are put side by side in one image (an atlas) and each copy reads only its own (RasterCopy's clip).
//
// Tests: DUPLIX2_DUMP=<file> appends "t <seconds>" and the elements (graph::FormatElements) on every PreRender.
#include "v2/dx2.h"

#include "AE_EffectGPUSuites.h"
#include "core/fast_plane.h"
#include "core/merge_geom.h"
#include "core/raster.h"
#include "core/world.h"
#include "gpu/gpu_raster.h"

#include <immintrin.h>
#include <ppl.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <tuple>
#include <thread>
#include <vector>

namespace dx2 {
namespace {

constexpr int kInputId = 0;    // checkout ids: the input, then Layer k = 1 + k
constexpr int kOwn = kLayers;  // the Source slot of this layer

struct SourceRect {
    bool has = false;
    PF_LRect rect = {0, 0, 0, 0};  // the checked-out world's place in that layer's coordinates (downsampled)
    double cx = 0, cy = 0;         // the layer's centre (full-resolution layer px)
};

// a copy: its Source and its matrix Source layer px -> this layer's px (row vectors, as DupliX's copy m4)
struct FastCopy {
    int src;  // 0..7 = Layer, kOwn = this layer
    double m4[16];
    double opacity;
};

struct Pre {
    rnd::CameraView cam{};
    double W[16] = {};                 // this layer's px -> world: the virtual 3D layer in its initial state
    double anchorX = 0, anchorY = 0;   // this layer's anchor (the effect's px)
    double dsX = 1, dsY = 1;
    std::vector<FastCopy> copies;
    PF_LRect out = {0, 0, 0, 0};       // the result rect (output layer coordinates)
    SourceRect src[kLayers + 1];
    bool has[kLayers + 1] = {};
    // Hidden by 3D Layers (DupliX's): the comp's 3D layers under this one and their layer px -> world at this frame
    struct OccLayer {
        int layerId = 0;
        double toWorld[16] = {};
        double opacity = 1;       // its Opacity, 0..1
        bool mb = false;          // its Motion Blur switch (with the comp's on: AE blurs it)
        AEGP_LayerH L = nullptr;  // PreRender only
    };
    std::vector<OccLayer> occ;
    int compItemId = 0;
    // motion blur (DupliX's BuildMotionBlur): the camera, the virtual layer, the copies and the 3D layers at the
    // shutter's sample times, the graph evaluated at each; empty when nothing moves across the shutter
    struct Sample {
        rnd::CameraView cam{};
        double W[16] = {};
        std::vector<FastCopy> copies;
        std::vector<OccLayer> occ;
    };
    std::vector<Sample> mb;
};
void DeletePre(void* p) { delete (Pre*)p; }

// The identity of this build for AE's disk cache: the loaded .aex file's last-write time and size (DupliX's BuildId).
// Without it a new build's change of the drawing showed the old build's frame from the disk cache (12/01).
const std::string& BuildId()
{
    static const std::string id = [] {
        std::string s = "DupliX2 " __DATE__ " " __TIME__;
        HMODULE self = nullptr;
        wchar_t path[MAX_PATH] = {0};
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)&BuildId, &self) &&
            GetModuleFileNameW(self, path, MAX_PATH) && GetFileAttributesExW(path, GetFileExInfoStandard, &fa)) {
            char b[96];
            snprintf(b, sizeof(b), " file %08lx%08lx %lu", fa.ftLastWriteTime.dwHighDateTime, fa.ftLastWriteTime.dwLowDateTime,
                     fa.nFileSizeLow);
            s += b;
        }
        // tests: DUPLIX_CACHE_SALT (as DupliX's): a new salt makes AE render again instead of reading its disk cache,
        // so a test run twice on one build sees its draws (run_dx2_occ.ps1, 12/14)
        char salt[64] = {0};
        if (GetEnvironmentVariableA("DUPLIX_CACHE_SALT", salt, sizeof(salt))) s += std::string(" salt ") + salt;
        return s;
    }();
    return id;
}

// The comp's camera and size, and this layer's anchor at layer time t (public AEGP only; as DupliX's FastSetup).
bool FastSetup(PF_InData* in_data, A_long t, Pre* f)
{
    SPBasicSuite* sp = in_data->pica_basicP;
    Suite<AEGP_PFInterfaceSuite1> pfi(sp, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    Suite<AEGP_LayerSuite9> ls(sp, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
    Suite<AEGP_CompSuite12> cs(sp, kAEGPCompSuite, kAEGPCompSuiteVersion12);
    Suite<AEGP_ItemSuite9> is(sp, kAEGPItemSuite, kAEGPItemSuiteVersion9);
    Suite<AEGP_StreamSuite6> ss(sp, kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
    if (!pfi || !ls || !cs || !is || !ss) return false;
    A_Time ct = {0, 1};
    AEGP_LayerH L = nullptr;
    AEGP_CompH comp = nullptr;
    AEGP_ItemH item = nullptr;
    if (pfi->AEGP_ConvertEffectToCompTime(in_data->effect_ref, t, in_data->time_scale, &ct) ||
        pfi->AEGP_GetEffectLayer(in_data->effect_ref, &L) || ls->AEGP_GetLayerParentComp(L, &comp) ||
        cs->AEGP_GetItemFromComp(comp, &item))
        return false;
    A_long w = 0, h = 0;
    A_Matrix4 cam;
    A_FpLong dist = 0;
    A_short ipw = 0, iph = 0;
    if (is->AEGP_GetItemDimensions(item, &w, &h) || w <= 0 || h <= 0 ||
        pfi->AEGP_GetEffectCameraMatrix(in_data->effect_ref, &ct, &cam, &dist, &ipw, &iph) || !(dist > 0))
        return false;
    // the anchor at layer time t
    AEGP_StreamRefH st = nullptr;
    if (ss->AEGP_GetNewLayerStream(g_pluginId, L, AEGP_LayerStream_ANCHORPOINT, &st) || !st) return false;
    AEGP_StreamValue2 v{};
    const A_Time lt = {t, (A_u_long)(in_data->time_scale ? in_data->time_scale : 1)};
    const bool got = !ss->AEGP_GetNewStreamValue(g_pluginId, st, AEGP_LTimeMode_LayerTime, &lt, FALSE, &v);
    if (got) f->anchorX = v.val.three_d.x, f->anchorY = v.val.three_d.y, ss->AEGP_DisposeStreamValue(&v);
    ss->AEGP_DisposeStream(st);
    if (!got) return false;
    // shape and text layers: the effect's px are a comp-sized frame centred on the anchor (DupliX's FastSetup)
    AEGP_ObjectType ot = AEGP_ObjectType_NONE;
    if (!ls->AEGP_GetLayerObjectType(L, &ot) && (ot == AEGP_ObjectType_VECTOR || ot == AEGP_ObjectType_TEXT))
        f->anchorX = w / 2.0, f->anchorY = h / 2.0;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) f->cam.camToWorld[r * 4 + c] = cam.mat[r][c];
    f->cam.dist = dist, f->cam.compW = (double)w, f->cam.compH = (double)h;
    rnd::InitialLayerToWorld(f->anchorX, f->anchorY, (double)w, (double)h, f->W);
    return true;
}

// Motion blur: the camera of a sample at layer time t is the one on at the frame, placed at t (DupliX's FrameCameraAt:
// frame 0's samples before comp time 0 have no camera layer on). False (cam unchanged) when the effect's camera at t
// is already the frame's.
bool FrameCameraAt(PF_InData* in_data, const Pre& f, A_long t, rnd::CameraView* cam)
{
    SPBasicSuite* sp = in_data->pica_basicP;
    Suite<AEGP_PFInterfaceSuite1> pfi(sp, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    Suite<AEGP_LayerSuite9> ls(sp, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
    Suite<AEGP_StreamSuite6> ss(sp, kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
    if (!pfi || !ls || !ss) return false;
    A_Time ct0 = {0, 1}, ct = {0, 1};
    AEGP_LayerH c0 = nullptr, c1 = nullptr;
    if (pfi->AEGP_ConvertEffectToCompTime(in_data->effect_ref, in_data->current_time, in_data->time_scale, &ct0) ||
        pfi->AEGP_ConvertEffectToCompTime(in_data->effect_ref, t, in_data->time_scale, &ct) ||
        pfi->AEGP_GetEffectCamera(in_data->effect_ref, &ct0, &c0) || pfi->AEGP_GetEffectCamera(in_data->effect_ref, &ct, &c1) ||
        c0 == c1)
        return false;
    if (!c0) {  // the frame has the default camera (it does not move)
        *cam = f.cam;
        return true;
    }
    A_Matrix4 m;
    if (ls->AEGP_GetLayerToWorldXform(c0, &ct, &m)) return false;
    double zoom = 0;
    AEGP_StreamRefH s = nullptr;
    if (!ss->AEGP_GetNewLayerStream(g_pluginId, c0, AEGP_LayerStream_ZOOM, &s) && s) {
        AEGP_StreamValue2 v{};
        if (!ss->AEGP_GetNewStreamValue(g_pluginId, s, AEGP_LTimeMode_CompTime, &ct, FALSE, &v)) {
            zoom = v.val.one_d;
            ss->AEGP_DisposeStreamValue(&v);
        }
        ss->AEGP_DisposeStream(s);
    }
    if (!(zoom > 0)) return false;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) cam->camToWorld[r * 4 + c] = m.mat[r][c];
    cam->dist = zoom;
    cam->compW = f.cam.compW, cam->compH = f.cam.compH;
    return true;
}

// ---- Hidden by 3D Layers (DupliX's OccPlaceAt, ReadOccLayers, OccGeneration) ----
// A 3D layer's layer px -> world and Opacity (0..1) at comp time ct. False if the place cannot be read.
bool OccPlaceAt(AEGP_LayerSuite9* ls, AEGP_StreamSuite6* ss, AEGP_LayerH L, const A_Time& ct, Pre::OccLayer* o)
{
    A_Matrix4 m;
    if (!ls || ls->AEGP_GetLayerToWorldXform(L, &ct, &m)) return false;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) o->toWorld[r * 4 + c] = m.mat[r][c];
    o->opacity = 1;
    AEGP_StreamRefH s = nullptr;
    if (ss && !ss->AEGP_GetNewLayerStream(g_pluginId, L, AEGP_LayerStream_OPACITY, &s) && s) {
        AEGP_StreamValue2 v{};
        if (!ss->AEGP_GetNewStreamValue(g_pluginId, s, AEGP_LTimeMode_CompTime, &ct, FALSE, &v)) {
            o->opacity = std::max(0.0, std::min(1.0, v.val.one_d / 100.0));
            ss->AEGP_DisposeStreamValue(&v);
        }
        ss->AEGP_DisposeStream(s);
    }
    return true;
}

// The comp's 3D layers under this one that render, up to the first 2D layer that renders (AE's 3D group ends there;
// the layers above are composited over this 2D layer by AE anyway). Not: adjustment layers, cameras, lights, other
// blend modes than Normal, track mattes, collapsed precomps (cutting cannot give those). As DupliX's ReadOccLayers.
void ReadOccLayers(PF_InData* in_data, Pre* f)
{
    SPBasicSuite* sp = in_data->pica_basicP;
    Suite<AEGP_PFInterfaceSuite1> pfi(sp, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    Suite<AEGP_LayerSuite9> ls(sp, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
    Suite<AEGP_CompSuite12> cs(sp, kAEGPCompSuite, kAEGPCompSuiteVersion12);
    Suite<AEGP_ItemSuite9> is(sp, kAEGPItemSuite, kAEGPItemSuiteVersion9);
    Suite<AEGP_StreamSuite6> ss(sp, kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
    if (!pfi || !ls || !cs || !is) return;
    A_Time ct = {0, 1};
    AEGP_LayerH self = nullptr;
    AEGP_CompH comp = nullptr;
    AEGP_ItemH item = nullptr;
    A_long n = 0, itemId = 0, selfIdx = 0;
    if (pfi->AEGP_ConvertEffectToCompTime(in_data->effect_ref, in_data->current_time, in_data->time_scale, &ct) ||
        pfi->AEGP_GetEffectLayer(in_data->effect_ref, &self) || ls->AEGP_GetLayerParentComp(self, &comp) ||
        cs->AEGP_GetItemFromComp(comp, &item) || is->AEGP_GetItemID(item, &itemId) || ls->AEGP_GetCompNumLayers(comp, &n) ||
        ls->AEGP_GetLayerIndex(self, &selfIdx))
        return;
    f->compItemId = (int)itemId;
    for (A_long i = selfIdx + 1; i < n && (int)f->occ.size() < rnd::kMaxOccluders; i++) {
        AEGP_LayerH L = nullptr;
        if (ls->AEGP_GetCompLayerByIndex(comp, i, &L) || !L || L == self) continue;
        AEGP_LayerFlags fl = 0;
        AEGP_ObjectType ot = AEGP_ObjectType_NONE;
        A_Boolean on = FALSE;
        if (ls->AEGP_GetLayerFlags(L, &fl) || ls->AEGP_GetLayerObjectType(L, &ot) ||
            ls->AEGP_IsVideoActive(L, AEGP_LTimeMode_CompTime, &ct, &on) || !on)
            continue;
        if (!(fl & AEGP_LayerFlag_LAYER_IS_3D)) {
            if (ot == AEGP_ObjectType_CAMERA || ot == AEGP_ObjectType_LIGHT || (fl & AEGP_LayerFlag_NULL_LAYER) ||
                (fl & AEGP_LayerFlag_GUIDE_LAYER))
                continue;
            break;  // a 2D layer that renders: AE's 3D group ends here
        }
        if ((fl & AEGP_LayerFlag_ADJUSTMENT_LAYER) || !(ot == AEGP_ObjectType_AV || ot == AEGP_ObjectType_VECTOR || ot == AEGP_ObjectType_TEXT))
            continue;
        AEGP_LayerTransferMode xfer{};
        if (ls->AEGP_GetLayerTransferMode(L, &xfer) || xfer.mode != PF_Xfer_IN_FRONT || xfer.track_matte != AEGP_TrackMatte_NO_TRACK_MATTE)
            continue;
        if (fl & AEGP_LayerFlag_COLLAPSE) {
            AEGP_ItemH src = nullptr;
            AEGP_ItemType st = AEGP_ItemType_NONE;
            if (!ls->AEGP_GetLayerSourceItem(L, &src) && src && !is->AEGP_GetItemType(src, &st) && st == AEGP_ItemType_COMP) continue;
        }
        AEGP_LayerIDVal id = 0;
        Pre::OccLayer o;
        if (ls->AEGP_GetLayerID(L, &id) || !OccPlaceAt(ls.s, ss.s, L, ct, &o)) continue;
        o.layerId = (int)id;
        o.L = L;
        o.mb = (fl & AEGP_LayerFlag_MOTION_BLUR) != 0;
        f->occ.push_back(o);  // (Opacity 0 kept: it may rise within the shutter)
    }
}

// A number that changes whenever something the comp's frame at this time depends on changed (a 3D layer's effect,
// mask, colour, its precomp's contents...): the output holds those layers' pixels, which AE does not count as this
// effect's inputs (DupliX's OccGeneration, its tests/ae/run_occ_cache.ps1).
uint64_t OccGeneration(PF_InData* in_data)
{
    SPBasicSuite* sp = in_data->pica_basicP;
    Suite<AEGP_PFInterfaceSuite1> pfi(sp, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    Suite<AEGP_LayerSuite9> ls(sp, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
    Suite<AEGP_CompSuite12> cs(sp, kAEGPCompSuite, kAEGPCompSuiteVersion12);
    Suite<AEGP_RenderSuite5> rs(sp, kAEGPRenderSuite, kAEGPRenderSuiteVersion5);
    if (!pfi || !ls || !cs || !rs) return 0;
    AEGP_LayerH self = nullptr;
    AEGP_CompH comp = nullptr;
    AEGP_ItemH item = nullptr;
    AEGP_LayerIDVal id = 0;
    A_Time t0{0, 1}, t1{0, 1};
    if (pfi->AEGP_GetEffectLayer(in_data->effect_ref, &self) || ls->AEGP_GetLayerParentComp(self, &comp) ||
        cs->AEGP_GetItemFromComp(comp, &item) || ls->AEGP_GetLayerID(self, &id) ||
        pfi->AEGP_ConvertEffectToCompTime(in_data->effect_ref, in_data->current_time, in_data->time_scale, &t0) ||
        pfi->AEGP_ConvertEffectToCompTime(in_data->effect_ref, in_data->current_time + std::max<A_long>(1, std::abs(in_data->time_step)),
                                          in_data->time_scale, &t1))
        return 0;
    struct Entry {
        AEGP_TimeStamp stamp;
        uint64_t gen = 0;
    };
    static std::mutex mu;
    static std::map<std::tuple<const void*, int, A_long, A_u_long>, Entry> seen;
    const auto key = std::make_tuple((const void*)item, (int)id, in_data->current_time, (A_u_long)in_data->time_scale);
    AEGP_TimeStamp now{};
    if (rs->AEGP_GetCurrentTimestamp(&now)) return 0;
    std::lock_guard<std::mutex> lk(mu);
    auto it = seen.find(key);
    if (it == seen.end()) {
        if (seen.size() > 100000) seen.clear();
        seen[key] = Entry{now, 0};
        return 0;
    }
    A_Time dur{0, t0.scale};
    const double d = (double)t1.value / t1.scale - (double)t0.value / t0.scale;
    dur.value = (A_long)std::llround(std::max(0.0, d) * t0.scale);
    A_Boolean changed = FALSE;
    if (!rs->AEGP_HasItemChangedSinceTimestamp(item, &t0, &dur, &it->second.stamp, &changed) && changed) {
        it->second.gen++;
        it->second.stamp = now;
    }
    return it->second.gen;
}

// The comp's suggested motion blur samples (Samples Per Frame), 2..64.
int MotionBlurSamples(PF_InData* in_data)
{
    SPBasicSuite* sp = in_data->pica_basicP;
    Suite<AEGP_PFInterfaceSuite1> pfi(sp, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    Suite<AEGP_LayerSuite9> ls(sp, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
    Suite<AEGP_CompSuite12> cs(sp, kAEGPCompSuite, kAEGPCompSuiteVersion12);
    AEGP_LayerH self = nullptr;
    AEGP_CompH comp = nullptr;
    A_long n = 16;
    if (pfi && ls && cs && !pfi->AEGP_GetEffectLayer(in_data->effect_ref, &self) && !ls->AEGP_GetLayerParentComp(self, &comp))
        cs->AEGP_GetCompSuggestedMotionBlurSamples(comp, &n);
    return std::max(2, std::min(64, (int)n));
}

// Canvas = Fit Copies: the comp-sized frame grown to hold every copy (their screen bounds, a margin of 2 px for the
// edges' filtering), in (downsampled) layer px; the area capped at 32 M px (cut around the frame's centre). As
// DupliX's FitCopiesRect.
constexpr double kFitMaxPixels = 32.0 * 1024 * 1024;
PF_LRect FitCopiesRect(const Pre& f, const PF_LRect& full)
{
    double l = 1e300, t = 1e300, r = -1e300, b = -1e300;
    for (const FastCopy& c : f.copies) {
        const SourceRect& s = f.src[c.src];
        const double srcRect[4] = {s.rect.left / f.dsX, s.rect.top / f.dsY, s.rect.right / f.dsX, s.rect.bottom / f.dsY};
        double bb[4];
        if (!(srcRect[2] > srcRect[0]) || !(srcRect[3] > srcRect[1]) || !rnd::CopyScreenBounds(f.cam, f.W, c.m4, srcRect, bb)) continue;
        l = std::min(l, bb[0]), t = std::min(t, bb[1]), r = std::max(r, bb[2]), b = std::max(b, bb[3]);
    }
    if (!(r > l) || !(b > t)) return full;
    // screen px -> layer px (screen = layer - anchor + comp centre), with the margin
    const double sx = f.cam.compW / 2 - f.anchorX, sy = f.cam.compH / 2 - f.anchorY, m = 2;
    double L = l - sx - m, T = t - sy - m, R = r - sx + m, B = b - sy + m;
    L = std::min(L, full.left / f.dsX), T = std::min(T, full.top / f.dsY);
    R = std::max(R, full.right / f.dsX), B = std::max(B, full.bottom / f.dsY);
    const double area = (R - L) * (B - T);
    if (area > kFitMaxPixels) {
        const double cx = (full.left + full.right) / 2.0 / f.dsX, cy = (full.top + full.bottom) / 2.0 / f.dsY;
        const double k = std::sqrt(kFitMaxPixels / area);
        L = cx + (L - cx) * k, R = cx + (R - cx) * k, T = cy + (T - cy) * k, B = cy + (B - cy) * k;
    }
    auto clampL = [](double v) { return (A_long)std::max(-30000.0, std::min(30000.0, v)); };
    return {clampL(std::floor(L * f.dsX)), clampL(std::floor(T * f.dsY)), clampL(std::ceil(R * f.dsX)), clampL(std::ceil(B * f.dsY))};
}

// An element's matrix: Source layer px -> this layer's px (row vectors). The Source's centre goes to the element's
// position (from this layer's centre); the copy's axes are the basis' columns times its scale.
void ElementM4(const dxg::Element& e, double k, double srcCx, double srcCy, double layerCx, double layerCy, double m[16])
{
    for (int c = 0; c < 3; c++) {
        const double s = e.scale[c] * k;
        m[c * 4 + 0] = e.basis[0 * 3 + c] * s, m[c * 4 + 1] = e.basis[1 * 3 + c] * s, m[c * 4 + 2] = e.basis[2 * 3 + c] * s;
        m[c * 4 + 3] = 0;
    }
    const double tx = layerCx + e.pos[0], ty = layerCy + e.pos[1], tz = e.pos[2];
    m[12] = tx - (srcCx * m[0] + srcCy * m[4]);
    m[13] = ty - (srcCx * m[1] + srcCy * m[5]);
    m[14] = tz - (srcCx * m[2] + srcCy * m[6]);
    m[15] = 1;
}

bool RectEmpty(const PF_LRect& r) { return r.right <= r.left || r.bottom <= r.top; }

double Ratio(const PF_RationalScale& r) { return r.den ? (double)r.num / r.den : 1.0; }

std::mutex g_dumpMu;

// "t <seconds> layer <w> <h>": the layer's size tells the tests' comps apart
void Dump(double t, int w, int h, const dxg::EvalResult& r)
{
    char path[MAX_PATH] = {0};
    if (!GetEnvironmentVariableA("DUPLIX2_DUMP", path, sizeof(path))) return;
    std::lock_guard<std::mutex> lk(g_dumpMu);
    FILE* fp = nullptr;
    if (fopen_s(&fp, path, "a") || !fp) return;
    fprintf(fp, "t %.6f layer %d %d\n", t, w, h);
    fputs(dxg::FormatElements(r).c_str(), fp);
    fclose(fp);
}

// The last evaluations, by everything a result depends on (dxg6/eval.h: the graph, the time, the seed, the macros, the
// layers set). AE asks for PreRender many times a frame (the user's Duplix2 test.aep, an Advanced 3D comp: about 100
// times a frame, each evaluating 289..4900 copies again: 12/08). A graph that read a macro at another time than the
// frame's is not kept (that value is not in the key).
struct EvalKey {
    std::shared_ptr<const dx5::Graph> g;  // held: the pointer is not reused while kept
    double t = 0;
    int seed = 0;
    uint32_t layersSet = 0;
    MacroSnapshot macros;
    bool operator==(const EvalKey& o) const
    {
        return g == o.g && t == o.t && seed == o.seed && layersSet == o.layersSet && macros.values == o.macros.values &&
               macros.known == o.macros.known;
    }
};
struct EvalCache {
    std::mutex mu;
    std::vector<std::pair<EvalKey, std::shared_ptr<const dxg::EvalResult>>> last;  // newest last
    std::vector<std::pair<std::shared_ptr<const dx5::Graph>, bool>> readsTime;      // newest last
};
EvalCache g_evalCache;
constexpr size_t kEvalCacheMax = 16;  // a few frames of a few instances (MFR renders several frames at once)

// the graphs PreRender found by their revision (the graph's number: plan 2026-12-15-speed-prerender), the last 64
std::mutex revMu;
std::vector<std::pair<A_long, std::shared_ptr<const dx5::Graph>>> byRevision;

// Can the graph read the time? A Time node or `time` in code is its only way (the macros are read at the frame's time
// and are in the key). Without it the frame's time is left out of the key: AE asks an Advanced 3D comp's PreRender
// for every frame of the comp, one after another (12/08). Any "time" in the graph's text counts (a name too).
bool ReadsTime(const std::shared_ptr<const dx5::Graph>& g)
{
    {
        std::lock_guard<std::mutex> lk(g_evalCache.mu);
        for (auto& e : g_evalCache.readsTime)
            if (e.first == g) return e.second;
    }
    const bool r = dx5::Serialize(*g).find("time") != std::string::npos;
    std::lock_guard<std::mutex> lk(g_evalCache.mu);
    if (g_evalCache.readsTime.size() >= kEvalCacheMax) g_evalCache.readsTime.erase(g_evalCache.readsTime.begin());
    g_evalCache.readsTime.emplace_back(g, r);
    return r;
}

std::shared_ptr<const dxg::EvalResult> CachedEvaluate(const EvalKey& key, const dx5::EvalContext& ctx, const bool* otherTime)
{
    static const bool off = GetEnvironmentVariableA("DUPLIX2_NO_EVAL_CACHE", nullptr, 0) > 0;
    if (!off) {
        std::lock_guard<std::mutex> lk(g_evalCache.mu);
        for (auto& e : g_evalCache.last)
            if (e.first == key) return e.second;
    }
    auto r = std::make_shared<const dxg::EvalResult>(dx5::Evaluate(*key.g, ctx));
    if (!off && !*otherTime) {
        std::lock_guard<std::mutex> lk(g_evalCache.mu);
        if (g_evalCache.last.size() >= kEvalCacheMax) g_evalCache.last.erase(g_evalCache.last.begin());
        g_evalCache.last.emplace_back(key, r);
    }
    return r;
}

}  // namespace

void ForgetGraphRevisions()
{
    std::lock_guard<std::mutex> lk(revMu);
    byRevision.clear();
}

PF_Err PreRender(PF_InData* in_data, PF_OutData* out_data, PF_PreRenderExtra* extra)
{
    (void)out_data;
    // DUPLIX_PROFILE=1: the time of each part (tests/ae/run_dx2_vs_v1_perf.ps1)
    static const bool prof = GetEnvironmentVariableA("DUPLIX_PROFILE", nullptr, 0) > 0;
    auto profLast = std::chrono::steady_clock::now();
    std::string profLine;
    auto mark = [&](const char* name) {
        if (!prof) return;
        const auto now = std::chrono::steady_clock::now();
        char b[64];
        snprintf(b, sizeof(b), " %s %.3f", name, std::chrono::duration<double, std::milli>(now - profLast).count());
        profLine += b;
        profLast = now;
    };
    auto* pre = new Pre();
    extra->output->pre_render_data = pre;
    extra->output->delete_pre_render_data_func = DeletePre;
    const double dsx = Ratio(in_data->downsample_x), dsy = Ratio(in_data->downsample_y);
    const double tSec = in_data->time_scale ? (double)in_data->current_time / in_data->time_scale : 0;

    // the graph and the seed (checked out at the frame's time). The hidden revision first: it is the graph's number
    // (GraphRevision, written with the graph), so a graph read before is found by it and the graph data is not checked
    // out (AE copies the data on every checkout; PreRender comes about 115 times a frame in the user's Advanced 3D comp:
    // plan 2026-12-15-speed-prerender). Reading the revision also makes it one of this frame's inputs: AE draws the
    // frame again when it changes (it does not for the graph data: 11/29). A revision that does not match its graph
    // (an older save) is never kept: that graph is checked out every time.
    std::shared_ptr<const dx5::Graph> g;
    int seed = 0;
    PF_ParamDef d;
    A_long revision = -1;
    AEFX_CLR_STRUCT(d);
    if (!PF_CHECKOUT_PARAM(in_data, P_REVISION, in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
        revision = d.u.sd.value;
        PF_CHECKIN_PARAM(in_data, &d);
    }
    static const bool verify = GetEnvironmentVariableA("DUPLIX2_VERIFY_REVISION", nullptr, 0) > 0;
    {
        std::lock_guard<std::mutex> lk(revMu);
        for (const auto& e : byRevision)
            if (e.first == revision) g = e.second;
    }
    const bool hit = g != nullptr;
    if (!hit || verify) {
        AEFX_CLR_STRUCT(d);
        if (!PF_CHECKOUT_PARAM(in_data, P_GRAPH, in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
            mark("graphco");
            const std::string text = GraphText(d.u.arb_d.value);
            const A_long own = GraphRevision(text);
            if (hit && own != revision)
                Log("revision stale: revision %ld kept a graph, the graph data is %ld (t %.3f)", (long)revision, (long)own, tSec);
            // verify: the data not matching its revision at all (a write that left the revision behind; an older save)
            if (!hit && verify && own != revision)
                Log("revision mismatch: revision %ld, the graph data is %ld (t %.3f)", (long)revision, (long)own, tSec);
            if (!hit) {
                g = GraphOf(d.u.arb_d.value);
                if (g && own == revision) {
                    std::lock_guard<std::mutex> lk(revMu);
                    if (byRevision.size() >= 64) byRevision.erase(byRevision.begin());
                    byRevision.emplace_back(revision, g);
                }
            }
            PF_CHECKIN_PARAM(in_data, &d);
        }
    }
    if (!g) g = std::make_shared<dx5::Graph>();
    if (prof) profLine += hit ? " revhit 1" : " revhit 0";
    mark("graph");
    AEFX_CLR_STRUCT(d);
    if (!PF_CHECKOUT_PARAM(in_data, P_SEED, in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
        seed = d.u.sd.value;
        PF_CHECKIN_PARAM(in_data, &d);
    }
    // the macros the graph reads, at this frame's time; another time (later: births) is checked out when asked
    MacroSnapshot now;
    auto checkout = [&](dx5::MacroKind kind, int k, A_long at, MacroSnapshot::Axes values) {
        const int count = dx5::IsMacro3(kind) ? 3 : 1;
        for (int axis = 0; axis < count; ++axis) {
            PF_ParamDef m{};
            if (PF_CHECKOUT_PARAM(in_data, MacroValueParam(kind, k, axis), at, in_data->time_step, in_data->time_scale, &m)) continue;
            // The integer slider returns AE's rounded integer, including the result of an expression.
            values[axis] = dx5::IsIntMacro(kind) ? (double)m.u.sd.value : m.u.fs_d.value;
            PF_CHECKIN_PARAM(in_data, &m);
        }
        return values;
    };
    // which macros the graph reads: counted once per graph (PreRender comes about 115 times a frame: plan
    // 2026-12-15-speed-prerender Task 2)
    std::array<uint32_t, std::size(dx5::kMacroKinds)> usedOf{};
    uint32_t usedLayersOf = 0;
    {
        static std::mutex usedMu;
        static std::vector<std::tuple<std::shared_ptr<const dx5::Graph>, std::array<uint32_t, std::size(dx5::kMacroKinds)>, uint32_t>> usedCache;
        std::lock_guard<std::mutex> lk(usedMu);
        bool found = false;
        for (const auto& e : usedCache)
            if (std::get<0>(e) == g) usedOf = std::get<1>(e), usedLayersOf = std::get<2>(e), found = true;
        if (!found) {
            for (dx5::MacroKind kind : dx5::kMacroKinds) usedOf[static_cast<int>(kind)] = dx5::UsedMacrosK(*g, kind);
            usedLayersOf = dx5::UsedLayers(*g);
            if (usedCache.size() >= 16) usedCache.erase(usedCache.begin());
            usedCache.emplace_back(g, usedOf, usedLayersOf);
        }
    }
    for (dx5::MacroKind kind : dx5::kMacroKinds) {
        const uint32_t used = usedOf[static_cast<int>(kind)];
        now.known[static_cast<int>(kind)] = used;
        for (int k = 0; k < dx5::MacroDefFor(kind).count; ++k) {
            auto& values = now.At(kind, k);
            if (kind == dx5::MacroKind::Float) values[0] = dx5::MacroDefault(k);
            if (kind == dx5::MacroKind::Int) values[0] = (double)dx5::IntMacroDefault(k);
            if (used >> k & 1) values = checkout(kind, k, in_data->current_time, values);
        }
    }
    bool otherTime = false;  // a macro read at another time than the frame's (the evaluation is not kept)
    auto macroAt = [&](dx5::MacroKind kind, int k, double t) -> MacroSnapshot::Axes {
        if (k < 0 || k >= dx5::MacroDefFor(kind).count) return {};
        if (t == tSec) return now.At(kind, k);
        otherTime = true;
        return checkout(kind, k, (A_long)std::llround(t * in_data->time_scale), now.At(kind, k));
    };
    auto tripleAt = [&](dx5::MacroKind kind, int k, double t) -> dx5::Vec3 {
        const auto a = macroAt(kind, k, t);
        return {a[0], a[1], a[2]};
    };
    mark("params");

    // every layer whole, whatever part of the output is asked for
    PF_RenderRequest req = extra->input->output_request;
    req.rect.left = req.rect.top = -30000;
    req.rect.right = req.rect.bottom = 30000;
    req.preserve_rgb_of_zero_alpha = FALSE;
    SourceRect* src = pre->src;
    pre->dsX = dsx, pre->dsY = dsy;
    auto take = [&](const PF_CheckoutResult& r, SourceRect& s) {
        s.rect = r.result_rect;
        s.has = !RectEmpty(r.result_rect);
        s.cx = r.ref_width * 0.5, s.cy = r.ref_height * 0.5;
    };
    PF_CheckoutResult in_result;
    AEFX_CLR_STRUCT(in_result);
    PF_Err err = extra->cb->checkout_layer(in_data->effect_ref, P_INPUT, kInputId, &req, in_data->current_time,
                                           in_data->time_step, in_data->time_scale, &in_result);
    if (err) {
        Log("prerender: input checkout failed (%d)", (int)err);
        return err;
    }
    take(in_result, src[kOwn]);
    const double cx = in_result.ref_width * 0.5, cy = in_result.ref_height * 0.5;  // our layer's centre (full resolution)
    const uint32_t usedL = usedLayersOf;
    uint32_t layersSet = 0;
    for (int k = 0; k < kLayers; k++) {
        if (!(usedL >> k & 1)) continue;
        PF_CheckoutResult r;
        AEFX_CLR_STRUCT(r);
        // a Layer set to None checks out nothing (empty rects)
        if (extra->cb->checkout_layer(in_data->effect_ref, P_LAYER + k, 1 + k, &req, in_data->current_time,
                                      in_data->time_step, in_data->time_scale, &r) == PF_Err_NONE) {
            take(r, src[k]);
            if (src[k].has) layersSet |= 1u << k;
        }
    }

    dx5::EvalContext ctx;
    ctx.time = tSec;
    ctx.seed = seed;
    ctx.macro = [&](int k, double t) { return macroAt(dx5::MacroKind::Float, k, t)[0]; };
    ctx.intMacro = [&](int k, double t) { return (int64_t)macroAt(dx5::MacroKind::Int, k, t)[0]; };
    ctx.macro3 = [&](int k, double t) { return tripleAt(dx5::MacroKind::Float3, k, t); };
    ctx.layersSet = layersSet;
    mark("checkout");
    EvalKey key;
    key.g = g, key.t = ReadsTime(g) ? tSec : 0, key.seed = seed, key.layersSet = layersSet, key.macros = now;
    const std::shared_ptr<const dxg::EvalResult> resP = CachedEvaluate(key, ctx, &otherTime);
    const dxg::EvalResult& res = *resP;
    mark("eval");
    Dump(tSec, (int)in_result.ref_width, (int)in_result.ref_height, res);
    // what went wrong, for the editor (the Overview has room for one line only)
    // (keyed by the instance this render's copy came from: the editor's)
    const A_u_longlong origin = OriginId(in_data);
    ReportProblems(origin, g->revision, res.warnings);
    // the values of the macros the graph reads at this frame, for the editor (a macro wired to a value shows it)
    ReportMacroValues(origin, now);
    mark("report");

    // the camera, the comp and the anchor (without them nothing is drawn, as in DupliX's Fast)
    const bool ok = FastSetup(in_data, in_data->current_time, pre);
    mark("setup");
    auto build = [&](const dxg::EvalResult& r, std::vector<FastCopy>* out) {
        for (const dxg::Element& e : r.elements) {
            if (!e.visible || !(e.opacity > 0)) continue;
            const int si = (e.source >= 0 && e.source < kLayers) ? e.source : kOwn;
            const SourceRect& s = src[si];
            if (!s.has) continue;
            FastCopy c;
            c.src = si;
            c.opacity = std::min(1.0, e.opacity);
            ElementM4(e, r.copyScale, s.cx, s.cy, cx, cy, c.m4);
            out->push_back(c);
            pre->has[si] = true;
        }
    };
    // the copies made from the same evaluation (CachedEvaluate keeps it) and the same sources are the same: kept (Task 2)
    if (ok) {
        struct Built {
            std::shared_ptr<const dxg::EvalResult> res;
            double geo[2 + 3 * (kLayers + 1)];
            std::vector<FastCopy> copies;
            bool has[kLayers + 1];
        };
        static std::mutex builtMu;
        static std::vector<std::shared_ptr<const Built>> builtCache;  // the last 8
        double geo[2 + 3 * (kLayers + 1)] = {cx, cy};
        for (int k = 0; k <= kLayers; k++) geo[2 + 3 * k] = src[k].has, geo[3 + 3 * k] = src[k].cx, geo[4 + 3 * k] = src[k].cy;
        std::shared_ptr<const Built> hitB;
        {
            std::lock_guard<std::mutex> lk(builtMu);
            for (const auto& b : builtCache)
                if (b->res == resP && std::equal(std::begin(geo), std::end(geo), std::begin(b->geo))) hitB = b;
        }
        if (hitB) {
            pre->copies = hitB->copies;
            for (int k = 0; k <= kLayers; k++) pre->has[k] = hitB->has[k];
        } else {
            pre->copies.reserve(res.elements.size());
            build(res, &pre->copies);
            auto b = std::make_shared<Built>();
            b->res = resP;
            std::copy(std::begin(geo), std::end(geo), b->geo);
            b->copies = pre->copies;
            for (int k = 0; k <= kLayers; k++) b->has[k] = pre->has[k];  // pre is new: only the build set them
            std::lock_guard<std::mutex> lk(builtMu);
            if (builtCache.size() >= 8) builtCache.erase(builtCache.begin());
            builtCache.push_back(std::move(b));
        }
    }
    mark("build");

    // Motion blur (DupliX's BuildMotionBlur): this layer's shutter (0 when its Motion Blur, the comp's or the render
    // settings' is off); the comp's Samples Per Frame, sample i at i / S of the shutter (as AE's 3D motion blur). Each
    // sample has the camera, the anchor and the graph at its time; kept only when something moves.
    // Hidden by 3D Layers: the 3D layers' places now; their textures are kept as classic 3D asks them before SmartRender
    AEFX_CLR_STRUCT(d);
    if (ok && OccHooksOn() && !PF_CHECKOUT_PARAM(in_data, P_OCCLUDE, in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
        const bool on = d.u.bd.value != 0;
        PF_CHECKIN_PARAM(in_data, &d);
        if (on) ReadOccLayers(in_data, pre);
        if (!pre->occ.empty()) {
            OccFrame fr;
            fr.compItemId = pre->compItemId, fr.time = in_data->current_time, fr.scale = (unsigned)in_data->time_scale;
            fr.dsX = pre->dsX, fr.dsY = pre->dsY;
            OccCaptureBegin(fr);
        }
        if (OccTrace())
            Log("occ trace: prerender comp %d t=%d/%d on %d, %zu 3D layer(s), thread %lu", pre->compItemId, (int)in_data->current_time,
                (int)in_data->time_scale, (int)on, pre->occ.size(), GetCurrentThreadId());
    } else if (OccTrace()) {
        Log("occ trace: prerender t=%d setup %d hooks %d: not read", (int)in_data->current_time, (int)ok, (int)OccHooksOn());
    }
    // The copies follow this layer's shutter; a 3D layer in front moves when its own Motion Blur and the comp's are on
    // (AE blurs it so): blurred then even when the copies are still (DupliX's BuildMotionBlur)
    const double selfAngle = FIX_2_FLOAT(in_data->shutter_angle), selfPhase = FIX_2_FLOAT(in_data->shutter_phase);
    double compAngle = 0, compPhase = 0;
    bool occMoves = false;
    for (const Pre::OccLayer& o : pre->occ) occMoves |= o.mb;
    if (occMoves) {
        SPBasicSuite* sp = in_data->pica_basicP;
        Suite<AEGP_PFInterfaceSuite1> pfi(sp, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
        Suite<AEGP_LayerSuite9> ls(sp, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
        Suite<AEGP_CompSuite12> cs(sp, kAEGPCompSuite, kAEGPCompSuiteVersion12);
        AEGP_LayerH self = nullptr;
        AEGP_CompH comp = nullptr;
        AEGP_CompFlags cf = 0;
        A_Ratio ca{0, 1}, cp{0, 1};
        occMoves = pfi && ls && cs && !pfi->AEGP_GetEffectLayer(in_data->effect_ref, &self) && !ls->AEGP_GetLayerParentComp(self, &comp) &&
                   !cs->AEGP_GetCompFlags(comp, &cf) && !cs->AEGP_GetCompShutterAnglePhase(comp, &ca, &cp) &&
                   (cf & AEGP_CompFlag_ENABLE_MOTION_BLUR);
        compAngle = ca.den ? (double)ca.num / ca.den : 0, compPhase = cp.den ? (double)cp.num / cp.den : 0;
        occMoves = occMoves && compAngle > 0;
    }
    const bool copiesMove = selfAngle > 0;
    if (ok && (copiesMove || occMoves) && GetEnvironmentVariableA("DUPLIX_FAST_NOMB", nullptr, 0) == 0) {
        const double angle = copiesMove ? selfAngle : compAngle, phase = copiesMove ? selfPhase : compPhase;
        const int S = MotionBlurSamples(in_data);
        SPBasicSuite* sp = in_data->pica_basicP;
        Suite<AEGP_PFInterfaceSuite1> pfi(sp, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
        Suite<AEGP_LayerSuite9> ls(sp, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
        Suite<AEGP_StreamSuite6> ss(sp, kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
        std::vector<Pre::Sample> samples;
        bool moved = false;
        for (int i = 0; i < S; i++) {
            const A_long t = in_data->current_time + (A_long)std::llround((phase + angle * i / S) * in_data->time_step);
            Pre::Sample s;
            s.cam = pre->cam;
            std::memcpy(s.W, pre->W, sizeof(s.W));
            if (copiesMove) {
                Pre at;
                if (FastSetup(in_data, t, &at)) {
                    s.cam = at.cam;
                    std::memcpy(s.W, at.W, sizeof(s.W));
                    FrameCameraAt(in_data, *pre, t, &s.cam);
                }
                dx5::EvalContext ci = ctx;
                ci.time = in_data->time_scale ? (double)t / in_data->time_scale : 0;
                ci.frameTime = ctx.time;  // a Choose picks once a frame (Rack design 4.3)
                build(dx5::Evaluate(*g, ci), &s.copies);
            } else {
                s.copies = pre->copies;
            }
            s.occ = pre->occ;
            A_Time ct = {0, 1};
            if (occMoves && pfi && !pfi->AEGP_ConvertEffectToCompTime(in_data->effect_ref, t, in_data->time_scale, &ct))
                for (Pre::OccLayer& o : s.occ)
                    if (o.mb) OccPlaceAt(ls.s, ss.s, o.L, ct, &o);
            moved |= std::memcmp(s.W, pre->W, sizeof(s.W)) != 0 ||
                     std::memcmp(s.cam.camToWorld, pre->cam.camToWorld, sizeof(s.cam.camToWorld)) != 0 || s.cam.dist != pre->cam.dist ||
                     s.copies.size() != pre->copies.size();
            for (size_t k = 0; !moved && k < s.copies.size(); k++)
                moved = s.copies[k].src != pre->copies[k].src || s.copies[k].opacity != pre->copies[k].opacity ||
                        std::memcmp(s.copies[k].m4, pre->copies[k].m4, sizeof(s.copies[k].m4)) != 0;
            for (size_t k = 0; k < s.occ.size(); k++)
                moved |= std::memcmp(s.occ[k].toWorld, pre->occ[k].toWorld, sizeof(s.occ[k].toWorld)) != 0 ||
                         s.occ[k].opacity != pre->occ[k].opacity;
            samples.push_back(std::move(s));
        }
        if (moved) pre->mb = std::move(samples);
    }
    mark("occ+mb");

    // the comp-sized area in (downsampled) layer px: screen (0, 0) is layer px anchor - comp centre (DupliX's Fast)
    PF_LRect max = {0, 0, 0, 0};
    if (ok)
        max = {(A_long)std::floor((pre->anchorX - pre->cam.compW / 2) * dsx), (A_long)std::floor((pre->anchorY - pre->cam.compH / 2) * dsy),
               (A_long)std::ceil((pre->anchorX + pre->cam.compW / 2) * dsx), (A_long)std::ceil((pre->anchorY + pre->cam.compH / 2) * dsy)};
    // Canvas = Fit Copies: grown to hold every copy (DupliX's FitCopiesRect)
    AEFX_CLR_STRUCT(d);
    if (ok && !PF_CHECKOUT_PARAM(in_data, P_CANVAS, in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
        if (d.u.pd.value == CV_FIT) max = FitCopiesRect(*pre, max);
        PF_CHECKIN_PARAM(in_data, &d);
    }
    // the picture depends on the camera, the comp and the anchor, which AE does not count as this effect's inputs
    // (PF_OutFlag2_I_MIX_GUID_DEPENDENCIES: mixed on every PreRender)
    if (extra->cb->GuidMixInPtr) {
        double key[40] = {};
        int n = 0;
        for (int i = 0; i < 16; i++) key[n++] = pre->cam.camToWorld[i];
        for (int i = 0; i < 16; i++) key[n++] = pre->W[i];
        const double more[] = {pre->cam.dist, pre->cam.compW, pre->cam.compH, pre->anchorX, pre->anchorY, ok ? 1.0 : 0.0};
        for (double v : more) key[n++] = v;
        extra->cb->GuidMixInPtr(in_data->effect_ref, (A_u_long)(sizeof(double) * n), key);
        const std::string& id = BuildId();
        extra->cb->GuidMixInPtr(in_data->effect_ref, (A_u_long)id.size(), id.data());
        // the 3D layers' places, and their pixels (a change anywhere the comp's frame depends on: OccGeneration)
        auto mixOcc = [&](const std::vector<Pre::OccLayer>& v) {
            for (const Pre::OccLayer& o : v) {
                extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(o.layerId), &o.layerId);
                extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(o.toWorld), o.toWorld);
                extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(o.opacity), &o.opacity);
            }
        };
        mixOcc(pre->occ);
        if (!pre->occ.empty()) {
            const uint64_t gen = OccGeneration(in_data);
            extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(gen), &gen);
        }
        for (const Pre::Sample& s : pre->mb) mixOcc(s.occ);
        // motion blur: every sample's camera, virtual layer and copies (the macros at other times than the frame's)
        const int nmb = (int)pre->mb.size();
        extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(nmb), &nmb);
        for (const Pre::Sample& s : pre->mb) {
            extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(s.cam.camToWorld), s.cam.camToWorld);
            extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(s.W), s.W);
            extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(s.cam.dist), &s.cam.dist);
            for (const FastCopy& c : s.copies) {  // the values only (no padding bytes)
                extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(c.m4), c.m4);
                const double v[2] = {c.opacity, (double)c.src};
                extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(v), v);
            }
        }
    }
    mark("guid");
    if (prof) Log("prof: prerender t=%d copies %zu:%s", (int)in_data->current_time, pre->copies.size(), profLine.c_str());
    const PF_LRect& want = extra->input->output_request.rect;
    PF_LRect res_rect = {std::max(max.left, want.left), std::max(max.top, want.top), std::min(max.right, want.right),
                         std::min(max.bottom, want.bottom)};
    if (RectEmpty(res_rect)) res_rect = {0, 0, 0, 0};
    pre->out = res_rect;
    extra->output->result_rect = res_rect;
    extra->output->max_result_rect = max;
    extra->output->solid = FALSE;
    extra->output->flags = PF_RenderOutputFlag_RETURNS_EXTRA_PIXELS;
    // the GPU (DupliX's Fast): CUDA and one Source (several are put side by side on the CPU only); DUPLIX_FAST_CPU=1
    // (tests) never
    int sources = 0;
    for (int k = 0; k <= kLayers; k++) sources += pre->has[k] ? 1 : 0;
    static const bool cpuOnly = GetEnvironmentVariableA("DUPLIX_FAST_CPU", nullptr, 0) > 0;
    if (extra->input->what_gpu == PF_GPU_Framework_CUDA && sources <= 1 && !cpuOnly && rnd::GpuRasterUsable())
        extra->output->flags |= PF_RenderOutputFlag_GPU_RENDER_POSSIBLE;
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) < 200)
        Log("prerender: t %.3f, %zu elements, %zu copies drawn, out (%d,%d)-(%d,%d), request (%d,%d)-(%d,%d), ds %.3f/%.3f%s",
            tSec, res.elements.size(), pre->copies.size(), res_rect.left, res_rect.top, res_rect.right, res_rect.bottom,
            want.left, want.top, want.right, want.bottom, dsx, dsy, res.warnings.empty() ? "" : " (warnings)");
    return PF_Err_NONE;
}

namespace {

int WorldBpc(PF_InData* in_data, PF_EffectWorld* w)
{
    PF_WorldSuite2* ws = nullptr;
    PF_PixelFormat fmt = PF_PixelFormat_INVALID;
    if (in_data->pica_basicP->AcquireSuite(kPFWorldSuite, kPFWorldSuiteVersion2, (const void**)&ws) != kSPNoError || !ws) return 0;
    ws->PF_GetPixelFormat(w, &fmt);
    in_data->pica_basicP->ReleaseSuite(kPFWorldSuite, kPFWorldSuiteVersion2);
    switch (fmt) {
    case PF_PixelFormat_ARGB32: return 8;
    case PF_PixelFormat_ARGB64: return 16;
    case PF_PixelFormat_ARGB128: return 32;
    default: return 0;
    }
}

size_t PxBytes(int bpc) { return bpc == 8 ? 4 : bpc == 16 ? 8 : 16; }

// A 3D layer's texture kept for this frame (Hidden by 3D Layers), as the rasterizer reads it
struct OccTexView {
    const void* base = nullptr;
    int w = 0, h = 0;
    long rb = 0;
    int bpc = 0;
    double m3[9] = {};
};

// The textures classic 3D asked for this frame on this thread, matched to the 3D layers (an entry with base null:
// none for that layer); disposed when it goes (DupliX's KeptTextures / MatchOccTextures)
struct KeptTextures {
    std::vector<OccTexture> texs;
    std::vector<OccTexView> tex;
    KeptTextures(PF_InData* in_data, const Pre* f)
    {
        if (!f || f->occ.empty()) return;
        OccCaptureTake(&texs);
        Suite<AEGP_WorldSuite3> ws(in_data->pica_basicP, kAEGPWorldSuite, kAEGPWorldSuiteVersion3);
        tex.resize(f->occ.size());
        for (size_t k = 0; ws && k < f->occ.size(); k++) {
            const OccTexture* t = nullptr;
            for (const OccTexture& x : texs)
                if (x.layerId == f->occ[k].layerId && x.compItemId == f->compItemId) t = &x;
            if (!t) continue;
            A_long w = 0, h = 0;
            A_u_long rb = 0;
            AEGP_WorldType type = AEGP_WorldType_NONE;
            if (ws->AEGP_GetType(t->world, &type) || ws->AEGP_GetSize(t->world, &w, &h) || ws->AEGP_GetRowBytes(t->world, &rb)) continue;
            OccTexView& o = tex[k];
            if (type == AEGP_WorldType_8) {
                PF_Pixel8* p = nullptr;
                if (!ws->AEGP_GetBaseAddr8(t->world, &p)) o.base = p, o.bpc = 8;
            } else if (type == AEGP_WorldType_16) {
                PF_Pixel16* p = nullptr;
                if (!ws->AEGP_GetBaseAddr16(t->world, &p)) o.base = p, o.bpc = 16;
            } else if (type == AEGP_WorldType_32) {
                PF_PixelFloat* p = nullptr;
                if (!ws->AEGP_GetBaseAddr32(t->world, &p)) o.base = p, o.bpc = 32;
            }
            o.w = (int)w, o.h = (int)h, o.rb = (long)rb;
            std::memcpy(o.m3, t->m3, sizeof(o.m3));
        }
    }
    ~KeptTextures() { OccDispose(texs); }
    KeptTextures(const KeptTextures&) = delete;
    KeptTextures& operator=(const KeptTextures&) = delete;
};

// The 3D layers as the rasterizer cuts with them, seen by `cam` at `places` (one motion blur sample, or the frame)
std::vector<rnd::RasterOccluder> OccludersFor(const Pre& f, const rnd::CameraView& cam, const std::vector<Pre::OccLayer>& places,
                                              const std::vector<OccTexView>& tex)
{
    std::vector<rnd::RasterOccluder> occ;
    for (size_t k = 0; k < places.size() && k < tex.size(); k++) {
        const OccTexView& t = tex[k];
        if (!t.base) continue;
        // the texture's px -> the render's (downsampled) layer px is m3: full-resolution layer px -> texture px is
        // diag(ds) * m3^-1 (row vectors); its full-resolution layer rect for the camera check
        double inv[9], texRect[4];
        if (!rnd::Invert3(t.m3, inv)) continue;
        rnd::TextureLayerRect(t.m3, t.w, t.h, texRect);
        const double full[4] = {texRect[0] / f.dsX, texRect[1] / f.dsY, texRect[2] / f.dsX, texRect[3] / f.dsY};
        rnd::RasterOccluder ro;
        const double I4[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        if (!rnd::CopyHomography(cam, places[k].toWorld, I4, full, ro.screenToLayer)) continue;  // reaches the camera
        const double S[9] = {f.dsX, 0, 0, 0, f.dsY, 0, 0, 0, 1};
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) ro.layerToTex[r * 3 + c] = S[r * 3] * inv[c] + S[r * 3 + 1] * inv[3 + c] + S[r * 3 + 2] * inv[6 + c];
        ro.data = t.base, ro.width = t.w, ro.height = t.h, ro.rowBytes = t.rb, ro.bpc = t.bpc;
        ro.opacity = places[k].opacity;
        occ.push_back(ro);
    }
    return occ;
}

// The frame's copies, or motion blur's samples (averaged), as the rasterizers (CPU and GPU) take them.
struct SampleLists {
    std::vector<std::vector<rnd::RasterCopy>> copies;
    std::vector<std::vector<rnd::RasterOccluder>> occ;
    std::vector<rnd::RasterSample> samples;  // pointing into copies and occ
    size_t n = 0, nOcc = 0;
};
// srcW / srcH: each Source's checked-out size (0: not there); offX: its place in the atlas when `atlas` (several
// Sources side by side in one image), else every Source's buffer starts at 0. The homography is moved to the buffer
// (src's origin 0): on the CPU the same pixels as DupliX's Fast (12/01: its origin given instead, 2 px of 12,517
// rounded the other way).
void BuildLists(const Pre& pre, const int* srcW, const int* srcH, const int* offX, bool atlas, const std::vector<OccTexView>& tex,
                SampleLists* out)
{
    auto list = [&](const rnd::CameraView& cam, const double* W, const std::vector<FastCopy>& in) {
        std::vector<rnd::RasterCopy> copies;
        copies.reserve(in.size());
        for (const FastCopy& c : in) {
            const int w = srcW[c.src], h = srcH[c.src];
            if (w <= 0 || h <= 0) continue;
            const SourceRect& s = pre.src[c.src];
            // the Source's checked-out pixels in full-resolution layer px
            const double rect[4] = {s.rect.left / pre.dsX, s.rect.top / pre.dsY, (s.rect.left + w) / pre.dsX, (s.rect.top + h) / pre.dsY};
            rnd::RasterCopy rc;
            if (!rnd::CopyHomography(cam, W, c.m4, rect, rc.screenToSrc)) continue;  // at or behind the camera
            rc.opacity = c.opacity;
            rc.depth = rnd::CopyDepth(cam, W, c.m4, s.cx, s.cy);
            // to src's buffer px (its origin 0): this Source's layer px u -> u + (its place in the atlas - rect.left) / ds
            const double tx = ((atlas ? offX[c.src] : 0) - s.rect.left) / pre.dsX, ty = (0.0 - s.rect.top) / pre.dsY;
            for (int r = 0; r < 3; r++) {
                double* hm = rc.screenToSrc + r * 3;
                hm[0] += tx * hm[2], hm[1] += ty * hm[2];
            }
            if (atlas) rc.clipX0 = offX[c.src], rc.clipY0 = 0, rc.clipX1 = offX[c.src] + w, rc.clipY1 = h;
            copies.push_back(rc);
        }
        return copies;
    };
    if (pre.mb.empty()) {
        out->copies.push_back(list(pre.cam, pre.W, pre.copies));
        out->occ.push_back(OccludersFor(pre, pre.cam, pre.occ, tex));
    }
    for (const Pre::Sample& s : pre.mb) {
        out->copies.push_back(list(s.cam, s.W, s.copies));
        out->occ.push_back(OccludersFor(pre, s.cam, s.occ, tex));
    }
    for (size_t i = 0; i < out->copies.size(); i++) {
        out->samples.push_back({out->copies[i].data(), (int)out->copies[i].size(), out->occ[i].data(), (int)out->occ[i].size()});
        out->n += out->copies[i].size(), out->nOcc += out->occ[i].size();
    }
}

// The copies drawn into outW by DupliX's Fast rasterizer (src/core/raster.h: far to near, bilinear, straight alpha in
// and out). Every Source has outW's depth (AE converts the layers to the project's). One Source is read as it is;
// several are put side by side in one image (2 px apart) and each copy reads only its own (RasterCopy's clip).
bool DrawFast(PF_InData* in_data, const Pre& pre, PF_EffectWorld* const* worlds, PF_EffectWorld* outW, int bpc, size_t* drawn)
{
    rnd::RasterImage dst = {outW->data, (int)outW->width, (int)outW->height, (long)outW->rowbytes, bpc, (int)outW->origin_x,
                            (int)outW->origin_y};
    // the output is in layer px: screen px = layer px - anchor + comp centre
    dst.screenShiftX = pre.cam.compW / 2 - pre.anchorX;
    dst.screenShiftY = pre.cam.compH / 2 - pre.anchorY;
    int used[kLayers + 1], nu = 0;
    for (int k = 0; k <= kLayers; k++)
        if (pre.has[k] && worlds[k] && worlds[k]->data && worlds[k]->width > 0 && worlds[k]->height > 0) used[nu++] = k;
    int offX[kLayers + 1] = {};
    rnd::RasterImage src = {nullptr, 0, 0, 0, bpc, 0, 0};
    thread_local std::vector<char> atlas;  // kept per render thread (MFR): no new buffer's page faults every frame
    const size_t pb = PxBytes(bpc);
    if (nu == 1) {
        const PF_EffectWorld* w = worlds[used[0]];
        src = {w->data, (int)w->width, (int)w->height, (long)w->rowbytes, bpc, 0, 0};
    } else if (nu > 1) {
        int aw = 0, ah = 0;
        for (int i = 0; i < nu; i++) {
            offX[used[i]] = aw;
            aw += (int)worlds[used[i]]->width + 2;
            ah = std::max(ah, (int)worlds[used[i]]->height);
        }
        const size_t rb = (size_t)aw * pb;
        atlas.assign(rb * (size_t)ah, 0);
        for (int i = 0; i < nu; i++) {
            const PF_EffectWorld* w = worlds[used[i]];
            for (int y = 0; y < w->height; y++)
                std::memcpy(&atlas[(size_t)y * rb + (size_t)offX[used[i]] * pb], (const char*)w->data + (size_t)y * w->rowbytes,
                            (size_t)w->width * pb);
        }
        src = {atlas.data(), aw, ah, (long)rb, bpc, 0, 0};
    }
    int sw[kLayers + 1] = {}, sh[kLayers + 1] = {};
    for (int i = 0; i < nu; i++) sw[used[i]] = (int)worlds[used[i]]->width, sh[used[i]] = (int)worlds[used[i]]->height;
    // Hidden by 3D Layers: the 3D layers' textures classic 3D asked for this frame on this thread
    KeptTextures kept(in_data, &pre);
    SampleLists lists;
    BuildLists(pre, sw, sh, offX, nu > 1, kept.tex, &lists);
    *drawn = lists.n;
    if (!pre.occ.empty()) {
        static std::atomic<int> logged{0};
        if (OccTrace())
            Log("occ trace: draw comp %d %dx%d, %zu 3D layer(s), %zu texture(s) kept, %zu occluder(s), thread %lu", pre.compItemId,
                (int)outW->width, (int)outW->height, pre.occ.size(), kept.texs.size(), lists.nOcc, GetCurrentThreadId());
        else if (logged.fetch_add(1) < 20)
            Log("occ: %zu 3D layer(s), %zu texture(s) kept, %zu occluder(s) in %zu sample(s)", pre.occ.size(), kept.texs.size(),
                lists.nOcc, lists.samples.size());
    }
    const unsigned hw = std::thread::hardware_concurrency();
    // many large copies take long: stop when AE cancels (scrubbing, the render queue's stop)
    auto aborted = [in_data]() { return in_data->inter.abort && PF_ABORT(in_data) != PF_Err_NONE; };
    return rnd::RasterizeSamples(src, lists.samples.data(), (int)lists.samples.size(), pre.dsX, pre.dsY, dst, hw ? (int)hw : 4,
                                 aborted);
}

// CUDA devices AE has set up for this effect whose kernel loaded (GPU_DEVICE_SETUP)
std::atomic<int> g_cudaDevices{0};

}  // namespace

PF_Err GpuDeviceSetup(PF_InData* in_data, PF_OutData* out_data, PF_GPUDeviceSetupExtra* extra)
{
    // DupliX's Fast on the GPU: CUDA only (the kernel is loaded now, so a driver that cannot run it is known before the
    // first frame: the frames are drawn on the CPU then). gpu_data = the context, for setdown.
    if (extra->input->what_gpu != PF_GPU_Framework_CUDA) return PF_Err_NONE;
    Suite<PF_GPUDeviceSuite1> gs(in_data->pica_basicP, kPFGPUDeviceSuite, kPFGPUDeviceSuiteVersion1);
    PF_GPUDeviceInfo info;
    AEFX_CLR_STRUCT(info);
    if (!gs || gs->GetDeviceInfo(in_data->effect_ref, extra->input->device_index, &info)) return PF_Err_NONE;
    const bool ok = rnd::GpuRasterPrepare(info.contextPV);
    extra->output->gpu_data = info.contextPV;
    if (ok) {
        g_cudaDevices++;
        out_data->out_flags2 = PF_OutFlag2_SUPPORTS_GPU_RENDER_F32;
    }
    Log("gpu: device %u (CUDA): the kernel %s", (unsigned)extra->input->device_index, ok ? "loaded" : "not loaded (the CPU draws)");
    return PF_Err_NONE;
}

PF_Err GpuDeviceSetdown(PF_GPUDeviceSetdownExtra* extra)
{
    if (extra->input->what_gpu == PF_GPU_Framework_CUDA) {
        if (g_cudaDevices > 0) g_cudaDevices--;
        rnd::GpuRasterForget(extra->input->gpu_data);
    }
    return PF_Err_NONE;
}

// The GPU render (PreRender offers it for CUDA and one Source only): AE's GPU worlds are BGRA float, straight alpha, as
// the GPU rasterizer takes them; on its failure the CPU rasterizer draws into AE's buffers (DupliX's FastSmartRenderGpu).
PF_Err SmartRenderGpu(PF_InData* in_data, PF_OutData* out_data, PF_SmartRenderExtra* extra)
{
    (void)out_data;
    const Pre* pre = (const Pre*)extra->input->pre_render_data;
    if (!pre || extra->input->what_gpu != PF_GPU_Framework_CUDA) return PF_Err_INTERNAL_STRUCT_DAMAGED;
    int si = -1;
    for (int k = 0; k <= kLayers; k++)
        if (pre->has[k]) si = k;
    PF_EffectWorld* inW = nullptr;
    PF_EffectWorld* outW = nullptr;
    PF_Err err = PF_Err_NONE;
    if (si >= 0) err = extra->cb->checkout_layer_pixels(in_data->effect_ref, si == kOwn ? kInputId : 1 + si, &inW);
    if (!err) err = extra->cb->checkout_output(in_data->effect_ref, &outW);
    Suite<PF_GPUDeviceSuite1> gs(in_data->pica_basicP, kPFGPUDeviceSuite, kPFGPUDeviceSuiteVersion1);
    PF_GPUDeviceInfo info;
    AEFX_CLR_STRUCT(info);
    void* src = nullptr;
    void* dst = nullptr;
    if (!err && (!gs || !outW)) err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    if (!err) err = gs->GetDeviceInfo(in_data->effect_ref, extra->input->device_index, &info);
    if (!err) err = gs->GetGPUWorldData(in_data->effect_ref, outW, &dst);
    if (!err && inW) err = gs->GetGPUWorldData(in_data->effect_ref, inW, &src);
    if (!err) {
        // the copy lists in AE's GPU memory (AE can purge its caches for them when memory is short)
        rnd::GpuAllocator al;
        const PF_ProgPtr ref = in_data->effect_ref;
        const A_u_long dev = extra->input->device_index;
        PF_GPUDeviceSuite1* gsp = gs.s;
        al.alloc = [gsp, ref, dev](size_t bytes) -> void* {
            void* p = nullptr;
            return gsp->AllocateDeviceMemory(ref, dev, bytes, &p) ? nullptr : p;
        };
        al.free = [gsp, ref, dev](void* p) { gsp->FreeDeviceMemory(ref, dev, p); };
        // origin 0: BuildLists moves the homography to the Source's buffer
        rnd::GpuImage gin = {src, inW ? (int)inW->width : 0, inW ? (int)inW->height : 0, inW ? (long)inW->rowbytes : 0, 0, 0};
        rnd::GpuImage gout = {dst, (int)outW->width, (int)outW->height, (long)outW->rowbytes, (int)outW->origin_x, (int)outW->origin_y};
        gout.screenShiftX = pre->cam.compW / 2 - pre->anchorX;
        gout.screenShiftY = pre->cam.compH / 2 - pre->anchorY;
        int sw[kLayers + 1] = {}, sh[kLayers + 1] = {}, offX[kLayers + 1] = {};
        if (si >= 0 && inW) sw[si] = (int)inW->width, sh[si] = (int)inW->height;
        KeptTextures kept(in_data, pre);  // Hidden by 3D Layers (AE's CPU worlds: uploaded once for all the samples)
        SampleLists lists;
        BuildLists(*pre, sw, sh, offX, false, kept.tex, &lists);
        if (OccTrace() && !pre->occ.empty())
            Log("occ trace: draw (gpu) comp %d %dx%d, %zu 3D layer(s), %zu texture(s) kept, %zu occluder(s), thread %lu", pre->compItemId,
                (int)outW->width, (int)outW->height, pre->occ.size(), kept.texs.size(), lists.nOcc, GetCurrentThreadId());
        auto aborted = [in_data]() { return in_data->inter.abort && PF_ABORT(in_data) != PF_Err_NONE; };
        rnd::GpuRasterStatus st = rnd::GpuRasterizeSamples(info.contextPV, info.command_queuePV, gin, gout, lists.samples.data(),
                                                           (int)lists.samples.size(), pre->dsX, pre->dsY, aborted, &al);
        const bool viaCpu = st == rnd::kGpuFailed;
        if (viaCpu)
            st = rnd::GpuRasterizeSamplesOnCpu(info.contextPV, info.command_queuePV, gin, gout, lists.samples.data(),
                                               (int)lists.samples.size(), pre->dsX, pre->dsY, aborted);
        static std::atomic<int> logged{0};
        if (logged.fetch_add(1) < 50 || st != rnd::kGpuOk || viaCpu)
            Log("render (gpu): %zu copies, %zu sample(s), status %d%s, output %d x %d", lists.n, lists.samples.size(), (int)st,
                viaCpu ? " (drawn on the CPU)" : "", (int)outW->width, (int)outW->height);
        err = st == rnd::kGpuOk ? PF_Err_NONE : st == rnd::kGpuAborted ? PF_Interrupt_CANCEL : PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    if (inW) extra->cb->checkin_layer_pixels(in_data->effect_ref, si == kOwn ? kInputId : 1 + si);
    return err;
}

PF_Err SmartRender(PF_InData* in_data, PF_OutData* out_data, PF_SmartRenderExtra* extra)
{
    (void)out_data;
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    const Pre* pre = (const Pre*)extra->input->pre_render_data;
    PF_EffectWorld* outW = nullptr;
    PF_EffectWorld* worlds[kLayers + 1] = {};
    PF_Err err = PF_Err_NONE;
    // the layers' pixels before the output (the other way round, AE answered BAD_CALLBACK_PARAM for the input)
    if (pre) {
        if (pre->has[kOwn]) {
            const PF_Err e = extra->cb->checkout_layer_pixels(in_data->effect_ref, kInputId, &worlds[kOwn]);
            if (e || !worlds[kOwn]) {
                Log("render: this layer's pixels: err %d (world %p)", (int)e, (void*)worlds[kOwn]);
                worlds[kOwn] = nullptr;
            }
        }
        for (int k = 0; k < kLayers; k++)
            if (pre->has[k] && extra->cb->checkout_layer_pixels(in_data->effect_ref, 1 + k, &worlds[k])) worlds[k] = nullptr;
    }
    err = extra->cb->checkout_output(in_data->effect_ref, &outW);
    if (err) Log("render: output failed (%d)", (int)err);
    if (!err && outW && pre) {
        const auto t1 = Clock::now();
        const int bpc = WorldBpc(in_data, outW);
        size_t drawn = 0;
        if (!bpc) {
            Log("render: unknown pixel format");
            err = PF_Err_BAD_CALLBACK_PARAM;
        } else if (!DrawFast(in_data, *pre, worlds, outW, bpc, &drawn)) {
            err = PF_Interrupt_CANCEL;
        }
        static std::atomic<int> logged{0};
        auto ms = [](Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); };
        static const bool prof = GetEnvironmentVariableA("DUPLIX_PROFILE", nullptr, 0) > 0;
        if (logged.fetch_add(1) < 200 || prof)
            Log("render: %zu copies drawn of %zu, %d bpc, output %d x %d, own layer %d x %d: checkout %.1f ms, draw %.1f ms", drawn,
                pre->copies.size(), bpc, (int)outW->width, (int)outW->height, worlds[kOwn] ? (int)worlds[kOwn]->width : 0,
                worlds[kOwn] ? (int)worlds[kOwn]->height : 0, ms(t1 - t0), ms(Clock::now() - t1));
    }
    if (err && err != PF_Interrupt_CANCEL) Log("render: failed (%d)", (int)err);
    for (int k = 0; k < kLayers; k++)
        if (worlds[k]) extra->cb->checkin_layer_pixels(in_data->effect_ref, 1 + k);
    if (worlds[kOwn]) extra->cb->checkin_layer_pixels(in_data->effect_ref, kInputId);
    return err;
}

}  // namespace dx2
