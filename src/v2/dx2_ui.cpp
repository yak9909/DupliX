// DupliX 2 (07-ae.md): the Overview in the Effect Controls.
//   left    one fixed picture, the DupliX 2 logo (drawn with Drawbot's shapes and text; not the layout, never
//           drawn from the graph, the time or the macros: the user, 12/07)
//   right   the name, and with Show Copy Count on the number of copies (the graph evaluated now) and the problem line
//   bottom  Open Editor, and the presets (a click replaces the graph and sets its macros: one undo step)
#include "v2/dx2.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

#include "AEFX_SuiteHelper.h"

namespace dx2 {
namespace {

struct RGBA {
    float r, g, b, a;
};

const RGBA kAccent = {0.36f, 0.62f, 0.96f, 1};  // the logo's front copy and its "2"

struct Rect {
    float x, y, w, h;
    bool Has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// ---- drawing (Drawbot) ----
class Canvas {
public:
    Canvas(PF_InData* in_data, PF_OutData* out_data, PF_EventExtra* ev) : in_(in_data), out_(out_data)
    {
        if (AEFX_AcquireDrawbotSuites(in_data, out_data, &s_)) return;
        acquired_ = true;
        PF_EffectCustomUISuite1* cui = nullptr;
        if (AEFX_AcquireSuite(in_data, out_data, kPFEffectCustomUISuite, kPFEffectCustomUISuiteVersion1, nullptr,
                              (void**)&cui) == PF_Err_NONE &&
            cui) {
            cui->PF_GetDrawingReference(ev->contextH, &draw_);
            AEFX_ReleaseSuite(in_data, out_data, kPFEffectCustomUISuite, kPFEffectCustomUISuiteVersion1, nullptr);
        }
        if (!draw_) return;
        s_.drawbot_suiteP->GetSupplier(draw_, &sup_);
        s_.drawbot_suiteP->GetSurface(draw_, &surf_);
        s_.supplier_suiteP->GetDefaultFontSize(sup_, &fontSize_);
        s_.surface_suiteP->SetAntiAliasPolicy(surf_, kDRAWBOT_AntiAliasPolicy_High);
        // where AE lets this event draw (once per area and parameter): can a row draw outside its own frame?
        {
            static std::vector<std::pair<int, int>> seen;
            const std::pair<int, int> key = {(int)ev->effect_win.area, (int)ev->effect_win.index};
            if (std::find(seen.begin(), seen.end(), key) == seen.end()) {
                seen.push_back(key);
                DRAWBOT_Rect32 clip = {};
                float scale = 0;
                s_.surface_suiteP->GetClipBounds(surf_, &clip);
                if (s_.surface_suiteP->GetTransformToScreenScale) s_.surface_suiteP->GetTransformToScreenScale(surf_, &scale);
                const PF_UnionableRect& f = ev->effect_win.current_frame;
                Log("ui: area %d param %d: frame (%d, %d)-(%d, %d), clip (%d, %d) %d x %d, screen scale %.2f", key.first, key.second,
                    (int)f.left, (int)f.top, (int)f.right, (int)f.bottom, (int)clip.left, (int)clip.top, (int)clip.width,
                    (int)clip.height, scale);
            }
        }
        PFAppSuite6* app = nullptr;
        if (in_data->pica_basicP->AcquireSuite(kPFAppSuite, kPFAppSuiteVersion6, (const void**)&app) == kSPNoError && app) {
            PF_App_Color c;
            if (!app->PF_AppGetColor(PF_App_Color_TEXT, &c)) text_ = {c.red / 65535.f, c.green / 65535.f, c.blue / 65535.f, 1};
            if (!app->PF_AppGetColor(PF_App_Color_PANEL_BACKGROUND, &c))
                panel_ = {c.red / 65535.f, c.green / 65535.f, c.blue / 65535.f, 1};
            in_data->pica_basicP->ReleaseSuite(kPFAppSuite, kPFAppSuiteVersion6);
        }
    }
    ~Canvas()
    {
        if (acquired_) AEFX_ReleaseDrawbotSuites(in_, out_);
    }
    bool Ok() const { return surf_ != nullptr; }
    float FontSize() const { return fontSize_; }
    RGBA Text() const { return text_; }
    RGBA Dim() const { return Mix(text_, panel_, 0.45f); }
    RGBA Shade(float t) const { return Mix(panel_, text_, t); }
    static RGBA Mix(RGBA a, RGBA b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1}; }

