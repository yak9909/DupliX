// DupliX 2 (design 08 "Layers", "Pick Layer"; plan F4b): the candidates at a chain's head, and what picks from them.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <utility>

#include "dxg6/edit.h"
#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"
#include "dxg6/rack2.h"
#include "dxg6/rack_internal.h"

namespace dx5 {

using namespace rackx;

namespace rackx {

// the inputs and container lanes that take node id's geometry
Takers TakersOf(const Graph& g, uint32_t id)
{
    Takers t;
    for (const Node& n : g.nodes) {
        const NodeDef* d = DefFor(g, n.type);
        for (size_t i = 0; d && i < d->inputs.size(); i++)
            if (d->inputs[i].type == Type::Geometry)
                if (const InputSlot* s = n.In(d->inputs[i].name); s && s->link.from == id) t.inputs.push_back({n.id, s->name});
        for (size_t k = 0; k < n.results.size(); k++)
            if (n.results[k] == id) t.lanes.push_back({n.id, k});
    }
    return t;
}
void Give(Graph& g, const Takers& t, uint32_t id)
{
    for (const auto& [node, input] : t.inputs) g.Find(node)->In(input)->link = id ? Link{id, 0, 0} : Link{};
    for (const auto& [node, k] : t.lanes) g.Find(node)->results[k] = id;
}

}  // namespace rackx

namespace {

// a candidate node's row
LayersRow RowOf(const Node& n)
{
    LayersRow r;
    if (n.type == "layer") {
        r.layer = n.setting < 0 ? -1 : n.setting + 1;
    } else if (n.type == "layer_range") {
        const InputSlot* k = n.In("k");
        const InputSlot* c = n.In("count");
        r.layer = k ? (int)AsInt(k->value) + 1 : 1;
        r.count = c ? (int)AsInt(c->value) : 1;
    } else {
        r.group = n.type;
    }
    return r;
}

// the end of the chain in owner's lane (0: none)
uint32_t EndOf(const Graph& g, uint32_t owner, int lane)
{
    if (!owner) {
        const Node* out = g.OutputNode();
        const InputSlot* s = out ? out->In("geometry") : nullptr;
        return s ? s->link.from : 0;
    }
    const Node* c = g.Find(owner);
    return c && lane >= 0 && lane < (int)c->results.size() ? c->results[(size_t)lane] : 0;
}

bool RowFits(const Graph& g, const LayersRow& r)
{
    if (!r.group.empty()) {
        Node probe;
        probe.type = r.group;
        return IsSourceGroupCall(g, probe);
    }
    if (r.layer == -1) return r.count == 1;
    return r.layer >= 1 && r.layer <= kNumLayers && r.count >= 1 && r.layer + r.count - 1 <= kNumLayers;
}

uint32_t AddRow(Graph& g, const LayersRow& r, double x, double y, uint32_t owner, int lane)
{
    if (!r.group.empty()) return AddNode(g, r.group, x, y, owner, lane);
    if (r.count > 1) {
        const uint32_t id = AddNode(g, "layer_range", x, y, owner, lane);
        g.Find(id)->In("k")->value = Value::I(r.layer - 1);
        g.Find(id)->In("count")->value = Value::I(r.count);
        return id;
    }
    const uint32_t id = AddNode(g, "layer", x, y, owner, lane);
    g.Find(id)->setting = r.layer < 1 ? -1 : r.layer - 1;
    return id;
}

// the Layers' own nodes: a merge's lanes and the call before it; or the one node
void RemoveLayersNodes(Graph& g, uint32_t layers, bool keepMerge)
{
    const Node* l = g.Find(layers);
    if (!l) return;
    std::vector<uint32_t> gone;
    if (l->type == "merge") {
        for (const Node& n : g.nodes)
            if (n.owner == layers) gone.push_back(n.id);
        if (const uint32_t up = Up(g, *l)) gone.push_back(up);
        if (!keepMerge) gone.push_back(layers);
    } else {
        gone.push_back(layers);
    }
    for (uint32_t id : gone) RemoveNode(g, id);
    if (keepMerge) {
        Node* m = g.Find(layers);
        std::fill(m->results.begin(), m->results.end(), 0u);
        if (InputSlot* s = m->In("geometry")) s->link = {};
    }
}

// a Layers merge's rows (a lane with result 0 is the call the reader put before the merge)
bool MergeRows(const Graph& g, const Node& m, LayersSpec* s)
{
    const Node* shared = Up(g, m) ? g.Find(Up(g, m)) : nullptr;
    for (uint32_t r : m.results) {
        const Node* x = r ? g.Find(r) : shared;
        if (!x) return false;
        s->rows.push_back(RowOf(*x));
    }
    return true;
}

// ---- Pick Layer's value ----

// how many candidates a row is
int Spread(const LayersRow& r) { return r.group.empty() && r.layer >= 1 ? r.count : 1; }

std::vector<double> NumbersOf(const std::string& text)
{
    std::vector<double> v;
    for (size_t i = 0; i < text.size();) {
        while (i < text.size() && text[i] == ' ') i++;
        if (i >= text.size()) break;
        size_t j = i;
        while (j < text.size() && text[j] != ' ') j++;
        char* end = nullptr;
        const std::string tok = text.substr(i, j - i);
        const double d = std::strtod(tok.c_str(), &end);
        if (!end || *end) return {};
        v.push_back(d);
        i = j;
    }
    return v;
}
std::string Joined(const std::vector<double>& v)
{
    std::string s;
    for (double x : v) s += (s.empty() ? "" : " ") + Num(x);
    return s;
}

// the value formula a spec writes over these Layers (false: not writable)
bool PickText(const LayersSpec& layers, const PickLayerSpec& s, std::string* text)
{
    const size_t rows = layers.rows.size();
    if (!rows || s.n.size() != rows || (!s.keys.empty() && s.keys.size() != rows)) return false;
    std::vector<double> nums;
    if (!s.random) {
        if (s.start < 1) return false;
        int cand = 0;
        for (size_t i = 0; i < rows; i++) {
            const double n = s.n[i];
            if (!(n >= 0) || n != std::floor(n) || n > 1000) return false;
            for (int j = 0; j < Spread(layers.rows[i]); j++, cand++)
                for (int k = 0; k < (int)n; k++) nums.push_back(cand);
        }
        *text = "index_table(\"" + Joined(nums) + "\"" + (s.start > 1 ? ", offset: " + std::to_string(s.start - 1) : "") + ")";
        return true;
    }
    std::string rowText, keyText;
    bool defaultKeys = true;
    for (size_t i = 0; i < rows; i++) {
        const LayersRow& r = layers.rows[i];
        if (!(s.n[i] >= 0) || !std::isfinite(s.n[i])) return false;
        for (int j = 0; j < Spread(r); j++) nums.push_back(s.n[i]);
        std::string row = !r.group.empty() || r.layer < 1 ? "-1" : std::to_string(r.layer - 1);
        if (r.group.empty() && r.layer >= 1 && r.count > 1) row += "-" + std::to_string(r.layer - 1 + r.count - 1);
        rowText += (rowText.empty() ? "" : " ") + row;
        const int key = s.keys.empty() ? (int)i * 16 : s.keys[i];
        defaultKeys = defaultKeys && key == (int)i * 16;
        keyText += (keyText.empty() ? "" : " ") + std::to_string(key);
    }
    *text = "weighted_random(\"" + Joined(nums) + "\", seed: " + std::to_string(s.seed) + ", rows: \"" + rowText + "\"" +
            (defaultKeys ? "" : ", keys: \"" + keyText + "\"") + ")";
    return true;
}

// a formula in the code's fixed form ("" when it does not read)
std::string Canon(const std::string& text)
{
    std::unique_ptr<Expr> e;
    Diag d;
    return ParseExpr(text, &e, &d) ? PrintExpr(*e) : "";
}

const Expr* Named(const Expr& call, const char* name)
{
    for (const auto& a : call.named)
        if (a.first == name) return a.second.get();
    return nullptr;
}
bool IntArg(const Expr* e, int* v)
{
    Value x;
    if (!e || !EvalConst(*e, &x) || x.type != Type::Int) return false;
    *v = (int)x.i;
    return true;
}

bool SelectsAll(const Node& n)
{
    const InputSlot* s = n.In("selection");
    return s && !s->link.from && s->expr.empty() && !HasAdapter(*s) && AsFloat(s->value) != 0;
}

// the nearest unit upstream that adds a level (out of a container's chain into its input)
const Node* NearestPlacement(const Graph& g, const Node& from)
{
    const Node* cur = &from;
    for (size_t steps = 0; cur && steps <= 2 * g.nodes.size() + 2; ++steps) {
        if (const uint32_t up = Up(g, *cur)) {
            const Node* x = g.Find(up);
            if (x && DepthOfNode(g, *x) > 0) return x;
            cur = x;
            continue;
        }
        if (!cur->owner) break;
        cur = g.Find(cur->owner);
    }
    return nullptr;
}

// the value formula a Set Layer spec writes (false: not writable)
bool SetLayerText(const SetLayerSpec& spec, std::string* text)
{
    if (spec.rows.empty() || spec.start < 1) return false;
    std::vector<double> table, chances, rows;
    for (size_t i = 0; i < spec.rows.size(); i++) {
        const SetLayerRow& r = spec.rows[i];
        // In sequence, two rows of one layer side by side read back as one row (final review of plan F4d, I3)
        if (!spec.random && i && spec.rows[i - 1].layer == r.layer) return false;
        if (r.layer != -1 && (r.layer < 1 || r.layer > kNumLayers)) return false;
        const double v = r.layer < 1 ? -1 : r.layer - 1;
        if (spec.random) {
            if (!(r.n >= 0) || !std::isfinite(r.n)) return false;
            table.push_back(v), chances.push_back(r.n), rows.push_back(v);
        } else {
            if (!(r.n >= 1) || r.n != std::floor(r.n) || r.n > 1000) return false;
            for (int k = 0; k < (int)r.n; k++) table.push_back(v);
        }
    }
    if (spec.random)
        *text = "index_table(\"" + Joined(table) + "\", index: weighted_random(\"" + Joined(chances) + "\", seed: " +
                std::to_string(spec.seed) + ", rows: \"" + Joined(rows) + "\"))";
    else
        *text = "index_table(\"" + Joined(table) + "\"" + (spec.start > 1 ? ", offset: " + std::to_string(spec.start - 1) : "") + ")";
    return true;
}

}  // namespace

bool ReadSetLayer(const Graph& g, uint32_t node, SetLayerSpec* out)
{
    const Node* n = g.Find(node);
    if (!n || n->type != "set_layer") return false;
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(InputCode(g, node, "value"), &e, &d) || e->kind != Expr::Call || e->text != "index_table" ||
        e->args.size() != 1 || e->args[0]->kind != Expr::Str)
        return false;
    const std::vector<double> table = NumbersOf(e->args[0]->text);
    SetLayerSpec s;
    if (const Expr* ix = Named(*e, "index")) {
        if (ix->kind != Expr::Call || ix->text != "weighted_random" || ix->args.size() != 1 || ix->args[0]->kind != Expr::Str ||
            !IntArg(Named(*ix, "seed"), &s.seed))
            return false;
        const std::vector<double> chances = NumbersOf(ix->args[0]->text);
        if (chances.size() != table.size()) return false;
        s.random = true;
        for (size_t i = 0; i < table.size(); i++) s.rows.push_back({table[i] < 0 ? -1 : (int)table[i] + 1, chances[i]});
    } else {
        int offset = 0;
        if (const Expr* o = Named(*e, "offset"); o && !IntArg(o, &offset)) return false;
        s.start = offset + 1;
        for (double x : table) {
            const int layer = x < 0 ? -1 : (int)x + 1;
            if (!s.rows.empty() && s.rows.back().layer == layer) s.rows.back().n += 1;
            else s.rows.push_back({layer, 1});
        }
    }
    // the shape: what this spec writes is what is there
    std::string want;
    if (!SetLayerText(s, &want) || Canon(want) != PrintExpr(*e)) return false;
    *out = s;
    return true;
}

