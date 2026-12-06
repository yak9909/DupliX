// DupliX 2: the rack made from the code's chains (design 08): the Layers unit.
#include "dxg5/rack2.h"

#include <algorithm>
#include <cctype>
#include <cmath>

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

// one item of an Index row: index == k, or index >= lo && index <= hi
bool IndexItem(const Graph& g, const Node* n, std::string* item)
{
    int k = 0, lo = 0, hi = 0;
    if (Op(n, "compare", "eq") && IsIndex(From(g, n->In("a"))) && ConstInt(*n, "b", &k)) {
        *item = std::to_string(k);
        return true;
    }
    if (!Op(n, "boolmath", "and")) return false;
    const Node* a = From(g, n->In("a"));
    const Node* b = From(g, n->In("b"));
    if (!Op(a, "compare", "ge") || !Op(b, "compare", "le") || !IsIndex(From(g, a->In("a"))) || !IsIndex(From(g, b->In("a"))) ||
        !ConstInt(*a, "b", &lo) || !ConstInt(*b, "b", &hi))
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
    if (Op(n, "compare", "eq")) {  // Every: index % every == start
        const Node* m = From(g, n->In("a"));
        if (Op(m, "math", "mod") && IsIndex(From(g, m->In("a"))) && ConstInt(*m, "b", &x.every) && ConstInt(*n, "b", &x.start)) {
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
        size_t j = i;
        if (j < t.size() && (t[j] == '-' || t[j] == '+')) j++;
        const size_t d = j;
        while (j < t.size() && t[j] >= '0' && t[j] <= '9') j++;
        if (j == d || j - d > 9) return false;
        *v = std::stoi(t.substr(i, j - i));
        i = j;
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
                    it = Compare("eq", Add("index"), 0, Value::I(lo));
                } else {
                    const uint32_t ge = Compare("ge", Add("index"), 0, Value::I(lo));
                    it = Bool("and", ge, Compare("le", Add("index"), 0, Value::I(hi)));
                }
                acc = acc ? Bool("or", acc, it) : it;
            }
            return acc;
        }
        case SelKind::Every: {
            const uint32_t m = Add("math", "mod");
            Wire(Add("index"), 0, m, "a");
            Set(m, "b", Value::I(r.every));
            return Compare("eq", m, 0, Value::I(r.start));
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
        if (r.kind == SelKind::Every && r.every < 1) return false;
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
        case SelKind::Every: t += "Every " + std::to_string(r.every) + " of " + noun + (r.start ? ", from " + std::to_string(r.start) : ""); break;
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
