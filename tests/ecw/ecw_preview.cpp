// The Effect Controls without After Effects: loads an effect plug-in (.aex), asks it for its parameters
// (PF_Cmd_PARAMS_SETUP) and has it draw its custom UI (PF_Cmd_EVENT, PF_Event_DRAW) onto a stand-in for AE's Drawbot,
// drawn with GDI+, then saves a PNG of the panel.
//
// The plug-in's own drawing is real (its code runs as in AE). What AE draws itself (twirls, stopwatches, names,
// values) is NOT AE's: it is an approximation from a screenshot of AE 2025 (11/30, 100% scale), only there to show
// where the plug-in's drawing lands. Behaviour seen in AE and copied here: a row with PF_PUI_TOPIC gets a title area
// that starts left of the stopwatch; AE draws the stopwatch and the name over it afterwards and draws no value
// (a NO_DATA row has neither). A PF_PUI_CONTROL area starts 27 px under the row above (an empty title row and a gap)
// and the next row starts 4 px under it (AE's log, 11/30).
//
//   ecw_preview.exe <plugin.aex> <out.png> [--width 300] [--font 12] [--graph <graph text file>] [--show-all] [--on <checkbox name>]
//
// Rows shown: everything AE would show, except that rows the plug-in hides through AEGP at run time (unused macros)
// cannot be known here: an "Mn" / "In" row is shown when the graph names that macro (--show-all: all). The macros'
// names AE shows beside them (dx2_rowname.cpp, inside AE) are not drawn here.
#include "AEConfig.h"

#include <windows.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "entry.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AE_EffectSuites.h"
#include "AE_EffectUI.h"
#include "SPBasic.h"
#include "adobesdk/DrawbotSuite.h"

#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