bool WriteSetLayer(Graph& g, uint32_t node, const SetLayerSpec& spec)
{
    const Node* n = g.Find(node);
    std::string text, why;
    if (!n || n->type != "set_layer" || !SetLayerText(spec, &text)) return false;
    return SetConstText(g, node, "value", text, &why);
}

bool ReadLayers(const Graph& g, uint32_t owner, int lane, LayersSpec* out)
{
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    if (units.empty() || units[0].kind != RackUnit::Layers) return false;
    LayersSpec s;
    const Node* l = g.Find(units[0].node);
    if (!l) {
        s.rows = {LayersRow{}};
    } else if (l->type == "merge") {
        if (!MergeRows(g, *l, &s)) return false;
    } else {
        s.rows = {RowOf(*l)};
    }
    *out = s;
    return true;
}

bool ReadPickLayerCandidates(const Graph& g, uint32_t pickNode, LayersSpec* out)
{
    const Node* p = g.Find(pickNode);
    const Node* m = p && p->type == "pick" ? PickCandidates(g, *p) : nullptr;
    LayersSpec s;
    if (!m || !IsLayersMerge(g, *m) || !MergeRows(g, *m, &s)) return false;
    *out = s;
    return true;
}

bool ReadPickLayer(const Graph& g, uint32_t pickNode, PickLayerSpec* out)
{
    LayersSpec layers;
    if (!ReadPickLayerCandidates(g, pickNode, &layers)) return false;
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(InputCode(g, pickNode, "value"), &e, &d) || e->kind != Expr::Call || e->args.size() != 1 ||
        e->args[0]->kind != Expr::Str)
        return false;
    std::vector<size_t> firsts;  // each row's first candidate
    size_t first = 0;
    for (const LayersRow& r : layers.rows) firsts.push_back(first), first += (size_t)Spread(r);
    const std::vector<double> nums = NumbersOf(e->args[0]->text);
    PickLayerSpec s;
    if (e->text == "index_table") {
        int offset = 0;
        if (const Expr* o = Named(*e, "offset"); o && !IntArg(o, &offset)) return false;
        for (size_t f : firsts) s.n.push_back((double)std::count(nums.begin(), nums.end(), (double)f));
        s.start = offset + 1;
    } else if (e->text == "weighted_random") {
        s.random = true;
        if (!IntArg(Named(*e, "seed"), &s.seed)) return false;
        for (size_t f : firsts) s.n.push_back(f < nums.size() ? nums[f] : 0);
        if (const Expr* k = Named(*e, "keys")) {
            if (k->kind != Expr::Str) return false;
            for (double x : NumbersOf(k->text)) s.keys.push_back((int)x);
        }
    } else {
        return false;
    }
    // the shape: what this spec writes is what is there
    std::string want;
    if (!PickText(layers, s, &want) || Canon(want) != PrintExpr(*e)) return false;
    *out = s;
    return true;
}

