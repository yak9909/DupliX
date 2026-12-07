// DupliX 2 (design v5, 15): the graph editor's window (Win32, GDI, drawn by itself). Every change goes through
// dxg5/edit.h and ends in ed::Commit (one AE undo step). A value being dragged is written while it is dragged, so
// the preview follows it (the user, 11/30; design v4 7 wrote only at the release): the drag is still one undo step.
// The same window runs in After Effects and on its own (src/editor_app), and a test script drives it (at the end).
//
// A node: its title, its outputs (a socket on the right each), its inputs (a socket on the left each, a name, the
// value when nothing is wired). Geometry wires are green, value wires grey (dashed when they carry a field).
//   right-click empty space      add a node
//   drag a node's title          move it            Delete: remove the selected node
//   drag from an output          to an input to wire (it snaps to the nearest input that fits, 24 px); right-click
//                                a wired input to unwire; drag from a wired input to lift its wire off (Blender)
//   click a value                type a number (a formula of numbers is worked out); drag it left / right to change it
//   right-click a value          Expose to a macro, link to / unlink a macro, Connect Expression, reset
//   click an Expression's text   edit its formula (lines x = ..., Ctrl+Enter applies; inputs and outputs follow it)
//   click a math node's operator choose another (its unused inputs hide, their wires stay)
//   right-click a node           Open, Copy for Myself, Ungroup, Make Group, Expand / Collapse a formula, Group
//   Ctrl / Shift+right-drag      cut wires / add reroutes
//   Alt / Shift+Alt+right-drag   lazy connect / pick sockets
//   Tab / Esc                    open the selected group or Expression / back;  Shift+click, Ctrl+G: group them
//   drag a macro (right) onto a value   link it;  double-click a macro: rename it
//   Ctrl+Z / Ctrl+Shift+Z        AE's Undo / Redo
//   middle-drag                  pan;  wheel: zoom about the cursor;  Home: zoom to fit
//   the ▸ of a group's title     open it (as Tab)
#include "v2/dx2_editor.h"
#include "v2/dx2_png.h"
#include "dxg5/viewparts.h"
#include "dxg5/eval.h"
#include "dxg5/rack2.h"

