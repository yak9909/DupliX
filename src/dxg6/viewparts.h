// DupliX 2 (design 09 "Frame と Reroute", "線の操作"; plan F2): the node view's frames and reroutes, and the
// operations on wires. The names and arguments are the old core's (src/dxg5/viewparts.h), with node ids for keys.
// A view is a container's id (0: the drawn body); a Merge's lanes share its view. A frame holds the parts of one view.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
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

}  // namespace dx5
