// DupliX 2 (design 08 "Layer", "Pick"; D52): a layer at a chain's head, and what picks from a merge's lanes.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <utility>

#include "dxg6/edit.h"
#include "dxg6/eval_internal.h"
#include "dxg6/inspect.h"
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

bool Refuse(std::string* why, const char* text)
{
    if (why) *why = text;
    return false;
}

// an input that is a plain number
bool Plain(const InputSlot* s) { return s && !s->link.from && s->expr.empty() && !HasAdapter(*s); }

// the row of one lane of candidate merge m
PickRow RowOf(const Graph& g, const Node& m, int lane)
{
    PickRow r;
    const std::vector<RackUnit> units = RackChainUnits(g, m.id, lane);
    if (units.empty()) return r;
    const Node* head = g.Find(units[0].node);
    if (units[0].kind == RackUnit::Layer) {
        r.name = RackLayerName(RackLayerOf(g, units[0].node));
        if (units.size() == 1) r.layer = RackLayerOf(g, units[0].node);
        return r;
    }
    r.name = units[0].kind == RackUnit::Text ? "Code" : units[0].name;
    if (head && head->type == "layer_range" && Plain(head->In("k")) && Plain(head->In("count"))) {
        const int k = (int)AsInt(head->In("k")->value), c = std::max(1, (int)AsInt(head->In("count")->value));
        r.name = RackLayerName(k + 1) + (c > 1 ? "\xE2\x80\x93" + std::to_string(k + c) : "");
        if (units.size() == 1) r.layer = k + 1, r.count = c;
    }
    return r;
}

// ---- Pick's value ----

// how many candidates a row is
int Spread(const PickRow& r) { return r.layer >= 1 ? r.count : 1; }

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

// the value formula a spec writes over these lanes (false: not writable)
bool PickText(const std::vector<PickRow>& lanes, const PickLayerSpec& s, std::string* text)
{
    const size_t rows = lanes.size();
    if (!rows || s.n.size() != rows || (!s.keys.empty() && s.keys.size() != rows)) return false;
    std::vector<double> nums;
    if (!s.random) {
        if (s.start < 1) return false;
        int cand = 0;
        for (size_t i = 0; i < rows; i++) {
            const double n = s.n[i];
            if (!(n >= 0) || n != std::floor(n) || n > 1000) return false;
            for (int j = 0; j < Spread(lanes[i]); j++, cand++)
                for (int k = 0; k < (int)n; k++) nums.push_back(cand);
        }
        *text = "index_table(\"" + Joined(nums) + "\"" + (s.start > 1 ? ", offset: " + std::to_string(s.start - 1) : "") + ")";
        return true;
    }
    std::string rowText, keyText;
    bool defaultKeys = true;
    for (size_t i = 0; i < rows; i++) {
        const PickRow& r = lanes[i];
        if (!(s.n[i] >= 0) || !std::isfinite(s.n[i])) return false;
        for (int j = 0; j < Spread(r); j++) nums.push_back(s.n[i]);
        std::string row = r.layer < 1 ? "-1" : std::to_string(r.layer - 1);
        if (r.layer >= 1 && r.count > 1) row += "-" + std::to_string(r.layer - 1 + r.count - 1);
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

}  // namespace

int RackLayerOf(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    return !n || n->type != "layer" ? 0 : n->setting < 0 ? -1 : n->setting + 1;
}

std::string RackLayerName(int layer) { return layer < 1 ? "This Layer" : "Layer " + std::to_string(layer); }

bool RackSetLayer(Graph& g, uint32_t node, int layer, std::string* why)
{
    if (!RackLayerOf(g, node)) return Refuse(why, "not a Layer");
    if (layer != -1 && (layer < 1 || layer > kNumLayers)) return Refuse(why, "no such layer");
    const Graph before = g;
    const std::vector<HeldPick> held = HoldPicks(g);
    g.Find(node)->setting = layer < 1 ? -1 : layer - 1;
    if (FollowPicks(g, held, 0, {}, why)) return true;
    g = before;
    return false;
}

bool ReadPickRows(const Graph& g, uint32_t pickNode, std::vector<PickRow>* out, uint32_t* merge)
{
    const Node* p = g.Find(pickNode);
    const Node* m = p && p->type == "pick" ? PickCandidates(g, *p) : nullptr;
    if (!m || m->results.empty()) return false;
    if (merge) *merge = m->id;
    out->clear();
    for (size_t k = 0; k < m->results.size(); k++) out->push_back(RowOf(g, *m, (int)k));
    return true;
}

bool ReadPickLayer(const Graph& g, uint32_t pickNode, PickLayerSpec* out)
{
    std::vector<PickRow> lanes;
    if (!ReadPickRows(g, pickNode, &lanes)) return false;
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(InputCode(g, pickNode, "value"), &e, &d) || e->kind != Expr::Call || e->args.size() != 1 ||
        e->args[0]->kind != Expr::Str)
        return false;
    std::vector<size_t> firsts;  // each row's first candidate
    size_t first = 0;
    for (const PickRow& r : lanes) firsts.push_back(first), first += (size_t)Spread(r);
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
    if (!PickText(lanes, s, &want) || Canon(want) != PrintExpr(*e)) return false;
    *out = s;
    return true;
}