#include <windowsx.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace dx2 {
namespace ed {
namespace {

using dx5::MacroKind;

constexpr int kNodeW = dx5::kNodeWidth, kTitleH = dx5::kNodeTitleHeight, kRowH = dx5::kNodeRowHeight;
constexpr int kPort = 5, kPanelW = 230, kTabH = 26, kStatusH = 20;
constexpr COLORREF kBg = RGB(30, 30, 32), kGridC = RGB(40, 40, 43), kNodeC = RGB(52, 52, 56), kNodeSel = RGB(70, 70, 78),
                   kTitleGen = RGB(48, 110, 90), kTitleSet = RGB(64, 92, 140), kTitleVal = RGB(90, 78, 120),
                   kTitleOut = RGB(120, 84, 50), kText = RGB(222, 222, 222), kDim = RGB(150, 150, 150),
                   kLinkC = RGB(110, 190, 240), kPanelC = RGB(38, 38, 41), kWarn = RGB(240, 160, 80), kTabC = RGB(44, 44, 48);

COLORREF TypeColor(dx5::Type t)
{
    switch (t) {
    case dx5::Type::Geometry: return RGB(90, 200, 140);
    case dx5::Type::Int: return RGB(60, 140, 90);
    case dx5::Type::Bool: return RGB(200, 120, 160);
    case dx5::Type::Vector: return RGB(120, 110, 220);
    case dx5::Type::Rotation: return RGB(150, 120, 230);
    default: return RGB(160, 160, 160);
    }
}

enum class Hit { None, Canvas, Title, GroupOpen, OutPort, InPort, Value, ExprText, OpRow, FromRow, Macro, UnusedToggle, Back, Panel, FrameTitle, Reroute };
struct HitInfo {
    Hit what = Hit::None;
    uint32_t node = 0;
    int index = 0;  // the output, the input (row in Node::inputs), or the macro
    MacroKind macroKind = MacroKind::Float;
    int axis = -1;  // a vector input's row (0 x, 1 y, 2 z: Rack design 6.6), -1 the input itself
};

enum class Drag { None, Move, Grab, Wire, Scrub, Pan, MacroLink, Box, RackUnit, Knife, RerouteLine, Lazy, LazyPick };
constexpr size_t kRightPathPoints = 256;

bool IsPathDrag(Drag drag) { return drag == Drag::Knife || drag == Drag::RerouteLine; }
bool IsRightDrag(Drag drag) { return IsPathDrag(drag) || drag == Drag::Lazy || drag == Drag::LazyPick; }

struct MoveOrigin {
    uint32_t id;
    double x, y;
};
enum class View { Nodes, Rack, Code };
constexpr int kApplyId = 9001;
constexpr UINT_PTR kProblemTimer = 1;
constexpr double kZoomMin = 0.3, kZoomMax = 3, kSnap = 24;
constexpr double kInsertMargin = 40;

struct MacroRowInfo {
    MacroKind kind;
    int k;
    bool header = false;   // the "Int Macros" / "Macros" heading
    bool unused = false;   // the "unused" heading (click: fold / unfold), or a row under it (design v5 4.4)
};

// An opened Expression node or group (Tab, design v5 8.3 and 12.1): its inside is edited here and written back to the
// graph it is in on every change (one AE undo step). A built-in group is only shown.
struct Frame {
    bool expr = false, setBlock = false, readOnly = false;
    uint32_t node = 0;
    std::string name, key;
    dx5::Graph graph, original;
    double panX = 30, panY = 30, zoom = 1;
};

// The rack's clickable rows and drop gaps, rebuilt on paint.
enum class SHit {
    Value, Expr, OpenNodes, Chain, NewChain, MergeChain, PartTitle, PartAdd, AddEnd, DropGap,
    OpenBody, Code, EditGroup, Selection, SelectionNodes, ConditionAdd, ConditionKind, ConditionMode,
    ConditionInvert, ConditionRemove, ConditionAxis, ConditionValue, Order, Override, LayerStart,
    LayerRowLayer, LayerRowN, LayerAddRow, LayerRemoveRow, AddLane, RemoveLane
};
struct RackHit {
    RECT r{};
    SHit what = SHit::Value;
    uint32_t node = 0;
    int input = -1, axis = -1;
    int part = -1, row = -1;
    std::string text;
};
enum class RackEdit { None, LayerStart, LayerRowN, ChainName, Condition };

struct Win {
    Session* s = nullptr;
    HWND wnd = nullptr, edit = nullptr;
    HFONT font = nullptr, bold = nullptr;
    // the node view: screen = world * zoom + pan (+ the tabs); its fonts are made again for each zoom
    double panX = 30, panY = 30, zoom = 1;
    HFONT zFont = nullptr, zBold = nullptr;
    double fontZoom = 0;
    // a wire being dragged: the input it snaps to; a wire lifted off an input (restored if the drag is cut short)
    struct WireSnap {
        uint32_t node = 0;
        int socket = -1, axis = -1;
        bool popout = false;
    } snap;
    bool lifted = false;
    bool wireFromInput = false;
    uint32_t liftNode = 0;
    std::string liftInput;
    dx5::Link liftLink{};
    dx5::Graph liftBefore;
    // a macro dragged from the panel
    MacroKind macroDragKind = MacroKind::Float;
    int macroDragK = -1;
    // the add menu's search
    bool editSearch = false, enterPressed = false;
    POINT searchAt{};
    uint32_t selected = 0;
    std::string clip;
    // a drag
    Drag drag = Drag::None;
    POINT start{}, now{};
    uint32_t dragNode = 0;
    int dragIndex = 0, dragAxis = -1;
    double startX = 0, startY = 0, startValue = 0;
    dx5::Quat startRotation;
    std::vector<uint32_t> moveItems;
    std::vector<MoveOrigin> moveFrom;
    std::vector<uint32_t> moveFrames;
    std::vector<uint32_t> detachNodes;
    dx5::Pt frameDelta;
    dx5::Graph moveBefore;
    uint32_t wireReroute = 0;
    bool moved = false;
    std::string grabLabel;
    bool grabNewlyAdded = false;
    bool grabRemoveOnCancel = false;
    bool offsetUpstream = false;
    bool attachOnConfirm = true;
    bool ignoreRightUp = false;
    bool suppressMoveAltUp = false;  // Alt can be released after the mouse ends a move.
    std::vector<dx5::Pt> rightPath;
    std::string lastAddedKey;  // the test script's "last", even after undo
    // the edit box: what it edits
    uint32_t editNode = 0, editFrame = 0;
    int editInput = -1, editMacro = -1, editAxis = -1;
    MacroKind editMacroKind = MacroKind::Float;
    bool editExprText = false;
    WNDPROC editProc = nullptr;
    std::vector<MacroRowInfo> macroRows;  // the macros listed in the panel, top to bottom
    std::string status;                   // the last refusal (shown at the bottom)
    // the views (design v5 8.4, 14)
    View view = View::Nodes;
    HWND code = nullptr, apply = nullptr, codeMsg = nullptr;
    HFONT mono = nullptr;
    WNDPROC codeProc = nullptr;
    bool codeError = false;
    // opened Expression nodes and groups, outermost first; the nodes picked with Shift (Ctrl+G groups them)
    std::vector<Frame> frames;
    std::vector<uint32_t> multi, parts;
    bool unusedOpen = false;  // the macros panel's "unused" list unfolded
    bool editMultiline = false;
    std::string macroLog;     // the last "macros used / unused" logged
    std::vector<std::string> problems;  // what the last render of this graph found (the Overview shows one line)
    // the macros' values (a render's): shown where a macro is wired and on Macro nodes
    MacroSnapshot macros;
    uint64_t dragSerial = 0;  // the drag going on (its writes are one undo step)
    int liveWrites = 0;       // written while that drag went on
    int saves = 0;            // changes written (tests)
    // The shown chain (-1: Merge), scroll, and the rows from the last paint.
    int rackChain = 0;
    int rackScroll = 0, rackHeight = 0;
    std::vector<RackHit> rackHits;
    std::vector<bool> rackShades;
    std::vector<RECT> rackValueBoxes;
    std::string rackMessage;  // the rack's notice when it has nothing to show (tests)
    std::set<uint32_t> rackOpened, rackSelections;
    uint32_t rackSelected = 0;
    bool rackSelectedLayers = false;
    int rackDragFrom = -1, rackDropLine = -1;
    RECT rackEditRect{};
    RackEdit rackEdit = RackEdit::None;
    RackHit rackEditHit;
} g_win;

// Keys and mouse buttons held by a test script.
std::set<int> g_testHeld;
bool Held(int vk);

// The graph the node view shows: the effect's, or the inside of what is opened.
dx5::Graph& G() { return g_win.frames.empty() ? g_win.s->graph : g_win.frames.back().graph; }

std::wstring W(const std::string& u8)
{
    if (u8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), -1, nullptr, 0);
    std::wstring w((size_t)std::max(n - 1, 0), L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), -1, &w[0], n);
    return w;
}
std::string U8(const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s((size_t)std::max(n - 1, 0), '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}

// a Float always shows it is one: 100.0, not 100 (the user, 11/29); the decimal it stands for, never an exponent
// (0.1, not 0.09999999999999995 or 1e-05: the user, 11/30)
std::string FloatText(double v)
{
    std::string s = dx5::Num(dx5::CleanFloat(v));
    if (s.find_first_of(".eEn") == std::string::npos) s += ".0";
    return s;
}

std::string Num(double v, bool integer)
{
    if (integer) return std::to_string((long long)std::llround(v));
    return dx5::Num(dx5::CleanFloat(v));
}

// a node's table entry here: a math node's is its operator's (its inputs a, b, c as the operator uses them), a user's
// group's comes from the graph
const dx5::NodeDef* DefOfNode(const dx5::Node& n)
{
    if (const dx5::MathOpDef* m = dx5::MathOpOf(n)) return dx5::FindDef(m->CodeName());
    return dx5::DefFor(G(), n.type);
}
const dx5::InputDef* InDef(const dx5::Node& n, const std::string& name)
{
    return dx5::InputDefOf(G(), n, name);
}
// what an input is called on screen (Rack design 6): its label; an Expression's inputs keep their names
std::string ShownName(const dx5::Node& n, int k)
{
    const dx5::InputDef* d = InDef(n, n.inputs[k].name);
    return d ? dx5::InputLabel(*d) : n.inputs[k].name;
}
int NumOutputs(const dx5::Node& n) { return (int)dx5::OutputsOf(G(), n).size(); }
bool IsMacroNode(const dx5::Node& n, MacroKind* kind = nullptr) { return dx5::MacroKindOfNode(n.type, kind); }
// Formula and dropdown rows sit between the outputs and the inputs.
int TextRows(const dx5::Node& n)
{
    if (dx5::IsMathFamily(n.type) || n.type == "pick") return 1;
    if (n.type != "expr") return 0;
    return std::max(1, (int)std::count(n.text.begin(), n.text.end(), '\n') + 1);
}
bool HasTextRow(const dx5::Node& n) { return n.type == "expr"; }
// inputs drawn: a math node hides those its operator does not use (design v5 6.2)
bool Shown(const dx5::Node& n, int k) { return dx5::InputVisible(G(), n, k); }
bool IsPopout(const dx5::Node& n, int k)
{
    const auto& snap = g_win.snap;
    return g_win.view == View::Nodes && g_win.drag == Drag::Wire && snap.popout && snap.node == n.id && snap.socket == k;
}
bool VecRows(const dx5::Node& n, int k) { return dx5::ShowsRows(G(), n, k) || IsPopout(n, k); }
int VecDims(const dx5::Node& n, int k)
{
    const dx5::InputDef* d = InDef(n, n.inputs[k].name);
    return d ? d->dims : 3;
}
bool XyzAdapter(const dx5::Node& n, int k)
{
    return dx5::SupportsVectorRows(G(), n, k) && VecDims(n, k) == 3;
}
bool HasPartPorts(const dx5::Node& n, int k)
{
    if (!dx5::ShowsRows(G(), n, k)) return false;
    const int dims = VecDims(n, k);
    const auto hasPart = [dims](const dx5::InputSlot& slot) {
        for (int a = 0; a < dims; a++)
            if (slot.part[a].from) return true;
        return false;
    };
    if (hasPart(n.inputs[k])) return true;
    // Keep the adapter's sockets available until the lifted wire is dropped.
    const dx5::Node* before = g_win.lifted && g_win.liftNode == n.id ? g_win.liftBefore.Find(n.id) : nullptr;
    return before && hasPart(before->inputs[k]);
}
bool IsGeometryInput(const dx5::Node& n, int k)
{
    const dx5::InputDef* d = InDef(n, n.inputs[k].name);
    return d && d->type == dx5::Type::Geometry;
}

struct SocketRows {
    std::vector<int> inputs;  // row by input index
    int count;
};

SocketRows RowsFor(const dx5::Node& n, const std::vector<dx5::OutputDef>& outs)
{
    // Outputs keep their rows. A Geometry input can share a same-named output row because it has no value box.
    SocketRows rows{std::vector<int>(n.inputs.size(), -1), (int)outs.size() + TextRows(n)};
    std::vector<bool> paired(outs.size(), false);
    for (const bool geometry : {true, false}) {
        for (int i = 0; i < (int)n.inputs.size(); i++) {
            if (!Shown(n, i) || IsGeometryInput(n, i) != geometry) continue;
            if (geometry) {
                for (int out = 0; out < (int)outs.size(); out++) {
                    if (paired[out] || outs[out].type != dx5::Type::Geometry || outs[out].name != n.inputs[i].name)
                        continue;
                    rows.inputs[i] = out;
                    paired[out] = true;
                    break;
                }
                if (rows.inputs[i] >= 0) continue;
            }
            rows.inputs[i] = rows.count++;
            if (VecRows(n, i)) rows.count += VecDims(n, i);
        }
    }
    return rows;
}

SocketRows RowsFor(const dx5::Node& n) { return RowsFor(n, dx5::OutputsOf(G(), n)); }
int InputRow(const dx5::Node& n, int in) { return RowsFor(n).inputs[in]; }
// "count" / "count.x": what the edits call an input or one of its rows
std::string SlotName(const dx5::Node& n, int k, int axis)
{
    return axis < 0 ? n.inputs[k].name : n.inputs[k].name + "." + char('x' + axis);
}
double Component(const dx5::InputSlot& s, int axis)
{
    return dx5::AsFloat(dx5::XYZComponent(s.value, axis));
}
// ---- layout ----
RECT CanvasRect()
{
    RECT c;
    GetClientRect(g_win.wnd, &c);
    c.top = kTabH;
    c.right = std::max(c.left, c.right - kPanelW);
    c.bottom = std::max(c.top, c.bottom - kStatusH);
    return c;
}
// a length of the node view on the screen
int Z(double v) { return (int)std::lround(v * g_win.zoom); }
int WorldH(const dx5::Node& n) { return dx5::NodeCardHeight(RowsFor(n).count); }
dx5::Pt ToGraph(POINT client)
{
    return {(client.x - g_win.panX) / g_win.zoom, (client.y - kTabH - g_win.panY) / g_win.zoom};
}
POINT ToScreen(dx5::Pt p)
{
    return {std::lround(p.x * g_win.zoom + g_win.panX), std::lround(p.y * g_win.zoom + g_win.panY) + kTabH};
}
RECT NodeRect(const dx5::Node& n)
{
    const POINT p = ToScreen({n.x, n.y});
    return {p.x, p.y, p.x + Z(kNodeW), p.y + Z(WorldH(n))};
}
int RowTop(const dx5::Node& n, int row) { return ToScreen({n.x, n.y}).y + Z(kTitleH + row * kRowH); }
int RowMid(const dx5::Node& n, int row) { return ToScreen({n.x, n.y}).y + Z(kTitleH + row * kRowH + kRowH / 2); }
POINT OutPort(const dx5::Node& n, int out) { return {ToScreen({n.x, n.y}).x + Z(kNodeW), RowMid(n, out)}; }
POINT InPort(const dx5::Node& n, int in) { return {ToScreen({n.x, n.y}).x, RowMid(n, InputRow(n, in))}; }
// a vector input's component boxes: the whole width but a margin at the left for the adapter's brace (Rack design 7.2)
constexpr int kVecBoxL = 22, kVecBoxR = 6;
// the adapter: a block out at the node's left edge, its sockets in the middle of it
constexpr int kAdapterW = 20;
RECT AdapterBlock(const dx5::Node& n, int in)
{
    const int row = InputRow(n, in) + 1;
    const long x = ToScreen({n.x, n.y}).x;
    return {x - Z(kAdapterW), RowTop(n, row) + Z(2), x, RowTop(n, row + VecDims(n, in)) - Z(2)};
}
POINT AdapterTop(const dx5::Node& n, int in)
{
    const POINT tip = InPort(n, in);
    const RECT block = AdapterBlock(n, in);
    return {(2 * tip.x + block.left) / 3, (tip.y + 2 * block.top) / 3};
}
// a component's socket on the adapter, at its box's row (Rack design 7.2)
POINT PartPort(const dx5::Node& n, int in, int axis)
{
    return {ToScreen({n.x, n.y}).x - Z(kAdapterW / 2), RowMid(n, InputRow(n, in) + 1 + axis)};
}
dx5::LegLayout Layout()
{
    return {
        [](uint32_t node, int output) { return ToGraph(OutPort(*G().Find(node), output)); },
        [](const dx5::WireRef& wire) {
            const dx5::Node& n = *G().Find(wire.to);
            const int k = (int)(n.In(wire.input) - n.inputs.data());
            return ToGraph(wire.axis < 0 ? InPort(n, k) : PartPort(n, k, wire.axis));
        }
    };
}

dx5::FrameLayout FrameLay()
{
    return {[](const dx5::Node& n) { return dx5::Box{n.x, n.y, n.x + kNodeW, n.y + WorldH(n)}; }};
}

RECT FrameRect(uint32_t id, const dx5::FrameLayout& layout)
{
    const dx5::Box box = dx5::FrameBox(G(), id, layout);
    const POINT a = ToScreen({box.l, box.t}), b = ToScreen({box.r, box.b});
    return {a.x, a.y, b.x, b.y};
}

RECT FrameTitleRect(RECT r, const dx5::FrameLayout& layout)
{
    r.bottom = std::min(r.bottom, r.top + Z(layout.titleH));
    return r;
}

bool PartPicked(uint32_t id)
{
    return std::find(g_win.parts.begin(), g_win.parts.end(), id) != g_win.parts.end();
}

int RerouteR() { return std::max(2, Z(FrameLay().rerouteR)); }

// an input's value field; a vector input's component box (axis < 0: its X box)
RECT ValueRect(const dx5::Node& n, int in, int axis = -1)
{
    const long x = ToScreen({n.x, n.y}).x;
    const long right = x + Z(kNodeW);
    const int row = InputRow(n, in);
    if (VecRows(n, in)) {
        const int y = RowTop(n, row + 1 + std::max(axis, 0));
        return {x + Z(kVecBoxL), y + 1, right - Z(kVecBoxR), y + Z(kRowH) - 1};
    }
    const int y = RowTop(n, row);
    return {x + Z(kNodeW / 2), y + 1, right - Z(6), y + Z(kRowH) - 1};
}
RECT TextRect(const dx5::Node& n)
{
    const RECT r = NodeRect(n);
    const int y = RowTop(n, NumOutputs(n));
    return {r.left + Z(8), y + 1, r.right - Z(8), y + Z(kRowH) * TextRows(n) - 1};
}
// the "‹ Back" bar over the canvas while something is opened
RECT BackRect()
{
    const RECT c = CanvasRect();
    return {c.left, c.top, c.left + 90, c.top + 24};
}
// the ▸ at the right of a group's title (design v5 6.1: opens its code)
RECT GroupOpenRect(const dx5::Node& n)
{
    const RECT r = NodeRect(n);
    return {r.right - Z(22), r.top, r.right, r.top + Z(kTitleH)};
}
bool IsGroup(const dx5::Node& n)
{
    const dx5::NodeDef* d = dx5::DefFor(G(), n.type);
    return d && d->group;
}
// what Tab opens: a group (built-in or the user's) or an Expression node
bool Openable(const dx5::Node& n) { return IsGroup(n) || n.type == "expr"; }
int PortR() { return std::max(2, Z(kPort)); }

void ZoomFonts()
{
    if (g_win.fontZoom == g_win.zoom && g_win.zFont) return;
    if (g_win.zFont) DeleteObject(g_win.zFont);
    if (g_win.zBold) DeleteObject(g_win.zBold);
    const int h = -std::max(4, Z(13));
    g_win.zFont = CreateFontW(h, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_win.zBold = CreateFontW(h, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_win.fontZoom = g_win.zoom;
}
RECT MacroRow(int row)
{
    const RECT c = CanvasRect();
    RECT r;
    GetClientRect(g_win.wnd, &r);
    const int y = kTabH + 34 + row * 22;
    return {c.right + 8, y, r.right - 8, y + 20};
}

bool In(const RECT& r, POINT p) { return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom; }
bool Near(POINT a, POINT b, int d) { return std::abs(a.x - b.x) <= d && std::abs(a.y - b.y) <= d; }

HitInfo HitTest(POINT p)
{
    Session* s = g_win.s;
    HitInfo h;
    if (!s) return h;
    const RECT c = CanvasRect();
    if (!In(c, p)) {
        for (size_t row = 0; row < g_win.macroRows.size(); row++) {
            const MacroRowInfo& mr = g_win.macroRows[row];
            if (!In(MacroRow((int)row), p)) continue;
            if (mr.header && mr.unused) return {Hit::UnusedToggle, 0, 0};
            if (mr.header) continue;
            HitInfo m{Hit::Macro, 0, mr.k};
            m.macroKind = mr.kind;
            return m;
        }
        return {Hit::Panel, 0, 0};
    }
    if (!g_win.frames.empty() && In(BackRect(), p)) return {Hit::Back, 0, 0};
    const dx5::Graph& g = G();
    for (auto it = g.reroutes.rbegin(); it != g.reroutes.rend(); ++it) {
        const POINT center = ToScreen({it->x, it->y});
        const double dx = p.x - center.x, dy = p.y - center.y;
        const int radius = RerouteR();
        if (dx * dx + dy * dy <= radius * radius) return {Hit::Reroute, it->id};
    }
    for (auto it = g.nodes.rbegin(); it != g.nodes.rend(); ++it) {
        const dx5::Node& n = *it;
        for (int k = 0; k < NumOutputs(n); k++)
            if (Near(OutPort(n, k), p, PortR() + 3)) return {Hit::OutPort, n.id, k};
        for (int k = 0; k < (int)n.inputs.size(); k++) {
            if (!Shown(n, k)) continue;
            const bool parts = HasPartPorts(n, k);
            if ((!parts || VecDims(n, k) == 3) && Near(InPort(n, k), p, PortR() + 3))
                return {Hit::InPort, n.id, k};
            if (parts) {
                for (int a = 0; a < VecDims(n, k); a++)
                    if (Near(PartPort(n, k, a), p, PortR() + 3)) {
                        HitInfo pi{Hit::InPort, n.id, k};
                        pi.axis = a;
                        return pi;
                    }
            }
        }
        const RECT r = NodeRect(n);
        if (!In(r, p)) continue;
        if (Openable(n) && In(GroupOpenRect(n), p)) return {Hit::GroupOpen, n.id, 0};
        if (p.y < r.top + Z(kTitleH)) return {Hit::Title, n.id, 0};
        // seen from far, a row is too small to aim at: the whole node is its handle (the user, 11/30: a move often
        // missed when zoomed out; it took the value under the cursor instead)
        if (Z(kRowH) < 12) return {Hit::Title, n.id, 0};
        if (TextRows(n) && In(TextRect(n), p)) {
            if (n.type == "pick") return {Hit::FromRow, n.id, 0};
            return {dx5::IsMathFamily(n.type) ? Hit::OpRow : Hit::ExprText, n.id, 0};
        }
        for (int i = 0; i < (int)n.inputs.size(); i++) {
            if (!Shown(n, i) || IsGeometryInput(n, i)) continue;
            if (VecRows(n, i)) {
                for (int a = 0; a < VecDims(n, i); a++)
                    if (In(ValueRect(n, i, a), p)) {
                        HitInfo v{Hit::Value, n.id, i};
                        v.axis = a;
                        return v;
                    }
            } else if (In(ValueRect(n, i), p)) {
                return {Hit::Value, n.id, i};
            }
        }
        return {Hit::Title, n.id, 0};
    }
    const auto layout = FrameLay();
    const auto frames = dx5::FramesInDrawOrder(g);
    for (auto it = frames.rbegin(); it != frames.rend(); ++it) {
        const uint32_t id = (*it)->id;
        if (In(FrameTitleRect(FrameRect(id, layout), layout), p)) return {Hit::FrameTitle, id};
    }
    return {Hit::Canvas, 0, 0};
}

// ---- what a value shows ----
std::string ConstText(const dx5::Node& n, const dx5::InputSlot& s)
{
    const dx5::InputDef* d = InDef(n, s.name);
    const dx5::Value& v = s.value;
    if (d && !d->choices.empty()) {
        const std::string& c = d->choices;
        int idx = (int)dx5::AsInt(v), i = 0;
        size_t a = 0;
        while (i < idx && a != std::string::npos) {
            a = c.find('|', a);
            if (a != std::string::npos) a++;
            i++;
        }
        if (a == std::string::npos) return Num((double)idx, true);
        const size_t b = c.find('|', a);
        return c.substr(a, b == std::string::npos ? std::string::npos : b - a);
    }
    switch (v.type) {
    case dx5::Type::Int: return Num((double)v.i, true);
    case dx5::Type::Bool: return v.i ? "true" : "false";
        return std::to_string(dx5::XYZComponent(v, 0).i) + ", " + std::to_string(dx5::XYZComponent(v, 1).i) +
               ", " + std::to_string(dx5::XYZComponent(v, 2).i);
    case dx5::Type::Vector: return FloatText(v.v.x) + ", " + FloatText(v.v.y) + ", " + FloatText(v.v.z);
    case dx5::Type::Rotation: return dx5::QuatText(v.q);
    default: return FloatText(v.f);
    }
}

std::string LinkText(const dx5::Graph& g, const dx5::InputSlot& s)
{
    const dx5::Node* f = g.Find(s.link.from);
    if (!f) return "?";
    MacroKind kind;
    if (IsMacroNode(*f, &kind)) return dx5::MacroLabel(g, kind, f->setting - 1);
    if (f->type == "expr") return dx5::ExprText(g, f->id, s.link.output);
    return "<- " + f->key;
}

std::string MacroTag(MacroKind kind, int k) { return dx5::MacroDefFor(kind).titlePrefix + std::to_string(k + 1); }

dx5::Value CurrentMacroValue(MacroKind kind, int k)
{
    const auto& v = g_win.macros;
    const bool known = v.Knows(kind, k);
    switch (kind) {
    case MacroKind::Float: return dx5::Value::F(known ? v.At(kind, k)[0] : dx5::MacroDefault(k));
    case MacroKind::Int: return dx5::Value::I(known ? (int64_t)v.At(kind, k)[0] : dx5::IntMacroDefault(k));
    case MacroKind::Float3: return dx5::Value::V(known ? v.Triple(kind, k) : dx5::Float3MacroDefault(k));
    }
    return {};
}

// the macro's value as the last render read it ("" until one did)
std::string MacroValueText(MacroKind kind, int k)
{
    if (!g_win.macros.Knows(kind, k)) return "";
    const auto& a = g_win.macros.At(kind, k);
    auto text = [&](int axis) { return dx5::IsIntMacro(kind) ? std::to_string((int64_t)a[axis]) : FloatText(a[axis]); };
    return dx5::IsMacro3(kind) ? text(0) + ", " + text(1) + ", " + text(2) : text(0);
}

// the name the user gave the macro ("" for none or the default "Macro 3" a new Macro node gets)
// a node's title: a macro's has its number first (I1 Count, M3 Copy Scale: the user, 11/30)
std::string NodeTitle(const dx5::Graph& g, const dx5::Node& n)
{
    const dx5::NodeDef* d = dx5::DefFor(g, n.type);
    std::string title = d ? d->label : n.type + " (unknown)";
    MacroKind kind;
    if (IsMacroNode(n, &kind)) title = dx5::MacroTitle(kind, n.setting, dx5::MacroOwnName(g, kind, n.setting - 1));
    if (n.type == "param" || n.type == "param_geo") title = "Input: " + n.text;
    if (n.type == "group_output") title = "Group Output";
    return title;
}

// what a wired input shows in place of its value: a macro's number, name and value; a formula's text
struct LinkShow {
    std::string name, value;
    int macro = 0;
};
LinkShow LinkShown(const dx5::Graph& g, const dx5::InputSlot& s)
{
    const dx5::Node* f = g.Find(s.link.from);
    if (!f) return {"?", ""};
    MacroKind kind;
    if (IsMacroNode(*f, &kind)) {
        const int k = f->setting - 1;
        return {MacroTag(kind, k) + " " + dx5::MacroLabel(g, kind, k), MacroValueText(kind, k),
                dx5::MacroColourCode(kind, f->setting)};
    }
    if (f->type == "expr") return {LinkText(g, s), ""};
    return {"", ""};
}

COLORREF MacroColor(int code)
{
    const uint32_t rgb = dx5::MacroColour(code);
    return RGB(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255);
}

// a math node's operator as the menu names it (Subtract)
std::string OpLabel(const dx5::Node& n)
{
    const dx5::MathOpDef* m = dx5::FindMathOp(n.type, n.text);
    return m ? m->label : n.text;
}

// ---- drawing ----
void Text(HDC dc, const std::string& s, RECT r, COLORREF c, UINT fmt)
{
    SetTextColor(dc, c);
    const std::wstring w = W(s);
    DrawTextW(dc, w.c_str(), (int)w.size(), &r, fmt | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}

void FillRect(HDC dc, const RECT& r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    ::FillRect(dc, &r, b);
    DeleteObject(b);
}

HPEN WirePen(COLORREF c, bool dashed)
{
    LOGBRUSH lb{BS_SOLID, c, 0};
    return dashed ? ExtCreatePen(PS_GEOMETRIC | PS_DASH, 2, &lb, 0, nullptr) : CreatePen(PS_SOLID, 2, c);
}

void Wire(HDC dc, dx5::Pt a, dx5::Pt b, double minDx, COLORREF c, bool dashed)
{
    HPEN pen = WirePen(c, dashed);
    HGDIOBJ old = SelectObject(dc, pen);
    const auto controls = dx5::WireControls(a, b, minDx);
    POINT pts[4];
    std::transform(controls.begin(), controls.end(), pts, ToScreen);
    PolyBezier(dc, pts, 4);
    SelectObject(dc, old);
    DeleteObject(pen);
}

void Port(HDC dc, POINT p, COLORREF c, bool filled, int radius = PortR(), bool picked = false)
{
    HBRUSH b = CreateSolidBrush(filled ? c : kNodeC);
    HPEN pen = CreatePen(PS_SOLID, 1, picked ? kText : c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pen);
    const int k = radius;
    Ellipse(dc, p.x - k, p.y - k, p.x + k + 1, p.y + k + 1);
    SelectObject(dc, ob), SelectObject(dc, op);
    DeleteObject(b), DeleteObject(pen);
}

COLORREF TitleColor(const dx5::Node& n)
{
    const dx5::NodeDef* d = dx5::DefFor(G(), n.type);
    if (!d) return kDim;
    if (d->category == "Output" || n.type == "group_output") return kTitleOut;
    if (d->category == "Generate") return kTitleGen;
    if (d->category == "Geometry" && d->menu == "Read") return kTitleVal;
    if (d->category == "Set" || d->category == "Geometry") return kTitleSet;
    if (d->category == "Group") return !d->outputs.empty() && d->outputs[0].type == dx5::Type::Geometry ? kTitleSet : kTitleVal;
    return kTitleVal;
}

dx5::Type OutType(const dx5::Graph& g, uint32_t node, int out)
{
    const dx5::Node* n = g.Find(node);
    if (!n) return dx5::Type::Float;
    const dx5::Type t = dx5::OutputType(g, *n, out);
    return t == dx5::Type::Any ? dx5::Type::Float : t;
}

// Remove terminal legs with hidden sockets and upstream legs used only by those wires.
std::vector<dx5::WireLeg> VisibleLegs(const dx5::Graph& g, const dx5::LegLayout& layout)
{
    auto legs = dx5::BuildLegs(g, layout);
    std::set<uint32_t> visibleReroutes;
    for (const dx5::Reroute& r : g.reroutes) {
        if (!r.openEnd) continue;
        const auto chain = dx5::ViaChain(g, {0, 0, r.id});
        visibleReroutes.insert(chain.begin(), chain.end());
    }
    legs.erase(std::remove_if(legs.begin(), legs.end(), [&](const dx5::WireLeg& leg) {
        if (leg.endReroute) return false;
        const dx5::Node& n = *g.Find(leg.wire.to);
        const dx5::InputSlot& in = *n.In(leg.wire.input);
        const int axis = leg.wire.axis, k = (int)(&in - n.inputs.data());
        if (!Shown(n, k) || (axis >= 0 && (!HasPartPorts(n, k) || axis >= VecDims(n, k)))) return true;
        const auto via = dx5::ViaChain(g, axis < 0 ? in.link : in.part[axis]);
        visibleReroutes.insert(via.begin(), via.end());
        return false;
    }), legs.end());
    legs.erase(std::remove_if(legs.begin(), legs.end(), [&](const dx5::WireLeg& leg) {
        return leg.endReroute && !visibleReroutes.count(leg.endReroute);
    }), legs.end());
    return legs;
}

uint32_t MovingInsertNode(bool newlyAdded)
{
    if (g_win.moveFrom.size() != 1 || !g_win.moveFrames.empty()) return 0;
    const uint32_t id = g_win.moveFrom.front().id;
    return dx5::CanInsertOnWire(G(), id, newlyAdded) ? id : 0;
}

uint32_t ActiveInsertNode()
{
    if (g_win.drag == Drag::Grab) return MovingInsertNode(g_win.grabNewlyAdded);
    if (g_win.drag == Drag::Move && g_win.moved) return MovingInsertNode(false);
    return 0;
}

bool FindInsertWire(const dx5::Graph& g, const std::vector<dx5::WireLeg>& legs, uint32_t node, dx5::WireRef* hit)
{
    return dx5::WireUnderNode(g, legs, node, FrameLay().nodeBox(*g.Find(node)), hit);
}

std::string NodeStatus()
{
    if (ActiveInsertNode())
        return g_win.offsetUpstream ? "Auto-Offset: Upstream (T)" : "Auto-Offset: Downstream (T)";
    return g_win.status;
}

double DistanceSquared(POINT a, POINT b)
{
    const double x = a.x - b.x, y = a.y - b.y;
    return x * x + y * y;
}

void UpdateWireSnap(POINT p)
{
    auto& snap = g_win.snap;
    if (g_win.view != View::Nodes || !In(CanvasRect(), p)) {
        snap = {};
        return;
    }

    Win::WireSnap next;
    if (g_win.wireFromInput) {
        const dx5::Node* target = G().Find(g_win.dragNode);
        if (target && g_win.dragIndex < static_cast<int>(target->inputs.size())) {
            const std::string input = SlotName(*target, g_win.dragIndex, g_win.dragAxis);
            double best = kSnap * kSnap + 1;
            for (const dx5::Node& n : G().nodes) {
                for (int o = 0; o < NumOutputs(n); ++o) {
                    const double distance = DistanceSquared(p, OutPort(n, o));
                    if (distance > kSnap * kSnap || distance >= best ||
                        !dx5::CanConnect(G(), n.id, o, target->id, input)) continue;
                    best = distance;
                    next = {n.id, o};
                }
            }
        }
        snap = next;
        return;
    }
    const bool via = g_win.wireReroute != 0;
    const bool scalar = dx5::IsScalarOutput(G(), g_win.dragNode, g_win.dragIndex);
    double best = kSnap * kSnap + 1;
    auto consider = [&](const dx5::Node& n, int k, double distance, int axis, bool popout) {
        if (distance > kSnap * kSnap || distance >= best) return;
        dx5::Graph probe = G();
        const std::string input = SlotName(n, k, axis);
        const bool fits = via ? dx5::ConnectVia(probe, g_win.wireReroute, n.id, input, nullptr)
                              : dx5::Connect(probe, g_win.dragNode, g_win.dragIndex, n.id, input, nullptr);
        if (!fits) return;
        best = distance;
        next = {n.id, k, axis, popout};
    };

    for (const dx5::Node& n : G().nodes) {
        for (int k = 0; k < (int)n.inputs.size(); k++) {
            if (!Shown(n, k)) continue;
            const bool parts = HasPartPorts(n, k);
            const bool xyz = XyzAdapter(n, k);
            if (!parts || xyz) consider(n, k, DistanceSquared(p, InPort(n, k)), -1, false);
            // Unwired XYZ rows can reveal sockets. A whole wire hides those rows.
            const bool snapParts = xyz ? scalar && dx5::ShowsRows(G(), n, k) : parts;
            if (!snapParts) continue;
            for (int a = 0; a < VecDims(n, k); a++)
                consider(n, k, DistanceSquared(p, PartPort(n, k, a)), a, xyz && !parts);
        }
    }
    snap = next;
}

RECT TabRect(View v)
{
    const int i = (int)v;
    return {8 + i * 80, 0, 8 + i * 80 + 72, kTabH};
}

void PaintTabs(HDC dc, const RECT& client)
{
    RECT tabs = {client.left, client.top, client.right, client.top + kTabH};
    FillRect(dc, tabs, kTabC);
    const char* names[3] = {"Nodes", "Rack", "Code"};
    for (int i = 0; i < 3; i++) {
        RECT t = TabRect((View)i);
        const bool on = (int)g_win.view == i;
        if (on) FillRect(dc, {t.left, t.top + 3, t.right, t.bottom}, kBg);
        SelectObject(dc, on ? g_win.bold : g_win.font);
        Text(dc, names[i], t, on ? kText : kDim, DT_CENTER);
    }
    SelectObject(dc, g_win.font);
}

void PaintNodes(HDC dc, const RECT& client);
void PaintPanel(HDC dc, const RECT& client);

// ---- the rack view (Rack design 2, 3, 4.5): the duplications at the left, the chosen one's parts at the right ----
constexpr int kSRowH = 26, kSInH = 22, kRackListW = 190;

// the rack's numbers at the macros' values the last render had (else their defaults)
dx5::EvalContext RackCtx()
{
    dx5::EvalContext c;
    c.macro = [](int k, double) { return CurrentMacroValue(MacroKind::Float, k).f; };
    c.intMacro = [](int k, double) { return CurrentMacroValue(MacroKind::Int, k).i; };
    c.macro3 = [](int k, double) { return CurrentMacroValue(MacroKind::Float3, k).v; };
    c.layersSet = 0xff;
    return c;
}


using RackKind = dx5::RackUnit::Kind;

int RackChainIndex(const std::vector<dx5::RackChainV2>& model)
{
    return g_win.rackChain < 0 ? (int)model.size() - 1 : g_win.rackChain;
}

std::string LayerName(int layer) { return layer < 1 ? "This Layer" : "Layer " + std::to_string(layer); }

std::string NumText(double v)
{
    char b[32];
    std::snprintf(b, sizeof(b), "%.6g", std::fabs(v) < 1e-12 ? 0.0 : v);
    return b;
}

std::string LayerRowName(const dx5::LayersRow& row, const std::map<std::string, std::string>& names)
{
    if (!row.chain.empty()) {
        const auto at = names.find(row.chain);
        return at == names.end() ? row.chain : at->second;
    }
    if (row.layer >= 1 && row.count > 1)
        return LayerName(row.layer) + "–" + std::to_string(row.layer + row.count - 1);
    return LayerName(row.layer);
}

// A view of either allocation unit. The Pick Layer rows still belong to Layers.
struct RackAllocation {
    dx5::LayersSpec layers;
    dx5::PickLayerSpec pick;
    dx5::SetLayerSpec set;
    bool isPick = false;
    bool Read(const dx5::Graph& g, uint32_t id)
    {
        const dx5::Node* n = g.Find(id);
        if (!n) return false;
        isPick = n->type == "pick";
        if (!isPick) return dx5::ReadSetLayer(g, id, &set);
        return dx5::ReadPickLayer(g, id, &pick) && dx5::ReadPickLayerCandidates(g, id, &layers);
    }
    bool Write(dx5::Graph& g, uint32_t id) const
    {
        return isPick ? dx5::WritePickLayer(g, id, pick) : dx5::WriteSetLayer(g, id, set);
    }
    bool& Random() { return isPick ? pick.random : set.random; }
    int& Start() { return isPick ? pick.start : set.start; }
    int& Seed() { return isPick ? pick.seed : set.seed; }
    int Size() const { return (int)(isPick ? pick.n.size() : set.rows.size()); }
    double& Amount(int i) { return isPick ? pick.n[i] : set.rows[i].n; }
    std::string Name(int i, const std::map<std::string, std::string>& names) const
    {
        return isPick ? LayerRowName(layers.rows[i], names) : LayerName(set.rows[i].layer);
    }
};

const char* kSelectionKinds[] = {"Index", "Every", "Random", "Position"};
const char* kSelectionModes[] = {"Add", "Intersect", "Subtract"};

int RackGapAt(POINT p)
{
    if (!In(CanvasRect(), p)) return -1;
    for (const RackHit& hit : g_win.rackHits) {
        if (hit.what != SHit::DropGap || p.x < hit.r.left || p.x >= hit.r.right) continue;
        if (p.y <= (hit.r.top + hit.r.bottom) / 2 || hit.row == 1) return hit.part;
    }
    return -1;
}

int RackDropAt(POINT p)
{
    const int gap = RackGapAt(p);
    const auto model = dx5::RackModel(G());
    return dx5::RackCanDrop(G(), RackChainIndex(model), g_win.rackDragFrom, gap) ? gap : -1;
}

// The unit rows: a value column first, aligned on every row of the rack (08 "値の欄"), then the label, then extras
// (a macro's name, a share). Lanes and opened groups indent their headers; the value column moves right once for the
// deepest of them so that it stays one column.
constexpr int kRackValueW = 130, kRackNameW = 150, kRackIndent = 20;
constexpr COLORREF kRackBox = RGB(22, 22, 24), kRackFormulaBox = RGB(48, 48, 56), kRackGuide = RGB(64, 64, 72);

int TextW(HDC dc, const std::string& s);

// Flatten's `levels: outer..inner` by the placements' names: "Circle to Grid" (08 "ユニットの一覧")
std::string RackLevelsText(const dx5::Graph& graph, const std::string& levels)
{
    auto name = [&](const std::string& key) -> std::string {
        const dx5::Node* n = graph.FindKey(key);
        if (!n) return key;
        const dx5::NodeDef* d = dx5::DefFor(graph, n->type);
        return d && !d->label.empty() ? d->label : n->type;
    };
    const size_t dots = levels.find("..");
    if (dots == std::string::npos) return name(levels);
    return name(levels.substr(0, dots)) + " to " + name(levels.substr(dots + 2));
}

// how many indents the shown units go down: lanes, and groups opened with ▸
int RackNesting(const dx5::Graph& graph, const std::vector<dx5::RackUnit>& units, bool editable)
{
    int deepest = 0;
    for (const auto& u : units) {
        if (u.kind == RackKind::Merge)
            for (const auto& lane : u.lanes) deepest = std::max(deepest, 1 + RackNesting(graph, lane, editable));
        if (u.kind == RackKind::Merge || u.kind == RackKind::Text || u.kind == RackKind::Layers) continue;
        const dx5::Node* n = graph.Find(u.node);
        if (editable && n && !n->body && u.canOpen && g_win.rackOpened.count(u.node)) {
            dx5::Graph body;
            const auto steps = dx5::RackGroupBody(graph, u.node, &body);
            deepest = std::max(deepest, 1 + RackNesting(body, steps, false));
        }
    }
    return deepest;
}

// Paints the chosen chain's units at the right of the rack, row by row, one function per unit kind. `y` moves down as
// rows are painted. Each unit is read from its own graph: a group's body is shown from the body's graph.
struct RackPainter {
    HDC dc;
    const dx5::Graph& g;  // the editor's graph: Selection rows edit it
    const std::map<std::string, std::string>& names;
    dx5::EvalContext ctx;
    int right = 0;
    int y = 0;
    int valueX = 0;  // the value column, the same on every row

    int NameX() const { return valueX + kRackValueW + 12; }
    int MoreX() const { return NameX() + kRackNameW; }
    void Hit(RECT r, SHit what, uint32_t node = 0, int part = -1, int row = -1, int input = -1, int axis = -1)
    {
        g_win.rackHits.push_back({r, what, node, input, axis, part, row});
    }
    // parameter rows: every other one is lighter, counted across the whole rack (08 "操作")
    void Shade(int left)
    {
        const bool on = g_win.rackShades.size() % 2 != 0;
        g_win.rackShades.push_back(on);
        if (on) FillRect(dc, {left, y, right, y + kSInH}, kPanelC);
    }
    void Button(const std::string& label, int left, int width, SHit what, uint32_t id, int part, int row = -1)
    {
        const RECT r = {left, y, std::min(right, left + width), y + kSInH};
        Text(dc, label, r, kLinkC, DT_LEFT);
        Hit(r, what, id, part, row);
    }
    // a parameter row: [value] label  ● macro
    RECT Field(int left, const std::string& label, const dx5::RackValue& v)
    {
        Shade(left);
        const RECT vr = {valueX, y + 2, std::min(right - 6, valueX + kRackValueW), y + kSInH - 2};
        g_win.rackValueBoxes.push_back(vr);
        FillRect(dc, vr, v.formula ? kRackFormulaBox : kRackBox);
        int tx = vr.left + 6;
        if (v.macro) {
            FillRect(dc, {tx, vr.top + 4, tx + 6, vr.bottom - 4}, MacroColor(v.macro));
            tx += 11;
        }
        Text(dc, v.text, {tx, vr.top, vr.right - 4, vr.bottom}, v.macro ? MacroColor(v.macro) : v.field ? kDim : kText, DT_LEFT);
        Text(dc, label, {NameX(), y, MoreX() - 6, y + kSInH}, kDim, DT_LEFT);
        if (!v.name.empty()) {
            Text(dc, "●", {MoreX(), y, MoreX() + 14, y + kSInH}, v.macro ? MacroColor(v.macro) : kDim, DT_LEFT);
            Text(dc, v.name, {MoreX() + 14, y, right, y + kSInH}, kDim, DT_LEFT);
        }
        return vr;
    }
    RECT Plain(int left, const std::string& label, const std::string& value)
    {
        dx5::RackValue v;
        v.text = value;
        return Field(left, label, v);
    }
    // a row led by its title in the value column: "▸ Selection   All"
    void TitledRow(int left, const std::string& title, const std::string& text)
    {
        Shade(left);
        Text(dc, title, {valueX, y, NameX() - 6, y + kSInH}, kDim, DT_LEFT);
        Text(dc, text, {NameX(), y, right - 6, y + kSInH}, kText, DT_LEFT);
    }
    void Selection(int left, uint32_t id, int part);
    void BodyText(int left, const std::string& code, uint32_t id, int part);
    void Units(const dx5::Graph& graph, const std::vector<dx5::RackUnit>& units, int left, bool root, bool editable);
    void Header(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part, bool root, bool editable);
    void TextUnit(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part, bool editable);
    void MergeUnit(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part, bool editable);
    void LayersUnit(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part);
    void AllocationRows(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part, bool editable);
    void FieldRows(const dx5::Graph& graph, const dx5::Node& n, const dx5::RackUnit& u, int left, int part, bool editable);
    void FlattenRow(const dx5::Graph& graph, const dx5::Node& n, const dx5::RackUnit& u, int left, int part, bool editable);
    void OpenedBody(const dx5::Graph& graph, const dx5::Node& n, const dx5::RackUnit& u, int left, int part, bool editable);
};

// the summary, and when opened the conditions under a guide line (08 "Selection")
void RackPainter::Selection(int left, uint32_t id, int part)
{
    const auto s = dx5::ReadSelection(g, id);
    const bool open = g_win.rackSelections.count(id) != 0;
    std::string title = "Selection";
    if (!s.broken) title = (open ? "▾ " : "▸ ") + title;
    const int shared = dx5::SelectionShared(g, id);
    if (shared) title += "  ● " + std::to_string(shared);
    const auto summary = dx5::SelectionSummary(g, id);
    TitledRow(left, title, summary);
    Hit({left, y, right, y + kSInH}, s.broken ? SHit::SelectionNodes : SHit::Selection, id, part);
    g_win.rackHits.back().text = summary;
    y += kSInH;
    if (s.broken || !open) return;
    const int top = y;
    for (int k = 0; k < (int)s.rows.size(); ++k) {
        const auto& row = s.rows[k];
        if (k) Button(kSelectionModes[(int)row.mode], valueX + 6, kRackValueW - 6, SHit::ConditionMode, id, part, k);
        Button(kSelectionKinds[(int)row.kind], NameX(), 80, SHit::ConditionKind, id, part, k);
        Button(row.invert ? "☑ Invert" : "☐ Invert", NameX() + 80, 85, SHit::ConditionInvert, id, part, k);
        Button("X", NameX() + 170, 28, SHit::ConditionRemove, id, part, k);
        y += kSInH;
        auto conditionValue = [&](int column, const std::string& label, const std::string& value) {
            Hit(Plain(left, label, value), SHit::ConditionValue, id, part, k, column);
            y += kSInH;
        };
        const std::string noun = dx5::SelectionNoun(g, id);
        switch (row.kind) {
        case dx5::SelKind::Index: conditionValue(0, "Index of " + noun, row.indices); break;
        case dx5::SelKind::Every:
            conditionValue(0, "Every N of " + noun, std::to_string(row.every));
            conditionValue(1, "Start", std::to_string(row.start));
            break;
        case dx5::SelKind::Random:
            conditionValue(0, "Chance %", NumText(row.percent));
            conditionValue(1, "Seed", std::to_string(row.seed));
            break;
        case dx5::SelKind::Position:
            Hit(Plain(left, "Axis", std::string(1, "XYZ"[std::clamp(row.axis, 0, 2)])), SHit::ConditionAxis, id, part, k);
            y += kSInH;
            conditionValue(0, "Minimum", NumText(row.lo));
            conditionValue(1, "Maximum", NumText(row.hi));
            break;
        }
    }
    Button("+ Add condition", valueX, 130, SHit::ConditionAdd, id, part);
    y += kSInH;
    FillRect(dc, {left + 6, top, left + 8, y}, kRackGuide);
}

void RackPainter::BodyText(int left, const std::string& code, uint32_t id, int part)
{
    std::istringstream lines(code);
    for (std::string line; std::getline(lines, line);) {
        const RECT r = {left + 16, y, right, y + kSInH};
        Text(dc, line, r, kDim, DT_LEFT);
        Hit(r, SHit::Code, id, part);
        g_win.rackHits.back().text = line;
        y += kSInH;
    }
}

void RackPainter::Units(const dx5::Graph& graph, const std::vector<dx5::RackUnit>& units, int left, bool root, bool editable)
{
    for (int i = 0; i < (int)units.size(); i++) {
        const auto& u = units[i];
        const int part = root ? i : -1;
        Header(graph, u, left, part, root, editable);
        if (u.kind == RackKind::Text) TextUnit(graph, u, left, part, editable);
        else if (u.kind == RackKind::Merge) MergeUnit(graph, u, left, part, editable);
        else if (u.kind == RackKind::Layers) LayersUnit(graph, u, left, part);
        else if (const dx5::Node* n = graph.Find(u.node)) {
            AllocationRows(graph, u, left, part, editable);
            FieldRows(graph, *n, u, left, part, editable);
            FlattenRow(graph, *n, u, left, part, editable);
            OpenedBody(graph, *n, u, left, part, editable);
        }
        y += 6;
    }
}

void RackPainter::Header(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part, bool root, bool editable)
{
    const uint32_t id = u.node;
    const dx5::Node* n = graph.Find(id);
    const RECT h = {left, y, right, y + kSRowH};
    const bool selected = editable && g_win.rackSelected == id && g_win.rackSelectedLayers == (u.kind == RackKind::Layers);
    FillRect(dc, h, selected ? kNodeSel : kNodeC);
    FillRect(dc, {h.left, h.top, h.left + 4, h.bottom}, n ? TitleColor(*n) : kTitleVal);
    if (root) Hit(h, SHit::DropGap, id, part);
    if (editable) Hit({h.left, h.top, h.right - 28, h.bottom}, SHit::PartTitle, id, part, u.kind == RackKind::Layers);
    int titleLeft = left + 12;
    if (u.canOpen && editable) {
        Button(g_win.rackOpened.count(id) ? "▾" : "▸", titleLeft, 20, SHit::OpenBody, id, part);
        titleLeft += 20;
    }
    SelectObject(dc, g_win.bold);
    Text(dc, u.kind == RackKind::Text ? "Code" : u.name, {titleLeft, y, right - 52, h.bottom}, kText, DT_LEFT);
    SelectObject(dc, g_win.font);
    if (root) Button("+", right - 26, 24, SHit::PartAdd, id, part);
    y += kSRowH + 2;
}

// a step the rack cannot show as a unit: its statement, as the code view writes it (08 "作り")
void RackPainter::TextUnit(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part, bool editable)
{
    if (editable) return BodyText(left, dx5::RackStepCode(graph, u.node), u.node, part);
    Text(dc, dx5::RackStepCode(graph, u.node), {left + 16, y, right, y + kSInH}, kDim, DT_LEFT);
    y += kSInH;
}

// the lanes, each an indented rack with a guide line at its left (08 "並べてつなぐ")
void RackPainter::MergeUnit(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part, bool editable)
{
    for (int k = 0; k < (int)u.lanes.size(); ++k) {
        Text(dc, "Lane " + std::to_string(k + 1), {left + 12, y, right - 34, y + kSInH}, kDim, DT_LEFT);
        if (editable && u.lanes.size() > 2) Button("X", right - 34, 24, SHit::RemoveLane, u.node, part, k);
        y += kSInH;
        const int top = y;
        Units(graph, u.lanes[k], left + kRackIndent, false, editable);
        FillRect(dc, {left + 12, top, left + 14, y - 6}, kRackGuide);
    }
    if (editable) {
        Button("+ Lane", left + 12, 110, SHit::AddLane, u.node, part);
        y += kSInH;
    }
}

// the candidates: one value per row (08 "Layers")
void RackPainter::LayersUnit(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part)
{
    dx5::LayersSpec layers;
    if (!dx5::ReadLayers(graph, u.node, &layers)) return;
    for (int k = 0; k < (int)layers.rows.size(); ++k) {
        Hit(Plain(left, "", LayerRowName(layers.rows[k], names)), SHit::LayerRowLayer, u.node, part, k);
        Button("X", NameX(), 25, SHit::LayerRemoveRow, u.node, part, k);
        y += kSInH;
    }
    Button("+ Add a layer", valueX, 125, SHit::LayerAddRow, u.node, part);
    y += kSInH;
}

// Pick Layer and Set Layer: Order, Start at copy / Seed, a row per candidate, the sample (08 "Pick Layer", "Set Layer")
void RackPainter::AllocationRows(const dx5::Graph& graph, const dx5::RackUnit& u, int left, int part, bool editable)
{
    const uint32_t id = u.node;
    RackAllocation allocation;
    if ((u.name != "Pick Layer" && u.name != "Set Layer") || !allocation.Read(graph, id)) return;
    const bool random = allocation.Random();
    uint32_t overrideNode = 0;
    const std::string note = allocation.isPick ? dx5::PickLayerOverride(graph, id, &overrideNode) : "";
    const RECT order = Plain(left, "Order", random ? "Random ▾" : "In sequence ▾");
    if (editable) Hit(order, SHit::Order, id, part);
    if (!note.empty()) {
        // overridden: the Order is faint, the note beside its label leads to the unit that overrides it
        FillRect(dc, order, kPanelC);
        Text(dc, random ? "Random ▾" : "In sequence ▾", {order.left + 6, order.top, order.right - 4, order.bottom}, kDim, DT_LEFT);
        const int nx = NameX() + TextW(dc, "Order") + 16;
        Button("ⓘ " + note, nx, right - nx, SHit::Override, overrideNode, part);
        g_win.rackHits.back().text = note;
    }
    y += kSInH;
    const auto start = Plain(left, random ? "Seed" : "Start at copy", std::to_string(random ? allocation.Seed() : allocation.Start()));
    if (editable) Hit(start, SHit::LayerStart, id, part);
    y += kSInH;
    double total = 0;
    for (int k = 0; k < allocation.Size(); ++k) {
        const int count = allocation.isPick && allocation.layers.rows[k].layer >= 1 ? allocation.layers.rows[k].count : 1;
        total += allocation.Amount(k) * count;
    }
    for (int k = 0; k < allocation.Size(); ++k) {
        const int count = allocation.isPick && allocation.layers.rows[k].layer >= 1 ? allocation.layers.rows[k].count : 1;
        const double amount = allocation.Amount(k);
        const RECT r = Plain(left, allocation.Name(k, names), (random ? "Chance " : "× ") + NumText(amount));
        if (random && total > 0)
            Text(dc, NumText(std::round(100 * amount * count / total)) + "%", {MoreX(), y, MoreX() + 44, y + kSInH}, kDim, DT_RIGHT);
        if (editable) {
            Hit(r, SHit::LayerRowN, id, part, k);
            if (!allocation.isPick) {
                Hit({NameX(), r.top, MoreX() - 6, r.bottom}, SHit::LayerRowLayer, id, part, k);
                if (allocation.Size() > 1) Button("X", MoreX() + (random ? 56 : 0), 25, SHit::LayerRemoveRow, id, part, k);
            }
        }
        y += kSInH;
    }
    if (!random) {
        Text(dc, dx5::RackLayerSequence(graph, id), {valueX + 6, y, right, y + kSInH}, kDim, DT_LEFT);
        y += kSInH;
    }
    if (editable && !allocation.isPick) {
        Button("+ Add a layer", valueX, 125, SHit::LayerAddRow, id, part);
        y += kSInH;
    }
}

// the call's arguments and its Selection (08 "値の欄")
void RackPainter::FieldRows(const dx5::Graph& graph, const dx5::Node& n, const dx5::RackUnit& u, int left, int part, bool editable)
{
    const uint32_t id = u.node;
    for (const dx5::RackField& f : u.fields) {
        if (f.selection) {
            if (editable) Selection(left, id, part);
            else {
                TitledRow(left, f.label, dx5::SelectionSummary(graph, id));
                y += kSInH;
            }
            continue;
        }
        const auto in = std::find_if(n.inputs.begin(), n.inputs.end(), [&](const dx5::InputSlot& s) { return s.name == f.input; });
        if (in == n.inputs.end()) continue;
        const int k = (int)(in - n.inputs.begin());
        const dx5::NodeDef* nd = dx5::DefFor(graph, n.type);
        const int index = nd ? nd->Input(f.input) : -1;
        const dx5::InputDef* def = index >= 0 ? &nd->inputs[index] : nullptr;
        if (f.axis >= 0 && def && f.axis >= def->dims) continue;
        auto v = dx5::RackValueOf(graph, id, f.input, f.axis, ctx);
        if (editable && def && !def->choices.empty() && !in->link.from) v.text = ConstText(n, *in);
        std::string label = f.label;
        if (f.axis >= 0) label += std::string(" ") + char('X' + f.axis);
        if ((n.type == "scale" && f.input == "scale") || (n.type == "fade" && f.input == "opacity")) label += " %";
        if (v.formula && !v.field) v.text += "  ƒ";
        const RECT r = Field(left, label, v);
        if (editable) Hit(r, v.formula ? (v.field ? SHit::OpenNodes : SHit::Expr) : SHit::Value, id, part, -1, k, f.axis);
        y += kSInH;
    }
}

// Flatten with levels: the range by the placements' names, a click opens the code view (08 "ユニットの一覧", D39)
void RackPainter::FlattenRow(const dx5::Graph& graph, const dx5::Node& n, const dx5::RackUnit& u, int left, int part, bool editable)
{
    if (n.type != "flatten" || u.text.empty()) return;
    dx5::RackValue v;
    v.text = RackLevelsText(graph, u.text);
    v.formula = true;
    const RECT r = Field(left, "Levels", v);
    if (editable) {
        Hit(r, SHit::Code, u.node, part);
        g_win.rackHits.back().text = u.text;
    }
    y += kSInH;
}

// a group opened with ▸: a Set Block's code, else its body's chain as an indented rack (08 "ユニットの中身を見る")
void RackPainter::OpenedBody(const dx5::Graph& graph, const dx5::Node& n, const dx5::RackUnit& u, int left, int part, bool editable)
{
    if (!editable || !u.canOpen || !g_win.rackOpened.count(u.node)) return;
    if (n.body) BodyText(left, u.text, u.node, part);
    else {
        dx5::Graph body;
        const auto steps = dx5::RackGroupBody(graph, u.node, &body);
        Units(body, steps, left + kRackIndent, false, false);
    }
    if (n.body || dx5::FindUserGroup(graph, n.type)) {
        Button("✎ Edit", left + 16, 70, n.body ? SHit::Code : SHit::EditGroup, u.node, part);
        y += kSInH;
    }
}

void PaintRack(HDC dc)
{
    g_win.rackHits.clear();
    g_win.rackShades.clear();
    g_win.rackValueBoxes.clear();
    const RECT c = CanvasRect();
    HRGN clip = CreateRectRgn(c.left, c.top, c.right, c.bottom);
    SelectClipRgn(dc, clip);
    const dx5::Graph& g = G();
    const auto chains = dx5::RackModel(g);
    std::map<std::string, std::string> names;
    for (const auto& c : chains)
        if (!c.merge && !c.units.empty())
            if (const auto* end = g.Find(c.units.back().node)) names.emplace(end->key, c.name);
    if (g_win.rackChain >= (int)chains.size() - 1) g_win.rackChain = chains.size() > 1 ? 0 : -1;
    const int chain = RackChainIndex(chains);
    auto hit = [&](RECT r, SHit what, uint32_t node = 0, int part = -1, int row = -1, int input = -1, int axis = -1) {
        g_win.rackHits.push_back({r, what, node, input, axis, part, row});
    };
    const int lx = c.left + 8, lr = c.left + kRackListW;
    int y = c.top + 10;
    g_win.rackMessage = chains.empty() ? "No Output: add one in the Nodes view." : "";
    if (!g_win.rackMessage.empty()) Text(dc, g_win.rackMessage, {lx + 8, y, c.right - 12, y + 24}, kDim, DT_LEFT);
    for (int k = 0; k < (int)chains.size(); k++) {
        if (chains[k].merge) {
            hit({lx, y, lr, y + 22}, SHit::NewChain);
            Text(dc, "+ New copies", {lx + 8, y, lr, y + 22}, kLinkC, DT_LEFT);
            y += 30;
            FillRect(dc, {lx, y, lr, y + 3}, kDim);
            y += 10;
        }
        const RECT r = {lx, y, lr, y + 24};
        FillRect(dc, r, k == chain ? kNodeSel : kPanelC);
        Text(dc, chains[k].merge ? "⇣ Merge" : chains[k].name, {lx + 8, y, lr - 4, y + 24}, kText, DT_LEFT);
        hit(r, chains[k].merge ? SHit::MergeChain : SHit::Chain, 0, k);
        y += 26;
        if (!chains[k].usedIn.empty()) {
            Text(dc, chains[k].usedIn, {lx + 16, y, lr - 4, y + kSInH}, kDim, DT_LEFT);
            y += kSInH;
        }
    }
    if (!chains.empty()) FillRect(dc, {lr + 6, c.top, lr + 7, c.bottom}, kGridC);

    const int x0 = lr + 22;
    RackPainter paint{dc, g, names, RackCtx(), c.right - 12, c.top + 10 - g_win.rackScroll};
    if (chain >= 0 && chain < (int)chains.size()) {
        const auto& units = chains[chain].units;
        paint.valueX = x0 + 16 + kRackIndent * RackNesting(g, units, true);
        paint.Units(g, units, x0, true, true);
        paint.Hit({x0, paint.y, paint.right, paint.y + kSInH}, SHit::DropGap, 0, (int)units.size(), 1);
        paint.Button("+ Add", x0, 90, SHit::AddEnd, 0, (int)units.size());
        paint.y += 26;
        g_win.rackDropLine = -1;
        if (g_win.drag == Drag::RackUnit && g_win.moved) {
            // the dragged unit, from its header down to the next unit's, tinted
            const RackHit* top = nullptr;
            const RackHit* next = nullptr;
            for (const RackHit& h : g_win.rackHits)
                if (h.what == SHit::DropGap) {
                    if (h.part == g_win.rackDragFrom) top = &h;
                    if (h.part == g_win.rackDragFrom + 1) next = &h;
                }
            if (top) {
                const RECT tint = {top->r.left, top->r.top, top->r.right, next ? next->r.top - 6 : paint.y};
                RECT visible;
                if (IntersectRect(&visible, &tint, &c)) {
                    HDC swatch = CreateCompatibleDC(dc);
                    HBITMAP pixel = CreateCompatibleBitmap(dc, 1, 1);
                    HGDIOBJ old = SelectObject(swatch, pixel);
                    SetPixelV(swatch, 0, 0, kLinkC);
                    GdiAlphaBlend(dc, visible.left, visible.top, visible.right - visible.left, visible.bottom - visible.top,
                                  swatch, 0, 0, 1, 1, {AC_SRC_OVER, 0, 40, 0});
                    SelectObject(swatch, old);
                    DeleteObject(pixel);
                    DeleteDC(swatch);
                }
            }
            const int gap = g_win.rackDropLine = RackDropAt(g_win.now);
            for (const RackHit& h : g_win.rackHits)
                if (h.what == SHit::DropGap && h.part == gap)
                    FillRect(dc, {h.r.left, h.r.top - 2, h.r.right, h.r.top + 1}, kLinkC);
        }
    }
    g_win.rackHeight = paint.y + g_win.rackScroll - c.top;
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
}

void Paint(HDC dc, const RECT& client)
{
    FillRect(dc, client, kBg);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_win.font);
    if (g_win.view == View::Nodes) PaintNodes(dc, client);
    else if (g_win.view == View::Rack && g_win.s) PaintRack(dc);
    PaintPanel(dc, client);
    PaintTabs(dc, client);
}

int TextW(HDC dc, const std::string& s)
{
    SIZE sz{};
    const std::wstring w = W(s);
    GetTextExtentPoint32W(dc, w.c_str(), (int)w.size(), &sz);
    return sz.cx;
}

std::string ComponentText(const dx5::InputSlot& in, int axis)
{
    const dx5::Value v = dx5::XYZComponent(in.value, axis);
    return v.type == dx5::Type::Int ? std::to_string(v.i) : FloatText(v.f);
}

// A vector input as Blender draws it (Rack design 7.1, 7.2): its name's row, then a box a component with the
// component's letter at the left and its value at the right. The XYZ adapter adds sockets on a block at the
// node's left edge.
void PaintVecRows(HDC dc, const dx5::Graph& g, const dx5::Node& n, int i, const std::string& name)
{
    const dx5::InputSlot& in = n.inputs[i];
    const RECT r = NodeRect(n);
    const int dims = VecDims(n, i);
    const dx5::InputDef* def = InDef(n, in.name);
    const dx5::Type type = def && def->HasXYZComponents() ? def->type : dx5::Type::Vector;
    const int nameRow = InputRow(n, i);
    const RECT nr = {r.left + Z(10), RowTop(n, nameRow), r.right - Z(10), RowTop(n, nameRow + 1)};
    Text(dc, name, nr, kDim, DT_LEFT);
    const bool adapter = HasPartPorts(n, i) || IsPopout(n, i);
    for (int a = 0; a < dims; a++) {
        const RECT box = ValueRect(n, i, a);
        dx5::InputSlot row;
        row.link = in.part[a];
        const LinkShow ls = row.link.from ? LinkShown(g, row) : LinkShow{};
        // a component wired from a node that shows nothing (a Math): no box, its letter only (Blender)
        const bool filled = !row.link.from || !ls.name.empty() || !ls.value.empty();
        if (filled) FillRect(dc, box, RGB(40, 40, 44));
        RECT inner = {box.left + Z(6), box.top, box.right - Z(5), box.bottom};
        const std::string letter(1, char('X' + a));
        Text(dc, letter, inner, kDim, DT_LEFT);
        const int nameL = inner.left + TextW(dc, letter) + Z(8);
        if (!row.link.from) {
            Text(dc, ComponentText(in, a), inner, kText, DT_RIGHT);
            continue;
        }
        // a macro: its value at the right in the macro's colour (Rack design 2.3, as the rack colours it), then its
        // name, dim, in what is left ("…" if it does not fit: the value's width is taken first)
        const COLORREF mc = ls.macro ? MacroColor(ls.macro) : kLinkC;
        int right = inner.right;
        if (!ls.value.empty()) {
            Text(dc, ls.value, inner, mc, DT_RIGHT);
            right -= TextW(dc, ls.value) + Z(8);
        }
        const RECT nm = {nameL, inner.top, right, inner.bottom};
        if (!ls.name.empty() && nm.right > nm.left) Text(dc, ls.name, nm, ls.value.empty() ? mc : kDim, DT_LEFT);
    }
    const auto& snap = g_win.snap;
    const bool aimed = g_win.drag == Drag::Wire && !g_win.wireFromInput && snap.node == n.id && snap.socket == i;
    if (adapter) {
        // the adapter: a block flush with the node's left edge over the component rows, a socket a row
        const int h = Z(kRowH);
        const RECT block = AdapterBlock(n, i);
        const COLORREF adapterColor = RGB(58, 58, 66);
        FillRect(dc, block, adapterColor);
        if (dims == 3) {
            // the top: a face sloping up to the name socket, lighter than the block so it reads as the block's lid
            const POINT name = InPort(n, i);
            HBRUSH brush = CreateSolidBrush(RGB(72, 72, 82));
            HGDIOBJ oldBrush = SelectObject(dc, brush), oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
            const POINT face[] = {name, {block.right, block.top + 1}, {block.left, block.top + 1}};
            Polygon(dc, face, 3);
            SelectObject(dc, oldBrush), SelectObject(dc, oldPen);
            DeleteObject(brush);
            // its sloped edge
            HPEN edge = CreatePen(PS_SOLID, 1, RGB(104, 104, 116));
            oldPen = SelectObject(dc, edge);
            MoveToEx(dc, block.left, block.top, nullptr), LineTo(dc, name.x, name.y);
            SelectObject(dc, oldPen);
            DeleteObject(edge);
        }
        // the brace: in the margin between the node's edge and the boxes, clear of the letters; a line down the
        // component rows, ends turned toward the boxes, a point toward the sockets
        HPEN bp = CreatePen(PS_SOLID, 1, kDim);
        HGDIOBJ op = SelectObject(dc, bp);
        const int bx = r.left + Z(12), top = block.top + Z(3), bot = block.bottom - Z(3), mid = (top + bot) / 2;
        const int tip = Z(4), bend = std::min(Z(3), h / 4);
        MoveToEx(dc, bx + tip, top, nullptr), LineTo(dc, bx, top + bend), LineTo(dc, bx, mid - bend), LineTo(dc, bx - tip, mid);
        LineTo(dc, bx, mid + bend), LineTo(dc, bx, bot - bend), LineTo(dc, bx + tip, bot);
        SelectObject(dc, op);
        DeleteObject(bp);
        for (int a = 0; a < dims; a++) {
            const bool hot = dims == 3 && aimed && snap.axis == a;
            Port(dc, PartPort(n, i, a), hot ? kText : TypeColor(dx5::Type::Float), hot || in.part[a].from != 0);
        }
    }
    if (!adapter || dims == 3) {
        const bool hot = adapter && aimed && snap.axis == -1;
        Port(dc, InPort(n, i), hot ? kText : TypeColor(type), hot || in.link.from != 0);
    }
}

uint32_t FrameUnderMove(POINT p)
{
    if (!g_win.attachOnConfirm) return 0;
    const auto& g = G();
    if (g.frames.empty()) return 0;
    auto excluded = g_win.parts;
    excluded.insert(excluded.end(), g_win.moveFrames.begin(), g_win.moveFrames.end());
    return dx5::FrameToAttach(g, ToGraph(p), FrameLay(), excluded);
}

uint32_t HighlightedFrame()
{
    if (g_win.drag != Drag::Grab && (g_win.drag != Drag::Move || !g_win.moved)) return 0;
    const uint32_t frame = FrameUnderMove(g_win.now);
    if (frame && std::any_of(g_win.moveItems.begin(), g_win.moveItems.end(),
                            [&](uint32_t id) { return dx5::CanAttachToFrame(G(), id, frame); }))
        return frame;
    return 0;
}

void PaintFrames(HDC dc, const RECT& canvas)
{
    const auto layout = FrameLay();
    if (G().frames.empty()) return;
    HDC swatch = CreateCompatibleDC(dc);
    HBITMAP pixel = CreateCompatibleBitmap(dc, 1, 1);
    HGDIOBJ old = SelectObject(swatch, pixel);
    SelectObject(dc, g_win.zBold);
    const uint32_t highlight = HighlightedFrame();
    for (const dx5::Frame* frame : dx5::FramesInDrawOrder(G())) {
        const dx5::Frame& f = *frame;
        const RECT r = FrameRect(f.id, layout);
        RECT visible;
        if (!IntersectRect(&visible, &r, &canvas)) continue;
        const COLORREF color = RGB((f.color >> 16) & 255, (f.color >> 8) & 255, f.color & 255);
        COLORREF body = f.color ? color : RGB(16, 16, 19);
        COLORREF band = f.color ? color : RGB(38, 38, 43);
        const bool isTarget = f.id == highlight;
        if (isTarget) {
            auto lighten = [](COLORREF c) {
                return RGB((3 * GetRValue(c) + 255) / 4, (3 * GetGValue(c) + 255) / 4,
                           (3 * GetBValue(c) + 255) / 4);
            };
            body = lighten(body);
            band = lighten(band);
        }
        SetPixelV(swatch, 0, 0, body);
        GdiAlphaBlend(dc, visible.left, visible.top, visible.right - visible.left, visible.bottom - visible.top,
                      swatch, 0, 0, 1, 1, {AC_SRC_OVER, 0, static_cast<BYTE>(isTarget ? 205 : 170), 0});
        RECT title = FrameTitleRect(r, layout);
        FillRect(dc, title, PartPicked(f.id) ? RGB(84, 94, 112) : band);
        title.left += Z(8);
        Text(dc, f.name, title, kText, DT_LEFT);
    }
    SelectObject(dc, g_win.zFont);
    SelectObject(swatch, old);
    DeleteObject(pixel);
    DeleteDC(swatch);
}

void PaintRightDrag(HDC dc, const RECT& canvas)
{
    if (!IsRightDrag(g_win.drag) || !g_win.moved) return;
    std::array<POINT, kRightPathPoints> points;
    size_t count;
    if (IsPathDrag(g_win.drag)) {
        count = g_win.rightPath.size();
        std::transform(g_win.rightPath.begin(), g_win.rightPath.end(), points.begin(), ToScreen);
    } else {
        const dx5::Node* node = G().Find(g_win.dragNode);
        if (!node) return;
        const RECT box = NodeRect(*node);
        points[0] = {(box.left + box.right) / 2, (box.top + box.bottom) / 2};
        points[1] = g_win.now;
        count = 2;
    }
    const int saved = SaveDC(dc);
    if (!saved) return;
    IntersectClipRect(dc, canvas.left, canvas.top, canvas.right, canvas.bottom);
    const bool knife = g_win.drag == Drag::Knife;
    HPEN pen = WirePen(knife ? RGB(240, 70, 70) : kLinkC, knife);
    SelectObject(dc, pen);
    Polyline(dc, points.data(), (int)count);
    RestoreDC(dc, saved);
    DeleteObject(pen);
}

void PaintNodes(HDC dc, const RECT& client)
{
    Session* s = g_win.s;
    const RECT c = CanvasRect();
    // a grid that moves with the view
    HPEN gp = CreatePen(PS_SOLID, 1, kGridC);
    HGDIOBJ old = SelectObject(dc, gp);
    const double step = 40 * g_win.zoom;
    const double gx = std::fmod(g_win.panX, step), gy = std::fmod(g_win.panY, step);
    for (double x = gx < 0 ? gx + step : gx; x < c.right; x += step)
        MoveToEx(dc, (int)x, c.top, nullptr), LineTo(dc, (int)x, c.bottom);
    for (double y = c.top + (gy < 0 ? gy + step : gy); y < c.bottom; y += step)
        MoveToEx(dc, 0, (int)y, nullptr), LineTo(dc, c.right, (int)y);
    SelectObject(dc, old);
    DeleteObject(gp);
    SetBkMode(dc, TRANSPARENT);
    ZoomFonts();
    SelectObject(dc, g_win.zFont);
    if (!s) return;
    const dx5::Graph& g = G();
    PaintFrames(dc, c);
    const auto layout = Layout();
    const auto legs = VisibleLegs(g, layout);
    dx5::WireRef insertWire;
    bool highlightInsert = false;
    if (!Held(VK_MENU)) {
        const uint32_t node = ActiveInsertNode();
        if (node && FindInsertWire(g, legs, node, &insertWire)) {
            // Validate the same edit as the drop, including Connect's loop check.
            dx5::Graph trial = g;
            highlightInsert = dx5::InsertOnWire(trial, node, insertWire, nullptr);
        }
    }
    for (const dx5::WireLeg& leg : legs) {
        if (leg.openInput) {
            Wire(dc, leg.points.front(), leg.points.back(), layout.minDx, kLinkC, false);
            continue;
        }
        uint32_t from;
        int output;
        bool active = true;
        if (leg.endReroute) {
            dx5::RerouteRoot(g, leg.endReroute, &from, &output);
        } else {
            const dx5::Node& n = *g.Find(leg.wire.to);
            const dx5::InputSlot& in = *n.In(leg.wire.input);
            if (g_win.lifted && g_win.wireReroute && leg.wire.to == g_win.liftNode &&
                SlotName(n, (int)(&in - n.inputs.data()), leg.wire.axis) == g_win.liftInput) continue;
            const dx5::Link& link = leg.wire.axis < 0 ? in.link : in.part[leg.wire.axis];
            from = link.from, output = link.output;
            active = leg.wire.axis >= 0 || dx5::LinkActive(g, n, (int)(&in - n.inputs.data()));
        }
        const dx5::Type type = OutType(g, from, output);
        const bool highlight = highlightInsert && !leg.endReroute && leg.wire.to == insertWire.to &&
                               leg.wire.input == insertWire.input && leg.wire.axis == insertWire.axis;
        const COLORREF color = highlight ? RGB(245, 245, 245) : active ? TypeColor(type) : RGB(200, 60, 60);
        Wire(dc, leg.points.front(), leg.points.back(), layout.minDx, color,
             type != dx5::Type::Geometry && dx5::IsField(g, from, output));
    }
    if (g_win.drag == Drag::Wire && g_win.wireFromInput) {
        const auto& snap = g_win.snap;
        const dx5::Node* target = g.Find(g_win.dragNode);
        const dx5::Node* from = g.Find(snap.node);
        if (target && g_win.dragIndex < static_cast<int>(target->inputs.size())) {
            const POINT start = from ? OutPort(*from, snap.socket) : g_win.now;
            const POINT end = g_win.dragAxis >= 0 ? PartPort(*target, g_win.dragIndex, g_win.dragAxis)
                                                : InPort(*target, g_win.dragIndex);
            Wire(dc, ToGraph(start), ToGraph(end), layout.minDx,
                 from ? TypeColor(OutType(g, from->id, snap.socket)) : kLinkC, false);
        }
    } else if (g_win.drag == Drag::Wire) {
        const dx5::Node* a = g.Find(g_win.dragNode);
        const auto& snap = g_win.snap;
        const dx5::Node* b = snap.node ? g.Find(snap.node) : nullptr;
        POINT end = g_win.now;
        if (b && snap.socket >= 0 && snap.socket < (int)b->inputs.size()) {
            end = snap.axis >= 0 ? PartPort(*b, snap.socket, snap.axis) : InPort(*b, snap.socket);
        }
        if (a) {
            const dx5::Reroute* r = g.FindReroute(g_win.wireReroute);
            const dx5::Pt start = r ? dx5::Pt{r->x, r->y} : layout.outPort(a->id, g_win.dragIndex);
            Wire(dc, start, ToGraph(end), layout.minDx, b ? TypeColor(OutType(g, a->id, g_win.dragIndex)) : kLinkC, false);
        }
    }
    for (const dx5::Node& n : g.nodes) {
        const dx5::NodeDef* d = dx5::DefFor(g, n.type);
        const RECT r = NodeRect(n);
        if (r.right < c.left || r.left > c.right || r.bottom < c.top || r.top > c.bottom) continue;
        const bool picked = n.id == g_win.selected || std::find(g_win.multi.begin(), g_win.multi.end(), n.id) != g_win.multi.end();
        FillRect(dc, r, picked ? kNodeSel : kNodeC);
        RECT t = {r.left, r.top, r.right, r.top + Z(kTitleH)};
        FillRect(dc, t, TitleColor(n));
        SelectObject(dc, g_win.zBold);
        t.left += Z(10);
        if (Openable(n)) {
            t.right -= Z(22);
            Text(dc, "\xE2\x96\xB8", GroupOpenRect(n), kText, DT_CENTER);  // ▸ (Tab)
        }
        (void)d;
        Text(dc, NodeTitle(g, n), t, kText, DT_LEFT);
        SelectObject(dc, g_win.zFont);
        const std::vector<dx5::OutputDef> outs = dx5::OutputsOf(g, n);
        const SocketRows rows = RowsFor(n, outs);
        for (int k = 0; k < (int)outs.size(); k++) {
            RECT orow = {r.left + Z(10), RowTop(n, k), r.right - Z(12), RowTop(n, k) + Z(kRowH)};
            Text(dc, dx5::SocketLabel(outs[k].name), orow, kDim, DT_RIGHT);
            // a Macro node shows its value (the last render's) at the left of its output
            MacroKind kind;
            if (IsMacroNode(n, &kind)) {
                const std::string mv = MacroValueText(kind, n.setting - 1);
                if (!mv.empty()) Text(dc, mv, orow, MacroColor(dx5::MacroColourCode(kind, n.setting)), DT_LEFT);
            }
            Port(dc, OutPort(n, k), TypeColor(OutType(g, n.id, k)), false);
        }
        if (HasTextRow(n)) {
            // the formula, a row a line (click: edit it; Ctrl+Enter or leaving the box applies it)
            const RECT tr = TextRect(n);
            FillRect(dc, tr, RGB(40, 40, 44));
            size_t a = 0;
            for (int line = 0; line < TextRows(n); line++) {
                size_t b = n.text.find('\n', a);
                if (b == std::string::npos) b = n.text.size();
                RECT lr = {tr.left + Z(5), tr.top + Z(kRowH) * line, tr.right - Z(5), tr.top + Z(kRowH) * (line + 1)};
                Text(dc, n.text.substr(a, b - a), lr, kLinkC, DT_LEFT);
                a = b + 1;
            }
        } else if (dx5::IsMathFamily(n.type) || n.type == "pick") {
            const bool pickFrom = n.type == "pick";
            const RECT tr = TextRect(n);
            RECT lab = {r.left + Z(10), tr.top, r.left + Z(kNodeW / 2 - 4), tr.bottom};
            Text(dc, pickFrom ? "From" : "Op", lab, kDim, DT_LEFT);
            RECT box = {r.left + Z(kNodeW / 2), tr.top, r.right - Z(6), tr.bottom};
            FillRect(dc, box, RGB(40, 40, 44));
            box.left += Z(5), box.right -= Z(5);
            Text(dc, pickFrom ? dx5::RackLevelLabel(g, n.id, true) : OpLabel(n), box, kText, DT_LEFT);
            Text(dc, "\xE2\x96\xBE", box, kDim, DT_RIGHT);  // ▾
        }
        for (int i = 0; i < (int)n.inputs.size(); i++) {
            const int row = rows.inputs[i];
            if (row < 0) continue;
            const dx5::InputSlot& in = n.inputs[i];
            if (row < (int)outs.size()) {
                Port(dc, InPort(n, i), TypeColor(dx5::Type::Geometry), in.link.from != 0);
                continue;
            }
            const dx5::InputDef* id = InDef(n, in.name);
            RECT lr = {r.left + Z(10), RowTop(n, row), r.left + Z(kNodeW / 2 - 4), 0};
            lr.bottom = lr.top + Z(kRowH);
            // a math node's input says what its operator takes (rot_apply: a is a Rotation, b a Vector)
            const dx5::Type mt = dx5::MathInputType(g, n, i);
            const std::string shown = ShownName(n, i);
            if (VecRows(n, i)) {
                PaintVecRows(dc, g, n, i, shown);
                continue;
            }
            Text(dc, mt == dx5::Type::Any ? shown : shown + "  " + dx5::TypeName(mt), lr, kDim, DT_LEFT);
            if (!id || id->type != dx5::Type::Geometry) {
                RECT vr = ValueRect(n, i);
                if (!in.link.from) {
                    FillRect(dc, vr, RGB(40, 40, 44));
                    vr.left += Z(5), vr.right -= Z(5);
                    Text(dc, ConstText(n, in), vr, kText, DT_RIGHT);
                } else {
                    // a wired input has no value field; a formula shows its text, a macro its number, name and value
                    const LinkShow ls = LinkShown(g, in);
                    const COLORREF linkColor = ls.macro ? MacroColor(ls.macro) : RGB(120, 150, 175);
                    vr.right -= Z(5);
                    if (!ls.value.empty()) {
                        SIZE sz{};
                        const std::wstring wv = W(ls.value);
                        GetTextExtentPoint32W(dc, wv.c_str(), (int)wv.size(), &sz);
                        Text(dc, ls.value, vr, linkColor, DT_RIGHT);
                        vr.right -= sz.cx + Z(6);
                    }
                    if (!ls.name.empty() && vr.right > vr.left) Text(dc, ls.name, vr, linkColor, ls.value.empty() ? DT_RIGHT : DT_LEFT);
                }
            }
            Port(dc, InPort(n, i), TypeColor(mt != dx5::Type::Any ? mt : id ? id->type : dx5::Type::Float), in.link.from != 0);
        }
    }
    for (const dx5::Reroute& r : g.reroutes) {
        uint32_t from;
        int output;
        dx5::RerouteRoot(g, r.id, &from, &output);
        Port(dc, ToScreen({r.x, r.y}), TypeColor(OutType(g, from, output)), true, RerouteR(), PartPicked(r.id));
    }
    PaintRightDrag(dc, c);
    if (g_win.drag == Drag::Box && g_win.moved) {
        HPEN bp = CreatePen(PS_DOT, 1, RGB(170, 190, 230));
        HGDIOBJ op = SelectObject(dc, bp), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, std::min(g_win.start.x, g_win.now.x), std::min(g_win.start.y, g_win.now.y), std::max(g_win.start.x, g_win.now.x),
                  std::max(g_win.start.y, g_win.now.y));
        SelectObject(dc, op), SelectObject(dc, ob);
        DeleteObject(bp);
    }
    if (g_win.drag == Drag::MacroLink && g_win.moved && g_win.macroDragK >= 0) {
        // the macro being dragged, under the cursor
        const std::string chip = MacroTag(g_win.macroDragKind, g_win.macroDragK) + "  " +
                                 dx5::MacroLabel(g, g_win.macroDragKind, g_win.macroDragK);
        RECT cr = {g_win.now.x + 12, g_win.now.y - 10, g_win.now.x + 172, g_win.now.y + 10};
        FillRect(dc, cr, RGB(60, 80, 100));
        SelectObject(dc, g_win.font);
        cr.left += 6;
        Text(dc, chip, cr, kText, DT_LEFT);
    }
    SelectObject(dc, g_win.font);
    if (!g_win.frames.empty()) {
        // what is opened: ‹ Back, its name (Tab also goes back)
        const Frame& f = g_win.frames.back();
        RECT bar = {c.left, c.top, c.right, c.top + 24};
        FillRect(dc, bar, RGB(50, 50, 58));
        Text(dc, "\xE2\x80\xB9 Back", BackRect(), kText, DT_CENTER);  // ‹
        RECT nm = {BackRect().right + 8, c.top, c.right - 8, c.top + 24};
        Text(dc, (f.expr ? "Expression " : "Group ") + f.name + (f.readOnly ? "  (read only: right-click it, Copy for Myself)" : ""), nm,
             f.readOnly ? kWarn : kDim, DT_LEFT);
    } else if (!g.OutputNode()) {
        RECT m = {c.left + 10, c.bottom - 28, c.right - 10, c.bottom - 8};
        Text(dc, "No Output node: right-click to add one", m, kWarn, DT_LEFT);
    }

    // what the render found, over the bottom of the canvas (the Effect Controls show the first line only)
    if (!g_win.problems.empty()) {
        const int rows = std::min<int>(4, (int)g_win.problems.size());
        RECT pr = {c.left + 8, c.bottom - 10 - rows * 18, c.right - 8, c.bottom - 6};
        FillRect(dc, pr, RGB(56, 44, 36));
        for (int k = 0; k < rows; k++) {
            RECT lr = {pr.left + 8, pr.top + 2 + k * 18, pr.right - 8, pr.top + 2 + (k + 1) * 18};
            std::string t = "\xE2\x9A\xA0 " + g_win.problems[k];  // a warning sign
            if (k == rows - 1 && (int)g_win.problems.size() > rows) t += "   (+" + std::to_string(g_win.problems.size() - rows) + " more)";
            Text(dc, t, lr, kWarn, DT_LEFT);
        }
    }
    // the status line
    RECT st = {client.left + 8, client.bottom - kStatusH, client.right - kPanelW, client.bottom};
    FillRect(dc, {client.left, client.bottom - kStatusH, client.right - kPanelW, client.bottom}, kTabC);
    Text(dc, NodeStatus(), st, kWarn, DT_LEFT);
}

// the macros panel (right; every view)
void PaintPanel(HDC dc, const RECT& client)
{
    Session* s = g_win.s;
    if (!s) return;
    const dx5::Graph& g = s->graph;
    const RECT c = CanvasRect();
    RECT p = {c.right, kTabH, client.right, client.bottom};
    FillRect(dc, p, kPanelC);
    SelectObject(dc, g_win.bold);
    RECT h = {c.right + 10, kTabH + 6, client.right - 8, kTabH + 28};
    Text(dc, "Macros", h, kText, DT_LEFT);
    SelectObject(dc, g_win.font);
    g_win.macroRows.clear();
    // a macro with a node is listed even before it is wired (the user, 11/30: an added Macro was nowhere)
    constexpr MacroKind order[] = {MacroKind::Int, MacroKind::Float, MacroKind::Float3};
    std::vector<MacroRowInfo> unused;
    int nused = 0;
    for (MacroKind kind : order) {
        const uint32_t used = dx5::UsedMacrosK(g, kind) | dx5::MacroNodeBitsOf(g, kind);
        const size_t head = g_win.macroRows.size();
        for (int k = 0; k < dx5::MacroDefFor(kind).count; k++)
            if (used >> k & 1) {
                if (g_win.macroRows.size() == head) g_win.macroRows.push_back({kind, -1, true});
                g_win.macroRows.push_back({kind, k});
                ++nused;
            }
        for (int k : dx5::UnusedNamedMacros(g, kind)) unused.push_back({kind, k, false, true});
    }
    if (!unused.empty()) {
        g_win.macroRows.push_back({MacroKind::Float, -1, true, true});
        if (g_win.unusedOpen) g_win.macroRows.insert(g_win.macroRows.end(), unused.begin(), unused.end());
    }
    {
        const std::string ml = "used " + std::to_string(nused) + " unused " + std::to_string(unused.size());
        if (ml != g_win.macroLog) Log("editor: macros %s", ml.c_str()), g_win.macroLog = ml;
    }
    for (size_t row = 0; row < g_win.macroRows.size(); row++) {
        const MacroRowInfo& m = g_win.macroRows[row];
        RECT r = MacroRow((int)row);
        if (m.header) {
            r.left += 2;
            if (m.unused)
                Text(dc, std::string(g_win.unusedOpen ? "\xE2\x96\xBE" : "\xE2\x96\xB8") + "  unused (" +
                             std::to_string(unused.size()) + ")",
                     r, kDim, DT_LEFT);
            else
                Text(dc, std::array{"M  Macros", "I  Int Macros", "F3  Float3 Macros"}[static_cast<int>(m.kind)],
                     r, kDim, DT_LEFT);
            continue;
        }
        FillRect(dc, r, RGB(46, 46, 50));
        const bool triple = dx5::IsMacro3(m.kind);
        const int tagW = triple ? 46 : 34, valueW = triple ? 106 : 80;
        RECT a = {r.left + 6, r.top, r.left + tagW, r.bottom};
        Text(dc, MacroTag(m.kind, m.k), a, kDim, DT_LEFT);
        RECT b = {r.left + tagW, r.top, r.right - valueW, r.bottom};
        Text(dc, dx5::MacroLabel(g, m.kind, m.k), b, MacroColor(dx5::MacroColourCode(m.kind, m.k + 1)), DT_LEFT);
        const dx5::MacroSetting& ms = dx5::MacroSettings(g, m.kind)[m.k];
        RECT rr = {r.right - valueW, r.top, r.right - 6, r.bottom};
        // its value (the last render's), else its slider's range
        const std::string mv = MacroValueText(m.kind, m.k);
        if (!mv.empty()) Text(dc, mv, rr, kText, DT_RIGHT);
        else Text(dc, Num(ms.sliderMin, false) + ".." + Num(ms.sliderMax, false), rr, kDim, DT_RIGHT);
    }
    if (g_win.view == View::Rack) return;
    // the help below the list, wrapped to the panel and cut at its bottom (it was cut off at the side, v4 1.3)
    const int listBottom = g_win.macroRows.empty() ? kTabH + 34 : MacroRow((int)g_win.macroRows.size() - 1).bottom + 12;
    RECT help = {c.right + 10, std::max(listBottom, (int)client.bottom - 248), client.right - 10, client.bottom - 8};
    SetTextColor(dc, kDim);
    const wchar_t* hint =
        L"Alt+drag a node: detach and move it. Esc or right-click: cancel.\n"
        L"Right-click: add a node, a value's or a node's menu.\n"
        L"Click a value to type a number; drag it to change it. Formulas go in an Expression node (Ctrl+Enter applies).\n"
        L"Tab: open a group or an Expression (Tab / Esc: back). Shift+click, Ctrl+G: group.\n"
        L"Drag a wire onto empty canvas to find a matching node. Drag from a wired input to lift its wire.\n"
        L"Wheel: zoom.  Middle-drag: pan.  Home: fit.\n"
        L"Drag a macro onto a value to link it; double-click it to rename.\n"
        L"Ctrl+J: frame the selection. Ctrl+drag a reroute: wire it.\n"
        L"Delete: remove the selection. Ctrl+Z: undo.\n"
        L"Keys go on Macro / Int Macro in the Effect Controls.";
    DrawTextW(dc, hint, -1, &help, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
}

void Redraw() { InvalidateRect(g_win.wnd, nullptr, FALSE); }
void Refused(const std::string& why)
{
    Log("editor: refused: %s", why.c_str());
    g_win.status = why;
    Redraw();
}

// A change in the node view, written as one AE undo step. Inside something opened, the inside is written back into
// the graph it is in (a formula, a group's body), out to the effect's graph.
// `drag`, `live`: a drag's write (ed::Commit).
void Save(const char* what, uint64_t drag = 0, bool live = false)
{
    Session* s = g_win.s;
    if (!s) return;
    dx5::TidyViewParts(G());
    g_win.saves++;
    if (g_win.frames.empty()) return Commit(what, {}, drag, live);
    Frame& top = g_win.frames.back();
    if (top.readOnly) {
        top.graph = top.original;
        return Refused("A built-in group cannot be changed: right-click it, Copy for Myself");
    }
    for (int i = (int)g_win.frames.size() - 1; i >= 0; i--) {
        Frame& f = g_win.frames[i];
        dx5::Graph& parent = i ? g_win.frames[i - 1].graph : s->graph;
        const dx5::Graph parentBefore = parent;
        std::string why;
        bool ok = false;
        if (f.expr) {
            ok = dx5::CloseExpression(parent, f.node, f.graph, &why);
        } else if (f.setBlock) {
            if (dx5::Node* n = parent.Find(f.node); n && n->body) {
                n->body = std::make_shared<dx5::Graph>(f.graph);
                ok = true;
            }
        } else {
            ok = dx5::SetGroupBody(parent, f.name, f.graph, &why);
        }
        if (!ok) {
            parent = parentBefore;
            for (Frame& x : g_win.frames) x.graph = x.original;
            return Refused(why.empty() ? "cannot write this back" : why);
        }
    }
    for (Frame& x : g_win.frames) x.original = x.graph;
    Commit(what, {}, drag, live);
}

POINT CursorInEditor();

std::vector<uint32_t> PickedNodes()
{
    std::vector<uint32_t> nodes = g_win.multi;
    if (g_win.selected && std::find(nodes.begin(), nodes.end(), g_win.selected) == nodes.end()) nodes.push_back(g_win.selected);
    return nodes;
}

std::vector<uint32_t> PickedItems()
{
    auto ids = PickedNodes();
    ids.insert(ids.end(), g_win.parts.begin(), g_win.parts.end());
    return ids;
}

void ClearMove()
{
    g_win.moveItems.clear();
    g_win.moveFrom.clear();
    g_win.moveFrames.clear();
    g_win.detachNodes.clear();
    g_win.frameDelta = {};
    g_win.moveBefore = {};
    g_win.offsetUpstream = false;
    g_win.attachOnConfirm = true;
}

void SetMoveOrigins()
{
    g_win.moveFrom.clear();
    g_win.moveFrames.clear();
    g_win.frameDelta = {};
    const dx5::Graph& g = G();
    auto covered = [&](uint32_t frame) {
        while (const dx5::Frame* f = g.FindFrame(frame)) {
            if (std::find(g_win.moveItems.begin(), g_win.moveItems.end(), frame) != g_win.moveItems.end()) return true;
            frame = f->parent;
        }
        return false;
    };
    for (uint32_t id : g_win.moveItems) {
        if (const dx5::Frame* f = g.FindFrame(id)) {
            if (!covered(f->parent)) g_win.moveFrames.push_back(id);
        } else if (const dx5::Reroute* r = g.FindReroute(id)) {
            if (!covered(dx5::FrameOfReroute(g, id))) g_win.moveFrom.push_back({id, r->x, r->y});
        } else if (const dx5::Node* n = g.Find(id)) {
            if (!covered(dx5::FrameOfNode(g, n->key))) g_win.moveFrom.push_back({id, n->x, n->y});
        }
    }
}

bool PrepareMove(const std::vector<uint32_t>& nodes, const std::vector<uint32_t>& parts)
{
    ClearMove();
    g_win.moveItems = nodes;
    g_win.moveItems.insert(g_win.moveItems.end(), parts.begin(), parts.end());
    SetMoveOrigins();
    return !g_win.moveFrom.empty() || !g_win.moveFrames.empty();
}

bool StartGrab(const char* label, bool newlyAdded, dx5::Graph* beforeAdd = nullptr)
{
    if (!g_win.s || g_win.view != View::Nodes || g_win.drag != Drag::None) return false;
    if (!PrepareMove(PickedNodes(), g_win.parts)) return false;

    g_win.moveBefore = beforeAdd ? std::move(*beforeAdd) : G();
    g_win.grabRemoveOnCancel = beforeAdd != nullptr;
    g_win.start = g_win.now = CursorInEditor();
    g_win.moved = false;
    g_win.grabLabel = label;
    g_win.grabNewlyAdded = newlyAdded;
    g_win.drag = Drag::Grab;
    SetCapture(g_win.wnd);
    Redraw();
    return true;
}

void MoveFromStart(POINT p)
{
    const double dx = (p.x - g_win.start.x) / g_win.zoom;
    const double dy = (p.y - g_win.start.y) / g_win.zoom;
    dx5::Graph& g = G();
    for (uint32_t id : g_win.moveFrames)
        dx5::MoveFrame(g, id, dx - g_win.frameDelta.x, dy - g_win.frameDelta.y);
    g_win.frameDelta = {dx, dy};
    for (const MoveOrigin& m : g_win.moveFrom) {
        if (g.FindReroute(m.id)) dx5::MoveReroute(g, m.id, m.x + dx, m.y + dy);
        else dx5::MoveNode(g, m.id, m.x + dx, m.y + dy);
    }
}

void InsertMovedNode(bool newlyAdded)
{
    if (Held(VK_MENU)) return;
    const uint32_t node = MovingInsertNode(newlyAdded);
    if (!node) return;
    dx5::Graph& g = G();
    dx5::WireRef wire;
    if (FindInsertWire(g, VisibleLegs(g, Layout()), node, &wire) &&
        dx5::InsertOnWire(g, node, wire, nullptr))
        dx5::AutoOffset(g, node, g_win.offsetUpstream, {FrameLay().nodeBox, kInsertMargin});
}

void FinishMove(POINT p, bool newlyAdded)
{
    MoveFromStart(p);
    if (const uint32_t frame = FrameUnderMove(p))
        dx5::AttachToFrame(G(), g_win.moveItems, frame);
    InsertMovedNode(newlyAdded);
}

void ToggleFrameAttachment()
{
    g_win.attachOnConfirm = !g_win.attachOnConfirm;
    if (!g_win.attachOnConfirm) {
        // Members carried by a moving Frame stay with it.
        auto roots = g_win.moveFrames;
        for (const MoveOrigin& item : g_win.moveFrom) roots.push_back(item.id);
        if (dx5::DetachFromFrames(G(), roots)) {
            g_win.start = g_win.now;
            SetMoveOrigins();
        }
    }
    Redraw();
}

void EndGrab(bool cancel, POINT p = {})
{
    if (cancel) {
        G() = std::move(g_win.moveBefore);
        if (g_win.grabRemoveOnCancel) {
            g_win.selected = 0;
            g_win.parts.clear();
        }
    } else {
        FinishMove(p, g_win.grabNewlyAdded);
    }
    g_win.drag = Drag::None;
    ClearMove();
    if (GetCapture() == g_win.wnd) ReleaseCapture();
    if (!cancel || (g_win.grabNewlyAdded && !g_win.grabRemoveOnCancel)) Save(g_win.grabLabel.c_str());
    Redraw();
}

bool IsDetachMove()
{
    return g_win.drag == Drag::Move && !g_win.detachNodes.empty();
}

void CancelDragMove()
{
    if (g_win.s && g_win.moved) G() = std::move(g_win.moveBefore);
    g_win.drag = Drag::None;
    ClearMove();
    if (GetCapture() == g_win.wnd) ReleaseCapture();
    Redraw();
}

void FitAll();

// Tab: opens an Expression node or a group (a built-in one is only shown)
void OpenNode(uint32_t id)
{
    const dx5::Node* n = G().Find(id);
    if (!n || !Openable(*n)) return;
    Frame f;
    f.node = id, f.key = n->key;
    f.panX = g_win.panX, f.panY = g_win.panY, f.zoom = g_win.zoom;
    if (n->type == "expr") {
        if (!dx5::OpenExpression(G(), id, &f.graph)) return Refused("this formula cannot be opened");
        f.expr = true, f.name = n->key;
    } else if (n->body) {
        f.graph = *n->body, f.setBlock = true, f.name = "Set Block";
    } else if (const dx5::UserGroup* u = dx5::FindUserGroup(G(), n->type)) {
        if (!u->body) return;
        f.graph = *u->body, f.name = n->type;
    } else {
        const std::string* src = dx5::GroupSource(n->type);
        std::string nm;
        std::vector<dx5::Diag> errs;
        if (!src || !dx5::GroupToGraph(*src, &f.graph, &nm, &errs)) return Refused("this group cannot be opened");
        f.readOnly = true, f.name = n->type;
    }
    f.original = f.graph;
    if (g_win.edit) SetFocus(g_win.wnd);
    g_win.frames.push_back(f);
    g_win.selected = 0, g_win.multi.clear(), g_win.parts.clear();
    Log("editor: open %s%s", f.key.c_str(), f.readOnly ? " (read only)" : "");
    FitAll();
    Redraw();
}

void Back()
{
    if (g_win.frames.empty()) return;
    if (g_win.edit) SetFocus(g_win.wnd);
    const Frame f = g_win.frames.back();
    g_win.frames.pop_back();
    g_win.panX = f.panX, g_win.panY = f.panY, g_win.zoom = f.zoom;
    g_win.selected = G().Find(f.node) ? f.node : 0, g_win.multi.clear(), g_win.parts.clear();
    if (g_win.frames.empty()) Log("editor: back to the graph");
    else Log("editor: back to %s", g_win.frames.back().key.c_str());
    Redraw();
}

// ---- the code view (design v5 8.4) ----
std::wstring ToEdit(const std::string& s)
{
    std::string t;
    for (char c : s) {
        if (c == '\n') t += '\r';
        t += c;
    }
    return W(t);
}

void CodeMessage(const std::string& m, bool error)
{
    g_win.codeError = error;
    if (g_win.codeMsg) SetWindowTextW(g_win.codeMsg, W(m).c_str());
}

void LayoutCode()
{
    if (!g_win.code) return;
    const RECT c = CanvasRect();
    const int barY = c.bottom - 30;
    MoveWindow(g_win.code, c.left + 4, c.top + 4, c.right - c.left - 8, barY - c.top - 8, TRUE);
    MoveWindow(g_win.apply, c.left + 4, barY, 150, 24, TRUE);
    MoveWindow(g_win.codeMsg, c.left + 162, barY + 4, c.right - c.left - 170, 20, TRUE);
}

void FillCode()
{
    if (!g_win.code || !g_win.s) return;
    SetWindowTextW(g_win.code, ToEdit(dx5::GraphToCode(g_win.s->graph)).c_str());
    SendMessageW(g_win.code, EM_SETMODIFY, FALSE, 0);
}

void SelectLine(int line)
{
    const LRESULT a = SendMessageW(g_win.code, EM_LINEINDEX, (WPARAM)std::max(0, line - 1), 0);
    if (a < 0) return;
    const LRESULT len = SendMessageW(g_win.code, EM_LINELENGTH, (WPARAM)a, 0);
    SendMessageW(g_win.code, EM_SETSEL, (WPARAM)a, (LPARAM)(a + len));
    SendMessageW(g_win.code, EM_SCROLLCARET, 0, 0);
    SetFocus(g_win.code);
}

void ApplyCodeNow()
{
    Session* s = g_win.s;
    if (!s || !g_win.code) return;
    const int n = GetWindowTextLengthW(g_win.code);
    std::wstring w((size_t)n + 1, L'\0');
    GetWindowTextW(g_win.code, &w[0], n + 1);
    w.resize((size_t)n);
    std::string code;
    for (char c : U8(w))
        if (c != '\r') code += c;
    std::vector<dx5::Diag> errs, notes;
    if (!dx5::ApplyCode(s->graph, code, &errs, &notes)) {
        const dx5::Diag d = errs.empty() ? dx5::Diag{} : errs[0];
        char b[64];
        snprintf(b, sizeof(b), "line %d col %d: ", d.pos.line, d.pos.col);
        const std::string m = std::string(b) + (errs.empty() ? "cannot read the code" : d.msg);
        Log("editor: code refused: %s", m.c_str());
        CodeMessage(m, true);
        SelectLine(d.pos.line);
        return;
    }
    Commit("apply code");
    std::string m = "Applied.";
    if (!notes.empty()) m = notes[0].msg;
    CodeMessage(m, false);
    FillCode();
}

LRESULT CALLBACK CodeProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_KEYDOWN && w == VK_RETURN && Held(VK_CONTROL)) {
        ApplyCodeNow();
        return 0;
    }
    if (m == WM_CHAR && w == '\n') return 0;  // Ctrl+Enter's character
    if (m == WM_CHAR && w == '\t') {
        SendMessageW(h, EM_REPLACESEL, TRUE, (LPARAM)L"    ");
        return 0;
    }
    if (m == WM_KEYDOWN && w == 'A' && Held(VK_CONTROL)) {
        SendMessageW(h, EM_SETSEL, 0, -1);
        return 0;
    }
    if (m == WM_KEYDOWN && w == 'R' && Held(VK_CONTROL)) {  // take the graph as it is now
        FillCode();
        CodeMessage("", false);
        return 0;
    }
    if (m == WM_CHAR && (w == 1 || w == 18)) return 0;  // Ctrl+A / Ctrl+R: no beep
    return CallWindowProcW(g_win.codeProc, h, m, w, l);
}

void SetView(View v)
{
    if (g_win.edit) SetFocus(g_win.wnd);  // ends a value's edit box
    g_win.view = v;
    if (g_win.drag == Drag::RackUnit) {
        g_win.drag = Drag::None;
        ReleaseCapture();
    }
    if (v != View::Nodes) {
        // the Code and Rack views show the effect's graph: what was opened is closed (its changes are written)
        while (!g_win.frames.empty()) Back();
    }
    if (v == View::Code) {
        if (!g_win.code) {
            g_win.code = CreateWindowExW(0, L"EDIT", L"",
                                         WS_CHILD | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL |
                                             ES_WANTRETURN | ES_NOHIDESEL,
                                         0, 0, 10, 10, g_win.wnd, nullptr, nullptr, nullptr);
            g_win.apply = CreateWindowExW(0, L"BUTTON", L"Apply (Ctrl+Enter)", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, g_win.wnd,
                                          (HMENU)(INT_PTR)kApplyId, nullptr, nullptr);
            g_win.codeMsg = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFTNOWORDWRAP, 0, 0, 10, 10, g_win.wnd, nullptr, nullptr, nullptr);
            SendMessageW(g_win.code, WM_SETFONT, (WPARAM)g_win.mono, TRUE);
            SendMessageW(g_win.code, EM_SETLIMITTEXT, 0, 0);
            SendMessageW(g_win.apply, WM_SETFONT, (WPARAM)g_win.font, TRUE);
            SendMessageW(g_win.codeMsg, WM_SETFONT, (WPARAM)g_win.font, TRUE);
            g_win.codeProc = (WNDPROC)SetWindowLongPtrW(g_win.code, GWLP_WNDPROC, (LONG_PTR)CodeProc);
        }
        LayoutCode();
        FillCode();
        CodeMessage("", false);
        for (HWND c : {g_win.code, g_win.apply, g_win.codeMsg}) ShowWindow(c, SW_SHOW);
        SetFocus(g_win.code);
    } else {
        for (HWND c : {g_win.code, g_win.apply, g_win.codeMsg})
            if (c) ShowWindow(c, SW_HIDE);
        SetFocus(g_win.wnd);
    }
    Redraw();
}

// ---- the edit box ----
void EndEdit(bool commit);

LRESULT CALLBACK EditProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    // a formula's box takes several lines: Enter is a new line, Ctrl+Enter applies (design v5 8.3)
    const bool lineBreak = g_win.editMultiline && w == VK_RETURN && !Held(VK_CONTROL);
    if (m == WM_KEYDOWN && (w == VK_RETURN || w == VK_ESCAPE) && !lineBreak) {
        g_win.enterPressed = w == VK_RETURN;
        EndEdit(w == VK_RETURN);
        return 0;
    }
    if (m == WM_CHAR && (w == VK_ESCAPE || w == '\n' || (w == VK_RETURN && !lineBreak))) return 0;  // no beep
    if (m == WM_KILLFOCUS) {
        LRESULT r = CallWindowProcW(g_win.editProc, h, m, w, l);
        EndEdit(true);
        return r;
    }
    return CallWindowProcW(g_win.editProc, h, m, w, l);
}