    void FillRound(const Rect& r, float radius, RGBA c)
    {
        Path([&](DRAWBOT_PathRef p) { RoundPath(p, r, radius); }, c, true);
    }
    void StrokeRound(const Rect& r, float radius, RGBA c, float width = 1)
    {
        Path([&](DRAWBOT_PathRef p) { RoundPath(p, {r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, radius); }, c, false, width);
    }
    // text with its baseline at y; cut with "..." past maxWidth (0 = no limit)
    void Text(float x, float y, const std::wstring& s, RGBA c, float size = 0, float maxWidth = 0,
              DRAWBOT_TextAlignment align = kDRAWBOT_TextAlignment_Left)
    {
        if (!Ok() || s.empty()) return;
        DRAWBOT_FontRef font = nullptr;
        DRAWBOT_BrushRef brush = nullptr;
        DRAWBOT_ColorRGBA col = {c.r, c.g, c.b, c.a};
        if (!s_.supplier_suiteP->NewDefaultFont(sup_, size > 0 ? size : fontSize_, &font) &&
            !s_.supplier_suiteP->NewBrush(sup_, &col, &brush)) {
            DRAWBOT_PointF32 o = {x, y};
            s_.surface_suiteP->DrawString(surf_, brush, font, (const DRAWBOT_UTF16Char*)s.c_str(), &o, align,
                                          maxWidth > 0 ? kDRAWBOT_TextTruncation_EndEllipsis : kDRAWBOT_TextTruncation_None,
                                          maxWidth);
        }
        if (brush) s_.supplier_suiteP->ReleaseObject((DRAWBOT_ObjectRef)brush);
        if (font) s_.supplier_suiteP->ReleaseObject((DRAWBOT_ObjectRef)font);
    }

private:
    template <class F>
    void Path(F build, RGBA c, bool fill, float width = 1)
    {
        if (!Ok()) return;
        DRAWBOT_PathRef path = nullptr;
        if (s_.supplier_suiteP->NewPath(sup_, &path) || !path) return;
        build(path);
        DRAWBOT_ColorRGBA col = {c.r, c.g, c.b, c.a};
        if (fill) {
            DRAWBOT_BrushRef brush = nullptr;
            if (!s_.supplier_suiteP->NewBrush(sup_, &col, &brush) && brush) {
                s_.surface_suiteP->FillPath(surf_, brush, path, kDRAWBOT_FillType_Default);
                s_.supplier_suiteP->ReleaseObject((DRAWBOT_ObjectRef)brush);
            }
        } else {
            DRAWBOT_PenRef pen = nullptr;
            if (!s_.supplier_suiteP->NewPen(sup_, &col, width, &pen) && pen) {
                s_.surface_suiteP->StrokePath(surf_, pen, path);
                s_.supplier_suiteP->ReleaseObject((DRAWBOT_ObjectRef)pen);
            }
        }
        s_.supplier_suiteP->ReleaseObject((DRAWBOT_ObjectRef)path);
    }
    void RoundPath(DRAWBOT_PathRef p, const Rect& r, float rad)
    {
        rad = std::min(rad, std::min(r.w, r.h) * 0.5f);
        auto arc = [&](float cx, float cy, float start) {
            DRAWBOT_PointF32 c = {cx, cy};
            s_.path_suiteP->AddArc(p, &c, rad, start, 90);
        };
        s_.path_suiteP->MoveTo(p, r.x + rad, r.y);
        s_.path_suiteP->LineTo(p, r.x + r.w - rad, r.y);
        arc(r.x + r.w - rad, r.y + rad, 270);
        s_.path_suiteP->LineTo(p, r.x + r.w, r.y + r.h - rad);
        arc(r.x + r.w - rad, r.y + r.h - rad, 0);
        s_.path_suiteP->LineTo(p, r.x + rad, r.y + r.h);
        arc(r.x + rad, r.y + r.h - rad, 90);
        s_.path_suiteP->LineTo(p, r.x, r.y + rad);
        arc(r.x + rad, r.y + rad, 180);
        s_.path_suiteP->Close(p);
    }

    PF_InData* in_;
    PF_OutData* out_;
    DRAWBOT_Suites s_ = {};
    bool acquired_ = false;
    DRAWBOT_DrawRef draw_ = nullptr;
    DRAWBOT_SupplierRef sup_ = nullptr;
    DRAWBOT_SurfaceRef surf_ = nullptr;
    float fontSize_ = 11;
    RGBA text_ = {0.85f, 0.85f, 0.85f, 1};
    RGBA panel_ = {0.14f, 0.14f, 0.14f, 1};
};

Rect Frame(const PF_EventExtra* ev)
{
    const PF_UnionableRect& f = ev->effect_win.current_frame;
    return {(float)f.left, (float)f.top, (float)(f.right - f.left), (float)(f.bottom - f.top)};
}

std::wstring Wide(const std::string& u8)
{
    if (u8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), -1, nullptr, 0);
    std::wstring w((size_t)std::max(n - 1, 0), L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), -1, &w[0], n);
    return w;
}

constexpr float kPad = 5, kButtonH = 20, kGap = 4;

// the buttons along the bottom (the same layout for drawing and for clicks): Open Editor, then one per preset
struct Button {
    Rect r;
    int preset;  // -1 = Open Editor
};
std::vector<Button> Buttons(const Rect& f)
{
    std::vector<Button> b;
    const auto& presets = dx5::Presets();
    const float y = f.y + f.h - kPad - kButtonH, inner = f.w - 2 * kPad;
    const float editW = std::min(110.0f, inner * 0.4f);
    b.push_back({{f.x + kPad, y, editW, kButtonH}, -1});
    const int n = (int)presets.size();
    const float pw = (inner - editW - kGap * n) / std::max(n, 1);
    for (int i = 0; i < n; i++) b.push_back({{f.x + kPad + editW + kGap + i * (pw + kGap), y, pw, kButtonH}, i});
    return b;
}

dxg::EvalResult EvaluateNow(PF_InData* in_data, PF_ParamDef* params[], const dx5::Graph& g)
{
    dx5::EvalContext c;
    c.time = in_data->time_scale ? (double)in_data->current_time / in_data->time_scale : 0;
    c.seed = params[P_SEED]->u.sd.value;
    double now[kMacros];
    for (int k = 0; k < kMacros; k++) now[k] = params[MacroParam(k)]->u.fs_d.value;
    c.macro = [&](int k, double) { return now[k]; };
    int64_t nowI[kIntMacros];
    for (int k = 0; k < kIntMacros; k++) nowI[k] = params[IntParam(k)]->u.sd.value;
    c.intMacro = [&](int k, double) { return nowI[k]; };
    auto triple = [&](dx5::MacroKind kind, int k) -> dx5::Vec3 {
        double v[3];
        for (int axis = 0; axis < 3; ++axis) {
            const PF_ParamDef& p = *params[MacroValueParam(kind, k, axis)];
            v[axis] = p.u.fs_d.value;
        }
        return {v[0], v[1], v[2]};
    };
    c.macro3 = [&](int k, double) { return triple(dx5::MacroKind::Float3, k); };
    c.layersSet = LayersSet(in_data);  // read in UPDATE_PARAMS_UI: no AEGP while drawing
    return dx5::Evaluate(g, c);  // the render's limit on copies: the count and the problems as drawn
}

// the logo's mark: three copies of a rounded square, stepping down to the right, the front one in the accent colour
void DrawLogo(Canvas& c, const Rect& box)
{
    const float s = box.w * 0.6f, d = (box.w - s) * 0.5f, rad = s * 0.22f;
    c.FillRound({box.x, box.y, s, s}, rad, c.Shade(0.16f));
    c.FillRound({box.x + d, box.y + d, s, s}, rad, c.Shade(0.32f));
    c.FillRound({box.x + 2 * d, box.y + 2 * d, s, s}, rad, kAccent);
}

void DrawOverview(Canvas& c, PF_InData* in_data, const Rect& f, PF_ParamDef* params[])
{
    static const bool prof = GetEnvironmentVariableA("DUPLIX_PROFILE", nullptr, 0) > 0;
    const auto p0 = std::chrono::steady_clock::now();
    auto since = [](std::chrono::steady_clock::time_point t) {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    };
    // Show Copy Count off: the graph is not evaluated (the user, 12/07)
    const bool count = params[P_SHOW_COUNT]->u.bd.value != 0;
    dxg::EvalResult r;
    if (count) r = EvaluateNow(in_data, params, *GraphOf(params[P_GRAPH]->u.arb_d.value));
    const double evalMs = since(p0);
    const auto p1 = std::chrono::steady_clock::now();
    struct ProfOut {
        bool on, count;
        double evalMs;
        size_t n;
        std::chrono::steady_clock::time_point p1;
        ~ProfOut()
        {
            if (!on) return;
            const double drawMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - p1).count();
            if (count) Log("prof: overview %zu copies: eval %.3f ms, draw %.3f ms", n, evalMs, drawMs);
            else Log("prof: overview no count: draw %.3f ms", drawMs);
        }
    } profOut{prof, count, evalMs, r.elements.size(), p1};

