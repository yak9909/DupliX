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

// ---- Selection (08 "Selection"): a Set unit's list of conditions, counted on the copies of the level it writes ----
enum class SelKind { Index, Every, Random, Position };
enum class SelMode { Add, Intersect, Subtract };  // OR, AND, AND NOT with the rows above (the first row's is unused)
struct SelRow {
    SelKind kind = SelKind::Index;
    SelMode mode = SelMode::Intersect;
    bool invert = false;
    std::string indices = "0";  // Index: "3", "1, 3, 5", "10-20"
    int every = 2, start = 0;   // Every: index % every == start
    double percent = 50;        // Random: random() < percent / 100
    int seed = 1;               // Random: the Random node's salt (1 or more)
    int axis = 0;               // Position: 0 x, 1 y, 2 z; lo <= position.axis <= hi
    double lo = 0, hi = 0;
};
struct SelectionSpec {
    std::vector<SelRow> rows;  // empty: all (the input unwired)
    bool broken = false;       // the nodes are not the fixed shape: shown as formula
    std::string formula;
};
// The fixed shape: per row "condition -> (Invert: NOT) -> Boolean Math with the rows above", folded from the left,
// constants on the right, in a Frame labelled Selection. Intersect with Invert is the same nodes as Subtract: it
// reads as Subtract.
SelectionSpec ReadSelection(const Graph& g, uint32_t setNode);
// Writes the block (made anew; when other Sets take the same block, they take the new one too). Rows empty: the
// input unwired and the block gone. False (graph untouched): no selection input, or a row it cannot write.
bool WriteSelection(Graph& g, uint32_t setNode, const SelectionSpec& spec);
// "All", "Index of circle = 1, 3, 5 and Random 50%", "... and 2 more"; broken: "ƒ <formula>"
std::string SelectionSummary(const Graph& g, uint32_t setNode);
// The name of the placement that made the level the Set writes ("circle", "grid"); "copy" for the leaves or none.
std::string SelectionNoun(const Graph& g, uint32_t setNode);
// 0: the block is this Set's alone; else a number (1, 2, ...) shared by every Set that takes the same block.
int SelectionShared(const Graph& g, uint32_t setNode);
// The block copied for this Set alone (the others keep the old one). False when it is not shared or broken.
bool MakeSeparate(Graph& g, uint32_t setNode);

}  // namespace dx5
