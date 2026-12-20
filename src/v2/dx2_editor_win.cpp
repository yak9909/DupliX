// DupliX 2 (design v5, 15): the graph editor's window (Win32, GDI, drawn by itself). Every change goes through
// dxg6/edit.h and ends in ed::Commit (one AE undo step). A value being dragged is written while it is dragged, so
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
#include "dxg6/viewparts.h"
#include "dxg6/eval.h"
#include "dxg6/rack2.h"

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
                   kLinkC = RGB(110, 190, 240), kPanelC = RGB(38, 38, 41), kWarn = RGB(240, 160, 80), kTabC = RGB(44, 44, 48),
                   kOffC = RGB(95, 95, 100);  // a Set Attributes row turned off (D56)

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

enum class Hit { None, Canvas, Title, GroupOpen, OutPort, InPort, Value, ExprText, OpRow, Macro, UnusedToggle, Back, Panel, FrameTitle, Reroute,
                 AttrLabel, AttrAdd };  // a Set Attributes row's check (axis 0) or attribute (axis 1); + Add Row (D56)
struct HitInfo {
    Hit what = Hit::None;
    uint32_t node = 0;
    int index = 0;  // the output, the input (row in Node::inputs), or the macro
    MacroKind macroKind = MacroKind::Float;
    int axis = -1;  // a vector input's row (0 x, 1 y, 2 z: Rack design 6.6), -1 the input itself
};

enum class Drag { None, Move, Grab, Wire, Scrub, Pan, MacroLink, Box, Knife, RerouteLine, Lazy, LazyPick, RackUnit };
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
// A Map, Iterate or Merge opened (plan G2a) is a `container` frame: no graph of its own (its inside is the nodes of the
// graph below whose owner is its node), nothing written back.
struct Frame {
    bool expr = false, readOnly = false, container = false;
    uint32_t node = 0;
    std::string name, label;  // label: what the log calls it ("circle 3")
    dx5::Graph graph, original;
    double panX = 30, panY = 30, zoom = 1;
};

// ---- the rack's hit records (design 08; plan G2b) ----
// A unit: its chain (owner, lane: rack2.h) and its place in RackChainUnits; unit = units.size() is the chain's bottom.
struct RackAt {
    uint32_t owner = 0;
    int lane = 0;
    int unit = -1;
    bool operator==(const RackAt& o) const { return owner == o.owner && lane == o.lane && unit == o.unit; }
};
enum class SHit {
    Value, Title, Add, AddEnd, DropGap, OpenBody, EditGroup, Code, Level,
    Selection, SelectionNodes, ConditionAdd, ConditionKind, ConditionMode, ConditionInvert, ConditionRemove,
    ConditionAxis, ConditionValue, LayerAddRow, LayerRowLayer, LayerRemoveRow, LayerRowN, LayerStart, Order, Override,
    AddLane, RemoveLane, LaneTitle,
    AttrCheck, AttrName, AttrRemove, AttrAdd  // Set Attributes' rows (D56)
};
struct RackHit {
    RECT r{};
    SHit what = SHit::Value;
    uint32_t node = 0;  // the unit's node (Layers: its candidate node, or 0)
    RackAt at;
    int input = -1, axis = -1, row = -1;  // a value's input (Node::inputs) and row; a list's row
    bool editable = true;  // false inside an opened group's body (read only in the rack: plan G2b)
    bool layers = false;   // the unit is a Layers
    uint32_t target = 0;   // Override: the unit the note points to
    std::string text;
};
enum class RackEdit { None, Level, LayerStart, LayerRowN, Condition, AttrName };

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
    uint32_t lastAddedId = 0;  // the test script's "last", even after undo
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
    double time = 0;  // the layer time at AE's current time indicator (SetEditorTime; 0 on its own)
    bool macrosFromIdle = false;  // SetEditorMacros came: a render's report is no longer taken
    uint64_t dragSerial = 0;  // the drag going on (its writes are one undo step)
    int liveWrites = 0;       // written while that drag went on
    int saves = 0;            // changes written (tests)
    // the rack (plan G2b): what the last paint put where, its scroll, what is selected, opened and dragged
    std::vector<RackHit> rackHits;
    std::vector<bool> rackShades;
    std::vector<RECT> rackValueBoxes;
    std::string rackMessage;
    std::map<std::string, std::string> rackNotes;  // the last paint's Seed notes, by the unit's type (tests)
    std::map<std::string, std::string> rackRows;   // the last paint's read-only rows, by "type|label" (tests)
    int rackScroll = 0, rackHeight = 0;
    std::set<uint32_t> rackOpened, rackSelections;  // groups opened with ▸; Selections unfolded
    RackAt rackSelected;
    uint32_t rackSelectedNode = 0;  // the selected unit's node: rackSelected follows it (review G2b I1)
    bool rackSelectedLayers = false;
    RackAt rackDragFrom;
    int rackDragScroll = 0;  // rackScroll when the unit was pressed: its ghost keeps the grab point under the cursor
    int rackDropLine = -1;  // the drop gap's index in rackHits while a unit is dragged
    RECT rackScrubRect{};   // the field a value drag started on (a click there opens its edit box)
    RackEdit rackEdit = RackEdit::None;
    RackHit rackEditHit;
} g_win;
HHOOK g_escHook = nullptr;  // EscHook (while the editor's window is open)

// the copied nodes (Ctrl+C): outside Win, which is new for each window, so Ctrl+V pastes them into another
// instance's graph (AE keeps one editor window: opening B's closes A's)
std::string g_clip;

// Keys and mouse buttons held by a test script.
std::set<int> g_testHeld;
bool Held(int vk);

// The graph frame i edits: its own, or (an opened container) the graph below it.
dx5::Graph& FrameGraph(int i)
{
    while (i >= 0 && g_win.frames[(size_t)i].container) --i;
    return i < 0 ? g_win.s->graph : g_win.frames[(size_t)i].graph;
}
// The graph the node view shows: the effect's, or the inside of what is opened.
dx5::Graph& G() { return FrameGraph((int)g_win.frames.size() - 1); }
// The view the node view shows (viewparts.h): the opened container's id, 0 for a graph's drawn body.
uint32_t ViewId() { return !g_win.frames.empty() && g_win.frames.back().container ? g_win.frames.back().node : 0; }
// Is the effect's graph shown (nothing opened, or only Map / Iterate / Merge views of it: the same graph)?
bool InEffectGraph()
{
    return std::all_of(g_win.frames.begin(), g_win.frames.end(), [](const Frame& f) { return f.container; });
}
bool InView(const dx5::Node& n) { return n.owner == ViewId(); }
bool IsContainerNode(const dx5::Node& n) { return n.type == "map" || n.type == "iterate" || n.type == "merge"; }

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
    if (n.type == "set_attr" && dx5::IsAttrRow(n.inputs[k].name)) {
        // D56: "☑ Scale ▾" (a named attribute: its name)
        const std::string label = d && !d->label.empty() ? d->label : dx5::AttrOfRow(n.inputs[k].name);
        return std::string(n.inputs[k].off ? "\xE2\x98\x90 " : "\xE2\x98\x91 ") + label + " \xE2\x96\xBE";
    }
    return d ? dx5::InputLabel(*d) : n.inputs[k].name;
}
// a Set Attributes row turned off: its label and value drawn dim (D56)
bool RowOff(const dx5::Node& n, int k) { return n.type == "set_attr" && n.inputs[(size_t)k].off; }
int NumOutputs(const dx5::Node& n) { return (int)dx5::OutputsOf(G(), n).size(); }
bool IsMacroNode(const dx5::Node& n, MacroKind* kind = nullptr) { return dx5::MacroKindOfNode(n.type, kind); }
// Formula and dropdown rows sit between the outputs and the inputs.
int TextRows(const dx5::Node& n)
{
    if (dx5::IsMathFamily(n.type) || n.type == "attr") return 1;  // an Attribute's name (plan G3b2 Task 3)
    if (n.type != "expr") return 0;
    return std::max(1, (int)std::count(n.text.begin(), n.text.end(), '\n') + 1);
}
bool HasTextRow(const dx5::Node& n) { return n.type == "expr" || n.type == "attr"; }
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
    if (n.type == "set_attr") rows.count++;  // "+ Add Row" under the rows (D56)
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
// the node cards' boxes and sockets in graph units, for the automatic placement (design 09 "自動の並べ方")
dx5::ArrangeLayout ArrangeLayoutNow()
{
    dx5::ArrangeLayout at;
    at.nodeBox = [](const dx5::Node& n) { return dx5::Box{n.x, n.y, n.x + kNodeW, n.y + (double)WorldH(n)}; };
    at.inputY = [](const dx5::Node& n, const std::string& input) {
        int row = 0;
        for (int i = 0; i < (int)n.inputs.size(); i++)
            if (n.inputs[(size_t)i].name == input) row = std::max(0, InputRow(n, i));
        return kTitleH + row * kRowH + kRowH / 2.0;
    };
    at.outputY = [](const dx5::Node&, int output) { return kTitleH + output * kRowH + kRowH / 2.0; };
    return at;
}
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
// D56: a Set Attributes row's label ("☑ Scale ▾"; its first Z(16) px are the check) and the "+ Add Row" row
RECT AttrLabelRect(const dx5::Node& n, int k)
{
    const RECT r = NodeRect(n);
    const int top = RowTop(n, InputRow(n, k));
    return {r.left + Z(10), top, r.left + Z(kNodeW / 2 - 4), top + Z(kRowH)};
}
RECT AttrAddRect(const dx5::Node& n)
{
    const RECT r = NodeRect(n);
    const int top = RowTop(n, RowsFor(n).count - 1);
    return {r.left + Z(10), top, r.right - Z(10), top + Z(kRowH)};
}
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
// The inlet of an opened container: where wires from outside come in (09 "開いた画面ごと"), at the canvas's left edge.
POINT InletPoint()
{
    const RECT c = CanvasRect();
    return {c.left + 14, (c.top + c.bottom) / 2};
}
dx5::LegLayout Layout()
{
    dx5::LegLayout at{
        [](uint32_t node, int output) {
            const dx5::Node& n = *G().Find(node);
            return ToGraph(InView(n) ? OutPort(n, output) : InletPoint());  // a source outside: the inlet
        },
        [](const dx5::WireRef& wire) {
            const dx5::Node* n = G().Find(wire.to);
            // into a node inside a container of this view: drawn to that container
            while (n && n->owner && !InView(*n)) n = G().Find(n->owner);
            if (!n) return dx5::Pt{};
            if (n->id != wire.to) return ToGraph({NodeRect(*n).left, NodeRect(*n).top + Z(kTitleH) / 2});
            const int k = (int)(n->In(wire.input) - n->inputs.data());
            return ToGraph(wire.axis < 0 ? InPort(*n, k) : PartPort(*n, k, wire.axis));
        }
    };
    at.view = ViewId();
    return at;
}

dx5::FrameLayout FrameLay()
{
    dx5::FrameLayout at{[](const dx5::Node& n) { return dx5::Box{n.x, n.y, n.x + kNodeW, n.y + WorldH(n)}; }};
    at.view = ViewId();
    return at;
}