bool WritePickLayer(Graph& g, uint32_t pickNode, const PickLayerSpec& spec)
{
    LayersSpec layers;
    std::string text, why;
    if (!ReadPickLayerCandidates(g, pickNode, &layers) || !PickText(layers, spec, &text)) return false;
    return SetConstText(g, pickNode, "value", text, &why);
}

uint32_t AddPickLayer(Graph& g, uint32_t after)
{
    const Node* a = g.Find(after);
    if (!a) return 0;
    const Takers takers = TakersOf(g, after);
    const uint32_t id = AddNode(g, "pick", a->x + kNodeColumnStep, a->y, a->owner, a->lane);
    g.Find(id)->In("geometry")->link = {after, 0, 0};
    LayersSpec layers;
    PickLayerSpec s;
    if (ReadPickLayerCandidates(g, id, &layers)) {
        s.n.assign(layers.rows.size(), 1);
        Give(g, takers, id);
        if (WritePickLayer(g, id, s)) return id;
        Give(g, takers, after);
    }
    RemoveNode(g, id);
    return 0;
}

std::string PickLayerOverride(const Graph& g, uint32_t pickNode, uint32_t* target)
{
    if (target) *target = 0;
    const Node* p = g.Find(pickNode);
    const Node* cands = p && p->type == "pick" ? PickCandidates(g, *p) : nullptr;
    if (!cands) return "";
    std::vector<uint32_t> todo = {pickNode}, seen;
    while (!todo.empty()) {
        const uint32_t id = todo.back();
        todo.pop_back();
        if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
        seen.push_back(id);
        const Takers t = TakersOf(g, id);
        std::vector<uint32_t> next;
        for (const auto& in : t.inputs) next.push_back(in.first);
        for (const auto& lane : t.lanes) next.push_back(lane.first);  // a lane's result: on from its container
        for (uint32_t nid : next) {
            const Node* n = g.Find(nid);
            if (!n) continue;
            PickLayerSpec ps;
            if (n->type == "pick" && SelectsAll(*n) && PickCandidates(g, *n) == cands && ReadPickLayer(g, n->id, &ps)) {
                if (target) *target = n->id;
                return "Pick Layer below re-picks every copy";
            }
            if (n->type == "set_layer" && SelectsAll(*n)) {
                if (target) *target = n->id;
                return "Set Layer below sets every copy";
            }
            todo.push_back(nid);
        }
    }
    return "";
}