namespace {

// ---- AE's layout (approximate: measured on a screenshot, 100% scale) ----
constexpr int kRowH = 23;           // one parameter row
constexpr int kTwirlX = 20;         // a topic's twirl
constexpr int kIndent = 20;         // per topic level
constexpr int kStopwatchX = 45;     // the stopwatch's left at level 0 (65 inside a topic)
constexpr int kNameAfterWatch = 19; // the name starts this far right of the stopwatch's left
constexpr int kTitleBeforeWatch = 26;  // a PF_PUI_TOPIC title area starts this far left of the stopwatch
constexpr int kTitleW = 262;        // its width (AE's log, 11/30)
constexpr int kBaseline = 15;       // text baseline below the row's top

const Color kPanel(255, 0x23, 0x23, 0x23), kAeText(255, 0xC0, 0xC0, 0xC0), kAeValue(255, 0x3A, 0x8E, 0xE6),
    kAeDim(255, 0x80, 0x80, 0x80);

// ---- the Drawbot stand-in ----
struct Obj {
    int refs = 1;
    virtual ~Obj() = default;
};
struct PenObj : Obj {
    Color c;
    float w = 1;
};
struct BrushObj : Obj {
    Color c;
};
struct FontObj : Obj {
    float size = 12;
};
struct PathObj : Obj {
    GraphicsPath p;
    PointF cur;
};
struct Surface {
    Graphics* g = nullptr;
    std::vector<GraphicsState> states;
    float fontSize = 12;
};
Surface g_surface;
int g_drawRefTag, g_supplierTag;

Color ToColor(const DRAWBOT_ColorRGBA* c)
{
    auto b = [](float v) { return (BYTE)std::clamp((int)std::lround(v * 255), 0, 255); };
    return Color(b(c->alpha), b(c->red), b(c->green), b(c->blue));
}

SPErr GetSupplier(DRAWBOT_DrawRef, DRAWBOT_SupplierRef* s) { return *s = (DRAWBOT_SupplierRef)&g_supplierTag, 0; }
SPErr GetSurface(DRAWBOT_DrawRef, DRAWBOT_SurfaceRef* s) { return *s = (DRAWBOT_SurfaceRef)&g_surface, 0; }
DRAWBOT_DrawbotSuite1 g_drawSuite = {GetSupplier, GetSurface};

SPErr NewPen(DRAWBOT_SupplierRef, const DRAWBOT_ColorRGBA* c, float w, DRAWBOT_PenRef* out)
{
    auto* p = new PenObj;
    p->c = ToColor(c), p->w = w;
    return *out = (DRAWBOT_PenRef)p, 0;
}
SPErr NewBrush(DRAWBOT_SupplierRef, const DRAWBOT_ColorRGBA* c, DRAWBOT_BrushRef* out)
{
    auto* b = new BrushObj;
    b->c = ToColor(c);
    return *out = (DRAWBOT_BrushRef)b, 0;
}
SPErr SupportsText(DRAWBOT_SupplierRef, DRAWBOT_Boolean* b) { return *b = 1, 0; }
SPErr DefaultFontSize(DRAWBOT_SupplierRef, float* f) { return *f = g_surface.fontSize, 0; }
SPErr NewDefaultFont(DRAWBOT_SupplierRef, float size, DRAWBOT_FontRef* out)
{
    auto* f = new FontObj;
    f->size = size;
    return *out = (DRAWBOT_FontRef)f, 0;
}
SPErr NewImage(DRAWBOT_SupplierRef, int, int, int, DRAWBOT_PixelLayout, const void*, DRAWBOT_ImageRef*) { return 1; }
SPErr NewPath(DRAWBOT_SupplierRef, DRAWBOT_PathRef* out) { return *out = (DRAWBOT_PathRef) new PathObj, 0; }
SPErr No(DRAWBOT_SupplierRef, DRAWBOT_Boolean* b) { return *b = 0, 0; }
SPErr Retain(DRAWBOT_ObjectRef o) { return ((Obj*)o)->refs++, 0; }
SPErr Release(DRAWBOT_ObjectRef o)
{
    if (o && --((Obj*)o)->refs == 0) delete (Obj*)o;
    return 0;
}
DRAWBOT_SupplierSuite1 g_supplierSuite = {NewPen, NewBrush, SupportsText, DefaultFontSize, NewDefaultFont, NewImage,
                                          NewPath, No, No, No, No, Retain, Release};

Surface& S(DRAWBOT_SurfaceRef s) { return *(Surface*)s; }
SPErr Push(DRAWBOT_SurfaceRef s) { return S(s).states.push_back(S(s).g->Save()), 0; }
SPErr Pop(DRAWBOT_SurfaceRef s)
{
    if (S(s).states.empty()) return 1;
    S(s).g->Restore(S(s).states.back());
    S(s).states.pop_back();
    return 0;
}
SPErr PaintRect(DRAWBOT_SurfaceRef s, const DRAWBOT_ColorRGBA* c, const DRAWBOT_RectF32* r)
{
    SolidBrush b(ToColor(c));
    return S(s).g->FillRectangle(&b, r->left, r->top, r->width, r->height), 0;
}
SPErr FillPath(DRAWBOT_SurfaceRef s, DRAWBOT_BrushRef b, DRAWBOT_PathRef p, DRAWBOT_FillType t)
{
    auto* path = (PathObj*)p;
    path->p.SetFillMode(t == kDRAWBOT_FillType_EvenOdd ? FillModeAlternate : FillModeWinding);
    SolidBrush brush(((BrushObj*)b)->c);
    return S(s).g->FillPath(&brush, &path->p), 0;
}
SPErr StrokePath(DRAWBOT_SurfaceRef s, DRAWBOT_PenRef pn, DRAWBOT_PathRef p)
{
    Pen pen(((PenObj*)pn)->c, ((PenObj*)pn)->w);
    return S(s).g->DrawPath(&pen, &((PathObj*)p)->p), 0;
}
SPErr Clip(DRAWBOT_SurfaceRef s, DRAWBOT_SupplierRef, const DRAWBOT_Rect32* r)
{
    return S(s).g->IntersectClip(Rect(r->left, r->top, r->width, r->height)), 0;
}
SPErr GetClipBounds(DRAWBOT_SurfaceRef s, DRAWBOT_Rect32* r)
{
    Rect b;
    S(s).g->GetClipBounds(&b);
    r->left = b.X, r->top = b.Y, r->width = b.Width, r->height = b.Height;
    return 0;
}
SPErr IsWithin(DRAWBOT_SurfaceRef, const DRAWBOT_Rect32*, DRAWBOT_Boolean* b) { return *b = 1, 0; }
SPErr Transform(DRAWBOT_SurfaceRef s, const DRAWBOT_MatrixF32* m)
{
    Matrix mx(m->mat[0][0], m->mat[0][1], m->mat[1][0], m->mat[1][1], m->mat[2][0], m->mat[2][1]);
    return S(s).g->MultiplyTransform(&mx), 0;
}

// The text as Drawbot draws it: the origin on the baseline; aligned left, centred or right of it; cut with "..."
// at the truncation width.
void DrawText(Graphics& g, const std::wstring& text, float size, const Color& c, float x, float baseline, int align,
              float maxWidth)
{
    FontFamily family(L"Segoe UI");
    Font font(&family, size, FontStyleRegular, UnitPixel);
    const float ascent = size * family.GetCellAscent(FontStyleRegular) / family.GetEmHeight(FontStyleRegular);
    StringFormat fmt(StringFormatFlagsNoWrap);
    fmt.SetTrimming(maxWidth > 0 ? StringTrimmingEllipsisCharacter : StringTrimmingNone);
    const float w = maxWidth > 0 ? maxWidth : 4000;
    float left = x;
    if (align == kDRAWBOT_TextAlignment_Center) left = x - w * 0.5f, fmt.SetAlignment(StringAlignmentCenter);
    if (align == kDRAWBOT_TextAlignment_Right) left = x - w, fmt.SetAlignment(StringAlignmentFar);
    SolidBrush b(c);
    g.DrawString(text.c_str(), (INT)text.size(), &font, RectF(left, baseline - ascent, w, size * 1.6f), &fmt, &b);
}
SPErr DrawString(DRAWBOT_SurfaceRef s, DRAWBOT_BrushRef b, DRAWBOT_FontRef f, const DRAWBOT_UTF16Char* str,
                 const DRAWBOT_PointF32* o, DRAWBOT_TextAlignment a, DRAWBOT_TextTruncation t, float w)
{
    DrawText(*S(s).g, (const wchar_t*)str, ((FontObj*)f)->size, ((BrushObj*)b)->c, o->x, o->y, a,
             t == kDRAWBOT_TextTruncation_None ? 0 : w);
    return 0;
}
SPErr DrawImage(DRAWBOT_SurfaceRef, DRAWBOT_ImageRef, const DRAWBOT_PointF32*, float) { return 1; }
SPErr SetInterp(DRAWBOT_SurfaceRef, DRAWBOT_InterpolationPolicy) { return 0; }
SPErr GetInterp(DRAWBOT_SurfaceRef, DRAWBOT_InterpolationPolicy* p) { return *p = kDRAWBOT_InterpolationPolicy_Med, 0; }
SPErr SetAA(DRAWBOT_SurfaceRef s, DRAWBOT_AntiAliasPolicy p)
{
    S(s).g->SetSmoothingMode(p == kDRAWBOT_AntiAliasPolicy_None ? SmoothingModeNone : SmoothingModeAntiAlias);
    return 0;
}
SPErr GetAA(DRAWBOT_SurfaceRef, DRAWBOT_AntiAliasPolicy* p) { return *p = kDRAWBOT_AntiAliasPolicy_High, 0; }
SPErr Flush(DRAWBOT_SurfaceRef) { return 0; }
SPErr ScreenScale(DRAWBOT_SurfaceRef, float* f) { return *f = 1, 0; }
DRAWBOT_SurfaceSuite2 g_surfaceSuite = {Push,       Pop,      PaintRect, FillPath, StrokePath, Clip,  GetClipBounds,
                                        IsWithin,   Transform, DrawString, DrawImage, SetInterp, GetInterp, SetAA,
                                        GetAA,      Flush,    ScreenScale};

PathObj& P(DRAWBOT_PathRef p) { return *(PathObj*)p; }
SPErr MoveTo(DRAWBOT_PathRef p, float x, float y)
{
    P(p).p.StartFigure();
    P(p).cur = {x, y};
    return 0;
}
SPErr LineTo(DRAWBOT_PathRef p, float x, float y)
{
    P(p).p.AddLine(P(p).cur, PointF(x, y));
    P(p).cur = {x, y};
    return 0;
}
SPErr BezierTo(DRAWBOT_PathRef p, const DRAWBOT_PointF32* a, const DRAWBOT_PointF32* b, const DRAWBOT_PointF32* c)
{
    P(p).p.AddBezier(P(p).cur, PointF(a->x, a->y), PointF(b->x, b->y), PointF(c->x, c->y));
    P(p).cur = {c->x, c->y};
    return 0;
}
SPErr AddRect(DRAWBOT_PathRef p, const DRAWBOT_RectF32* r)
{
    P(p).p.AddRectangle(RectF(r->left, r->top, r->width, r->height));
    return 0;
}
// Drawbot: 0 degrees at 3 o'clock, the sweep clockwise (y down): the same as GDI+
SPErr AddArc(DRAWBOT_PathRef p, const DRAWBOT_PointF32* c, float r, float start, float sweep)
{
    P(p).p.AddArc(c->x - r, c->y - r, 2 * r, 2 * r, start, sweep);
    const float a = (start + sweep) * 3.14159265f / 180;
    P(p).cur = {c->x + r * std::cos(a), c->y + r * std::sin(a)};
    return 0;
}
SPErr ClosePath(DRAWBOT_PathRef p) { return P(p).p.CloseFigure(), 0; }
DRAWBOT_PathSuite1 g_pathSuite = {MoveTo, LineTo, BezierTo, AddRect, AddArc, ClosePath};

// ---- the host suites ----
PF_Err GetDrawingReference(const PF_ContextH, DRAWBOT_DrawRef* out) { return *out = (DRAWBOT_DrawRef)&g_drawRefTag, 0; }
PF_EffectCustomUISuite1 g_customUi = {GetDrawingReference};

PF_Err AppGetColor(PF_App_ColorType t, PF_App_Color* c)
{
    const Color& x = t == PF_App_Color_PANEL_BACKGROUND ? kPanel : kAeText;
    c->red = (A_u_short)(x.GetR() * 257), c->green = (A_u_short)(x.GetG() * 257), c->blue = (A_u_short)(x.GetB() * 257);
    return 0;
}
PF_Err AppGetBg(PF_App_Color* c) { return AppGetColor(PF_App_Color_PANEL_BACKGROUND, c); }
PFAppSuite6 MakeAppSuite()
{
    PFAppSuite6 s;
    std::memset(&s, 0, sizeof(s));
    s.PF_AppGetBgColor = AppGetBg;
    s.PF_AppGetColor = AppGetColor;
    return s;
}
PFAppSuite6 g_app = MakeAppSuite();

struct Block {
    std::vector<char> data;
};
PF_Handle NewHandle(A_HandleSize n)
{
    auto* b = new Block;
    b->data.resize((size_t)n);
    return (PF_Handle)b;
}
void* LockHandle(PF_Handle h) { return h ? ((Block*)h)->data.data() : nullptr; }
void UnlockHandle(PF_Handle) {}
void DisposeHandle(PF_Handle h) { delete (Block*)h; }
A_HandleSize HandleSize(PF_Handle h) { return h ? (A_HandleSize)((Block*)h)->data.size() : 0; }
PF_Err ResizeHandle(A_HandleSize n, PF_Handle* h)
{
    if (!h || !*h) return PF_Err_BAD_CALLBACK_PARAM;
    ((Block*)*h)->data.resize((size_t)n);
    return 0;
}
PF_HandleSuite1 g_handles = {NewHandle, LockHandle, UnlockHandle, DisposeHandle, HandleSize, ResizeHandle};

std::vector<std::string> g_missing;  // the suites the plug-in asked for and did not get (printed at the end)
SPAPI SPErr AcquireSuite(const char* name, int32 version, const void** suite)
{
    const std::string n = name;
    *suite = nullptr;
    if (n == kDRAWBOT_DrawSuite) *suite = &g_drawSuite;
    else if (n == kDRAWBOT_SupplierSuite) *suite = &g_supplierSuite;
    else if (n == kDRAWBOT_SurfaceSuite) *suite = &g_surfaceSuite;
    else if (n == kDRAWBOT_PathSuite) *suite = &g_pathSuite;
    else if (n == kPFEffectCustomUISuite) *suite = &g_customUi;
    else if (n == kPFAppSuite && version <= kPFAppSuiteVersion6) *suite = &g_app;
    else if (n == kPFHandleSuite) *suite = &g_handles;
    if (*suite) return kSPNoError;
    const std::string m = n + " v" + std::to_string(version);
    if (std::find(g_missing.begin(), g_missing.end(), m) == g_missing.end()) g_missing.push_back(m);
    return kSPSuiteNotFoundError;
}
SPAPI SPErr ReleaseSuite(const char*, int32) { return kSPNoError; }
SPAPI SPBoolean IsEqual(const char* a, const char* b) { return std::strcmp(a, b) == 0; }
SPAPI SPErr AllocateBlock(size_t n, void** p) { return (*p = std::malloc(n)) ? kSPNoError : kSPOutOfMemoryError; }
SPAPI SPErr FreeBlock(void* p) { return std::free(p), kSPNoError; }
SPAPI SPErr ReallocateBlock(void* p, size_t n, void** q) { return (*q = std::realloc(p, n)) ? kSPNoError : kSPOutOfMemoryError; }
SPAPI SPErr Undefined() { return kSPNoError; }
SPBasicSuite g_basic = {AcquireSuite, ReleaseSuite, IsEqual, AllocateBlock, FreeBlock, ReallocateBlock, Undefined};

// ---- the parameters (PF_Cmd_PARAMS_SETUP) ----
std::vector<PF_ParamDef> g_params;  // [0] is the input layer (AE's)
PF_Err AddParam(PF_ProgPtr, PF_ParamIndex, PF_ParamDefPtr def)
{
    g_params.push_back(*def);
    PF_ParamDef& d = g_params.back();
    if (d.param_type == PF_Param_ARBITRARY_DATA) d.u.arb_d.value = d.u.arb_d.dephault;
    return 0;
}
PF_Err RegisterUi(PF_ProgPtr, PF_CustomUIInfo*) { return 0; }

using EffectMainFn = PF_Err (*)(PF_Cmd, PF_InData*, PF_OutData*, PF_ParamDef*[], PF_LayerDef*, void*);

std::wstring Wide(const std::string& s)
{
    std::wstring w(s.size(), L'\0');
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], (int)w.size());
    w.resize((size_t)std::max(n, 0));
    return w;
}

