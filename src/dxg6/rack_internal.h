// DupliX 2 (plan F4): what the rack's files share (dx6_rack.cpp, dx6_rack_layers.cpp). Not for the editor.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "dxg6/graph.h"

namespace dx5 {
namespace rackx {

// the node in n's first geometry input (0: none)
uint32_t Up(const Graph& g, const Node& n);
// the places that take id's geometry: geometry inputs, and a container's results
int GeoReaders(const Graph& g, uint32_t id);
// layer, layer_range
bool IsLayerSource(const Node& n);
// a user's group called as a source (given no geometry)
bool IsSourceGroupCall(const Graph& g, const Node& n, int guard = 0);
// a candidate merge whose every lane is one source (a group call the reader put before it counts as its lanes with
// result 0)
bool IsLayersMerge(const Graph& g, const Node& m, int guard = 0);
// the head of the chain that ends at `end` (stops at a candidate merge)
const Node* HeadOf(const Graph& g, uint32_t end);
// the change of depth of a unit (02 "3 つの種類")
int DepthOfNode(const Graph& g, const Node& n, int guard = 0);
// a unit's title: a user's group's name, else NodeDef::label
std::string Title(const Graph& g, const Node& n);

// the inputs and container lanes that take node id's geometry
struct Takers {
    std::vector<std::pair<uint32_t, std::string>> inputs;
    std::vector<std::pair<uint32_t, size_t>> lanes;
};
Takers TakersOf(const Graph& g, uint32_t id);
// each taker given node id's geometry (0: none)
void Give(Graph& g, const Takers& t, uint32_t id);

}  // namespace rackx
}  // namespace dx5