void BeginEdit(const RECT& r, const std::string& text, HFONT font = nullptr, bool multiline = false)
{
    if (g_win.edit) EndEdit(false);
    g_win.enterPressed = false;
    g_win.editMultiline = multiline;
    std::string shown;
    for (char c : text) {
        if (c == '\n' && multiline) shown += '\r';
        shown += c;
    }
    const DWORD style = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | (multiline ? ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL : 0);
    g_win.edit = CreateWindowExW(0, L"EDIT", W(shown).c_str(), style, r.left, r.top, r.right - r.left, r.bottom - r.top, g_win.wnd,
                                 nullptr, nullptr, nullptr);
    SendMessageW(g_win.edit, WM_SETFONT, (WPARAM)(font ? font : g_win.font), TRUE);
    g_win.editProc = (WNDPROC)SetWindowLongPtrW(g_win.edit, GWLP_WNDPROC, (LONG_PTR)EditProc);
    SendMessageW(g_win.edit, EM_SETSEL, 0, -1);
    SetFocus(g_win.edit);
}
void BeginValueEditAt(const dx5::Node& n, int input, const RECT& r, HFONT font, int axis = -1);
void BeginValueEdit(const dx5::Node& n, int input, int axis = -1)
{
    ZoomFonts();
    BeginValueEditAt(n, input, ValueRect(n, input, axis), g_win.zFont, axis);
}
// a value's edit box at r (the node view's value, a rack row's input)
void BeginValueEditAt(const dx5::Node& n, int input, const RECT& r, HFONT font, int axis)
{
    g_win.editNode = n.id, g_win.editInput = input, g_win.editMacro = -1, g_win.editExprText = false, g_win.editSearch = false;
    g_win.editAxis = axis;
    dx5::InputSlot s = n.inputs[input];
    if (axis >= 0) {  // a vector's row: its number, or what feeds it
        s.link = s.part[axis];
        s.value = dx5::Value::F(Component(n.inputs[input], axis));
    }
    std::string text = axis >= 0 && !s.link.from ? ComponentText(n.inputs[input], axis) : ConstText(n, s);
    if (s.link.from) {
        const dx5::Node* f = G().Find(s.link.from);
        text = f && f->type == "expr" ? dx5::ExprText(G(), f->id, 0) : LinkText(G(), s);
        MacroKind kind;
        if (f && IsMacroNode(*f, &kind)) text = dx5::MacroCodeName(kind, f->setting - 1);
    }
    BeginEdit(r, text, font);
}