bool WritePickLayer(Graph& g, uint32_t pickNode, const PickLayerSpec& spec)
{
    std::vector<PickRow> lanes;
    std::string text, why;
    if (!ReadPickRows(g, pickNode, &lanes) || !PickText(lanes, spec, &text)) return false;
    return SetConstText(g, pickNode, "value", text, &why);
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
                return "Pick below re-picks every copy";
            }
            todo.push_back(nid);
        }
    }
    return "";
}

std::string RackLayerSequence(const Graph& g, uint32_t node)
{
    PickLayerSpec s;
    std::vector<PickRow> lanes;
    if (!ReadPickLayer(g, node, &s) || s.random || !ReadPickRows(g, node, &lanes)) return "";
    std::vector<std::string> labels;  // per candidate, its lane's number
    for (size_t k = 0; k < lanes.size(); k++) labels.insert(labels.end(), (size_t)Spread(lanes[k]), std::to_string(k + 1));
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(InputCode(g, node, "value"), &e, &d)) return "";
    const std::vector<double> values = NumbersOf(e->args[0]->text);
    if (values.empty()) return "";
    const size_t nextHead = std::clamp<size_t>(values.size() - 1, 1, 3);
    std::string out;
    for (size_t i = 0; i < values.size() + nextHead; ++i) {
        if (i) out += i == values.size() ? " \xE2\x94\x82 " : " ";
        const size_t v = (size_t)(values[(i + (size_t)(s.start - 1)) % values.size()]);
        out += v < labels.size() ? labels[v] : "?";
    }
    out += " \xE2\x80\xA6";
    const Node* place = g.Find(node) ? NearestPlacement(g, *g.Find(node)) : nullptr;
    out += place && place->type == "grid" ? "   (row by row \xE2\x86\x92)" : "   (copy by copy \xE2\x86\x92)";
    return out;
}

std::vector<int> RackLaneCounts(const Graph& g, uint32_t mergeNode, const EvalContext& ctx)
{
    const Node* m = g.Find(mergeNode);
    if (!m || m->type != "merge") return {};
    InspectAt at;
    at.node = mergeNode;
    Inspection seen;
    if (!Inspect(g, ctx, at, &seen)) return {};
    std::vector<int> out;
    for (const InspectLane& l : seen.lanes) out.push_back((int)l.count);
    return out;
}