    // the logo, left, and the name beside it; the copies and the problem line only with Show Copy Count
    const float bottom = f.y + f.h - kPad - kButtonH - kGap, fs = c.FontSize();
    const float warnH = r.warnings.empty() ? 0.0f : fs * 1.5f;  // the problem line's room above the buttons
    const float top = f.y + kPad, areaH = bottom - top - warnH;
    const float mark = std::max(20.0f, std::min(areaH - 8, 64.0f));
    const float midY = top + areaH * 0.5f;
    DrawLogo(c, {f.x + kPad + 6, midY - mark * 0.5f, mark, mark});
    const float tx = f.x + kPad + 6 + mark + 14, tw = f.x + f.w - tx - kPad;
    const float big = fs * 1.9f;
    if (!count) {
        c.Text(tx, midY + big * 0.36f, L"DupliX 2", c.Text(), big, tw);
    } else {
        c.Text(tx, midY - 2, L"DupliX 2", c.Text(), big, tw);
        wchar_t line[160];
        const size_t n = r.elements.size();
        if (!r.hasOutput)
            swprintf(line, 160, L"No Output node");
        else
            swprintf(line, 160, L"%zu %ls", n, n == 1 ? L"copy" : L"copies");
        c.Text(tx, midY + fs * 1.5f, line, c.Text(), 0, tw);
    }
    if (!r.warnings.empty()) {
        // the whole width above the buttons, and where the rest is
        const float wx = f.x + kPad, ww = f.w - 2 * kPad;
        const std::wstring head = r.warnings.size() == 1 ? L"\x26A0 " : L"\x26A0 " +std::to_wstring(r.warnings.size()) + L" problems (all in the editor): ";
        c.Text(wx, bottom - 2, head + Wide(r.warnings[0]), {0.95f, 0.6f, 0.3f, 1}, 0, ww);
    }