void RackEditDone(RackEdit e, const std::string& text);

void EndEdit(bool commit)
{
    HWND e = g_win.edit;
    if (!e) return;
    const uint32_t frame = g_win.editFrame;
    g_win.editFrame = 0;
    const RackEdit rackEdit = g_win.rackEdit;  // a rack field's box (it is cleared whatever happens)
    g_win.rackEdit = RackEdit::None;
    g_win.edit = nullptr;  // first: DestroyWindow sends WM_KILLFOCUS again
    const int len = GetWindowTextLengthW(e);
    std::wstring buf((size_t)len + 1, L'\0');
    GetWindowTextW(e, &buf[0], len + 1);
    buf.resize((size_t)len);
    DestroyWindow(e);
    SetFocus(g_win.wnd);
    Session* s = g_win.s;
    if (!commit || !s) return Redraw();
    std::string text;
    for (char c : U8(buf))
        if (c != '\r') text += c;
    if (rackEdit != RackEdit::None) return RackEditDone(rackEdit, text);
    if (frame) {
        const dx5::Frame* f = G().FindFrame(frame);
        if (f && f->name != text && dx5::RenameFrame(G(), frame, text)) Save("rename frame");
    } else if (g_win.editMacro >= 0) {
        if (dx5::RenameMacroK(s->graph, g_win.editMacroKind, g_win.editMacro, text)) Commit("rename macro");
    } else if (g_win.editExprText) {
        // the formula applies when it is committed: its inputs and outputs follow it, wires kept by name (8.3)
        dx5::Node* n = G().Find(g_win.editNode);
        if (!n) return Redraw();
        const dx5::Graph before = G();
        std::string why;
        if (!dx5::SetFormula(G(), n->id, text, &why)) return Refused("formula: " + why);
        n = G().Find(g_win.editNode);
        const int ins = (int)n->inputs.size(), outs = (int)dx5::OutputsOf(G(), *n).size();
        if (dx5::Serialize(G()) != dx5::Serialize(before)) {
            Log("editor: formula ok %d in %d out", ins, outs);
            g_win.status.clear();
            Save("formula");
        }
    } else {
        dx5::Node* n = G().Find(g_win.editNode);
        if (n && g_win.editInput >= 0 && g_win.editInput < (int)n->inputs.size()) {
            const std::string key = SlotName(*n, g_win.editInput, g_win.editAxis);
            const dx5::Graph before = G();
            std::string why;
            MacroKind kind;
            int k = -1;
            std::string tag = text;
            std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            const bool macro = dx5::MacroName(tag, &kind, &k);
            Log("editor: %s.%s = '%s'", n->key.c_str(), key.c_str(), text.c_str());
            // the rack's fields also take a formula of macros ("Spread / 100": an Expression, Rack design 2.6)
            const bool ok = macro                      ? dx5::LinkMacroK(G(), n->id, key, kind, k)
                            : g_win.view == View::Rack ? dx5::RackSetValueText(G(), n->id, key, text, &why)
                                                       : dx5::SetConstText(G(), n->id, key, text, &why);
            if (ok) {
                g_win.status.clear();
                Save("set value");
            } else {
                G() = before;
                Refused(why.empty() ? "cannot set " + key : why);
            }
        }
    }
    Redraw();
}

// ---- menus: the editor's own (dark; the user, 11/29 and 11/30) ----
// A menu is a stack of levels, each its own popup window: an item with `sub` opens its items to the side a moment
// after the cursor rests on it (or at once on a click, or with the Right key). A menu of columns (a header starts a
// column: the math operators, as Blender's) shows them side by side. Typing searches every item of every level, in
// one list. The first level holds the mouse: every mouse message comes to it and is placed by its screen point, so
// a point outside every level highlights nothing (it did by its height alone: the user, 11/30).
struct MenuItem {
    std::string text;
    int id = 0;
    bool enabled = true, checked = false, header = false;
    std::string hint;               // dim, at the right (a category, a key)
    std::string alias;              // more words the search finds it by (an operator's code name)
    std::vector<MenuItem> sub;      // its submenu
};

struct MenuLevel {
    std::vector<MenuItem> items;
    std::vector<int> shown;         // indices of items in view (all, or those matching the search)
    std::vector<RECT> rects;        // per shown index, in the level's client coordinates (empty: scrolled out)
    int hot = -1, top = 0;          // index into shown; first row in view (one column)
    int from = -1;                  // the item of the level before that opened it
    bool columns = false, search = false;
    int w = 0, h = 0;
    HWND wnd = nullptr;
};

struct MenuState {
    std::vector<MenuLevel> levels;
    std::vector<MenuItem> root;
    bool searchable = false, columns = false;
    bool fromAddShortcut = false;
    std::string filter;
    int result = 0;
    bool done = false;
    int pendLevel = -1, pendItem = -1;  // what the hover timer does: close the levels past pendLevel, open pendItem's
    POINT at{};                         // where it opened (screen)
};
MenuState* g_menu = nullptr;
constexpr int kMenuRow = 22, kMenuW = 200, kMenuRows = 20;
constexpr UINT_PTR kSubTimer = 7;
constexpr UINT kSubDelay = 250;  // ms the cursor rests on an item before its submenu opens

std::string Lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool Pickable(const MenuItem& it) { return it.enabled && !it.header; }

int TextWidth(const std::string& s, HFONT f)
{
    HDC dc = GetDC(g_win.wnd);
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz{};
    const std::wstring w = W(s);
    GetTextExtentPoint32W(dc, w.c_str(), (int)w.size(), &sz);
    SelectObject(dc, old);
    ReleaseDC(g_win.wnd, dc);
    return (int)sz.cx;
}

// every item that does something, from every level; its hint says where it is (its category)
void Flatten(const std::vector<MenuItem>& items, const std::string& path, std::vector<MenuItem>* out)
{
    std::string head = path;
    for (const MenuItem& it : items) {
        if (it.header) {
            head = it.text;
            continue;
        }
        if (!it.sub.empty()) {
            Flatten(it.sub, it.text, out);
            continue;
        }
        MenuItem x = it;
        if (x.hint.empty()) x.hint = head;
        out->push_back(x);
    }
}

int MenuHead(const MenuLevel& L) { return L.search ? kMenuRow : 0; }

// where each shown item is, and the level's size
void LayoutLevel(MenuLevel& L)
{
    L.rects.assign(L.shown.size(), RECT{0, 0, 0, 0});
    const int head = MenuHead(L);
    int textW = 0, hintW = 0;
    for (int k : L.shown) {
        textW = std::max(textW, TextWidth(L.items[k].text, L.items[k].header ? g_win.bold : g_win.font));
        if (!L.items[k].hint.empty()) hintW = std::max(hintW, TextWidth(L.items[k].hint, g_win.font));
    }
    if (L.columns) {
        // a header starts a column; the columns side by side, each as wide as its widest item
        std::vector<std::pair<int, int>> cols;  // [first, end) in shown
        for (int i = 0; i < (int)L.shown.size(); i++)
            if (cols.empty() || L.items[L.shown[i]].header) cols.push_back({i, i + 1});
            else cols.back().second = i + 1;
        int x = 0, rows = 0;
        for (const auto& c : cols) {
            int cw = 0;
            for (int i = c.first; i < c.second; i++)
                cw = std::max(cw, TextWidth(L.items[L.shown[i]].text, L.items[L.shown[i]].header ? g_win.bold : g_win.font));
            cw += 24 + 16;
            for (int i = c.first; i < c.second; i++) L.rects[i] = {x, head + (i - c.first) * kMenuRow, x + cw, head + (i - c.first + 1) * kMenuRow};
            x += cw;
            rows = std::max(rows, c.second - c.first);
        }
        L.w = std::max(x, kMenuW), L.h = head + rows * kMenuRow + 2;
        return;
    }
    L.w = std::clamp(textW + 24 + (hintW ? hintW + 16 : 0) + 24, kMenuW, 560);
    const int rows = std::min(kMenuRows, (int)L.shown.size());
    for (int i = L.top; i < (int)L.shown.size() && i < L.top + rows; i++)
        L.rects[i] = {0, head + (i - L.top) * kMenuRow, L.w, head + (i - L.top + 1) * kMenuRow};
    L.h = head + std::max(rows, L.search ? 0 : 1) * kMenuRow + 2;
}

void MenuInvalidate(MenuLevel& L)
{
    if (L.wnd) InvalidateRect(L.wnd, nullptr, FALSE);
}

// the level's window placed with its top left at `p` (screen), kept on the monitor
void PlaceLevel(MenuLevel& L, POINT p, int altRight = INT_MIN)
{
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    if (p.x + L.w > mi.rcWork.right) p.x = altRight != INT_MIN ? altRight - L.w : mi.rcWork.right - L.w;
    p.y = std::min<long>(p.y, mi.rcWork.bottom - L.h);
    p.x = std::max<long>(p.x, mi.rcWork.left), p.y = std::max<long>(p.y, mi.rcWork.top);
    SetWindowPos(L.wnd, HWND_TOPMOST, p.x, p.y, L.w, L.h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void CloseLevelsAbove(MenuState& m, int level)
{
    while ((int)m.levels.size() > level + 1) {
        if (m.levels.back().wnd) DestroyWindow(m.levels.back().wnd);
        m.levels.pop_back();
    }
}

// the first level: the items as given, or the search's matches (one column)
void MenuFilterRoot(MenuState& m)
{
    CloseLevelsAbove(m, 0);
    MenuLevel& L = m.levels[0];
    L.shown.clear(), L.hot = -1, L.top = 0;
    if (m.filter.empty()) {
        L.items = m.root, L.columns = m.columns;
        for (int i = 0; i < (int)L.items.size(); i++) L.shown.push_back(i);
    } else {
        L.items.clear(), L.columns = false;
        Flatten(m.root, "", &L.items);
        const std::string q = Lower(m.filter);
        for (int i = 0; i < (int)L.items.size(); i++) {
            const MenuItem& it = L.items[i];
            if ((Lower(it.text) + " " + Lower(it.hint) + " " + Lower(it.alias)).find(q) == std::string::npos) continue;
            if (L.hot < 0 && Pickable(it)) L.hot = (int)L.shown.size();  // Enter takes the first match
            L.shown.push_back(i);
        }
    }
    LayoutLevel(L);
    if (L.wnd) {
        RECT wr;
        GetWindowRect(L.wnd, &wr);
        PlaceLevel(L, {wr.left, wr.top});
        MenuInvalidate(L);
    }
}

LRESULT CALLBACK MenuProc(HWND h, UINT msg, WPARAM w, LPARAM l);

HWND MakeLevelWindow()
{
    static bool registered = false;
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(g_win.wnd, GWLP_HINSTANCE);
    if (!registered) {
        WNDCLASSW wc{};
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = MenuProc;
        wc.hInstance = inst;
        wc.lpszClassName = L"DupliX2Menu";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        registered = RegisterClassW(&wc) != 0;
    }
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"DupliX2Menu", L"", WS_POPUP, 0, 0, 10, 10, g_win.wnd,
                           nullptr, inst, nullptr);
}

// opens the submenu of item k (shown index) of `level`, to its right
void OpenSub(MenuState& m, int level, int k)
{
    if (level < 0 || level >= (int)m.levels.size()) return;
    MenuLevel& P = m.levels[level];
    if (k < 0 || k >= (int)P.shown.size() || P.items[P.shown[k]].sub.empty() || P.rects[k].bottom == 0) return;
    if ((int)m.levels.size() > level + 1 && m.levels[level + 1].from == k) return;  // already open
    CloseLevelsAbove(m, level);
    MenuLevel L;
    L.items = m.levels[level].items[m.levels[level].shown[k]].sub;
    L.columns = false;
    for (int i = 0; i < (int)L.items.size(); i++) L.shown.push_back(i);
    L.from = k;
    LayoutLevel(L);
    L.wnd = MakeLevelWindow();
    if (!L.wnd) return;
    const RECT r = m.levels[level].rects[k];
    POINT p = {r.right, r.top - 1}, left = {r.left, r.top};
    ClientToScreen(m.levels[level].wnd, &p);
    ClientToScreen(m.levels[level].wnd, &left);
    m.levels.push_back(L);
    m.levels[level].hot = k;
    PlaceLevel(m.levels.back(), p, left.x);
    MenuInvalidate(m.levels[level]);
}

// the level (and its shown item, or -1) under a screen point; false when it is outside every level
bool MenuAt(const MenuState& m, POINT screen, int* level, int* k)
{
    for (int i = (int)m.levels.size() - 1; i >= 0; i--) {
        const MenuLevel& L = m.levels[i];
        RECT wr;
        if (!L.wnd || !GetWindowRect(L.wnd, &wr) || !In(wr, screen)) continue;
        POINT c = screen;
        ScreenToClient(L.wnd, &c);
        *level = i, *k = -1;
        for (int j = 0; j < (int)L.shown.size(); j++)
            if (L.rects[j].bottom > L.rects[j].top && In(L.rects[j], c)) *k = j;
        return true;
    }
    return false;
}

void MenuSchedule(MenuState& m, int level, int k)
{
    if (m.pendLevel == level && m.pendItem == k) return;
    m.pendLevel = level, m.pendItem = k;
    SetTimer(m.levels[0].wnd, kSubTimer, kSubDelay, nullptr);
}

void MenuHover(MenuState& m, POINT screen)
{
    int level = -1, k = -1;
    if (!MenuAt(m, screen, &level, &k)) {
        // outside every level: nothing is highlighted, the open submenus stay (the cursor may be on its way to one)
        MenuLevel& D = m.levels.back();
        if (D.hot != -1) D.hot = -1, MenuInvalidate(D);
        return;
    }
    MenuLevel& L = m.levels[level];
    const int hot = k >= 0 && Pickable(L.items[L.shown[k]]) ? k : -1;
    if (hot != L.hot) L.hot = hot, MenuInvalidate(L);
    // the levels before keep their opener highlighted
    for (int i = level; i > 0; i--)
        if (m.levels[i - 1].hot != m.levels[i].from) m.levels[i - 1].hot = m.levels[i].from, MenuInvalidate(m.levels[i - 1]);
    const bool openHere = (int)m.levels.size() > level + 1;
    if (hot >= 0 && !L.items[L.shown[hot]].sub.empty()) {
        if (!(openHere && m.levels[level + 1].from == hot)) MenuSchedule(m, level, hot);
        else m.pendLevel = m.pendItem = -1;
    } else if (openHere && hot >= 0) {
        MenuSchedule(m, level, -1);  // another item: the open submenu closes after a moment
    }
}

void MenuTimer(MenuState& m)
{
    KillTimer(m.levels[0].wnd, kSubTimer);
    const int level = m.pendLevel, k = m.pendItem;
    m.pendLevel = m.pendItem = -1;
    if (level < 0 || level >= (int)m.levels.size()) return;
    if (m.levels[level].hot != k && k >= 0) return;  // the cursor moved on
    CloseLevelsAbove(m, level);
    if (k >= 0) OpenSub(m, level, k);
}

void MenuMove(MenuLevel& L, int dir)
{
    const int n = (int)L.shown.size();
    for (int step = 0, k = L.hot; step < n; step++) {
        k = k < 0 ? (dir > 0 ? 0 : n - 1) : (k + dir + n) % n;
        if (Pickable(L.items[L.shown[k]])) {
            L.hot = k;
            if (!L.columns) {
                if (k < L.top) L.top = k;
                if (k >= L.top + kMenuRows) L.top = k - kMenuRows + 1;
                LayoutLevel(L);
            }
            MenuInvalidate(L);
            return;
        }
    }
}

// a click or Enter on item k of `level`: a submenu opens, an item is chosen
void MenuPick(MenuState& m, int level, int k)
{
    if (level < 0 || level >= (int)m.levels.size()) return;
    MenuLevel& L = m.levels[level];
    if (k < 0 || k >= (int)L.shown.size() || !Pickable(L.items[L.shown[k]])) return;
    if (!L.items[L.shown[k]].sub.empty()) {
        OpenSub(m, level, k);
        return;
    }
    m.result = L.items[L.shown[k]].id;
    m.done = true;
}

void PaintLevel(HDC dc, const MenuState& m, const MenuLevel& L)
{
    RECT r = {0, 0, L.w, L.h};
    FillRect(dc, r, RGB(40, 40, 44));
    {
        HBRUSH b = CreateSolidBrush(RGB(78, 78, 86));
        FrameRect(dc, &r, b);
        DeleteObject(b);
    }
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_win.font);
    if (L.search) {
        RECT s = {6, 2, L.w - 6, kMenuRow - 2};
        FillRect(dc, s, RGB(30, 30, 33));
        s.left += 6;
        Text(dc, m.filter.empty() ? "Type to search" : m.filter + "_", s, m.filter.empty() ? kDim : kText, DT_LEFT);
    }
    for (int k = 0; k < (int)L.shown.size(); k++) {
        const RECT ir = L.rects[k];
        if (ir.bottom <= ir.top) continue;
        const MenuItem& it = L.items[L.shown[k]];
        if (k == L.hot) FillRect(dc, {ir.left + 1, ir.top, ir.right - 1, ir.bottom}, RGB(62, 86, 128));
        if (it.header) {
            SelectObject(dc, g_win.bold);
            Text(dc, it.text, {ir.left + 8, ir.top, ir.right - 8, ir.bottom}, kDim, DT_LEFT);
            SelectObject(dc, g_win.font);
            continue;
        }
        const int hintW = it.hint.empty() ? 0 : TextWidth(it.hint, g_win.font) + 12;
        if (it.checked) Text(dc, "\xE2\x9C\x93", {ir.left + 6, ir.top, ir.left + 22, ir.bottom}, kText, DT_LEFT);  // ✓
        Text(dc, it.text, {ir.left + 24, ir.top, ir.right - 22 - hintW, ir.bottom}, it.enabled ? kText : RGB(110, 110, 110), DT_LEFT);
        if (hintW) Text(dc, it.hint, {ir.right - 22 - hintW, ir.top, ir.right - 22, ir.bottom}, kDim, DT_RIGHT);
        if (!it.sub.empty()) Text(dc, "\xE2\x96\xB8", {ir.right - 18, ir.top, ir.right - 6, ir.bottom}, kDim, DT_RIGHT);  // ▸
    }
    if (!L.columns && (int)L.shown.size() > kMenuRows) {
        // where the view is in a longer list
        const int total = (int)L.shown.size(), hh = L.h - MenuHead(L);
        const int y0 = MenuHead(L) + hh * L.top / total, y1 = MenuHead(L) + hh * (L.top + kMenuRows) / total;
        FillRect(dc, {L.w - 4, y0, L.w - 1, y1}, RGB(90, 90, 96));
    }
}