std::string RackLayerSequence(const Graph& g, uint32_t node)
{
    std::vector<std::string> labels;  // per value the table holds
    int start = 1;
    if (const Node* n = g.Find(node); n && n->type == "set_layer") {
        SetLayerSpec s;
        if (!ReadSetLayer(g, node, &s) || s.random) return "";
        start = s.start;
        labels.push_back("This Layer");  // the table's -1 is read at index -1 below
        for (int k = 1; k <= kNumLayers; k++) labels.push_back(std::to_string(k));
    } else {
        PickLayerSpec s;
        LayersSpec layers;
        if (!ReadPickLayer(g, node, &s) || s.random || !ReadPickLayerCandidates(g, node, &layers)) return "";
        start = s.start;
        labels.push_back("");  // no -1 in a Pick Layer's table
        for (const LayersRow& r : layers.rows)
            for (int k = 0; k < Spread(r); ++k)
                labels.push_back(!r.group.empty() ? r.group : r.layer < 1 ? "This Layer" : std::to_string(r.layer + k));
    }
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(InputCode(g, node, "value"), &e, &d)) return "";
    const std::vector<double> values = NumbersOf(e->args[0]->text);
    if (values.empty()) return "";
    const size_t nextHead = std::clamp<size_t>(values.size() - 1, 1, 3);
    std::string out;
    for (size_t i = 0; i < values.size() + nextHead; ++i) {
        if (i) out += i == values.size() ? " \xE2\x94\x82 " : " ";
        const size_t v = (size_t)(values[(i + (size_t)(start - 1)) % values.size()] + 1);  // labels[0] is -1
        out += v < labels.size() ? labels[v] : "?";
    }
    out += " \xE2\x80\xA6";
    const Node* place = g.Find(node) ? NearestPlacement(g, *g.Find(node)) : nullptr;
    out += place && place->type == "grid" ? "   (row by row \xE2\x86\x92)" : "   (copy by copy \xE2\x86\x92)";
    return out;
}

