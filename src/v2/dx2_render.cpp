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
#include "core/raster.h"
#include "core/world.h"
#include "gpu/gpu_raster.h"

#include <immintrin.h>
#include <ppl.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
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
    // motion blur (DupliX's BuildMotionBlur): the camera, the virtual layer and the copies at the shutter's sample
    // times, the graph evaluated at each; empty when nothing moves across the shutter or this layer's blur is off
    struct Sample {
        rnd::CameraView cam{};
        double W[16] = {};
        std::vector<FastCopy> copies;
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

}  // namespace

PF_Err PreRender(PF_InData* in_data, PF_OutData* out_data, PF_PreRenderExtra* extra)
{
    (void)out_data;
    auto* pre = new Pre();
    extra->output->pre_render_data = pre;
    extra->output->delete_pre_render_data_func = DeletePre;
    const double dsx = Ratio(in_data->downsample_x), dsy = Ratio(in_data->downsample_y);
    const double tSec = in_data->time_scale ? (double)in_data->current_time / in_data->time_scale : 0;

    // the graph and the seed (checked out at the frame's time)
    std::shared_ptr<const dx5::Graph> g;
    int seed = 0;
    PF_ParamDef d;
    AEFX_CLR_STRUCT(d);
    if (!PF_CHECKOUT_PARAM(in_data, P_GRAPH, in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
        g = GraphOf(d.u.arb_d.value);
        PF_CHECKIN_PARAM(in_data, &d);
    }
    if (!g) g = std::make_shared<dx5::Graph>();
    // the hidden revision, read so that it is one of this frame's inputs: AE draws the frame again when it changes
    // (it does not for the graph data written by the editor: 11/29, tests/ae/run_dx2_live.ps1)
    AEFX_CLR_STRUCT(d);
    if (!PF_CHECKOUT_PARAM(in_data, P_REVISION, in_data->current_time, in_data->time_step, in_data->time_scale, &d))
        PF_CHECKIN_PARAM(in_data, &d);
    AEFX_CLR_STRUCT(d);
    if (!PF_CHECKOUT_PARAM(in_data, P_SEED, in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
        seed = d.u.sd.value;
        PF_CHECKIN_PARAM(in_data, &d);
    }
    // the macros the graph reads, at this frame's time; another time (later: births) is checked out when asked
    const uint32_t usedM = dx5::UsedMacros(*g), usedI = dx5::UsedIntMacros(*g);
    double now[kMacros] = {};
    for (int k = 0; k < kMacros; k++) {
        now[k] = dx5::MacroDefault(k);
        if (!(usedM >> k & 1)) continue;
        AEFX_CLR_STRUCT(d);
        if (!PF_CHECKOUT_PARAM(in_data, MacroParam(k), in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
            now[k] = d.u.fs_d.value;
            PF_CHECKIN_PARAM(in_data, &d);
        }
    }
    int64_t nowI[kIntMacros] = {};
    for (int k = 0; k < kIntMacros; k++) {
        nowI[k] = dx5::IntMacroDefault(k);
        if (!(usedI >> k & 1)) continue;
        AEFX_CLR_STRUCT(d);
        if (!PF_CHECKOUT_PARAM(in_data, IntParam(k), in_data->current_time, in_data->time_step, in_data->time_scale, &d)) {
            nowI[k] = d.u.sd.value;
            PF_CHECKIN_PARAM(in_data, &d);
        }
    }
    auto intMacro = [&](int k, double t) -> int64_t {
        if (k < 0 || k >= kIntMacros) return 0;
        if (t == tSec) return nowI[k];
        const A_long at = (A_long)std::llround(t * in_data->time_scale);
        PF_ParamDef m;
        AEFX_CLR_STRUCT(m);
        if (PF_CHECKOUT_PARAM(in_data, IntParam(k), at, in_data->time_step, in_data->time_scale, &m)) return nowI[k];
        const int64_t v = m.u.sd.value;
        PF_CHECKIN_PARAM(in_data, &m);
        return v;
    };
    auto macro = [&](int k, double t) -> double {
        if (k < 0 || k >= kMacros) return 0;
        if (t == tSec) return now[k];
        const A_long at = (A_long)std::llround(t * in_data->time_scale);
        PF_ParamDef m;
        AEFX_CLR_STRUCT(m);
        if (PF_CHECKOUT_PARAM(in_data, MacroParam(k), at, in_data->time_step, in_data->time_scale, &m)) return now[k];
        const double v = m.u.fs_d.value;
        PF_CHECKIN_PARAM(in_data, &m);
        return v;
    };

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
    const uint32_t usedL = dx5::UsedLayers(*g);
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
    ctx.macro = macro;
    ctx.intMacro = intMacro;
    ctx.layersSet = layersSet;
    const dxg::EvalResult res = dx5::Evaluate(*g, ctx);
    Dump(tSec, (int)in_result.ref_width, (int)in_result.ref_height, res);
    // what went wrong, for the editor (the Overview has room for one line only)
    // (keyed by the instance this render's copy came from: the editor's)
    const A_u_longlong origin = OriginId(in_data);
    ReportProblems(origin, g->revision, res.warnings);
    // the values of the macros the graph reads at this frame, for the editor (a macro wired to a value shows it)
    ReportMacroValues(origin, now, nowI, usedM, usedI);

    // the camera, the comp and the anchor (without them nothing is drawn, as in DupliX's Fast)
    const bool ok = FastSetup(in_data, in_data->current_time, pre);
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
    if (ok) build(res, &pre->copies);

    // Motion blur (DupliX's BuildMotionBlur): this layer's shutter (0 when its Motion Blur, the comp's or the render
    // settings' is off); the comp's Samples Per Frame, sample i at i / S of the shutter (as AE's 3D motion blur). Each
    // sample has the camera, the anchor and the graph at its time; kept only when something moves.
    const double angle = FIX_2_FLOAT(in_data->shutter_angle), phase = FIX_2_FLOAT(in_data->shutter_phase);
    if (ok && angle > 0 && GetEnvironmentVariableA("DUPLIX_FAST_NOMB", nullptr, 0) == 0) {
        const int S = MotionBlurSamples(in_data);
        std::vector<Pre::Sample> samples;
        bool moved = false;
        for (int i = 0; i < S; i++) {
            const A_long t = in_data->current_time + (A_long)std::llround((phase + angle * i / S) * in_data->time_step);
            Pre at;
            Pre::Sample s;
            s.cam = pre->cam;
            std::memcpy(s.W, pre->W, sizeof(s.W));
            if (FastSetup(in_data, t, &at)) {
                s.cam = at.cam;
                std::memcpy(s.W, at.W, sizeof(s.W));
                FrameCameraAt(in_data, *pre, t, &s.cam);
            }
            dx5::EvalContext ci = ctx;
            ci.time = in_data->time_scale ? (double)t / in_data->time_scale : 0;
            build(dx5::Evaluate(*g, ci), &s.copies);
            moved |= std::memcmp(s.W, pre->W, sizeof(s.W)) != 0 ||
                     std::memcmp(s.cam.camToWorld, pre->cam.camToWorld, sizeof(s.cam.camToWorld)) != 0 || s.cam.dist != pre->cam.dist ||
                     s.copies.size() != pre->copies.size();
            for (size_t k = 0; !moved && k < s.copies.size(); k++)
                moved = s.copies[k].src != pre->copies[k].src || s.copies[k].opacity != pre->copies[k].opacity ||
                        std::memcmp(s.copies[k].m4, pre->copies[k].m4, sizeof(s.copies[k].m4)) != 0;
            samples.push_back(std::move(s));
        }
        if (moved) pre->mb = std::move(samples);
    }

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

// The frame's copies, or motion blur's samples (averaged), as the rasterizers (CPU and GPU) take them.
struct SampleLists {
    std::vector<std::vector<rnd::RasterCopy>> copies;
    std::vector<rnd::RasterSample> samples;  // pointing into copies
    size_t n = 0;
};
// srcW / srcH: each Source's checked-out size (0: not there); offX: its place in the atlas when `atlas` (several
// Sources side by side in one image), else every Source's buffer starts at 0. The homography is moved to the buffer
// (src's origin 0): on the CPU the same pixels as DupliX's Fast (12/01: its origin given instead, 2 px of 12,517
// rounded the other way).
void BuildLists(const Pre& pre, const int* srcW, const int* srcH, const int* offX, bool atlas, SampleLists* out)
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
    if (pre.mb.empty()) out->copies.push_back(list(pre.cam, pre.W, pre.copies));
    for (const Pre::Sample& s : pre.mb) out->copies.push_back(list(s.cam, s.W, s.copies));
    for (std::vector<rnd::RasterCopy>& l : out->copies) {
        out->samples.push_back({l.data(), (int)l.size(), nullptr, 0});
        out->n += l.size();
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
    SampleLists lists;
    BuildLists(pre, sw, sh, offX, nu > 1, &lists);
    *drawn = lists.n;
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
        SampleLists lists;
        BuildLists(*pre, sw, sh, offX, false, &lists);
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
        if (logged.fetch_add(1) < 200)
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