LRESULT CALLBACK MenuProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    MenuState* m = g_menu;
    if (!m || m->levels.empty()) return DefWindowProcW(h, msg, w, l);
    // the mouse comes to the first level (it holds the mouse): placed by its screen point
    auto screen = [&]() {
        POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ClientToScreen(h, &p);
        return p;
    };
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        for (const MenuLevel& L : m->levels)
            if (L.wnd == h) PaintLevel(dc, *m, L);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE: MenuHover(*m, screen()); return 0;
    case WM_TIMER:
        if (w == kSubTimer) MenuTimer(*m);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN: {
        int level = -1, k = -1;
        if (!MenuAt(*m, screen(), &level, &k)) m->done = true;  // a press outside every level closes the menu
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        int level = -1, k = -1;
        if (MenuAt(*m, screen(), &level, &k)) MenuPick(*m, level, k);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};  // screen already
        int level = -1, k = -1;
        MenuLevel& L = MenuAt(*m, p, &level, &k) ? m->levels[level] : m->levels.back();
        if (L.columns) return 0;
        const int maxTop = std::max(0, (int)L.shown.size() - kMenuRows);
        L.top = std::clamp(L.top - GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * 3, 0, maxTop);
        LayoutLevel(L);
        MenuInvalidate(L);
        return 0;
    }
    case WM_KEYDOWN: {
        MenuLevel& D = m->levels.back();
        const int d = (int)m->levels.size() - 1;
        if (w == 'A' && !(l & (1L << 30))) m->fromAddShortcut = false;  // a new press can search for A
        if (w == VK_ESCAPE) {
            if (d > 0) CloseLevelsAbove(*m, d - 1);
            else m->done = true;
        } else if (w == VK_RETURN) {
            MenuPick(*m, d, D.hot);
            if ((int)m->levels.size() > d + 1) MenuMove(m->levels.back(), 1);
        } else if (w == VK_RIGHT) {
            if (D.hot >= 0 && !D.items[D.shown[D.hot]].sub.empty()) {
                OpenSub(*m, d, D.hot);
                if ((int)m->levels.size() > d + 1) MenuMove(m->levels.back(), 1);
            }
        } else if (w == VK_LEFT) {
            if (d > 0) CloseLevelsAbove(*m, d - 1);
        } else if (w == VK_DOWN) {
            MenuMove(D, 1);
        } else if (w == VK_UP) {
            MenuMove(D, -1);
        } else if (w == VK_BACK && m->searchable && !m->filter.empty()) {
            m->filter.pop_back();
            MenuFilterRoot(*m);
        }
        return 0;
    }
    case WM_CHAR:
        // not while Ctrl is held (the A of the Ctrl+A that opened the menu)
        if (m->searchable && w >= 32 && w < 127 && !Held(VK_CONTROL)) {
            // TranslateMessage can deliver the opening shortcut's character to the active menu.
            if (m->fromAddShortcut && (w == 'A' || w == 'a')) return 0;
            m->fromAddShortcut = false;
            m->filter += (char)w;
            MenuFilterRoot(*m);
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (h == m->levels[0].wnd && (HWND)l != h) m->done = true;  // another window took the mouse
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

// Shows the menu at `client` (the editor's client point) and waits for a choice: its id, or 0 when it was closed.
// `columns`: its headers start columns (Blender's operator menus).
int PickMenu(POINT client, std::vector<MenuItem> items, bool searchable, bool columns = false, bool fromAddShortcut = false)
{
    if (items.empty()) return 0;
    MenuState m;
    m.root = std::move(items);
    m.searchable = searchable, m.columns = columns;
    m.fromAddShortcut = fromAddShortcut;
    m.levels.push_back(MenuLevel{});
    m.levels[0].search = searchable;
    m.levels[0].wnd = MakeLevelWindow();
    if (!m.levels[0].wnd) return 0;
    g_menu = &m;
    MenuFilterRoot(m);
    POINT sp = client;
    ClientToScreen(g_win.wnd, &sp);
    m.at = sp;
    PlaceLevel(m.levels[0], sp);
    UpdateWindow(m.levels[0].wnd);
    SetCapture(m.levels[0].wnd);
    Log("editor: menu open (%zu items)", m.root.size());
    MSG msg;
    while (!m.done) {
        const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got <= 0) {
            if (got == 0) PostQuitMessage((int)msg.wParam);  // the program's own loop ends as it was asked
            break;
        }
        // the keys go to the menu (the focus stays on the editor)
        if (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST) msg.hwnd = m.levels[0].wnd;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (GetCapture() == m.levels[0].wnd) ReleaseCapture();
    KillTimer(m.levels[0].wnd, kSubTimer);
    g_menu = nullptr;
    for (MenuLevel& L : m.levels)
        if (L.wnd) DestroyWindow(L.wnd);
    Log("editor: menu closed (%d)", m.result);
    return m.result;
}

void LazyPick(POINT p, uint32_t from, uint32_t to)
{
    const auto outputs = dx5::OutputsOf(G(), *G().Find(from));
    const dx5::Node& target = *G().Find(to);
    std::vector<std::string> inputs;
    for (int i = 0; i < (int)target.inputs.size(); ++i)
        if (Shown(target, i)) inputs.push_back(target.inputs[i].name);
    if (outputs.empty() || inputs.empty()) return Refused("no connectable sockets");

    int output = 0, input = 0;
    // Both menus use the same compatibility results. CanConnect copies the graph.
    std::vector<std::vector<MenuItem>> inputMenus(outputs.size());
    std::vector<MenuItem> outputMenu;
    if (outputs.size() > 1 || inputs.size() > 1) {
        for (int o = 0; o < (int)outputs.size(); ++o) {
            bool any = false;
            for (int i = 0; i < (int)inputs.size(); ++i) {
                const bool enabled = dx5::CanConnect(G(), from, o, to, inputs[i]);
                inputMenus[o].push_back({dx5::SocketLabel(inputs[i]), i + 1, enabled});
                any |= enabled;
            }
            outputMenu.push_back({dx5::SocketLabel(outputs[o].name), o + 1, any});
        }
    }
    if (outputs.size() > 1) {
        output = PickMenu(p, std::move(outputMenu), false) - 1;
        if (output < 0 || !g_win.s) return;
    }
    if (inputs.size() > 1) {
        input = PickMenu(p, std::move(inputMenus[output]), false) - 1;
        if (input < 0 || !g_win.s) return;
    }
    std::string why;
    if (!dx5::Connect(G(), from, output, to, inputs[input], &why)) return Refused(why);
    g_win.status.clear();
    Save("lazy connect");
}

void UpdateRightDrag(POINT p)
{
    if (p.x == g_win.now.x && p.y == g_win.now.y) return;
    if (!g_win.moved) {
        if (Near(g_win.start, p, 3)) return;
        SetFocus(g_win.wnd);
        g_win.moved = true;
    }
    g_win.now = p;
    if (IsPathDrag(g_win.drag) && g_win.rightPath.size() < kRightPathPoints)
        g_win.rightPath.push_back(ToGraph(p));
}

void FinishRightDrag(Drag drag, POINT p)
{
    if (!g_win.moved) return;
    if (IsPathDrag(drag)) {
        if (drag == Drag::RerouteLine && !g_win.frames.empty() && g_win.frames.back().expr)
            return Refused("Reroutes cannot go inside an Expression");
        const auto legs = VisibleLegs(G(), Layout());
        const auto& path = g_win.rightPath;
        if (drag == Drag::Knife) {
            if (dx5::CutWires(G(), legs, path)) {
                g_win.status.clear();
                Save("cut wires");
            }
        } else {
            const auto frameLayout = FrameLay();
            const bool single = dx5::PathCrossings(legs, path).size() == 1;
            const auto added = dx5::AddReroutes(G(), legs, path, [&](const dx5::Frame& f) {
                return dx5::FrameBox(G(), f.id, frameLayout);
            });
            if (added.empty()) return;
            g_win.status.clear();
            Save("add reroutes");
            if (single && G().FindReroute(added.front())) {
                g_win.selected = 0;
                g_win.multi.clear();
                g_win.parts = {added.front()};
            }
        }
        return;
    }
    const uint32_t from = g_win.dragNode;
    const uint32_t to = dx5::LazyNodeAt(G(), ToGraph(p), FrameLay().nodeBox);
    if (!from || !to || from == to) return;
    if (drag == Drag::LazyPick) return LazyPick(p, from, to);
    std::string why;
    if (!dx5::LazyConnect(G(), from, to, &why)) return Refused(why);
    g_win.status.clear();
    Save("lazy connect");
}

enum MenuId { M_ADD = 1000, M_EXPOSE = 200, M_RESET, M_UNLINK, M_EXPAND, M_CONNECTEXPR, M_LINKMENU, M_DISCMACRO, M_EDITEXPR, M_SHOWNODES,
              M_EXPOSE3, M_LINK = 300, M_CHOICE = 500, M_UNWIRE = 600, M_ADDMACRO = 700 };

constexpr int kMacroMenuSlots = dx5::kNumMacros;
constexpr int kMacroMenuSize = kMacroMenuSlots * std::size(dx5::kMacroKinds);
int MacroMenuOffset(MacroKind kind, int k) { return kMacroMenuSlots * static_cast<int>(kind) + k; }
MacroKind MacroMenuKind(int offset) { return static_cast<MacroKind>(offset / kMacroMenuSlots); }

std::string MenuLabel(const dx5::NodeDef& d) { return d.label; }

// The new node is centred on the menu's opening point, then picked up for placement.
void GrabAddedNode(uint32_t id)
{
    const dx5::Node* n = G().Find(id);
    if (!n) return;
    g_win.lastAddedKey = n->key;
    dx5::MoveNode(G(), id, n->x - kNodeW / 2.0, n->y - WorldH(*n) / 2.0);
    g_win.selected = id;
    g_win.multi.clear();
    g_win.parts.clear();
    if (!StartGrab("add node", true)) {
        Save("add node");
        Redraw();
    }
}

// Adds a node of defs[index] (past the table: the user's groups, design v5 12.1) where the menu was opened.
void AddAt(POINT client, size_t index)
{
    const auto& defs = dx5::AllDefs();
    std::string type;
    if (index < defs.size()) type = defs[index].name;
    else if (index - defs.size() < G().groups.size()) type = G().groups[index - defs.size()].name;
    else return;
    const dx5::Pt p = ToGraph(client);
    const uint32_t nid = dx5::AddNodeAt(G(), type, p.x, p.y);
    if (nid) {
        GrabAddedNode(nid);
    } else if (MacroKind kind; dx5::MacroKindOfNode(type, &kind)) {
        Refused(dx5::ExposeRefusal(G(), kind));
    }
}

// The add menu (right-click on empty space, Shift+A or Ctrl+A): the categories, each opening its nodes to the side (the user,
// 11/30); typing searches every node.
void AddMenu(POINT client, bool fromShortcut = false)
{
    if (g_win.drag != Drag::None) return;
    if (g_win.edit) SetFocus(g_win.wnd);
    std::vector<MenuItem> items;
    const auto& defs = dx5::AllDefs();
    // inside an Expression only formula nodes (design v5 8.3); inside a group no Output (its output is the group's)
    const bool inExpr = !g_win.frames.empty() && g_win.frames.back().expr;
    for (const char* cat : dx5::kNodeMenuCategories) {
        MenuItem c;
        c.text = cat;
        if (std::string(cat) == "Input")
            for (MacroKind kind : dx5::kMacroKinds) {
                const dx5::MacroDef& def = dx5::MacroDefFor(kind);
                MenuItem m;
                m.text = def.label;
                for (int k = 0; k < def.count; k++) {
                    MenuItem it;
                    it.text = dx5::MacroTitle(kind, k + 1, dx5::MacroOwnName(G(), kind, k));
                    it.id = M_ADDMACRO + MacroMenuOffset(kind, k);
                    m.sub.push_back(it);
                }
                c.sub.push_back(m);
            }
        std::vector<MenuItem> submenus;
        for (const dx5::NodeDef* def : dx5::NodeMenuDefs(cat, inExpr, !g_win.frames.empty())) {
            const dx5::NodeDef& d = *def;
            const int i = static_cast<int>(def - defs.data());
            MenuItem it;
            it.text = MenuLabel(d), it.id = M_ADD + (int)i, it.alias = d.name;
            it.enabled = !(d.name == "output" && G().OutputNode());
            if (d.menu.empty()) {
                c.sub.push_back(std::move(it));
            } else {
                auto sub = std::find_if(submenus.begin(), submenus.end(),
                                        [&](const MenuItem& m) { return m.text == d.menu; });
                if (sub == submenus.end()) {
                    submenus.emplace_back().text = d.menu;
                    sub = submenus.end() - 1;
                }
                sub->sub.push_back(std::move(it));
            }
        }
        for (MenuItem& submenu : submenus) c.sub.push_back(std::move(submenu));
        if (std::string(cat) == "Group" && !inExpr)
            for (size_t j = 0; j < G().groups.size(); j++) {
                MenuItem it;
                it.text = G().groups[j].name, it.id = M_ADD + (int)(defs.size() + j), it.hint = "yours";
                c.sub.push_back(it);
            }
        if (!c.sub.empty()) items.push_back(c);
    }
    const int id = PickMenu(client, items, true, false, fromShortcut);
    if (id >= M_ADDMACRO && id < M_ADDMACRO + kMacroMenuSize) {
        const int offset = id - M_ADDMACRO;
        const double x = (client.x - g_win.panX) / g_win.zoom, y = (client.y - kTabH - g_win.panY) / g_win.zoom;
        if (const uint32_t nid = dx5::PlaceMacroNodeK(G(), MacroMenuKind(offset), offset % kMacroMenuSlots, x, y)) {
            GrabAddedNode(nid);
        }
    } else if (id >= M_ADD && id < M_ADD + (int)(defs.size() + G().groups.size())) {
        AddAt(client, (size_t)(id - M_ADD));
    }
    Redraw();
}


void LinkSearchMenu(POINT client)
{
    const uint32_t origin = g_win.dragNode, via = g_win.wireReroute;
    const int socket = g_win.dragIndex, axis = g_win.dragAxis;
    const bool fromOutput = !g_win.wireFromInput;
    const bool nested = !g_win.frames.empty();
    const bool inExpr = nested && g_win.frames.back().expr;
    const dx5::Node* dragged = G().Find(origin);
    if (!dragged || (!fromOutput && socket >= static_cast<int>(dragged->inputs.size()))) return;
    const std::string originKey = dragged->key;
    const std::string inputName = fromOutput ? "" : SlotName(*dragged, socket, axis);
    const auto choices = dx5::LinkSearchItems(G(), origin, fromOutput, socket, inExpr, nested, axis);
    std::vector<MenuItem> items;
    for (const dx5::LinkSearchItem& choice : choices) {
        MenuItem item{choice.label, static_cast<int>(items.size()) + 1};
        item.alias = choice.type;
        items.push_back(std::move(item));
    }
    const int pick = PickMenu(client, std::move(items), true);
    if (!pick || !g_win.s) return;
    dragged = G().Find(origin);
    if (!dragged || dragged->key != originKey) return Refused("no such node");

    const dx5::LinkSearchItem& choice = choices[pick - 1];
    const dx5::Pt at = ToGraph(CursorInEditor());
    dx5::Graph before = G();
    if (choice.type.empty()) {
        if (inExpr) return Refused("Reroutes cannot go inside an Expression");
        const uint32_t id = fromOutput ? dx5::AddLooseReroute(G(), at, {origin, socket, via}) :
            dx5::AddLooseReroute(G(), at, {}, origin, inputName);
        if (!id) return Refused("no such socket");
        g_win.selected = 0;
        g_win.multi.clear();
        g_win.parts = {id};
        g_win.status.clear();
        if (!StartGrab("link search", true, &before)) G() = std::move(before);
        return;
    }

    dx5::Graph& g = G();
    MacroKind kind;
    const uint32_t added = choice.macro >= 0 && dx5::MacroKindOfNode(choice.type, &kind) ?
        dx5::PlaceMacroNodeK(g, kind, choice.macro, at.x, at.y) : dx5::AddNodeAt(g, choice.type, at.x, at.y);
    if (!added) return Refused("cannot add " + choice.type);

    const uint32_t to = fromOutput ? added : origin;
    const int input = choice.socket;
    const dx5::Node& n = *g.Find(added);
    const std::string name = fromOutput ? n.inputs[input].name : inputName;
    std::string why;
    const bool wired = via ? dx5::ConnectVia(g, via, to, name, &why) :
        dx5::Connect(g, fromOutput ? origin : added, fromOutput ? socket : choice.socket, to, name, &why);
    if (!wired) {
        g = std::move(before);
        return Refused(why);
    }

    const int row = fromOutput ? InputRow(n, input) : choice.socket;
    dx5::MoveNode(g, added, at.x - (fromOutput ? 0 : kNodeW), at.y - (kTitleH + row * kRowH + kRowH / 2));
    g_win.lastAddedKey = n.key;
    g_win.selected = added;
    g_win.multi.clear();
    g_win.parts.clear();
    g_win.status.clear();
    if (!StartGrab("link search", true, &before)) {
        g = std::move(before);
        g_win.selected = 0;
    }
}

bool EmptyWireDrop(const HitInfo& hit, POINT p)
{
    if (hit.what != Hit::Canvas || Near(g_win.start, p, 3)) return false;
    // An expanded vector adapter extends beyond its node's rectangle.
    for (const dx5::Node& node : G().nodes) {
        for (int k = 0; k < static_cast<int>(node.inputs.size()); ++k) {
            if (!Shown(node, k) || !HasPartPorts(node, k)) continue;
            const RECT block = AdapterBlock(node, k);
            if (In(block, p)) return false;
            if (VecDims(node, k) != 3 || p.x < block.left || p.x >= block.right || p.y >= block.top) continue;
            const POINT tip = InPort(node, k);
            if (p.y >= tip.y && (tip.x - p.x) * (block.top - tip.y) <= (tip.x - block.left) * (p.y - tip.y + 1))
                return false;
        }
    }
    return true;
}

void FinishInputWire(POINT p)
{
    const auto snap = g_win.snap;
    g_win.snap = {};
    const HitInfo hit = HitTest(p);
    const uint32_t from = snap.node ? snap.node : hit.what == Hit::OutPort ? hit.node : 0;
    if (from) {
        const dx5::Node* target = G().Find(g_win.dragNode);
        if (!target || g_win.dragIndex >= static_cast<int>(target->inputs.size())) return;
        const std::string input = SlotName(*target, g_win.dragIndex, g_win.dragAxis);
        std::string why;
        if (!dx5::Connect(G(), from, snap.node ? snap.socket : hit.index, target->id, input, &why))
            return Refused(why);
        g_win.status.clear();
        Save("wire");
    } else if (EmptyWireDrop(hit, p)) {
        LinkSearchMenu(p);
    }
}

// ---- Rack operations (design 08) ----

const RackHit* RackHitAt(POINT p)
{
    if (!In(CanvasRect(), p)) return nullptr;
    for (auto it = g_win.rackHits.rbegin(); it != g_win.rackHits.rend(); ++it)
        if (it->what != SHit::DropGap && In(it->r, p)) return &*it;
    return nullptr;
}
// the node view, centred on the node
void ShowInNodes(uint32_t id)
{
    SetView(View::Nodes);
    const dx5::Node* n = G().Find(id);
    if (!n) return;
    g_win.selected = id, g_win.multi.clear();
    const RECT c = CanvasRect();
    g_win.panX = (c.left + c.right) / 2 - (n->x + kNodeW / 2) * g_win.zoom;
    g_win.panY = (c.bottom - c.top) / 2 - n->y * g_win.zoom;
    Redraw();
}


MenuItem RackMenuItem(std::string label, int id, bool enabled = true)
{
    MenuItem item;
    item.text = std::move(label), item.id = id, item.enabled = enabled;
    return item;
}

void RackChooseChain(int chain)
{
    g_win.rackChain = chain;
    g_win.rackScroll = 0;
    g_win.rackSelected = 0;
    Redraw();
}

void RackCommit(dx5::Graph&& g, const char* label)
{
    G() = std::move(g);
    g_win.status.clear();
    Save(label);
    Redraw();
}

void RackAddMenu(POINT client, int at)
{
    const int chain = RackChainIndex(dx5::RackModel(G()));
    const auto kinds = dx5::RackAddKindsV2(G(), chain);
    MenuItem arrangement = RackMenuItem("Arrangement", 0), change = RackMenuItem("Change", 0);
    for (int i = 0; i < (int)kinds.size(); ++i) {
        const auto& kind = kinds[i];
        const auto* def = dx5::DefFor(G(), kind);
        const std::string name = kind == "pick_layer" ? "Pick Layer" : kind == "set_layer" ? "Set Layer" : def ? def->label : kind;
        MenuItem item = RackMenuItem(name, i + 1);
        item.alias = kind;
        (kind == "merge" || (def && def->category == "Generate") ? arrangement : change).sub.push_back(item);
    }
    const int id = PickMenu(client, {arrangement, change}, true);
    if (id < 1 || id > (int)kinds.size()) return Redraw();
    dx5::Graph g = G();
    std::string why;
    const uint32_t node = dx5::RackAddUnit(g, chain, at, kinds[id - 1], &why);
    if (!node) return Refused(why);
    g_win.rackSelected = node, g_win.rackSelectedLayers = false;
    RackCommit(std::move(g), "add unit");
}

void RackRemove(int part)
{
    if (part < 0) return;
    dx5::Graph g = G();
    std::string why;
    if (!dx5::RackRemoveUnit(g, RackChainIndex(dx5::RackModel(g)), part, &why)) return Refused(why);
    g_win.rackSelected = 0;
    RackCommit(std::move(g), "remove unit");
}

int RackSelectedPart()
{
    const auto model = dx5::RackModel(G());
    const int chain = RackChainIndex(model);
    if (chain < 0 || chain >= (int)model.size()) return -1;
    const auto& units = model[chain].units;
    for (int i = 0; i < (int)units.size(); ++i)
        if (units[i].node == g_win.rackSelected && (units[i].kind == RackKind::Layers) == g_win.rackSelectedLayers) return i;
    return -1;
}

void RackMove(int from, int to)
{
    dx5::Graph g = G();
    std::string why;
    if (!dx5::RackMoveUnit(g, RackChainIndex(dx5::RackModel(g)), from, to, &why)) return Refused(why);
    RackCommit(std::move(g), "move unit");
}

void RackPartMenu(POINT client, const RackHit& hit)
{
    const auto model = dx5::RackModel(G());
    const int chain = RackChainIndex(model), part = hit.part;
    const dx5::Node* n = G().Find(hit.node);
    const bool local = n && dx5::FindUserGroup(G(), n->type);
    const bool removable = part >= 0 && chain >= 0 && chain < (int)model.size() &&
                           part < (int)model[chain].units.size() &&
                           model[chain].units[part].kind != RackKind::Text && hit.row == 0;
    enum { UP = 1, DOWN, REMOVE, NODES, LOCAL };
    std::vector<MenuItem> items{
        RackMenuItem("Move Up", UP, dx5::RackCanDrop(G(), chain, part, part - 1)),
        RackMenuItem("Move Down", DOWN, dx5::RackCanDrop(G(), chain, part, part + 2)),
        RackMenuItem("Remove", REMOVE, removable),
        RackMenuItem("Show in Nodes", NODES, n != nullptr)
    };
    if (local) items.push_back(RackMenuItem("Make Local Copy", LOCAL));
    switch (PickMenu(client, items, false)) {
    case UP: return RackMove(part, part - 1);
    case DOWN: return RackMove(part, part + 2);
    case REMOVE: return RackRemove(part);
    case NODES: return ShowInNodes(hit.node);
    case LOCAL: {
        dx5::Graph g = G();
        if (!dx5::MakeLocalCopy(g, hit.node, nullptr)) return Refused("cannot copy this group");
        return RackCommit(std::move(g), "make local copy");
    }
    }
    Redraw();
}

void RackBeginEdit(const RackHit& hit, RackEdit edit, const std::string& text)
{
    BeginEdit(hit.r, text, g_win.font);
    g_win.rackEdit = edit;
    g_win.rackEditHit = hit;
}

void RackChainNameEdit(const RackHit& hit)
{
    const auto model = dx5::RackModel(G());
    if (hit.part >= 0 && hit.part < (int)model.size())
        RackBeginEdit(hit, RackEdit::ChainName, model[hit.part].name);
}

void RackChainMenu(POINT client, const RackHit& hit)
{
    enum { RENAME = 1, REMOVE };
    const auto model = dx5::RackModel(G());
    const bool removable = hit.part >= 0 && hit.part < (int)model.size() && !model[hit.part].merge && model[hit.part].usedIn.empty();
    switch (PickMenu(client, {RackMenuItem("Rename", RENAME), RackMenuItem("Remove", REMOVE, removable)}, false)) {
    case RENAME: return RackChainNameEdit(hit);
    case REMOVE: {
        dx5::Graph g = G();
        std::string why;
        if (!dx5::RackRemoveChainV2(g, hit.part, &why)) return Refused(why);
        g_win.rackSelected = 0;
        if (g_win.rackChain > hit.part) --g_win.rackChain;
        return RackCommit(std::move(g), "remove copies");
    }
    }
    Redraw();
}

template <class F>
void RackChangeSelection(uint32_t node, F change)
{
    dx5::Graph g = G();
    auto spec = dx5::ReadSelection(g, node);
    if (spec.broken || !change(spec.rows)) return Redraw();
    if (!dx5::WriteSelection(g, node, spec)) return Refused("cannot write the selection");
    RackCommit(std::move(g), "selection");
}

template <class F>
void RackChangeAllocation(uint32_t node, F change)
{
    RackAllocation a;
    if (!a.Read(G(), node) || !change(a)) return Redraw();
    dx5::Graph g = G();
    if (!a.Write(g, node)) return Refused("cannot write the layer allocation");
    RackCommit(std::move(g), "layer allocation");
}

template <class F>
void RackChangeLayers(uint32_t node, F change)
{
    dx5::LayersSpec layers;
    if (!dx5::ReadLayers(G(), node, &layers)) return Redraw();
    std::vector<int> origin;
    for (int i = 0; i < (int)layers.rows.size(); ++i) origin.push_back(i);
    if (!change(layers.rows, origin)) return Redraw();
    auto g = G();
    std::string why;
    if (!dx5::RackSetLayers(g, RackChainIndex(dx5::RackModel(g)), layers, origin, &why)) return Refused(why);
    RackCommit(std::move(g), "layers");
}

void RackRemoveLayerRow(const RackHit& hit)
{
    if (hit.row < 0) return;
    if (const auto* n = G().Find(hit.node); n && n->type == "set_source") {
        return RackChangeAllocation(hit.node, [&](RackAllocation& a) {
            if (hit.row >= a.Size() || a.Size() <= 1) return false;
            a.set.rows.erase(a.set.rows.begin() + hit.row);
            return true;
        });
    }
    RackChangeLayers(hit.node, [&](auto& rows, auto& origin) {
        if (hit.row >= (int)rows.size()) return false;
        rows.erase(rows.begin() + hit.row);
        origin.erase(origin.begin() + hit.row);
        return true;
    });
}

void RackLayerRowMenu(POINT client, const RackHit& hit)
{
    dx5::LayersSpec spec;
    const auto* n = G().Find(hit.node);
    const bool layers = n && n->type != "set_source" && dx5::ReadLayers(G(), hit.node, &spec);
    if (!layers && (!n || n->type != "set_source")) return;
    const int id = PickMenu(client, {
        RackMenuItem("Move Up", 1, layers && hit.row > 0),
        RackMenuItem("Move Down", 2, layers && hit.row + 1 < (int)spec.rows.size()),
        RackMenuItem("Remove Row", 3)
    }, false);
    if (id == 3) return RackRemoveLayerRow(hit);
    if (!layers || (id != 1 && id != 2)) return Redraw();
    RackChangeLayers(hit.node, [&](auto& rows, auto& origin) {
        const int to = hit.row + (id == 1 ? -1 : 1);
        if (hit.row < 0 || hit.row >= (int)rows.size() || to < 0 || to >= (int)rows.size()) return false;
        std::swap(rows[hit.row], rows[to]);
        std::swap(origin[hit.row], origin[to]);
        return true;
    });
}

bool RackDependsOn(uint32_t node, uint32_t upstream)
{
    std::set<uint32_t> seen;
    std::vector<uint32_t> todo{node};
    while (!todo.empty()) {
        const uint32_t id = todo.back();
        todo.pop_back();
        if (id == upstream) return true;
        if (!seen.insert(id).second) continue;
        if (const auto* n = G().Find(id)) {
            for (const auto& in : n->inputs) {
                if (in.link.from) todo.push_back(in.link.from);
                for (const auto& part : in.part) if (part.from) todo.push_back(part.from);
            }
            if (!n->from.empty())
                if (const auto* from = G().FindKey(n->from)) todo.push_back(from->id);
        }
    }
    return false;
}

void RackLayerChoice(POINT p, const RackHit& hit, bool add)
{
    const auto* n = G().Find(hit.node);
    const bool set = n && n->type == "set_source";
    std::vector<MenuItem> items;
    std::vector<dx5::LayersRow> choices;
    auto option = [&](std::string name, dx5::LayersRow row) {
        choices.push_back(std::move(row));
        items.push_back(RackMenuItem(std::move(name), (int)choices.size()));
    };
    option(LayerName(-1), {});
    for (int k = 1; k <= 8; ++k) option(LayerName(k), {k, 1, {}});
    if (!set) {
        const auto model = dx5::RackModel(G());
        for (const auto& chain : model) {
            if (chain.merge || chain.units.empty()) continue;
            const auto* end = G().Find(chain.units.back().node);
            if (end && !RackDependsOn(end->id, hit.node)) option(chain.name, {-1, 1, end->key});
        }
    }
    const int id = PickMenu(p, items, false);
    if (id < 1 || id > (int)choices.size()) return Redraw();
    const auto& choice = choices[id - 1];
    if (set) return RackChangeAllocation(hit.node, [&](RackAllocation& a) {
        if (a.isPick) return false;
        if (add) a.set.rows.push_back({choice.layer, 1});
        else if (hit.row >= 0 && hit.row < a.Size()) a.set.rows[hit.row].layer = choice.layer;
        else return false;
        return true;
    });
    RackChangeLayers(hit.node, [&](auto& rows, auto& origin) {
        if (add) {
            rows.push_back(choice);
            origin.push_back(-1);
        } else {
            if (hit.row < 0 || hit.row >= (int)rows.size()) return false;
            rows[hit.row] = choice;
        }
        return true;
    });
}

void RackEditDone(RackEdit edit, const std::string& text)
{
    const RackHit hit = g_win.rackEditHit;
    if (edit == RackEdit::ChainName) {
        auto g = G();
        if (dx5::RackSetChainNameV2(g, hit.part, text)) return RackCommit(std::move(g), "name copies");
        return Redraw();
    }
    if (edit == RackEdit::Condition && hit.text == "indices") {
        return RackChangeSelection(hit.node, [&](auto& rows) {
            if (hit.row < 0 || hit.row >= (int)rows.size()) return false;
            rows[hit.row].indices = text;
            return true;
        });
    }
    std::unique_ptr<dx5::Expr> x;
    dx5::Diag d;
    dx5::Value value;
    if (!dx5::ParseExpr(text, &x, &d) || !dx5::EvalConst(*x, &value)) return Refused("a number goes here");
    const double v = dx5::AsFloat(value);
    if (!std::isfinite(v)) return Refused("a finite number goes here");
    const int i = (int)std::round(std::clamp(v, (double)INT_MIN, (double)INT_MAX));
    if (edit == RackEdit::Condition) {
        return RackChangeSelection(hit.node, [&](auto& rows) {
            if (hit.row < 0 || hit.row >= (int)rows.size()) return false;
            auto& s = rows[hit.row];
            const bool second = hit.input == 1;
            switch (s.kind) {
            case dx5::SelKind::Every:
                if (second) s.start = std::clamp(i, 1, s.every);
                else s.every = std::max(1, i), s.start = std::min(s.start, s.every);
                break;
            case dx5::SelKind::Random:
                if (second) s.seed = std::max(1, i);
                else s.percent = std::clamp(v, 0.0, 100.0);
                break;
            case dx5::SelKind::Position:
                (second ? s.hi : s.lo) = v;
                break;
            default: return false;
            }
            return true;
        });
    }
    RackChangeAllocation(hit.node, [&](RackAllocation& a) {
        if (edit == RackEdit::LayerStart) {
            if (a.Random()) a.Seed() = std::max(0, i);
            else a.Start() = std::max(1, i);
        } else {
            if (hit.row < 0 || hit.row >= a.Size()) return false;
            a.Amount(hit.row) = a.Random() ? std::max(0.0, v) : std::clamp(i, a.isPick ? 0 : 1, 100000);
        }
        return true;
    });
}

void RackConditionClick(POINT p, RackHit hit)
{
    const auto spec = dx5::ReadSelection(G(), hit.node);
    const bool add = hit.what == SHit::ConditionAdd;
    if (spec.broken || (!add && (hit.row < 0 || hit.row >= (int)spec.rows.size()))) return;
    if (hit.what == SHit::ConditionValue) {
        const auto& s = spec.rows[hit.row];
        const bool second = hit.input == 1;
        std::string value;
        switch (s.kind) {
        case dx5::SelKind::Index: hit.text = "indices", value = s.indices; break;
        case dx5::SelKind::Every: value = std::to_string(second ? s.start : s.every); break;
        case dx5::SelKind::Random: value = second ? std::to_string(s.seed) : NumText(s.percent); break;
        case dx5::SelKind::Position: value = NumText(second ? s.hi : s.lo); break;
        }
        return RackBeginEdit(hit, RackEdit::Condition, value);
    }
    std::vector<MenuItem> items;
    if (add || hit.what == SHit::ConditionKind)
        for (int k = 0; k < 4; ++k) items.push_back(RackMenuItem(kSelectionKinds[k], k + 1));
    else if (hit.what == SHit::ConditionMode)
        for (int k = 0; k < 3; ++k) items.push_back(RackMenuItem(kSelectionModes[k], k + 1));
    else if (hit.what == SHit::ConditionAxis)
        for (int k = 0; k < 3; ++k) items.push_back(RackMenuItem(std::string(1, "XYZ"[k]), k + 1));
    const int id = items.empty() ? 0 : PickMenu(p, items, false);
    if (id == 0 && hit.what != SHit::ConditionInvert && hit.what != SHit::ConditionRemove) return Redraw();
    RackChangeSelection(hit.node, [&](auto& rows) {
        if (add) {
            dx5::SelRow row;
            row.kind = (dx5::SelKind)(id - 1);
            rows.push_back(row);
            return true;
        }
        auto& row = rows[hit.row];
        switch (hit.what) {
        case SHit::ConditionKind: row.kind = (dx5::SelKind)(id - 1); break;
        case SHit::ConditionMode: row.mode = (dx5::SelMode)(id - 1); break;
        case SHit::ConditionAxis: row.axis = id - 1; break;
        case SHit::ConditionInvert: row.invert = !row.invert; break;
        case SHit::ConditionRemove: rows.erase(rows.begin() + hit.row); break;
        default: return false;
        }
        return true;
    });
}

void RackJumpTo(uint32_t node)
{
    const auto model = dx5::RackModel(G());
    for (int k = 0; k < (int)model.size(); ++k) {
        const auto& units = model[k].units;
        const auto match = [node](const dx5::RackUnit& u) { return u.node == node && u.kind != RackKind::Layers; };
        if (std::none_of(units.begin(), units.end(), match)) continue;
        RackChooseChain(model[k].merge ? -1 : k);
        g_win.rackSelected = node, g_win.rackSelectedLayers = false;
        UpdateWindow(g_win.wnd);
        for (const RackHit& h : g_win.rackHits) {
            if (h.what != SHit::PartTitle || h.node != node || h.row != 0) continue;
            if (h.r.bottom > CanvasRect().bottom) g_win.rackScroll = h.r.top - CanvasRect().top - 10;
            break;
        }
        return Redraw();
    }
    ShowInNodes(node);
}

void ValueMenu(POINT client, uint32_t node, int index, int axis, const RECT* at);

void RackClick(POINT p)
{
    const RackHit* h = RackHitAt(p);
    if (!h) {
        g_win.rackSelected = 0;
        return Redraw();
    }
    const RackHit hit = *h;  // A popup menu can repaint the rack.
    dx5::Graph& g = G();
    const POINT below{hit.r.left, hit.r.bottom + 1};
    switch (hit.what) {
    case SHit::Chain: return RackChooseChain(hit.part);
    case SHit::MergeChain: return RackChooseChain(-1);
    case SHit::NewChain: {
        auto next = g;
        const int k = dx5::RackAddChainV2(next);
        if (k < 0) return Refused("no more copies go into the Merge");
        RackChooseChain(k);
        return RackCommit(std::move(next), "new copies");
    }
    case SHit::PartTitle:
        g_win.rackSelected = hit.node, g_win.rackSelectedLayers = hit.row == 1;
        return Redraw();
    case SHit::PartAdd: return RackAddMenu(p, hit.part + 1);
    case SHit::AddEnd: return RackAddMenu(p, hit.part);
    case SHit::OpenBody:
        if (!g_win.rackOpened.erase(hit.node)) g_win.rackOpened.insert(hit.node);
        return Redraw();
    case SHit::EditGroup:
        ShowInNodes(hit.node);
        return OpenNode(hit.node);
    case SHit::Code: return SetView(View::Code);
    case SHit::Override: return RackJumpTo(hit.node);
    case SHit::Selection:
        if (!g_win.rackSelections.erase(hit.node)) g_win.rackSelections.insert(hit.node);
        return Redraw();
    case SHit::SelectionNodes: {
        const auto* n = g.Find(hit.node);
        const auto* in = n ? n->In("selection") : nullptr;
        return ShowInNodes(in && in->link.from ? in->link.from : hit.node);
    }
    case SHit::ConditionAdd:
    case SHit::ConditionKind:
    case SHit::ConditionMode:
    case SHit::ConditionInvert:
    case SHit::ConditionRemove:
    case SHit::ConditionAxis:
    case SHit::ConditionValue: return RackConditionClick(below, hit);
    case SHit::LayerAddRow: return RackLayerChoice(below, hit, true);
    case SHit::LayerRowLayer: return RackLayerChoice(below, hit, false);
    case SHit::LayerRemoveRow: return RackRemoveLayerRow(hit);
    case SHit::AddLane:
    case SHit::RemoveLane: {
        auto next = g;
        std::string why;
        const bool add = hit.what == SHit::AddLane;
        const bool ok = add ? dx5::RackAddLane(next, hit.node, &why) : dx5::RackRemoveLane(next, hit.node, hit.row, &why);
        if (!ok) return Refused(why);
        return RackCommit(std::move(next), add ? "add lane" : "remove lane");
    }
    case SHit::Order: {
        const int choice = PickMenu(below, {RackMenuItem("In sequence", 1), RackMenuItem("Random", 2)}, false);
        if (!choice) return Redraw();
        return RackChangeAllocation(hit.node, [&](RackAllocation& a) {
            const bool random = choice == 2;
            if (random == a.Random()) return false;
            a.Random() = random;
            a.Start() = 1, a.Seed() = 0;
            for (int i = 0; i < a.Size(); ++i) a.Amount(i) = 1;
            a.pick.keys.clear();
            return true;
        });
    }
    case SHit::LayerStart:
    case SHit::LayerRowN: {
        RackAllocation a;
        if (!a.Read(g, hit.node)) return;
        if (hit.what == SHit::LayerStart)
            return RackBeginEdit(hit, RackEdit::LayerStart, std::to_string(a.Random() ? a.Seed() : a.Start()));
        if (hit.row >= 0 && hit.row < a.Size()) return RackBeginEdit(hit, RackEdit::LayerRowN, NumText(a.Amount(hit.row)));
        return;
    }
    case SHit::Value: {
        const dx5::Node* n = g.Find(hit.node);
        if (!n || hit.input < 0 || hit.input >= (int)n->inputs.size()) return;
        const dx5::InputDef* def = InDef(*n, n->inputs[hit.input].name);
        if (def && !def->choices.empty())
            return ValueMenu({hit.r.left, hit.r.bottom + 1}, hit.node, hit.input, hit.axis, &hit.r);
        BeginValueEditAt(*n, hit.input, hit.r, g_win.font, hit.axis);
        return;
    }
    case SHit::Expr: {
        const dx5::Node* n = g.Find(hit.node);
        if (!n || hit.input < 0) return;
        const dx5::InputSlot& s = n->inputs[hit.input];
        const dx5::Link l = hit.axis >= 0 && !s.link.from ? s.part[hit.axis] : s.link;
        const dx5::Node* f = g.Find(l.from);
        if (!f || f->type != "expr") return ShowInNodes(l.from ? l.from : hit.node);
        g_win.editNode = f->id, g_win.editExprText = true, g_win.editMacro = -1, g_win.editInput = -1, g_win.editSearch = false;
        RECT er = hit.r;
        er.bottom = er.top + std::max<int>(er.bottom - er.top, kSInH * 3);
        return BeginEdit(er, f->text, g_win.font, true);
    }
    case SHit::OpenNodes: {
        const dx5::Node* n = g.Find(hit.node);
        uint32_t at = hit.node;
        if (n && hit.input >= 0) {
            const dx5::InputSlot& s = n->inputs[hit.input];
            const dx5::Link l = hit.axis >= 0 && !s.link.from ? s.part[hit.axis] : s.link;
            if (l.from) at = l.from;
        }
        return ShowInNodes(at);
    }

    case SHit::DropGap: return;
    }
}

// A value's right-click menu. axis 0..2: a vector's row (its own wire: Rack design 6.6); at: the rack's field (the
// rack's items: Disconnect Macro, Edit Expression, Show in Nodes; Rack design 2.6)
void ValueMenu(POINT client, uint32_t node, int index, int axis = -1, const RECT* at = nullptr)
{
    Session* s = g_win.s;
    dx5::Node* n = G().Find(node);
    if (!n || index < 0 || index >= (int)n->inputs.size()) return;
    const dx5::InputSlot whole = n->inputs[index];
    const dx5::InputDef* d = InDef(*n, whole.name);
    if (d && d->type == dx5::Type::Geometry) return;
    if (whole.link.from || axis > 2 || (axis >= 0 && (!d || !d->HasXYZComponents() || axis >= d->dims))) axis = -1;
    const bool xyz = d && dx5::IsXYZ(d->type);
    // the row as the operations name it ("count.x") and its own wire
    dx5::InputSlot slot = whole;
    if (axis >= 0) slot.name += std::string(".") + (char)('x' + axis), slot.link = whole.part[axis];
    const dx5::Node* from = slot.link.from ? G().Find(slot.link.from) : nullptr;
    MacroKind fromKind;
    const bool fromMacro = from && IsMacroNode(*from, &fromKind);
    const bool fromExpr = from && from->type == "expr";
    std::vector<MenuItem> items;
    auto add = [&](const std::string& t, int id, bool on = true, bool checked = false) {
        MenuItem it;
        it.text = t, it.id = id, it.enabled = on, it.checked = checked;
        items.push_back(it);
    };
    if (d && !d->choices.empty()) {
        const std::string& c = d->choices;
        size_t a = 0;
        for (int i = 0; a != std::string::npos; i++) {
            const size_t b = c.find('|', a);
            add(c.substr(a, b == std::string::npos ? std::string::npos : b - a), M_CHOICE + i, true, dx5::AsInt(slot.value) == i);
            a = b == std::string::npos ? b : b + 1;
        }
    } else {
        const bool isInt = d && (d->type == dx5::Type::Int || d->structural);
        // Expose writes the macro's value with the graph: at the effect's graph only; without a free macro it says why
        if (!xyz || axis >= 0) {
            const std::string refusal = dx5::ExposeRefusal(s->graph, isInt);
            add(!refusal.empty() ? refusal : isInt ? "Expose to Int Macro" : "Expose to Macro", M_EXPOSE,
                refusal.empty() && !slot.link.from && g_win.frames.empty());
        }
        if (xyz) {
            const MacroKind kind = MacroKind::Float3;
            const bool wired = whole.link.from || std::any_of(std::begin(whole.part), std::end(whole.part),
                                                               [](const dx5::Link& link) { return link.from != 0; });
            const std::string refusal = dx5::ExposeRefusal(s->graph, kind);
            add(std::string("Expose to ") + dx5::MacroDefFor(kind).label, M_EXPOSE3,
                refusal.empty() && !wired && g_win.frames.empty());
            if (!refusal.empty()) items.back().hint = "no free macro";
        }
        // the macros to link, each kind opening to the side; one that cannot go in says why (design v5 6.2)
        constexpr MacroKind order[] = {MacroKind::Int, MacroKind::Float, MacroKind::Float3};
        for (MacroKind kind : order) {
            const bool triple = dx5::IsMacro3(kind);
            if (triple && !xyz && (!d || d->type != dx5::Type::Rotation)) continue;
            const dx5::MacroDef& def = dx5::MacroDefFor(kind);
            MenuItem sub;
            sub.text = std::string("Link to ") + def.label;
            const std::string why = dx5::LinkRefusal(G(), node, triple ? whole.name : slot.name, def.type);
            if (!why.empty()) sub.hint = "not here";
            for (int k = 0; k < def.count; k++) {
                MenuItem it;
                it.text = MacroTag(kind, k) + "  " + dx5::MacroLabel(s->graph, kind, k);
                it.id = M_LINK + MacroMenuOffset(kind, k);  // picked where it cannot go, it says why (the status line)
                it.hint = MacroValueText(kind, k);
                sub.sub.push_back(it);
            }
            items.push_back(sub);
        }
        if (fromMacro) add("Disconnect Macro", M_DISCMACRO);  // the macro's value stays, as a constant
        if (!slot.link.from) add("Connect Expression", M_CONNECTEXPR);
        if (fromExpr && at) add("Edit Expression", M_EDITEXPR);
        if (slot.link.from) add("Unlink", M_UNLINK);
        if (fromExpr) add("Expand Formula into Nodes", M_EXPAND);
        add("Reset", M_RESET);
        if (at) add("Show in Nodes", M_SHOWNODES);
    }
    const int id = PickMenu(client, items, false);
    if (id == M_EXPOSE || id == M_EXPOSE3) {
        dx5::MacroWrite w;
        if (dx5::Expose(s->graph, node, id == M_EXPOSE3 ? whole.name : slot.name, &w)) Commit("expose", {w});
        else Refused("cannot expose this value");
    } else if (id == M_RESET) {
        if (d && axis >= 0) {
            const double v = dx5::AsFloat(dx5::XYZComponent(d->dflt, axis));
            dx5::Disconnect(G(), node, slot.name);
            if (dx5::SetConst(G(), node, slot.name, v)) Save("reset value");
        } else if (d) {
            dx5::Node* q = G().Find(node);
            dx5::InputSlot* qs = q ? q->In(slot.name) : nullptr;
            if (qs) {
                qs->link = {}, qs->value = d->dflt;
                for (dx5::Link& p : qs->part) p = {};
            }
            Save("reset value");
        }
    } else if (id == M_DISCMACRO && fromMacro) {
        // the value it shows now stays (Rack design 2.6)
        const dx5::Value v = CurrentMacroValue(fromKind, from->setting - 1);
        if (dx5::IsMacro3(fromKind) && d && axis < 0) {
            dx5::Value constant;
            if (dx5::Convert(v, d->type, &constant) && dx5::Disconnect(G(), node, slot.name)) {
                G().Find(node)->In(slot.name)->value = constant;
                Save("disconnect macro");
            } else {
                Refused("cannot disconnect this macro");
            }
        } else {
            dx5::Disconnect(G(), node, slot.name);
            if (dx5::SetConst(G(), node, slot.name, dx5::AsFloat(v))) Save("disconnect macro");
        }
    } else if (id == M_EDITEXPR && fromExpr && at) {
        g_win.editNode = from->id, g_win.editExprText = true, g_win.editMacro = -1, g_win.editInput = -1, g_win.editSearch = false;
        RECT er = *at;
        er.bottom = er.top + std::max<int>(er.bottom - er.top, kSInH * 3);
        return BeginEdit(er, from->text, g_win.font, true);
    } else if (id == M_SHOWNODES) {
        return ShowInNodes(slot.link.from ? slot.link.from : node);
    } else if (id == M_CONNECTEXPR) {
        if (dx5::ConnectExpression(G(), node, slot.name)) Save("connect expression");
    } else if (id == M_UNLINK) {
        if (dx5::Disconnect(G(), node, slot.name)) Save("unlink");
    } else if (id == M_EXPAND) {
        if (dx5::ExpandExpression(G(), slot.link.from)) Save("expand formula");
    } else if (id >= M_CHOICE && id < M_CHOICE + 64) {
        if (dx5::SetConst(G(), node, slot.name, id - M_CHOICE)) Save("set choice");
    } else if (id >= M_LINK && id < M_LINK + kMacroMenuSize) {
        const int offset = id - M_LINK;
        const MacroKind kind = MacroMenuKind(offset);
        const std::string& input = dx5::IsMacro3(kind) ? whole.name : slot.name;
        if (dx5::LinkMacroK(G(), node, input, kind, offset % kMacroMenuSlots)) Save("link macro");
        else Refused(dx5::LinkRefusal(G(), node, input, dx5::MacroDefFor(kind).type));
    }
    Redraw();
}

// Ctrl+G: the picked nodes (Shift-click, a box) and the selected one become a group (design v5 12.1)
void GroupPicked()
{
    const auto nodes = PickedNodes();
    if (nodes.empty()) return Refused("pick nodes first (drag a box, or Shift+click their titles), then Ctrl+G");
    const dx5::Graph before = G();
    uint32_t gn = 0;
    if (!dx5::GroupSelection(G(), nodes, "", &gn)) {
        G() = before;
        return Refused("these nodes cannot be grouped");
    }
    Log("editor: group %s", G().Find(gn)->type.c_str());
    g_win.multi.clear(), g_win.parts.clear(), g_win.selected = gn;
    Save("group");
    Redraw();
}

void JoinPicked()
{
    if (!g_win.frames.empty() && g_win.frames.back().expr)
        return Refused("Frames cannot go inside an Expression");
    std::vector<std::string> keys;
    for (uint32_t id : PickedNodes())
        if (const dx5::Node* n = G().Find(id)) keys.push_back(n->key);
    const uint32_t id = dx5::JoinInFrame(G(), keys, g_win.parts);
    if (!id) return;
    g_win.selected = 0;
    g_win.multi.clear();
    g_win.parts = {id};
    g_win.status.clear();
    Save("join in frame");
    Redraw();
}

std::vector<uint32_t> DeletablePickedNodes()
{
    auto ids = PickedNodes();
    ids.erase(std::remove_if(ids.begin(), ids.end(), [](uint32_t id) {
        const dx5::Node* node = G().Find(id);
        return !node || dx5::IsGroupInterfaceNode(*node);
    }), ids.end());
    return ids;
}

// X / Delete: remove the selection.
void DeletePicked()
{
    bool any = false;
    for (uint32_t id : DeletablePickedNodes())
        any |= dx5::RemoveNode(G(), id);
    for (uint32_t id : g_win.parts) {
        if (G().FindFrame(id)) any |= dx5::RemoveFrame(G(), id);
        else any |= dx5::RemoveReroute(G(), id);
    }
    g_win.selected = 0, g_win.multi.clear(), g_win.parts.clear();
    if (any) Save("delete selection");
    Redraw();
}

void DeletePickedKeepingLinks(bool copy)
{
    auto ids = DeletablePickedNodes();
    ids.insert(ids.end(), g_win.parts.begin(), g_win.parts.end());
    if (copy) {
        std::string clip = dx5::CopyNodes(G(), ids);
        if (!clip.empty()) g_win.clip = std::move(clip);
    }
    const bool changed = dx5::DeleteKeepingLinks(G(), ids);
    g_win.selected = 0, g_win.multi.clear(), g_win.parts.clear();
    if (changed) Save(copy ? "cut selection" : "delete keeping links");
    Redraw();
}

void PastePicked(const std::string& text, const char* label)
{
    const auto [x, y] = ToGraph(CursorInEditor());
    std::string why;
    dx5::Graph& g = G();
    std::string nodesOnly;
    bool omittedParts = false;
    if (!g_win.frames.empty() && g_win.frames.back().expr && !text.empty()) {
        dx5::Graph clip;
        if (!dx5::Parse(text, &clip, &why)) return Refused(why);
        omittedParts = !clip.frames.empty() || !clip.reroutes.empty();
        if (omittedParts) {
            clip.frames.clear();
            clip.reroutes.clear();
            dx5::TidyViewParts(clip);
            nodesOnly = dx5::Serialize(clip);
        }
    }
    auto ids = dx5::PasteNodes(g, omittedParts ? nodesOnly : text, x, y, &why);
    if (ids.empty()) {
        if (!why.empty()) Refused(why);
        return;
    }

    // The core centres the node positions. Here the bounds include the drawn widths and heights.
    std::vector<uint32_t> nodes;
    double top = y, bottom = y;
    for (uint32_t id : ids)
        if (const dx5::Node* n = g.Find(id)) {
            if (nodes.empty()) top = bottom = n->y;
            top = std::min(top, n->y);
            bottom = std::max(bottom, n->y + WorldH(*n));
            nodes.push_back(id);
        }
    const double dx = -kNodeW / 2.0;
    const double dy = y - (top + bottom) / 2;
    for (uint32_t id : ids) {
        if (dx5::Node* n = g.Find(id)) {
            n->x += dx;
            n->y += dy;
        } else if (const dx5::Reroute* r = g.FindReroute(id)) {
            dx5::MoveReroute(g, id, r->x + dx, r->y + dy);
        }
    }
    g_win.parts.clear();
    for (uint32_t id : ids)
        if (!g.Find(id)) g_win.parts.push_back(id);
    g_win.selected = nodes.empty() ? 0 : nodes.back();
    if (const dx5::Node* n = g.Find(g_win.selected)) g_win.lastAddedKey = n->key;
    g_win.multi = std::move(nodes);
    if (omittedParts) Refused("Frames and reroutes cannot go inside an Expression");
    if (!StartGrab(label, true)) {
        Save(label);
        Redraw();
    }
}

// the nodes a "Collapse into Expression" from `node` takes: it and the formula nodes above it that only it uses
std::vector<uint32_t> FormulaTree(const dx5::Graph& g, uint32_t node)
{
    auto formula = [](const std::string& t) {
        return dx5::IsMathFamily(t) || t == "combine_xyz" || t == "separate_xyz" || t == "expr" ||
               t == "attr" || t == "random" || t == "index" || t == "id" || t == "position" ||
               t == "rotation" || t == "scale" || t == "opacity" || t == "count" || t == "time" || t == "seed";
    };
    std::vector<uint32_t> set = {node};
    for (bool grew = true; grew;) {
        grew = false;
        for (const dx5::Node& m : g.nodes) {
            if (std::find(set.begin(), set.end(), m.id) != set.end() || !formula(m.type)) continue;
            bool feedsSet = false, feedsOther = false;
            for (const dx5::Node& u : g.nodes)
                for (const dx5::InputSlot& s : u.inputs)
                    if (s.link.from == m.id) (std::find(set.begin(), set.end(), u.id) != set.end() ? feedsSet : feedsOther) = true;
            if (feedsSet && !feedsOther) set.push_back(m.id), grew = true;
        }
    }
    return set;
}

// right-click on a node: open it, copy a built-in group for yourself, ungroup, make a group, expand / collapse a
// formula, group, delete
void NodeMenu(POINT client, uint32_t node)
{
    const dx5::Node* n = G().Find(node);
    if (!n) return;
    enum { N_OPEN = 800, N_COPY, N_UNGROUP, N_MAKE, N_EXPAND, N_COLLAPSE, N_GROUP, N_DELETE, N_REMOVE_FROM_FRAME };
    const bool builtin = !n->body && dx5::FindDef(n->type) && dx5::FindDef(n->type)->group;
    const bool user = dx5::FindUserGroup(G(), n->type) != nullptr;
    const bool formula = dx5::IsMathFamily(n->type) || n->type == "combine_xyz" || n->type == "separate_xyz";
    std::vector<MenuItem> items;
    auto add = [&](const char* t, int id, const char* key = "") {
        MenuItem it;
        it.text = t, it.id = id, it.hint = key;
        items.push_back(it);
    };
    if (Openable(*n)) add("Open", N_OPEN, "Tab");
    if (builtin) add("Copy for Myself", N_COPY);
    if (user || n->body) add("Ungroup", N_UNGROUP);
    if (n->type == "expr") add("Make Group", N_MAKE), add("Expand Formula into Nodes", N_EXPAND);
    if (formula) add("Collapse into Expression", N_COLLAPSE);
    if (dx5::FrameOfNode(G(), n->key)) add("Remove from Frame", N_REMOVE_FROM_FRAME);
    add("Group", N_GROUP, "Ctrl+G");
    add("Delete", N_DELETE, "X");
    const int id = PickMenu(client, items, false);
    const dx5::Graph before = G();
    std::string name;
    bool ok = false;
    const char* what = "";
    if (id == N_OPEN) return OpenNode(node);
    if (id == N_REMOVE_FROM_FRAME) {
        const auto picked = PickedNodes();
        const bool inSelection = std::find(picked.begin(), picked.end(), node) != picked.end();
        const auto nodes = inSelection ? picked : std::vector<uint32_t>{node};
        std::vector<std::string> keys;
        for (uint32_t selected : nodes)
            if (const dx5::Node* target = G().Find(selected)) keys.push_back(target->key);
        if (dx5::RemoveFromFrame(G(), keys, inSelection ? g_win.parts : std::vector<uint32_t>{}))
            Save("remove from frame");
        return Redraw();
    }
    if (id == N_GROUP || id == N_DELETE) {
        g_win.selected = node;
        g_win.parts.clear();
        if (id == N_GROUP) return GroupPicked();
        return DeletePicked();
    }
    if (id == N_COPY) ok = dx5::CopyGroupForSelf(G(), node, &name), what = "copy group";
    else if (id == N_UNGROUP) ok = dx5::UngroupNode(G(), node), what = "ungroup";
    else if (id == N_MAKE) ok = dx5::ExpressionToGroup(G(), node, &name), what = "make group";
    else if (id == N_EXPAND) ok = dx5::ExpandExpression(G(), node), what = "expand formula";
    else if (id == N_COLLAPSE) ok = dx5::CollapseToExpression(G(), FormulaTree(G(), node)), what = "collapse formula";
    else return;
    if (!ok) {
        G() = before;
        return Refused(std::string(what) + ": not possible here");
    }
    Log("editor: %s%s%s", what, name.empty() ? "" : " ", name.c_str());
    Save(what);
    Redraw();
}

// a number that a drag can change (unwired, not a choice, a Float or Int)
bool Scrubbable(const dx5::Node& n, int input, int axis)
{
    const dx5::InputSlot& s = n.inputs[input];
    if (s.link.from) return false;
    if (axis >= 0) return !s.part[axis].from;  // a vector's row (Rack design 6.6)
    const dx5::InputDef* d = InDef(n, s.name);
    if (d && !d->choices.empty()) return false;
    return s.value.type == dx5::Type::Float || s.value.type == dx5::Type::Int;
}

// ---- the view: zoom, fit, a group's code ----
// The zoom set to z (kept in range), the world point under `about` staying under it.
void ZoomAt(POINT about, double z)
{
    z = std::clamp(z, kZoomMin, kZoomMax);
    if (z == g_win.zoom) return;
    if (g_win.edit) SetFocus(g_win.wnd);  // a value's box would stay where the value was
    const auto [wx, wy] = ToGraph(about);
    g_win.zoom = z;
    g_win.panX = about.x - wx * z, g_win.panY = about.y - kTabH - wy * z;
    Log("editor: zoom %.3f", z);
    Redraw();
}

// Home: every node in view (not larger than 1:1)
void FitAll()
{
    Session* s = g_win.s;
    if (!s || G().nodes.empty()) return;
    double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18;
    for (const dx5::Node& n : G().nodes) {
        x0 = std::min(x0, n.x), y0 = std::min(y0, n.y);
        x1 = std::max(x1, n.x + kNodeW), y1 = std::max(y1, n.y + WorldH(n));
    }
    const RECT c = CanvasRect();
    const double cw = std::max(1L, c.right - c.left - 60), ch = std::max(1L, c.bottom - c.top - 60);
    const double z = std::clamp(std::min({cw / std::max(1.0, x1 - x0), ch / std::max(1.0, y1 - y0), 1.0}), kZoomMin, kZoomMax);
    if (g_win.edit) SetFocus(g_win.wnd);
    g_win.zoom = z;
    g_win.panX = c.left + (c.right - c.left - (x1 - x0) * z) / 2 - x0 * z;
    g_win.panY = (c.bottom - c.top - (y1 - y0) * z) / 2 - y0 * z;
    Log("editor: zoom %.3f", z);
    Redraw();
}

// ---- the test script (ed::StartTestScript) ----
// One line a step, every 40 ms ("wait" holds the next back). Each step posts the messages a user's hand would make
// (the menus, drags and edit boxes run as they do for a user); the checks read the editor's own state, never the
// screen. Points are the window's client points; a node is named by its key ("dump" logs them).
//   size W H | zoom Z | fit | wait MS | hold ctrl|shift | release ctrl|shift | mark | log TEXT | dump | end
//   point X Y | point KEY title|body|op|value INPUT|out N|in INPUT    the cursor (the next steps use it)
//   down | up | click | dbl | rclick | move DX DY [STEPS]             at the cursor / from it (the button held)
//   release-capture                                                release the mouse and check that the editor recaptures it
//   key NAME (tab esc enter delete x a g z home up down left right back) | type TEXT | edit TEXT (the edit box)
//   menu-hover TEXT | menu-click TEXT | menu-point X Y (the first level's client point)
//   shot nodes|rack PATH | expect-file PATH | expect-part KEY INPUT AXIS FROMKEY|none
//   point KEY adapter-top INPUT | expect-popout KEY INPUT yes|no
//   expect-menu-levels N | expect-menu-hot TEXT|none | expect-no-menu
//   expect-value-boxes-aligned: all visible rack value boxes share the same left edge.
//   expect-title KEY TEXT | expect-title-color KEY REFERENCE
//   expect-const KEY INPUT TEXT | expect-link KEY INPUT TEXT ("name | value", "none", or "from KEY")
//   expect-value KEY INPUT.x|y|z NUMBER
//   expect-code-has TEXT | expect-code-lacks TEXT | expect-moved KEY (since mark) | expect-saves N | expect-saves-min N (since mark)
//   expect-macro-listed M|I|F3 N | expect-op KEY OP | expect-status [TEXT] (empty if omitted) | expect-node KEY
//   expect-not-moved KEY (since mark) | expect-at KEY (under the cursor) | expect-no-node KEY | expect-count N
//   alt-down: send a fresh WM_SYSKEYDOWN for Alt.
//   expect-alt-up-handled | expect-alt-up-passed: release Alt and check how the editor handles WM_SYSKEYUP.
//   expect-alt-suppressed yes|no: check whether an Alt release is pending suppression.
//   expect-frame-same-move FRAME KEY: check that the frame's bounds moved by the node's delta (since mark).
//   "last" is the key of the last node added from the menu or dropped from the Macros panel.
constexpr UINT_PTR kTestTimer = 3;
constexpr UINT kTestDragDone = WM_APP + 1;
struct TestRun {
    std::vector<std::string> lines;
    size_t next = 0;
    int checks = 0, failed = 0;
    bool closeAtEnd = false, ended = false, active = false;
    ULONGLONG waitUntil = 0;
    bool waitingForDrag = false;
    bool altUpHandled = false;
    POINT cursor{};
    bool down = false;
    std::map<std::string, std::pair<double, double>> marked;
    std::map<uint32_t, dx5::Box> markedFrames;
    int savesAtMark = 0;
};
TestRun g_test;
int g_testResult = -1;

bool Held(int vk)
{
    // The script owns the input state, including keys it has not pressed.
    return g_test.active ? g_testHeld.count(vk) != 0 : GetKeyState(vk) < 0;
}

std::vector<std::string> Words(const std::string& s)
{
    std::vector<std::string> w;
    std::istringstream in(s);
    for (std::string x; in >> x;) w.push_back(x);
    return w;
}
// the text after the first n words
std::string Rest(const std::string& line, int n)
{
    size_t p = 0;
    for (int i = 0; i < n; i++) {
        p = line.find_first_not_of(' ', p);
        p = line.find(' ', p);
        if (p == std::string::npos) return "";
    }
    p = line.find_first_not_of(' ', p);
    return p == std::string::npos ? "" : line.substr(p);
}

void Check(bool ok, const std::string& what)
{
    g_test.checks++;
    if (!ok) g_test.failed++;
    Log("editor test %s line %zu: %s", ok ? "ok  " : "FAIL", g_test.next, what.c_str());
}

const dx5::Node* NodeByKey(const std::string& key)
{
    return G().FindKey(key == "last" ? g_win.lastAddedKey : key);
}

POINT CursorInEditor()
{
    if (g_test.active) return g_test.cursor;
    POINT p{};
    GetCursorPos(&p);
    ScreenToClient(g_win.wnd, &p);
    return p;
}

LPARAM Pt(POINT p) { return MAKELPARAM((WORD)(short)p.x, (WORD)(short)p.y); }
WPARAM MouseKeys()
{
    WPARAM k = g_test.down ? MK_LBUTTON : 0;
    if (Held(VK_RBUTTON)) k |= MK_RBUTTON;
    if (Held(VK_CONTROL)) k |= MK_CONTROL;
    if (Held(VK_SHIFT)) k |= MK_SHIFT;
    return k;
}
// to the window that holds the mouse, as Windows does (a menu a press opened gets the release)
void PostMouse(UINT m, POINT p)
{
    HWND to = g_win.wnd;
    HWND cap = GetCapture();
    if (cap && cap != g_win.wnd && GetWindowThreadProcessId(cap, nullptr) == GetCurrentThreadId()) {
        ClientToScreen(g_win.wnd, &p);
        ScreenToClient(cap, &p);
        to = cap;
    }
    PostMessageW(to, m, MouseKeys(), Pt(p));
}

int KeyCode(const std::string& n)
{
    static const std::map<std::string, int> keys = {{"tab", VK_TAB},   {"esc", VK_ESCAPE}, {"enter", VK_RETURN}, {"delete", VK_DELETE},
                                                    {"home", VK_HOME},  {"up", VK_UP},      {"down", VK_DOWN},    {"left", VK_LEFT},
                                                    {"right", VK_RIGHT}, {"back", VK_BACK}};
    auto it = keys.find(n);
    if (it != keys.end()) return it->second;
    return n.size() == 1 ? std::toupper((unsigned char)n[0]) : 0;
}

// a menu item by its text: the deepest level that shows it; false if none
bool MenuItemPoint(const std::string& text, POINT* rootClient)
{
    if (!g_menu) return false;
    for (int i = (int)g_menu->levels.size() - 1; i >= 0; i--) {
        const MenuLevel& L = g_menu->levels[i];
        for (int k = 0; k < (int)L.shown.size(); k++) {
            if (L.items[L.shown[k]].text != text || L.rects[k].bottom <= L.rects[k].top) continue;
            POINT p = {(L.rects[k].left + L.rects[k].right) / 2, (L.rects[k].top + L.rects[k].bottom) / 2};
            ClientToScreen(L.wnd, &p);
            ScreenToClient(g_menu->levels[0].wnd, &p);
            *rootClient = p;
            return true;
        }
    }
    return false;
}

bool NodePoint(const std::vector<std::string>& w, POINT* p)
{
    const dx5::Node* n = NodeByKey(w[1]);
    if (!n) return false;
    const RECT r = NodeRect(*n);
    const std::string what = w.size() > 2 ? w[2] : "title";
    int axis = -1;  // "count.x": a vector input's row (Rack design 6.6)
    auto input = [&](std::string name) {
        if (dx5::PartName(name, nullptr, &axis)) name = name.substr(0, name.size() - 2);
        for (int k = 0; k < (int)n->inputs.size(); k++)
            if (n->inputs[k].name == name) return k;
        return -1;
    };
    if (what == "title") *p = {r.left + Z(40), r.top + Z(kTitleH) / 2};
    else if (what == "body") *p = {(r.left + r.right) / 2, (r.top + Z(kTitleH) + r.bottom) / 2};
    else if (what == "op" || (what == "from" && n->type == "pick")) {
        const RECT t = TextRect(*n);
        *p = {r.left + Z(kNodeW) * 3 / 4, (t.top + t.bottom) / 2};
    } else if (what == "value" && w.size() > 3 && input(w[3]) >= 0) {
        const RECT v = ValueRect(*n, input(w[3]), axis);
        *p = {(v.left + v.right) / 2, (v.top + v.bottom) / 2};
    } else if (what == "adapter-top" && w.size() > 3) {
        const int k = input(w[3]);
        if (axis >= 0 || !XyzAdapter(*n, k) || (!IsPopout(*n, k) && !HasPartPorts(*n, k))) return false;
        *p = AdapterTop(*n, k);
    } else if (what == "in" && w.size() > 3 && input(w[3]) >= 0) *p = axis >= 0 ? PartPort(*n, input(w[3]), axis) : InPort(*n, input(w[3]));
    else if (what == "out" && w.size() > 3) *p = OutPort(*n, std::atoi(w[3].c_str()));
    else return false;
    return true;
}

void TestEnd()
{
    g_test.ended = true, g_test.active = false;
    KillTimer(g_win.wnd, kTestTimer);
    g_testResult = g_test.failed;
    Log("editor test: %d checks, %d failed", g_test.checks, g_test.failed);
    Log("%s", g_test.failed ? "EDITOR TEST FAIL" : "EDITOR TEST PASS");
    if (g_test.closeAtEnd) PostMessageW(g_win.wnd, WM_CLOSE, 0, 0);
}

const dx5::Reroute* TestReroute(double n)
{
    const auto& reroutes = G().reroutes;
    if (n < 1 || n > reroutes.size() || std::floor(n) != n) return nullptr;
    return &reroutes[(size_t)n - 1];
}

bool TestMacroKind(const std::string& s, MacroKind* kind)
{
    if (s == "M") *kind = MacroKind::Float;
    else if (s == "I") *kind = MacroKind::Int;
    else if (s == "F3") *kind = MacroKind::Float3;
    else return false;
    return true;
}


int TestRackChain(const std::vector<dx5::RackChainV2>& model, const std::string& word)
{
    if (word == "merge") return model.empty() ? -1 : (int)model.size() - 1;
    int index = -1;
    const auto result = std::from_chars(word.data(), word.data() + word.size(), index);
    return result.ec == std::errc{} && result.ptr == word.data() + word.size() && index >= 0 &&
           index < (int)model.size() && !model[index].merge ? index : -1;
}

std::string TestRackKind(const dx5::RackUnit& unit)
{
    if (unit.kind == RackKind::Layers) return "layers";
    if (unit.kind == RackKind::Merge) return "merge";
    if (unit.kind == RackKind::Text) return "text";
    if (unit.name == "Pick Layer") return "pick_layer";
    if (unit.name == "Set Layer") return "set_layer";
    if (unit.name == "Set Block") return "set_block";
    const auto* n = G().Find(unit.node);
    return n ? n->type : "";
}

void TestRackStep(const std::string& line, const std::vector<std::string>& w)
{
    const auto model = dx5::RackModel(G());
    const std::string& cmd = w[0];
    if (w.size() < 2) return Check(false, "missing arguments: " + line);
    if (cmd == "expect-row-shade") {
        UpdateWindow(g_win.wnd);
        const int row = std::atoi(w[1].c_str());
        if (w.size() != 3 || (w[2] != "on" && w[2] != "off")) return Check(false, "expected: expect-row-shade ROW on|off");
        return Check(row >= 1 && row <= (int)g_win.rackShades.size() && g_win.rackShades[row - 1] == (w[2] == "on"), line);
    }
    const int chain = TestRackChain(model, w[1]);
    if (chain < 0) return Check(false, "no such rack: " + line);
    const auto& units = model[chain].units;
    if (cmd == "expect-units") {
        std::string kinds;
        for (const auto& unit : units) kinds += (kinds.empty() ? "" : " ") + TestRackKind(unit);
        return Check(kinds == Rest(line, 2), line + " (it is " + kinds + ")");
    }
    if (w.size() < 3) return Check(false, "missing unit: " + line);
    const int part = std::atoi(w[2].c_str());
    if (part < 0 || part >= (int)units.size()) return Check(false, "no such unit: " + line);
    if (cmd == "expect-layer-preview") {
        const auto result = dx5::Evaluate(G(), RackCtx());
        std::string layers;
        for (const auto& e : result.elements) layers += (layers.empty() ? "" : " ") + std::to_string(e.source + 1);
        return Check(layers == Rest(line, 3), line + " (it is " + layers + ")");
    }
    const bool changeChain = RackChainIndex(model) != chain;
    const bool savedLayers = g_win.rackSelectedLayers;
    const int savedChain = g_win.rackChain, savedScroll = g_win.rackScroll;
    const uint32_t savedSelection = g_win.rackSelected;
    const bool assertion = cmd == "expect-summary" || cmd == "expect-override" || cmd == "expect-body";
    if (g_win.view != View::Rack) SetView(View::Rack);
    UpdateWindow(g_win.wnd);
    auto center = [](RECT r) -> POINT { return {(r.left + r.right) / 2, (r.top + r.bottom) / 2}; };
    if (changeChain) {
        const auto hit = std::find_if(g_win.rackHits.begin(), g_win.rackHits.end(), [&](const RackHit& h) {
            return h.part == chain && (h.what == SHit::Chain || h.what == SHit::MergeChain);
        });
        if (hit == g_win.rackHits.end()) return Check(false, "no chain hit: " + line);
        const POINT p = center(hit->r);
        SendMessageW(g_win.wnd, WM_LBUTTONDOWN, MK_LBUTTON, Pt(p));
        SendMessageW(g_win.wnd, WM_LBUTTONUP, 0, Pt(p));
        UpdateWindow(g_win.wnd);
    }
    if (assertion) {
        const std::string expected = Rest(line, 3);
        std::string actual;
        for (const RackHit& hit : g_win.rackHits) {
            if (hit.part != part) continue;
            if ((cmd == "expect-summary" && (hit.what == SHit::Selection || hit.what == SHit::SelectionNodes)) ||
                (cmd == "expect-override" && hit.what == SHit::Override) ||
                (cmd == "expect-body" && hit.what == SHit::Code)) {
                actual += (actual.empty() ? "" : "\n") + hit.text;
            }
        }
        if (changeChain) {
            g_win.rackChain = savedChain, g_win.rackScroll = savedScroll, g_win.rackSelected = savedSelection;
            g_win.rackSelectedLayers = savedLayers;
            Redraw();
        }
        return Check(cmd == "expect-body" ? actual.find(expected) != std::string::npos : actual == expected,
                     line + " (it is " + actual + ")");
    }
    const SHit what = cmd == "rack-open" ? SHit::OpenBody : SHit::PartTitle;
    const auto from = std::find_if(g_win.rackHits.begin(), g_win.rackHits.end(),
                                   [&](const RackHit& h) { return h.part == part && h.what == what; });
    if (from == g_win.rackHits.end()) return Check(false, "no unit hit: " + line);
    const POINT start = center(from->r);
    if (!In(CanvasRect(), start)) return Check(false, "unit outside the rack viewport: " + line);
    if (cmd != "rack-drag") {
        SendMessageW(g_win.wnd, WM_LBUTTONDOWN, MK_LBUTTON, Pt(start));
        SendMessageW(g_win.wnd, WM_LBUTTONUP, 0, Pt(start));
        UpdateWindow(g_win.wnd);
        return;
    }
    if (w.size() != 4) return Check(false, "expected: rack-drag CHAIN FROM TO");
    const int to = std::atoi(w[3].c_str());
    const auto gap = std::find_if(g_win.rackHits.begin(), g_win.rackHits.end(),
                                  [&](const RackHit& h) { return h.part == to && h.what == SHit::DropGap; });
    if (gap == g_win.rackHits.end()) return Check(false, "no gap: " + line);
    const POINT end{start.x, gap->r.top};
    if (!In(CanvasRect(), end)) return Check(false, "gap outside the rack viewport: " + line);
    SendMessageW(g_win.wnd, WM_LBUTTONDOWN, MK_LBUTTON, Pt(start));
    SendMessageW(g_win.wnd, WM_MOUSEMOVE, MK_LBUTTON, Pt(end));
    UpdateWindow(g_win.wnd);
    const int expected = dx5::RackCanDrop(G(), chain, part, to) ? to : -1;
    Check(g_win.rackDropLine == expected, line + " (insertion line)");
    SendMessageW(g_win.wnd, WM_LBUTTONUP, 0, Pt(end));
    UpdateWindow(g_win.wnd);
}

void TestStep(const std::string& line)
{
    const std::vector<std::string> w = Words(line);
    if (w.empty() || w[0][0] == '#') return;
    const std::string& c = w[0];
    Session* s = g_win.s;
    auto num = [&](size_t i) { return i < w.size() ? std::atof(w[i].c_str()) : 0.0; };
    if (c == "size") {
        RECT r = {0, 0, (int)num(1), (int)num(2)};
        AdjustWindowRect(&r, (DWORD)GetWindowLongPtrW(g_win.wnd, GWL_STYLE), FALSE);
        SetWindowPos(g_win.wnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    } else if (c == "zoom") {
        const RECT cr = CanvasRect();
        ZoomAt({(cr.left + cr.right) / 2, (cr.top + cr.bottom) / 2}, num(1));
    } else if (c == "fit") {
        FitAll();
    } else if (c == "shot") {
        if (w.size() < 3 || (w[1] != "nodes" && w[1] != "rack")) return Check(false, "expected: shot nodes|rack PATH");
        const bool rack = w[1] == "rack";
        const View view = rack ? View::Rack : View::Nodes;
        if (g_win.view != view) SetView(view);  // SetView ends a rack drag: a shot in the same view keeps it
        Check(EditorShot(W(Rest(line, 2)), rack ? 1 : 0), line);
    } else if (c == "expect-file") {
        std::error_code error;
        const auto size = std::filesystem::file_size(W(Rest(line, 1)), error);
        Check(!error && size > 0, line);
    } else if (c == "expect-socket-y") {
        if (w.size() != 7 || (w[4] != "above" && w[4] != "same") ||
            (w[2] != "in" && w[2] != "out") || (w[5] != "in" && w[5] != "out"))
            return Check(false, "expected: expect-socket-y NODE in|out SOCKET above|same in|out SOCKET");
        POINT a{}, b{};
        if (!NodePoint({"point", w[1], w[2], w[3]}, &a) || !NodePoint({"point", w[1], w[5], w[6]}, &b))
            return Check(false, "no such socket: " + line);
        Check(w[4] == "above" ? a.y < b.y : a.y == b.y,
              line + " (y: " + std::to_string(a.y) + ", " + std::to_string(b.y) + ")");
    } else if (c == "wait") {
        g_test.waitUntil = GetTickCount64() + (ULONGLONG)num(1);
    } else if (c == "hold" || c == "release") {
        const std::string key = w.size() > 1 ? w[1] : "";
        const int vk = key == "shift" ? VK_SHIFT : key == "alt" ? VK_MENU : VK_CONTROL;
        if (c == "hold") g_testHeld.insert(vk);
        else g_testHeld.erase(vk);
    } else if (c == "alt-down") {
        g_testHeld.insert(VK_MENU);
        SendMessageW(g_win.wnd, WM_SYSKEYDOWN, VK_MENU, 1);  // initial press, bit 30 clear
    } else if (c == "expect-alt-up-handled" || c == "expect-alt-up-passed") {
        g_testHeld.erase(VK_MENU);
        g_test.altUpHandled = false;
        SendMessageW(g_win.wnd, WM_SYSKEYUP, VK_MENU, 0);
        Check(g_test.altUpHandled == (c == "expect-alt-up-handled"), line);
    } else if (c == "expect-alt-suppressed") {
        if (w.size() != 2 || (w[1] != "yes" && w[1] != "no"))
            return Check(false, "expected: expect-alt-suppressed yes|no");
        Check(g_win.suppressMoveAltUp == (w[1] == "yes"), line);
    } else if (c == "expect-system-shift-ignored") {
        std::array<BYTE, 256> saved{};
        if (!GetKeyboardState(saved.data())) return Check(false, "GetKeyboardState failed");
        auto ambient = saved;
        ambient[VK_SHIFT] |= 0x80;
        ambient[VK_LSHIFT] |= 0x80;
        if (!SetKeyboardState(ambient.data())) return Check(false, "SetKeyboardState failed");
        std::array<BYTE, 256> actual{};
        const bool ignored = GetKeyboardState(actual.data()) && (actual[VK_SHIFT] & 0x80) && !Held(VK_SHIFT);
        const bool restored = SetKeyboardState(saved.data()) != FALSE;
        Check(ignored && restored, line);
    } else if (c == "mark") {
        g_test.marked.clear();
        for (const dx5::Node& n : G().nodes) g_test.marked[n.key] = {n.x, n.y};
        g_test.markedFrames.clear();
        const auto layout = FrameLay();
        for (const dx5::Frame& f : G().frames) g_test.markedFrames[f.id] = dx5::FrameBox(G(), f.id, layout);
        g_test.savesAtMark = g_win.saves;
    } else if (c == "log") {
        Log("editor test: %s", Rest(line, 1).c_str());
    } else if (c == "dump") {
        for (const dx5::Node& n : G().nodes) {
            const RECT r = NodeRect(n);
            Log("editor test: node %s (%s) at (%ld, %ld)-(%ld, %ld)", n.key.c_str(), n.type.c_str(), r.left, r.top, r.right, r.bottom);
        }
    } else if (c == "end") {
        TestEnd();
    } else if (c == "point" && w.size() >= 3 && w[1] == "rack") {
        static const std::map<std::string, SHit> kinds = {
            {"chain", SHit::Chain}, {"newchain", SHit::NewChain}, {"merge", SHit::MergeChain}, {"addend", SHit::AddEnd},
            {"title", SHit::PartTitle}, {"add", SHit::PartAdd}, {"open", SHit::OpenBody}, {"body", SHit::Code},
            {"order", SHit::Order}, {"start", SHit::LayerStart}, {"addrow", SHit::LayerAddRow},
            {"selection", SHit::Selection}, {"addcondition", SHit::ConditionAdd},
            {"value", SHit::Value}, {"expr", SHit::Expr}, {"addlane", SHit::AddLane}
        };
        UpdateWindow(g_win.wnd);
        const bool partWord = w[2] == "part" && w.size() >= 5;
        const std::string what = partWord ? w[4] : w[2];
        const int index = partWord || w[2] == "chain" ? (w.size() > 3 ? (int)num(3) : -1) : -1;
        SHit kind = SHit::Value;
        int row = -1;
        std::string input;
        if (what == "row" && w.size() >= 7) {
            row = (int)num(5);
            kind = w[6] == "layer" ? SHit::LayerRowLayer : w[6] == "remove" ? SHit::LayerRemoveRow : SHit::LayerRowN;
        } else if (what == "removelane" && w.size() >= 6) {
            row = (int)num(5);
            kind = SHit::RemoveLane;
        } else if (kinds.count(what)) {
            kind = kinds.at(what);
            if ((what == "value" || what == "expr") && w.size() > 5) input = w[5];
        } else {
            return Check(false, "no such point: " + line);
        }
        int axis = -1;
        if (dx5::PartName(input, nullptr, &axis)) input.resize(input.size() - 2);
        const dx5::Node* titleNode = nullptr;
        if (!partWord && what == "title" && w.size() == 4) {
            titleNode = NodeByKey(w[3]);
            if (!titleNode) return Check(false, "no such node: " + line);
        }
        const RackHit* found = nullptr;
        for (const RackHit& sh : g_win.rackHits) {
            if (titleNode && (sh.node != titleNode->id || sh.row == 1)) continue;
            if (sh.what != kind || (index >= 0 && kind != SHit::AddEnd && sh.part != index) || (row >= 0 && sh.row != row)) continue;
            if (!input.empty()) {
                const dx5::Node* n = G().Find(sh.node);
                if (!n || sh.input < 0 || n->inputs[sh.input].name != input || sh.axis != axis) continue;
            }
            found = &sh;
        }
        if (!found) return Check(false, "no such point: " + line);
        g_test.cursor = {(found->r.left + found->r.right) / 2, (found->r.top + found->r.bottom) / 2};
        PostMouse(WM_MOUSEMOVE, g_test.cursor);
    } else if (c == "point" && w.size() >= 4 && w[1] == "macro") {
        // point macro M|I|F3 K: the Macros panel's row of that macro (as last painted)
        MacroKind kind;
        if (!TestMacroKind(w[2], &kind)) return Check(false, "no such point: " + line);
        const int k = (int)num(3) - 1;
        int row = -1;
        for (size_t i = 0; i < g_win.macroRows.size(); i++)
            if (!g_win.macroRows[i].header && g_win.macroRows[i].kind == kind && g_win.macroRows[i].k == k) row = (int)i;
        if (row < 0) return Check(false, "no such point: " + line);
        const RECT r = MacroRow(row);
        g_test.cursor = {r.left + 40, (r.top + r.bottom) / 2};
        PostMouse(WM_MOUSEMOVE, g_test.cursor);
    } else if (c == "rack-select" || c == "rack-drag" || c == "rack-open" || c == "expect-units" ||
               c == "expect-summary" || c == "expect-row-shade" || c == "expect-override" || c == "expect-layer-preview" || c == "expect-body") {
        TestRackStep(line, w);
    } else if (c == "expect-value-boxes-aligned") {
        UpdateWindow(g_win.wnd);
        const RECT viewport = CanvasRect();
        size_t count = 0;
        LONG left = 0;
        bool aligned = true;
        for (const RECT& box : g_win.rackValueBoxes) {
            RECT visible;
            if (!IntersectRect(&visible, &box, &viewport)) continue;
            if (count++ == 0) left = box.left;
            else aligned &= box.left == left;
        }
        Check(g_win.view == View::Rack && count >= 2 && aligned, line + " (" + std::to_string(count) + " visible boxes)");
    } else if (c == "expect-rack-message") {
        if (g_win.view != View::Rack) SetView(View::Rack);
        UpdateWindow(g_win.wnd);
        Check(g_win.rackMessage == Rest(line, 1), line + " (it is " + g_win.rackMessage + ")");
    } else if (c == "expect-chains") {
        std::string names;
        const auto model = dx5::RackModel(G());
        for (int k = 0; k < (int)model.size(); ++k) {
            if (model[k].merge && g_win.rackChain >= 0) continue;
            names += (k ? " | " : "") + std::string(k == RackChainIndex(model) ? "*" : "") + model[k].name;
        }
        Check(names == Rest(line, 1), line + " (it is " + names + ")");
    } else if (c == "expect-macro-value") {
        // expect-macro-value M|I|F3 K VALUE: the value last reported to the editor
        MacroKind kind;
        const int k = w.size() > 2 ? (int)num(2) - 1 : -1;
        std::string t = "(no macro)";
        if (w.size() > 1 && TestMacroKind(w[1], &kind) && g_win.macros.Knows(kind, k)) {
            const auto& a = g_win.macros.At(kind, k);
            t = NumText(a[0]);
            if (dx5::IsMacro3(kind)) t += ", " + NumText(a[1]) + ", " + NumText(a[2]);
        }
        Check(t == Rest(line, 3), line + " (it is " + t + ")");
    } else if (c == "point" && w.size() >= 3 && w[1] == "frame-title") {
        const auto& frames = G().frames;
        const std::string name = Rest(line, 2);
        const auto f = std::find_if(frames.rbegin(), frames.rend(), [&](const dx5::Frame& frame) { return frame.name == name; });
        if (f == frames.rend()) return Check(false, "no such point: " + line);
        const auto layout = FrameLay();
        const RECT r = FrameTitleRect(FrameRect(f->id, layout), layout);
        g_test.cursor = {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
        PostMouse(WM_MOUSEMOVE, g_test.cursor);
    } else if (c == "point" && w.size() >= 3 && w[1] == "reroute") {
        const dx5::Reroute* r = TestReroute(num(2));
        if (!r) return Check(false, "no such point: " + line);
        g_test.cursor = ToScreen({r->x, r->y});
        PostMouse(WM_MOUSEMOVE, g_test.cursor);
    } else if (c == "point") {
        POINT p{};
        if (w.size() >= 3 && std::isdigit((unsigned char)w[1][0])) p = {(long)num(1), (long)num(2)};
        else if (w.size() < 2 || !NodePoint(w, &p)) return Check(false, "no such point: " + line);
        g_test.cursor = p;
        PostMouse(WM_MOUSEMOVE, p);
    } else if (c == "down") {
        g_test.down = true;
        g_testHeld.insert(VK_LBUTTON);
        PostMouse(WM_LBUTTONDOWN, g_test.cursor);
    } else if (c == "up") {
        g_test.down = false;
        g_testHeld.erase(VK_LBUTTON);
        PostMouse(WM_LBUTTONUP, g_test.cursor);
    } else if (c == "click") {
        // the release is the next step: it goes to whatever the press opened (a menu holds the mouse then)
        g_test.down = true;
        g_testHeld.insert(VK_LBUTTON);
        PostMouse(WM_LBUTTONDOWN, g_test.cursor);
        g_test.lines.insert(g_test.lines.begin() + (long)g_test.next, "up");
    } else if (c == "dbl") {
        g_test.down = true;
        g_testHeld.insert(VK_LBUTTON);
        PostMouse(WM_LBUTTONDBLCLK, g_test.cursor);  // what Windows sends for a second quick press
    } else if (c == "rdown" || c == "rup" || c == "rclick") {
        if (c != "rup") {
            g_testHeld.insert(VK_RBUTTON);
            PostMouse(WM_RBUTTONDOWN, g_test.cursor);
        }
        if (c != "rdown") {
            g_testHeld.erase(VK_RBUTTON);
            PostMouse(WM_RBUTTONUP, g_test.cursor);
        }
    } else if (c == "release-capture") {
        const bool released = ReleaseCapture() != FALSE;
        Check(released && GetCapture() == g_win.wnd, line + " (editor recaptures the mouse)");
    } else if (c == "move") {
        const int steps = std::max(1, (int)num(3));
        const POINT from = g_test.cursor;
        for (int i = 1; i <= steps; i++) {
            const POINT p = {from.x + (long)std::lround(num(1) * i / steps), from.y + (long)std::lround(num(2) * i / steps)};
            PostMouse(WM_MOUSEMOVE, p);
            g_test.cursor = p;
        }
    } else if (c == "drag") {
        // "drag dx dy ms": post moves from another thread, with a pause between them so AE's main loop can go idle.
        // Sleep can overshoot, so a message queued after the last move tells the script when to resume.
        const POINT from = g_test.cursor;
        const long dx = (long)num(1), dy = (long)num(2);
        const int ms = std::max(8, (int)num(3)), steps = ms / 8;
        const HWND to = g_win.wnd;
        const WPARAM keys = MouseKeys();
        g_test.waitingForDrag = true;
        std::thread([=] {
            for (int i = 1; i <= steps; i++) {
                Sleep(8);
                const POINT p = {from.x + dx * i / steps, from.y + dy * i / steps};
                PostMessageW(to, WM_MOUSEMOVE, keys, Pt(p));
            }
            PostMessageW(to, kTestDragDone, 0, 0);
        }).detach();
        g_test.cursor = {from.x + dx, from.y + dy};
        Log("editor test: drag %ld %ld over %d ms (%d moves)", dx, dy, ms, steps);
    } else if (c == "key") {
        const int vk = w.size() > 1 ? KeyCode(w[1]) : 0;
        PostMessageW(g_win.wnd, WM_KEYDOWN, (WPARAM)vk, 0);
        PostMessageW(g_win.wnd, WM_KEYUP, (WPARAM)vk, 0);
    } else if (c == "type") {
        for (char ch : Rest(line, 1)) PostMessageW(g_win.wnd, WM_CHAR, (WPARAM)(unsigned char)ch, 0);
    } else if (c == "edit") {
        if (!g_win.edit) return Check(false, "no edit box for: " + line);
        SetWindowTextW(g_win.edit, W(Rest(line, 1)).c_str());
        PostMessageW(g_win.edit, WM_KEYDOWN, VK_RETURN, 0);
    } else if (c == "menu-hover" || c == "menu-click") {
        POINT p{};
        if (!MenuItemPoint(Rest(line, 1), &p)) return Check(false, "no menu item: " + Rest(line, 1));
        PostMessageW(g_menu->levels[0].wnd, WM_MOUSEMOVE, 0, Pt(p));
        if (c == "menu-click") {
            PostMessageW(g_menu->levels[0].wnd, WM_LBUTTONDOWN, MK_LBUTTON, Pt(p));
            PostMessageW(g_menu->levels[0].wnd, WM_LBUTTONUP, 0, Pt(p));
        }
    } else if (c == "menu-point") {
        if (!g_menu) return Check(false, "no menu for: " + line);
        PostMessageW(g_menu->levels[0].wnd, WM_MOUSEMOVE, 0, Pt({(long)num(1), (long)num(2)}));
    } else if (c == "expect-menu-item") {
        if (w.size() < 3 || (w.back() != "yes" && w.back() != "no") || !g_menu)
            return Check(false, "expected an open menu and expect-menu-item TEXT yes|no");
        const std::string arg = Rest(line, 1);
        const std::string label = arg.substr(0, arg.size() - w.back().size() - 1);
        const MenuLevel& L = g_menu->levels.back();
        const bool has = std::any_of(L.shown.begin(), L.shown.end(), [&](int i) { return L.items[i].text == label; });
        Check(has == (w.back() == "yes"), line + (has ? " (present)" : " (absent)"));
    } else if (c == "expect-menu-levels") {
        Check(g_menu && (int)g_menu->levels.size() == (int)num(1),
              line + " (it has " + std::to_string(g_menu ? (int)g_menu->levels.size() : 0) + ")");
    } else if (c == "expect-menu-hot") {
        std::string hot = "none";
        if (g_menu) {
            const MenuLevel& L = g_menu->levels.back();
            if (L.hot >= 0) hot = L.items[L.shown[L.hot]].text;
        }
        Check(g_menu && hot == Rest(line, 1),
              line + " (it is " + hot + (g_menu ? ", search: " + g_menu->filter : "") + ")");
    } else if (c == "expect-no-menu") {
        Check(!g_menu, line);
    } else if (c == "expect-frame" || c == "expect-no-frame") {
        const std::string args = Rest(line, 1);
        const auto& frames = G().frames;
        const bool found = std::any_of(frames.begin(), frames.end(), [&](const dx5::Frame& frame) {
            if (c == "expect-no-frame") return frame.name == args;
            if (args != frame.name && args.compare(0, frame.name.size() + 1, frame.name + " ") != 0) return false;
            auto keys = Words(args.substr(frame.name.size()));
            auto members = frame.nodes;
            std::sort(keys.begin(), keys.end());
            std::sort(members.begin(), members.end());
            return keys == members;
        });
        Check(found == (c == "expect-frame"), line);
    } else if (c == "expect-attach-target") {
        const dx5::Frame* frame = G().FindFrame(HighlightedFrame());
        Check(Rest(line, 1) == (frame ? frame->name : "none"), line);
    } else if (c == "expect-frame-picked") {
        if (w.size() != 3 || (w[2] != "yes" && w[2] != "no"))
            return Check(false, "expected: expect-frame-picked NAME yes|no");
        const auto& frames = G().frames;
        const auto f = std::find_if(frames.rbegin(), frames.rend(), [&](const dx5::Frame& frame) { return frame.name == w[1]; });
        Check(f != frames.rend() && PartPicked(f->id) == (w[2] == "yes"), line);
    } else if (c == "expect-frame-order") {
        std::vector<std::string> names;
        for (const dx5::Frame* f : dx5::FramesInDrawOrder(G())) names.push_back(f->name);
        Check(std::vector<std::string>(w.begin() + 1, w.end()) == names, line);
    } else if (c == "expect-reroute-pos") {
        const dx5::Reroute* r = w.size() == 4 ? TestReroute(num(1)) : nullptr;
        Check(r && std::abs(r->x - num(2)) < 1e-8 && std::abs(r->y - num(3)) < 1e-8, line);
    } else if (c == "expect-reroutes") {
        const size_t count = G().reroutes.size();
        Check(w.size() == 2 && count == num(1), line + " (it is " + std::to_string(count) + ")");
    } else if (c == "expect-via") {
        if (w.size() != 4 || (w[3] != "yes" && w[3] != "no"))
            return Check(false, "expected: expect-via KEY INPUT yes|no");
        const dx5::Node* n = NodeByKey(w[1]);
        std::string input = w[2];
        int axis = -1;
        if (dx5::PartName(input, nullptr, &axis)) input.resize(input.size() - 2);
        const dx5::InputSlot* in = n ? n->In(input) : nullptr;
        Check(in && ((axis < 0 ? in->link : in->part[axis]).via != 0) == (w[3] == "yes"), line);
    } else if (c == "expect-node") {
        Check(NodeByKey(w.size() > 1 ? w[1] : "") != nullptr, line);
    } else if (c == "expect-no-node") {
        Check(w.size() == 2 && !NodeByKey(w[1]), line);
    } else if (c == "expect-at") {
        const dx5::Node* n = w.size() == 2 ? NodeByKey(w[1]) : nullptr;
        Check(n && In(NodeRect(*n), g_test.cursor), line);
    } else if (c == "expect-count") {
        const size_t n = G().nodes.size();
        Check(w.size() == 2 && n == num(1), line + " (it is " + std::to_string(n) + ")");
    } else if (c == "expect-title") {
        const dx5::Node* n = w.size() > 1 ? NodeByKey(w[1]) : nullptr;
        const std::string t = n ? NodeTitle(G(), *n) : "(no node)";
        Check(t == Rest(line, 2), line + " (it is " + t + ")");
    } else if (c == "expect-title-color") {
        const dx5::Node* n = w.size() == 3 ? NodeByKey(w[1]) : nullptr;
        const dx5::Node* reference = w.size() == 3 ? NodeByKey(w[2]) : nullptr;
        Check(n && reference && TitleColor(*n) == TitleColor(*reference), line);
    } else if (c == "expect-const" || c == "expect-link" || c == "expect-value") {
        const dx5::Node* n = w.size() > 2 ? NodeByKey(w[1]) : nullptr;
        std::string base = w.size() > 2 ? w[2] : "";
        int axis = -1;
        if (dx5::PartName(base, nullptr, &axis)) base = base.substr(0, base.size() - 2);  // a vector's row
        const dx5::InputSlot* in0 = n ? n->In(base) : nullptr;
        if (c == "expect-value") {
            if (w.size() != 4 || !in0 || axis < 0 ||
                !VecRows(*n, (int)(in0 - n->inputs.data())) || axis >= VecDims(*n, (int)(in0 - n->inputs.data())))
                return Check(false, line + " (no component row)");
            const double actual = Component(*in0, axis);
            Check(std::abs(actual - num(3)) < 1e-9, line + " (it is " + dx5::Num(actual) + ")");
            return;
        }
        dx5::InputSlot row;
        if (in0) row = *in0;
        if (in0 && axis >= 0) row.link = in0->part[axis], row.value = dx5::Value::F(Component(*in0, axis));
        const dx5::InputSlot* in = in0 ? &row : nullptr;
        std::string t = "(no input)";
        if (in && c == "expect-const") t = axis >= 0 ? ComponentText(*in0, axis) : ConstText(*n, *in);
        if (in && c == "expect-link" && w.size() == 4 && w[3] == "none") {
            Check(!in->link.from, line);
            return;
        }
        if (in && c == "expect-link" && w.size() == 5 && w[3] == "from") {
            const dx5::Node* source = NodeByKey(w[4]);
            Check(source && in->link.from == source->id, line);
            return;
        }
        if (in && c == "expect-link") {
            const LinkShow ls = LinkShown(G(), *in);
            t = ls.name + " | " + ls.value;
        }
        Check(t == Rest(line, 3), line + " (it is " + t + ")");
    } else if (c == "expect-part") {
        int axis = -1;
        if (w.size() != 5 || w[3].size() != 1 || !dx5::PartName(w[2] + "." + w[3], nullptr, &axis))
            return Check(false, "expected: expect-part KEY INPUT x|y|z FROMKEY");
        const dx5::Node* n = NodeByKey(w[1]);
        const dx5::InputSlot* in = n ? n->In(w[2]) : nullptr;
        const dx5::Node* from = in ? G().Find(in->part[axis].from) : nullptr;
        const bool matches = in && (w[4] == "none" ? !in->part[axis].from : from && from->key == w[4]);
        Check(matches, line + " (it is " + (from ? from->key : "(no wire)") + ")");
    } else if (c == "expect-popout") {
        if (w.size() != 4 || (w[3] != "yes" && w[3] != "no"))
            return Check(false, "expected: expect-popout KEY INPUT yes|no");
        const dx5::Node* n = NodeByKey(w[1]);
        const dx5::InputSlot* in = n ? n->In(w[2]) : nullptr;
        const std::string t = !in ? "(no input)" : IsPopout(*n, (int)(in - n->inputs.data())) ? "yes" : "no";
        Check(t == w[3], line + " (it is " + t + ")");
    } else if (c == "expect-adapter") {
        const dx5::Node* n = w.size() > 3 ? NodeByKey(w[1]) : nullptr;
        const dx5::InputSlot* in = n ? n->In(w[2]) : nullptr;
        const std::string t = !in ? "(no input)" : dx5::HasAdapter(*in) ? "yes" : "no";
        Check(t == (w.size() > 3 ? w[3] : ""), line + " (it is " + t + ")");
    } else if (c == "expect-code-has" || c == "expect-code-lacks") {
        const std::string code = s ? dx5::GraphToCode(s->graph) : "";
        const bool has = code.find(Rest(line, 1)) != std::string::npos;
        Check(c == "expect-code-has" ? has : !has, line);
        if (c == "expect-code-has" ? !has : has) Log("editor test: the code is:\n%s", code.c_str());
    } else if (c == "expect-frame-same-move") {
        if (w.size() != 3) return Check(false, "expected: expect-frame-same-move FRAME KEY");
        const auto& frames = G().frames;
        const auto f = std::find_if(frames.rbegin(), frames.rend(), [&](const dx5::Frame& frame) { return frame.name == w[1]; });
        const dx5::Node* n = NodeByKey(w[2]);
        const auto nm = n ? g_test.marked.find(n->key) : g_test.marked.end();
        const auto fm = f != frames.rend() ? g_test.markedFrames.find(f->id) : g_test.markedFrames.end();
        if (nm == g_test.marked.end() || fm == g_test.markedFrames.end()) return Check(false, "no marked position: " + line);
        const dx5::Box before = fm->second, after = dx5::FrameBox(G(), f->id, FrameLay());
        const double dx = n->x - nm->second.first, dy = n->y - nm->second.second;
        Check(std::abs(after.l - before.l - dx) < 1e-8 && std::abs(after.r - before.r - dx) < 1e-8 &&
              std::abs(after.t - before.t - dy) < 1e-8 && std::abs(after.b - before.b - dy) < 1e-8, line);
    } else if (c == "expect-same-move") {
        const dx5::Node* a = w.size() == 3 ? NodeByKey(w[1]) : nullptr;
        const dx5::Node* b = w.size() == 3 ? NodeByKey(w[2]) : nullptr;
        const auto ma = a ? g_test.marked.find(a->key) : g_test.marked.end();
        const auto mb = b ? g_test.marked.find(b->key) : g_test.marked.end();
        Check(ma != g_test.marked.end() && mb != g_test.marked.end() &&
              std::abs((a->x - ma->second.first) - (b->x - mb->second.first)) < 1e-8 &&
              std::abs((a->y - ma->second.second) - (b->y - mb->second.second)) < 1e-8, line);
    } else if (c == "expect-moved" || c == "expect-not-moved") {
        const dx5::Node* n = w.size() > 1 ? NodeByKey(w[1]) : nullptr;
        auto it = n ? g_test.marked.find(n->key) : g_test.marked.end();
        const bool marked = it != g_test.marked.end();
        const bool moved = marked && (n->x != it->second.first || n->y != it->second.second);
        char b[128] = "(no marked position)";
        if (marked)
            snprintf(b, sizeof(b), "(%.1f, %.1f) -> (%.1f, %.1f)", it->second.first, it->second.second, n->x, n->y);
        Check(marked && moved == (c == "expect-moved"), line + " " + b);
    } else if (c == "expect-saves" || c == "expect-saves-min") {
        const int n = g_win.saves - g_test.savesAtMark;
        Check(c == "expect-saves" ? n == (int)num(1) : n >= (int)num(1), line + " (" + std::to_string(n) + ")");
    } else if (c == "expect-macro-listed") {
        MacroKind kind;
        if (w.size() < 3 || !TestMacroKind(w[1], &kind)) return Check(false, line);
        const int k = (int)num(2) - 1;
        bool listed = false;
        for (const MacroRowInfo& r : g_win.macroRows) listed |= !r.header && !r.unused && r.kind == kind && r.k == k;
        Check(listed, line);
    } else if (c == "expect-op") {
        const dx5::Node* n = w.size() > 1 ? NodeByKey(w[1]) : nullptr;
        Check(n && w.size() > 2 && n->text == w[2], line + " (it is " + (n ? n->text : "no node") + ")");
    } else if (c == "expect-status") {
        const std::string expected = Rest(line, 1);
        const std::string status = NodeStatus();
        const bool matches = expected.empty() ? status.empty() : status.find(expected) != std::string::npos;
        Check(matches, line + " (it is " + status + ")");
    } else {
        Check(false, "unknown step: " + line);
    }
}

void TestTick()
{
    if (!g_test.active || g_test.ended || g_test.waitingForDrag) return;
    if (GetTickCount64() < g_test.waitUntil) return;
    if (g_test.next >= g_test.lines.size()) return TestEnd();
    const std::string line = g_test.lines[g_test.next++];
    TestStep(line);
}

// ---- the window ----
LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    Session* s = g_win.s;
    switch (m) {
    case kTestDragDone:
        g_test.waitingForDrag = false;
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, std::max(1L, r.right), std::max(1L, r.bottom));
        HGDIOBJ old = SelectObject(mem, bmp);
        Paint(mem, r);
        BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (w == kProblemTimer && s) {
            // the problems the render reported for this very graph (an older revision's are not shown)
            std::vector<std::string> p;
            if (!Problems(s->target.origin, s->graph.revision, &p)) p = g_win.problems;
            if (p != g_win.problems) g_win.problems = p, Redraw();
            // the macros' values the last render read (shown on Macro nodes and where a macro is wired)
            MacroSnapshot macros;
            if (MacroValues(s->target.origin, &macros) &&
                (macros.known != g_win.macros.known || macros.values != g_win.macros.values)) {
                g_win.macros = macros;
                Redraw();
            }
        } else if (w == kTestTimer) {
            TestTick();
        }
        return 0;
    case WM_SIZE:
        LayoutCode();
        Redraw();
        return 0;
    case WM_COMMAND:
        if (LOWORD(w) == kApplyId && HIWORD(w) == BN_CLICKED) ApplyCodeNow();
        return 0;
    case WM_CTLCOLORSTATIC:
        if ((HWND)l == g_win.codeMsg) {
            static HBRUSH bg = CreateSolidBrush(kBg);
            SetTextColor((HDC)w, g_win.codeError ? RGB(250, 110, 90) : kDim);
            SetBkColor((HDC)w, kBg);
            return (LRESULT)bg;
        }
        break;
    case WM_LBUTTONDOWN: {
        if (!s || IsRightDrag(g_win.drag) || IsDetachMove()) return 0;
        const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (g_win.drag == Drag::Grab) {
            EndGrab(false, p);
            return 0;
        }
        if (p.y < kTabH) {
            for (int i = 0; i < 3; i++)
                if (In(TabRect((View)i), p) && g_win.view != (View)i) SetView((View)i);
            return 0;
        }
        if (g_win.view == View::Rack) {
            SetFocus(h);
            g_win.start = g_win.now = p;
            g_win.moved = false;
            if (!In(CanvasRect(), p)) {
                // a macro dragged from the panel onto a row's value links it (as in the node view)
                const HitInfo hi = HitTest(p);
                if (hi.what == Hit::Macro) {
                    g_win.drag = Drag::MacroLink;
                    g_win.macroDragKind = hi.macroKind, g_win.macroDragK = hi.index;
                    SetCapture(h);
                }
                return 0;
            }
            if (const RackHit* hit = RackHitAt(p); hit && hit->what == SHit::PartTitle && hit->part >= 0) {
                g_win.rackDragFrom = hit->part;
                RackClick(p);
                g_win.drag = Drag::RackUnit;
                SetCapture(h);
                return 0;
            }
            // Value rows use the same gesture as in Nodes. A wired row only responds to a click.
            if (const RackHit* sh = RackHitAt(p); sh && sh->what == SHit::Value && sh->input >= 0) {
                const dx5::Node* n = G().Find(sh->node);
                if (n && sh->input < (int)n->inputs.size()) {
                    const dx5::InputSlot& slot = n->inputs[sh->input];
                    const bool wired = slot.link.from || (sh->axis >= 0 && slot.part[sh->axis].from);
                    if (!wired && !Scrubbable(*n, sh->input, sh->axis)) {
                        RackClick(p);
                        return 0;
                    }
                    g_win.dragNode = n->id, g_win.dragIndex = sh->input, g_win.dragAxis = sh->axis, g_win.rackEditRect = sh->r;
                    g_win.drag = Drag::Scrub;
                    g_win.startValue = sh->axis >= 0 ? Component(n->inputs[sh->input], sh->axis) : dx5::AsFloat(n->inputs[sh->input].value);
                    g_win.startRotation = n->inputs[sh->input].value.q;
                    static uint64_t rackDrags = 0;
                    g_win.dragSerial = ((uint64_t)GetTickCount64() << 16) + ++rackDrags + 0x8000;
                    g_win.liveWrites = 0;
                    SetCapture(h);
                    return 0;
                }
            }
            RackClick(p);
            return 0;
        }
        if (g_win.view != View::Nodes) return 0;
        SetFocus(h);
        const HitInfo hi = HitTest(p);
        g_win.start = g_win.now = p;
        g_win.moved = false;
        g_win.dragNode = hi.node;
        g_win.dragIndex = hi.index;
        g_win.lifted = false;
        g_win.wireFromInput = false;
        g_win.wireReroute = 0;
        g_win.snap = {};
        const bool shift = Held(VK_SHIFT);
        if (hi.what == Hit::FrameTitle || hi.what == Hit::Reroute) {
            if (!shift) {
                g_win.selected = 0, g_win.multi.clear();
                g_win.parts.clear();
            }
            const auto part = std::find(g_win.parts.begin(), g_win.parts.end(), hi.node);
            const bool deselected = part != g_win.parts.end();
            if (deselected) g_win.parts.erase(part);
            else g_win.parts.push_back(hi.node);
            if (hi.what == Hit::Reroute && Held(VK_CONTROL)) {
                dx5::RerouteRoot(G(), hi.node, &g_win.dragNode, &g_win.dragIndex);
                if (g_win.dragNode) {
                    g_win.wireReroute = hi.node;
                    g_win.drag = Drag::Wire;
                }
            } else {
                const bool canMove = deselected ? PrepareMove({}, {hi.node}) : PrepareMove(PickedNodes(), g_win.parts);
                if (canMove) g_win.drag = Drag::Move;
            }
        } else if (hi.what == Hit::Title) {
            const bool detach = Held(VK_MENU);
            const bool picked = (detach && g_win.selected == hi.node) ||
                                std::find(g_win.multi.begin(), g_win.multi.end(), hi.node) != g_win.multi.end();
            bool deselected = false;
            if ((!shift || detach) && !picked) g_win.parts.clear();
            if (shift && !detach) {
                // Shift: pick more nodes (Ctrl+G groups them)
                if (g_win.selected && std::find(g_win.multi.begin(), g_win.multi.end(), g_win.selected) == g_win.multi.end())
                    g_win.multi.push_back(g_win.selected);
                auto it = std::find(g_win.multi.begin(), g_win.multi.end(), hi.node);
                deselected = it != g_win.multi.end();
                if (deselected) g_win.multi.erase(it);
                else g_win.multi.push_back(hi.node);
            } else if (!picked) {
                g_win.multi.clear();
            }
            if (!deselected) g_win.selected = hi.node;
            else if (g_win.selected == hi.node) g_win.selected = g_win.multi.empty() ? 0 : g_win.multi.back();
            g_win.drag = Drag::Move;
            if (deselected) {
                PrepareMove({hi.node}, {});
            } else {
                auto nodes = PickedNodes();
                PrepareMove(nodes, g_win.parts);
                if (detach) g_win.detachNodes = std::move(nodes);
            }
        } else if (hi.what == Hit::GroupOpen) {
            g_win.selected = hi.node;
            OpenNode(hi.node);
            return 0;
        } else if (hi.what == Hit::Back) {
            Back();
            return 0;
        } else if (hi.what == Hit::UnusedToggle) {
            g_win.unusedOpen = !g_win.unusedOpen;
            Redraw();
            return 0;
        } else if (hi.what == Hit::FromRow) {
            g_win.selected = hi.node;
            const dx5::Node* n = G().Find(hi.node);
            if (!n) return 0;
            const auto sources = dx5::RackLevels(G(), hi.node, true);
            std::vector<MenuItem> items;
            for (size_t i = 0; i < sources.size(); ++i) {
                MenuItem it;
                it.id = 1 + (int)i;
                it.text = sources[i].label;
                it.alias = sources[i].ref;
                it.checked = sources[i].ref == n->from;
                items.push_back(it);
            }
            const int id = PickMenu(p, items, true);
            if (dx5::Node* pick = G().Find(hi.node); pick && id > 0 && id <= (int)sources.size()) {
                const std::string& ref = sources[id - 1].ref;
                if (ref != pick->from) {
                    pick->from = ref;
                    if (!ref.empty()) pick->level.clear();
                    Save("pick from");
                }
            }
            Redraw();
            return 0;
        } else if (hi.what == Hit::OpRow) {
            // a math node's operator: the operators of its family (design v5 6.2)
            g_win.selected = hi.node;
            const dx5::Node* n = G().Find(hi.node);
            if (!n) return 0;
            // in columns under headings, as Blender's (the user, 11/30); typing searches them
            const std::vector<const dx5::MathOpDef*> ops = dx5::MathOps(n->type);
            std::vector<MenuItem> items;
            std::vector<std::string> columns;
            for (const dx5::MathOpDef* o : ops)
                if (std::find(columns.begin(), columns.end(), o->column) == columns.end()) columns.push_back(o->column);
            for (const std::string& col : columns) {
                MenuItem h;
                h.text = col, h.header = true;
                items.push_back(h);
                for (size_t i = 0; i < ops.size(); i++) {
                    if (ops[i]->column != col) continue;
                    MenuItem it;
                    it.text = ops[i]->label, it.id = 700 + (int)i, it.checked = ops[i]->op == n->text, it.alias = ops[i]->op;
                    items.push_back(it);
                }
            }
            const int id = PickMenu(p, items, true, columns.size() > 1);
            std::string why;
            if (id >= 700 && id < 700 + (int)ops.size() && ops[id - 700]->op != n->text) {
                const std::string op = ops[id - 700]->op;
                if (dx5::SetMathOp(G(), hi.node, op, &why)) {
                    Log("editor: op %s", op.c_str());
                    Save("operator");
                } else {
                    Refused(why);
                }
            }
            Redraw();
            return 0;
        } else if (hi.what == Hit::OutPort) {
            g_win.drag = Drag::Wire;
        } else if (hi.what == Hit::InPort) {
            // a wired input: its wire is lifted off and dragged from where it comes (Blender)
            const dx5::Node* n = G().Find(hi.node);
            const dx5::Link held = n ? (hi.axis >= 0 ? n->inputs[hi.index].part[hi.axis] : n->inputs[hi.index].link) : dx5::Link{};
            if (n && held.from) {
                g_win.lifted = true;
                g_win.liftBefore = G();
                g_win.liftNode = hi.node;
                g_win.liftInput = SlotName(*n, hi.index, hi.axis);
                g_win.liftLink = held;
                g_win.dragNode = g_win.liftLink.from;
                g_win.dragIndex = g_win.liftLink.output;
                g_win.wireReroute = held.via;
                if (!held.via) dx5::Disconnect(G(), hi.node, g_win.liftInput);
                g_win.drag = Drag::Wire;
            } else if (n) {
                g_win.dragAxis = hi.axis;
                g_win.wireFromInput = true;
                g_win.drag = Drag::Wire;
            }
        } else if (hi.what == Hit::Macro) {
            g_win.drag = Drag::MacroLink;
            g_win.macroDragKind = hi.macroKind, g_win.macroDragK = hi.index;
        } else if (hi.what == Hit::Value) {
            const dx5::Node* n = G().Find(hi.node);
            if (!shift) g_win.parts.clear();
            g_win.selected = hi.node;
            g_win.drag = Drag::Scrub;
            g_win.dragAxis = hi.axis;
            g_win.startValue = hi.axis >= 0 ? Component(n->inputs[hi.index], hi.axis) : dx5::AsFloat(n->inputs[hi.index].value);
            g_win.startRotation = n->inputs[hi.index].value.q;
            static uint64_t drags = 0;
            g_win.dragSerial = ((uint64_t)GetTickCount64() << 16) + ++drags;  // a new drag
            g_win.liveWrites = 0;
        } else if (hi.what == Hit::ExprText) {
            const dx5::Node* n = G().Find(hi.node);
            if (!shift) g_win.parts.clear();
            g_win.selected = hi.node;
            g_win.editNode = hi.node, g_win.editExprText = true, g_win.editMacro = -1, g_win.editInput = -1, g_win.editSearch = false;
            ZoomFonts();
            RECT er = TextRect(*n);
            er.bottom = std::max(er.bottom, er.top + Z(kRowH) * (TextRows(*n) + 2));  // room for a new line
            er.right = std::max(er.right, er.left + 320);
            BeginEdit(er, n->text, g_win.zFont, true);
        } else if (hi.what == Hit::Canvas) {
            // Shift adds the box's contents to the current selection.
            if (!shift) g_win.selected = 0, g_win.multi.clear(), g_win.parts.clear();
            g_win.drag = Drag::Box;
        }
        if (g_win.drag == Drag::Move && Held(VK_MENU)) g_win.suppressMoveAltUp = true;
        if (g_win.drag != Drag::None) SetCapture(h);
        Redraw();
        return 0;
    }
    case WM_MBUTTONDOWN:
        if (g_win.drag == Drag::RackUnit) return 0;
        if (g_win.drag == Drag::Grab || g_win.drag == Drag::Move || IsRightDrag(g_win.drag)) return 0;
        g_win.drag = Drag::Pan;
        g_win.start = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        g_win.startX = g_win.panX, g_win.startY = g_win.panY;
        SetCapture(h);
        return 0;
    case WM_MOUSEMOVE: {
        if (!s || g_win.drag == Drag::None) return 0;
        const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (IsRightDrag(g_win.drag)) {
            UpdateRightDrag(p);
            Redraw();
            return 0;
        }
        g_win.now = p;
        const int dx = p.x - g_win.start.x, dy = p.y - g_win.start.y;
        if (!g_win.moved && (std::abs(dx) > 3 || std::abs(dy) > 3)) {
            if (g_win.drag == Drag::Move) {
                g_win.moveBefore = G();
                if (IsDetachMove()) dx5::DetachKeepingLinks(G(), g_win.detachNodes);
            }
            g_win.moved = true;
        }
        if ((g_win.drag == Drag::Move && g_win.moved) || g_win.drag == Drag::Grab) {
            MoveFromStart(p);
        } else if (g_win.drag == Drag::Wire) {
            UpdateWireSnap(p);
        } else if (g_win.drag == Drag::Pan) {
            g_win.panX = g_win.startX + dx, g_win.panY = g_win.startY + dy;
        } else if (g_win.drag == Drag::Scrub && g_win.moved) {
            // written while it is dragged, so the preview follows (the user, 11/30); the drag is one undo step
            dx5::Node* n = G().Find(g_win.dragNode);
            if (n && g_win.dragIndex < (int)n->inputs.size() && Scrubbable(*n, g_win.dragIndex, g_win.dragAxis)) {
                // a pixel moved: 1 (Shift 10, Ctrl 0.1); an Int with Ctrl moves 1 every 10 pixels (the user, 11/29)
                double step = 1.0;
                if (Held(VK_SHIFT)) step = 10.0;
                if (Held(VK_CONTROL)) step = 0.1;
                const int ax = g_win.dragAxis;
                const std::string name = SlotName(*n, g_win.dragIndex, ax);
                const double before = ax >= 0 ? Component(n->inputs[g_win.dragIndex], ax) : dx5::AsFloat(n->inputs[g_win.dragIndex].value);
                dx5::Value& value = n->inputs[g_win.dragIndex].value;
                const bool rotation = value.type == dx5::Type::Rotation;
                const dx5::Quat beforeRotation = value.q;
                // Reuse the start angles throughout the drag, even when the displayed Euler axes flip.
                if (rotation) value.q = g_win.startRotation;
                if (!dx5::SetConst(G(), n->id, name, g_win.startValue + dx * step) && rotation)
                    value.q = beforeRotation;
                const dx5::Node* after = G().Find(g_win.dragNode);
                const double now = !after ? before : ax >= 0 ? Component(after->inputs[g_win.dragIndex], ax) : dx5::AsFloat(after->inputs[g_win.dragIndex].value);
                if (after && (rotation ? !dx5::SameRotation(beforeRotation, value.q, 1e-12) : now != before)) {
                    Save("drag value", g_win.dragSerial, true);
                    g_win.liveWrites++;
                    WriteLiveNow();  // the idle hook does not come while the mouse goes on moving (12/01)
                }
            }
        }
        Redraw();
        return 0;
    }
    case WM_LBUTTONUP: {
        if (!s || g_win.drag == Drag::Grab || IsRightDrag(g_win.drag)) return 0;
        // the drag is taken and ended before ReleaseCapture: it sends WM_CAPTURECHANGED at once, which would read
        // a drag still going as one cut short and end it (11/28: no wire ever connected, a click opened no edit box)
        const Drag d = g_win.drag;
        const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        // The last snap may have moved the target by closing another input's component rows.
        if (d == Drag::Wire && (p.x != g_win.now.x || p.y != g_win.now.y)) UpdateWireSnap(p);
        g_win.drag = Drag::None;
        ReleaseCapture();
        if (d == Drag::Move) {
            if (g_win.moved) {
                FinishMove(p, false);
                Save(!g_win.detachNodes.empty() ? "detach and move" :
                     g_win.parts.empty() ? "move node" : "move selection");
            }
            ClearMove();
        } else if (d == Drag::Box) {
            if (g_win.moved) {
                const RECT box = {std::min(g_win.start.x, p.x), std::min(g_win.start.y, p.y), std::max(g_win.start.x, p.x),
                                  std::max(g_win.start.y, p.y)};
                for (const dx5::Node& n : G().nodes) {
                    const RECT r = NodeRect(n);
                    RECT x;
                    if (IntersectRect(&x, &r, &box) && std::find(g_win.multi.begin(), g_win.multi.end(), n.id) == g_win.multi.end())
                        g_win.multi.push_back(n.id);
                }
                if (g_win.selected && std::find(g_win.multi.begin(), g_win.multi.end(), g_win.selected) == g_win.multi.end())
                    g_win.multi.insert(g_win.multi.begin(), g_win.selected);
                g_win.selected = g_win.multi.empty() ? 0 : g_win.multi.back();
                const auto layout = FrameLay();
                for (const dx5::Frame& frame : G().frames) {
                    const RECT r = FrameRect(frame.id, layout);
                    if (r.left >= box.left && r.top >= box.top && r.right <= box.right && r.bottom <= box.bottom &&
                        !PartPicked(frame.id))
                        g_win.parts.push_back(frame.id);
                }
                for (const dx5::Reroute& reroute : G().reroutes) {
                    const POINT at = ToScreen({reroute.x, reroute.y});
                    if (at.x >= box.left && at.y >= box.top && at.x <= box.right && at.y <= box.bottom &&
                        !PartPicked(reroute.id))
                        g_win.parts.push_back(reroute.id);
                }
            }
        } else if (d == Drag::Wire && g_win.wireFromInput) {
            FinishInputWire(p);
        } else if (d == Drag::Wire) {
            const HitInfo hi = HitTest(p);
            // where it was let go: the input it snaps to, else an input under the cursor (refused with why)
            uint32_t toNode = g_win.snap.node;
            int toInput = g_win.snap.socket, toAxis = g_win.snap.axis;
            g_win.snap = {};
            if (!toNode) {
                const dx5::Node* target = G().Find(hi.node);
                if (hi.what == Hit::InPort || (hi.what == Hit::Value && target)) {
                    toNode = hi.node, toInput = hi.index, toAxis = hi.axis;
                    if (hi.what == Hit::Value && !HasPartPorts(*target, hi.index)) toAxis = -1;
                }
            }
            const dx5::Node* to = toNode ? G().Find(toNode) : nullptr;
            std::string why;
            bool wired = false;
            if (to && toInput >= 0 && toInput < (int)to->inputs.size() && (g_win.moved || !g_win.wireReroute || g_win.lifted)) {
                const std::string name = SlotName(*to, toInput, toAxis);
                wired = g_win.wireReroute ? dx5::ConnectVia(G(), g_win.wireReroute, toNode, name, &why)
                                          : dx5::Connect(G(), g_win.dragNode, g_win.dragIndex, toNode, name, &why);
                if (wired && g_win.lifted && toNode == g_win.liftNode && name == g_win.liftInput) {
                    G() = g_win.liftBefore;  // put back where it was: nothing changed
                    g_win.lifted = false;
                    Redraw();
                    return 0;
                }
                if (wired) {
                    // A drop on a component already replaces that input's whole wire.
                    const bool replacedWhole = toNode == g_win.liftNode && toAxis >= 0 && to->inputs[toInput].name == g_win.liftInput;
                    if (g_win.lifted && g_win.wireReroute && !replacedWhole) dx5::Disconnect(G(), g_win.liftNode, g_win.liftInput);
                    g_win.status.clear();
                    Save("wire");  // with a lifted wire: its move, one step
                } else {
                    Refused(why);
                }
            }
            if (!toNode && hi.what == Hit::Reroute && g_win.moved && g_win.wireReroute != hi.node) {
                const dx5::Reroute* end = G().FindReroute(hi.node);
                if (end && end->toNode) {
                    const dx5::Link source{g_win.dragNode, g_win.dragIndex, g_win.wireReroute};
                    wired = dx5::ConnectRerouteEnd(G(), hi.node, source, &why);
                    if (wired) {
                        if (g_win.lifted && g_win.wireReroute) dx5::Disconnect(G(), g_win.liftNode, g_win.liftInput);
                        g_win.status.clear();
                        Save("wire");
                    } else {
                        Refused(why);
                    }
                }
            }
            if (!wired && g_win.lifted) {
                if (g_win.wireReroute) dx5::Disconnect(G(), g_win.liftNode, g_win.liftInput);
                Save("unwire");
            } else if (!toNode && !g_win.lifted && EmptyWireDrop(hi, p)) {
                LinkSearchMenu(p);
            }
            g_win.lifted = false;
        } else if (d == Drag::MacroLink) {
            HitInfo hi = HitTest(p);
            if (g_win.view == View::Rack) {  // a rack row's value (design v5 14)
                const RackHit* sh = RackHitAt(p);
                hi = sh && sh->what == SHit::Value && sh->input >= 0 ? HitInfo{Hit::Value, sh->node, sh->input} : HitInfo{};
                if (sh && sh->what == SHit::Value) hi.axis = sh->axis;
            }
            const dx5::Node* n = hi.what == Hit::Value ? G().Find(hi.node) : nullptr;
            if (g_win.moved && n && hi.index < (int)n->inputs.size()) {
                const MacroKind kind = g_win.macroDragKind;
                const std::string input = SlotName(*n, hi.index, dx5::IsMacro3(kind) ? -1 : hi.axis);
                if (dx5::LinkMacroK(G(), n->id, input, kind, g_win.macroDragK)) {
                    g_win.status.clear();
                    Save("link macro");
                } else {
                    const std::string why = dx5::LinkRefusal(G(), n->id, input, dx5::MacroDefFor(kind).type);
                    Refused(why.empty() ? "a macro cannot feed " + n->inputs[hi.index].name : why);
                }
            } else if (g_win.moved && g_win.view == View::Nodes && hi.what == Hit::Canvas) {
                // let go on empty space: a Macro node there (Rack design 6)
                const auto [x, y] = ToGraph(p);
                if (const uint32_t id = dx5::PlaceMacroNodeK(G(), g_win.macroDragKind, g_win.macroDragK, x, y)) {
                    g_win.lastAddedKey = G().Find(id)->key;
                    g_win.selected = id, g_win.multi.clear(), g_win.parts.clear();
                    Save("add macro node");
                }
            }
            g_win.macroDragK = -1;
        } else if (d == Drag::RackUnit) {
            if (g_win.moved) {
                const int gap = RackDropAt(p);
                if (gap >= 0) RackMove(g_win.rackDragFrom, gap);
            }
        } else if (d == Drag::Scrub) {
            dx5::Node* n = G().Find(g_win.dragNode);
            if (n && g_win.dragIndex < (int)n->inputs.size()) {
                if (g_win.moved) {
                    // the drag's last write (with the ones it wrote while dragged: one undo step)
                    const double v = g_win.dragAxis >= 0 ? Component(n->inputs[g_win.dragIndex], g_win.dragAxis) : dx5::AsFloat(n->inputs[g_win.dragIndex].value);
                    if (g_win.liveWrites || (Scrubbable(*n, g_win.dragIndex, g_win.dragAxis) && v != g_win.startValue))
                        Save("drag value", g_win.dragSerial, false);
                } else {
                    const dx5::InputDef* id = InDef(*n, n->inputs[g_win.dragIndex].name);
                    if (id && !id->choices.empty()) ValueMenu(p, n->id, g_win.dragIndex);
                    else if (g_win.view == View::Rack) BeginValueEditAt(*n, g_win.dragIndex, g_win.rackEditRect, g_win.font, g_win.dragAxis);
                    else BeginValueEdit(*n, g_win.dragIndex, g_win.dragAxis);
                }
            }
        }
        Redraw();
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (s && g_win.view == View::Rack) {
            const RECT c = CanvasRect();
            const int most = std::max(0, g_win.rackHeight - (int)(c.bottom - c.top) + 20);
            g_win.rackScroll = std::clamp(g_win.rackScroll - GET_WHEEL_DELTA_WPARAM(w) * 40 / WHEEL_DELTA, 0, most);
            if (g_win.edit) SetFocus(h);
            Redraw();
            return 0;
        }
        if (!s || g_win.view != View::Nodes || g_win.drag != Drag::None) return 0;
        POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};  // screen coordinates
        ScreenToClient(h, &p);
        if (!In(CanvasRect(), p)) return 0;
        ZoomAt(p, g_win.zoom * std::pow(1.1, GET_WHEEL_DELTA_WPARAM(w) / (double)WHEEL_DELTA));
        return 0;
    }
    case WM_MBUTTONUP:
        if (g_win.drag == Drag::Grab || g_win.drag == Drag::Move || IsRightDrag(g_win.drag)) return 0;
        g_win.drag = Drag::None;  // first (see WM_LBUTTONUP)
        ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        if (g_win.drag != Drag::None && !l &&
            (g_win.drag == Drag::Grab ||
             Held(IsRightDrag(g_win.drag) ? VK_RBUTTON : g_win.drag == Drag::Pan ? VK_MBUTTON : VK_LBUTTON))) {
            // After Effects can release capture without handing it to another window. Keep the drag active.
            Log("editor: drag %d: the mouse was released by no one, held again", (int)g_win.drag);
            SetCapture(h);
            return 0;
        }
        if (g_win.drag == Drag::Grab) {
            if (s && (HWND)l != h) EndGrab(true);
            return 0;
        }
        if (IsDetachMove() && (HWND)l != h) {
            CancelDragMove();
            return 0;
        }
        if (g_win.drag != Drag::None && (HWND)l != h) {
            {
                wchar_t cls[64] = L"";
                if (l) GetClassNameW((HWND)l, cls, 64);
                Log("editor: drag %d cut short: the mouse went to %p (%s)", (int)g_win.drag, (void*)l, U8(cls).c_str());
            }
            // a drag cut short (another window took the mouse): keep what it did as one step
            if (g_win.drag == Drag::Move) {
                if (g_win.moved) Save("drag");
                ClearMove();
            }
            if (g_win.drag == Drag::Scrub && g_win.liveWrites)
                Save("drag value", g_win.dragSerial, false);
            if (g_win.drag == Drag::Wire && g_win.lifted && s) G() = g_win.liftBefore;  // the lifted wire goes back
            g_win.lifted = false, g_win.macroDragK = -1;
            g_win.snap = {};
            g_win.rightPath.clear();
            g_win.drag = Drag::None;
            Redraw();
        }
        return 0;
    case WM_RBUTTONDBLCLK:
    case WM_RBUTTONDOWN: {
        const bool ctrl = Held(VK_CONTROL), shift = Held(VK_SHIFT), alt = Held(VK_MENU);
        g_win.ignoreRightUp = g_win.drag == Drag::Grab || ctrl || shift || alt;
        if (g_win.drag == Drag::Grab) {
            EndGrab(true);
            return 0;
        }
        if (g_win.drag == Drag::Move) {
            g_win.ignoreRightUp = true;
            CancelDragMove();
            return 0;
        }
        const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (!g_win.ignoreRightUp || (ctrl && (shift || alt)) || !s || g_win.view != View::Nodes ||
            g_win.drag != Drag::None || !In(CanvasRect(), p)) return 0;
        g_win.drag = ctrl ? Drag::Knife : shift && alt ? Drag::LazyPick : shift ? Drag::RerouteLine : Drag::Lazy;
        g_win.start = g_win.now = p;
        g_win.moved = false;
        if (IsPathDrag(g_win.drag))
            g_win.rightPath = {ToGraph(p)};
        else
            g_win.dragNode = dx5::LazyNodeAt(G(), ToGraph(p), FrameLay().nodeBox);
        SetCapture(h);
        return 0;
    }
    case WM_RBUTTONUP: {
        if (IsRightDrag(g_win.drag)) {
            const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            UpdateRightDrag(p);
            const Drag drag = g_win.drag;
            g_win.drag = Drag::None;
            g_win.ignoreRightUp = false;
            ReleaseCapture();
            if (s) FinishRightDrag(drag, p);
            g_win.rightPath.clear();
            Redraw();
            return 0;
        }
        if (g_win.ignoreRightUp) {
            g_win.ignoreRightUp = false;
            return 0;
        }
        if (s && g_win.view == View::Rack) {
            const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (const RackHit* sh = RackHitAt(p)) {
                const RackHit hit = *sh;
                if (hit.what == SHit::PartTitle) RackPartMenu(p, hit);
                else if (hit.what == SHit::Code) ShowInNodes(hit.node);
                else if (hit.what == SHit::Selection && dx5::SelectionShared(G(), hit.node)) {
                    if (PickMenu(p, {RackMenuItem("Make Separate", 1)}, false) == 1) {
                        auto next = G();
                        if (dx5::MakeSeparate(next, hit.node)) RackCommit(std::move(next), "separate selection");
                    }
                }
                else if (hit.what == SHit::Chain) RackChainMenu(p, hit);
                else if (hit.what == SHit::LayerRowLayer || hit.what == SHit::LayerRowN) RackLayerRowMenu(p, hit);
                else if (hit.what == SHit::Value || hit.what == SHit::Expr) ValueMenu(p, hit.node, hit.input, hit.axis, &hit.r);
            }
            return 0;
        }
        if (!s || g_win.view != View::Nodes) return 0;
        const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        const HitInfo hi = HitTest(p);
        if (hi.what == Hit::Canvas) AddMenu(p);
        else if (hi.what == Hit::Value) ValueMenu(p, hi.node, hi.index, hi.axis);
        else if (hi.what == Hit::Title || hi.what == Hit::GroupOpen || hi.what == Hit::OpRow || hi.what == Hit::FromRow || hi.what == Hit::ExprText) {
            NodeMenu(p, hi.node);
        }
        else if (hi.what == Hit::InPort) {
            const dx5::Node* n = G().Find(hi.node);
            if (n && n->inputs[hi.index].link.from) {
                MenuItem it;
                it.text = "Unwire", it.id = M_UNWIRE;
                const int id = PickMenu(p, {it}, false);
                if (id == M_UNWIRE && dx5::Disconnect(G(), hi.node, n->inputs[hi.index].name)) Save("unwire");
                Redraw();
            }
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        if (!s || IsRightDrag(g_win.drag) || IsDetachMove()) return 0;
        if (g_win.drag == Drag::Grab) return Proc(h, WM_LBUTTONDOWN, w, l);
        const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (g_win.view == View::Rack) {
            if (const RackHit* sh = RackHitAt(p); sh && sh->what == SHit::Chain) {
                const RackHit hit = *sh;
                RackChainNameEdit(hit);
                return 0;
            }
        }
        const HitInfo hi = HitTest(p);
        if (hi.what == Hit::FrameTitle) {
            const auto layout = FrameLay();
            ZoomFonts();
            BeginEdit(FrameTitleRect(FrameRect(hi.node, layout), layout), G().FindFrame(hi.node)->name, g_win.zFont);
            g_win.editFrame = hi.node;
            return 0;
        }
        // a second quick click on the "unused" heading folds it again (a double click is two clicks: 11/29)
        if (hi.what == Hit::UnusedToggle) {
            g_win.unusedOpen = !g_win.unusedOpen;
            Redraw();
            return 0;
        }
        if (hi.what == Hit::Macro) {
            for (size_t row = 0; row < g_win.macroRows.size(); row++)
                if (g_win.macroRows[row].k == hi.index && g_win.macroRows[row].kind == hi.macroKind) {
                    RECT r = MacroRow((int)row);
                    const bool triple = dx5::IsMacro3(hi.macroKind);
                    r.left += triple ? 46 : 34, r.right -= triple ? 106 : 80;
                    g_win.editMacro = hi.index, g_win.editMacroKind = hi.macroKind, g_win.editExprText = false, g_win.editInput = -1,
                    g_win.editSearch = false;
                    BeginEdit(r, dx5::MacroSettings(s->graph, hi.macroKind)[hi.index].name);
                }
            return 0;
        }
        // anywhere else the second press of a quick double click is a press like the first: a node grabbed again at
        // once moves (the user, 11/30: "a move sometimes misses"; Windows sends this in place of WM_LBUTTONDOWN)
        return Proc(h, WM_LBUTTONDOWN, w, l);
    }
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
    case WM_KEYUP:
        if (w == VK_MENU) {
            const bool moving = g_win.drag == Drag::Move || g_win.drag == Drag::Grab;
            const bool down = m == WM_SYSKEYDOWN;
            // A fresh Alt press outside a move starts a new gesture.
            if (down && (moving || !(l & (1L << 30)))) g_win.suppressMoveAltUp = moving;
            if (moving || g_win.suppressMoveAltUp) {
                if (!down) g_win.suppressMoveAltUp = false;
                if (g_test.active && m == WM_SYSKEYUP) g_test.altUpHandled = true;
                Redraw();
                return 0;
            }
        }
        break;
    case WM_KEYDOWN:
        if (!s) return 0;
        if (w == 'T' && !(l & (1L << 30)) && ActiveInsertNode()) {
            g_win.offsetUpstream = !g_win.offsetUpstream;
            Redraw();
            return 0;
        }
        if (g_win.drag == Drag::Grab || g_win.drag == Drag::Move) {
            if (w == VK_ESCAPE) {
                if (g_win.drag == Drag::Grab) EndGrab(true);
                else CancelDragMove();
            } else if (w == 'F' && !(l & (1L << 30)) && (g_win.drag == Drag::Grab || g_win.moved)) {
                ToggleFrameAttachment();
            }
            return 0;
        }
        if (IsRightDrag(g_win.drag)) return 0;
        if (g_win.drag == Drag::RackUnit) {
            if (w == VK_ESCAPE) {
                g_win.drag = Drag::None;
                ReleaseCapture();
                Redraw();
            }
            return 0;
        }
        if (w == 'X' && g_win.view == View::Rack && !Held(VK_CONTROL) && !(l & (1L << 30))) {
            const int part = RackSelectedPart();
            if (part < 0 && g_win.rackSelected &&
                std::any_of(g_win.rackHits.begin(), g_win.rackHits.end(), [](const RackHit& hit) {
                    return hit.what == SHit::PartTitle && hit.part < 0 && hit.node == g_win.rackSelected;
                })) {
                Refused("use Nodes to remove a unit inside a lane");
            } else {
                RackRemove(part);
            }
        } else if ((w == VK_DELETE || w == 'X') && g_win.view == View::Nodes) {
            if (Held(VK_CONTROL)) DeletePickedKeepingLinks(w == 'X');
            else DeletePicked();
        } else if (w == 'A' && (Held(VK_CONTROL) || Held(VK_SHIFT)) && g_win.view == View::Nodes) {
            POINT cp = CursorInEditor();
            if (!In(CanvasRect(), cp)) cp = {CanvasRect().left + 40, CanvasRect().top + 40};
            AddMenu(cp, true);
        } else if (w == 'C' && Held(VK_CONTROL) && g_win.view == View::Nodes) {
            g_win.clip = dx5::CopyNodes(G(), PickedItems());
        } else if (w == 'V' && Held(VK_CONTROL) && g_win.view == View::Nodes) {
            if (g_win.drag == Drag::None) PastePicked(g_win.clip, "paste");
        } else if (w == 'D' && Held(VK_SHIFT) && !Held(VK_CONTROL) && g_win.view == View::Nodes) {
            if (g_win.drag == Drag::None) PastePicked(dx5::CopyNodes(G(), PickedItems()), "duplicate");
        } else if (w == VK_HOME && g_win.view == View::Nodes) {
            FitAll();
        } else if (w == VK_TAB && g_win.view == View::Nodes) {
            // Tab: open the selected Expression node or group; with nothing to open, back out (design v5 15)
            const dx5::Node* n = g_win.selected ? G().Find(g_win.selected) : nullptr;
            if (n && Openable(*n)) OpenNode(n->id);
            else Back();
        } else if (w == VK_ESCAPE && g_win.view == View::Nodes) {
            Back();
        } else if (w == 'J' && Held(VK_CONTROL) && g_win.view == View::Nodes) {
            if (g_win.drag == Drag::None) JoinPicked();
        } else if (w == 'G' && Held(VK_CONTROL) && g_win.view == View::Nodes) {
            GroupPicked();
        } else if (w == 'G' && g_win.view == View::Nodes) {
            StartGrab("move", false);
        } else if (w == 'Z' && Held(VK_CONTROL)) {
            RequestUndo(Held(VK_SHIFT));
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: {
        if (IsDetachMove() && s && g_win.moved) G() = std::move(g_win.moveBefore);
        g_win.drag = Drag::None;
        Session* gone = g_win.s;
        if (g_win.edit) g_win.edit = nullptr;
        if (g_win.zFont) DeleteObject(g_win.zFont);
        if (g_win.zBold) DeleteObject(g_win.zBold);
        g_win.zFont = g_win.zBold = nullptr, g_win.fontZoom = 0;
        g_win.s = nullptr;
        g_win.wnd = nullptr;
        WindowGone(gone);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}

}  // namespace

HWND CreateEditorWindow(Session* s, HWND owner)
{
    static bool registered = false;
    HINSTANCE inst = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)&CreateEditorWindow, &inst);
    if (!registered) {
        WNDCLASSW wc{};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = Proc;
        wc.hInstance = inst;
        wc.lpszClassName = L"DupliX2Editor";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        registered = RegisterClassW(&wc) != 0;
    }
    static HFONT font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    static HFONT bold = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    static HFONT mono = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    g_win = Win{};
    g_win.s = s;
    g_win.font = font;
    g_win.bold = bold;
    g_win.mono = mono;
    HWND wnd = CreateWindowExW(0, L"DupliX2Editor", L"DupliX 2 Editor", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                               960, 600, owner, nullptr, inst, nullptr);
    g_win.wnd = wnd;
    if (wnd) ShowWindow(wnd, SW_SHOWNORMAL);
    if (wnd) SetTimer(wnd, kProblemTimer, 500, nullptr);
    return wnd;
}

void EditorFitAll() { FitAll(); }

bool EditorShot(const std::wstring& path, int view)
{
    RECT client{};
    if (!g_win.s || !g_win.wnd || path.empty() || (view != 0 && view != 1) ||
        !GetClientRect(g_win.wnd, &client)) return false;
    const int width = client.right, height = client.bottom;
    if (width <= 0 || height <= 0 || width > INT_MAX / 4) return false;
    const int stride = width * 4;
    const uint64_t bytes = uint64_t(stride) * height;
    if (bytes > UINT_MAX) return false;

    std::filesystem::path file(path);
    file.make_preferred();
    if (file.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(file.parent_path(), error);
        if (error) return false;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // top-down rows
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    HDC mem = CreateCompatibleDC(nullptr);
    if (!mem) return false;
    void* pixels = nullptr;
    const HBITMAP bitmap = CreateDIBSection(mem, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    const HGDIOBJ oldBitmap = bitmap ? SelectObject(mem, bitmap) : nullptr;
    bool saved = false;
    if (oldBitmap) {
        const View previousView = g_win.view;
        g_win.view = view == 0 ? View::Nodes : View::Rack;
        Paint(mem, client);
        g_win.view = previousView;
        // Test scripts can capture open menus using the same drawing code as their popup windows.
        if (view == 0 && g_menu) {
            for (const MenuLevel& level : g_menu->levels) {
                POINT at{};
                ClientToScreen(level.wnd, &at);
                ScreenToClient(g_win.wnd, &at);
                if (const int savedDc = SaveDC(mem)) {
                    SetViewportOrgEx(mem, at.x, at.y, nullptr);
                    PaintLevel(mem, *g_menu, level);
                    RestoreDC(mem, savedDc);
                }
            }
        }
        if (GdiFlush()) {
            auto* bgra = static_cast<uint8_t*>(pixels);
            // The 32-bit GDI bitmap leaves the alpha byte unused.
            for (size_t i = 3; i < bytes; i += 4) bgra[i] = 255;
            saved = SavePngBgra(file.native(), bgra, width, height, stride);
        }
        SelectObject(mem, oldBitmap);
    }
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(mem);
    return saved;
}

void GraphReloaded(HWND wnd)
{
    if (wnd != g_win.wnd) return;
    if (g_win.drag == Drag::Grab || g_win.drag == Drag::Move || IsRightDrag(g_win.drag)) {
        if (g_win.drag == Drag::Grab || g_win.drag == Drag::Move) ClearMove();
        g_win.drag = Drag::None;
        g_win.rightPath.clear();
        if (GetCapture() == wnd) ReleaseCapture();
    }
    // the graph changed outside (AE's undo): what was opened may be gone, so the view goes back to the graph
    if (!g_win.frames.empty()) {
        const Frame outer = g_win.frames.front();
        g_win.frames.clear();
        g_win.panX = outer.panX, g_win.panY = outer.panY, g_win.zoom = outer.zoom;
    }
    g_win.multi.clear();
    g_win.parts.clear();
    if (g_win.selected && g_win.s && !g_win.s->graph.Find(g_win.selected)) g_win.selected = 0;
    if (g_win.view == View::Code && g_win.code) {
        // the code as the user left it stays; untouched code follows the graph
        if (SendMessageW(g_win.code, EM_GETMODIFY, 0, 0)) CodeMessage("The graph changed in After Effects: Ctrl+R takes it (your edit is lost), Apply replaces it.", true);
        else FillCode();
    }
    Redraw();
}

void StartTestScript(const std::string& path, bool closeAtEnd)
{
    std::ifstream f(path, std::ios::binary);
    if (!f || !g_win.wnd) {
        Log("editor test: cannot read %s", path.c_str());
        Log("EDITOR TEST FAIL");
        g_testResult = 1;
        if (closeAtEnd && g_win.wnd) PostMessageW(g_win.wnd, WM_CLOSE, 0, 0);
        return;
    }
    g_test = TestRun{};
    g_testHeld.clear();
    for (std::string line; std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        g_test.lines.push_back(line);
    }
    g_test.closeAtEnd = closeAtEnd, g_test.active = true;
    Log("editor test: %zu lines from %s", g_test.lines.size(), path.c_str());
    SetTimer(g_win.wnd, kTestTimer, 40, nullptr);
}

int TestFailures() { return g_testResult; }

}  // namespace ed
}  // namespace dx2
