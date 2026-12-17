// DupliX 2 (design 09 "Frame と Reroute", "線の操作"; plan F2): the node view's frames and reroutes, and the
// operations on wires. The names and arguments are the old core's (src/dxg5/viewparts.h), with node ids for keys.
// A view is a container's id (0: the drawn body); a Merge's lanes share its view. A frame holds the parts of one view.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "dxg6/graph.h"

namespace dx5 {

// A new id for a frame or a reroute (the nodes' id space).
uint32_t NewViewId(Graph& g);
// The node and output a reroute's chain starts at (0 when it starts at nothing, or loops).
void RerouteRoot(const Graph& g, uint32_t reroute, uint32_t* node, int* output);
// The reroutes a link passes, from its last one back towards its source.
std::vector<uint32_t> ViaChain(const Graph& g, const Link& l);
// Drops what points at nothing: a link's via whose chain does not start at the link's source or that crosses views,
// reroutes no link or open end uses, frame members that are gone, parent cycles, empty frames. True when it changed.
bool TidyViewParts(Graph& g);
// After reading code again: `previous`'s frames and reroutes, kept where the node ids and wires (the same source id and
// output into the same node id and input) are still in `out` (design 09 "コードを読み直したとき").
void CarryViewParts(const Graph& previous, Graph* out);
uint32_t FrameOfNode(const Graph& g, uint32_t node);
uint32_t FrameOfReroute(const Graph& g, uint32_t reroute);
// The view of a node (its owner), a reroute (its source node's, else its waiting input's node's) or a frame (its first
// member's: a node, a reroute, then a child frame). 0 for anything else.
uint32_t ViewOf(const Graph& g, uint32_t part);

struct Pt { double x = 0, y = 0; };
struct Box { double l = 0, t = 0, r = 0, b = 0; };

// A new frame around the nodes and reroutes of the first one's view (the others are left out), in the innermost frame
// holding them all; they leave the frames they were in. 0 when there is nothing to hold.
uint32_t JoinInFrame(Graph& g, const std::vector<uint32_t>& nodes, const std::vector<uint32_t>& reroutes);
// The frame goes; what it held moves to its parent.
bool RemoveFrame(Graph& g, uint32_t frame);
// The parts leave their frames for those frames' parents.
bool RemoveFromFrame(Graph& g, const std::vector<uint32_t>& nodes, const std::vector<uint32_t>& reroutes);
// Moving a part (node, reroute or frame) onto a frame: when it is in no frame, or in an ancestor of that frame, and of
// the frame's view. Never into itself or its descendants.
bool CanAttachToFrame(const Graph& g, uint32_t part, uint32_t frame);
bool AttachToFrame(Graph& g, const std::vector<uint32_t>& ids, uint32_t frame);
bool DetachFromFrames(Graph& g, const std::vector<uint32_t>& ids);
bool RenameFrame(Graph& g, uint32_t frame, const std::string& name);
bool MoveFrame(Graph& g, uint32_t frame, double dx, double dy);

struct FrameLayout {
    std::function<Box(const Node&)> nodeBox;
    double rerouteR = 6;
    double pad = 12;
    double titleH = 22;
    uint32_t view = 0;  // FrameAt and FrameToAttach look at this view's frames only
};

Box FrameBox(const Graph& g, uint32_t frame, const FrameLayout& at);
uint32_t FrameAt(const Graph& g, Pt p, const FrameLayout& at);
// The view's frames, parents before children (stored order within a depth).
std::vector<const Frame*> FramesInDrawOrder(const Graph& g, uint32_t view = 0);
uint32_t FrameToAttach(const Graph& g, Pt p, const FrameLayout& at, const std::vector<uint32_t>& excluded);

// ---- wires (design 09 "線の操作") ----
// A wire's cubic Bezier controls from output a to input b, and the curve as 25 points.
std::array<Pt, 4> WireControls(Pt a, Pt b, double minDx);
std::vector<Pt> WireCurve(Pt a, Pt b, double minDx);
bool SegmentsCross(Pt a, Pt b, Pt c, Pt d, Pt* at);
bool SegmentHitsBox(Pt a, Pt b, const Box& box);

struct WireRef {
    uint32_t to = 0;
    std::string input;
    int axis = -1;  // -1 for a whole input, 0..2 for a component
};

// A drawn piece of a wire: from its source (an output or a reroute) to an input, or to a reroute (a leg the wires
// through that reroute share), or from a reroute waiting for a source to its input.
struct WireLeg {
    uint32_t endReroute = 0;  // a shared leg ending at this reroute, or 0 when it ends at wire
    WireRef wire;
    std::vector<Pt> points;
    uint32_t openInput = 0;  // the reroute at the unconnected end of an input
    // a wire across views (plan F3c): inside, from a source outside (the editor's outPort puts it at the view's inlet);
    // outside, into a node in a container of the view (the editor's inPort puts it at the outermost container that is
    // in the view, however deep the node is: F3c M1, plan G3b2). Cut like any wire; no reroute, no dropping a node on it.
    bool across = false;
};

struct LegLayout {
    std::function<Pt(uint32_t node, int output)> outPort;
    std::function<Pt(const WireRef&)> inPort;
    double minDx = 40;
    uint32_t view = 0;  // the legs of the wires whose two ends are in this view
};

std::vector<WireLeg> BuildLegs(const Graph& g, const LegLayout& at);

struct Crossing { size_t leg = 0; Pt at; };
// The legs a drawn path crosses, each at its first crossing (the path's first 256 points).
std::vector<Crossing> PathCrossings(const std::vector<WireLeg>& legs, const std::vector<Pt>& path);
// Ctrl+RMB: cuts the wires the path crosses (a leg before a reroute cuts every wire through it). Returns the count.
int CutWires(Graph& g, const std::vector<WireLeg>& legs, const std::vector<Pt>& path);
// Shift+RMB: one reroute per source the path crosses, at the mean of its crossings, in the innermost frame there.
std::vector<uint32_t> AddReroutes(Graph& g, const std::vector<WireLeg>& legs, const std::vector<Pt>& path,
                                  const std::function<Box(const Frame&)>& frameBox);
// The reroute goes; the wires through it stay, through its source.
bool RemoveReroute(Graph& g, uint32_t reroute);
bool MoveReroute(Graph& g, uint32_t reroute, double x, double y);
// A reroute with one loose end: from `source` (an output, or a reroute as source.via) waiting for an input, or (`to`)
// at an unwired input waiting for a source. 0 when there is no such source or the input is wired.
uint32_t AddLooseReroute(Graph& g, Pt at, const Link& source, uint32_t to = 0, const std::string& input = {});
// Wires a waiting reroute's input from `source` through it; a reroute's source into an input through it. Refused (why)
// as Connect refuses, and for a wire across views.
bool ConnectRerouteEnd(Graph& g, uint32_t reroute, const Link& source, std::string* why);
bool ConnectVia(Graph& g, uint32_t reroute, uint32_t to, const std::string& input, std::string* why);

// ---- dropping a node on a wire (design 09 "線の上にノードを落とす") ----
// The visible socket of the highest type priority (Geometry > Color > Vector, Rotation > Float > Int > Bool > others),
// the first of them; -1 when there is none.
int MainInput(const Graph& g, const Node& n);
int MainOutput(const Graph& g, const Node& n);
// A node with a main input and output; one not newly added only when no wire touches it.
bool CanInsertOnWire(const Graph& g, uint32_t node, bool newlyAdded);
// The wire (not touching the node) with a segment in the node's box nearest its top-left corner.
bool WireUnderNode(const Graph& g, const std::vector<WireLeg>& legs, uint32_t node, const Box& nodeBox, WireRef* hit);
// The wire's source into the node's main input (when its type fits; the wire's reroutes go with it), the node's main
// output into the wire's input (when it fits; else the wire is taken off). All or nothing (why).
bool InsertOnWire(Graph& g, uint32_t node, const WireRef& wire, std::string* why);

struct OffsetLayout {
    std::function<Box(const Node&)> nodeBox;
    double margin = 40;
};

// Auto-Offset: makes room around an inserted node by moving its downstream (or, towardUpstream, its upstream) in its
// own view.
void AutoOffset(Graph& g, uint32_t inserted, bool towardUpstream, const OffsetLayout& at);

// ---- the automatic placement (design 09 "自動の並べ方", D53) ----
struct ArrangeLayout {
    std::function<Box(const Node&)> nodeBox;                        // world box at the node's x, y
    std::function<double(const Node&, const std::string&)> inputY;  // an input's socket, from the node's top
    std::function<double(const Node&, int)> outputY;                // an output's socket, from the node's top
    double margin = 40;                                             // the room kept between nodes
};
// Places `toPlace` (nodes new since the edit, a unit the rack moved): one put between two nodes goes right of the one
// above and its downstream moves right as one; the others go left of what they feed, where there is room. Then only
// the nodes they overlap move, the shortest way. Each view (owner) apart; reroutes stay.
void ArrangeAdded(Graph& g, const std::set<uint32_t>& toPlace, const ArrangeLayout& at);
// The ids in `after` that `before` has not.
std::set<uint32_t> NewNodes(const Graph& before, const Graph& after);

// ---- deleting and detaching keeping the links (design 09 "Ctrl+X・Ctrl+Delete", "Alt+ドラッグ") ----
bool IsGroupInterfaceNode(const Node& node);
// Ctrl+X / Ctrl+Delete: the nodes go (a container with what it holds), their wires reconnected from a fitting input;
// selected reroutes go keeping their wires; selected frames go with what they hold.
bool DeleteKeepingLinks(Graph& g, const std::vector<uint32_t>& ids);
// Alt+drag: the nodes stay, cut out of their wires as DeleteKeepingLinks would, the wires between them kept.
bool DetachKeepingLinks(Graph& g, const std::vector<uint32_t>& ids);

// ---- Lazy Connect (design 09 "Alt+RMB") ----
// The view's one node containing p, else the one with the box corner or edge midpoint nearest p.
uint32_t LazyNodeAt(const Graph& g, Pt p, const std::function<Box(const Node&)>& nodeBox, uint32_t view = 0);
bool LazyConnect(Graph& g, uint32_t from, uint32_t to, std::string* why);
// Would Connect take this wire? (The graph is untouched.)
bool CanConnect(const Graph& g, uint32_t from, int output, uint32_t to, const std::string& input);

// ---- menus (design 09 "追加のメニュー", "合うノードの検索メニュー") ----
inline constexpr const char* kNodeMenuCategories[] = {"Generate", "Set", "Geometry", "Input", "Math",
                                                     "Utility",  "Zone", "Group",    "Output"};
// The category's nodes, those without a submenu first, then each submenu's together. In an Expression only the value
// nodes; nested (inside a container or a group): no Output.
std::vector<const NodeDef*> NodeMenuDefs(const char* category, bool inExpression, bool nested);
// The macro's own name ("" when it has the default "Macro 3").
std::string MacroOwnName(const Graph& g, MacroKind kind, int k);

struct LinkSearchItem {
    std::string type, label;
    int socket = 0;
    int macro = -1;  // zero-based index in the family identified by type
};
// The rows "Node ▸ Socket" that take what is dragged from a socket (an output: the inputs that take its type; an input:
// the outputs it takes), in the menu's order, the macros as "Macro ▸ M3 (name)", then "Reroute".
std::vector<LinkSearchItem> LinkSearchItems(const Graph& g, uint32_t from, bool fromIsOutput, int socket,
                                            bool inExpression = false, bool nested = false, int axis = -1);

}  // namespace dx5