namespace {

// the Picks in these units and their nested racks, in the rack's order
void PicksIn(const Graph& g, const std::vector<RackUnit>& units, std::vector<uint32_t>* out)
{
    for (const RackUnit& u : units) {
        if (const Node* n = g.Find(u.node); n && n->type == "pick") out->push_back(u.node);
        for (const auto& lane : u.lanes) PicksIn(g, lane, out);
    }
}

bool SameSpec(const PickLayerSpec& a, const PickLayerSpec& b)
{
    return a.random == b.random && a.start == b.start && a.seed == b.seed && a.n == b.n && a.keys == b.keys;
}

// the spec with its lanes put in the order `origin` gives (-1: a new lane)
PickLayerSpec Reordered(const PickLayerSpec& s, const std::vector<int>& origin, bool takesNew)
{
    PickLayerSpec n = s;
    n.n.clear(), n.keys.clear();
    auto keyOf = [&](size_t i) { return s.keys.empty() ? (int)i * 16 : s.keys[i]; };
    int nextKey = 0;
    double mean = 0;
    for (size_t i = 0; i < s.n.size(); i++) nextKey = std::max(nextKey, keyOf(i) / 16 + 1), mean += s.n[i];
    mean = s.n.empty() ? 1 : mean / (double)s.n.size();
    for (int o : origin) {
        const bool old = o >= 0 && o < (int)s.n.size();
        n.n.push_back(old ? s.n[(size_t)o] : takesNew ? (s.random ? mean : 1) : 0);
        n.keys.push_back(old ? keyOf((size_t)o) : 16 * nextKey++);
    }
    bool def = true;
    for (size_t i = 0; i < n.keys.size(); i++) def = def && n.keys[i] == (int)i * 16;
    if (def || !n.random) n.keys.clear();
    return n;
}

}  // namespace

namespace rackx {

std::vector<HeldPick> HoldPicks(const Graph& g)
{
    std::vector<uint32_t> ids;
    PicksIn(g, RackModel(g), &ids);
    for (const Node& n : g.nodes)
        if (n.type == "pick" && std::find(ids.begin(), ids.end(), n.id) == ids.end()) ids.push_back(n.id);
    std::vector<HeldPick> held;
    for (uint32_t id : ids) {
        const Node* p = g.Find(id);
        const Node* m = PickCandidates(g, *p);
        if (!m) continue;
        HeldPick h;
        h.id = id, h.merge = m->id, h.all = SelectsAll(*p);
        h.known = ReadPickLayer(g, id, &h.spec);
        held.push_back(std::move(h));
    }
    return held;
}

bool FollowPicks(Graph& g, const std::vector<HeldPick>& held, uint32_t merge, const std::vector<int>& origin, std::string* why)
{
    bool firstAll = true;
    for (const HeldPick& h : held) {
        const Node* p = g.Find(h.id);
        if (!p) continue;
        if (!g.Find(h.merge)) {
            if (!h.known) continue;  // a formula of the user's stays
            // nothing to pick from: the chain joins where the Pick was
            uint32_t up = Up(g, *p);
            const Takers t = TakersOf(g, h.id);
            if (!up && !t.lanes.empty()) {
                // it was all its lane had: `@{ }`, which changes nothing, keeps the lane a chain (final review of plan
                // F4b, C1)
                const double x = p->x, y = p->y;
                const uint32_t owner = p->owner;
                const int lane = p->lane;
                up = AddNode(g, "set_attr", x, y, owner, lane);
            }
            Give(g, t, up);
            RemoveNode(g, h.id);
            continue;
        }
        const Node* m = PickCandidates(g, *p);
        if (!m || m->id != h.merge) return Refuse(why, "a Pick stays below the Merge it picks from");
        if (!h.known) continue;
        PickLayerSpec want = h.spec, now;
        if (h.merge == merge) {
            want = Reordered(h.spec, origin, h.all && firstAll);
            if (h.all) firstAll = false;
        }
        if (ReadPickLayer(g, h.id, &now) && SameSpec(now, want)) continue;
        if (!WritePickLayer(g, h.id, want)) return Refuse(why, "a Pick cannot follow this edit");
    }
    return true;
}

}  // namespace rackx

}  // namespace dx5
