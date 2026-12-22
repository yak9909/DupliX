// DupliX 2 (plan F4): what the rack's files share (dx6_rack.cpp, dx6_rack_layers.cpp). Not for the editor.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "dxg6/graph.h"
#include "dxg6/rack2.h"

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
// the group call the reader put before candidate merge m because its lanes start with it (plan E, decision 3); 0: none
uint32_t SharedCall(const Graph& g, const Node& m);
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


// ---- the Picks an edit carries with it (rack2.h "edits") ----
struct HeldPick {
    uint32_t id = 0, merge = 0;
    bool known = false;  // its value is in the fixed shape
    bool all = false;    // no Selection
    PickLayerSpec spec;
};
std::vector<HeldPick> HoldPicks(const Graph& g);  // the rack's order
// After the edit; origin[i]: the lane of `merge` that lane i was (-1: new). False (why): a Pick would have other candidates.
bool FollowPicks(Graph& g, const std::vector<HeldPick>& held, uint32_t merge, const std::vector<int>& origin, std::string* why);

}  // namespace rackx
}  // namespace dx5
