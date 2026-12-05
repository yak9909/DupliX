#pragma once

#include <array>
#include <cstddef>
#include <functional>

#include "dxg5/graph.h"

namespace dx5 {

uint32_t NewViewId(Graph& g);
void RerouteRoot(const Graph& g, uint32_t reroute, uint32_t* node, int* output);
std::vector<uint32_t> ViaChain(const Graph& g, const Link& l);
bool TidyViewParts(Graph& g);
void CarryViewParts(const Graph& previous, Graph* out);
uint32_t FrameOfNode(const Graph& g, const std::string& key);
uint32_t FrameOfReroute(const Graph& g, uint32_t reroute);

struct Pt { double x = 0, y = 0; };
struct Box { double l = 0, t = 0, r = 0, b = 0; };

uint32_t JoinInFrame(Graph& g, const std::vector<std::string>& nodeKeys, const std::vector<uint32_t>& reroutes);
bool RemoveFrame(Graph& g, uint32_t frame);
bool RemoveFromFrame(Graph& g, const std::vector<std::string>& nodeKeys, const std::vector<uint32_t>& reroutes);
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
};

Box FrameBox(const Graph& g, uint32_t frame, const FrameLayout& at);
uint32_t FrameAt(const Graph& g, Pt p, const FrameLayout& at);
std::vector<const Frame*> FramesInDrawOrder(const Graph& g);
uint32_t FrameToAttach(const Graph& g, Pt p, const FrameLayout& at, const std::vector<uint32_t>& excluded);

std::array<Pt, 4> WireControls(Pt a, Pt b, double minDx);
std::vector<Pt> WireCurve(Pt a, Pt b, double minDx);
bool SegmentsCross(Pt a, Pt b, Pt c, Pt d, Pt* at);
bool SegmentHitsBox(Pt a, Pt b, const Box& box);

struct WireRef {
    uint32_t to = 0;
    std::string input;
    int axis = -1;  // -1 for a whole input, 0..2 for a component
};

struct WireLeg {
    uint32_t endReroute = 0;  // a shared leg ending at this reroute, or 0 when it ends at wire
    WireRef wire;
    std::vector<Pt> points;
    uint32_t openInput = 0;  // the reroute at the unconnected end of an input
};

struct LegLayout {
    std::function<Pt(uint32_t node, int output)> outPort;
    std::function<Pt(const WireRef&)> inPort;
    double minDx = 40;
};

std::vector<WireLeg> BuildLegs(const Graph& g, const LegLayout& at);

struct Crossing { size_t leg = 0; Pt at; };
std::vector<Crossing> PathCrossings(const std::vector<WireLeg>& legs, const std::vector<Pt>& path);
int CutWires(Graph& g, const std::vector<WireLeg>& legs, const std::vector<Pt>& path);
std::vector<uint32_t> AddReroutes(Graph& g, const std::vector<WireLeg>& legs, const std::vector<Pt>& path,
                                  const std::function<Box(const Frame&)>& frameBox);
bool RemoveReroute(Graph& g, uint32_t reroute);
bool MoveReroute(Graph& g, uint32_t reroute, double x, double y);
uint32_t AddLooseReroute(Graph& g, Pt at, const Link& source, uint32_t to = 0, const std::string& input = {});
bool ConnectRerouteEnd(Graph& g, uint32_t reroute, const Link& source, std::string* why);
bool ConnectVia(Graph& g, uint32_t reroute, uint32_t to, const std::string& input, std::string* why);

int MainInput(const Graph& g, const Node& n);
int MainOutput(const Graph& g, const Node& n);
bool CanInsertOnWire(const Graph& g, uint32_t node, bool newlyAdded);
bool WireUnderNode(const Graph& g, const std::vector<WireLeg>& legs, uint32_t node, const Box& nodeBox, WireRef* hit);
bool InsertOnWire(Graph& g, uint32_t node, const WireRef& wire, std::string* why);

struct OffsetLayout {
    std::function<Box(const Node&)> nodeBox;
    double margin = 40;
};

void AutoOffset(Graph& g, uint32_t inserted, bool towardUpstream, const OffsetLayout& at);

bool IsGroupInterfaceNode(const Node& node);
bool DeleteKeepingLinks(Graph& g, const std::vector<uint32_t>& ids);
bool DetachKeepingLinks(Graph& g, const std::vector<uint32_t>& ids);

uint32_t LazyNodeAt(const Graph& g, Pt p, const std::function<Box(const Node&)>& nodeBox);
bool LazyConnect(Graph& g, uint32_t from, uint32_t to, std::string* why);
bool CanConnect(const Graph& g, uint32_t from, int output, uint32_t to, const std::string& input);

inline constexpr const char* kNodeMenuCategories[] = {
    "Generate", "Set", "Geometry", "Input", "Math", "Utility", "Group", "Zone", "Output"
};
std::vector<const NodeDef*> NodeMenuDefs(const char* category, bool inExpression, bool nested);
std::string MacroOwnName(const Graph& g, MacroKind kind, int k);

struct LinkSearchItem {
    std::string type, label;
    int socket = 0;
    int macro = -1;  // zero-based index in the family identified by type
};
std::vector<LinkSearchItem> LinkSearchItems(const Graph& g, uint32_t from, bool fromIsOutput, int socket,
                                            bool inExpression = false, bool nested = false, int axis = -1);

}  // namespace dx5
