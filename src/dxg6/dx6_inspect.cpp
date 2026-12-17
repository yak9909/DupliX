// DupliX 2: the debug window's probe (inspect.h). The evaluation itself copies what the probed node received and made
// (dx6_eval.cpp GeoOf / Field, dx6_map.cpp ApplyUnit, MapNode and IterateNode): nothing is evaluated a second way.
#include "dxg6/inspect.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <set>

#include "dxg6/graph.h"
#include "dxg6/rack_internal.h"

namespace dx5 {

bool Evaluator::ProbePath() const
{
    if (!probe_ || !probe_->at || !probe_->out || probe_->out->found) return false;
    const std::vector<int>& want = probe_->at->copy;
    for (size_t i = 0; i < probe_->path.size(); i++)
        if (probe_->path[i] != (i < want.size() ? want[i] : 0)) return false;
    return true;
}

bool Evaluator::ProbeOn(const Node& n, int output) const
{
    return probe_ && probe_->at && n.id == probe_->at->node && output == probe_->at->output && ProbePath();
}

bool Evaluator::ProbeInside(const Node& container) const
{
    if (!probe_ || !probe_->at) return false;
    const Node* x = g_.Find(probe_->at->node);
    for (size_t steps = 0; x && x->owner && steps <= g_.nodes.size(); ++steps) {
        if (x->owner == container.id) return true;
        x = g_.Find(x->owner);
    }
    return false;
}

void Evaluator::ProbeCount(size_t depth, size_t count)
{
    if (!probe_ || !probe_->out || !ProbePath()) return;
    std::vector<int>& c = probe_->out->copyCount;
    if (c.size() <= depth) c.resize(depth + 1, 0);
    c[depth] = static_cast<int>(count);
}

void Evaluator::ProbeTake(const Node& n, const GeoIn& in, const GeoIn& out, bool whole)
{
    Inspection& r = *probe_->out;
    r.found = true;
    r.in = in;
    r.out = out;
    r.wholeLevel = whole;
    if (n.type != "merge") return;
    // its lanes as the merge just made them (the same cache: no second evaluation)
    size_t first = 0;
    for (uint32_t lane : n.results) {
        InspectLane l;
        l.received = in;
        l.out = lane ? GeoOf(lane, 0) : in;
        l.first = first;
        l.count = AsTree(l.out)->count;
        first += l.count;
        r.lanes.push_back(l);
    }
}

void Evaluator::ProbeValue(const Node& n, const Column& c)
{
    (void)n;
    Inspection& r = *probe_->out;
    r.found = true;
    r.value = true;
    r.values = c;
    // the unit whose input is being evaluated: the innermost geometry node on the stack, else (inside map / iterate,
    // above every node evaluated since) the unit ApplyUnit is applying
    const size_t floor = applying_.empty() ? 0 : applying_.back().second;
    for (size_t i = stack_.size(); i-- > floor;) {
        const Node* u = g_.Find(stack_[i]);
        const NodeDef* d = u ? Def(u->type) : nullptr;
        if (d && !d->outputs.empty() && d->outputs[0].type == Type::Geometry) {
            r.readBy = u->id;
            return;
        }
    }
    if (!applying_.empty()) r.readBy = applying_.back().first;
}

bool Inspect(const Graph& g, const EvalContext& ctx, const InspectAt& at, Inspection* out, dxg::EvalResult* drawn)
{
    *out = Inspection{};
    // the Output: what its input made (the evaluation reads that directly), drawn flattened
    if (const Node* o = g.Find(at.node); o && o->type == "output") {
        const InputSlot* s = o->In("geometry");
        if (!s || !s->link.from) {
            if (drawn) *drawn = Evaluate(g, ctx);
            out->why = "nothing wired into the Output";
            return false;
        }
        InspectAt up = at;
        up.node = s->link.from, up.output = s->link.output;
        const bool found = Inspect(g, ctx, up, out, drawn);
        out->in = out->out;
        out->lanes.clear();
        return found;
    }
    Evaluator::Probe probe;
    probe.at = &at;
    probe.out = out;
    dxg::EvalResult res = EvaluateProbed(g, ctx, &probe);
    if (drawn) *drawn = std::move(res);
    if (out->found) {
        // a lane that starts from a source takes nothing the merge is given (design 02 "merge")
        if (const Node* m = g.Find(at.node))
            for (size_t k = 0; k < out->lanes.size() && k < m->results.size(); k++) {
                const Node* head = m->results[k] ? rackx::HeadOf(g, m->results[k]) : nullptr;
                out->lanes[k].ignoresInput = head && (rackx::IsLayerSource(*head) || rackx::IsSourceGroupCall(g, *head));
            }
        return true;
    }
    for (size_t i = 0; i < out->copyCount.size(); i++) {
        const int want = i < at.copy.size() ? at.copy[i] : 0;
        if (out->copyCount[i] <= 0) {
            out->why = "no copies here (0)";
            return false;
        }
        if (want < 0 || want >= out->copyCount[i]) {
            out->why ="no copy " + std::to_string(want) + " (0.." + std::to_string(out->copyCount[i] - 1) + ")";
            return false;
        }
    }
    out->why = "not evaluated";
    return false;
}

std::string LayerLabel(int layer) { return layer < 0 ? "This Layer" : "Layer " + std::to_string(layer + 1); }

namespace {

// entry k's visible content (null: a leaf)
const Geometry* ChildOf(const Geometry& g, size_t k)
{
    if (k >= g.child.size() || g.child[k] < 0 || (size_t)g.child[k] >= g.subs.size()) return nullptr;
    return g.subs[(size_t)g.child[k]].get();
}

std::string Copies(size_t n) { return std::to_string(n) + (n == 1 ? " copy" : " copies"); }

// subs[index[k]] (null: none there)
const Geometry* SubAt(const Geometry& g, const std::vector<int32_t>& index, size_t k)
{
    if (k >= index.size() || index[k] < 0 || (size_t)index[k] >= g.subs.size()) return nullptr;
    return g.subs[(size_t)index[k]].get();
}

// per level below the outermost: the fewest and the most copies an entry of the level above holds
void Levels(const Geometry& g, size_t depth, std::vector<std::pair<size_t, size_t>>* lv, std::set<const Geometry*>* seen)
{
    if (!seen->insert(&g).second) return;
    for (size_t k = 0; k < g.count; k++) {
        const Geometry* c = ChildOf(g, k);
        if (!c) continue;
        if (lv->size() <= depth + 1) lv->resize(depth + 2, {SIZE_MAX, 0});
        auto& m = (*lv)[depth + 1];
        m.first = std::min(m.first, c->count), m.second = std::max(m.second, c->count);
        Levels(*c, depth + 1, lv, seen);
    }
}

constexpr size_t kMaxRows = 5000;

void Rows(const Geometry& g, int depth, size_t cap, std::vector<TreeRow>* out)
{
    const auto pickCol = g.attrs.find("pick");
    for (size_t k = 0; k < g.count; k++) {
        if (out->size() >= kMaxRows) return;
        if (k == cap) {
            TreeRow r;
            r.depth = depth, r.text = "\xE2\x80\xA6 and " + std::to_string(g.count - cap) + " more";
            out->push_back(r);
            return;
        }
        char id[32];
        std::snprintf(id, sizeof id, "%llx", (unsigned long long)(k < g.id.size() ? g.id[k] : 0));
        TreeRow r;
        r.depth = depth, r.level = &g, r.entry = k, r.child = ChildOf(g, k);
        r.text = "[" + std::to_string(k) + "] id=" + id;
        r.text += r.child ? " -> " + Copies(r.child->count) : " leaf: " + LayerLabel(LayerOf(g, k));
        const Geometry* cands = SubAt(g, g.cand, k);
        const Geometry* before = SubAt(g, g.candRow, k);
        if (pickCol != g.attrs.end() && k < pickCol->second.i.size() && pickCol->second.i[k] != kNoPick)
            r.text += " pick=" + std::to_string(pickCol->second.i[k]) +
                      (cands ? " of " + std::to_string(cands->count) + " candidates" : std::string(" (no candidates here)"));
        r.nested = r.child || cands || before;
        const Geometry* c = r.child;
        out->push_back(std::move(r));
        if (c) Rows(*c, depth + 1, cap, out);
        // the candidates as placed and the row before the pick (design: the debug window's tree list)
        for (const auto& [tag, sub] : {std::pair<const char*, const Geometry*>{"candidates", cands}, {"before the pick", before}}) {
            if (!sub || out->size() >= kMaxRows) continue;
            TreeRow t;
            t.depth = depth + 1, t.level = sub, t.child = sub, t.tag = tag, t.nested = sub->count > 0;
            t.text = std::string(tag) + ": " + Copies(sub->count);
            out->push_back(std::move(t));
            Rows(*sub, depth + 2, cap, out);
        }
    }
}

}  // namespace

std::string DescribeSummary(const GeoIn& in)
{
    if (in.layerValue) return "layer value: " + LayerLabel(in.layer);
    if (!in.geo || in.geo->count == 0) return "empty";
    std::vector<std::pair<size_t, size_t>> lv(1, {in.geo->count, in.geo->count});
    std::set<const Geometry*> seen;
    Levels(*in.geo, 0, &lv, &seen);
    std::string s = std::to_string(lv.size()) + (lv.size() == 1 ? " level, " : " levels, ") + Copies(in.geo->count);
    for (size_t d = 1; d < lv.size(); d++) {
        const auto& m = lv[d];
        s += "; level " + std::to_string(d) + " holds " +
             (m.first == m.second ? Copies(m.first) + " each" : std::to_string(m.first) + "-" + Copies(m.second));
    }
    return s;
}

std::vector<TreeRow> TreeRows(const GeoIn& in, size_t cap)
{
    std::vector<TreeRow> rows;
    if (in.layerValue || !in.geo || in.geo->count == 0) {
        TreeRow r;
        r.text = DescribeSummary(in);
        rows.push_back(r);
        return rows;
    }
    Rows(*in.geo, 0, cap, &rows);
    if (rows.size() >= kMaxRows) {
        TreeRow r;
        r.text = "\xE2\x80\xA6 (cut)";
        rows.push_back(r);
    }
    return rows;
}

std::string DescribeTree(const GeoIn& in, size_t cap)
{
    std::string out;
    for (const TreeRow& r : TreeRows(in, cap)) out += (out.empty() ? "" : "\n") + std::string((size_t)r.depth * 2, ' ') + r.text;
    return out;
}

const std::vector<UnitSignature>& Signatures()
{
    // the adviser's original (.superpowers/design-merge/jogensha-genbun-2026-12-07.md) where it writes the type;
    // design 02's tables for the effect; "author" where neither has one
    static const std::vector<UnitSignature> s = {
        {"layer", "layer : Layer   (Layer -> G -> (Unit -> G) where a tree is needed)", "source",
         "a Layer value: becomes one leaf where a tree is needed; a placement puts it into each copy as it is",
         "original 71-78, 89-99, 196"},
        {"layer_range", "layer_range(k: int, count: int) : (Unit -> G)", "source",
         "one leaf per layer from k (count of them)", "design 04"},
        {"points", "point(count: int) -> (G -> G)", "+1",
         "count copies around what it receives: each copy's content is the whole received G", "original 53, 63"},
        {"ident", "ident = point(1) : (G -> G)", "+1",
         "wraps what it receives into one copy (the whole G becomes one element)", "original 127-139"},
        {"repeat", "repeat(count: int, offset: float3) -> (G -> G)", "+1",
         "count copies, copy i transformed by step^(i + offset)", "original 54"},
        {"place", "place(t: G) : (G -> G)", "+depth of t", "t's leaves replaced by what it receives", "design 02"},
        {"merge", "merge<T>(fs...: (T -> G)) -> (T -> G)", "lanes'",
         "each lane gets what merge receives (a lane from a source ignores it); the lanes' outermost arrays are "
         "concatenated: lane 1's copies, then lane 2's (no boundary is kept)",
         "original 103-112"},
        {"flatten", "flatten(levels: k1..k2) : (G -> G)", "-1",
         "the levels in the range joined into one (transforms multiplied, the drawn picture unchanged)", "design 02"},
        {"map", "map(level: k, order: Field, f: (Entry -> Entry) | (G -> G)) : (G -> G)", "chain's",
         "the chain applied to each copy of level k: each-copy units to the copy, the others inside its content",
         "original 344-365, written out by the author"},
        {"iterate", "iterate = (g) => (n, f) => (range(n) |> reduce(f, g))", "count x chain's",
         "the chain applied n times in a row to what it receives", "original 175"},
        {"set_attr", "set_attr = (f: Attr -> Attr) => map(e => (e.attr |> f))", "0",
         "writes the outermost copies' attributes; every line reads the values from before the block",
         "original 347"},
        {"delete", "delete(selection: Field<bool>) : (G -> G)", "0", "removes the outermost copies selected", "design 02"},
        {"pick", "pick(value: Field<int>) : (G -> G)", "0",
         "on each copy that holds the nearest upstream candidate merge's result, writes which of its candidates "
         "(the copy's content, entry floormod(value, n)) is drawn; the candidates are kept for a later pick",
         "design 02"},
        {"set_layer", "set_layer(value: Field<int>) : (G -> G)", "0",
         "writes the Layer value of the leaves under each outermost copy (Layer k+1, -1 This Layer)", "author"},
        {"grid", "grid(count_x: int, count_y: int, spacing_x: float, spacing_y: float) -> (G -> G)", "+1",
         "points(count_x * count_y) |> @{ ix, iy, u, v, position }", "original 55 (the names as they are now)"},
        {"circle", "circle(count: int, radius: float, sweep: float) -> (G -> G)", "+1",
         "points(count) |> @{ t, angle, normal, position }", "original 56"},
        {"polar", "polar(rings: int, count: int, radius: float, step: float) -> (G -> G)", "+1",
         "points(rings * count) |> @{ ring, ix, angle, position }", "original 57"},
        {"sphere", "sphere(rows: int, cols: int, radius: float) -> (G -> G)", "+1",
         "points(rows * cols + 2) |> @{ row, ix, lat, lon, position }", "original 58"},
        {"fibonacci", "fibonacci(count: int, radius: float, shape: enum{Disc,Sphere}) -> (G -> G)", "+1",
         "points(count) |> @{ angle, t, h, position }", "original 59"},
        {"point", "point(count: int) -> (G -> G)", "+1", "points(count)", "original 53"},
        {"line", "line(count: int, offset: float3) -> (G -> G)", "+1", "points(count) |> @{ t, position }", "design 04"},
        {"modify", "modify(position, rotation, scale, opacity) : (G -> G)", "0",
         "@{ } on the outermost copies, by their weight", "design 04"},
        {"orbit", "orbit(rotation: float3) : (G -> G)", "0", "@{ position turned about the origin }", "design 04"},
        {"rotate", "rotate(rotation: float3, local: bool) : (G -> G)", "0",
         "@{ position and rotation turned }: outside a map about the origin (positions move), inside a map in place",
         "design 04"},
        {"scale", "scale(scale: float3, local: bool) : (G -> G)", "0",
         "@{ scale (and position from the origin) }: outside a map from the origin, inside a map in place", "design 04"},
        {"move", "move(position: float3) : (G -> G)", "0", "@{ world.position + position }", "design 04"},
        {"fade", "fade(opacity: float) : (G -> G)", "0", "@{ opacity * opacity / 100 }", "design 04"},
        {"align_outward", "align_outward() : (G -> G)", "0", "@{ rotation: the copy's -Y axis away from the origin }",
         "design 04"},
    };
    return s;
}

const UnitSignature* SignatureOf(const std::string& type)
{
    for (const UnitSignature& u : Signatures())
        if (u.type == type) return &u;
    return nullptr;
}

std::vector<std::string> DescribeColumns(const Geometry& level)
{
    std::vector<std::string> out;
    for (const auto& [name, col] : level.attrs)
        out.push_back(name + " : " + TypeWord(col.type) + (!name.empty() && name[0] == '#' ? " (internal)" : ""));
    return out;
}

}  // namespace dx5