bool WriteLayers(Graph& g, uint32_t owner, int lane, const LayersSpec& spec)
{
    for (const LayersRow& r : spec.rows)
        if (!RowFits(g, r)) return false;
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    const bool hasLayers = !units.empty() && units[0].kind == RackUnit::Layers;
    if (!owner && !hasLayers) return false;  // the body's walk stopped at a step read twice (plan F4a, Ruling 1)
    if (owner && units.empty()) return false;
    const uint32_t layers = hasLayers ? units[0].node : 0;
    const size_t top = hasLayers ? 1 : 0;  // the first unit below the Layers
    const Node* ref = top < units.size() ? g.Find(units[top].node) : nullptr;
    const double x = ref ? ref->x - kNodeColumnStep : 0, y = ref ? ref->y : 0;

    // who takes the Layers' geometry now
    Takers takers;
    if (layers) {
        takers = TakersOf(g, layers);
    } else if (ref) {
        const NodeDef* d = DefFor(g, ref->type);
        const int k = d ? d->FirstGeometryInput() : -1;
        if (k < 0) return false;
        takers.inputs.push_back({ref->id, d->inputs[(size_t)k].name});
    } else if (const Node* out = g.OutputNode(); !owner && out) {
        takers.inputs.push_back({out->id, "geometry"});
    }

    const bool thisLayerOnly = spec.rows.empty() || (spec.rows.size() == 1 && spec.rows[0].group.empty() && spec.rows[0].layer == -1);
    const Node* old = g.Find(layers);
    // one group row is a merge of one lane too: a group call alone at the head is a unit, not Layers (final review of
    // plan F4b, I2)
    const bool asMerge = spec.rows.size() >= 2 || (spec.rows.size() == 1 && !spec.rows[0].group.empty());
    const bool keepMerge = old && old->type == "merge" && asMerge;
    RemoveLayersNodes(g, layers, keepMerge);
    if (spec.rows.empty() || (!owner && thisLayerOnly)) {
        Give(g, takers, 0);
        return true;
    }
    uint32_t head = 0;
    if (!asMerge) {
        head = AddRow(g, spec.rows[0], x, y, owner, lane);
    } else {
        head = keepMerge ? layers : AddNode(g, "merge", x, y, owner, lane);
        Node* m = g.Find(head);
        const double mx = m->x, my = m->y;
        std::vector<uint32_t> results;
        for (size_t i = 0; i < spec.rows.size(); i++)
            results.push_back(AddRow(g, spec.rows[i], mx - kNodeColumnStep, my + 70.0 * (double)i, head, (int)i));
        g.Find(head)->results = results;
    }
    Give(g, takers, head);
    return true;
}

}  // namespace dx5

