// DupliX 2: the rack made from the code's chains (design 08). This part: the Layers unit (08 "Layers"; 04 "pick and
// Layers"; D28, D30). The Layers is only the candidates' merge feeding the chain's top placement; which copy draws
// which candidate is a Pick Layer's (pick(..., from: <the merge's key>)), not the Layers'.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dxg5/graph.h"

namespace dx5 {

// One candidate row: a layer row layer(k, count: c), or a left chain's row (`chain |> points(1)`).
struct LayersRow {
    int layer = -1;     // -1 This Layer, 1..8 (a chain's row: unused)
    int count = 1;      // a layer row of count 2 or more spreads over that many layers (design 04)
    std::string chain;  // a left chain's name (the key of the node that ends it), or ""
};
struct LayersSpec {
    std::vector<LayersRow> rows;  // empty, or one This Layer row: the geometry null
};

// The Layers of the chain whose top placement is topPlacement: the merge feeding its geometry, each input a
// layer(k, count: c) with constant arguments or a chain |> points(1); a lone layer(k) there reads as one row; nothing
// there is one This Layer row. False: not that shape (a text unit).
bool ReadLayers(const Graph& g, uint32_t topPlacement, LayersSpec* out);
// Writes the rows into the merge feeding topPlacement's geometry: the same merge node when there is one (its key
// stays, so a from: on it stays), else a new one keyed "layers" (UniqueKey). The old rows' layer and points nodes
// go; a left chain stays. No rows, or one This Layer row: the merge goes and the geometry is null. No pick is added
// or changed (a Pick Layer is its own unit). False when topPlacement is not a placement with a geometry input, or
// its geometry is something else than Layers (it is not overwritten).
bool WriteLayers(Graph& g, uint32_t topPlacement, const LayersSpec& spec);

}  // namespace dx5