    for (const Button& b : Buttons(f)) {
        const std::wstring label = b.preset < 0 ? L"Open Editor" : Wide(dx5::Presets()[b.preset].name);
        if (b.preset < 0) c.FillRound(b.r, 4, c.Shade(0.2f));
        c.StrokeRound(b.r, 4, c.Shade(0.45f), 1);
        c.Text(b.r.x + b.r.w * 0.5f, b.r.y + b.r.h * 0.5f + fs * 0.36f, label, c.Text(), 0, b.r.w - 4,
               kDRAWBOT_TextAlignment_Center);
    }
}

PF_Err Draw(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_EventExtra* ev)
{
    // the macros' names on their rows (dx2_rowname.cpp): this paint's rows come after the Overview's draw
    if (params && params[P_GRAPH]) RegisterRowNames(in_data, *GraphOf(params[P_GRAPH]->u.arb_d.value));
    if (ev->effect_win.area != PF_EA_CONTROL || ev->effect_win.index != P_OVERVIEW) return PF_Err_NONE;
    Canvas c(in_data, out_data, ev);
    if (!c.Ok()) return PF_Err_NONE;
    DrawOverview(c, in_data, Frame(ev), params);
    ev->evt_out_flags = PF_EO_HANDLED_EVENT;
    return PF_Err_NONE;
}

PF_Err Click(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_EventExtra* ev)
{
    if (ev->effect_win.area != PF_EA_CONTROL || ev->effect_win.index != P_OVERVIEW) return PF_Err_NONE;
    const Rect f = Frame(ev);
    const float px = (float)ev->u.do_click.screen_point.h, py = (float)ev->u.do_click.screen_point.v;
    for (const Button& b : Buttons(f)) {
        if (!b.r.Has(px, py)) continue;
        if (b.preset < 0) OpenEditor(in_data);
        else QueuePreset(in_data, b.preset);  // the graph and its macros, written by the idle hook
        out_data->out_flags |= PF_OutFlag_REFRESH_UI;
        ev->evt_out_flags = PF_EO_HANDLED_EVENT;
        break;
    }
    return PF_Err_NONE;
}

}  // namespace

PF_Err HandleEvent(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output,
                   PF_EventExtra* extra)
{
    (void)output;
    switch (extra->e_type) {
    case PF_Event_DRAW:
        return Draw(in_data, out_data, params, extra);
    case PF_Event_DO_CLICK:
        return Click(in_data, out_data, params, extra);
    default:
        return PF_Err_NONE;
    }
}

}  // namespace dx2
