// The debug window of DupliX2Editor.exe (debug_win.h). Everything it shows comes from the core's Inspect (the
// evaluation itself copies what the unit received and made), TreeRows, DescribeSummary / DescribeColumns and the
// signatures' table (dxg6/inspect.h): the window only lays them out. Drawn by itself with GDI, as the editor.
#include "editor_app/debug_win.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <set>

#include "dxg6/edit.h"
#include "dxg6/inspect.h"
#include "dxg6/lang.h"
#include "v2/dx2_png.h"

namespace dx2 {
void Log(const char* fmt, ...);  // editor_app.cpp
}

namespace dx2::debugwin {
namespace {

constexpr int kW = 980, kH = 1100, kBarH = 30, kRowH = 18, kCap = 200, kCell = 18;
const wchar_t* kTitle = L"DupliX 2 Debug";
constexpr COLORREF kBg = RGB(30, 30, 32), kBar = RGB(44, 44, 48), kText = RGB(222, 222, 222), kDim = RGB(150, 150, 150),
                   kHead = RGB(110, 190, 240), kWarn = RGB(240, 160, 80), kSel = RGB(60, 70, 90), kOn = RGB(70, 110, 90);

enum class HitKind { TabInspect, TabReference, Lock, Refresh, CopyDown, CopyUp, Row };
struct Hit {
    RECT r;
    HitKind kind;
    int arg = 0;
    std::string key;
};
struct Line {
    std::string text;
    COLORREF color = kText;
    bool bold = false;
    int indent = 0;  // characters
    std::string key;  // a tree row's path ("0/3/1"): clickable
    bool selected = false;
    bool wrap = true;  // prose wraps at the window's edge; tables and tree rows scroll sideways (Shift+wheel)
};

HWND g_wnd = nullptr;
HFONT g_font = nullptr, g_bold = nullptr;
dx5::Graph g_graph;
dx5::EvalContext g_ctx;
bool g_haveGraph = false;
uint32_t g_node = 0;
bool g_inGroup = false;
std::vector<int> g_copy;
bool g_locked = false;
int g_tab = 0;  // 0 Inspect, 1 Reference
int g_scroll = 0, g_scrollX = 0;
dx5::Inspection g_insp;
std::set<std::string> g_expanded;
std::string g_selectedRow;  // the tree row whose level the Columns show ("" the outermost)
std::vector<Hit> g_hits;

std::string Num(double v)
{
    char b[48];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

std::string ValueText(const dx5::Value& v)
{
    using dx5::Type;
    switch (v.type) {
    case Type::Int: return std::to_string(v.i);
    case Type::Bool: return v.i ? "true" : "false";
    case Type::Vector: return "(" + Num(v.v.x) + ", " + Num(v.v.y) + ", " + Num(v.v.z) + ")";
    case Type::Rotation: return "q(" + Num(v.q.w) + ", " + Num(v.q.x) + ", " + Num(v.q.y) + ", " + Num(v.q.z) + ")";
    case Type::Xform: return "xform";
    default: return Num(v.f);
    }
}

std::string Title(const dx5::Graph& g, const dx5::Node& n)
{
    const dx5::NodeDef* d = dx5::DefFor(g, n.type);
    return d && !d->label.empty() ? d->label : n.type;
}

void Evaluate()
{
    g_insp = dx5::Inspection{};
    if (!g_haveGraph || !g_node || g_inGroup) return;
    dx5::InspectAt at;
    at.node = g_node;
    at.copy = g_copy;
    dx5::Inspect(g_graph, g_ctx, at, &g_insp);
    if (g_copy.size() < g_insp.copyCount.size()) g_copy.resize(g_insp.copyCount.size(), 0);
}

void Redraw()
{
    if (g_wnd) InvalidateRect(g_wnd, nullptr, FALSE);
}

// ---- the lines of the Inspect tab ----

void Add(std::vector<Line>& out, std::string text, COLORREF c = kText, bool bold = false, int indent = 0)
{
    Line l;
    l.text = std::move(text), l.color = c, l.bold = bold, l.indent = indent;
    out.push_back(std::move(l));
}

std::string Pad(std::string s, size_t n)
{
    if (s.size() > n - 1) s = s.substr(0, n - 2) + "~";
    s.resize(n, ' ');
    return s;
}

void InputLines(std::vector<Line>& out, const dx5::Node& n)
{
    Add(out, "Inputs", kHead, true);
    for (const dx5::InputSlot& s : n.inputs) {
        const dx5::InputDef* d = dx5::InputDefOf(g_graph, n, s.name);
        const std::string type = d ? dx5::TypeWord(d->type) : "?";
        std::string from;
        if (s.link.from) {
            const dx5::Node* f = g_graph.Find(s.link.from);
            from = "wire from " + (f ? Title(g_graph, *f) + " #" + std::to_string(f->id) : std::string("?"));
        } else if (d && d->type == dx5::Type::Geometry) {
            from = "what comes from above (unwired)";
        } else if (!s.expr.empty()) {
            dx5::MacroKind kind;
            from = dx5::MacroName(s.expr, &kind) ? "macro " + s.expr : "formula: " + s.expr;
        } else {
            from = "constant " + ValueText(s.value);
        }
        for (int a = 0; a < 3; a++)
            if (s.part[a].from) {
                const dx5::Node* f = g_graph.Find(s.part[a].from);
                from += std::string(", ") + "xyz"[a] + " wired from " + (f ? Title(g_graph, *f) : std::string("?"));
            }
        const bool geometry = d && d->type == dx5::Type::Geometry;
        // a structural input takes one value per call (inside a map: per copy, design 02 "map")
        const std::string form = geometry ? "geometry" : d && d->structural ? "single" : dx5::InputIsField(g_graph, n, s.name) ? "field" : "single";
        Add(out, Pad(s.name, 14) + Pad(type, 10) + Pad(form, 10) + from, kText, false, 2);
    }
}

void TreeLines(std::vector<Line>& out, const dx5::GeoIn& g)
{
    Add(out, "Tree (out)  click a row: open it, its level's columns below", kHead, true);
    const std::vector<dx5::TreeRow> rows = dx5::TreeRows(g, kCap);
    std::vector<size_t> path;
    int hideDeeper = INT_MAX;
    for (const dx5::TreeRow& r : rows) {
        if (r.level) {
            path.resize((size_t)r.depth + 1);
            path[(size_t)r.depth] = r.entry;
        }
        if (r.depth > hideDeeper) continue;
        hideDeeper = INT_MAX;
        std::string key;
        for (size_t i = 0; r.level && i < path.size(); i++) key += (i ? "/" : "") + std::to_string(path[i]);
        const bool open = r.child && g_expanded.count(key);
        Line l;
        l.wrap = false;
        l.text = (r.child ? (open ? "\xE2\x96\xBE " : "\xE2\x96\xB8 ") : "  ") + r.text;  // ▾ ▸
        l.indent = 2 + r.depth * 2;
        l.key = key;
        l.selected = !key.empty() && key == g_selectedRow;
        out.push_back(l);
        if (r.child && !open) hideDeeper = r.depth;
    }
}

// the level the Columns show: the selected row's (its entry marked), else the outermost
void ColumnLines(std::vector<Line>& out, const dx5::GeoIn& g)
{
    const dx5::Geometry* level = g.layerValue ? nullptr : g.geo.get();
    size_t mark = SIZE_MAX;
    if (!g_selectedRow.empty()) {
        std::vector<size_t> path;
        for (const dx5::TreeRow& r : dx5::TreeRows(g, kCap)) {
            if (!r.level) continue;
            path.resize((size_t)r.depth + 1);
            path[(size_t)r.depth] = r.entry;
            std::string key;
            for (size_t i = 0; i < path.size(); i++) key += (i ? "/" : "") + std::to_string(path[i]);
            if (key == g_selectedRow) {
                level = r.level, mark = r.entry;
                break;
            }
        }
    }
    if (!level) return;
    Add(out, "Columns of that level (" + std::to_string(level->count) + (level->count == 1 ? " copy)" : " copies)") +
                 "  # = internal",
        kHead, true);
    const std::vector<std::string> cols = dx5::DescribeColumns(*level);
    for (const std::string& c : cols) Add(out, c, kDim, false, 2);
    // the table: a row per copy (the first 200), a cell per column
    std::string head = Pad("copy", 8) + Pad("id", kCell) + Pad("layer", 12);
    for (const auto& [name, col] : level->attrs) head += Pad(name, kCell);
    Add(out, head, kHead, false, 2);
    out.back().wrap = false;
    for (size_t k = 0; k < level->count && k < (size_t)kCap; k++) {
        char id[32];
        std::snprintf(id, sizeof id, "%llx", (unsigned long long)(k < level->id.size() ? level->id[k] : 0));
        std::string row = Pad((k == mark ? "> " : "") + std::to_string(k), 8) + Pad(id, kCell) + Pad(dx5::LayerLabel(dx5::LayerOf(*level, k)), 12);
        for (const auto& [name, col] : level->attrs) row += Pad(col.size() ? ValueText(col.Get(k)) : "", kCell);
        Add(out, row, k == mark ? kHead : kText, false, 2);
        out.back().wrap = false;
    }
    if (level->count > (size_t)kCap) Add(out, "\xE2\x80\xA6 and " + std::to_string(level->count - kCap) + " more", kDim, false, 2);
}

std::vector<Line> InspectLines()
{
    std::vector<Line> out;
    if (!g_haveGraph) return Add(out, "No graph yet.", kDim), out;
    if (g_inGroup) {
        Add(out, "Inside a group: select its call (the window looks at the drawn graph).", kWarn);
        return out;
    }
    const dx5::Node* n = g_node ? g_graph.Find(g_node) : nullptr;
    if (!n) {
        Add(out, "Select a unit in the rack or a node in the node view.", kDim);
        return out;
    }
    Add(out, "Unit", kHead, true);
    Add(out, Title(g_graph, *n) + "  (" + n->type + " #" + std::to_string(n->id) + ")", kText, true, 2);
    const std::string code = dx5::UnitCode(g_graph, n->id);
    if (!code.empty()) Add(out, "code:      " + code, kText, false, 2);
    if (const dx5::UnitSignature* s = dx5::SignatureOf(n->type)) {
        Add(out, "signature: " + s->signature, kText, false, 2);
        Add(out, "depth:     " + s->depth, kText, false, 2);
        Add(out, "does:      " + s->effect, kText, false, 2);
        Add(out, "source:    " + s->source, kDim, false, 2);
    } else if (dx5::FindUserGroup(g_graph, n->type)) {
        Add(out, "signature: your group (open it to see its units)", kDim, false, 2);
    }
    Add(out, "", kText);
    if (!g_insp.found) {
        Add(out, "Not shown: " + g_insp.why, kWarn, false, 2);
    } else if (g_insp.value) {
        const dx5::Node* r = g_graph.Find(g_insp.readBy);
        Add(out, "Values (" + std::to_string(g_insp.values.size()) + ", " + dx5::TypeWord(g_insp.values.type) + ", read by " +
                     (r ? Title(g_graph, *r) + " #" + std::to_string(r->id) : std::string("?")) + ")",
            kHead, true);
        for (size_t k = 0; k < g_insp.values.size() && k < (size_t)kCap; k++)
            Add(out, Pad(std::to_string(k), 8) + ValueText(g_insp.values.Get(k)), kText, false, 2);
    } else {
        Add(out, "In / Out", kHead, true);
        Add(out, "in:  " + dx5::DescribeSummary(g_insp.in), kText, false, 2);
        Add(out, "out: " + dx5::DescribeSummary(g_insp.out), kText, false, 2);
        if (g_insp.wholeLevel) Add(out, "(an each-copy unit inside a map: applied to every copy of the level at once)", kDim, false, 2);
        if (!g_insp.lanes.empty()) {
            Add(out, "", kText);
            Add(out, "Merge lanes (joined in order: lane 1's copies, then lane 2's ...)", kHead, true);
            for (size_t k = 0; k < g_insp.lanes.size(); k++) {
                const dx5::InspectLane& l = g_insp.lanes[k];
                Add(out, "lane " + std::to_string(k + 1) + ": " +
                             (l.ignoresInput ? std::string("starts from a source, takes nothing it is given")
                                             : "receives " + dx5::DescribeSummary(l.received)),
                    kText, false, 2);
                Add(out, "makes " + dx5::DescribeSummary(l.out) + "  ->  copies " + std::to_string(l.first) + ".." +
                             std::to_string(l.first + l.count - (l.count ? 1 : 0)) + " of the result",
                    kText, false, 4);
            }
        }
        Add(out, "", kText);
        TreeLines(out, g_insp.out);
        Add(out, "", kText);
        ColumnLines(out, g_insp.out);
    }
    Add(out, "", kText);
    InputLines(out, *n);
    return out;
}

std::vector<Line> ReferenceLines()
{
    std::vector<Line> out;
    Add(out, "Units: signature, change of depth, what they do to the tree, where the signature comes from", kHead, true);
    Add(out, "T is what a unit receives: G, or Unit when nothing is given (a chain's head takes `layer`).", kDim);
    for (const dx5::UnitSignature& s : dx5::Signatures()) {
        Add(out, "", kText);
        Add(out, s.type, kText, true, 2);
        Add(out, s.signature, kText, false, 4);
        Add(out, "depth " + s.depth + "   source: " + s.source, kDim, false, 4);
        Add(out, s.effect, kText, false, 4);
    }
    return out;
}

// ---- drawing ----

void Fill(HDC dc, RECT r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

std::wstring W(const std::string& s)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

void Text(HDC dc, const std::string& s, RECT r, COLORREF c)
{
    SetTextColor(dc, c);
    const std::wstring w = W(s);
    DrawTextW(dc, w.c_str(), (int)w.size(), &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

RECT Button(HDC dc, const std::string& label, int x, int w, bool on, HitKind kind, int arg = 0)
{
    const RECT r = {x, 4, x + w, kBarH - 4};
    Fill(dc, r, on ? kOn : RGB(60, 60, 66));
    RECT t = r;
    t.left += 6;
    Text(dc, label, t, kText);
    g_hits.push_back({r, kind, arg, ""});
    return r;
}

void Draw(HDC dc, int w, int h)
{
    g_hits.clear();
    Fill(dc, {0, 0, w, h}, kBg);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_font);
    // the bar: tabs, Lock / Refresh, the copy inside containers
    Fill(dc, {0, 0, w, kBarH}, kBar);
    int x = 6;
    x = Button(dc, "Inspect", x, 70, g_tab == 0, HitKind::TabInspect).right + 4;
    x = Button(dc, "Reference", x, 86, g_tab == 1, HitKind::TabReference).right + 14;
    x = Button(dc, g_locked ? "Locked" : "Lock", x, 64, g_locked, HitKind::Lock).right + 4;
    x = Button(dc, "Refresh", x, 70, false, HitKind::Refresh).right + 14;
    if (g_tab == 0)
        for (size_t d = 0; d < g_insp.copyCount.size(); d++) {
            const int c = d < g_copy.size() ? g_copy[d] : 0;
            Text(dc, "copy " + std::to_string(c) + " of 0.." + std::to_string(g_insp.copyCount[d] - 1), {x, 0, x + 130, kBarH}, kText);
            x += 130;
            x = Button(dc, "\xE2\x97\x82", x, 22, false, HitKind::CopyDown, (int)d).right + 2;  // ◂
            x = Button(dc, "\xE2\x96\xB8", x, 22, false, HitKind::CopyUp, (int)d).right + 10;   // ▸
        }
    // the lines, prose wrapped at the window's edge (at spaces)
    SIZE ch{};
    GetTextExtentPoint32W(dc, L"M", 1, &ch);
    std::vector<Line> lines;
    for (Line& l : g_tab == 0 ? InspectLines() : ReferenceLines()) {
        const size_t room = (size_t)std::max(20L, (w - 16) / std::max(1L, ch.cx) - l.indent);
        if (!l.wrap || l.text.size() <= room) {
            lines.push_back(std::move(l));
            continue;
        }
        std::string rest = l.text;
        bool first = true;
        while (!rest.empty()) {
            size_t cut = rest.size() <= room ? rest.size() : rest.rfind(' ', room);
            if (cut == std::string::npos || cut == 0) cut = std::min(room, rest.size());
            Line part = l;
            part.text = rest.substr(0, cut);
            if (!first) part.indent += 2;
            lines.push_back(part);
            rest = cut < rest.size() ? rest.substr(rest[cut] == ' ' ? cut + 1 : cut) : "";
            first = false;
        }
    }
    const int maxScroll = std::max(0, (int)lines.size() * kRowH - (h - kBarH - 8));
    g_scroll = std::clamp(g_scroll, 0, maxScroll);
    HRGN clip = CreateRectRgn(0, kBarH, w, h);
    SelectClipRgn(dc, clip);
    int y = kBarH + 4 - g_scroll;
    for (const Line& l : lines) {
        if (y + kRowH >= kBarH && y < h) {
            const RECT r = {8 + l.indent * ch.cx - g_scrollX, y, w + 4000, y + kRowH};
            if (l.selected) Fill(dc, {0, y, w, y + kRowH}, kSel);
            SelectObject(dc, l.bold ? g_bold : g_font);
            Text(dc, l.text, r, l.color);
            if (!l.key.empty()) g_hits.push_back({{0, std::max(y, kBarH), w, y + kRowH}, HitKind::Row, 0, l.key});
        }
        y += kRowH;
    }
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
}

void Fonts()
{
    if (g_font) return;
    g_font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    g_bold = CreateFontW(-13, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
}

void Click(POINT p)
{
    for (const Hit& h : g_hits) {
        if (p.x < h.r.left || p.x >= h.r.right || p.y < h.r.top || p.y >= h.r.bottom) continue;
        switch (h.kind) {
        case HitKind::TabInspect: g_tab = 0, g_scroll = 0; break;
        case HitKind::TabReference: g_tab = 1, g_scroll = 0; break;
        case HitKind::Lock: g_locked = !g_locked; break;
        case HitKind::Refresh: Evaluate(); break;
        case HitKind::CopyDown:
        case HitKind::CopyUp: {
            const size_t d = (size_t)h.arg;
            if (d >= g_copy.size() || d >= g_insp.copyCount.size()) break;
            const int n = std::max(1, g_insp.copyCount[d]);
            g_copy[d] = (g_copy[d] + (h.kind == HitKind::CopyUp ? 1 : n - 1)) % n;
            g_expanded.clear(), g_selectedRow.clear();
            Evaluate();
            break;
        }
        case HitKind::Row:
            g_selectedRow = h.key;
            if (g_expanded.count(h.key)) g_expanded.erase(h.key);
            else g_expanded.insert(h.key);
            break;
        }
        Redraw();
        return;
    }
}

LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, std::max(1L, r.right), std::max(1L, r.bottom));
        HGDIOBJ old = SelectObject(mem, bmp);
        Draw(mem, r.right, r.bottom);
        BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: Redraw(); return 0;
    case WM_LBUTTONDOWN: Click({GET_X_LPARAM(l), GET_Y_LPARAM(l)}); return 0;
    case WM_MOUSEWHEEL: {
        const int notches = GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA;
        if (GET_KEYSTATE_WPARAM(w) & MK_SHIFT) g_scrollX = std::max(0, g_scrollX - notches * 120);
        else g_scroll = std::max(0, g_scroll - notches * kRowH * 3);
        Redraw();
        return 0;
    }
    case WM_MOUSEHWHEEL:
        g_scrollX = std::max(0, g_scrollX + GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * 120);
        Redraw();
        return 0;
    case WM_DESTROY: g_wnd = nullptr; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

}  // namespace

void DebugUpdate(const dx5::Graph& g, const dx5::EvalContext& ctx)
{
    if (g_locked && g_haveGraph) return;
    g_graph = g, g_ctx = ctx, g_haveGraph = true;
    Evaluate();
    Redraw();
}

void DebugFocus(uint32_t node, bool inGroup)
{
    if (g_locked) return;
    if (node != g_node || inGroup != g_inGroup) g_copy.clear(), g_expanded.clear(), g_selectedRow.clear(), g_scroll = 0;
    g_node = node, g_inGroup = inGroup;
    Evaluate();
    Redraw();
}

void DebugShow()
{
    if (!g_wnd) {
        Fonts();
        WNDCLASSW wc = {};
        wc.lpfnWndProc = Proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"DupliX2Debug";
        RegisterClassW(&wc);
        RECT r = {0, 0, kW, 900};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        g_wnd = CreateWindowExW(0, wc.lpszClassName, kTitle, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                                r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
    }
    if (g_wnd) {
        ShowWindow(g_wnd, SW_SHOW);
        SetForegroundWindow(g_wnd);
    }
}

void DebugSetCopy(const std::vector<int>& copy)
{
    g_copy = copy;
    Evaluate();
}

bool DebugShot(const std::wstring& png)
{
    Fonts();
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = kW, bi.bmiHeader.biHeight = -kH, bi.bmiHeader.biPlanes = 1, bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!bmp || !bits) return false;
    HGDIOBJ old = SelectObject(mem, bmp);
    Draw(mem, kW, kH);
    GdiFlush();
    auto* p = static_cast<uint8_t*>(bits);
    for (int i = 0; i < kW * kH; i++) p[i * 4 + 3] = 255;  // GDI leaves alpha 0
    const bool ok = SavePngBgra(png, p, kW, kH, kW * 4);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    return ok;
}

}  // namespace dx2::debugwin
