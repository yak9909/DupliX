#pragma once

#include "dxg5/graph.h"

namespace dx5 {

uint32_t NewViewId(Graph& g);
void RerouteRoot(const Graph& g, uint32_t reroute, uint32_t* node, int* output);
std::vector<uint32_t> ViaChain(const Graph& g, const Link& l);
bool TidyViewParts(Graph& g);
void CarryViewParts(const Graph& previous, Graph* out);
uint32_t FrameOfNode(const Graph& g, const std::string& key);
uint32_t FrameOfReroute(const Graph& g, uint32_t reroute);

}  // namespace dx5