// ---- an opened container's lanes and exits (plan G2a; 09 "Map・Iterate・Merge") ----
struct LaneExit {
    int lane = 0;
    dx5::Box box;  // around the lane's nodes (a Merge draws it with its title)
    dx5::Pt at;    // the exit's socket
};
constexpr double kLanePad = 16, kLaneTitle = 22, kExitDx = 70;
std::vector<LaneExit> LaneExits()
{
    std::vector<LaneExit> out;
    const uint32_t view = ViewId();
    const dx5::Node* c = view ? G().Find(view) : nullptr;
    if (!c) return out;
    const bool merge = c->type == "merge";
    const auto nodeBox = FrameLay().nodeBox;
    double nextTop = 0;
    for (int k = 0; k < (int)c->results.size(); ++k) {
        dx5::Box b{1e18, 1e18, -1e18, -1e18};
        bool any = false;
        for (const dx5::Node& n : G().nodes) {
            if (n.owner != view || (merge && n.lane != k)) continue;
            const dx5::Box nb = nodeBox(n);
            b = {std::min(b.l, nb.l), std::min(b.t, nb.t), std::max(b.r, nb.r), std::max(b.b, nb.b)};
            any = true;
        }
        if (!any) b = {0, nextTop + kLanePad + kLaneTitle, (double)kNodeW, nextTop + kLanePad + kLaneTitle + 60};
        b.l -= kLanePad, b.t -= kLanePad + (merge ? kLaneTitle : 0), b.r += kLanePad, b.b += kLanePad;
        nextTop = b.b + 40;
        out.push_back({k, b, {b.r + kExitDx, (b.t + b.b) / 2}});
    }
    return out;
}
// the lane a new node at p goes into: the Merge lane box under p, else the nearest one; 0 elsewhere
int LaneAt(dx5::Pt p)
{
    const dx5::Node* c = ViewId() ? G().Find(ViewId()) : nullptr;
    if (!c || c->type != "merge") return 0;
    int best = 0;
    double bestD = 1e300;
    for (const LaneExit& e : LaneExits()) {
        if (p.x >= e.box.l && p.x <= e.box.r && p.y >= e.box.t && p.y <= e.box.b) return e.lane;
        const double dx = p.x - (e.box.l + e.box.r) / 2, dy = p.y - (e.box.t + e.box.b) / 2;
        if (dx * dx + dy * dy < bestD) bestD = dx * dx + dy * dy, best = e.lane;
    }
    return best;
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
// what Tab opens: a group (built-in or the user's), an Expression node, a Map, an Iterate or a Merge
bool Openable(const dx5::Node& n) { return IsGroup(n) || n.type == "expr" || IsContainerNode(n); }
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
// the lane whose exit is under p (-1: none)
int ExitAt(POINT p)
{
    for (const LaneExit& e : LaneExits())
        if (Near(ToScreen(e.at), p, PortR() + 6)) return e.lane;
    return -1;
}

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
        if (dx5::ViewOf(g, it->id) != ViewId()) continue;
        const POINT center = ToScreen({it->x, it->y});
        const double dx = p.x - center.x, dy = p.y - center.y;
        const int radius = RerouteR();
        if (dx * dx + dy * dy <= radius * radius) return {Hit::Reroute, it->id};
    }
    for (auto it = g.nodes.rbegin(); it != g.nodes.rend(); ++it) {
        const dx5::Node& n = *it;
        if (!InView(n)) continue;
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
            return {dx5::IsMathFamily(n.type) ? Hit::OpRow : Hit::ExprText, n.id, 0};
        }
        if (n.type == "set_attr") {
            // D56: + Add Row; a row's check and attribute
            if (In(AttrAddRect(n), p)) return {Hit::AttrAdd, n.id, 0};
            for (int i = 0; i < (int)n.inputs.size(); i++) {
                if (!dx5::IsAttrRow(n.inputs[(size_t)i].name) || !Shown(n, i)) continue;
                const RECT lr = AttrLabelRect(n, i);
                if (!In(lr, p)) continue;
                HitInfo a{Hit::AttrLabel, n.id, i};
                a.axis = p.x < lr.left + Z(16) ? 0 : 1;
                return a;
            }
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
    const auto frames = dx5::FramesInDrawOrder(g, ViewId());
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

// an Expression node's output as the code reads it: its statement's name ("tilt"), or "p.y" for one of several outputs
std::string ExprOutputText(const dx5::Graph& g, const dx5::Node& f, int output)
{
    std::string name = f.text.substr(0, f.text.find('='));
    while (!name.empty() && name.back() == ' ') name.pop_back();
    const auto outs = dx5::OutputsOf(g, f);
    if (outs.size() > 1 && output >= 0 && output < (int)outs.size()) name += "." + outs[output].name;
    return name;
}

std::string LinkText(const dx5::Graph& g, const dx5::InputSlot& s)
{
    const dx5::Node* f = g.Find(s.link.from);
    if (!f) return "?";
    MacroKind kind;
    if (IsMacroNode(*f, &kind)) return dx5::MacroLabel(g, kind, f->setting - 1);
    if (f->type == "expr") return ExprOutputText(g, *f, s.link.output);
    return "<- " + std::to_string(f->id);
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
                if (!InView(n)) continue;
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
        if (!InView(n)) continue;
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

// ---- the rack view (design 08; plan G2b): one rack, the chains of Merge, Map and Iterate nested in their units ----
constexpr int kSRowH = 26, kSInH = 22;
constexpr int kRackValueW = 130, kRackNameW = 150, kRackIndent = 20;
constexpr COLORREF kRackBox = RGB(22, 22, 24), kRackFormulaBox = RGB(48, 48, 56), kRackGuide = RGB(64, 64, 72);
using RackKind = dx5::RackUnit::Kind;

int TextW(HDC dc, const std::string& s);
dx5::EvalContext ValueCtx();
std::string NumText(double v);
int RackDropAt(POINT p);

std::string LayerName(int layer) { return layer < 1 ? "This Layer" : "Layer " + std::to_string(layer); }

std::string LayerRowName(const dx5::LayersRow& row)
{
    if (!row.group.empty()) return row.group;
    if (row.layer >= 1 && row.count > 1) return LayerName(row.layer) + "\xE2\x80\x93" + std::to_string(row.layer + row.count - 1);
    return LayerName(row.layer);
}

// Pick Layer or Set Layer: their rows and settings (08 "Pick Layer", "Set Layer")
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
    bool Write(dx5::Graph& g, uint32_t id) const { return isPick ? dx5::WritePickLayer(g, id, pick) : dx5::WriteSetLayer(g, id, set); }
    bool& Random() { return isPick ? pick.random : set.random; }
    int& Start() { return isPick ? pick.start : set.start; }
    int& Seed() { return isPick ? pick.seed : set.seed; }
    int Size() const { return (int)(isPick ? pick.n.size() : set.rows.size()); }
    double& Amount(int i) { return isPick ? pick.n[(size_t)i] : set.rows[(size_t)i].n; }
    std::string Name(int i) const { return isPick ? LayerRowName(layers.rows[(size_t)i]) : LayerName(set.rows[(size_t)i].layer); }
};

const char* kSelectionKinds[] = {"Index", "Every", "Random", "Position"};
const char* kSelectionModes[] = {"Add", "Intersect", "Subtract"};

// how many indents the shown units go down: lanes, a Map's or an Iterate's chain, groups opened with ▸
int RackNesting(const dx5::Graph& graph, const std::vector<dx5::RackUnit>& units, bool top = true)
{
    int deepest = 0;
    for (const auto& u : units) {
        for (const auto& lane : u.lanes) deepest = std::max(deepest, 1 + RackNesting(graph, lane, top));
        if (top && u.canOpen && g_win.rackOpened.count(u.node)) {  // rackOpened holds G()'s ids
            dx5::Graph body;
            const auto steps = dx5::RackGroupBody(graph, u.node, &body);
            deepest = std::max(deepest, 1 + RackNesting(body, steps, false));
        }
    }
    return deepest;
}

// The test scripts' name for a unit: layers, pick_layer, set_layer, text, or its node's type.
std::string TestRackKind(const dx5::Graph& g, const dx5::RackUnit& unit)
{
    if (unit.kind == RackKind::Layers) return "layers";
    if (unit.kind == RackKind::Text) return "text";
    const dx5::Node* n = g.Find(unit.node);
    if (n && n->type == "pick") return "pick_layer";
    return n ? n->type : "";
}
// the rack as one line: "layers grid merge(ident | circle) map(rotate points)"
std::string RackTreeText(const dx5::Graph& g, const std::vector<dx5::RackUnit>& units)
{
    std::string s;
    for (const auto& u : units) {
        s += (s.empty() ? "" : " ") + TestRackKind(g, u);
        if (u.kind == RackKind::Merge || u.kind == RackKind::Map || u.kind == RackKind::Iterate) {
            s += "(";
            for (size_t k = 0; k < u.lanes.size(); ++k) s += (k ? " | " : "") + RackTreeText(g, u.lanes[k]);
            s += ")";
        }
    }
    return s;
}

// Paints the rack row by row, one function per unit kind; `y` moves down as rows are painted. Each unit is read from
// its own graph: a group's body opened with ▸ is painted from the body's graph, read only.
struct RackPainter {
    HDC dc;
    dx5::EvalContext ctx;
    int right = 0;
    int y = 0;
    int valueX = 0;  // the value column, the same on every row

    int NameX() const { return valueX + kRackValueW + 12; }
    int MoreX() const { return NameX() + kRackNameW; }
    RackHit& Hit(RECT r, SHit what, uint32_t node, RackAt at, bool editable)
    {
        RackHit h;
        h.r = r, h.what = what, h.node = node, h.at = at, h.editable = editable;
        g_win.rackHits.push_back(h);
        return g_win.rackHits.back();
    }
    // parameter rows: every other one is lighter, counted across the whole rack (08 "偶数行の色")
    void Shade(int left)
    {
        const bool on = g_win.rackShades.size() % 2 != 0;
        g_win.rackShades.push_back(on);
        if (on) FillRect(dc, {left, y, right, y + kSInH}, kPanelC);
    }
    RECT Button(const std::string& label, int left, int width)
    {
        const RECT r = {left, y, std::min(right, left + width), y + kSInH};
        Text(dc, label, r, kLinkC, DT_LEFT);
        return r;
    }
    // a parameter row: [value] label  ● macro
    // `dim`: a Set Attributes row turned off (D56)
    RECT Field(int left, const std::string& label, const dx5::RackValue& v, bool dim = false)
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
        Text(dc, v.text, {tx, vr.top, vr.right - 4, vr.bottom}, dim ? kDim : v.macro ? MacroColor(v.macro) : v.field ? kDim : kText, DT_LEFT);
        Text(dc, label, {NameX(), y, MoreX() - 6, y + kSInH}, kDim, DT_LEFT);
        if (!v.name.empty()) {
            Text(dc, "\xE2\x97\x8F", {MoreX(), y, MoreX() + 14, y + kSInH}, v.macro ? MacroColor(v.macro) : kDim, DT_LEFT);  // ●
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
    void Units(const dx5::Graph& g, const std::vector<dx5::RackUnit>& units, uint32_t owner, int lane, int left, bool editable,
               bool inMap = false);
    void Header(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable);
    void TextUnit(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable);
    void MergeUnit(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable);
    void LayersUnit(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable);
    void AllocationRows(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable);
    void FieldRows(const dx5::Graph& g, const dx5::Node& n, const dx5::RackUnit& u, RackAt at, int left, bool editable);
    void AttrRows(const dx5::Graph& g, const dx5::Node& n, RackAt at, int left, bool editable);
    void Selection(const dx5::Graph& g, uint32_t id, RackAt at, int left, bool editable);
    void OpenedBody(const dx5::Graph& g, const dx5::Node& n, const dx5::RackUnit& u, RackAt at, int left, bool editable);
    // 08 "Seed": inside a group opened with ▸, the units its call's Seed reaches and that Seed ("" when the default)
    std::set<uint32_t> seedReaders;
    std::string callSeed;
    std::string seedKey;  // SeedKey of the drawn graph, made at the first seeded call of this paint
    std::string SeedNote(const dx5::Graph& g, const dx5::RackUnit& u, bool editable);
};

void RackPainter::Units(const dx5::Graph& g, const std::vector<dx5::RackUnit>& units, uint32_t owner, int lane, int left,
                        bool editable, bool inMap)
{
    for (int i = 0; i < (int)units.size(); i++) {
        const auto& u = units[(size_t)i];
        const RackAt at{owner, lane, i};
        if (inMap) {
            // 08 "入れ子のラック": how the unit applies inside the Map
            Text(dc, u.eachCopy ? "Each copy" : "Inside each copy", {left + 4, y, right, y + 16}, kDim, DT_LEFT);
            y += 16;
        }
        Header(g, u, at, left, editable);
        if (u.kind == RackKind::Text) TextUnit(g, u, at, left, editable);
        else if (u.kind == RackKind::Merge) MergeUnit(g, u, at, left, editable);
        else if (u.kind == RackKind::Layers) LayersUnit(g, u, at, left, editable);
        else if (const dx5::Node* n = g.Find(u.node)) {
            AllocationRows(g, u, at, left, editable);
            FieldRows(g, *n, u, at, left, editable);
            if (n->type == "set_attr") AttrRows(g, *n, at, left, editable);
            if (n->type == "flatten" && !u.text.empty()) {
                // its levels, read only (typed in the code: "1..2")
                Plain(left, "Levels", u.text);
                g_win.rackRows[n->type + "|Levels"] = u.text;
                y += kSInH;
            }
            if ((u.kind == RackKind::Map || u.kind == RackKind::Iterate) && !u.lanes.empty()) {
                const int top = y;
                if (editable) {
                    // "+": a unit at the chain's top (review G2b I3)
                    Text(dc, "Steps", {left + 12, y, right - 34, y + kSInH}, kDim, DT_LEFT);
                    Hit(Button("+", right - 26, 24), SHit::Add, u.node, {u.node, 0, -1}, true).row = 0;
                    y += kSInH;
                }
                Units(g, u.lanes[0], u.node, 0, left + kRackIndent, editable, u.kind == RackKind::Map);
                if (editable) {
                    Hit({left + kRackIndent, y, right, y + 8}, SHit::DropGap, 0, {u.node, 0, (int)u.lanes[0].size()}, true).row = 1;
                    y += 8;
                }
                FillRect(dc, {left + 6, top, left + 8, y - 6}, kRackGuide);
            }
            OpenedBody(g, *n, u, at, left, editable);
        }
        y += 6;
    }
}

void RackPainter::Header(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable)
{
    const dx5::Node* n = g.Find(u.node);
    const RECT h = {left, y, right, y + kSRowH};
    const bool layers = u.kind == RackKind::Layers;
    const bool selected = editable && g_win.rackSelected == at && g_win.rackSelectedLayers == layers;
    FillRect(dc, h, selected ? kNodeSel : kNodeC);
    FillRect(dc, {h.left, h.top, h.left + 4, h.bottom}, n ? TitleColor(*n) : kTitleVal);
    if (editable) Hit(h, SHit::DropGap, u.node, at, true);
    Hit({h.left, h.top, h.right - 28, h.bottom}, SHit::Title, u.node, at, editable).layers = layers;
    int titleLeft = left + 12;
    if (u.canOpen) {
        // ▸ opens the group's body; inside a body (another graph's ids) it does not open further (review G2b I4)
        const bool open = editable && g_win.rackOpened.count(u.node);
        const RECT r = Button(open ? "\xE2\x96\xBE" : "\xE2\x96\xB8", titleLeft, 20);
        if (editable) Hit(r, SHit::OpenBody, u.node, at, true);
        titleLeft += 20;
    }
    std::string title = u.kind == RackKind::Text ? "Code" : u.name;
    if (u.kind == RackKind::Iterate && n) title += "  \xC3\x97 " + dx5::RackValueOf(g, u.node, "count", -1, ctx).text;  // × N
    SelectObject(dc, g_win.bold);
    Text(dc, title, {titleLeft, y, right - 52, h.bottom}, kText, DT_LEFT);
    SelectObject(dc, g_win.font);
    // the Seed note goes beside the Seed field; a unit without one shows it here
    const bool seedField = std::any_of(u.fields.begin(), u.fields.end(), [](const dx5::RackField& f) { return f.input == "seed"; });
    if (!seedField && u.kind != RackKind::Layers && u.kind != RackKind::Text)
        if (const std::string note = SeedNote(g, u, editable); !note.empty())
            Text(dc, note, {right - 260, y, right - 34, h.bottom}, kDim, DT_RIGHT);
    if (editable) Hit(Button("+", right - 26, 24), SHit::Add, u.node, at, true);
    y += kSRowH + 2;
}

// whether a call's Seed changes what is drawn (D50: at this frame). One answer kept per call with the key it was
// found for (the saved graph, the time, the seed, the layers set and the macros: made once a paint); while a drag goes
// on the last answer stands (two evaluations a paint would follow the mouse: G3b2 final review I4)
std::string SeedKey(const dx5::Graph& g, const dx5::EvalContext& ctx)
{
    std::string key = dx5::Serialize(g);
    // the time only when the graph reads it (G3b3 final review I2)
    const bool readsTime = key.find("time") != std::string::npos;
    char b[96];
    std::snprintf(b, sizeof b, "#%.17g#%.17g#%d#%u", readsTime ? ctx.time : 0.0, readsTime ? ctx.frameTime : 0.0, ctx.seed,
                  ctx.layersSet);
    key += b;
    for (int k = 0; k < 32; k++) {
        if (ctx.macro) key += "," + std::to_string(ctx.macro(k, ctx.time));
        if (ctx.intMacro) key += "," + std::to_string(ctx.intMacro(k, ctx.time));
        if (ctx.macro3) {
            const dx5::Vec3 v = ctx.macro3(k, ctx.time);
            key += "," + std::to_string(v.x) + "/" + std::to_string(v.y) + "/" + std::to_string(v.z);
        }
    }
    return key;
}

bool SeedHasEffect(const dx5::Graph& g, uint32_t call, const dx5::EvalContext& ctx, const std::string& key)
{
    static std::map<uint32_t, std::pair<std::string, bool>> known;  // by the call's node id
    auto it = known.find(call);
    if (it != known.end() && (it->second.first == key || g_win.drag != Drag::None)) return it->second.second;
    const bool effect = dx5::GroupSeedChangesDraw(g, call, ctx);
    known[call] = {key, effect};
    return effect;
}

// the unit's Seed note (08 "Seed"): "+ call's Seed N" on a unit the opened call's Seed reaches, "This Seed has no
// effect" on a call (in the drawn graph) whose Seed changes nothing drawn; recorded for the tests
std::string RackPainter::SeedNote(const dx5::Graph& g, const dx5::RackUnit& u, bool editable)
{
    std::string note;
    const dx5::Node* n = g.Find(u.node);
    if (!n) return note;
    if (!callSeed.empty() && seedReaders.count(u.node)) note = "+ call's Seed " + callSeed;
    const dx5::NodeDef* d = dx5::DefFor(g, n->type);
    if (note.empty() && editable && d && d->group && d->Input("seed") >= 0) {
        if (seedKey.empty()) seedKey = SeedKey(g, ctx);
        if (!SeedHasEffect(g, u.node, ctx, seedKey)) note = "This Seed has no effect";
    }
    g_win.rackNotes[n->type] = note;
    return note;
}

// a step the rack cannot show as a unit: its code (08 "作り"); a click opens the code view
void RackPainter::TextUnit(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable)
{
    std::istringstream lines(dx5::RackStepCode(g, u.node));
    for (std::string line; std::getline(lines, line);) {
        const RECT r = {left + 16, y, right, y + kSInH};
        Text(dc, line, r, kDim, DT_LEFT);
        Hit(r, SHit::Code, u.node, at, editable).text = line;
        y += kSInH;
    }
}

// the lanes, each an indented rack with a guide line at its left (08 "入れ子のラック")
void RackPainter::MergeUnit(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable)
{
    for (int k = 0; k < (int)u.lanes.size(); ++k) {
        const RECT title = {left + 12, y, right - 34, y + kSInH};
        Text(dc, "Lane " + std::to_string(k + 1), title, kDim, DT_LEFT);
        Hit(title, SHit::LaneTitle, u.node, at, editable).row = k;
        if (editable && u.lanes.size() > 2) Hit(Button("X", right - 34, 24), SHit::RemoveLane, u.node, at, true).row = k;
        // "+": a unit at the lane's top (a lane's Layers goes only there: review G2b I3)
        if (editable) Hit(Button("+", right - 60, 24), SHit::Add, u.node, {u.node, k, -1}, true).row = k;
        y += kSInH;
        const int top = y;
        Units(g, u.lanes[(size_t)k], u.node, k, left + kRackIndent, editable);
        if (editable) {
            Hit({left + kRackIndent, y, right, y + 8}, SHit::DropGap, 0, {u.node, k, (int)u.lanes[(size_t)k].size()}, true).row = 1;
            y += 8;
        }
        FillRect(dc, {left + 12, top, left + 14, y - 6}, kRackGuide);
    }
    if (editable) {
        Hit(Button("+ Lane", left + 12, 110), SHit::AddLane, u.node, at, true);
        y += kSInH;
    }
}

// the candidates: one value per row (08 "Layers")
void RackPainter::LayersUnit(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable)
{
    dx5::LayersSpec layers;
    if (!dx5::ReadLayers(g, at.owner, at.lane, &layers)) return;
    for (int k = 0; k < (int)layers.rows.size(); ++k) {
        RackHit& h = Hit(Plain(left, "", LayerRowName(layers.rows[(size_t)k])), SHit::LayerRowLayer, u.node, at, editable);
        h.row = k, h.layers = true;
        if (editable) {
            RackHit& x = Hit(Button("X", NameX(), 25), SHit::LayerRemoveRow, u.node, at, true);
            x.row = k, x.layers = true;
        }
        y += kSInH;
    }
    if (editable) {
        Hit(Button("+ Add a layer", valueX, 125), SHit::LayerAddRow, u.node, at, true).layers = true;
        y += kSInH;
    }
}

// Pick Layer and Set Layer: Order, Start at copy / Seed, a row per candidate, the sample (08 "Pick Layer", "Set Layer")
void RackPainter::AllocationRows(const dx5::Graph& g, const dx5::RackUnit& u, RackAt at, int left, bool editable)
{
    const uint32_t id = u.node;
    const dx5::Node* n = g.Find(id);
    RackAllocation allocation;
    if (!n || (n->type != "pick" && n->type != "set_layer") || !allocation.Read(g, id)) return;
    const bool random = allocation.Random();
    uint32_t overrideNode = 0;
    const std::string note = allocation.isPick ? dx5::PickLayerOverride(g, id, &overrideNode) : "";
    const std::string orderText = random ? "Random \xE2\x96\xBE" : "In sequence \xE2\x96\xBE";
    const RECT order = Plain(left, "Order", orderText);
    Hit(order, SHit::Order, id, at, editable);
    if (!note.empty()) {
        // overridden: the Order is faint, the note beside its label leads to the unit that overrides it
        FillRect(dc, order, kPanelC);
        Text(dc, orderText, {order.left + 6, order.top, order.right - 4, order.bottom}, kDim, DT_LEFT);
        const int nx = NameX() + TextW(dc, "Order") + 16;
        RackHit& h = Hit(Button("\xE2\x93\x98 " + note, nx, right - nx), SHit::Override, id, at, editable);  // ⓘ
        h.text = note, h.target = overrideNode;
    }
    y += kSInH;
    Hit(Plain(left, random ? "Seed" : "Start at copy", std::to_string(random ? allocation.Seed() : allocation.Start())),
        SHit::LayerStart, id, at, editable);
    y += kSInH;
    double total = 0;
    auto count = [&](int k) { return allocation.isPick && allocation.layers.rows[(size_t)k].layer >= 1 ? allocation.layers.rows[(size_t)k].count : 1; };
    for (int k = 0; k < allocation.Size(); ++k) total += allocation.Amount(k) * count(k);
    for (int k = 0; k < allocation.Size(); ++k) {
        const double amount = allocation.Amount(k);
        const RECT r = Plain(left, allocation.Name(k), (random ? "Chance " : "\xC3\x97 ") + NumText(amount));
        if (random && total > 0)
            Text(dc, NumText(std::round(100 * amount * count(k) / total)) + "%", {MoreX(), y, MoreX() + 44, y + kSInH}, kDim, DT_RIGHT);
        Hit(r, SHit::LayerRowN, id, at, editable).row = k;
        if (editable && !allocation.isPick) {
            Hit({NameX(), r.top, MoreX() - 6, r.bottom}, SHit::LayerRowLayer, id, at, true).row = k;
            if (allocation.Size() > 1) Hit(Button("X", MoreX() + (random ? 56 : 0), 25), SHit::LayerRemoveRow, id, at, true).row = k;
        }
        y += kSInH;
    }
    if (!random) {
        Text(dc, dx5::RackLayerSequence(g, id), {valueX + 6, y, right, y + kSInH}, kDim, DT_LEFT);
        y += kSInH;
    }
    if (editable && !allocation.isPick) {
        Hit(Button("+ Add a layer", valueX, 125), SHit::LayerAddRow, id, at, true);
        y += kSInH;
    }
}

// the call's arguments and its Selection (08 "値の欄"); a Map's Level first, with the unit that made its level beside it
void RackPainter::FieldRows(const dx5::Graph& g, const dx5::Node& n, const dx5::RackUnit& u, RackAt at, int left, bool editable)
{
    const uint32_t id = u.node;
    const dx5::NodeDef* nd = dx5::DefFor(g, n.type);
    for (const dx5::RackField& f : u.fields) {
        if (f.selection) {
            Selection(g, id, at, left, editable);
            continue;
        }
        if (f.input == "#level") {
            auto v = dx5::RackValueOf(g, id, "#level", -1, ctx);
            Hit(Field(left, f.label.empty() ? "Level" : f.label, v), SHit::Level, id, at, editable);
            const std::string made = dx5::RackLevelLabel(g, id);
            if (!made.empty()) Text(dc, "(" + made + ")", {MoreX(), y, right, y + kSInH}, kDim, DT_LEFT);
            y += kSInH;
            continue;
        }
        const auto in = std::find_if(n.inputs.begin(), n.inputs.end(), [&](const dx5::InputSlot& s) { return s.name == f.input; });
        if (in == n.inputs.end()) continue;
        const int k = (int)(in - n.inputs.begin());
        const int index = nd ? nd->Input(f.input) : -1;
        const dx5::InputDef* def = index >= 0 ? &nd->inputs[(size_t)index] : nullptr;
        if (f.axis >= 0 && def && f.axis >= def->dims) continue;
        auto v = dx5::RackValueOf(g, id, f.input, f.axis, ctx);
        if (def && !def->choices.empty() && !in->link.from) v.text = ConstText(n, *in);
        std::string label = f.label;
        if (f.axis >= 0) label += std::string(" ") + char('X' + f.axis);
        if ((n.type == "scale" && f.input == "scale") || (n.type == "fade" && f.input == "opacity")) label += " %";
        if (v.formula && !v.field && v.text.rfind("\xC6\x92", 0) != 0) v.text += "  \xC6\x92";  // ƒ
        RackHit& h = Hit(Field(left, label, v), SHit::Value, id, at, editable);
        h.input = k, h.axis = f.axis;
        if (f.input == "seed")
            if (const std::string note = SeedNote(g, u, editable); !note.empty())
                Text(dc, note, {MoreX(), y, right, y + kSInH}, kDim, DT_LEFT);
        y += kSInH;
    }
}

int TextWidth(const std::string& s, HFONT f);

// 08 "Set Attributes の行" (D56): each row's value in the value column, then [on] its attribute ▾ and ×; a vector's
// X / Y / Z rows as any vector field's; + under them. A row turned off is drawn dim.
void RackPainter::AttrRows(const dx5::Graph& g, const dx5::Node& n, RackAt at, int left, bool editable)
{
    int row = 0;
    for (int k = 0; k < (int)n.inputs.size(); ++k) {
        const dx5::InputSlot& s = n.inputs[(size_t)k];
        if (!dx5::IsAttrRow(s.name)) continue;
        const dx5::InputDef* def = dx5::InputDefOf(g, n, s.name);
        const std::string label = def && !def->label.empty() ? def->label : dx5::AttrOfRow(s.name);
        const bool rows3 = def && dx5::IsXYZ(def->type) && !s.link.from && s.expr.empty();
        const COLORREF ink = s.off ? kDim : kText;
        for (int axis = rows3 ? 0 : -1; axis < (rows3 ? 3 : 0); ++axis) {
            auto v = dx5::RackValueOf(g, n.id, s.name, axis, ctx);
            if (v.formula && !v.field && v.text.rfind("\xC6\x92", 0) != 0) v.text += "  \xC6\x92";  // ƒ
            RackHit& h = Hit(Field(left, "", v, s.off), SHit::Value, n.id, at, editable);
            h.input = k, h.axis = axis, h.row = row;
            const int nx = NameX();
            if (axis <= 0) {
                const RECT check = {nx, y, nx + 18, y + kSInH}, name = {nx + 20, y, MoreX() + 40, y + kSInH};
                Text(dc, s.off ? "\xE2\x98\x90" : "\xE2\x98\x91", check, ink, DT_LEFT);  // ☐ ☑
                Text(dc, label + " \xE2\x96\xBE" + (rows3 ? "   X" : ""), name, ink, DT_LEFT);  // ▾
                RackHit& c = Hit(check, SHit::AttrCheck, n.id, at, editable);
                c.input = k, c.row = row;
                RackHit& m = Hit(name, SHit::AttrName, n.id, at, editable);
                m.input = k, m.row = row;
                if (editable) {
                    RackHit& x = Hit(Button("\xC3\x97", right - 22, 18), SHit::AttrRemove, n.id, at, true);  // ×
                    x.input = k, x.row = row;
                }
            } else {
                Text(dc, std::string(1, "XYZ"[axis]), {nx + 20 + TextWidth(label + " \xE2\x96\xBE   ", g_win.font), y, MoreX() + 40, y + kSInH}, ink, DT_LEFT);
            }
            y += kSInH;
        }
        ++row;
    }
    if (editable) {
        Text(dc, "Rows", {NameX(), y, right - 34, y + kSInH}, kDim, DT_LEFT);
        Hit(Button("+", right - 26, 24), SHit::AttrAdd, n.id, at, true);
        y += kSInH;
    }
}

// the summary, and when unfolded the conditions under a guide line (08 "Selection")
void RackPainter::Selection(const dx5::Graph& g, uint32_t id, RackAt at, int left, bool editable)
{
    const auto s = dx5::ReadSelection(g, id);
    const bool open = editable && g_win.rackSelections.count(id) != 0;
    std::string title = "Selection";
    if (!s.broken && editable) title = (open ? "\xE2\x96\xBE " : "\xE2\x96\xB8 ") + title;
    const int shared = dx5::SelectionShared(g, id);
    if (shared) title += "  \xE2\x97\x8F " + std::to_string(shared);
    const auto summary = dx5::SelectionSummary(g, id);
    TitledRow(left, title, summary);
    Hit({left, y, right, y + kSInH}, s.broken ? SHit::SelectionNodes : SHit::Selection, id, at, editable).text = summary;
    y += kSInH;
    if (s.broken || !open) return;
    const int top = y;
    const std::string noun = dx5::SelectionNoun(g, id);
    for (int k = 0; k < (int)s.rows.size(); ++k) {
        const auto& row = s.rows[(size_t)k];
        auto button = [&](const std::string& label, int x, int w, SHit what) { Hit(Button(label, x, w), what, id, at, true).row = k; };
        if (k) button(kSelectionModes[(int)row.mode], valueX + 6, kRackValueW - 6, SHit::ConditionMode);
        button(kSelectionKinds[(int)row.kind], NameX(), 80, SHit::ConditionKind);
        button(row.invert ? "\xE2\x98\x91 Invert" : "\xE2\x98\x90 Invert", NameX() + 80, 85, SHit::ConditionInvert);
        button("X", NameX() + 170, 28, SHit::ConditionRemove);
        y += kSInH;
        auto value = [&](int column, const std::string& label, const std::string& text) {
            RackHit& h = Hit(Plain(left, label, text), SHit::ConditionValue, id, at, true);
            h.row = k, h.input = column;
            y += kSInH;
        };
        switch (row.kind) {
        case dx5::SelKind::Index: value(0, "Index of " + noun, row.indices); break;
        case dx5::SelKind::Every:
            value(0, "Every N of " + noun, std::to_string(row.every));
            value(1, "Start", std::to_string(row.start));
            break;
        case dx5::SelKind::Random:
            value(0, "Chance %", NumText(row.percent));
            value(1, "Seed", std::to_string(row.seed));
            break;
        case dx5::SelKind::Position:
            Hit(Plain(left, "Axis", std::string(1, "XYZ"[std::clamp(row.axis, 0, 2)])), SHit::ConditionAxis, id, at, true).row = k;
            y += kSInH;
            value(0, "Minimum", NumText(row.lo));
            value(1, "Maximum", NumText(row.hi));
            break;
        }
    }
    Hit(Button("+ Add condition", valueX, 130), SHit::ConditionAdd, id, at, true);
    y += kSInH;
    FillRect(dc, {left + 6, top, left + 8, y}, kRackGuide);
}

// a group opened with ▸: its body's chain, read only (plan G2b), and for a user's group ✎ Edit and its other uses
void RackPainter::OpenedBody(const dx5::Graph& g, const dx5::Node& n, const dx5::RackUnit& u, RackAt at, int left, bool editable)
{
    if (!editable || !u.canOpen || !g_win.rackOpened.count(u.node)) return;
    dx5::Graph body;
    bool readOnly = false;
    const auto steps = dx5::RackGroupBody(g, u.node, &body, &readOnly);
    const int top = y;
    // 08 "Seed": the call's Seed, when not the default, beside the units it reaches
    const auto readers = dx5::GroupSeedReaders(g, u.node);
    const std::set<uint32_t> savedReaders = seedReaders;
    const std::string savedSeed = callSeed;
    seedReaders = std::set<uint32_t>(readers.begin(), readers.end());
    callSeed.clear();
    if (const dx5::InputSlot* s = n.In("seed")) {
        const dx5::NodeDef* d = dx5::DefFor(g, n.type);
        const int k = d ? d->Input("seed") : -1;
        const bool dflt = !s->link.from && s->expr.empty() && k >= 0 && dx5::AsInt(s->value) == dx5::AsInt(d->inputs[(size_t)k].dflt);
        if (!dflt) callSeed = dx5::RackValueOf(g, u.node, "seed", -1, ctx).text;
    }
    Units(body, steps, 0, 0, left + kRackIndent, false);
    seedReaders = savedReaders, callSeed = savedSeed;
    FillRect(dc, {left + 6, top, left + 8, y}, kRackGuide);
    if (!readOnly && dx5::FindUserGroup(g, n.type)) {
        if (editable) Hit(Button("\xE2\x9C\x8E Edit", left + 16, 70), SHit::EditGroup, u.node, at, true);  // ✎
        const int others = dx5::RackGroupUses(g, n.type) - 1;
        if (others > 0)
            Text(dc, "Used in " + std::to_string(others) + (others == 1 ? " other place" : " other places"),
                 {left + 100, y, right, y + kSInH}, kDim, DT_LEFT);
        y += kSInH;
    }
}

bool FindRackUnit(const std::vector<dx5::RackUnit>& units, uint32_t owner, int lane, uint32_t node, RackAt* at)
{
    for (int i = 0; i < (int)units.size(); ++i) {
        const auto& u = units[(size_t)i];
        if (u.kind != RackKind::Layers && u.node == node) return *at = {owner, lane, i}, true;
        for (int k = 0; k < (int)u.lanes.size(); ++k)
            if (FindRackUnit(u.lanes[(size_t)k], u.node, k, node, at)) return true;
    }
    return false;
}

void RackSelect(RackAt at, uint32_t node, bool layers)
{
    g_win.rackSelected = at, g_win.rackSelectedNode = node, g_win.rackSelectedLayers = layers;
}

// The selection after the graph changed (an edit, undo, the node view): the unit with the selected node, wherever it
// is now; a chain's Layers while that chain still starts with one; else nothing (review G2b I1).
void RackResolveSelection()
{
    const dx5::Graph& g = G();
    RackAt& at = g_win.rackSelected;
    if (at.unit < 0) return;
    if (g_win.rackSelectedLayers) {
        const auto units = (at.owner && !g.Find(at.owner)) ? std::vector<dx5::RackUnit>{} : dx5::RackChainUnits(g, at.owner, at.lane);
        if (units.empty() || units[0].kind != RackKind::Layers) RackSelect({}, 0, false);
        else at.unit = 0;
        return;
    }
    RackAt found;
    if (g_win.rackSelectedNode && g.Find(g_win.rackSelectedNode) && FindRackUnit(dx5::RackModel(g), 0, 0, g_win.rackSelectedNode, &found))
        at = found;
    else
        RackSelect({}, 0, false);
}

// the macro being dragged (to a value, in either view), a half transparent chip under the cursor
void PaintMacroGhost(HDC dc)
{
    if (g_win.drag != Drag::MacroLink || !g_win.moved || g_win.macroDragK < 0) return;
    const std::string chip = MacroTag(g_win.macroDragKind, g_win.macroDragK) + "  " +
                             dx5::MacroLabel(G(), g_win.macroDragKind, g_win.macroDragK);
    SelectObject(dc, g_win.font);
    const int w = std::max(60, TextW(dc, chip) + 14), h = 20;
    HDC chipDc = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
    HGDIOBJ oldBmp = SelectObject(chipDc, bmp);
    HGDIOBJ oldFont = SelectObject(chipDc, g_win.font);
    SetBkMode(chipDc, TRANSPARENT);
    FillRect(chipDc, {0, 0, w, h}, RGB(60, 80, 100));
    FillRect(chipDc, {0, 0, 3, h}, kLinkC);
    Text(chipDc, chip, {8, 0, w, h}, kText, DT_LEFT);
    GdiAlphaBlend(dc, g_win.now.x + 12, g_win.now.y - h / 2, w, h, chipDc, 0, 0, w, h, {AC_SRC_OVER, 0, 190, 0});
    SelectObject(chipDc, oldFont);
    SelectObject(chipDc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(chipDc);
}

void PaintRack(HDC dc)
{
    RackResolveSelection();
    g_win.rackHits.clear();
    g_win.rackNotes.clear();
    g_win.rackRows.clear();
    g_win.rackShades.clear();
    g_win.rackValueBoxes.clear();
    const RECT c = CanvasRect();
    HRGN clip = CreateRectRgn(c.left, c.top, c.right, c.bottom);
    SelectClipRgn(dc, clip);
    const dx5::Graph& g = G();
    const auto units = dx5::RackModel(g);
    const int x0 = c.left + 16;
    RackPainter paint{dc, ValueCtx(), c.right - 12, c.top + 10 - g_win.rackScroll};
    g_win.rackMessage = g.OutputNode() ? "" : "No Output: add one in the Nodes view.";
    if (!g_win.rackMessage.empty()) {
        Text(dc, g_win.rackMessage, {x0, paint.y, c.right - 12, paint.y + 24}, kWarn, DT_LEFT);
        paint.y += 30;
    }
    paint.valueX = x0 + 16 + kRackIndent * RackNesting(g, units);
    if (units.empty() || units[0].kind != RackKind::Layers) {
        // nothing at the head: the current layer, implicitly (D51); "+" puts Layers or a unit at the top
        Text(dc, "Steps", {x0 + 4, paint.y, paint.right - 34, paint.y + kSInH}, kDim, DT_LEFT);
        paint.Hit(paint.Button("+", paint.right - 26, 24), SHit::Add, 0, {0, 0, -1}, true).row = 0;
        paint.y += kSInH;
    }
    paint.Units(g, units, 0, 0, x0, true);
    paint.Hit({x0, paint.y, paint.right, paint.y + kSInH}, SHit::DropGap, 0, {0, 0, (int)units.size()}, true).row = 1;
    paint.Hit(paint.Button("+ Add", x0, 90), SHit::AddEnd, 0, {0, 0, (int)units.size()}, true);
    paint.y += 26;
    g_win.rackDropLine = -1;
    if (g_win.drag == Drag::RackUnit && g_win.moved) {
        // the dragged unit, from its header down to the next unit of its chain (or its chain's end), tinted;
        // a half transparent copy of its header band (its ghost) follows the cursor
        const RackAt& from = g_win.rackDragFrom;
        const RackHit* top = nullptr;
        const RackHit* next = nullptr;
        for (const RackHit& h : g_win.rackHits)
            if (h.what == SHit::DropGap && h.at.owner == from.owner && h.at.lane == from.lane) {
                if (h.at.unit == from.unit) top = &h;
                if (h.at.unit == from.unit + 1) next = &h;
            }
        RECT ghost{};  // the dragged unit as painted, copied before it is tinted
        HDC ghostDc = nullptr;
        HBITMAP ghostBmp = nullptr;
        HGDIOBJ ghostOld = nullptr;
        POINT ghostAt{};
        if (top) {
            const RECT tint = {top->r.left, top->r.top, top->r.right, next ? next->r.top - 6 : paint.y};
            // the ghost is its header band only, not its fields (the user, 12/21); where the band was when it was
            // pressed (the rack may have scrolled since), moved with the cursor
            ghost = top->r;
            ghostAt = {ghost.left + g_win.now.x - g_win.start.x,
                       ghost.top + g_win.rackScroll - g_win.rackDragScroll + g_win.now.y - g_win.start.y};
            RECT band;
            if (IntersectRect(&band, &top->r, &c) && EqualRect(&band, &top->r)) {  // the band in view: copy it
                const int gw = ghost.right - ghost.left, gh = ghost.bottom - ghost.top;
                ghostDc = CreateCompatibleDC(dc);
                ghostBmp = CreateCompatibleBitmap(dc, gw, gh);
                ghostOld = SelectObject(ghostDc, ghostBmp);
                BitBlt(ghostDc, 0, 0, gw, gh, dc, ghost.left, ghost.top, SRCCOPY);
            }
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
        if (top) {
            const int gw = ghost.right - ghost.left, gh = ghost.bottom - ghost.top;
            if (ghostDc) GdiAlphaBlend(dc, ghostAt.x, ghostAt.y, gw, gh, ghostDc, 0, 0, gw, gh, {AC_SRC_OVER, 0, 185, 0});
            else FillRect(dc, {ghostAt.x, ghostAt.y, ghostAt.x + gw, ghostAt.y + gh}, kNodeC);  // scrolled out: a plain band
            HPEN pen = CreatePen(PS_SOLID, 1, kLinkC);
            HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, ghostAt.x, ghostAt.y, ghostAt.x + gw, ghostAt.y + gh);
            SelectObject(dc, op), SelectObject(dc, ob);
            DeleteObject(pen);
            if (ghostDc) {
                SelectObject(ghostDc, ghostOld);
                DeleteObject(ghostBmp);
                DeleteDC(ghostDc);
            }
        }
        // the drop line over the ghost
        const int gap = g_win.rackDropLine = RackDropAt(g_win.now);
        if (gap >= 0) {
            const RECT& r = g_win.rackHits[(size_t)gap].r;
            FillRect(dc, {r.left, r.top - 2, r.right, r.top + 1}, kLinkC);
        }
    }
    g_win.rackHeight = paint.y + g_win.rackScroll - c.top;
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
}

// The node the editor looks at, told to the host when it changes (the debug window of the editor on its own): the
// rack's selected unit, else the node view's selected node. Inside an opened group's or Expression's body (at any
// depth, a Map opened in it too: final review I2) its ids are that body's: the call in the drawn graph is told
// instead (the first frame that is not a container: its node is the drawn graph's)
void ReportFocus()
{
    uint32_t node = 0;
    if (g_win.view == View::Rack) node = g_win.rackSelectedLayers ? 0 : g_win.rackSelectedNode;
    else if (g_win.view == View::Nodes) node = g_win.selected;
    bool inGroup = false;
    if (g_win.view == View::Nodes)
        for (const Frame& f : g_win.frames)
            if (!f.container) {
                inGroup = true, node = f.node;
                break;
            }
    static uint32_t lastNode = UINT32_MAX;
    static bool lastGroup = false;
    if (node == lastNode && inGroup == lastGroup) return;
    lastNode = node, lastGroup = inGroup;
    FocusChanged(node, inGroup);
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
    PaintMacroGhost(dc);  // over the panel too: it leaves the panel's list
}

int TextW(HDC dc, const std::string& s)
{
    SIZE sz{};
    const std::wstring w = W(s);
    GetTextExtentPoint32W(dc, w.c_str(), (int)w.size(), &sz);
    return sz.cx;
}

// the macros' values the last render had (else their defaults): what a field's formula is computed with
dx5::EvalContext ValueCtx()
{
    dx5::EvalContext c;
    c.macro = [](int k, double) { return CurrentMacroValue(MacroKind::Float, k).f; };
    c.intMacro = [](int k, double) { return CurrentMacroValue(MacroKind::Int, k).i; };
    c.macro3 = [](int k, double) { return CurrentMacroValue(MacroKind::Float3, k).v; };
    c.layersSet = 0xff;
    c.time = g_win.time;  // D49, D50: at the current time
    return c;
}


// A field that holds a formula (InputSlot::expr, 09 "入力欄"; a vector's row: its argument of vec(...)), drawn in its
// box as the rack shows it (08 "値の欄"): a macro's value in its colour and its name dim, "ƒ" and the formula, or the
// value a formula of macros gives. False when the field holds no formula.
bool PaintFieldFormula(HDC dc, const dx5::Graph& g, const dx5::Node& n, int input, int axis, RECT inner)
{
    const dx5::InputSlot& in = n.inputs[input];
    if (in.link.from || in.expr.empty() || (axis >= 0 && in.part[axis].from)) return false;
    const dx5::RackValue v = dx5::RackValueOf(g, n.id, in.name, axis, ValueCtx());
    const COLORREF c = v.macro ? MacroColor(v.macro) : v.formula ? RGB(120, 150, 175) : kText;
    const std::string value = v.formula && !v.field && v.text.rfind("\xC6\x92", 0) != 0 ? "\xC6\x92 " + v.text : v.text;
    Text(dc, value, inner, c, DT_RIGHT);
    if (!v.name.empty() && !v.formula) {
        RECT nm = inner;
        nm.right -= TextW(dc, value) + Z(8);
        if (nm.right > nm.left) Text(dc, v.name, nm, kDim, DT_LEFT);
    }
    return true;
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
    const bool off = RowOff(n, i);  // D56: a Set Attributes row turned off (as the one-value rows)
    Text(dc, name, nr, off ? kOffC : kDim, DT_LEFT);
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
            if (!PaintFieldFormula(dc, g, n, i, a, {nameL, inner.top, inner.right, inner.bottom}))
                Text(dc, ComponentText(in, a), inner, off ? kOffC : kText, DT_RIGHT);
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
    for (const dx5::Frame* frame : dx5::FramesInDrawOrder(G(), ViewId())) {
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
    // an opened container: a Merge's lane boxes, the exits and the wires from the lanes' results into them
    if (const dx5::Node* box = ViewId() ? g.Find(ViewId()) : nullptr) {
        const bool merge = box->type == "merge";
        HPEN lanePen = CreatePen(PS_DOT, 1, RGB(110, 110, 125));
        for (const LaneExit& e : LaneExits()) {
            const std::string name = merge ? "Lane " + std::to_string(e.lane + 1) : "Result";
            if (merge) {
                const POINT a = ToScreen({e.box.l, e.box.t}), b = ToScreen({e.box.r, e.box.b});
                HGDIOBJ op = SelectObject(dc, lanePen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
                Rectangle(dc, a.x, a.y, b.x, b.y);
                SelectObject(dc, op), SelectObject(dc, ob);
                Text(dc, name, {a.x + Z(8), a.y, b.x, a.y + Z(kLaneTitle)}, kDim, DT_LEFT);
            }
            const POINT at = ToScreen(e.at);
            const dx5::Node* result = e.lane < (int)box->results.size() ? g.Find(box->results[(size_t)e.lane]) : nullptr;
            if (result && InView(*result)) {
                const auto outs = dx5::OutputsOf(g, *result);
                for (int k = 0; k < (int)outs.size(); ++k)
                    if (OutType(g, result->id, k) == dx5::Type::Geometry) {
                        Wire(dc, ToGraph(OutPort(*result, k)), e.at, layout.minDx, TypeColor(dx5::Type::Geometry), false);
                        break;
                    }
            }
            Port(dc, at, TypeColor(dx5::Type::Geometry), result != nullptr, PortR() + 2);
            Text(dc, name, {at.x + Z(10), at.y - Z(kRowH) / 2, at.x + Z(120), at.y + Z(kRowH) / 2}, kText, DT_LEFT);
        }
        DeleteObject(lanePen);
    }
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
        bool active = true, off = false;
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
            off = n.type == "set_attr" && in.off;  // into a Set Attributes row turned off: dim (D56)
        }
        const dx5::Type type = OutType(g, from, output);
        const bool highlight = highlightInsert && !leg.endReroute && leg.wire.to == insertWire.to &&
                               leg.wire.input == insertWire.input && leg.wire.axis == insertWire.axis;
        const COLORREF color = highlight ? RGB(245, 245, 245) : off ? kOffC : active ? TypeColor(type) : RGB(200, 60, 60);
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
        if (!InView(n)) continue;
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
        } else if (dx5::IsMathFamily(n.type)) {
            const RECT tr = TextRect(n);
            RECT lab = {r.left + Z(10), tr.top, r.left + Z(kNodeW / 2 - 4), tr.bottom};
            Text(dc, "Op", lab, kDim, DT_LEFT);
            RECT box = {r.left + Z(kNodeW / 2), tr.top, r.right - Z(6), tr.bottom};
            FillRect(dc, box, RGB(40, 40, 44));
            box.left += Z(5), box.right -= Z(5);
            Text(dc, OpLabel(n), box, kText, DT_LEFT);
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
            const bool off = RowOff(n, i);  // D56: a Set Attributes row turned off
            Text(dc, mt == dx5::Type::Any ? shown : shown + "  " + dx5::TypeName(mt), lr, off ? kOffC : kDim, DT_LEFT);
            if (!id || id->type != dx5::Type::Geometry) {
                RECT vr = ValueRect(n, i);
                if (!in.link.from) {
                    FillRect(dc, vr, RGB(40, 40, 44));
                    vr.left += Z(5), vr.right -= Z(5);
                    if (!PaintFieldFormula(dc, g, n, i, -1, vr)) Text(dc, ConstText(n, in), vr, off ? kOffC : kText, DT_RIGHT);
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
        if (n.type == "set_attr") Text(dc, "+ Add Row", AttrAddRect(n), kLinkC, DT_CENTER);  // D56
    }
    for (const dx5::Reroute& r : g.reroutes) {
        if (dx5::ViewOf(g, r.id) != ViewId()) continue;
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
    SelectObject(dc, g_win.font);
    if (!g_win.frames.empty()) {
        // what is opened: ‹ Back, its name (Tab also goes back)
        const Frame& f = g_win.frames.back();
        RECT bar = {c.left, c.top, c.right, c.top + 24};
        FillRect(dc, bar, RGB(50, 50, 58));
        Text(dc, "\xE2\x80\xB9 Back", BackRect(), kText, DT_CENTER);  // ‹
        RECT nm = {BackRect().right + 8, c.top, c.right - 8, c.top + 24};
        const std::string kind = f.expr ? "Expression " : f.container ? "" : "Group ";
        Text(dc, kind + f.name + (f.readOnly ? "  (read only: right-click it, Copy for Myself)" : ""), nm,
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
// whole wheel notches from a delta, the rest kept for the next one (a touchpad sends less than 120 at a time: G2b minor)
int WheelNotches(int delta, int* rest)
{
    *rest += delta;
    const int notches = *rest / WHEEL_DELTA;
    *rest -= notches * WHEEL_DELTA;
    return notches;
}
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
    if (g_win.frames.back().readOnly) {
        for (Frame& x : g_win.frames) x.graph = x.original;
        return Refused("A built-in group cannot be changed: right-click it, Copy for Myself");
    }
    const dx5::Graph effectBefore = FrameGraph(-1);  // 08 "掛け方が変わったとき": compared after the write-back
    for (int i = (int)g_win.frames.size() - 1; i >= 0; i--) {
        Frame& f = g_win.frames[i];
        if (f.container) continue;  // its changes are in the graph below
        dx5::Graph& parent = FrameGraph(i - 1);
        const dx5::Graph parentBefore = parent;
        std::string why;
        bool ok = false;
        if (f.expr) {
            ok = dx5::CloseExpression(parent, f.node, f.graph, &why);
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
    // a group edit that changed how a Map applies one of its units: said in the status line (08)
    const auto changed = dx5::MapApplyChanged(effectBefore, FrameGraph(-1));
    if (!changed.empty()) {
        const dx5::Graph* body = &FrameGraph(-1);
        if (!changed[0].group.empty())
            if (const dx5::UserGroup* u = dx5::FindUserGroup(FrameGraph(-1), changed[0].group); u && u->body) body = u->body.get();
        const dx5::Node* n = body->Find(changed[0].node);
        const dx5::NodeDef* d = n ? dx5::DefFor(*body, n->type) : nullptr;
        std::string msg = std::string("Map now applies ") + (d ? d->label : n ? n->type : std::string("a unit")) +
                          (changed[0].eachCopy ? " to each copy" : " inside each copy");
        if (changed.size() > 1) msg += " (+" + std::to_string(changed.size() - 1) + " more)";
        Log("editor: %s", msg.c_str());
        g_win.status = msg;
        Redraw();
    }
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
            if (!covered(dx5::FrameOfNode(g, n->id))) g_win.moveFrom.push_back({id, n->x, n->y});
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
    f.node = id, f.label = n->type + " " + std::to_string(id);
    f.panX = g_win.panX, f.panY = g_win.panY, f.zoom = g_win.zoom;
    if (IsContainerNode(*n)) {
        // the same graph, its nodes owned by this one; read only inside a built-in group's body
        f.container = true, f.name = NodeTitle(G(), *n);
        f.readOnly = !g_win.frames.empty() && g_win.frames.back().readOnly;
    } else if (n->type == "expr") {
        if (!dx5::OpenExpression(G(), id, &f.graph)) return Refused("this formula cannot be opened");
        f.expr = true, f.name = ExprOutputText(G(), *n, 0);
    } else {
        if (!dx5::OpenGroup(G(), id, &f.graph, &f.readOnly)) return Refused("this group cannot be opened");
        f.name = n->type;
    }
    f.original = f.graph;
    if (g_win.edit) SetFocus(g_win.wnd);
    g_win.frames.push_back(std::move(f));
    g_win.selected = 0, g_win.multi.clear(), g_win.parts.clear();
    Log("editor: open %s%s", g_win.frames.back().label.c_str(), g_win.frames.back().readOnly ? " (read only)" : "");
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
    else Log("editor: back to %s", g_win.frames.back().label.c_str());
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
    const dx5::Graph before = s->graph;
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
    // the nodes the code added, placed in the node view (design 09 "自動の並べ方"); one undo step with the apply
    dx5::ArrangeAdded(s->graph, dx5::NewNodes(before, s->graph), ArrangeLayoutNow());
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
void RackEditDone(RackEdit edit, const std::string& text);

bool EditorOwnsWindow(HWND h)
{
    for (int steps = 0; h && steps < 8; ++steps) {
        if (h == g_win.wnd) return true;
        HWND up = GetParent(h);
        if (!up) up = GetWindow(h, GW_OWNER);
        h = up;
    }
    return false;
}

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
        // where the focus went (a box that closed at once: dev-log 6, 12/14 21:35 and 12/15)
        wchar_t cls[64] = L"";
        if (w) GetClassNameW((HWND)w, cls, 64);
        DWORD pid = 0;
        const DWORD tid = w ? GetWindowThreadProcessId((HWND)w, &pid) : 0;
        Log("editor: edit box lost the focus to %p (%ls, thread %lu, ours %d)", (void*)w, cls, tid, w && EditorOwnsWindow((HWND)w) ? 1 : 0);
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
    // a formula in the field (InputSlot::expr; a row: its argument of vec(...)), its macros by their names
    if (!s.link.from && !n.inputs[input].expr.empty()) text = dx5::RackFormulaShown(G(), n.id, n.inputs[input].name, axis);
    if (s.link.from) {
        const dx5::Node* f = G().Find(s.link.from);
        text = LinkText(G(), s);
        MacroKind kind;
        if (f && IsMacroNode(*f, &kind)) text = dx5::MacroCodeName(kind, f->setting - 1);
    }
    BeginEdit(r, text, font);
}


void EndEdit(bool commit)
{
    HWND e = g_win.edit;
    if (!e) return;
    const uint32_t frame = g_win.editFrame;
    g_win.editFrame = 0;
    const RackEdit rackEdit = g_win.rackEdit;  // a rack row's own box (cleared whatever happens)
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
    if (rackEdit != RackEdit::None) {
        RackEditDone(rackEdit, text);
    } else if (frame) {
        const dx5::Frame* f = G().FindFrame(frame);
        if (f && f->name != text && dx5::RenameFrame(G(), frame, text)) Save("rename frame");
    } else if (g_win.editMacro >= 0) {
        if (dx5::RenameMacroK(s->graph, g_win.editMacroKind, g_win.editMacro, text)) Commit("rename macro");
    } else if (g_win.editExprText) {
        // the formula applies when it is committed: its inputs and outputs follow it, wires kept by name (8.3)
        dx5::Node* n = G().Find(g_win.editNode);
        if (!n) return Redraw();
        if (n->type == "attr") {
            // an Attribute's name: letters, digits, _ and . (world.position)
            std::string name = text;
            name.erase(0, name.find_first_not_of(" \t\r\n"));
            name.erase(name.find_last_not_of(" \t\r\n") + 1);
            // as the code reads @name (dx6_lex.cpp): a letter or _ first, then words joined by single dots
            bool ok = !name.empty() && (std::isalpha((unsigned char)name[0]) || name[0] == '_') && name.back() != '.';
            for (size_t i = 0; ok && i < name.size(); i++) {
                const char c = name[i];
                ok = std::isalnum((unsigned char)c) || c == '_' || (c == '.' && name[i + 1] != '.');
            }
            if (!ok) return Refused("an attribute's name: a letter or _ first, then letters, digits, _ and single dots");
            if (name != n->text) {
                n->text = name;
                Save("attribute name");
            }
            return Redraw();
        }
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
            Log("editor: %s %u.%s = '%s'", n->type.c_str(), n->id, key.c_str(), text.c_str());
            // a number, or a formula that stays in the field (D45-25; a row: the whole field as vec(...)); macros by
            // their names or M3 (08 "値の欄")
            const bool ok = macro ? dx5::LinkMacroK(G(), n->id, key, kind, k) : dx5::RackSetValueText(G(), n->id, key, text, &why);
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
        static int rest = 0;
        L.top = std::clamp(L.top - WheelNotches(GET_WHEEL_DELTA_WPARAM(w), &rest) * 3, 0, maxTop);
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
    const uint32_t to = dx5::LazyNodeAt(G(), ToGraph(p), FrameLay().nodeBox, ViewId());
    if (!from || !to || from == to) return;
    if (drag == Drag::LazyPick) return LazyPick(p, from, to);
    std::string why;
    if (!dx5::LazyConnect(G(), from, to, &why)) return Refused(why);
    g_win.status.clear();
    Save("lazy connect");
}

enum MenuId { M_ADD = 1000, M_EXPOSE = 200, M_RESET, M_UNLINK, M_EXPAND, M_CONNECTEXPR, M_LINKMENU, M_DISCMACRO, M_EDITEXPR, M_SHOWNODES,
              M_EXPOSE3, M_EXPANDFIELD, M_REMOVEROW, M_LINK = 300, M_CHOICE = 500, M_UNWIRE = 600, M_ADDMACRO = 700, M_ADDREAD = 900 };
// Add ▸ Geometry ▸ Read (09's table): an Attribute node reading each name (Named Attribute: "name", typed over later)
constexpr std::pair<const char*, const char*> kReadItems[] = {
    {"Position", "position"}, {"Index", "index"}, {"ID", "id"}, {"Rotation", "rotation"}, {"Scale", "scale"},
    {"Conv", "conv"}, {"World Position", "world.position"}, {"World Rotation", "world.rotation"},
    {"World Scale", "world.scale"}, {"Opacity", "opacity"}, {"Pick", "pick"}, {"Visible", "visible"},
    {"Weight", "weight"}, {"Named Attribute", "name"}, {"Count", "count"}, {"Iteration", "iteration"}};

constexpr int kMacroMenuSlots = dx5::kNumMacros;
constexpr int kMacroMenuSize = kMacroMenuSlots * std::size(dx5::kMacroKinds);
int MacroMenuOffset(MacroKind kind, int k) { return kMacroMenuSlots * static_cast<int>(kind) + k; }
MacroKind MacroMenuKind(int offset) { return static_cast<MacroKind>(offset / kMacroMenuSlots); }

std::string MenuLabel(const dx5::NodeDef& d) { return d.label; }

// An Expression node is the whole code's statement: AddNodeAt keeps it in the drawn body (review G2a I4)
constexpr const char* kExprInBody = "an Expression goes in the drawn body: add it there";

// A Macro node placed (PlaceMacroNodeK puts it in the drawn body) goes into the opened container's lane at p.
uint32_t IntoView(uint32_t id, dx5::Pt p)
{
    if (dx5::Node* n = G().Find(id); n && ViewId()) n->owner = ViewId(), n->lane = LaneAt(p);
    return id;
}

// The new node is centred on the menu's opening point, then picked up for placement.
void GrabAddedNode(uint32_t id)
{
    const dx5::Node* n = G().Find(id);
    if (!n) return;
    g_win.lastAddedId = n->id;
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
    if (type == "expr" && ViewId()) return Refused(kExprInBody);
    const uint32_t nid = dx5::AddNodeAt(G(), type, p.x, p.y, ViewId(), LaneAt(p));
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
        if (std::string(cat) == "Geometry") {
            MenuItem read;
            read.text = "Read";
            for (size_t k = 0; k < std::size(kReadItems); k++) {
                MenuItem it;
                it.text = kReadItems[k].first, it.id = M_ADDREAD + (int)k, it.alias = kReadItems[k].second;
                read.sub.push_back(it);
            }
            submenus.push_back(std::move(read));
        }
        for (const dx5::NodeDef* def : dx5::NodeMenuDefs(cat, inExpr, !g_win.frames.empty())) {
            const dx5::NodeDef& d = *def;
            if (d.name == "attr") continue;  // placed by Geometry ▸ Read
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
            GrabAddedNode(IntoView(nid, {x, y}));
        }
    } else if (id >= M_ADD && id < M_ADD + (int)(defs.size() + G().groups.size())) {
        AddAt(client, (size_t)(id - M_ADD));
    } else if (id >= M_ADDREAD && id < M_ADDREAD + (int)std::size(kReadItems)) {
        const dx5::Pt p = ToGraph(client);
        if (const uint32_t nid = dx5::AddNodeAt(G(), "attr", p.x, p.y, ViewId(), LaneAt(p))) {
            G().Find(nid)->text = kReadItems[id - M_ADDREAD].second;
            GrabAddedNode(nid);
        }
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
    const std::string originType = dragged->type;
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
    if (!dragged || dragged->type != originType) return Refused("no such node");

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
    if (choice.type == "expr" && ViewId()) return Refused(kExprInBody);
    MacroKind kind;
    const uint32_t added = choice.macro >= 0 && dx5::MacroKindOfNode(choice.type, &kind) ?
        IntoView(dx5::PlaceMacroNodeK(g, kind, choice.macro, at.x, at.y), at) :
        dx5::AddNodeAt(g, choice.type, at.x, at.y, ViewId(), LaneAt(at));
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
    g_win.lastAddedId = n.id;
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
    if (hit.what != Hit::Canvas || Near(g_win.start, p, 3) || ExitAt(p) >= 0) return false;
    // An expanded vector adapter extends beyond its node's rectangle.
    for (const dx5::Node& node : G().nodes) {
        if (!InView(node)) continue;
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

// the node view, centred on the node
void ShowInNodes(uint32_t id)
{
    SetView(View::Nodes);
    const dx5::Node* n = G().Find(id);
    if (!n) return;
    // a node inside containers: their views opened from the outermost (plan G2a)
    while (!g_win.frames.empty() && g_win.frames.back().container) g_win.frames.pop_back();
    std::vector<uint32_t> owners;
    for (const dx5::Node* o = G().Find(n->owner); o; o = G().Find(o->owner)) owners.push_back(o->id);
    for (auto it = owners.rbegin(); it != owners.rend(); ++it) OpenNode(*it);
    n = G().Find(id);
    g_win.selected = id, g_win.multi.clear();
    const RECT c = CanvasRect();
    g_win.panX = (c.left + c.right) / 2 - (n->x + kNodeW / 2) * g_win.zoom;
    g_win.panY = (c.bottom - c.top) / 2 - n->y * g_win.zoom;
    Redraw();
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
        // Expose writes the macro's value with the graph: at the effect's graph only (an opened Map is still it); without a free macro it says why
        if (!xyz || axis >= 0) {
            const std::string refusal = dx5::ExposeRefusal(s->graph, isInt);
            add(!refusal.empty() ? refusal : isInt ? "Expose to Int Macro" : "Expose to Macro", M_EXPOSE,
                refusal.empty() && !slot.link.from && InEffectGraph());
        }
        if (xyz) {
            const MacroKind kind = MacroKind::Float3;
            const bool wired = whole.link.from || std::any_of(std::begin(whole.part), std::end(whole.part),
                                                               [](const dx5::Link& link) { return link.from != 0; });
            const std::string refusal = dx5::ExposeRefusal(s->graph, kind);
            add(std::string("Expose to ") + dx5::MacroDefFor(kind).label, M_EXPOSE3,
                refusal.empty() && !wired && InEffectGraph());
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
        // the field's own formula or macro as nodes (D54)
        if (!whole.expr.empty() && !whole.link.from) add("Expand into Nodes", M_EXPANDFIELD);
        add("Reset", M_RESET);
        if (n->type == "set_attr" && dx5::IsAttrRow(whole.name)) add("Remove Row", M_REMOVEROW);  // D56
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
        er.bottom = er.top + std::max<int>(er.bottom - er.top, 22 * 3);
        return BeginEdit(er, from->text, g_win.font, true);
    } else if (id == M_SHOWNODES) {
        return ShowInNodes(slot.link.from ? slot.link.from : node);
    } else if (id == M_CONNECTEXPR) {
        if (dx5::ConnectExpression(G(), node, slot.name)) Save("connect expression");
    } else if (id == M_UNLINK) {
        if (dx5::Disconnect(G(), node, slot.name)) Save("unlink");
    } else if (id == M_REMOVEROW) {
        if (dx5::RemoveAttrRow(G(), node, whole.name)) Save("remove row");
    } else if (id == M_EXPANDFIELD) {
        std::string why;
        const dx5::Graph before = G();
        // inside a user group's body (the innermost opened graph is a group's, maybe with a Map opened in it)
        bool groupBody = false;
        for (const Frame& f : g_win.frames)
            if (!f.container) groupBody = !f.expr;
        if (dx5::ExpandFieldFormula(G(), node, whole.name, &why, groupBody)) {
            // placed as the rack's and the code's new nodes are (design 09 "自動の並べ方")
            dx5::ArrangeAdded(G(), dx5::NewNodes(before, G()), ArrangeLayoutNow());
            Save("expand into nodes");
        } else {
            Refused(why);
        }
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

// ---- the rack's operations (design 08 "操作"; plan G2b) ----
const RackHit* RackHitAt(POINT p)
{
    if (!In(CanvasRect(), p)) return nullptr;
    for (auto it = g_win.rackHits.rbegin(); it != g_win.rackHits.rend(); ++it)
        if (it->what != SHit::DropGap && In(it->r, p)) return &*it;
    return nullptr;
}

void RackBeginEdit(const RackHit& hit, RackEdit edit, const std::string& text)
{
    BeginEdit(hit.r, text, g_win.font);
    g_win.rackEdit = edit;
    g_win.rackEditHit = hit;
}

void RackEditDone(RackEdit edit, const std::string& text);

// a value field pressed: a drag changes it (when it can be dragged), a click opens its edit box (EndRackScrub)
void RackPress(const RackHit& hit)
{
    const dx5::Node* n = G().Find(hit.node);
    if (!n || hit.input < 0 || hit.input >= (int)n->inputs.size()) return;
    g_win.drag = Drag::Scrub;
    g_win.dragNode = hit.node, g_win.dragIndex = hit.input, g_win.dragAxis = hit.axis;
    g_win.startValue = hit.axis >= 0 ? Component(n->inputs[hit.input], hit.axis) : dx5::AsFloat(n->inputs[hit.input].value);
    g_win.startRotation = n->inputs[hit.input].value.q;
    g_win.rackScrubRect = hit.r;
    static uint64_t drags = 0;
    g_win.dragSerial = ((uint64_t)GetTickCount64() << 16) + ++drags;
    g_win.liveWrites = 0;
    SetCapture(g_win.wnd);
}

MenuItem RackMenuItem(std::string label, int id, bool enabled = true)
{
    MenuItem item;
    item.text = std::move(label), item.id = id, item.enabled = enabled;
    return item;
}

void RackCommit(dx5::Graph&& g, const char* label, uint32_t moved = 0)
{
    // nothing changed (an edit that writes the same rows): no undo step (G2b minor)
    if (dx5::Serialize(g) == dx5::Serialize(G())) return Redraw();
    // the nodes the edit added (and the unit it moved) placed in the node view (design 09 "自動の並べ方")
    std::set<uint32_t> place = dx5::NewNodes(G(), g);
    if (moved) place.insert(moved);
    G() = std::move(g);
    // measured against the new graph: a group the edit made ("group up to here") has its definition there (review M2)
    dx5::ArrangeAdded(G(), place, ArrangeLayoutNow());
    g_win.status.clear();
    Save(label);
    Redraw();
}

// the units of the chain a RackAt is in
std::vector<dx5::RackUnit> RackChainOf(const RackAt& at) { return dx5::RackChainUnits(G(), at.owner, at.lane); }

// "+": the kinds that can go before unit `at` (08 "＋"), then that unit added and selected
void RackAddMenu(POINT client, RackAt at)
{
    const auto kinds = dx5::RackAddKinds(G(), at.owner, at.lane, at.unit);
    if (kinds.empty()) return Refused("nothing can go here");
    MenuItem arrangement = RackMenuItem("Arrangement", 0), change = RackMenuItem("Change", 0), yours = RackMenuItem("Your groups", 0);
    for (int i = 0; i < (int)kinds.size(); ++i) {
        const auto& kind = kinds[(size_t)i];
        const auto* def = dx5::DefFor(G(), kind);
        const bool user = dx5::FindUserGroup(G(), kind) != nullptr;
        const std::string name = kind == "pick_layer" ? "Pick Layer" : kind == "set_layer" ? "Set Layer" : kind == "layers" ? "Layers"
                                 : user || !def ? kind : def->label;
        MenuItem item = RackMenuItem(name, i + 1);
        item.alias = kind;
        const bool place = kind == "merge" || kind == "map" || kind == "iterate" || (def && def->category == "Generate");
        (user ? yours : place ? arrangement : change).sub.push_back(item);
    }
    std::vector<MenuItem> items;
    for (MenuItem* m : {&arrangement, &change, &yours})
        if (!m->sub.empty()) items.push_back(*m);
    const int id = PickMenu(client, items, true);
    if (id < 1 || id > (int)kinds.size()) return Redraw();
    dx5::Graph g = G();
    std::string why;
    const uint32_t added = dx5::RackAddUnit(g, at.owner, at.lane, at.unit, kinds[(size_t)id - 1], &why);
    if (!added) return Refused(why);
    const bool layers = kinds[(size_t)id - 1] == "layers";
    RackSelect(at, layers ? 0 : added, layers);
    RackCommit(std::move(g), "add unit");
}

void RackRemove(RackAt at)
{
    if (at.unit < 0) return;
    dx5::Graph g = G();
    std::string why;
    if (!dx5::RackRemoveUnit(g, at.owner, at.lane, at.unit, &why)) return Refused(why);
    RackSelect({}, 0, false);
    RackCommit(std::move(g), "remove unit");
}

void RackMove(RackAt from, RackAt to)
{
    dx5::Graph g = G();
    std::string why;
    const std::vector<dx5::RackUnit> units = RackChainOf(from);
    const uint32_t moved = from.unit >= 0 && from.unit < (int)units.size() ? units[(size_t)from.unit].node : 0;
    if (!dx5::RackMoveUnit(g, from.owner, from.lane, from.unit, to.owner, to.lane, to.unit, &why)) return Refused(why);
    RackSelect({}, 0, false);
    RackCommit(std::move(g), "move unit", moved);
}

// the drop gap under p while a unit is dragged (its index in rackHits), -1 for none or one RackCanDrop refuses
int RackDropAt(POINT p)
{
    if (!In(CanvasRect(), p)) return -1;
    int gap = -1;
    for (int i = 0; i < (int)g_win.rackHits.size(); ++i) {
        const RackHit& hit = g_win.rackHits[(size_t)i];
        if (hit.what != SHit::DropGap || p.x < hit.r.left || p.x >= hit.r.right) continue;
        if (p.y <= (hit.r.top + hit.r.bottom) / 2 || (hit.row == 1 && p.y < hit.r.bottom)) {
            gap = i;
            break;
        }
    }
    if (gap < 0) return -1;
    const RackAt& from = g_win.rackDragFrom;
    const RackAt& to = g_win.rackHits[(size_t)gap].at;
    return dx5::RackCanDrop(G(), from.owner, from.lane, from.unit, to.owner, to.lane, to.unit) ? gap : -1;
}

void RackUnitMenu(POINT client, const RackHit& hit)
{
    const RackAt at = hit.at;
    const auto units = RackChainOf(at);
    const bool known = at.unit >= 0 && at.unit < (int)units.size();
    const dx5::Node* n = G().Find(hit.node);
    const bool user = n && dx5::FindUserGroup(G(), n->type);
    enum { UP = 1, DOWN, REMOVE, GROUP, NODES, LOCAL };
    auto can = [&](int to) { return known && dx5::RackCanDrop(G(), at.owner, at.lane, at.unit, at.owner, at.lane, to); };
    std::vector<MenuItem> items{
        RackMenuItem("Move Up", UP, can(at.unit - 1)),
        RackMenuItem("Move Down", DOWN, can(at.unit + 2)),
        RackMenuItem("Remove", REMOVE, known && units[(size_t)at.unit].kind != RackKind::Text),
        RackMenuItem("Group up to here", GROUP, known),
        RackMenuItem("Show in Nodes", NODES, n != nullptr)};
    if (user) items.push_back(RackMenuItem("Make Local Copy", LOCAL));
    std::string why;
    switch (PickMenu(client, items, false)) {
    case UP: return RackMove(at, {at.owner, at.lane, at.unit - 1});
    case DOWN: return RackMove(at, {at.owner, at.lane, at.unit + 2});
    case REMOVE: return RackRemove(at);
    case GROUP: {
        dx5::Graph g = G();
        uint32_t groupNode = 0;
        if (!dx5::RackGroupUpTo(g, at.owner, at.lane, at.unit, "", &groupNode, &why)) return Refused(why);
        RackSelect({}, 0, false);
        return RackCommit(std::move(g), "group up to here");
    }
    case NODES: return ShowInNodes(hit.node);
    case LOCAL: {
        dx5::Graph g = G();
        if (!dx5::MakeLocalCopy(g, hit.node, nullptr)) return Refused("cannot copy this group");
        return RackCommit(std::move(g), "make local copy");
    }
    }
    Redraw();
}

void RackLaneMenu(POINT client, const RackHit& hit)
{
    const dx5::Node* m = G().Find(hit.node);
    enum { LANE_COPY = 1, LANE_REMOVE };
    const int id = PickMenu(client, {RackMenuItem("Duplicate Lane", LANE_COPY),
                                     RackMenuItem("Remove Lane", LANE_REMOVE, m && m->results.size() > 2)}, false);
    if (!id) return Redraw();
    dx5::Graph g = G();
    std::string why;
    const bool ok = id == LANE_COPY ? dx5::RackDuplicateLane(g, hit.node, hit.row, &why) : dx5::RackRemoveLane(g, hit.node, hit.row, &why);
    if (!ok) return Refused(why);
    RackCommit(std::move(g), id == LANE_COPY ? "duplicate lane" : "remove lane");
}

// the rack's state after the graph changed under it (undo, a reload): what names a node that is gone goes
void RackForgetGone()
{
    const dx5::Graph& g = G();
    for (auto* set : {&g_win.rackOpened, &g_win.rackSelections})
        for (auto it = set->begin(); it != set->end();) it = g.Find(*it) ? std::next(it) : set->erase(it);
    RackResolveSelection();  // the selection follows its node
}

// ---- Selection, Layers, Pick Layer, Set Layer (08; plan G2b Task 3) ----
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

// a chain's Layers rows changed; origin[i]: the old row new row i was (-1 new), so the Pick Layers follow (08)
template <class F>
void RackChangeLayers(RackAt at, F change)
{
    dx5::LayersSpec layers;
    if (!dx5::ReadLayers(G(), at.owner, at.lane, &layers)) return Redraw();
    std::vector<int> origin;
    for (int i = 0; i < (int)layers.rows.size(); ++i) origin.push_back(i);
    if (!change(layers.rows, origin)) return Redraw();
    dx5::Graph g = G();
    std::string why;
    if (!dx5::RackSetLayers(g, at.owner, at.lane, layers, origin, &why)) return Refused(why);
    RackCommit(std::move(g), "layers");
}

void RackRemoveLayerRow(const RackHit& hit)
{
    if (hit.row < 0) return;
    if (!hit.layers) {  // a Set Layer's row
        return RackChangeAllocation(hit.node, [&](RackAllocation& a) {
            if (a.isPick || hit.row >= a.Size() || a.Size() <= 1) return false;
            a.set.rows.erase(a.set.rows.begin() + hit.row);
            return true;
        });
    }
    RackChangeLayers(hit.at, [&](auto& rows, auto& origin) {
        if (hit.row >= (int)rows.size()) return false;
        rows.erase(rows.begin() + hit.row);
        origin.erase(origin.begin() + hit.row);
        return true;
    });
}

void RackLayerRowMenu(POINT client, const RackHit& hit)
{
    dx5::LayersSpec spec;
    const bool layers = hit.layers && dx5::ReadLayers(G(), hit.at.owner, hit.at.lane, &spec);
    const int id = PickMenu(client, {RackMenuItem("Move Up", 1, layers && hit.row > 0),
                                     RackMenuItem("Move Down", 2, layers && hit.row + 1 < (int)spec.rows.size()),
                                     RackMenuItem("Remove Row", 3)}, false);
    if (id == 3) return RackRemoveLayerRow(hit);
    if (!layers || (id != 1 && id != 2)) return Redraw();
    RackChangeLayers(hit.at, [&](auto& rows, auto& origin) {
        const int to = hit.row + (id == 1 ? -1 : 1);
        if (hit.row < 0 || hit.row >= (int)rows.size() || to < 0 || to >= (int)rows.size()) return false;
        std::swap(rows[(size_t)hit.row], rows[(size_t)to]);
        std::swap(origin[(size_t)hit.row], origin[(size_t)to]);
        return true;
    });
}

// a layer chosen for a row (a Layers row: also the user's groups; WriteLayers refuses one that is no source)
void RackLayerChoice(POINT p, const RackHit& hit, bool add)
{
    std::vector<MenuItem> items;
    std::vector<dx5::LayersRow> choices;
    auto option = [&](std::string name, dx5::LayersRow row) {
        choices.push_back(std::move(row));
        items.push_back(RackMenuItem(std::move(name), (int)choices.size()));
    };
    option(LayerName(-1), {});
    for (int k = 1; k <= 8; ++k) option(LayerName(k), {k, 1, {}});
    if (hit.layers)
        for (const dx5::UserGroup& u : G().groups) option(u.name, {-1, 1, u.name});
    const int id = PickMenu(p, items, false);
    if (id < 1 || id > (int)choices.size()) return Redraw();
    const auto& choice = choices[(size_t)id - 1];
    if (!hit.layers) return RackChangeAllocation(hit.node, [&](RackAllocation& a) {
        if (a.isPick) return false;
        if (add) a.set.rows.push_back({choice.layer, 1});
        else if (hit.row >= 0 && hit.row < a.Size()) a.set.rows[(size_t)hit.row].layer = choice.layer;
        else return false;
        return true;
    });
    RackChangeLayers(hit.at, [&](auto& rows, auto& origin) {
        if (add) {
            rows.push_back(choice);
            origin.push_back(-1);
        } else {
            if (hit.row < 0 || hit.row >= (int)rows.size()) return false;
            rows[(size_t)hit.row] = choice;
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
        const auto& s = spec.rows[(size_t)hit.row];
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
        auto& row = rows[(size_t)hit.row];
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

// the note's unit: selected and scrolled into view (08 "注記を押すとその行へ飛ぶ")
void RackJumpTo(uint32_t node)
{
    for (const RackHit& h : g_win.rackHits) {
        if (h.what != SHit::Title || h.node != node || h.layers || !h.editable) continue;
        RackSelect(h.at, h.node, false);
        const RECT c = CanvasRect();
        if (h.r.top < c.top || h.r.bottom > c.bottom) g_win.rackScroll = std::max(0, g_win.rackScroll + (int)(h.r.top - c.top) - 10);
        return Redraw();
    }
    ShowInNodes(node);
}

// D56: a Set Attributes row's check, attribute or ×, or the + under the rows (each one undo step)
void RackAttrClick(POINT below, const RackHit& hit)
{
    if (!hit.editable) return;
    const dx5::Node* n = G().Find(hit.node);
    if (!n) return;
    const std::string input = hit.input >= 0 && hit.input < (int)n->inputs.size() ? n->inputs[(size_t)hit.input].name : "";
    dx5::Graph g = G();
    std::string why;
    switch (hit.what) {
    case SHit::AttrAdd:
        if (!dx5::AddAttrRow(g, hit.node, &why)) return Refused(why);
        return RackCommit(std::move(g), "add row");
    case SHit::AttrCheck: {
        const dx5::InputSlot* s = n->In(input);
        if (!s || !dx5::SetAttrRowOn(g, hit.node, input, s->off, &why)) return Refused(why);
        return RackCommit(std::move(g), "row on / off");
    }
    case SHit::AttrRemove:
        if (!dx5::RemoveAttrRow(g, hit.node, input)) return;
        return RackCommit(std::move(g), "remove row");
    case SHit::AttrName: {
        // the built-ins no other row writes, then Named… (typed)
        constexpr int kNamed = 999;
        const std::vector<std::string> choices = dx5::AttrRowChoices(G(), hit.node);
        std::vector<MenuItem> items;
        for (size_t k = 0; k < choices.size(); ++k) {
            const std::string row = "@" + choices[k];
            if (row != input && n->In(row)) continue;
            const dx5::InputDef* d = dx5::InputDefOf(G(), *n, row);
            MenuItem it = RackMenuItem(d && !d->label.empty() ? d->label : choices[k], (int)k + 1);
            it.checked = row == input;
            items.push_back(it);
        }
        items.push_back(RackMenuItem("Named\xE2\x80\xA6", kNamed));  // Named…
        const int id = PickMenu(below, items, false);
        if (!id) return Redraw();
        if (id == kNamed) {
            // a named attribute's row shows its name to edit; a built-in's starts empty
            const std::string now = dx5::AttrOfRow(input);
            const bool builtin = std::find(choices.begin(), choices.end(), now) != choices.end();
            return RackBeginEdit(hit, RackEdit::AttrName, builtin ? std::string() : now);
        }
        if (!dx5::SetAttrRowName(g, hit.node, input, choices[(size_t)id - 1], &why)) return Refused(why);
        return RackCommit(std::move(g), "row attribute");
    }
    default: return;
    }
}

// a click on the rack (not a value field: RackPress)
void RackClick(POINT p)
{
    const RackHit* h = RackHitAt(p);
    if (!h) {
        RackSelect({}, 0, false);
        return Redraw();
    }
    const RackHit hit = *h;  // a popup menu can repaint the rack
    // a hit inside an opened group's body names the body's nodes, not G()'s: only its code opens (review G2b I4)
    if (!hit.editable && hit.what != SHit::Code) return;
    const POINT below{hit.r.left, hit.r.bottom + 1};
    switch (hit.what) {
    case SHit::Title:
        if (!hit.editable) return;
        RackSelect(hit.at, hit.layers ? 0 : hit.node, hit.layers);
        return Redraw();
    case SHit::Add: return RackAddMenu(below, {hit.at.owner, hit.at.lane, hit.at.unit + 1});
    case SHit::AddEnd: return RackAddMenu(below, hit.at);
    case SHit::AddLane:
    case SHit::RemoveLane: {
        dx5::Graph g = G();
        std::string why;
        const bool add = hit.what == SHit::AddLane;
        if (!(add ? dx5::RackAddLane(g, hit.node, &why) : dx5::RackRemoveLane(g, hit.node, hit.row, &why))) return Refused(why);
        return RackCommit(std::move(g), add ? "add lane" : "remove lane");
    }
    case SHit::Code: return SetView(View::Code);
    case SHit::OpenBody:
        if (!g_win.rackOpened.erase(hit.node)) g_win.rackOpened.insert(hit.node);
        return Redraw();
    case SHit::EditGroup:
        ShowInNodes(hit.node);
        return OpenNode(hit.node);
    case SHit::Selection:
        if (!hit.editable) return;
        if (!g_win.rackSelections.erase(hit.node)) g_win.rackSelections.insert(hit.node);
        return Redraw();
    case SHit::SelectionNodes: return ShowInNodes(hit.node);
    case SHit::ConditionAdd:
    case SHit::ConditionKind:
    case SHit::ConditionMode:
    case SHit::ConditionInvert:
    case SHit::ConditionRemove:
    case SHit::ConditionAxis:
    case SHit::ConditionValue: return RackConditionClick(below, hit);
    case SHit::LayerAddRow:
        if (!hit.editable) return;
        return RackLayerChoice(below, hit, true);
    case SHit::LayerRowLayer:
        if (!hit.editable) return;
        return RackLayerChoice(below, hit, false);
    case SHit::LayerRemoveRow: return RackRemoveLayerRow(hit);
    case SHit::Override: return RackJumpTo(hit.target);
    case SHit::Order: {
        if (!hit.editable) return;
        const int choice = PickMenu(below, {RackMenuItem("In sequence", 1), RackMenuItem("Random", 2)}, false);
        if (!choice) return Redraw();
        // 08 "Order を切り替えたとき": nothing carried over; × 1 (Chance 1, the same shares) for every row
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
        if (!hit.editable) return;
        RackAllocation a;
        if (!a.Read(G(), hit.node)) return;
        if (hit.what == SHit::LayerStart)
            return RackBeginEdit(hit, RackEdit::LayerStart, std::to_string(a.Random() ? a.Seed() : a.Start()));
        if (hit.row >= 0 && hit.row < a.Size()) return RackBeginEdit(hit, RackEdit::LayerRowN, NumText(a.Amount(hit.row)));
        return;
    }
    case SHit::Level: {
        if (!hit.editable) return;
        const dx5::Node* n = G().Find(hit.node);
        return RackBeginEdit(hit, RackEdit::Level, n && !n->level.empty() ? n->level : "1");
    }
    case SHit::AttrAdd:
    case SHit::AttrCheck:
    case SHit::AttrRemove:
    case SHit::AttrName: return RackAttrClick(below, hit);
    default: break;
    }
    (void)below;
}

// a right click on the rack
void RackRightClick(POINT p)
{
    const RackHit* h = RackHitAt(p);
    if (!h) return;
    const RackHit hit = *h;
    if (!hit.editable) return;
    if (hit.what == SHit::Value) return ValueMenu(p, hit.node, hit.input, hit.axis, &hit.r);
    if (hit.what == SHit::Title && !hit.layers) return RackUnitMenu(p, hit);
    if (hit.what == SHit::LaneTitle) return RackLaneMenu(p, hit);
    if (hit.what == SHit::LayerRowLayer || hit.what == SHit::LayerRowN) return RackLayerRowMenu(p, hit);
    if (hit.what == SHit::Selection || hit.what == SHit::SelectionNodes) {
        // 08 "共有": Make Separate copies a shared value's formula into this unit's own Selection
        const bool shared = dx5::SelectionShared(G(), hit.node) != 0;
        if (PickMenu(p, {RackMenuItem("Make Separate", 1, shared), RackMenuItem("Show in Nodes", 2)}, false) == 1) {
            dx5::Graph g = G();
            if (!dx5::MakeSeparate(g, hit.node)) return Refused("this Selection is not shared");
            return RackCommit(std::move(g), "make separate");
        }
        return Redraw();
    }
}

void RackEditDone(RackEdit edit, const std::string& text)
{
    const RackHit hit = g_win.rackEditHit;
    dx5::Graph g = G();
    std::string why;
    if (edit == RackEdit::AttrName) {
        // D56: a named attribute typed for a Set Attributes row
        const dx5::Node* n = g.Find(hit.node);
        if (!n || hit.input < 0 || hit.input >= (int)n->inputs.size()) return;
        std::string name = text;
        if (!name.empty() && name[0] == '@') name.erase(0, 1);
        if (!dx5::SetAttrRowName(g, hit.node, n->inputs[(size_t)hit.input].name, name, &why)) return Refused(why);
        return RackCommit(std::move(g), "row attribute");
    }
    if (edit == RackEdit::Level) {
        if (!dx5::RackSetValueText(g, hit.node, "#level", text, &why)) return Refused(why.empty() ? "a level goes here" : why);
        G() = std::move(g);
        g_win.status.clear();
        Save("level");
        return Redraw();
    }
    if (edit == RackEdit::Condition && hit.text == "indices") {
        return RackChangeSelection(hit.node, [&](auto& rows) {
            if (hit.row < 0 || hit.row >= (int)rows.size()) return false;
            rows[(size_t)hit.row].indices = text;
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
            auto& s = rows[(size_t)hit.row];
            const bool second = hit.input == 1;
            switch (s.kind) {
            case dx5::SelKind::Every:
                if (second) s.start = std::clamp(i, 1, s.every);
                else s.every = std::max(1, i), s.start = std::min(s.start, s.every);
                break;
            case dx5::SelKind::Random:
                if (second) s.seed = std::max(0, i);  // D47: a seed is 0 or more
                else s.percent = std::clamp(v, 0.0, 100.0);
                break;
            case dx5::SelKind::Position: (second ? s.hi : s.lo) = v; break;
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
    const uint32_t id = dx5::JoinInFrame(G(), PickedNodes(), g_win.parts);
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
        if (!clip.empty()) g_clip = std::move(clip);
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
    auto ids = dx5::PasteNodes(g, omittedParts ? nodesOnly : text, x, y, &why, ViewId(), LaneAt({x, y}));
    if (ids.empty()) {
        if (!why.empty()) Refused(why);
        return;
    }

    // The core centres the node positions. Here the bounds include the drawn widths and heights, of the nodes of this
    // view only (a pasted container's inside is in its own view, at its own positions: review G2a I3).
    std::vector<uint32_t> nodes;
    double top = y, bottom = y;
    for (uint32_t id : ids)
        if (const dx5::Node* n = g.Find(id); n && InView(*n)) {
            if (nodes.empty()) top = bottom = n->y;
            top = std::min(top, n->y);
            bottom = std::max(bottom, n->y + WorldH(*n));
            nodes.push_back(id);
        }
    const double dx = -kNodeW / 2.0;
    const double dy = y - (top + bottom) / 2;
    for (uint32_t id : ids) {
        if (dx5::Node* n = g.Find(id)) {
            if (!InView(*n)) continue;
            n->x += dx;
            n->y += dy;
        } else if (const dx5::Reroute* r = g.FindReroute(id); r && dx5::ViewOf(g, id) == ViewId()) {
            dx5::MoveReroute(g, id, r->x + dx, r->y + dy);
        }
    }
    g_win.parts.clear();
    for (uint32_t id : ids)
        if (!g.Find(id) && dx5::ViewOf(g, id) == ViewId()) g_win.parts.push_back(id);
    g_win.selected = nodes.empty() ? 0 : nodes.back();
    if (g.Find(g_win.selected)) g_win.lastAddedId = g_win.selected;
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
    enum { N_OPEN = 800, N_COPY, N_UNGROUP, N_EXPAND, N_COLLAPSE, N_GROUP, N_DELETE, N_REMOVE_FROM_FRAME };
    const bool builtin = dx5::FindDef(n->type) && dx5::FindDef(n->type)->group;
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
    if (user) add("Ungroup", N_UNGROUP);
    if (n->type == "expr") add("Expand Formula into Nodes", N_EXPAND);
    if (formula) add("Collapse into Expression", N_COLLAPSE);
    if (dx5::FrameOfNode(G(), n->id)) add("Remove from Frame", N_REMOVE_FROM_FRAME);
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
        if (dx5::RemoveFromFrame(G(), nodes, inSelection ? g_win.parts : std::vector<uint32_t>{}))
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

// a number that a drag can change (unwired, no formula, not a choice, a Float or Int).
// A field holding a formula (a macro's name, vec(...)) is not dragged, its rows neither: a click opens it (08 "値のドラッグ").
bool Scrubbable(const dx5::Node& n, int input, int axis)
{
    const dx5::InputSlot& s = n.inputs[input];
    if (s.link.from || !s.expr.empty()) return false;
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
    if (!s) return;
    double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18;
    for (const dx5::Node& n : G().nodes) {
        if (!InView(n)) continue;
        x0 = std::min(x0, n.x), y0 = std::min(y0, n.y);
        x1 = std::max(x1, n.x + kNodeW), y1 = std::max(y1, n.y + WorldH(n));
    }
    for (const LaneExit& e : LaneExits()) {  // an opened container: its lane boxes and exits too
        x0 = std::min(x0, e.box.l), y0 = std::min(y0, e.box.t);
        x1 = std::max(x1, e.at.x + 80), y1 = std::max(y1, e.box.b);
    }
    if (x0 > x1) return;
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
// screen. Points are the window's client points. KEY below names a node as RunScript does: its id, or a node type the
// graph has one of ("dump" logs the ids); "last" is the last node added.
//   size W H | zoom Z | fit | view-default (pan 30 30, zoom 1) | wait MS | hold ctrl|shift | release ctrl|shift | mark | log TEXT | dump | end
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
//   expect-value KEY INPUT.x|y|z NUMBER | expect-field KEY INPUT[.x] TEXT (RackValueOf: "40 | Spacing", "ƒ @index")
//   expect-code-has TEXT | expect-code-lacks TEXT | expect-moved KEY (since mark) | expect-saves N | expect-saves-min N (since mark)
//   expect-macro-listed M|I|F3 N | expect-op KEY OP | expect-status [TEXT] (empty if omitted) | expect-node KEY
//   expect-not-moved KEY (since mark) | expect-at KEY (under the cursor) | expect-no-node KEY | expect-count N
//   alt-down: send a fresh WM_SYSKEYDOWN for Alt.
//   expect-alt-up-handled | expect-alt-up-passed: release Alt and check how the editor handles WM_SYSKEYUP.
//   expect-alt-suppressed yes|no: check whether an Alt release is pending suppression.
//   expect-frame-same-move FRAME KEY: check that the frame's bounds moved by the node's delta (since mark).
//   point exit K | point lane K: an opened container's exit of lane K (from 1) / the middle of its lane box (plan G2a)
//   expect-view body|KEY | expect-drawn KEY yes|no | expect-lane-result CONTAINER K KEY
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
    std::map<uint32_t, std::pair<double, double>> marked;  // by node id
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

// a node named as RunScript names it (an id, or a type the graph has one of; "last": the last added). An ambiguous or
// unknown name is logged, and the step's check fails.
const dx5::Node* NodeByRef(const std::string& ref)
{
    if (ref == "last") return G().Find(g_win.lastAddedId);
    std::string why;
    const uint32_t id = dx5::ScriptNodeRef(G(), ref, &why);
    if (!id) Log("editor test: %s", why.c_str());
    return G().Find(id);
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
    const dx5::Node* n = NodeByRef(w[1]);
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
    else if (what == "op") {
        const RECT t = TextRect(*n);
        *p = {r.left + Z(kNodeW) * 3 / 4, (t.top + t.bottom) / 2};
    } else if (what == "value" && w.size() > 3 && input(w[3]) >= 0) {
        const RECT v = ValueRect(*n, input(w[3]), axis);
        *p = {(v.left + v.right) / 2, (v.top + v.bottom) / 2};
    } else if (what == "adapter-top" && w.size() > 3) {
        const int k = input(w[3]);
        if (axis >= 0 || !XyzAdapter(*n, k) || (!IsPopout(*n, k) && !HasPartPorts(*n, k))) return false;
        *p = AdapterTop(*n, k);
    } else if ((what == "attrcheck" || what == "attrname") && w.size() > 3 && input(w[3]) >= 0 && n->type == "set_attr") {
        // D56: a Set Attributes row's check (its first 16 px) or attribute
        const RECT l = AttrLabelRect(*n, input(w[3]));
        *p = {what == "attrcheck" ? l.left + Z(8) : l.left + Z(40), (l.top + l.bottom) / 2};
    } else if (what == "addrow" && n->type == "set_attr") {
        const RECT a = AttrAddRect(*n);
        *p = {(a.left + a.right) / 2, (a.top + a.bottom) / 2};
    } else if (what == "in" && w.size() > 3 && input(w[3]) >= 0) *p = axis >= 0 ? PartPort(*n, input(w[3]), axis) : InPort(*n, input(w[3]));
    else if (what == "out" && w.size() > 3) *p = OutPort(*n, std::atoi(w[3].c_str()));
    else return false;
    return true;
}

LPARAM Pt(POINT p);

// the rack shown and painted (its hit records are the last paint's)
void TestShowRack()
{
    if (g_win.view != View::Rack) SetView(View::Rack);
    UpdateWindow(g_win.wnd);
}

// "point rack ...": a rack hit (the last painted that matches)
//   point rack REF title|add|open|edit|selection|addcondition|order|start|addrow|level|addlane|code|override
//   point rack REF value INPUT[.x|.y|.z] | row K layer|n|remove | removelane K | lane K
//   point rack REF laneadd K (the "+" at the top of a Merge's lane K; a Map's or an Iterate's chain: K = 1)
//   point rack REF condition K kind|mode|invert|remove|axis | condition K value C
//   point rack layers [REF LANE] WHAT ... (a chain's Layers: the drawn body's, or the chain in REF's lane LANE)
//   point rack addend [REF LANE] (the "+ Add" under the drawn body, or under that chain)
//   point rack top (the "+" at the top of the drawn body when it has no Layers, D51)
// K, C and LANE count from 1.
const RackHit* TestRackHit(const std::vector<std::string>& w, const std::string& line)
{
    TestShowRack();
    auto number = [&](size_t i) { return i < w.size() ? std::atoi(w[i].c_str()) : 0; };
    size_t i = 2;
    bool layers = false, addEnd = false;
    RackAt chain;  // Layers / addend: the chain
    uint32_t node = 0;
    if (w[i] == "top") {
        for (const RackHit& h : g_win.rackHits)
            if (h.what == SHit::Add && !h.node && !h.at.owner && h.at.unit == -1) return &h;
        return nullptr;
    }
    auto chainAt = [&]() {
        // an optional "REF LANE" naming a chain inside a container
        if (i + 1 < w.size() && !w[i + 1].empty() && std::isdigit((unsigned char)w[i + 1][0]) && w[i] != "row") {
            const dx5::Node* box = NodeByRef(w[i]);
            if (!box) return false;
            chain.owner = box->id, chain.lane = number(i + 1) - 1;
            i += 2;
        }
        return true;
    };
    if (w[i] == "addend") {
        addEnd = true, ++i;
        if (!chainAt()) return nullptr;
    } else if (w[i] == "layers") {
        layers = true, ++i;
        if (!chainAt()) return nullptr;
    } else {
        const dx5::Node* n = NodeByRef(w[i]);
        if (!n) return nullptr;
        node = n->id, ++i;
    }
    static const std::map<std::string, SHit> simple = {
        {"title", SHit::Title}, {"add", SHit::Add}, {"open", SHit::OpenBody}, {"edit", SHit::EditGroup},
        {"addcondition", SHit::ConditionAdd}, {"order", SHit::Order}, {"start", SHit::LayerStart},
        {"addrow", SHit::LayerAddRow}, {"level", SHit::Level}, {"addlane", SHit::AddLane}, {"code", SHit::Code},
        {"override", SHit::Override}, {"addattr", SHit::AttrAdd}};
    std::vector<SHit> kinds;
    int row = -1, input = -1, axis = -1;
    std::string inputName;
    const std::string what = addEnd ? "addend" : i < w.size() ? w[i] : "";
    if (addEnd) kinds = {SHit::AddEnd};
    else if (simple.count(what)) kinds = {simple.at(what)};
    else if (what == "selection") kinds = {SHit::Selection, SHit::SelectionNodes};
    else if (what == "value" && i + 1 < w.size()) {
        kinds = {SHit::Value};
        inputName = w[i + 1];
        if (dx5::PartName(inputName, nullptr, &axis)) inputName.resize(inputName.size() - 2);
    } else if (what == "row" && i + 2 < w.size()) {
        row = number(i + 1) - 1;
        kinds = {w[i + 2] == "layer" ? SHit::LayerRowLayer : w[i + 2] == "remove" ? SHit::LayerRemoveRow : SHit::LayerRowN};
    } else if (what == "attr" && i + 2 < w.size()) {
        // a Set Attributes row (D56): "attr 2 check|name|remove"
        row = number(i + 1) - 1;
        kinds = {w[i + 2] == "check" ? SHit::AttrCheck : w[i + 2] == "remove" ? SHit::AttrRemove : SHit::AttrName};
    } else if ((what == "removelane" || what == "lane" || what == "laneadd") && i + 1 < w.size()) {
        row = number(i + 1) - 1;
        kinds = {what == "lane" ? SHit::LaneTitle : what == "laneadd" ? SHit::Add : SHit::RemoveLane};
    } else if (what == "condition" && i + 2 < w.size()) {
        row = number(i + 1) - 1;
        static const std::map<std::string, SHit> parts = {
            {"kind", SHit::ConditionKind}, {"mode", SHit::ConditionMode}, {"invert", SHit::ConditionInvert},
            {"remove", SHit::ConditionRemove}, {"axis", SHit::ConditionAxis}, {"value", SHit::ConditionValue}};
        if (!parts.count(w[i + 2])) return nullptr;
        kinds = {parts.at(w[i + 2])};
        if (w[i + 2] == "value") input = number(i + 3) - 1;
    } else {
        Log("editor test: no such rack point: %s", line.c_str());
        return nullptr;
    }
    const RackHit* found = nullptr;
    for (const RackHit& h : g_win.rackHits) {
        if (std::find(kinds.begin(), kinds.end(), h.what) == kinds.end()) continue;
        if (addEnd) {
            if (h.at.owner != chain.owner || h.at.lane != chain.lane) continue;
        } else if (layers) {
            if (!h.layers || h.at.owner != chain.owner || h.at.lane != chain.lane) continue;
        } else if (h.node != node || h.layers) {
            continue;
        }
        if (row >= 0 && h.row != row) continue;
        if (what == "add" && h.row >= 0) continue;  // the header's "+", not a lane's (laneadd)
        if (input >= 0 && h.input != input) continue;
        if (!inputName.empty()) {
            const dx5::Node* n = G().Find(h.node);
            if (!n || h.input < 0 || n->inputs[(size_t)h.input].name != inputName || h.axis != axis) continue;
        }
        found = &h;
    }
    return found;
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


std::string NumText(double v)
{
    char b[32];
    std::snprintf(b, sizeof(b), "%.6g", std::fabs(v) < 1e-12 ? 0.0 : v);
    return b;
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
    } else if (c == "view-default") {
        // the view a window had before it fitted the graph on opening (pan 30, 30; zoom 1): scripts that point at
        // fixed client points start from it
        g_win.panX = 30, g_win.panY = 30, g_win.zoom = 1;
        Redraw();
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
        for (const dx5::Node& n : G().nodes) g_test.marked[n.id] = {n.x, n.y};
        g_test.markedFrames.clear();
        const auto layout = FrameLay();
        for (const dx5::Frame& f : G().frames) g_test.markedFrames[f.id] = dx5::FrameBox(G(), f.id, layout);
        g_test.savesAtMark = g_win.saves;
    } else if (c == "log") {
        Log("editor test: %s", Rest(line, 1).c_str());
    } else if (c == "dump") {
        for (const dx5::Node& n : G().nodes) {
            const RECT r = NodeRect(n);
            Log("editor test: node %u (%s) at (%ld, %ld)-(%ld, %ld)", n.id, n.type.c_str(), r.left, r.top, r.right, r.bottom);
        }
    } else if (c == "end") {
        TestEnd();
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
    } else if (c == "point" && w.size() >= 3 && w[1] == "rack") {
        const RackHit* found = TestRackHit(w, line);
        if (!found) return Check(false, "no such point: " + line);
        g_test.cursor = {(found->r.left + found->r.right) / 2, (found->r.top + found->r.bottom) / 2};
        if (!In(CanvasRect(), g_test.cursor)) return Check(false, "outside the rack's view (rack-scroll): " + line);
        PostMouse(WM_MOUSEMOVE, g_test.cursor);
    } else if (c == "rack-scroll") {
        // rack-scroll PX: the rack scrolled to PX from its top (as the wheel does)
        TestShowRack();
        g_win.rackScroll = std::max(0, (int)num(1));
        Redraw();
        UpdateWindow(g_win.wnd);
    } else if (c == "rack-select" || c == "rack-drag") {
        // rack-select REF: a click on the unit's header. rack-drag REF to REF2|end body|end REF2 LANE: its header
        // dragged to the gap before REF2's unit (or a chain's end); the drop line must show exactly when RackCanDrop
        // says yes, then it is let go there.
        TestShowRack();
        const dx5::Node* n = w.size() > 1 ? NodeByRef(w[1]) : nullptr;
        const auto title = std::find_if(g_win.rackHits.begin(), g_win.rackHits.end(), [&](const RackHit& h) {
            return n && h.what == SHit::Title && h.node == n->id && !h.layers && h.editable;
        });
        if (title == g_win.rackHits.end()) return Check(false, "no unit: " + line);
        const POINT start = {(title->r.left + title->r.right) / 2, (title->r.top + title->r.bottom) / 2};
        if (!In(CanvasRect(), start)) return Check(false, "unit outside the rack's view: " + line);
        if (c == "rack-select") {
            SendMessageW(g_win.wnd, WM_LBUTTONDOWN, MK_LBUTTON, Pt(start));
            SendMessageW(g_win.wnd, WM_LBUTTONUP, 0, Pt(start));
            UpdateWindow(g_win.wnd);
            return;
        }
        if (w.size() < 4 || w[2] != "to") return Check(false, "expected: rack-drag REF to REF2|end body|end REF2 LANE");
        const RackAt from = title->at;
        RackAt to{};
        bool known = false;
        if (w[3] == "layers") {
            to = {0, 0, 0}, known = true;  // above the drawn body's Layers
        } else if (w[3] == "end") {
            if (w.size() == 5 && w[4] == "body") to = {0, 0, (int)dx5::RackModel(G()).size()}, known = true;
            else if (w.size() == 6) {
                if (const dx5::Node* box = NodeByRef(w[4])) {
                    to.owner = box->id, to.lane = (int)num(5) - 1;
                    to.unit = (int)dx5::RackChainUnits(G(), to.owner, to.lane).size();
                    known = true;
                }
            }
        } else if (const dx5::Node* m = NodeByRef(w[3])) {
            for (const RackHit& h : g_win.rackHits)
                if (h.what == SHit::DropGap && h.node == m->id && h.row != 1) to = h.at, known = true;
        }
        const auto gap = std::find_if(g_win.rackHits.begin(), g_win.rackHits.end(),
                                      [&](const RackHit& h) { return known && h.what == SHit::DropGap && h.at == to; });
        if (gap == g_win.rackHits.end()) return Check(false, "no gap: " + line);
        const POINT end{std::max(start.x, gap->r.left + 4), gap->r.top + 2};
        if (!In(CanvasRect(), end)) return Check(false, "gap outside the rack's view: " + line);
        SendMessageW(g_win.wnd, WM_LBUTTONDOWN, MK_LBUTTON, Pt(start));
        SendMessageW(g_win.wnd, WM_MOUSEMOVE, MK_LBUTTON, Pt(end));
        UpdateWindow(g_win.wnd);
        const bool can = dx5::RackCanDrop(G(), from.owner, from.lane, from.unit, to.owner, to.lane, to.unit);
        const bool shown = g_win.rackDropLine >= 0 && g_win.rackHits[(size_t)g_win.rackDropLine].at == to;
        Check(can == shown && (can || g_win.rackDropLine < 0), line + (can ? " (the drop line)" : " (no drop line)"));
        SendMessageW(g_win.wnd, WM_LBUTTONUP, 0, Pt(end));
        UpdateWindow(g_win.wnd);
    } else if (c == "expect-rack") {
        TestShowRack();
        const std::string tree = RackTreeText(G(), dx5::RackModel(G()));
        Check(tree == Rest(line, 1), line + " (it is " + tree + ")");
    } else if (c == "expect-rack-row") {
        TestShowRack();
        const auto it = w.size() > 2 ? g_win.rackRows.find(w[1] + "|" + w[2]) : g_win.rackRows.end();
        const std::string actual = it == g_win.rackRows.end() ? "(no such row)" : it->second;
        Check(actual == Rest(line, 3), line + " (it is " + actual + ")");
    } else if (c == "report-time") {
        ed::SetEditorTime(num(1));
        UpdateWindow(g_win.wnd);
    } else if (c == "wheel") {
        POINT sp = g_test.cursor;
        ClientToScreen(g_win.wnd, &sp);
        SendMessageW(g_win.wnd, WM_MOUSEWHEEL, MAKEWPARAM(0, (short)num(1)), MAKELPARAM(sp.x, sp.y));
        UpdateWindow(g_win.wnd);
    } else if (c == "expect-rack-scroll") {
        Check(g_win.rackScroll == (int)num(1), line + " (it is " + std::to_string(g_win.rackScroll) + ")");
    } else if (c == "expect-rack-note") {
        TestShowRack();
        const std::string want = Rest(line, 2) == "-" ? "" : Rest(line, 2);
        const auto it = w.size() > 1 ? g_win.rackNotes.find(w[1]) : g_win.rackNotes.end();
        const std::string actual = it == g_win.rackNotes.end() ? "(no such unit)" : it->second;
        Check(actual == want, line + " (it is " + actual + ")");
    } else if (c == "expect-rack-message") {
        TestShowRack();
        Check(g_win.rackMessage == Rest(line, 1), line + " (it is " + g_win.rackMessage + ")");
    } else if (c == "expect-summary" || c == "expect-override") {
        // expect-summary REF TEXT | expect-override REF [TEXT]: the unit's Selection summary / its Order's note
        TestShowRack();
        const dx5::Node* n = w.size() > 1 ? NodeByRef(w[1]) : nullptr;
        std::string actual;
        for (const RackHit& hit : g_win.rackHits)
            if (n && hit.node == n->id &&
                (c == "expect-summary" ? hit.what == SHit::Selection || hit.what == SHit::SelectionNodes : hit.what == SHit::Override))
                actual = hit.text;
        Check(n && actual == Rest(line, 2), line + " (it is " + actual + ")");
    } else if (c == "expect-layer-preview") {
        // the layer each element draws (from 1), as the graph evaluates now
        const auto result = dx5::Evaluate(G(), ValueCtx());
        std::string layers;
        for (const auto& e : result.elements) layers += (layers.empty() ? "" : " ") + std::to_string(e.source + 1);
        Check(layers == Rest(line, 1), line + " (it is " + layers + ")");
    } else if (c == "expect-row-shade") {
        TestShowRack();
        const int row = (int)num(1);
        Check(w.size() == 3 && row >= 1 && row <= (int)g_win.rackShades.size() && g_win.rackShades[(size_t)row - 1] == (w[2] == "on"), line);
    } else if (c == "expect-value-boxes-aligned") {
        TestShowRack();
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
        Check(count >= 2 && aligned, line + " (" + std::to_string(count) + " visible boxes)");
    } else if (c == "point" && w.size() == 3 && (w[1] == "exit" || w[1] == "lane")) {
        // point exit K | point lane K: an opened container's exit of lane K (from 1), or the middle of its lane box
        const int lane = (int)num(2) - 1;
        const auto exits = LaneExits();
        if (lane < 0 || lane >= (int)exits.size()) return Check(false, "no such point: " + line);
        const LaneExit& e = exits[(size_t)lane];
        g_test.cursor = ToScreen(w[1] == "exit" ? e.at : dx5::Pt{(e.box.l + e.box.r) / 2, (e.box.t + e.box.b) / 2});
        PostMouse(WM_MOUSEMOVE, g_test.cursor);
    } else if (c == "expect-view") {
        // expect-view body|REF: the node view shows the drawn body, or that container's inside
        const uint32_t view = ViewId();
        bool ok = false;
        if (w.size() == 2 && w[1] == "body") ok = view == 0;
        else if (w.size() == 2 && view) {
            const dx5::Node* n = NodeByRef(w[1]);  // an opened container shares the graph its view is in
            ok = n && n->id == view;
        }
        Check(g_win.view == View::Nodes && ok, line + " (it is " + (view ? std::to_string(view) : "body") + ")");
    } else if (c == "expect-drawn") {
        // expect-drawn REF yes|no: the node is in the view shown (drawn, picked by a click)
        const dx5::Node* n = w.size() == 3 ? NodeByRef(w[1]) : nullptr;
        Check(n && (w[2] == "yes") == InView(*n), line);
    } else if (c == "expect-lane-result") {
        // expect-lane-result CONTAINER K REF: lane K's (from 1) result is that node
        const dx5::Node* box = w.size() == 4 ? NodeByRef(w[1]) : nullptr;
        const dx5::Node* n = w.size() == 4 ? NodeByRef(w[3]) : nullptr;
        const int lane = (int)num(2) - 1;
        Check(box && n && lane >= 0 && lane < (int)box->results.size() && box->results[(size_t)lane] == n->id, line);
    } else if (c == "point") {
        POINT p{};
        // "point X Y" (both numbers; "point 3 title" names node 3)
        auto number = [](const std::string& s) { return !s.empty() && (std::isdigit((unsigned char)s[0]) || s[0] == '-'); };
        if (w.size() >= 3 && number(w[1]) && number(w[2])) p = {(long)num(1), (long)num(2)};
        else if (w.size() < 2 || !NodePoint(w, &p)) return Check(false, "no such point: " + line);
        g_test.cursor = p;
        PostMouse(WM_MOUSEMOVE, p);
    } else if (c == "down") {
        if (GetActiveWindow() != g_win.wnd) Log("editor test: the window activated (it was not active)"), SetActiveWindow(g_win.wnd);  // as a real press does
        g_test.down = true;
        g_testHeld.insert(VK_LBUTTON);
        PostMouse(WM_LBUTTONDOWN, g_test.cursor);
    } else if (c == "up") {
        g_test.down = false;
        g_testHeld.erase(VK_LBUTTON);
        PostMouse(WM_LBUTTONUP, g_test.cursor);
    } else if (c == "click") {
        if (GetActiveWindow() != g_win.wnd) Log("editor test: the window activated (it was not active)"), SetActiveWindow(g_win.wnd);  // as a real press does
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
    } else if (c == "code-apply") {
        // the code view with this text, applied (Ctrl+Enter)
        SetView(View::Code);
        if (!g_win.code) return Check(false, "no code view: " + line);
        SetWindowTextW(g_win.code, ToEdit(Rest(line, 1)).c_str());
        ApplyCodeNow();
    } else if (c == "expect-no-edit-box") {
        Check(!g_win.edit, line);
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
            std::vector<uint32_t> ids;  // the members named as the script names nodes
            for (const std::string& ref : Words(args.substr(frame.name.size())))
                if (const dx5::Node* n = NodeByRef(ref)) ids.push_back(n->id);
            auto members = frame.nodes;
            std::sort(ids.begin(), ids.end());
            std::sort(members.begin(), members.end());
            return ids == members;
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
        std::string shown;
        for (const dx5::Frame* f : dx5::FramesInDrawOrder(G())) names.push_back(f->name), shown += " " + f->name;
        Check(std::vector<std::string>(w.begin() + 1, w.end()) == names, line + " (it is" + shown + ")");
    } else if (c == "expect-reroute-pos") {
        const dx5::Reroute* r = w.size() == 4 ? TestReroute(num(1)) : nullptr;
        Check(r && std::abs(r->x - num(2)) < 1e-8 && std::abs(r->y - num(3)) < 1e-8, line);
    } else if (c == "expect-reroutes") {
        const size_t count = G().reroutes.size();
        Check(w.size() == 2 && count == num(1), line + " (it is " + std::to_string(count) + ")");
    } else if (c == "expect-via") {
        if (w.size() != 4 || (w[3] != "yes" && w[3] != "no"))
            return Check(false, "expected: expect-via KEY INPUT yes|no");
        const dx5::Node* n = NodeByRef(w[1]);
        std::string input = w[2];
        int axis = -1;
        if (dx5::PartName(input, nullptr, &axis)) input.resize(input.size() - 2);
        const dx5::InputSlot* in = n ? n->In(input) : nullptr;
        Check(in && ((axis < 0 ? in->link : in->part[axis]).via != 0) == (w[3] == "yes"), line);
    } else if (c == "expect-node") {
        Check(NodeByRef(w.size() > 1 ? w[1] : "") != nullptr, line);
    } else if (c == "expect-no-overlap") {
        // no two node cards of the shown view touch (design 09 "自動の並べ方")
        const dx5::ArrangeLayout at = ArrangeLayoutNow();
        bool ok = true;
        const uint32_t view = ViewId();
        for (const dx5::Node& a : G().nodes)
            for (const dx5::Node& b : G().nodes) {
                if (a.id >= b.id || a.owner != view || b.owner != view) continue;
                const dx5::Box p = at.nodeBox(a), q = at.nodeBox(b);
                if (p.l < q.r && q.l < p.r && p.t < q.b && q.t < p.b) {
                    Log("editor test: %s #%u and %s #%u overlap", a.type.c_str(), a.id, b.type.c_str(), b.id);
                    ok = false;
                }
            }
        Check(ok, line);
    } else if (c == "expect-pos") {
        const dx5::Node* n = w.size() == 4 ? NodeByRef(w[1]) : nullptr;
        if (n) Log("editor test: %s at (%g, %g)", w[1].c_str(), n->x, n->y);
        Check(n && std::abs(n->x - std::atof(w[2].c_str())) <= 0.5 && std::abs(n->y - std::atof(w[3].c_str())) <= 0.5, line);
    } else if (c == "expect-no-node") {
        Check(w.size() == 2 && !NodeByRef(w[1]), line);
    } else if (c == "expect-at") {
        const dx5::Node* n = w.size() == 2 ? NodeByRef(w[1]) : nullptr;
        Check(n && In(NodeRect(*n), g_test.cursor), line);
    } else if (c == "expect-count") {
        const size_t n = G().nodes.size();
        Check(w.size() == 2 && n == num(1), line + " (it is " + std::to_string(n) + ")");
    } else if (c == "expect-title") {
        const dx5::Node* n = w.size() > 1 ? NodeByRef(w[1]) : nullptr;
        const std::string t = n ? NodeTitle(G(), *n) : "(no node)";
        Check(t == Rest(line, 2), line + " (it is " + t + ")");
    } else if (c == "expect-title-color") {
        const dx5::Node* n = w.size() == 3 ? NodeByRef(w[1]) : nullptr;
        const dx5::Node* reference = w.size() == 3 ? NodeByRef(w[2]) : nullptr;
        Check(n && reference && TitleColor(*n) == TitleColor(*reference), line);
    } else if (c == "expect-field") {
        // expect-field KEY INPUT[.x] TEXT: the field as the node view and the rack show it (RackValueOf: "40 | Spacing"
        // for a macro, "ƒ @index * 10" for a field's formula)
        const dx5::Node* n = w.size() > 3 ? NodeByRef(w[1]) : nullptr;
        std::string base = w.size() > 3 ? w[2] : "";
        int axis = -1;
        if (dx5::PartName(base, nullptr, &axis)) base = base.substr(0, base.size() - 2);
        std::string t = "(no input)";
        if (n && n->In(base)) {
            const dx5::RackValue v = dx5::RackValueOf(G(), n->id, base, axis, ValueCtx());
            t = v.text + (v.name.empty() ? "" : " | " + v.name);
        }
        Check(t == Rest(line, 3), line + " (it is " + t + ")");
    } else if (c == "expect-const" || c == "expect-link" || c == "expect-value") {
        const dx5::Node* n = w.size() > 2 ? NodeByRef(w[1]) : nullptr;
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
            const dx5::Node* source = NodeByRef(w[4]);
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
        const dx5::Node* n = NodeByRef(w[1]);
        const dx5::InputSlot* in = n ? n->In(w[2]) : nullptr;
        const dx5::Node* from = in ? G().Find(in->part[axis].from) : nullptr;
        const dx5::Node* want = w[4] == "none" ? nullptr : NodeByRef(w[4]);
        const bool matches = in && (w[4] == "none" ? !in->part[axis].from : from && want && from->id == want->id);
        Check(matches, line + " (it is " + (from ? from->type + " " + std::to_string(from->id) : "(no wire)") + ")");
    } else if (c == "expect-popout") {
        if (w.size() != 4 || (w[3] != "yes" && w[3] != "no"))
            return Check(false, "expected: expect-popout KEY INPUT yes|no");
        const dx5::Node* n = NodeByRef(w[1]);
        const dx5::InputSlot* in = n ? n->In(w[2]) : nullptr;
        const std::string t = !in ? "(no input)" : IsPopout(*n, (int)(in - n->inputs.data())) ? "yes" : "no";
        Check(t == w[3], line + " (it is " + t + ")");
    } else if (c == "expect-adapter") {
        const dx5::Node* n = w.size() > 3 ? NodeByRef(w[1]) : nullptr;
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
        const dx5::Node* n = NodeByRef(w[2]);
        const auto nm = n ? g_test.marked.find(n->id) : g_test.marked.end();
        const auto fm = f != frames.rend() ? g_test.markedFrames.find(f->id) : g_test.markedFrames.end();
        if (nm == g_test.marked.end() || fm == g_test.markedFrames.end()) return Check(false, "no marked position: " + line);
        const dx5::Box before = fm->second, after = dx5::FrameBox(G(), f->id, FrameLay());
        const double dx = n->x - nm->second.first, dy = n->y - nm->second.second;
        Check(std::abs(after.l - before.l - dx) < 1e-8 && std::abs(after.r - before.r - dx) < 1e-8 &&
              std::abs(after.t - before.t - dy) < 1e-8 && std::abs(after.b - before.b - dy) < 1e-8, line);
    } else if (c == "expect-same-move") {
        const dx5::Node* a = w.size() == 3 ? NodeByRef(w[1]) : nullptr;
        const dx5::Node* b = w.size() == 3 ? NodeByRef(w[2]) : nullptr;
        const auto ma = a ? g_test.marked.find(a->id) : g_test.marked.end();
        const auto mb = b ? g_test.marked.find(b->id) : g_test.marked.end();
        Check(ma != g_test.marked.end() && mb != g_test.marked.end() &&
              std::abs((a->x - ma->second.first) - (b->x - mb->second.first)) < 1e-8 &&
              std::abs((a->y - ma->second.second) - (b->y - mb->second.second)) < 1e-8, line);
    } else if (c == "expect-moved" || c == "expect-not-moved") {
        const dx5::Node* n = w.size() > 1 ? NodeByRef(w[1]) : nullptr;
        auto it = n ? g_test.marked.find(n->id) : g_test.marked.end();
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
        const dx5::Node* n = w.size() > 1 ? NodeByRef(w[1]) : nullptr;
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
        ReportFocus();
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
            // the macros' values: in AE from the idle hook at the current time (SetEditorMacros), not from a render
            // (another frame's); the editor on its own takes what its stand-in reports
            MacroSnapshot macros;
            if (!g_win.macrosFromIdle && MacroValues(s->target.origin, &macros) &&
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
            const RackHit* hit = RackHitAt(p);
            if (hit && hit->what == SHit::Value && hit->editable) {
                RackPress(*hit);
            } else if (hit && hit->what == SHit::Title && hit->editable) {
                // a unit's header: selected, and dragged to move it (08 "ドラッグで並べ替え")
                RackSelect(hit->at, hit->layers ? 0 : hit->node, hit->layers);
                g_win.rackDragFrom = hit->at;
                g_win.rackDragScroll = g_win.rackScroll;
                g_win.drag = Drag::RackUnit;
                SetCapture(h);
                Redraw();
            } else {
                RackClick(p);
            }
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
        } else if (hi.what == Hit::AttrAdd || hi.what == Hit::AttrLabel) {
            // D56: a Set Attributes row's check or attribute, or + Add Row: as the rack's (one undo step each)
            g_win.selected = hi.node;
            const dx5::Node* n = G().Find(hi.node);
            if (!n) return 0;
            RackHit rh;
            rh.node = hi.node, rh.input = hi.index;
            rh.editable = g_win.frames.empty() || !g_win.frames.back().readOnly;
            rh.what = hi.what == Hit::AttrAdd ? SHit::AttrAdd : hi.axis == 0 ? SHit::AttrCheck : SHit::AttrName;
            rh.r = hi.what == Hit::AttrAdd ? AttrAddRect(*n) : AttrLabelRect(*n, hi.index);
            RackAttrClick({rh.r.left, rh.r.bottom + 1}, rh);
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
            if (n->type == "attr") er.bottom = er.top + Z(kRowH);  // an Attribute's name: one line, Enter applies it
            BeginEdit(er, n->text, g_win.zFont, n->type == "expr");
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
        if (d == Drag::RackUnit) {
            const int gap = g_win.moved ? RackDropAt(p) : -1;
            g_win.rackDropLine = -1;
            if (gap >= 0) RackMove(g_win.rackDragFrom, g_win.rackHits[(size_t)gap].at);
            Redraw();
            return 0;
        }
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
                    if (!InView(n)) continue;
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
                    if (dx5::ViewOf(G(), frame.id) != ViewId()) continue;
                    const RECT r = FrameRect(frame.id, layout);
                    if (r.left >= box.left && r.top >= box.top && r.right <= box.right && r.bottom <= box.bottom &&
                        !PartPicked(frame.id))
                        g_win.parts.push_back(frame.id);
                }
                for (const dx5::Reroute& reroute : G().reroutes) {
                    if (dx5::ViewOf(G(), reroute.id) != ViewId()) continue;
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
            // let go on an opened container's exit: the lane's result (plan G2a)
            if (const int lane = toNode ? -1 : ExitAt(p); lane >= 0 && !g_win.wireReroute && !g_win.lifted) {
                if (OutType(G(), g_win.dragNode, g_win.dragIndex) != dx5::Type::Geometry)
                    Refused("the result of a lane is geometry");
                else if (dx5::SetLaneResult(G(), ViewId(), lane, g_win.dragNode, &why)) {
                    g_win.status.clear();
                    Save("lane result");
                } else {
                    Refused(why);
                }
                Redraw();
                return 0;
            }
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
            HitInfo hi = g_win.view == View::Nodes ? HitTest(p) : HitInfo{};
            if (g_win.view == View::Rack)  // a rack's value field (08 "Macros からドラッグ")
                if (const RackHit* rh = RackHitAt(p); rh && rh->what == SHit::Value && rh->editable) {
                    hi = {Hit::Value, rh->node, rh->input};
                    hi.axis = rh->axis;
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
                if (const uint32_t id = IntoView(dx5::PlaceMacroNodeK(G(), g_win.macroDragKind, g_win.macroDragK, x, y), {x, y})) {
                    g_win.lastAddedId = id;
                    g_win.selected = id, g_win.multi.clear(), g_win.parts.clear();
                    Save("add macro node");
                }
            }
            g_win.macroDragK = -1;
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
                    const bool rack = g_win.view == View::Rack;
                    if (id && !id->choices.empty()) ValueMenu(p, n->id, g_win.dragIndex, -1, rack ? &g_win.rackScrubRect : nullptr);
                    else if (rack) BeginValueEditAt(*n, g_win.dragIndex, g_win.rackScrubRect, g_win.font, g_win.dragAxis);
                    else BeginValueEdit(*n, g_win.dragIndex, g_win.dragAxis);
                }
            }
        }
        Redraw();
        return 0;
    }
    case WM_MOUSEWHEEL: {
        // the rack scrolls under a dragged unit too, to reach a gap out of view (review G2b I5)
        if (!s || (g_win.drag != Drag::None && !(g_win.drag == Drag::RackUnit && g_win.view == View::Rack))) return 0;
        POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};  // screen coordinates
        ScreenToClient(h, &p);
        if (!In(CanvasRect(), p)) return 0;
        if (g_win.view == View::Rack) {
            // the rack scrolls (it is taller than the window)
            const RECT c = CanvasRect();
            const int most = std::max(0, g_win.rackHeight - (int)(c.bottom - c.top) + 20);
            static int rest = 0;
            g_win.rackScroll = std::clamp(g_win.rackScroll - WheelNotches(GET_WHEEL_DELTA_WPARAM(w), &rest) * 3 * kSInH, 0, most);
            Redraw();
            return 0;
        }
        if (g_win.view != View::Nodes) return 0;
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
            g_win.dragNode = dx5::LazyNodeAt(G(), ToGraph(p), FrameLay().nodeBox, ViewId());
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
        if (s && g_win.view == View::Rack && g_win.drag == Drag::None) {
            RackRightClick({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
            return 0;
        }
        if (!s || g_win.view != View::Nodes) return 0;
        const POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        const HitInfo hi = HitTest(p);
        if (hi.what == Hit::Canvas) AddMenu(p);
        else if (hi.what == Hit::Value) ValueMenu(p, hi.node, hi.index, hi.axis);
        else if (hi.what == Hit::AttrLabel) {
            // D56: a Set Attributes row's label: Remove Row
            const dx5::Node* n = G().Find(hi.node);
            if (n && PickMenu(p, {RackMenuItem("Remove Row", 1)}, false) == 1) {
                if (dx5::RemoveAttrRow(G(), hi.node, n->inputs[(size_t)hi.index].name)) Save("remove row");
            }
            Redraw();
        }
        else if (hi.what == Hit::Title || hi.what == Hit::GroupOpen || hi.what == Hit::OpRow || hi.what == Hit::ExprText) {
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
        const HitInfo hi = HitTest(p);
        // outside the node view only the Macros panel's rename: HitTest reads the node view's layout
        if (g_win.view != View::Nodes && (In(CanvasRect(), p) || hi.what != Hit::Macro)) return Proc(h, WM_LBUTTONDOWN, w, l);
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
        if (w == VK_F12) {
            ShowDebugWindow();  // the editor on its own only (the host decides)
            return 0;
        }
        if ((w == VK_DELETE || w == 'X') && g_win.view == View::Rack && !Held(VK_CONTROL)) {
            // 08 "X で消す"; not while a header is held (the drag names the unit by its place: review G2b I2)
            if (g_win.drag == Drag::None) {
                RackResolveSelection();
                RackRemove(g_win.rackSelected);
            }
        } else if ((w == VK_DELETE || w == 'X') && g_win.view == View::Nodes) {
            if (Held(VK_CONTROL)) DeletePickedKeepingLinks(w == 'X');
            else DeletePicked();
        } else if (w == 'A' && (Held(VK_CONTROL) || Held(VK_SHIFT)) && g_win.view == View::Nodes) {
            POINT cp = CursorInEditor();
            if (!In(CanvasRect(), cp)) cp = {CanvasRect().left + 40, CanvasRect().top + 40};
            AddMenu(cp, true);
        } else if (w == 'C' && Held(VK_CONTROL) && g_win.view == View::Nodes) {
            g_clip = dx5::CopyNodes(G(), PickedItems());
        } else if (w == 'V' && Held(VK_CONTROL) && g_win.view == View::Nodes) {
            if (g_win.drag == Drag::None) PastePicked(g_clip, "paste");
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
        if (g_escHook) UnhookWindowsHookEx(g_escHook), g_escHook = nullptr;
        WindowGone(gone);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}

}  // namespace

// Esc in the editor never reaches AE's main loop: AE takes an Esc it sees there as the sign to halt the next script it
// runs ("Execution halted": 4 of 11 runs with Esc posted to the editor, none when it was sent past the loop; dev-log 6,
// 12/14 21:30 and 12/15). A message hook on AE's main thread hands an Esc meant for the editor's windows (its edit
// boxes, its menus) to them at once and leaves AE an empty message (plan G3b3 Task 2).
bool EditorOwns(HWND h)
{
    for (int steps = 0; h && steps < 8; ++steps) {
        if (h == g_win.wnd) return true;
        HWND up = GetParent(h);
        if (!up) up = GetWindow(h, GW_OWNER);
        h = up;
    }
    return false;
}
LRESULT CALLBACK EscHook(int code, WPARAM removal, LPARAM l)
{
    MSG* m = reinterpret_cast<MSG*>(l);
    // not while a menu is open: its own loop reads Esc (AE's loop does not run then)
    if (code == HC_ACTION && removal == PM_REMOVE && m && g_win.wnd && !g_menu &&
        (m->message == WM_KEYDOWN || m->message == WM_KEYUP || m->message == WM_CHAR) && m->wParam == VK_ESCAPE &&
        EditorOwns(m->hwnd)) {
        const MSG esc = *m;
        m->message = WM_NULL;
        SendMessageW(esc.hwnd, esc.message, esc.wParam, esc.lParam);
    }
    return CallNextHookEx(g_escHook, code, removal, l);
}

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
    if (wnd && !g_escHook) g_escHook = SetWindowsHookExW(WH_GETMESSAGE, EscHook, nullptr, GetCurrentThreadId());
    if (wnd) ShowWindow(wnd, SW_SHOWNORMAL);
    // the whole graph in view: the new core places nodes read from code by its own layout (left of 0 too)
    if (wnd) FitAll();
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

// the layer time at AE's current time indicator (plan G3b3): the values are made at it
void SetEditorTime(double seconds)
{
    if (seconds == g_win.time) return;
    Log("editor: time %g", seconds);
    g_win.time = seconds;
    // drawn again only when the graph reads the time (playback moves it 5 times a second: G3b3 final review I2)
    if (g_win.wnd && g_win.s && dx5::Serialize(g_win.s->graph).find("time") != std::string::npos) Redraw();
}

void SetEditorMacros(const MacroSnapshot& macros)
{
    g_win.macrosFromIdle = true;
    if (macros.known == g_win.macros.known && macros.values == g_win.macros.values) return;
    std::string line;
    for (dx5::MacroKind kind : dx5::kMacroKinds)
        for (int k = 0; k < dx5::MacroDefFor(kind).count; ++k)
            if (macros.Knows(kind, k)) {
                char b[96];
                std::snprintf(b, sizeof b, " %s%d %g", dx5::MacroDefFor(kind).titlePrefix, k + 1, macros.At(kind, k)[0]);
                line += b;
            }
    Log("editor: macros at %g:%s", g_win.time, line.c_str());
    g_win.macros = macros;
    if (g_win.wnd) Redraw();
}

void GraphReloaded(HWND wnd)
{
    if (wnd != g_win.wnd) return;
    if (g_win.drag == Drag::Grab || g_win.drag == Drag::Move || IsRightDrag(g_win.drag) || g_win.drag == Drag::RackUnit) {
        if (g_win.drag == Drag::Grab || g_win.drag == Drag::Move) ClearMove();
        g_win.drag = Drag::None;
        g_win.rightPath.clear();
        if (GetCapture() == wnd) ReleaseCapture();
    }
    // the graph changed outside (AE's undo): an opened Expression or group (a copy) closes, and so does an opened
    // container that is gone, with what is opened above them; the opened containers still there stay (plan G2a)
    size_t keep = 0;
    while (keep < g_win.frames.size() && g_win.frames[keep].container) {
        const dx5::Node* c = FrameGraph((int)keep - 1).Find(g_win.frames[keep].node);
        if (!c || !IsContainerNode(*c)) break;
        ++keep;
    }
    if (keep < g_win.frames.size()) {
        const Frame first = g_win.frames[keep];
        g_win.frames.resize(keep);
        g_win.panX = first.panX, g_win.panY = first.panY, g_win.zoom = first.zoom;
    }
    g_win.multi.clear();
    g_win.parts.clear();
    g_win.rackDropLine = -1;
    if (g_win.s) RackForgetGone();
    if (g_win.selected && g_win.s && (!G().Find(g_win.selected) || !InView(*G().Find(g_win.selected)))) g_win.selected = 0;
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