bool SavePng(Bitmap& bmp, const std::wstring& path)
{
    UINT num = 0, size = 0;
    GetImageEncodersSize(&num, &size);
    std::vector<char> buf(size);
    auto* codecs = (ImageCodecInfo*)buf.data();
    GetImageEncoders(num, size, codecs);
    for (UINT i = 0; i < num; ++i)
        if (std::wcscmp(codecs[i].MimeType, L"image/png") == 0) return bmp.Save(path.c_str(), &codecs[i].Clsid) == Ok;
    return false;
}

// the AE parts of a row (approximate: see the top of the file)
void Stopwatch(Graphics& g, float x, float y)
{
    Pen pen(kAeDim, 1.2f);
    g.DrawEllipse(&pen, x, y + 5, 11.0f, 11.0f);
    g.DrawLine(&pen, x + 5.5f, y + 8.0f, x + 5.5f, y + 10.5f);
}
void Twirl(Graphics& g, float x, float y, bool open)
{
    SolidBrush b(kAeDim);
    PointF tri[3];
    if (open) tri[0] = {x, y + 8}, tri[1] = {x + 8, y + 8}, tri[2] = {x + 4, y + 13};
    else tri[0] = {x + 2, y + 6}, tri[1] = {x + 7, y + 10.5f}, tri[2] = {x + 2, y + 15};
    g.FillPolygon(&b, tri, 3);
}
std::wstring ValueText(const PF_ParamDef& d)
{
    wchar_t s[64] = L"";
    switch (d.param_type) {
    case PF_Param_FLOAT_SLIDER: swprintf(s, 64, L"%.1f", (double)d.u.fs_d.value); break;
    case PF_Param_SLIDER: swprintf(s, 64, L"%d", (int)d.u.sd.value); break;
    case PF_Param_POPUP: {
        std::string items = d.u.pd.u.namesptr ? d.u.pd.u.namesptr : "";
        std::stringstream ss(items);
        std::string it;
        for (int k = 1; std::getline(ss, it, '|'); ++k)
            if (k == d.u.pd.value) return Wide(it) + L"  \x25BE";
        break;
    }
    case PF_Param_CHECKBOX: return d.u.bd.value ? L"[x]" : L"[ ]";
    case PF_Param_LAYER: return L"None  \x25BE";
    case PF_Param_POINT_3D: swprintf(s, 64, L"%.1f, %.1f, %.1f", d.u.point3d_d.x_value, d.u.point3d_d.y_value, d.u.point3d_d.z_value); break;
    default: break;
    }
    return s;
}

}  // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) {
        std::printf("usage: ecw_preview <plugin.aex> <out.png> [--width 300] [--font 12] [--graph <file>] [--show-all] [--on <checkbox name>]\n");
        return 2;
    }
    int width = 300;
    bool showAll = false;
    std::wstring graphFile;
    std::vector<std::wstring> on;  // checkboxes to turn on, by name
    for (int i = 3; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--width" && i + 1 < argc) width = _wtoi(argv[++i]);
        else if (a == L"--font" && i + 1 < argc) g_surface.fontSize = (float)_wtof(argv[++i]);
        else if (a == L"--graph" && i + 1 < argc) graphFile = argv[++i];
        else if (a == L"--show-all") showAll = true;
        else if (a == L"--on" && i + 1 < argc) on.push_back(argv[++i]);
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // the plug-in's own folder is searched for the DLLs it needs
    HMODULE dll = LoadLibraryExW(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!dll) std::printf("LoadLibrary failed: %lu\n", GetLastError());
    auto main = dll ? (EffectMainFn)GetProcAddress(dll, "EffectMain") : nullptr;
    if (!main) {
        std::printf("cannot load EffectMain from the plug-in\n");
        return 1;
    }
    ULONG_PTR gdip = 0;
    GdiplusStartupInput gsi;
    GdiplusStartup(&gdip, &gsi, nullptr);

    PF_InData in;
    PF_OutData out;
    std::memset(&in, 0, sizeof(in));
    std::memset(&out, 0, sizeof(out));
    in.pica_basicP = &g_basic;
    in.effect_ref = (PF_ProgPtr)&g_params;
    in.inter.add_param = AddParam;
    in.inter.register_ui = RegisterUi;
    in.time_scale = 30, in.time_step = 1, in.local_time_step = 1, in.total_time = 90;
    in.width = in.height = 100;
    PF_ParamDef layer;
    std::memset(&layer, 0, sizeof(layer));
    layer.param_type = PF_Param_LAYER;
    g_params.push_back(layer);
    if (PF_Err e = main(PF_Cmd_PARAMS_SETUP, &in, &out, nullptr, nullptr, nullptr)) {
        std::printf("PARAMS_SETUP failed: %d\n", (int)e);
        return 1;
    }
    std::printf("%zu parameters\n", g_params.size());
    for (PF_ParamDef& d : g_params)
        if (d.param_type == PF_Param_CHECKBOX && std::find(on.begin(), on.end(), Wide(d.PF_DEF_NAME)) != on.end())
            d.u.bd.value = TRUE;

    // the graph text (the Arbitrary Data): from --graph, or the plug-in's default
    std::string graphText;
    for (PF_ParamDef& d : g_params) {
        if (d.param_type != PF_Param_ARBITRARY_DATA) continue;
        if (!graphFile.empty()) {
            std::ifstream f(graphFile, std::ios::binary);
            std::stringstream ss;
            ss << f.rdbuf();
            const std::string t = ss.str();
            PF_Handle h = NewHandle((A_HandleSize)t.size());
            std::memcpy(LockHandle(h), t.data(), t.size());
            d.u.arb_d.value = h;
        }
        if (d.u.arb_d.value) graphText.assign((const char*)LockHandle(d.u.arb_d.value), (size_t)HandleSize(d.u.arb_d.value));
    }
    // the macros the graph names ("macro k ..." / "imacro k ..." lines): their rows are the ones AE would show
    auto named = [&](bool isInt, int k) {
        const std::string head = std::string(isInt ? "imacro " : "macro ") + std::to_string(k) + " ";
        std::stringstream ss(graphText);
        std::string line;
        while (std::getline(ss, line))
            if (line.rfind(head, 0) == 0) return true;
        return false;
    };

    std::vector<PF_ParamDef*> ptrs;
    for (PF_ParamDef& d : g_params) ptrs.push_back(&d);

    // layout: one row per shown parameter; custom controls take their height
    const int height = 2000;
    Bitmap bmp(width, height, PixelFormat32bppARGB);
    Graphics g(&bmp);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.Clear(kPanel);
    g_surface.g = &g;
    int y = 6, level = 0, events = 0;
    std::vector<bool> open;  // the topics we are in: shown or collapsed
    auto hidden = [&] { return std::find(open.begin(), open.end(), false) != open.end(); };
    auto send = [&](PF_EffectArea area, int index, int fx, int fy, int fw, int fh) {
        PF_EventExtra ev;
        std::memset(&ev, 0, sizeof(ev));
        PF_Context ctx;
        std::memset(&ctx, 0, sizeof(ctx));
        PF_ContextPtr cp = &ctx;
        ev.contextH = &cp;
        ev.e_type = PF_Event_DRAW;
        ev.effect_win.area = area;
        ev.effect_win.index = index;
        ev.effect_win.current_frame = {fx, fy, fx + fw, fy + fh};
        const GraphicsState st = g.Save();
        g.SetClip(Rect(fx, fy, fw, fh));
        const PF_Err e = main(PF_Cmd_EVENT, &in, &out, ptrs.data(), nullptr, &ev);
        g.Restore(st);
        events++;
        if (e) std::printf("event on %d: error %d\n", index, (int)e);
        return ev.evt_out_flags & PF_EO_HANDLED_EVENT;
    };
    for (size_t i = 1; i < g_params.size(); ++i) {
        const PF_ParamDef& d = g_params[i];
        const std::string name = d.PF_DEF_NAME;
        if (d.param_type == PF_Param_GROUP_END) {
            if (!open.empty()) open.pop_back(), level--;
            continue;
        }
        const bool topic = d.param_type == PF_Param_GROUP_START;
        if (hidden() || (d.ui_flags & (PF_PUI_INVISIBLE | PF_PUI_NO_ECW_UI))) {
            if (topic) open.push_back(false), level++;
            continue;
        }
        // a macro row the plug-in would hide
        int k = 0;
        if (!showAll &&
            (std::sscanf(name.c_str(), "M%d", &k) == 1 || std::sscanf(name.c_str(), "I%d", &k) == 1) &&
            !named(name[0] == 'I', k))
            continue;
        const float indent = (float)(level * kIndent);
        if (topic) {
            const bool shown = !(d.flags & PF_ParamFlag_START_COLLAPSED);
            Twirl(g, kTwirlX + indent, (float)y, shown);
            DrawText(g, Wide(name), g_surface.fontSize, kAeText, kTwirlX + indent + 17, (float)y + kBaseline, 0, 0);
            open.push_back(shown), level++;
            y += kRowH;
            continue;
        }
        if (d.ui_flags & PF_PUI_CONTROL) {
            // a custom control: its name on a row, the control below it, across the panel (approximate)
            DrawText(g, Wide(name), g_surface.fontSize, kAeText, kStopwatchX + indent + kNameAfterWatch, (float)y + kBaseline, 0, 0);
            y += kRowH + 4;
            const int h = d.ui_height > 0 ? d.ui_height : kRowH;
            send(PF_EA_CONTROL, (int)i, (int)(14 + indent), y, width - (int)(14 + indent) - 6, h);
            y += h + 4;
            continue;
        }
        const float watch = kStopwatchX + indent;
        const bool keyable = d.param_type != PF_Param_LAYER && d.param_type != PF_Param_NO_DATA;
        if (d.ui_flags & PF_PUI_TOPIC) {
            // AE: the title area starts left of the stopwatch; AE draws the stopwatch and its name over it after, no value
            const int fx = (int)(watch - kTitleBeforeWatch);
            send(PF_EA_PARAM_TITLE, (int)i, fx, y, std::min(kTitleW, width - fx), kRowH);
            if (keyable) Stopwatch(g, watch, (float)y);
            DrawText(g, Wide(name), g_surface.fontSize, kAeText, watch + kNameAfterWatch, (float)y + kBaseline, 0, 0);
        } else {
            if (keyable) Stopwatch(g, watch, (float)y);
            DrawText(g, Wide(name), g_surface.fontSize, kAeText, watch + kNameAfterWatch, (float)y + kBaseline, 0, 0);
            DrawText(g, ValueText(d), g_surface.fontSize, kAeValue, std::max(width * 0.55f, watch + 110), (float)y + kBaseline, 0, 0);
        }
        y += kRowH;
    }
    g_surface.g = nullptr;
    Bitmap cropped(width, y + 6, PixelFormat32bppARGB);
    {
        Graphics cg(&cropped);
        cg.DrawImage(&bmp, 0, 0, 0, 0, width, y + 6, UnitPixel);
    }
    const bool saved = SavePng(cropped, argv[2]);
    std::printf("%d draw events, %d x %d -> %s\n", events, width, y + 6, saved ? "saved" : "NOT saved");
    for (const std::string& m : g_missing) std::printf("  suite not provided: %s\n", m.c_str());
    // no GdiplusShutdown: the bitmaps above still live, and the process ends here anyway
    std::fflush(stdout);
    ExitProcess(saved ? 0 : 1);
}
