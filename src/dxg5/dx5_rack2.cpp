// DupliX 2: the rack made from the code's chains (design 08): the Layers unit.
#include "dxg5/rack2.h"

#include <algorithm>

#include "dxg5/edit.h"
#include "dxg5/value.h"

namespace dx5 {

namespace {

// a constant input: no wire into it or its components
bool Constant(const InputSlot* s) { return s && !s->link.from && !HasAdapter(*s); }

// the wires out of node `id` (whole and component ones)
int Uses(const Graph& g, uint32_t id)
{
    int n = 0;
    for (const Node& x : g.nodes)
        for (const InputSlot& s : x.inputs) {
            n += s.link.from == id;
            for (const Link& l : s.part) n += l.from == id;
        }
    return n;
}

// a merge input's row: layer(k, count: c) with constant arguments, or chain |> points(1)
bool RowOf(const Graph& g, const Node& n, LayersRow* row)
{
    if (n.type == "layer") {
        const InputSlot* k = n.In("layer");
        const InputSlot* c = n.In("count");
        if (!Constant(k) || !Constant(c)) return false;
        const int64_t layer = AsInt(k->value);
        row->layer = layer < 1 ? -1 : (int)std::min<int64_t>(layer, kNumLayers);
        row->count = (int)std::clamp<int64_t>(AsInt(c->value), 1, kNumLayers);
        row->chain.clear();
        return true;
    }
    if (n.type == "points") {
        const InputSlot* c = n.In("count");
        const InputSlot* geo = n.In("geometry");
        if (!Constant(c) || AsInt(c->value) != 1 || !geo || !geo->link.from || geo->link.output != 0) return false;
        for (const InputSlot& s : n.inputs)
            if (&s != geo && !Constant(&s)) return false;
        const Node* chain = g.Find(geo->link.from);
        if (!chain) return false;
        *row = LayersRow{};
        row->chain = chain->key;
        return true;
    }
    return false;
}

const char* kMergeInputs = "abcdefghijklmnopqrstuvwxyz";

}  // namespace

bool ReadLayers(const Graph& g, uint32_t topPlacement, LayersSpec* out)
{
    const Node* top = g.Find(topPlacement);
    const InputSlot* geo = top ? top->In("geometry") : nullptr;
    if (!geo || HasAdapter(*geo)) return false;
    LayersSpec s;
    if (!geo->link.from) {
        s.rows = {LayersRow{}};
        *out = s;
        return true;
    }
    const Node* src = g.Find(geo->link.from);
    if (!src || geo->link.output != 0) return false;
    if (src->type == "layer") {
        LayersRow r;
        if (!RowOf(g, *src, &r)) return false;
        s.rows = {r};
        *out = s;
        return true;
    }
    if (src->type != "merge") return false;
    for (const char* c = kMergeInputs; *c; c++) {
        const InputSlot* in = src->In(std::string(1, *c));
        if (!in || !in->link.from) continue;
        const Node* x = g.Find(in->link.from);
        LayersRow r;
        if (in->link.output != 0 || !x || !RowOf(g, *x, &r)) return false;
        s.rows.push_back(r);
    }
    *out = s;
    return true;
}

bool WriteLayers(Graph& g, uint32_t topPlacement, const LayersSpec& spec)
{
    LayersSpec old;
    if (!ReadLayers(g, topPlacement, &old)) return false;
    if (spec.rows.size() > 26) return false;
    for (const LayersRow& r : spec.rows) {
        if (!r.chain.empty() && !g.FindKey(r.chain)) return false;
        if (r.chain.empty() && (r.layer > kNumLayers || r.count < 1 || r.count > kNumLayers)) return false;
    }
    Node* top = g.Find(topPlacement);
    const double x = top->x - 260, y = top->y;
    // the old rows go (a left chain stays); the merge stays, so its key (and a from: on it) does
    uint32_t merge = 0;
    if (const uint32_t src = top->In("geometry")->link.from) {
        const Node* s = g.Find(src);
        if (s->type == "merge") {
            merge = src;
            std::vector<uint32_t> rows;
            for (InputSlot& in : g.Find(merge)->inputs)
                if (in.link.from) rows.push_back(in.link.from), in.link = {};
            for (uint32_t id : rows)
                if (!Uses(g, id)) RemoveNode(g, id);
        } else {
            g.Find(topPlacement)->In("geometry")->link = {};
            if (!Uses(g, src)) RemoveNode(g, src);
        }
    }
    const bool thisLayer = spec.rows.empty() || (spec.rows.size() == 1 && spec.rows[0].chain.empty() &&
                                                 spec.rows[0].layer < 1 && spec.rows[0].count <= 1);
    if (thisLayer) {
        g.Find(topPlacement)->In("geometry")->link = {};
        if (merge && !Uses(g, merge)) RemoveNode(g, merge);
        return true;
    }
    if (!merge) merge = AddNode(g, "merge", UniqueKey(g, "layers"), x, y);
    const std::string head = g.Find(merge)->key;
    for (size_t i = 0; i < spec.rows.size(); i++) {
        const LayersRow& r = spec.rows[i];
        const std::string input(1, kMergeInputs[i]);
        const double ry = y - 60 + 70.0 * (double)i;
        uint32_t row = 0;
        if (r.chain.empty()) {
            row = AddNode(g, "layer", UniqueKey(g, head + "_" + input), x - 220, ry);
            g.Find(row)->In("layer")->value = Value::I(r.layer < 1 ? -1 : r.layer);
            g.Find(row)->In("count")->value = Value::I(r.count);
        } else {
            row = AddNode(g, "points", UniqueKey(g, head + "_" + input), x - 220, ry);
            g.Find(row)->In("count")->value = Value::I(1);
            g.Find(row)->In("geometry")->link = {g.FindKey(r.chain)->id, 0};
        }
        g.Find(merge)->In(input)->link = {row, 0};
    }
    g.Find(topPlacement)->In("geometry")->link = {merge, 0};
    return true;
}

}  // namespace dx5
