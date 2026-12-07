// DupliX 2: the rack made from the code's chains (design 08): the Layers unit.
#include "dxg5/rack2.h"

#include <algorithm>
#include <cassert>
#include <charconv>
#include <cctype>
#include <cmath>
#include <functional>
#include <limits>

#include "dxg5/edit.h"
#include "dxg5/lang.h"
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

bool FindLaneEnds(const Graph& g, const Node& m, std::vector<const Node*>& ends, const Node*& start);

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
    // Two Points lanes with Count 1 can also look like rows of Layers.
    // When they share the previous step exclusively, they are a Merge unit.
    std::vector<const Node*> ends;
    const Node* start = nullptr;
    if (FindLaneEnds(g, *src, ends, start)) return false;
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

// ---- Selection (08 "Selection") ----
namespace dx5 {

namespace {

const Node* From(const Graph& g, const InputSlot* s, int output = 0)
{
    if (!s || !s->link.from || HasAdapter(*s) || s->link.output != output) return nullptr;
    return g.Find(s->link.from);
}
bool Op(const Node* n, const char* family, const char* op) { return n && n->type == family && n->text == op; }
bool ConstNum(const Node& n, const char* input, double* v)
{
    const InputSlot* s = n.In(input);
    if (!Constant(s)) return false;
    *v = AsFloat(s->value);
    return true;
}
bool ConstInt(const Node& n, const char* input, int* v)
{
    double d = 0;
    if (!ConstNum(n, input, &d) || d != std::floor(d)) return false;
    *v = (int)d;
    return true;
}
bool IsIndex(const Node* n) { return n && n->type == "index" && n->level.empty(); }

// Selection rows show copy numbers from 1. The graph stores indices from 0.
bool ConstCopyNumber(const Node& n, const char* input, int* number)
{
    double index = 0;
    if (!ConstNum(n, input, &index) || !(index >= 0 && index < std::numeric_limits<int>::max()) || index != std::floor(index))
        return false;
    *number = (int)index + 1;
    return true;
}

// one item of an Index row: index == k, or index >= lo && index <= hi
bool IndexItem(const Graph& g, const Node* n, std::string* item)
{
    int k = 0, lo = 0, hi = 0;
    if (Op(n, "compare", "eq") && IsIndex(From(g, n->In("a"))) && ConstCopyNumber(*n, "b", &k)) {
        *item = std::to_string(k);
        return true;
    }
    if (!Op(n, "boolmath", "and")) return false;
    const Node* a = From(g, n->In("a"));
    const Node* b = From(g, n->In("b"));
    if (!Op(a, "compare", "ge") || !Op(b, "compare", "le") || !IsIndex(From(g, a->In("a"))) || !IsIndex(From(g, b->In("a"))) ||
        !ConstCopyNumber(*a, "b", &lo) || !ConstCopyNumber(*b, "b", &hi))
        return false;
    *item = std::to_string(lo) + "-" + std::to_string(hi);
    return true;
}
// the items joined by OR, folded from the left
bool IndexTree(const Graph& g, const Node* n, std::string* items)
{
    std::string item;
    if (IndexItem(g, n, &item)) {
        *items = item;
        return true;
    }
    if (!Op(n, "boolmath", "or")) return false;
    std::string left;
    if (!IndexTree(g, From(g, n->In("a")), &left) || !IndexItem(g, From(g, n->In("b")), &item)) return false;
    *items = left + ", " + item;
    return true;
}

// a condition with no NOT around it
bool Condition(const Graph& g, const Node* n, SelRow* r)
{
    if (!n) return false;
    SelRow x;
    if (IndexTree(g, n, &x.indices)) {
        x.kind = SelKind::Index;
        *r = x;
        return true;
    }
    if (Op(n, "compare", "eq")) {  // Every: index % every == start - 1
        const Node* m = From(g, n->In("a"));
        if (Op(m, "math", "mod") && IsIndex(From(g, m->In("a"))) && ConstInt(*m, "b", &x.every) && x.every >= 1 &&
            ConstCopyNumber(*n, "b", &x.start)) {
            x.kind = SelKind::Every;
            *r = x;
            return true;
        }
        return false;
    }
    if (Op(n, "compare", "lt")) {  // Random: random() < percent / 100
        const Node* rnd = From(g, n->In("a"));
        double p = 0;
        if (!rnd || rnd->type != "random" || rnd->salt < 1 || rnd->salt > 0x7fffffff || !ConstNum(*n, "b", &p)) return false;
        x.kind = SelKind::Random, x.seed = (int)rnd->salt, x.percent = std::round(p * 100 * 1e9) / 1e9;
        *r = x;
        return true;
    }
    if (Op(n, "boolmath", "and")) {  // Position: lo <= position.axis <= hi
        const Node* a = From(g, n->In("a"));
        const Node* b = From(g, n->In("b"));
        if (!Op(a, "compare", "ge") || !Op(b, "compare", "le")) return false;
        const InputSlot* sa = a->In("a");
        const InputSlot* sb = b->In("a");
        if (!sa || !sb || !sa->link.from || sa->link.from != sb->link.from || sa->link.output != sb->link.output) return false;
        const Node* sep = g.Find(sa->link.from);
        if (!sep || sep->type != "separate_xyz" || sa->link.output < 0 || sa->link.output > 2) return false;
        const Node* pos = From(g, sep->In("vector"));
        if (!pos || pos->type != "position" || !pos->level.empty() || !ConstNum(*a, "b", &x.lo) || !ConstNum(*b, "b", &x.hi)) return false;
        x.kind = SelKind::Position, x.axis = sa->link.output;
        *r = x;
        return true;
    }
    return false;
}
// a condition, with NOT around it for Invert
bool Row(const Graph& g, const Node* n, SelRow* r)
{
    if (Condition(g, n, r)) return true;
    if (Op(n, "boolmath", "not") && Condition(g, From(g, n->In("a")), r)) {
        r->invert = true;
        return true;
    }
    return false;
}
// the rows of the block whose result n gives, folded from the left
bool Rows(const Graph& g, const Node* n, std::vector<SelRow>* rows)
{
    SelRow r;
    if (Row(g, n, &r)) {
        rows->push_back(r);
        return true;
    }
    const bool orNode = Op(n, "boolmath", "or"), andNode = Op(n, "boolmath", "and");
    if (!orNode && !andNode) return false;
    if (!Rows(g, From(g, n->In("a")), rows)) return false;
    const Node* b = From(g, n->In("b"));
    if (andNode && Op(b, "boolmath", "not") && Row(g, From(g, b->In("a")), &r)) {
        r.mode = SelMode::Subtract;
    } else if (Row(g, b, &r)) {
        r.mode = orNode ? SelMode::Add : SelMode::Intersect;
    } else {
        return false;
    }
    rows->push_back(r);
    return true;
}

bool IndexItems(const std::string& text, std::vector<std::pair<int, int>>* items)
{
    std::string t = text;
    for (char& c : t)
        if (c == ',') c = ' ';
    size_t i = 0;
    auto num = [&](int* v) {
        if (i < t.size() && t[i] == '+') ++i;
        const auto [end, ec] = std::from_chars(t.data() + i, t.data() + t.size(), *v);
        if (ec != std::errc{} || *v < 1) return false;
        i = (size_t)(end - t.data());
        return true;
    };
    while (true) {
        while (i < t.size() && t[i] == ' ') i++;
        if (i >= t.size()) break;
        int lo = 0, hi = 0;
        if (!num(&lo)) return false;
        hi = lo;
        if (i < t.size() && t[i] == '-') {
            i++;
            if (!num(&hi) || hi < lo) return false;
        }
        if (i < t.size() && t[i] != ' ') return false;
        items->push_back({lo, hi});
    }
    return !items->empty();
}

// the Set nodes (and their inputs) whose whole wire comes from `root`
std::vector<std::pair<uint32_t, std::string>> Users(const Graph& g, uint32_t root)
{
    std::vector<std::pair<uint32_t, std::string>> u;
    for (const Node& n : g.nodes)
        for (const InputSlot& s : n.inputs)
            if (s.link.from == root && n.In("selection") == &s) u.push_back({n.id, s.name});
    return u;
}

// the block's value nodes upstream of root (not past a geometry node)
std::vector<uint32_t> Block(const Graph& g, uint32_t root)
{
    std::vector<uint32_t> out, todo = {root};
    while (!todo.empty()) {
        const uint32_t id = todo.back();
        todo.pop_back();
        const Node* n = g.Find(id);
        if (!n || std::find(out.begin(), out.end(), id) != out.end()) continue;
        const NodeDef* d = DefFor(g, n->type);
        if (!d || d->FirstGeometryInput() >= 0 || (!d->outputs.empty() && d->outputs[0].type == Type::Geometry)) continue;
        out.push_back(id);
        for (const InputSlot& s : n->inputs) {
            if (s.link.from) todo.push_back(s.link.from);
            for (const Link& l : s.part)
                if (l.from) todo.push_back(l.from);
        }
    }
    return out;
}

// takes away the block that feeds root and its users' selection (nodes used outside it stay), and its Frame
void RemoveBlock(Graph& g, uint32_t root)
{
    const std::vector<uint32_t> block = Block(g, root);
    std::vector<std::string> keys;
    for (uint32_t id : block) keys.push_back(g.Find(id)->key);
    for (const auto& [id, input] : Users(g, root)) g.Find(id)->In(input)->link = {};
    for (bool changed = true; changed;) {
        changed = false;
        for (uint32_t id : block) {
            if (!g.Find(id) || Uses(g, id)) continue;
            RemoveNode(g, id);
            changed = true;
        }
    }
    for (size_t i = 0; i < g.frames.size(); i++) {
        Frame& f = g.frames[i];
        if (f.name != "Selection") continue;
        bool ours = false;
        for (const std::string& k : f.nodes) ours |= std::find(keys.begin(), keys.end(), k) != keys.end();
        if (!ours) continue;
        g.frames.erase(g.frames.begin() + (long)i);
        break;
    }
}

struct BlockWriter {
    Graph& g;
    std::string base;
    double x, y;
    std::vector<std::string> keys;
    std::vector<uint32_t> ids;
    uint32_t Add(const char* type, const char* op = "")
    {
        const uint32_t id = AddNode(g, type, UniqueKey(g, base + ".tmp"), x, y);
        std::string why;
        if (*op) {
            SetMathOp(g, id, op, &why);
            for (InputSlot& s : g.Find(id)->inputs) s.value = Value::F(0);  // as the code reader makes it
        }
        ids.push_back(id);
        y += 60;
        return id;
    }
    // the keys the code reader gives a formula written in the argument: <user's key>.<input>, so the printer writes
    // the block inline and reading it back keeps the keys (a node used twice keeps its first)
    void Rekey(uint32_t root, const std::string& key)
    {
        std::vector<std::pair<uint32_t, std::string>> todo = {{root, key}};
        std::vector<uint32_t> done;
        while (!todo.empty()) {
            auto [id, k] = todo.front();
            todo.erase(todo.begin());
            if (std::find(done.begin(), done.end(), id) != done.end()) continue;
            done.push_back(id);
            g.Find(id)->key = UniqueKey(g, k);
            for (const InputSlot& s : g.Find(id)->inputs)
                if (s.link.from && std::find(ids.begin(), ids.end(), s.link.from) != ids.end()) todo.push_back({s.link.from, k + "." + s.name});
        }
        for (uint32_t id : ids) keys.push_back(g.Find(id)->key);
    }
    void Wire(uint32_t from, int output, uint32_t to, const char* input) { g.Find(to)->In(input)->link = {from, output}; }
    void Set(uint32_t node, const char* input, Value v) { g.Find(node)->In(input)->value = v; }
    uint32_t Compare(const char* op, uint32_t from, int output, Value b)
    {
        const uint32_t c = Add("compare", op);
        Wire(from, output, c, "a");
        Set(c, "b", b);
        return c;
    }
    uint32_t Bool(const char* op, uint32_t a, uint32_t b = 0)
    {
        const uint32_t n = Add("boolmath", op);
        Wire(a, 0, n, "a");
        if (b) Wire(b, 0, n, "b");
        return n;
    }
    uint32_t Condition(const SelRow& r)
    {
        switch (r.kind) {
        case SelKind::Index: {
            std::vector<std::pair<int, int>> items;
            IndexItems(r.indices, &items);
            uint32_t acc = 0;
            for (const auto& [lo, hi] : items) {
                uint32_t it = 0;
                if (lo == hi) {
                    it = Compare("eq", Add("index"), 0, Value::I(lo - 1));
                } else {
                    const uint32_t ge = Compare("ge", Add("index"), 0, Value::I(lo - 1));
                    it = Bool("and", ge, Compare("le", Add("index"), 0, Value::I(hi - 1)));
                }
                acc = acc ? Bool("or", acc, it) : it;
            }
            return acc;
        }
        case SelKind::Every: {
            const uint32_t m = Add("math", "mod");
            Wire(Add("index"), 0, m, "a");
            Set(m, "b", Value::I(r.every));
            return Compare("eq", m, 0, Value::I(r.start - 1));
        }
        case SelKind::Random: {
            const uint32_t rnd = Add("random");
            g.Find(rnd)->salt = (uint64_t)r.seed;
            return Compare("lt", rnd, 0, Value::F(r.percent / 100));
        }
        case SelKind::Position: {
            const uint32_t sep = Add("separate_xyz");
            Wire(Add("position"), 0, sep, "vector");
            const uint32_t ge = Compare("ge", sep, r.axis, Value::F(r.lo));
            return Bool("and", ge, Compare("le", sep, r.axis, Value::F(r.hi)));
        }
        }
        return 0;
    }
};

std::string Noun(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    std::string s = d && !d->label.empty() ? d->label : n.type;
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
const Node* GeoSource(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    const int k = d ? d->FirstGeometryInput() : -1;
    if (k < 0) return nullptr;
    const InputSlot* s = n.In(d->inputs[(size_t)k].name);
    return s && s->link.from ? g.Find(s->link.from) : nullptr;
}
bool Upstream(const Graph& g, const Node* from, uint32_t target)
{
    std::vector<const Node*> todo = {from};
    std::vector<uint32_t> seen;
    while (!todo.empty()) {
        const Node* n = todo.back();
        todo.pop_back();
        if (!n || std::find(seen.begin(), seen.end(), n->id) != seen.end()) continue;
        if (n->id == target) return true;
        seen.push_back(n->id);
        for (const InputSlot& s : n->inputs)
            if (s.link.from) todo.push_back(g.Find(s.link.from));
    }
    return false;
}

}  // namespace

SelectionSpec ReadSelection(const Graph& g, uint32_t setNode)
{
    SelectionSpec s;
    const Node* n = g.Find(setNode);
    const InputSlot* in = n ? n->In("selection") : nullptr;
    if (!in || (!in->link.from && !HasAdapter(*in))) {
        if (in && !AsFloat(in->value)) s.broken = true, s.formula = "false";
        return s;
    }
    if (!Rows(g, From(g, in, in->link.output), &s.rows) || in->link.output != 0) {
        s.rows.clear();
        s.broken = true;
        s.formula = ExprText(g, in->link.from, in->link.output);
    }
    return s;
}

bool WriteSelection(Graph& g, uint32_t setNode, const SelectionSpec& spec)
{
    Node* n = g.Find(setNode);
    if (!n || !n->In("selection")) return false;
    for (const SelRow& r : spec.rows) {
        std::vector<std::pair<int, int>> items;
        if (r.kind == SelKind::Index && !IndexItems(r.indices, &items)) return false;
        if (r.kind == SelKind::Every && (r.every < 1 || r.start < 1)) return false;
        if (r.kind == SelKind::Random && r.seed < 1) return false;
        if (r.kind == SelKind::Position && (r.axis < 0 || r.axis > 2)) return false;
    }
    // the Sets that take the old block take the new one
    std::vector<std::pair<uint32_t, std::string>> users = {{setNode, "selection"}};
    if (const uint32_t old = n->In("selection")->link.from) {
        users = Users(g, old);
        RemoveBlock(g, old);
    }
    n = g.Find(setNode);
    n->In("selection")->link = {};
    for (Link& l : n->In("selection")->part) l = {};
    if (spec.rows.empty()) return true;
    BlockWriter w{g, n->key + ".selection", n->x - 320, n->y + 160, {}};
    uint32_t acc = 0;
    for (size_t i = 0; i < spec.rows.size(); i++) {
        const SelRow& r = spec.rows[i];
        uint32_t c = w.Condition(r);
        if (r.invert) c = w.Bool("not", c);
        if (!acc) {
            acc = c;
            continue;
        }
        if (r.mode == SelMode::Add) acc = w.Bool("or", acc, c);
        else if (r.mode == SelMode::Intersect) acc = w.Bool("and", acc, c);
        else acc = w.Bool("and", acc, w.Bool("not", c));
    }
    for (const auto& [id, input] : users) g.Find(id)->In(input)->link = {acc, 0};
    w.Rekey(acc, g.Find(setNode)->key + ".selection");
    Frame f;
    for (const Frame& x : g.frames) f.id = std::max(f.id, x.id);
    f.id++;
    f.name = "Selection";
    f.nodes = w.keys;
    g.frames.push_back(f);
    return true;
}

std::string SelectionNoun(const Graph& g, uint32_t setNode)
{
    const Node* n = g.Find(setNode);
    if (!n || n->level == "leaves") return "copy";
    if (!n->level.empty()) {
        const Node* p = g.FindKey(n->level.substr(0, n->level.find('/')));
        return p ? Noun(g, *p) : "copy";
    }
    const Node* from = n->from.empty() ? nullptr : g.FindKey(n->from);
    for (const Node* p = GeoSource(g, *n); p; p = GeoSource(g, *p)) {
        const int depth = DepthChange(g, *p);
        if (depth > 0 && (!from || Upstream(g, GeoSource(g, *p), from->id))) return Noun(g, *p);
        if (!from && depth != 0) break;
    }
    return "copy";
}

std::string SelectionSummary(const Graph& g, uint32_t setNode)
{
    const SelectionSpec s = ReadSelection(g, setNode);
    if (s.broken) return "\xC6\x92 " + s.formula;
    if (s.rows.empty()) return "All";
    const std::string noun = SelectionNoun(g, setNode);
    std::string t;
    for (size_t i = 0; i < s.rows.size() && i < 2; i++) {
        const SelRow& r = s.rows[i];
        if (i) t += r.mode == SelMode::Add ? " or " : r.mode == SelMode::Intersect ? " and " : " except ";
        if (r.invert) t += "not ";
        switch (r.kind) {
        case SelKind::Index: t += "Index of " + noun + " = " + r.indices; break;
        case SelKind::Every:
            t += "Every " + std::to_string(r.every) + " of " + noun;
            if (r.start > 1) t += ", from " + std::to_string(r.start);
            break;
        case SelKind::Random: t += "Random " + Num(r.percent) + "%"; break;
        case SelKind::Position: t += std::string("Position ") + "XYZ"[r.axis] + " " + Num(r.lo) + " to " + Num(r.hi); break;
        }
    }
    if (s.rows.size() > 2) t += " ... and " + std::to_string(s.rows.size() - 2) + " more";
    return t;
}

int SelectionShared(const Graph& g, uint32_t setNode)
{
    const Node* n = g.Find(setNode);
    const InputSlot* in = n ? n->In("selection") : nullptr;
    if (!in || !in->link.from || Users(g, in->link.from).size() < 2) return 0;
    std::vector<uint32_t> roots;
    for (const Node& x : g.nodes) {
        const InputSlot* s = x.In("selection");
        if (s && s->link.from && std::find(roots.begin(), roots.end(), s->link.from) == roots.end() &&
            Users(g, s->link.from).size() >= 2)
            roots.push_back(s->link.from);
    }
    std::sort(roots.begin(), roots.end());
    return (int)(std::find(roots.begin(), roots.end(), in->link.from) - roots.begin()) + 1;
}

bool MakeSeparate(Graph& g, uint32_t setNode)
{
    if (!SelectionShared(g, setNode)) return false;
    const SelectionSpec s = ReadSelection(g, setNode);
    if (s.broken) return false;
    g.Find(setNode)->In("selection")->link = {};
    return WriteSelection(g, setNode, s);
}

}  // namespace dx5

// ---- Pick Layer and Set Layer (08 "Pick Layer", "Set Layer") ----
namespace dx5 {

namespace {

std::vector<double> NumbersOf(const std::string& text)
{
    std::vector<double> v;
    size_t i = 0;
    while (i < text.size()) {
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
// the table's numbers (the first line; named parts follow it)
std::string MainText(const std::string& text) { return TextPart(text, ""); }

// the Layers merge a Pick Layer reads, and its rows
const Node* LayersOf(const Graph& g, const Node& pick, LayersSpec* rows)
{
    if (pick.type != "pick" || pick.from.empty() || !pick.level.empty()) return nullptr;
    const Node* m = g.FindKey(pick.from);
    if (!m || m->type != "merge") return nullptr;
    LayersSpec s;
    for (const char* c = kMergeInputs; *c; c++) {
        const InputSlot* in = m->In(std::string(1, *c));
        if (!in || !in->link.from) continue;
        const Node* x = g.Find(in->link.from);
        LayersRow r;
        if (in->link.output != 0 || !x || !RowOf(g, *x, &r)) return nullptr;
        s.rows.push_back(r);
    }
    *rows = s;
    return m;
}
// how many candidates a row is
int Spread(const LayersRow& r) { return r.chain.empty() && r.layer >= 1 ? r.count : 1; }

struct PickValue {
    std::string type, text;  // index_table / weighted_random and its text
    int offset = 0, seed = 0;
};
bool PickValueOf(const LayersSpec& layers, const PickLayerSpec& s, PickValue* v)
{
    if (s.n.size() != layers.rows.size() || (!s.keys.empty() && s.keys.size() != layers.rows.size())) return false;
    std::vector<double> nums;
    if (!s.random) {
        int cand = 0;
        for (size_t i = 0; i < layers.rows.size(); i++) {
            const double n = s.n[i];
            if (n < 0 || n != std::floor(n)) return false;
            for (int j = 0; j < Spread(layers.rows[i]); j++, cand++)
                for (int k = 0; k < (int)n; k++) nums.push_back(cand);
        }
        v->type = "index_table", v->text = Joined(nums), v->offset = s.start - 1;
        return true;
    }
    std::string rows, keys;
    bool defaultKeys = true;
    for (size_t i = 0; i < layers.rows.size(); i++) {
        const LayersRow& r = layers.rows[i];
        if (s.n[i] < 0) return false;
        for (int j = 0; j < Spread(r); j++) nums.push_back(s.n[i]);
        std::string row = !r.chain.empty() || r.layer < 1 ? "0" : std::to_string(r.layer);
        if (r.chain.empty() && r.layer >= 1 && r.count > 1) row += "-" + std::to_string(r.layer + r.count - 1);
        rows += (rows.empty() ? "" : " ") + row;
        const int key = s.keys.empty() ? (int)i * 16 : s.keys[i];
        defaultKeys &= key == (int)i * 16;
        keys += (keys.empty() ? "" : " ") + std::to_string(key);
    }
    v->type = "weighted_random", v->seed = s.seed;
    v->text = WithTextPart(Joined(nums), "rows", rows);
    if (!defaultKeys) v->text = WithTextPart(v->text, "keys", keys);
    return true;
}

// the node fed by `id`'s geometry output through a geometry input
std::vector<const Node*> Downstream(const Graph& g, uint32_t id)
{
    std::vector<const Node*> out;
    for (const Node& n : g.nodes) {
        const NodeDef* d = DefFor(g, n.type);
        if (!d) continue;
        for (size_t k = 0; k < n.inputs.size() && k < d->inputs.size(); k++)
            if (d->inputs[k].type == Type::Geometry && n.inputs[k].link.from == id) out.push_back(&n);
    }
    return out;
}

std::string ChainHeadOf(const Node& n)
{
    const std::string k = n.key, t = "_" + n.type;
    size_t at = k.rfind(t);
    if (at == std::string::npos || at == 0) return k;
    const std::string rest = k.substr(at + t.size());
    if (!rest.empty() && (rest[0] != '_' || rest.find_first_not_of("0123456789", 1) != std::string::npos)) return k;
    return k.substr(0, at);
}

}  // namespace

bool ReadPickLayer(const Graph& g, uint32_t pickNode, PickLayerSpec* out)
{
    const Node* p = g.Find(pickNode);
    LayersSpec layers;
    if (!p || !LayersOf(g, *p, &layers)) return false;
    const Node* v = From(g, p->In("value"));
    if (!v) return false;
    PickLayerSpec s;
    size_t first = 0;  // each row's first candidate
    std::vector<size_t> firsts;
    for (const LayersRow& r : layers.rows) firsts.push_back(first), first += (size_t)Spread(r);
    if (v->type == "index_table") {
        int offset = 0;
        if (!ConstInt(*v, "offset", &offset) || !Constant(v->In("index")) || v->In("index")->link.from) return false;
        const std::vector<double> t = NumbersOf(MainText(v->text));
        for (size_t i = 0; i < layers.rows.size(); i++) s.n.push_back((double)std::count(t.begin(), t.end(), (double)firsts[i]));
        s.start = offset + 1;
    } else if (v->type == "weighted_random") {
        if (!ConstInt(*v, "seed", &s.seed)) return false;
        const std::vector<double> w = NumbersOf(MainText(v->text));
        for (size_t i = 0; i < layers.rows.size(); i++) s.n.push_back(firsts[i] < w.size() ? w[firsts[i]] : 0);
        s.random = true;
        const std::string keys = TextPart(v->text, "keys");
        if (!keys.empty())
            for (double k : NumbersOf(keys)) s.keys.push_back((int)k);
    } else {
        return false;
    }
    // the shape: what this spec writes is what is there
    PickValue want;
    if (!PickValueOf(layers, s, &want) || want.type != v->type || want.text != v->text) return false;
    if (s.random && !s.keys.empty()) {
        bool def = true;
        for (size_t i = 0; i < s.keys.size(); i++) def &= s.keys[i] == (int)i * 16;
        if (def) return false;
    }
    *out = s;
    return true;
}

bool WritePickLayer(Graph& g, uint32_t pickNode, const PickLayerSpec& spec)
{
    Node* p = g.Find(pickNode);
    LayersSpec layers;
    PickValue v;
    if (!p || !LayersOf(g, *p, &layers) || !PickValueOf(layers, spec, &v)) return false;
    const std::string key = p->key;
    if (const uint32_t old = p->In("value")->link.from) {
        p->In("value")->link = {};
        if (!Uses(g, old)) RemoveNode(g, old);
    }
    p = g.Find(pickNode);
    const uint32_t id = AddNode(g, v.type, UniqueKey(g, key + ".value"), p->x - 240, p->y + 90);
    Node* n = g.Find(id);
    n->text = v.text;
    if (v.type == "index_table") n->In("offset")->value = Value::I(v.offset);
    else n->In("seed")->value = Value::I(v.seed);
    g.Find(pickNode)->In("value")->link = {id, 0};
    return true;
}

uint32_t AddPickLayer(Graph& g, uint32_t after, const std::string& layersKey)
{
    const Node* a = g.Find(after);
    const Node* m = g.FindKey(layersKey);
    if (!a || !m || m->type != "merge") return 0;
    const std::vector<const Node*> next = Downstream(g, after);
    std::vector<uint32_t> nextIds;
    for (const Node* n : next) nextIds.push_back(n->id);
    const uint32_t p = AddNode(g, "pick", UniqueKey(g, ChainHeadOf(*a) + "_pick"), a->x + 220, a->y);
    g.Find(p)->from = layersKey;
    g.Find(p)->In("geometry")->link = {after, 0};
    for (uint32_t id : nextIds) {
        Node* n = g.Find(id);
        const NodeDef* d = DefFor(g, n->type);
        for (size_t k = 0; d && k < n->inputs.size() && k < d->inputs.size(); k++)
            if (d->inputs[k].type == Type::Geometry && n->inputs[k].link.from == after) n->inputs[k].link = {p, 0};
    }
    LayersSpec layers;
    LayersOf(g, *g.Find(p), &layers);
    PickLayerSpec s;
    s.n.assign(layers.rows.size(), 1);
    if (!WritePickLayer(g, p, s)) {
        RemoveNode(g, p);
        return 0;
    }
    return p;
}

bool ReadPickLayerCandidates(const Graph& g, uint32_t pickNode, LayersSpec* out)
{
    const Node* p = g.Find(pickNode);
    return p && p->type == "pick" && LayersOf(g, *p, out);
}

std::string PickLayerOverride(const Graph& g, uint32_t pickNode, uint32_t* target)
{
    if (target) *target = 0;
    const Node* p = g.Find(pickNode);
    if (!p || p->type != "pick" || p->from.empty()) return "";
    std::vector<uint32_t> todo = {pickNode}, seen;
    while (!todo.empty()) {
        const uint32_t id = todo.back();
        todo.pop_back();
        if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
        seen.push_back(id);
        for (const Node* n : Downstream(g, id)) {
            const InputSlot* sel = n->In("selection");
            const bool all = sel && !sel->link.from && !HasAdapter(*sel) && AsFloat(sel->value) != 0;
            PickLayerSpec ps;
            SetLayerSpec ss;
            if (all && n->type == "pick" && n->from == p->from && ReadPickLayer(g, n->id, &ps)) {
                if (target) *target = n->id;
                return "Pick Layer below re-picks every copy";
            }
            if (all && n->type == "set_source" && ReadSetLayer(g, n->id, &ss)) {
                if (target) *target = n->id;
                return "Set Layer in Merge sets every copy";
            }
            todo.push_back(n->id);
        }
    }
    return "";
}

namespace {
// the texts WriteSetLayer writes for a spec: the table's, and (Random) the weighted_random's. False: not writable.
bool SetLayerTexts(const SetLayerSpec& spec, std::string* table, std::string* random)
{
    std::vector<double> t, chances;
    std::string rows;
    if (spec.rows.empty()) return false;
    for (const SetLayerRow& r : spec.rows) {
        if (r.layer != -1 && (r.layer < 1 || r.layer > kNumLayers)) return false;
        if (spec.random) {
            if (r.n < 0) return false;
            t.push_back(r.layer < 1 ? -1 : r.layer - 1);
            chances.push_back(r.n);
            rows += (rows.empty() ? "" : " ") + std::to_string(r.layer < 1 ? 0 : r.layer);
        } else {
            if (r.n < 1 || r.n != std::floor(r.n)) return false;
            for (int k = 0; k < (int)r.n; k++) t.push_back(r.layer < 1 ? -1 : r.layer - 1);
        }
    }
    *table = Joined(t);
    *random = spec.random ? WithTextPart(Joined(chances), "rows", rows) : "";
    return true;
}
}  // namespace

bool ReadSetLayer(const Graph& g, uint32_t setSource, SetLayerSpec* out)
{
    const Node* s = g.Find(setSource);
    if (!s || s->type != "set_source" || !s->level.empty()) return false;
    const Node* t = From(g, s->In("source"));
    if (!t || t->type != "index_table") return false;
    const std::vector<double> table = NumbersOf(MainText(t->text));
    SetLayerSpec r;
    const InputSlot* ix = t->In("index");
    const Node* w = nullptr;
    int offset = 0;
    if (!ConstInt(*t, "offset", &offset)) return false;
    if (ix && (ix->link.from || HasAdapter(*ix))) {
        w = From(g, ix);
        if (!w || w->type != "weighted_random" || !ConstInt(*w, "seed", &r.seed) || offset != 0) return false;
        const std::vector<double> chances = NumbersOf(MainText(w->text));
        if (chances.size() != table.size()) return false;
        r.random = true;
        for (size_t i = 0; i < table.size(); i++) r.rows.push_back({table[i] < 0 ? -1 : (int)table[i] + 1, chances[i]});
    } else {
        r.start = offset + 1;
        for (double x : table) {
            const int layer = x < 0 ? -1 : (int)x + 1;
            if (!r.rows.empty() && r.rows.back().layer == layer) r.rows.back().n += 1;
            else r.rows.push_back({layer, 1});
        }
    }
    // the shape: what this spec writes is what is there
    std::string tt, wt;
    if (!SetLayerTexts(r, &tt, &wt) || tt != t->text || (w && wt != w->text)) return false;
    *out = r;
    return true;
}

std::string RackLayerSequence(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    if (!n) return "";
    const Node* table = From(g, n->In(n->type == "pick" ? "value" : "source"));
    if (!table || table->type != "index_table") return "";
    const InputSlot* index = table->In("index");
    if (index && (index->link.from || HasAdapter(*index))) return "";
    const auto values = NumbersOf(MainText(table->text));
    if (values.empty()) return "";
    int offset = 0;
    if (!ConstInt(*table, "offset", &offset)) return "";
    std::vector<std::string> candidates;
    LayersSpec layers;
    if (n->type == "pick" && ReadPickLayerCandidates(g, node, &layers)) {
        for (const LayersRow& row : layers.rows) {
            for (int k = 0; k < Spread(row); ++k)
                candidates.push_back(!row.chain.empty() ? row.chain : row.layer < 1 ? "This Layer" : std::to_string(row.layer + k));
        }
    }
    const size_t nextHead = std::clamp<size_t>(values.size() - 1, 1, 3);
    const size_t length = values.size() + nextHead;
    std::string result;
    for (size_t i = 0; i < length; ++i) {
        if (i) result += i == values.size() ? " │ " : " ";
        const int value = (int)values[(i + std::max(0, offset)) % values.size()];
        if (value >= 0 && value < (int)candidates.size()) result += candidates[value];
        else result += value < 0 ? "This Layer" : std::to_string(value + 1);
    }
    result += " …";
    const std::string noun = SelectionNoun(g, node);
    if (noun == "grid") result += "   (row by row →)";
    else result += "   (copy by copy →)";
    return result;
}

bool WriteSetLayer(Graph& g, uint32_t setSource, const SetLayerSpec& spec)
{
    Node* s = g.Find(setSource);
    std::string tableText, randomText;
    if (!s || s->type != "set_source" || !SetLayerTexts(spec, &tableText, &randomText)) return false;
    const std::string key = s->key;
    if (const uint32_t old = s->In("source")->link.from) {
        const std::vector<uint32_t> block = Block(g, old);
        s->In("source")->link = {};
        for (bool changed = true; changed;) {
            changed = false;
            for (uint32_t id : block)
                if (g.Find(id) && !Uses(g, id)) RemoveNode(g, id), changed = true;
        }
    }
    s = g.Find(setSource);
    const double x = s->x - 240, y = s->y + 90;
    const uint32_t t = AddNode(g, "index_table", UniqueKey(g, key + ".source"), x, y);
    g.Find(t)->text = tableText;
    if (spec.random) {
        const uint32_t w = AddNode(g, "weighted_random", UniqueKey(g, key + ".source.index"), x - 220, y);
        g.Find(w)->text = randomText;
        g.Find(w)->In("seed")->value = Value::I(spec.seed);
        g.Find(t)->In("index")->link = {w, 0};
    } else {
        g.Find(t)->In("offset")->value = Value::I(spec.start - 1);
    }
    g.Find(setSource)->In("source")->link = {t, 0};
    return true;
}

}  // namespace dx5

// ---- the model (08 "作り") ----
namespace dx5 {

namespace {

const NodeDef* DefOf(const Graph& g, const Node& n) { return DefFor(g, n.type); }

int GeoInputCount(const Graph& g, const Node& n)
{
    const NodeDef* d = DefOf(g, n);
    int k = 0;
    if (d)
        for (const InputDef& in : d->inputs) k += in.type == Type::Geometry;
    return k;
}
// the node in n's first geometry input
const Node* Above(const Graph& g, const Node& n)
{
    const NodeDef* d = DefOf(g, n);
    const int k = d ? d->FirstGeometryInput() : -1;
    if (k < 0) return nullptr;
    const InputSlot* s = n.In(d->inputs[(size_t)k].name);
    return s && s->link.from && s->link.output == 0 ? g.Find(s->link.from) : nullptr;
}
// the wires out of a node, and the from: that name it
int Readers(const Graph& g, const Node& n)
{
    int k = Uses(g, n.id);
    for (const Node& x : g.nodes) k += x.from == n.key;
    return k;
}

// an argument the rack shows as a field: unwired, a macro, or a formula that reads macros only
bool FieldValue(const Graph& g, const InputSlot& s)
{
    auto ok = [&](uint32_t from) {
        const Node* n = g.Find(from);
        if (!n) return false;
        if (MacroKindOfNode(n->type) || n->type == "param") return true;  // a group's argument too
        if (n->type != "expr") return false;
        for (const InputSlot& in : n->inputs) {
            if (in.link.from && !MacroKindOfNode(g.Find(in.link.from) ? g.Find(in.link.from)->type : "")) return false;
            for (const Link& l : in.part)
                if (l.from) return false;
        }
        // the formula reads no element values: its names are only its inputs, wired to macros or unwired (08 "値の欄"),
        // and its calls only math functions
        std::vector<FormulaLine> lines;
        Diag d;
        if (!ParseFormula(n->text, &lines, &d) || lines.size() != 1 || !lines[0].expr) return false;
        std::function<bool(const Expr&)> pure = [&](const Expr& e) {
            switch (e.kind) {
            case Expr::Num: return true;
            case Expr::Name: return n->In(e.text) != nullptr;
            case Expr::Member: return !e.args.empty() && e.args[0]->kind == Expr::Name && pure(*e.args[0]);
            case Expr::Call:
                if (!IsMathFunction(e.text) || !e.named.empty()) return false;
                break;
            case Expr::Unary:
            case Expr::Binary:
            case Expr::Cond: break;
            default: return false;
            }
            for (const auto& a : e.args)
                if (!pure(*a)) return false;
            return true;
        };
        return pure(*lines[0].expr);
    };
    if (s.link.from && !ok(s.link.from)) return false;
    for (const Link& l : s.part)
        if (l.from && !ok(l.from)) return false;
    return true;
}

std::string Title(const Graph& g, const Node& n)
{
    if (n.body) return "Set Block";
    if (FindUserGroup(g, n.type)) return n.type;
    const NodeDef* d = DefOf(g, n);
    return d && !d->label.empty() ? d->label : n.type;
}

// An input without its own display label: "count_x" -> "Count X" (09 "表示名").
std::string RackLabel(const std::string& name)
{
    std::string label;
    bool start = true;
    for (char ch : name) {
        if (ch == '_') ch = ' ';
        label += start && ch >= 'a' && ch <= 'z' ? char(ch - 'a' + 'A') : ch;
        start = ch == ' ';
    }
    return label;
}

std::vector<RackField> FieldsOf(const Graph& g, const Node& n)
{
    std::vector<RackField> f;
    const NodeDef* d = DefOf(g, n);
    if (!d) return f;
    bool selection = false;
    for (size_t k = 0; k < d->inputs.size(); k++) {
        const InputDef& in = d->inputs[k];
        if (in.type == Type::Geometry) continue;
        if (in.name == "selection") {
            selection = true;
            continue;
        }
        const std::string label = in.label.empty() ? RackLabel(in.name) : in.label;
        if (in.type == Type::Vector || in.type == Type::Rotation)
            for (int a = 0; a < 3; a++) f.push_back({in.name, a, label, false});
        else
            f.push_back({in.name, -1, label, false});
    }
    if (selection) f.push_back({"selection", -1, "Selection", true});
    return f;
}

RackUnit TextUnit(const Node& n)
{
    RackUnit u;
    u.kind = RackUnit::Text, u.node = n.id, u.text = n.key;
    return u;
}

// one step as a unit (merge rack: picks are text)
RackUnit StepUnit(const Graph& g, const Node& n, bool mergeRack)
{
    const int depth = DepthChange(g, n);
    if (depth == kNotGG || GeoInputCount(g, n) != 1) return TextUnit(n);
    RackUnit u;
    u.node = n.id, u.depth = depth, u.name = Title(g, n);
    PickLayerSpec pl;
    SetLayerSpec sl;
    if (n.type == "pick") {
        if (mergeRack || !ReadPickLayer(g, n.id, &pl)) return TextUnit(n);
        u.kind = RackUnit::Call, u.name = "Pick Layer";
    } else if (n.type == "set_source" && ReadSetLayer(g, n.id, &sl)) {
        u.kind = RackUnit::Call, u.name = "Set Layer";
    } else {
        const NodeDef* d = DefOf(g, n);
        for (size_t k = 0; d && k < n.inputs.size() && k < d->inputs.size(); k++)
            if (d->inputs[k].type != Type::Geometry && d->inputs[k].name != "selection" && !FieldValue(g, n.inputs[k])) return TextUnit(n);
        if (n.type == "flatten") {
            u.kind = RackUnit::Call;
            const std::string levels = TextPart(n.text, "levels");
            u.text = levels.empty() ? n.level : levels;
        } else if (depth >= 1) {
            u.kind = RackUnit::Placement;
        } else if (n.body) {
            u.kind = RackUnit::Group, u.canOpen = true, u.text = SetBlockBodyCode(g, n);
        } else if (depth == 0 && FindUserGroup(g, n.type)) {
            u.kind = RackUnit::Group, u.canOpen = true;
        } else {
            u.kind = RackUnit::Call;
        }
    }
    if (u.name != "Pick Layer" && u.name != "Set Layer") u.fields = FieldsOf(g, n);
    else u.fields = {{"selection", -1, "Selection", true}};
    if ((depth >= 1 && FindUserGroup(g, n.type)) || GroupSource(n.type)) u.canOpen = true;
    return u;
}

// a merge whose inputs each start from the same step `from` (the lanes, 08 "並べてつなぐ"): its lanes' units
bool Lanes(const Graph& g, const Node& m, std::vector<std::vector<RackUnit>>* lanes, const Node** from);

// the units of the chain that ends at `last`, walking up (stop: the top, a step used elsewhere)
std::vector<RackUnit> ChainUnits(const Graph& g, const Node* last, bool mergeRack, const Node* stopAt = nullptr)
{
    std::vector<RackUnit> up;  // bottom first
    const Node* n = last;
    const Node* lanesFrom = nullptr;  // the step every lane of the Merge below reads
    while (n && n != stopAt) {
        if (n != last && n != lanesFrom && Readers(g, *n) >= 2) {
            up.push_back(TextUnit(*n));
            break;
        }
        if (n->type == "param_geo") break;
        if (n->type == "merge") {
            std::vector<std::vector<RackUnit>> lanes;
            const Node* from = nullptr;
            if (Lanes(g, *n, &lanes, &from)) {
                RackUnit u;
                u.kind = RackUnit::Merge, u.node = n->id, u.name = "Merge", u.lanes = lanes;
                up.push_back(u);
                n = lanesFrom = from;
                continue;
            }
            up.push_back(TextUnit(*n));
            break;
        }
        RackUnit u = StepUnit(g, *n, mergeRack);
        up.push_back(u);
        const Node* a = Above(g, *n);
        if (!mergeRack && u.kind == RackUnit::Placement && !stopAt) {
            // the top placement: the Layers above it (or a placement above that)
            LayersSpec ls;
            if (!a || ReadLayers(g, n->id, &ls)) {
                RackUnit l;
                l.kind = RackUnit::Layers, l.node = n->id, l.name = "Layers";
                up.push_back(l);
                break;
            }
        }
        n = a;
    }
    return std::vector<RackUnit>(up.rbegin(), up.rend());
}

// Walk the geometry of each lane, stepping across nested merges to their common input.
bool FindLaneEnds(const Graph& g, const Node& m, std::vector<const Node*>& ends, const Node*& start)
{
    for (const char* c = kMergeInputs; *c; c++) {
        const InputSlot* in = m.In(std::string(1, *c));
        if (!in || !in->link.from) continue;
        const Node* end = g.Find(in->link.from);
        const Node* x = end;
        bool inside = false;
        while (x && (inside || Readers(g, *x) == 1)) {
            inside = false;
            if (x->type == "merge") {
                std::vector<const Node*> nested;
                const Node* nestedStart = nullptr;
                if (!FindLaneEnds(g, *x, nested, nestedStart)) return false;
                x = nestedStart;
                // Every reader of this step belongs to the nested merge.
                inside = true;
            } else {
                x = Above(g, *x);
            }
        }
        if (!x || x == end || (start && x != start)) return false;
        start = x;
        ends.push_back(end);
    }
    return ends.size() >= 2 && start && Readers(g, *start) == (int)ends.size();
}

bool Lanes(const Graph& g, const Node& m, std::vector<std::vector<RackUnit>>* lanes, const Node** from)
{
    std::vector<const Node*> ends;
    const Node* start = nullptr;
    if (!FindLaneEnds(g, m, ends, start)) return false;
    for (const Node* end : ends) lanes->push_back(ChainUnits(g, end, false, start));
    *from = start;
    return true;
}

const Node* ChainLabelNode(const Graph& g, const std::vector<RackUnit>& units)
{
    return units.empty() ? nullptr : g.Find(units.back().node);
}

std::string ChainName(const Graph& g, const std::vector<RackUnit>& units)
{
    if (const Node* n = ChainLabelNode(g, units); n && !n->label.empty()) return n->label;
    std::string arr = "Nodes", source = "Nodes";
    for (const RackUnit& u : units)
        if (u.kind == RackUnit::Placement) arr = u.name;
    if (!units.empty() && units[0].kind == RackUnit::Layers) {
        LayersSpec s;
        ReadLayers(g, units[0].node, &s);
        if (s.rows.size() > 1) source = "Layers";
        else if (s.rows.empty() || (s.rows[0].chain.empty() && s.rows[0].layer < 1)) source = "This Layer";
        else if (!s.rows[0].chain.empty()) source = s.rows[0].chain;
        else source = "Layer " + std::to_string(s.rows[0].layer);
    }
    return arr + " of " + source;
}

// The output Merge, excluding a Layers merge and a merge whose inputs are lanes.
const Node* OutputMerge(const Graph& g, std::vector<const Node*>* trunk)
{
    const Node* out = g.OutputNode();
    if (!out) return nullptr;
    std::vector<std::vector<RackUnit>> lanes;
    const Node* from = nullptr;
    for (const Node* x = Above(g, *out); x; x = Above(g, *x)) {
        if (Readers(g, *x) >= 2) break;
        LayersSpec ls;
        if (x->type == "merge") {
            if (!trunk->empty() && DepthChange(g, *trunk->back()) >= 1 && ReadLayers(g, trunk->back()->id, &ls))
                break;
            return Lanes(g, *x, &lanes, &from) ? nullptr : x;
        }
        trunk->push_back(x);
    }
    return nullptr;
}

}  // namespace

std::vector<RackChainV2> RackModel(const Graph& g)
{
    std::vector<RackChainV2> r;
    const Node* out = g.OutputNode();
    if (!out) return r;
    std::vector<const Node*> trunk;  // below the Merge, bottom first
    const Node* merge = OutputMerge(g, &trunk);
    const Node* n = Above(g, *out);
    std::vector<const Node*> ends;
    if (merge) {
        for (const char* c = kMergeInputs; *c; c++)
            if (const InputSlot* in = merge->In(std::string(1, *c)); in && in->link.from) ends.push_back(g.Find(in->link.from));
    } else if (n) {
        ends.push_back(n);
        trunk.clear();
    }
    for (const Node* e : ends) {
        RackChainV2 c;
        c.units = ChainUnits(g, e, false);
        c.name = ChainName(g, c.units);
        r.push_back(c);
    }
    // used in: a chain whose end is a row of another chain's Layers
    for (size_t i = 0; i < r.size(); i++)
        for (size_t j = 0; j < r.size(); j++) {
            if (i == j || r[j].units.empty() || r[j].units[0].kind != RackUnit::Layers) continue;
            LayersSpec s;
            if (!ReadLayers(g, r[j].units[0].node, &s)) continue;
            for (const LayersRow& row : s.rows)
                if (!row.chain.empty() && row.chain == ends[i]->key) r[i].usedIn = "used in " + r[j].name;
        }
    RackChainV2 m;
    m.merge = true, m.name = "Merge";
    for (auto it = trunk.rbegin(); it != trunk.rend(); ++it) m.units.push_back(StepUnit(g, **it, true));
    r.push_back(m);
    return r;
}

std::vector<RackUnit> RackGroupBody(const Graph& g, uint32_t groupNode, Graph* bodyOut)
{
    const Node* n = g.Find(groupNode);
    if (!n) return {};
    std::shared_ptr<const Graph> body = n->body;
    if (!body)
        if (const UserGroup* u = FindUserGroup(g, n->type)) body = u->body;
    if (!body) {
        const std::string* source = GroupSource(n->type);
        if (!source) return {};
        auto builtin = std::make_shared<Graph>();
        std::string name;
        std::vector<Diag> errors;
        if (!GroupToGraph(*source, builtin.get(), &name, &errors)) return {};
        body = std::move(builtin);
    }
    if (bodyOut) *bodyOut = *body;
    const Node* ret = nullptr;
    for (const Node& x : body->nodes)
        if (x.type == "group_output") ret = &x;
    const InputSlot* s = ret && !ret->inputs.empty() ? &ret->inputs[0] : nullptr;
    if (!s || !s->link.from) return {};
    return ChainUnits(*body, body->Find(s->link.from), true);
}

}  // namespace dx5


// ---- edits (08 "操作") ----
namespace dx5 {

namespace {

void RemoveUnitAndValues(Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    if (!n) return;
    std::vector<uint32_t> values;
    for (const InputSlot& s : n->inputs)
        for (const Link& link : {s.link, s.part[0], s.part[1], s.part[2]}) {
            if (!link.from) continue;
            const auto block = Block(g, link.from);
            values.insert(values.end(), block.begin(), block.end());
        }
    if (const InputSlot* sel = n->In("selection"); sel && sel->link.from && Users(g, sel->link.from).size() == 1) {
        SelectionSpec none;
        WriteSelection(g, node, none);
    }
    RemoveNode(g, node);
    for (bool changed = true; changed;) {
        changed = false;
        for (uint32_t id : values)
            if (g.Find(id) && !Uses(g, id)) RemoveNode(g, id), changed = true;
    }
}

void RemoveLaneUnits(Graph& g, const std::vector<RackUnit>& units)
{
    for (auto it = units.rbegin(); it != units.rend(); ++it) {
        const RackUnit& u = *it;
        RemoveUnitAndValues(g, u.node);
        for (const auto& lane : u.lanes) RemoveLaneUnits(g, lane);
    }
}

void AddPointsLane(Graph& g, uint32_t merge, int lane, uint32_t from)
{
    const Node* m = g.Find(merge);
    const std::string input(1, kMergeInputs[lane]);
    const uint32_t p = AddNode(g, "points", UniqueKey(g, m->key + "_" + input),
                               m->x - kNodeColumnStep, m->y + 70.0 * lane);
    g.Find(p)->In("count")->value = Value::I(1);
    g.Find(p)->In("geometry")->link = {from, 0};
    g.Find(merge)->In(input)->link = {p, 0};
}

// the node whose output goes on down from a unit (Layers: the merge above the top placement, or 0)
uint32_t OutOf(const Graph& g, const RackUnit& u)
{
    if (u.kind != RackUnit::Layers) return u.node;
    const Node* top = g.Find(u.node);
    const InputSlot* s = top ? top->In("geometry") : nullptr;
    return s ? s->link.from : 0;
}
// the geometry inputs that take `from`'s result in the units at and below `at` that read it directly
std::vector<std::pair<uint32_t, std::string>> TakersBelow(const Graph& g, const std::vector<RackUnit>& units, size_t at, uint32_t from)
{
    std::vector<std::pair<uint32_t, std::string>> r;
    std::vector<uint32_t> nodes;
    if (at < units.size()) {
        if (units[at].kind == RackUnit::Merge) {
            for (const auto& lane : units[at].lanes)
                if (!lane.empty()) nodes.push_back(lane.front().node);
        } else {
            nodes.push_back(units[at].node);
        }
    } else {
        for (const Node& n : g.nodes) nodes.push_back(n.id);  // the bottom: whoever reads it (the Merge, the Output)
    }
    for (uint32_t id : nodes) {
        const Node* n = g.Find(id);
        const NodeDef* d = n ? DefFor(g, n->type) : nullptr;
        for (size_t k = 0; d && k < n->inputs.size() && k < d->inputs.size(); k++)
            if (d->inputs[k].type == Type::Geometry && from && n->inputs[k].link.from == from) r.push_back({id, n->inputs[k].name});
    }
    if (!from && at < units.size() && at > 0 && units[at - 1].kind == RackUnit::Layers) {
        // This Layer above: the top placement's empty geometry
        const Node* n = g.Find(units[at].node);
        if (n && n->In("geometry")) r.push_back({n->id, "geometry"});
    }
    return r;
}
std::string HeadOfChain(const Graph& g, const std::vector<RackUnit>& units)
{
    for (auto it = units.rbegin(); it != units.rend(); ++it)
        if (const Node* n = g.Find(it->node); n && it->kind != RackUnit::Layers) return ChainHeadOf(*n);
    if (!units.empty())
        if (const Node* n = g.Find(units[0].node)) return ChainHeadOf(*n);
    return "g";
}
std::string LayersKey(const Graph& g, const std::vector<RackUnit>& units)
{
    if (units.empty() || units[0].kind != RackUnit::Layers) return "";
    const Node* m = g.Find(OutOf(g, units[0]));
    return m && m->type == "merge" ? m->key : "";
}
// the node wired with its first geometry input from `above` into every taker
void Splice(Graph& g, uint32_t node, uint32_t above, const std::vector<std::pair<uint32_t, std::string>>& takers)
{
    const NodeDef* d = DefFor(g, g.Find(node)->type);
    const int k = d ? d->FirstGeometryInput() : -1;
    if (k >= 0) g.Find(node)->In(d->inputs[(size_t)k].name)->link = {above, 0};
    for (const auto& [id, input] : takers) g.Find(id)->In(input)->link = {node, 0};
}
// takes `node` out of its chain: what read it reads what it read
void Unsplice(Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    const Node* a = n ? Above(g, *n) : nullptr;
    const uint32_t above = a ? a->id : 0;
    for (Node& x : g.nodes) {
        const NodeDef* d = DefFor(g, x.type);
        for (size_t k = 0; d && k < x.inputs.size() && k < d->inputs.size(); k++)
            if (d->inputs[k].type == Type::Geometry && x.inputs[k].link.from == node) x.inputs[k].link = {above, 0};
    }
    const NodeDef* d = DefFor(g, g.Find(node)->type);
    const int k = d ? d->FirstGeometryInput() : -1;
    if (k >= 0) g.Find(node)->In(d->inputs[(size_t)k].name)->link = {};
}
bool Refuse(std::string* why, const char* text)
{
    if (why) *why = text;
    return false;
}
// the units of chain `chain` (false: no such chain)
bool UnitsOf(const Graph& g, int chain, std::vector<RackUnit>* units, bool* mergeRack)
{
    const std::vector<RackChainV2> m = RackModel(g);
    if (chain < 0 || chain >= (int)m.size()) return false;
    *units = m[(size_t)chain].units, *mergeRack = m[(size_t)chain].merge;
    return true;
}

}  // namespace

int RackAddChainV2(Graph& g)
{
    const Node* out = g.OutputNode();
    if (!out) return -1;
    const uint32_t outId = out->id;
    const double x = out->x, y = out->y;
    std::vector<const Node*> trunk;
    const Node* base = OutputMerge(g, &trunk);
    uint32_t merge = base ? base->id : 0;
    if (!merge) {
        const Link old = out->In("geometry")->link;
        merge = AddNode(g, "merge", UniqueKey(g, "merge"), x - 220, y);
        g.Find(merge)->In("a")->link = old;
        g.Find(outId)->In("geometry")->link = {merge, 0};
    }
    std::string input;
    for (const char* c = kMergeInputs; *c; c++) {
        const std::string key(1, *c);
        if (!g.Find(merge)->In(key)->link.from) {
            input = key;
            break;
        }
    }
    if (input.empty()) return -1;
    const uint32_t id = AddNode(g, "grid", UniqueKey(g, "copy_grid"), x - 440, y + 200);
    g.Find(merge)->In(input)->link = {id, 0};
    const auto model = RackModel(g);
    for (int i = 0; i < (int)model.size(); ++i)
        if (!model[i].units.empty() && model[i].units.back().node == id && !model[i].merge) return i;
    return -1;
}

bool RackRemoveChainV2(Graph& g, int chain, std::string* why)
{
    const std::vector<RackChainV2> model = RackModel(g);
    if (chain < 0 || chain >= (int)model.size()) return Refuse(why, "no such copies");
    if (model[(size_t)chain].merge) return Refuse(why, "the Merge stays");
    if (!model[(size_t)chain].usedIn.empty()) return Refuse(why, "it is a row of another Layers: remove that row first");
    // the input that takes the chain, as RackModel finds it
    const Node* out = g.OutputNode();
    std::vector<const Node*> trunk;
    const Node* merge = OutputMerge(g, &trunk);
    uint32_t taker = 0, end = 0;
    std::string input;
    if (merge) {
        int k = 0;
        for (const char* c = kMergeInputs; *c && !end; c++)
            if (const InputSlot* in = merge->In(std::string(1, *c)); in && in->link.from && k++ == chain)
                taker = merge->id, input = std::string(1, *c), end = in->link.from;
    } else if (chain == 0 && out && out->In("geometry")) {
        taker = out->id, input = "geometry", end = out->In("geometry")->link.from;
    }
    if (!end) return Refuse(why, "no such copies");
    // everything upstream of the chain's end: what nothing else reads once it is unwired goes
    std::vector<uint32_t> upstream, todo = {end};
    while (!todo.empty()) {
        const uint32_t id = todo.back();
        todo.pop_back();
        const Node* n = g.Find(id);
        if (!n || std::find(upstream.begin(), upstream.end(), id) != upstream.end()) continue;
        upstream.push_back(id);
        for (const InputSlot& s : n->inputs) {
            if (s.link.from) todo.push_back(s.link.from);
            for (const Link& l : s.part)
                if (l.from) todo.push_back(l.from);
        }
    }
    g.Find(taker)->In(input)->link = {};
    for (bool changed = true; changed;) {
        changed = false;
        for (uint32_t id : upstream)
            if (const Node* n = g.Find(id); n && n->type != "output" && !Readers(g, *n)) RemoveNode(g, id), changed = true;
    }
    return true;
}

bool RackSetChainNameV2(Graph& g, int chain, const std::string& name)
{
    std::vector<RackUnit> units;
    bool merge = false;
    if (!UnitsOf(g, chain, &units, &merge) || merge || units.empty()) return false;
    Node* node = g.Find(units.back().node);
    if (!node) return false;
    node->label = name;
    return true;
}

std::vector<std::string> RackAddKindsV2(const Graph& g, int chain)
{
    std::vector<RackUnit> units;
    bool mergeRack = false;
    if (!UnitsOf(g, chain, &units, &mergeRack)) return {};
    std::vector<std::string> k;
    for (const NodeDef& d : AllDefs())
        if (d.group && d.category == "Generate") k.push_back(d.name);
    if (!mergeRack) k.push_back("merge");
    for (const char* s : {"orbit", "align_outward", "rotate", "scale", "move", "fade", "flatten"})
        if (FindDef(s)) k.push_back(s);
    k.push_back(mergeRack ? "set_layer" : "pick_layer");
    for (const UserGroup& u : g.groups) {
        Node probe;
        probe.type = u.name;
        const int depth = DepthChange(g, probe);
        if (depth != kNotGG && u.def.FirstGeometryInput() >= 0) k.push_back(u.name);
    }
    return k;
}

uint32_t RackAddUnit(Graph& g, int chain, int at, const std::string& kind, std::string* why)
{
    std::vector<RackUnit> units;
    bool mergeRack = false;
    if (!UnitsOf(g, chain, &units, &mergeRack)) return Refuse(why, "no such chain"), 0;
    const size_t first = mergeRack ? 0 : 1;
    if (at < (int)first || at > (int)units.size()) return Refuse(why, "nothing goes above the Layers"), 0;
    if (at == 1 && !units.empty() && units.front().kind == RackUnit::Layers) {
        Node probe;
        probe.type = kind;
        if (DepthChange(g, probe) < 1 || GeoInputCount(g, probe) != 1)
            return Refuse(why, "only a placement goes below the Layers"), 0;
    }
    if (kind == "pick_layer" && mergeRack) return Refuse(why, "a Pick Layer has no candidates in the Merge"), 0;
    if (kind == "set_layer" && !mergeRack) return Refuse(why, "Set Layer goes in the Merge"), 0;
    if (kind == "merge" && mergeRack) return Refuse(why, "a Merge unit goes in a chain"), 0;
    if (kind == "pick_layer" && LayersKey(g, units).empty()) return Refuse(why, "the Layers has one row: nothing to pick"), 0;
    std::string head = HeadOfChain(g, units);
    uint32_t above = 0;
    std::vector<std::pair<uint32_t, std::string>> takers;
    if (mergeRack) {
        // the Merge rack: from the Merge (made when there is none) down to the Output
        const Node* out = g.OutputNode();
        if (!out) return Refuse(why, "no Output"), 0;
        std::vector<const Node*> trunk;
        const Node* base = OutputMerge(g, &trunk);
        uint32_t merge = base ? base->id : 0;
        if (!merge) {
            assert(at == 0);  // Without an output Merge, its rack has no units.
            const uint32_t src = out->In("geometry")->link.from;
            merge = AddNode(g, "merge", UniqueKey(g, "merge"), out->x - kNodeColumnStep, out->y);
            g.Find(merge)->In("a")->link = {src, 0};
            g.Find(g.OutputNode()->id)->In("geometry")->link = {merge, 0};
            units.clear();
        }
        head = g.Find(merge)->key;
        above = at == 0 ? merge : units[(size_t)at - 1].node;
        if (at < (int)units.size()) {
            const Node* below = g.Find(units[(size_t)at].node);
            const NodeDef* d = DefFor(g, below->type);
            takers.push_back({below->id, d->inputs[(size_t)d->FirstGeometryInput()].name});
        } else {
            for (const Node& x : g.nodes) {
                const NodeDef* d = DefFor(g, x.type);
                for (size_t k = 0; d && k < x.inputs.size() && k < d->inputs.size(); k++)
                    if (d->inputs[k].type == Type::Geometry && x.inputs[k].link.from == above) takers.push_back({x.id, x.inputs[k].name});
            }
        }
    } else {
        above = OutOf(g, units[(size_t)at - 1]);
        takers = TakersBelow(g, units, (size_t)at, above);
        if (takers.empty()) return Refuse(why, "cannot put a unit there"), 0;
        if (kind == "merge" && (!above || Readers(g, *g.Find(above)) != (int)takers.size()))
            return Refuse(why, "the Merge lanes need an unshared previous step"), 0;
    }
    const Node* ref = g.Find(above ? above : units.empty() ? 0 : units[0].node);
    const double x = ref ? ref->x + kNodeColumnStep : 0, y = ref ? ref->y : 0;
    uint32_t id = 0;
    if (kind == "pick_layer") {
        id = AddNode(g, "pick", UniqueKey(g, head + "_pick"), x, y);
        g.Find(id)->from = LayersKey(g, units);
        Splice(g, id, above, takers);
        LayersSpec ls;
        LayersOf(g, *g.Find(id), &ls);
        PickLayerSpec ps;
        ps.n.assign(ls.rows.size(), 1);
        WritePickLayer(g, id, ps);
        return id;
    }
    if (kind == "set_layer") {
        const Node* next = takers.empty() ? nullptr : g.Find(takers.front().first);
        const Node& anchor = next ? *next : *g.OutputNode();
        const double setX = anchor.x - kNodeColumnStep;
        double setY = anchor.y;
        constexpr int kNodeVerticalGap = kNodeRowHeight;
        // Set Source has scalar fields and its geometry input shares the output row.
        const int rows = (int)FindDef("set_source")->inputs.size();
        const int clearance = NodeCardHeight(rows) + kNodeVerticalGap;
        // Keep the Set Source above all nodes whose cards extend into this column.
        for (const Node& n : g.nodes)
            if (std::fabs(n.x - setX) < kNodeWidth) setY = std::min(setY, n.y - clearance);
        id = AddNode(g, "set_source", UniqueKey(g, head + "_set_source"), setX, setY);
        Splice(g, id, above, takers);
        SetLayerSpec s;
        s.rows = {{1, 1}};
        WriteSetLayer(g, id, s);
        return id;
    }
    if (!DefFor(g, kind)) return Refuse(why, "unknown kind"), 0;
    if (kind == "merge") {
        // The lanes use the preceding step's column. Start below its card.
        const double laneY = y + NodeCardHeight((int)ref->inputs.size()) + kNodeRowHeight;
        id = AddNode(g, kind, UniqueKey(g, head + "_" + kind), x, laneY);
        AddPointsLane(g, id, 0, above);
        AddPointsLane(g, id, 1, above);
        for (const auto& [node, input] : takers) g.Find(node)->In(input)->link = {id, 0};
    } else {
        id = AddNode(g, kind, UniqueKey(g, head + "_" + kind), x, y);
        Splice(g, id, above, takers);
    }
    return id;
}

bool RackRemoveUnit(Graph& g, int chain, int unit, std::string* why)
{
    std::vector<RackUnit> units;
    bool mergeRack = false;
    if (!UnitsOf(g, chain, &units, &mergeRack) || unit < 0 || unit >= (int)units.size()) return Refuse(why, "no such unit");
    const RackUnit& u = units[(size_t)unit];
    if (u.kind == RackUnit::Layers) return Refuse(why, "the Layers stay");
    if (unit == 1 && units.front().kind == RackUnit::Layers &&
        (units.size() == 2 || units[2].kind != RackUnit::Placement))
        return Refuse(why, "the Layers need a placement directly below them");
    if (u.kind == RackUnit::Text) return Refuse(why, "a text unit is edited in the code");
    if (u.kind == RackUnit::Merge) {
        const Node* from = nullptr;
        for (const auto& lane : u.lanes)
            if (!lane.empty() && !from) from = Above(g, *g.Find(lane.front().node));
        for (Node& x : g.nodes)
            for (InputSlot& s : x.inputs)
                if (s.link.from == u.node) s.link = {from ? from->id : 0u, 0};
        RemoveUnitAndValues(g, u.node);
        for (const auto& lane : u.lanes) RemoveLaneUnits(g, lane);
        return true;
    }
    Unsplice(g, u.node);
    RemoveUnitAndValues(g, u.node);
    return true;
}

bool RackCanDrop(const Graph& g, int chain, int from, int to)
{
    std::vector<RackUnit> units;
    bool mergeRack = false;
    if (!UnitsOf(g, chain, &units, &mergeRack) || from < 0 || from >= (int)units.size()) return false;
    const RackUnit& u = units[(size_t)from];
    if (u.kind == RackUnit::Layers || u.kind == RackUnit::Text || u.kind == RackUnit::Merge) return false;
    const int first = mergeRack ? 0 : 1;
    if (to < first || to > (int)units.size() || to == from || to == from + 1) return false;
    if (units.front().kind == RackUnit::Layers) {
        if (to == 1 && u.kind != RackUnit::Placement) return false;
        if (from == 1 && units[2].kind != RackUnit::Placement) return false;
    }
    // not into a text unit's place: a text unit's step keeps its own input
    if (to < (int)units.size() && units[(size_t)to].kind == RackUnit::Text) return false;
    return true;
}

bool RackMoveUnit(Graph& g, int chain, int from, int to, std::string* why)
{
    if (!RackCanDrop(g, chain, from, to)) return Refuse(why, "it cannot go there");
    std::vector<RackUnit> units;
    bool mergeRack = false;
    UnitsOf(g, chain, &units, &mergeRack);
    const uint32_t node = units[(size_t)from].node;
    const uint32_t layers = !mergeRack && units.front().kind == RackUnit::Layers ? OutOf(g, units.front()) : 0;
    std::vector<const Node*> trunk;
    const Node* base = mergeRack ? OutputMerge(g, &trunk) : nullptr;
    const uint32_t start = base ? base->id : layers;

    // Remove it from the old order. Keep the destination in the same chain even if its
    // first placement, or the first unit after the output Merge, is the unit being moved.
    const Graph before = g;
    Unsplice(g, node);
    units.erase(units.begin() + from);
    const size_t at = (size_t)(to - (from < to ? 1 : 0));
    const uint32_t above = at == 0 || units[at - 1].kind == RackUnit::Layers ? start : units[at - 1].node;
    const auto takers = TakersBelow(g, units, at, above);
    if (takers.empty()) {
        g = before;
        return Refuse(why, "cannot put a unit there");
    }
    Splice(g, node, above, takers);
    return true;
}

bool RackSetLayers(Graph& g, int chain, const LayersSpec& spec, const std::vector<int>& origin, std::string* why)
{
    std::vector<RackUnit> units;
    bool mergeRack = false;
    if (!UnitsOf(g, chain, &units, &mergeRack) || units.empty() || units[0].kind != RackUnit::Layers) return Refuse(why, "no Layers");
    if (origin.size() != spec.rows.size()) return Refuse(why, "rows and origins differ");
    const uint32_t top = units[0].node;
    LayersSpec old;
    ReadLayers(g, top, &old);
    // Collect the picks fed by these Layers in the order shown in the rack, including its lanes.
    struct Pick {
        uint32_t id;
        PickLayerSpec spec;
        bool all = false;
    };
    const std::string oldKey = LayersKey(g, units);
    std::vector<Pick> picks;
    auto collect = [&](auto&& self, const std::vector<RackUnit>& steps) -> void {
        for (const RackUnit& u : steps) {
            if (u.name == "Pick Layer") {
                const Node* node = g.Find(u.node);
                Pick pick{u.node, {}};
                if (node && node->from == oldKey && ReadPickLayer(g, u.node, &pick.spec)) {
                    const InputSlot* selection = node->In("selection");
                    pick.all = selection && !selection->link.from && !HasAdapter(*selection) && AsFloat(selection->value) != 0;
                    picks.push_back(std::move(pick));
                }
            }
            for (const auto& lane : u.lanes) self(self, lane);
        }
    };
    if (!oldKey.empty()) collect(collect, units);
    if (!WriteLayers(g, top, spec)) return Refuse(why, "the rows cannot be written");
    const Node* candidates = g.Find(g.Find(top)->In("geometry")->link.from);
    const std::string key = candidates && candidates->type == "merge" ? candidates->key : "";
    if (key.empty()) {
        // This Layer is implicit here. There is no candidate merge for a Pick Layer to read.
        for (const Pick& p : picks) {
            const uint32_t value = g.Find(p.id)->In("value")->link.from;
            if (!SelectionShared(g, p.id)) WriteSelection(g, p.id, {});
            Unsplice(g, p.id);
            RemoveNode(g, p.id);
            if (value && !Uses(g, value)) RemoveNode(g, value);
        }
        return true;
    }
    bool firstAll = true;
    for (const Pick& p : picks) {
        PickLayerSpec n = p.spec;
        n.n.clear(), n.keys.clear();
        int nextKey = 0;
        for (size_t i = 0; i < p.spec.n.size(); i++) nextKey = std::max(nextKey, (p.spec.keys.empty() ? (int)i * 16 : p.spec.keys[i]) / 16 + 1);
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
        for (size_t i = 0; i < n.keys.size(); i++) def &= n.keys[i] == (int)i * 16;
        if (def || !n.random) n.keys.clear();
        g.Find(p.id)->from = key;
        WritePickLayer(g, p.id, n);
    }
    if (picks.empty() && old.rows.size() <= 1 && spec.rows.size() >= 2 && !key.empty()) AddPickLayer(g, top, key);
    return true;
}

bool RackAddLane(Graph& g, int chain, int unit, std::string* why)
{
    std::vector<RackUnit> units;
    bool mergeRack = false;
    if (!UnitsOf(g, chain, &units, &mergeRack) || unit < 0 || unit >= (int)units.size() || units[(size_t)unit].kind != RackUnit::Merge)
        return Refuse(why, "not a Merge unit");
    return RackAddLane(g, units[(size_t)unit].node, why);
}

bool RackAddLane(Graph& g, uint32_t node, std::string* why)
{
    Node* m = g.Find(node);
    const Node* from = nullptr;
    std::vector<std::vector<RackUnit>> lanes;
    if (!m || m->type != "merge" || !Lanes(g, *m, &lanes, &from)) return Refuse(why, "not a Merge unit");
    std::string input;
    for (const char* c = kMergeInputs; *c && input.empty(); c++) {
        const InputSlot* s = m->In(std::string(1, *c));
        if (s && !s->link.from) input = std::string(1, *c);
    }
    if (input.empty() || !from) return Refuse(why, "no more lanes");
    // the next input after the last wired one
    int last = -1;
    for (int i = 0; kMergeInputs[i]; i++)
        if (const InputSlot* s = m->In(std::string(1, kMergeInputs[i])); s && s->link.from) last = i;
    if (!kMergeInputs[last + 1]) return Refuse(why, "no more lanes");
    AddPointsLane(g, node, last + 1, from->id);
    return true;
}

bool RackRemoveLane(Graph& g, int chain, int unit, int lane, std::string* why)
{
    std::vector<RackUnit> units;
    bool mergeRack = false;
    if (!UnitsOf(g, chain, &units, &mergeRack) || unit < 0 || unit >= (int)units.size() || units[(size_t)unit].kind != RackUnit::Merge)
        return Refuse(why, "not a Merge unit");
    return RackRemoveLane(g, units[(size_t)unit].node, lane, why);
}

bool RackRemoveLane(Graph& g, uint32_t node, int lane, std::string* why)
{
    Node* m = g.Find(node);
    const Node* from = nullptr;
    std::vector<std::vector<RackUnit>> lanes;
    if (!m || m->type != "merge" || !Lanes(g, *m, &lanes, &from)) return Refuse(why, "not a Merge unit");
    if (lane < 0 || lane >= (int)lanes.size()) return Refuse(why, "no such lane");
    if (lanes.size() <= 2) return Refuse(why, "a Merge keeps two lanes");
    const uint32_t end = lanes[(size_t)lane].back().node;
    for (InputSlot& s : m->inputs)
        if (s.link.from == end) s.link = {};
    RemoveLaneUnits(g, lanes[(size_t)lane]);
    return true;
}

bool MakeLocalCopy(Graph& g, uint32_t groupNode, std::string* newName)
{
    Node* n = g.Find(groupNode);
    const UserGroup* u = n ? FindUserGroup(g, n->type) : nullptr;
    if (!u) return false;
    std::string name = u->name + "_copy";
    for (int i = 2; FindUserGroup(g, name); i++) name = u->name + "_copy" + std::to_string(i);
    UserGroup c = *u;
    c.name = name;
    c.def.name = name;
    size_t at = 0;
    for (size_t i = 0; i < g.groups.size(); i++)
        if (g.groups[i].name == u->name) at = i + 1;
    g.groups.insert(g.groups.begin() + (long)at, c);
    g.Find(groupNode)->type = name;
    if (newName) *newName = name;
    return true;
}

}  // namespace dx5

namespace dx5 {
std::string RackStepCode(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    if (!n) return "";
    const std::string code = GraphToCode(g);
    std::vector<std::string> lines;
    for (size_t at = 0; at < code.size();) {
        const size_t end = std::min(code.find('\n', at), code.size());
        lines.push_back(code.substr(at, end - at));
        at = end + 1;
    }
    // its own statement, else the chain statement it is a stage of (written kind#key, or the chain's rule name)
    for (const std::string& l : lines)
        if (l.rfind(n->key + " = ", 0) == 0) return l;
    for (const std::string& l : lines)
        if (l.rfind("//", 0) != 0 && l.find("#" + n->key + "(") != std::string::npos) return l;
    const std::string head = ChainHeadOf(*n);
    for (const std::string& l : lines)
        if (head != n->key && l.rfind(head + " = ", 0) == 0 && l.find(n->type + "(") != std::string::npos) return l;
    return n->key;
}
}  // namespace dx5