namespace dx5 {

namespace {

bool Refuse(std::string* why, const char* text)
{
    if (why) *why = text;
    return false;
}

// the Pick Layers in these units and their nested racks, in the rack's order
void PicksIn(const std::vector<RackUnit>& units, std::vector<uint32_t>* out)
{
    for (const RackUnit& u : units) {
        if (u.name == "Pick Layer") out->push_back(u.node);
        for (const auto& lane : u.lanes) PicksIn(lane, out);
    }
}

}  // namespace

bool RackSetLayers(Graph& g, uint32_t owner, int lane, const LayersSpec& spec, const std::vector<int>& origin, std::string* why)
{
    LayersSpec old;
    if (!ReadLayers(g, owner, lane, &old)) return Refuse(why, "no Layers here");
    if (origin.size() != spec.rows.size()) return Refuse(why, "one origin per row");
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    const uint32_t layers = units[0].node;
    struct Pick {
        uint32_t id;
        PickLayerSpec spec;
        bool all;
    };
    std::vector<Pick> picks;
    {
        std::vector<uint32_t> ids;
        PicksIn(units, &ids);
        for (uint32_t id : ids) {
            const Node* p = g.Find(id);
            Pick k{id, {}, p && SelectsAll(*p)};
            if (layers && p && PickCandidates(g, *p) == g.Find(layers) && ReadPickLayer(g, id, &k.spec)) picks.push_back(k);
        }
    }
    const Graph before = g;
    if (!WriteLayers(g, owner, lane, spec)) return Refuse(why, "the rows cannot be written");
    const std::vector<RackUnit> now = RackChainUnits(g, owner, lane);
    const Node* merge = now.empty() || now[0].kind != RackUnit::Layers ? nullptr : g.Find(now[0].node);
    if (!merge || merge->type != "merge") {
        // fewer than two candidates: nothing to pick from; the chain joins where each Pick Layer was
        for (const Pick& p : picks) {
            const Node* n = g.Find(p.id);
            if (!n) continue;
            uint32_t up = Up(g, *n);
            const Takers t = TakersOf(g, p.id);
            if (!up && !t.lanes.empty()) {
                // it was all its lane had: `@{ }`, which changes nothing, keeps the lane a chain (final review of plan
                // F4b, C1)
                up = AddNode(g, "set_attr", n->x, n->y, n->owner, n->lane);
            }
            Give(g, t, up);
            RemoveNode(g, p.id);
        }
        return true;
    }
    bool firstAll = true;
    for (const Pick& p : picks) {
        PickLayerSpec n = p.spec;
        n.n.clear(), n.keys.clear();
        int nextKey = 0;
        for (size_t i = 0; i < p.spec.n.size(); i++)
            nextKey = std::max(nextKey, (p.spec.keys.empty() ? (int)i * 16 : p.spec.keys[i]) / 16 + 1);
        double mean = 0;
        for (double v : p.spec.n) mean += v;
        mean = p.spec.n.empty() ? 1 : mean / (double)p.spec.n.size();
        for (size_t i = 0; i < spec.rows.size(); i++) {
            const int o = origin[i];
            if (o >= 0 && o < (int)p.spec.n.size()) {
                n.n.push_back(p.spec.n[(size_t)o]);
                n.keys.push_back(p.spec.keys.empty() ? o * 16 : p.spec.keys[(size_t)o]);
            } else {
                n.n.push_back(p.all && firstAll ? (p.spec.random ? mean : 1) : 0);
                n.keys.push_back(16 * nextKey++);
            }
        }
        if (p.all) firstAll = false;
        bool def = true;
        for (size_t i = 0; i < n.keys.size(); i++) def = def && n.keys[i] == (int)i * 16;
        if (def || !n.random) n.keys.clear();
        if (!WritePickLayer(g, p.id, n)) {
            g = before;
            return Refuse(why, "a Pick Layer cannot follow the rows");
        }
    }
    if (picks.empty() && old.rows.size() <= 1 && spec.rows.size() >= 2)
        for (const RackUnit& u : now)
            if (u.kind == RackUnit::Placement) {
                AddPickLayer(g, u.node);
                break;
            }
    return true;
}

}  // namespace dx5
