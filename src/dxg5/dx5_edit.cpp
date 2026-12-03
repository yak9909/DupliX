// DupliX 2 (design v5, 8.3): the editor's operations, the presets and the test scripts.
#include "dxg5/edit.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <set>

#include "dxg5/lang.h"
#include "dxg5/viewparts.h"

namespace dx5 {

namespace {

bool Num(const std::string& s, double* v)
{
    auto r = std::from_chars(s.data(), s.data() + s.size(), *v);
    return r.ec == std::errc() && r.ptr == s.data() + s.size() && std::isfinite(*v);
}

bool IsReaderName(const std::string& t)
{
    static const char* r[] = {"position", "rotation", "scale", "opacity", "source", "visible", "weight", "q", "s",
                              "index",    "id",       "count", "time",    "seed", "conv", "world_position", "world_rotation", "world_scale"};
    for (const char* x : r)
        if (t == x) return true;
    return false;
}

bool MacroName(const std::string& s, bool* isInt, int* k)
{
    if (s.size() < 2 || (s[0] != 'm' && s[0] != 'i') || s[1] == '0') return false;
    int v = 0;
    for (size_t j = 1; j < s.size(); j++) {
        if (s[j] < '0' || s[j] > '9' || v > 100) return false;
        v = v * 10 + (s[j] - '0');
    }
    if (v < 1 || v > 32) return false;
    *isInt = s[0] == 'i', *k = v - 1;
    return true;
}

const InputDef* DefOf(const Graph& g, uint32_t id, const std::string& input)
{
    const Node* n = g.Find(id);
    const NodeDef* d = n ? DefFor(g, n->type) : nullptr;
    const int k = d ? d->Input(input) : -1;
    return k >= 0 ? &d->inputs[k] : nullptr;
}

std::string Label(const std::string& input)
{
    static const std::map<std::string, std::string> l = {
        {"cx", "Count X"},           {"cy", "Count Y"},           {"cz", "Count Z"},           {"sx", "Spacing X"},
        {"sy", "Spacing Y"},         {"sz", "Spacing Z"},         {"rotation_x", "Rotation X"}, {"rotation_y", "Rotation Y"},
        {"rotation_z", "Rotation Z"}, {"copy_scale", "Copy Scale"}, {"start_angle", "Start Angle"}};
    auto it = l.find(input);
    if (it != l.end()) return it->second;
    std::string s;
    bool up = true;
    for (char c : input) {
        if (c == '_') {
            s += ' ', up = true;
            continue;
        }
        s += up && c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
        up = false;
    }
    return s;
}

uint32_t MacroNode(Graph& g, bool isInt, int k, double nearX, double nearY)
{
    const std::string key = std::string(isInt ? "i" : "m") + std::to_string(k + 1);
    if (const Node* n = g.FindKey(key))
        if (n->type == (isInt ? "int_macro" : "macro")) return n->id;
    const uint32_t id = AddNode(g, isInt ? "int_macro" : "macro", key, nearX - 160, nearY);
    g.Find(id)->setting = k + 1;
    return id;
}

std::set<std::string> NamesIn(const std::string& text)
{
    std::set<std::string> s;
    std::vector<FormulaLine> lines;
    Diag d;
    if (!ParseFormula(text, &lines, &d)) return s;
    std::set<std::string> local;
    std::function<void(const Expr&)> walk = [&](const Expr& x) {
        if (x.kind == Expr::Name && !local.count(x.text)) s.insert(x.text);
        for (const auto& a : x.args) walk(*a);
        for (const auto& a : x.named) walk(*a.second);
    };
    for (const FormulaLine& l : lines) {
        walk(*l.expr);
        local.insert(l.name);
    }
    return s;
}

// A pure function of its inputs varies per element when a used input does.
bool PropagatesField(const Node& n, const std::string& input, const std::set<std::string>& formulaNames)
{
    const std::string& t = n.type;
    if (t == "expr") return formulaNames.count(input) != 0;
    return IsMathFamily(t) || t == "affine" || t == "decompose" || t == "combine_xyz" || t == "separate_xyz";
}

bool Feeds(const Graph& g, uint32_t source, int output, uint32_t target, const std::string& input)
{
    // Walk upstream from the proposed source output to see which inputs it depends on.
    using Output = std::pair<uint32_t, int>;
    std::vector<Output> todo = {{source, output}};
    std::set<Output> seen;
    while (!todo.empty()) {
        const auto [id, socket] = todo.back();
        todo.pop_back();
        if (!seen.emplace(id, socket).second) continue;
        const Node* node = g.Find(id);
        if (!node) continue;
        // Inner exposes the incoming geometry before the body runs.
        const bool inner = node->type == "each" && socket == 1;
        if (id == target && (!inner || input == "geometry")) return true;
        for (const InputSlot& s : node->inputs) {
            if (inner && s.name != "geometry") continue;
            if (s.link.from) todo.emplace_back(s.link.from, s.link.output);
            for (const Link& part : s.part)
                if (part.from) todo.emplace_back(part.from, part.output);
        }
        if (node->type == "each" && !inner)
            for (const Node& z : g.nodes)
                if (z.zone == id) todo.emplace_back(z.id, 0);
    }
    return false;
}

std::string V1Input(const Node& n, const std::string& key)
{
    static const std::map<std::string, std::string> m = {
        {"countX", "cx"},       {"countY", "cy"},          {"countZ", "cz"},          {"spacingX", "sx"},
        {"spacingY", "sy"},     {"spacingZ", "sz"},        {"startAngle", "start_angle"}, {"rotX", "rotation_x"},
        {"rotY", "rotation_y"}, {"rotZ", "rotation_z"},    {"copyScale", "copy_scale"}};
    if (n.type == "layer" && key == "first") return "layer";  // a version 1 Source's first layer (add Source: a Layer)
    auto it = m.find(key);
    return it == m.end() ? key : it->second;
}

bool IsFieldValue(const Graph& g, const Node& n, int output)
{
    const std::string& t = n.type;
    if (t == "count") return n.setting != 0;  // count(within: parent) etc. differ per element (design v5 20.4.4)
    if (t == "time" || t == "seed" || t == "macro" || t == "int_macro" || t == "bounds" || t == "reduce" || t == "layer_set")
        return false;
    if (IsReaderName(t) || t == "attr" || t == "random" || t == "at" || t == "accumulate" || t == "rank") return true;
    if (t == "capture") return output == 1;
    if (t == "param") return true;
    const auto names = t == "expr" ? NamesIn(n.text) : std::set<std::string>{};
    for (int k = 0; k < (int)n.inputs.size(); k++) {
        const InputSlot& s = n.inputs[k];
        if (!PropagatesField(n, s.name, names)) continue;
        if (s.link.from && LinkActive(g, n, k) && IsField(g, s.link.from, s.link.output)) return true;
        for (const Link& part : s.part)
            if (part.from && IsField(g, part.from, part.output)) return true;
    }
    for (const std::string& name : names) {
        bool isInt = false;
        int k = 0;
        if (n.In(name) || name == "true" || name == "false" || name == "count" ||
            name == "time" || name == "seed" || MacroName(name, &isInt, &k)) continue;
        return true;  // an attribute, index, id, parent.*
    }
    return false;
}

}  // namespace

bool IsField(const Graph& g, uint32_t node, int output)
{
    const Node* n = g.Find(node);
    return n && IsFieldValue(g, *n, output);
}

uint32_t AddNodeAt(Graph& g, const std::string& type, double x, double y)
{
    if (!DefFor(g, type)) return 0;
    if (type == "output" && g.OutputNode()) return 0;
    if (type == "macro" || type == "int_macro") {
        // a new Macro node takes a free macro and names it, so the macros panel lists it (the user, 11/30: an added
        // Macro had no number and no name, and was nowhere in the list)
        const bool isInt = type == "int_macro";
        const int k = FreeMacro(g, isInt);
        if (k < 0) return 0;
        MacroSetting& m = isInt ? g.intMacros[k] : g.macros[k];
        m.name = std::string(isInt ? "Int Macro " : "Macro ") + std::to_string(k + 1);
        const uint32_t id = MacroNode(g, isInt, k, x + 160, y);
        Node* n = g.Find(id);
        n->x = x, n->y = y;
        return id;
    }
    const uint32_t id = AddNode(g, type, "", x, y);
    if (type == "random") g.Find(id)->salt = (HashStr(g.Find(id)->key) ^ (uint64_t)g.revision * 0x9E3779B97F4A7C15ull) & 0xffffffull;
    return id;
}

namespace {

bool CanCopyNode(const Node& n)
{
    return n.type != "output" && n.type != "param" && n.type != "param_geo" && n.type != "group_output";
}

}  // namespace

std::string CopyNodes(const Graph& g, const std::vector<uint32_t>& ids)
{
    Graph clip;
    std::set<uint32_t> picked(ids.begin(), ids.end());
    std::set<uint32_t> frames;
    std::vector<uint32_t> pending = ids;
    for (size_t i = 0; i < pending.size(); ++i) {
        const Frame* frame = g.FindFrame(pending[i]);
        if (!frame || !frames.insert(frame->id).second) continue;
        for (const std::string& key : frame->nodes)
            if (const Node* n = g.FindKey(key)) picked.insert(n->id);
        for (const Frame& child : g.frames)
            if (child.parent == frame->id) pending.push_back(child.id);
    }
    std::set<uint32_t> copied;
    std::set<std::string> types;
    for (const Node& n : g.nodes) {
        if (!picked.count(n.id) || !CanCopyNode(n)) continue;
        clip.nodes.push_back(n);
        copied.insert(n.id);
        types.insert(n.type);
    }
    if (clip.nodes.empty()) return {};
    for (const Frame& frame : g.frames)
        if (frames.count(frame.id)) clip.frames.push_back(frame);
    clip.reroutes = g.reroutes;

    // The parser uses the socket definitions to restore even the unwired inputs of a user's group.
    for (const UserGroup& group : g.groups)
        if (types.count(group.name)) clip.groups.push_back({group.name, nullptr, group.def});

    auto cut = [&](Link& link) {
        if (!copied.count(link.from)) link = {};
    };
    for (Node& n : clip.nodes) {
        if (!copied.count(n.zone)) n.zone = 0;
        for (InputSlot& in : n.inputs) {
            cut(in.link);
            for (Link& part : in.part) cut(part);
            // The saved format needs a value to retain an unwired dynamic socket.
            if (n.type == "expr" && !in.link.from && in.value.type == Type::Any) in.value = Value::F(0);
        }
    }
    clip.nextId = g.nextId;
    // Keep the reroute chains used by internal wires after cutting links at the selection boundary.
    TidyViewParts(clip);
    return Serialize(clip);
}

std::vector<uint32_t> PasteNodes(Graph& g, const std::string& text, double cx, double cy, std::string* why)
{
    if (why) why->clear();
    Graph clip;
    if (text.empty() || !Parse(text, &clip, why)) return {};
    clip.nodes.erase(std::remove_if(clip.nodes.begin(), clip.nodes.end(), [](const Node& n) { return !CanCopyNode(n); }),
                     clip.nodes.end());
    if (clip.nodes.empty()) return {};
    TidyViewParts(clip);

    double minX = clip.nodes.front().x, maxX = minX;
    double minY = clip.nodes.front().y, maxY = minY;
    for (const Node& n : clip.nodes) {
        if (FindUserGroup(clip, n.type) && !FindUserGroup(g, n.type)) {
            if (why) *why = "group " + n.type + " is unavailable here";
            return {};
        }
        minX = std::min(minX, n.x), maxX = std::max(maxX, n.x);
        minY = std::min(minY, n.y), maxY = std::max(maxY, n.y);
    }
    const double midX = minX / 2 + maxX / 2, midY = minY / 2 + maxY / 2;
    auto translate = [&](double& x, double& y) {
        x = cx + (x - midX);
        y = cy + (y - midY);
        if (!std::isfinite(x) || !std::isfinite(y)) {
            if (why) *why = "invalid paste position";
            return false;
        }
        return true;
    };
    for (Node& n : clip.nodes)
        if (!translate(n.x, n.y)) return {};
    for (Reroute& r : clip.reroutes)
        if (!translate(r.x, r.y)) return {};

    std::vector<uint32_t> ids;
    std::map<uint32_t, uint32_t> newIds;
    std::map<std::string, std::string> newKeys;
    const size_t first = g.nodes.size();
    for (Node& n : clip.nodes) {
        const uint32_t id = g.nextId++;
        const std::string key = UniqueKey(g, n.type);
        newIds.emplace(n.id, id);
        newKeys.emplace(n.key, key);
        ids.push_back(id);
        n.id = id;
        n.key = key;
        n.legacyId = 0;
        g.nodes.push_back(std::move(n));
    }
    auto allocViewId = [&](uint32_t oldId) {
        const uint32_t id = NewViewId(g);
        newIds.emplace(oldId, id);
        ids.push_back(id);
    };
    for (const Frame& frame : clip.frames) allocViewId(frame.id);
    for (const Reroute& r : clip.reroutes) allocViewId(r.id);
    auto remap = [&](uint32_t id) {
        const auto it = newIds.find(id);
        return it == newIds.end() ? 0u : it->second;
    };
    auto remapLink = [&](Link& link) {
        const uint32_t from = remap(link.from);
        link = from ? Link{from, link.output, remap(link.via)} : Link{};
    };
    auto remapLevel = [&](std::string level) {
        const std::string key = level.substr(0, level.find('/'));
        const auto it = newKeys.find(key);
        if (it != newKeys.end() && level != "leaves") level.replace(0, key.size(), it->second);
        return level;
    };
    for (size_t i = first; i < g.nodes.size(); i++) {
        Node& n = g.nodes[i];
        n.zone = remap(n.zone);
        if (!n.level.empty()) {
            const size_t range = n.level.find("..");
            if (range == std::string::npos) n.level = remapLevel(n.level);
            else n.level = remapLevel(n.level.substr(0, range)) + ".." + remapLevel(n.level.substr(range + 2));
        }
        for (InputSlot& in : n.inputs) {
            remapLink(in.link);
            for (Link& part : in.part) remapLink(part);
        }
    }
    for (Frame& frame : clip.frames) {
        frame.id = remap(frame.id);
        frame.parent = remap(frame.parent);
        for (std::string& key : frame.nodes) key = newKeys.at(key);
        for (uint32_t& id : frame.reroutes) id = remap(id);
        g.frames.push_back(std::move(frame));
    }
    for (Reroute& r : clip.reroutes) {
        r.id = remap(r.id);
        r.fromNode = remap(r.fromNode);
        r.fromReroute = remap(r.fromReroute);
        g.reroutes.push_back(r);
    }
    return ids;
}

std::string MergeAddInput(Graph& g, uint32_t merge)
{
    const Node* n = g.Find(merge);
    if (!n || n->type != "merge") return "";
    int last = -1;
    for (int i = 0; i < (int)n->inputs.size(); i++)
        if (n->inputs[i].link.from) last = i;
    const int k = std::max(last + 1, last < 1 ? last + 1 : 2);
    return k < (int)n->inputs.size() ? n->inputs[k].name : "";
}

bool MergeRemoveInput(Graph& g, uint32_t merge, const std::string& input)
{
    Node* n = g.Find(merge);
    if (!n || n->type != "merge") return false;
    InputSlot* s = n->In(input);
    if (!s || !s->link.from) return false;
    s->link = {};
    return true;
}

std::string ChooseAddInput(Graph& g, uint32_t choose)
{
    const Node* n = g.Find(choose);
    if (!n || n->type != "choose") return "";
    int last = -1;
    for (int i = 0; i < 16 && i < (int)n->inputs.size(); i++)
        if (n->inputs[i].link.from) last = i;
    return last + 1 < 16 ? "in" + std::to_string(last + 1) : "";
}

bool ChooseRemoveInput(Graph& g, uint32_t choose, const std::string& input)
{
    Node* n = g.Find(choose);
    const bool option = input.size() > 2 && input.rfind("in", 0) == 0 &&
                        std::all_of(input.begin() + 2, input.end(), [](char c) { return c >= '0' && c <= '9'; });
    if (!n || n->type != "choose" || !option) return false;
    InputSlot* s = n->In(input);
    if (!s || !s->link.from) return false;
    s->link = {};  // the others keep their inputs: their keys (Weighted Random) stay
    return true;
}

uint32_t PlaceMacroNode(Graph& g, bool isInt, int k, double x, double y)
{
    if (k < 0 || k >= (isInt ? kNumIntMacros : kNumMacros)) return 0;
    const std::string base = std::string(isInt ? "i" : "m") + std::to_string(k + 1);
    std::string key = base;
    for (int n = 2; g.FindKey(key); n++) key = base + "_" + std::to_string(n);
    const uint32_t id = AddNode(g, isInt ? "int_macro" : "macro", key, x, y);
    g.Find(id)->setting = k + 1;
    return id;
}

bool RemoveNode(Graph& g, uint32_t id, bool tidyViewParts)
{
    if (!g.Find(id)) return false;
    std::set<uint32_t> gone = {id};
    for (const Node& n : g.nodes)
        if (n.zone == id) gone.insert(n.id);
    g.nodes.erase(std::remove_if(g.nodes.begin(), g.nodes.end(), [&](const Node& n) { return gone.count(n.id) > 0; }), g.nodes.end());
    for (Node& n : g.nodes)
        for (InputSlot& s : n.inputs) {
            if (gone.count(s.link.from)) s.link = {};
            for (Link& part : s.part)
                if (gone.count(part.from)) part = {};
        }
    if (tidyViewParts) TidyViewParts(g);
    return true;
}

bool MoveNode(Graph& g, uint32_t id, double x, double y)
{
    Node* n = g.Find(id);
    if (!n) return false;
    n->x = x, n->y = y;
    return true;
}

namespace {
// A vector input's component named by `input` ("count.x", or a name before 12/01 such as "cx": Rack design 6.6).
struct PartRef {
    InputSlot* slot = nullptr;
    int axis = -1;
    const InputDef* def = nullptr;
};
bool ResolvePart(Graph& g, uint32_t id, const std::string& input, PartRef* r)
{
    Node* n = g.Find(id);
    if (!n) return false;
    std::string base;
    int axis = -1;
    const std::string now = OldPartName(n->type, input);
    if (!PartName(now.empty() ? input : now, &base, &axis)) return false;
    InputSlot* s = n->In(base);
    const InputDef* d = DefOf(g, id, base);
    if (!s || !d || axis >= d->dims) return false;
    const Type type = n->type == "vmath" ? MathInputType(g, *n, (int)(s - n->inputs.data())) : d->type;
    if (type != Type::Vector) return false;
    *r = {s, axis, d};
    return true;
}

Link* InputLink(Graph& g, Node& node, const std::string& input, PartRef& resolved)
{
    if (ResolvePart(g, node.id, input, &resolved)) return &resolved.slot->part[resolved.axis];
    resolved.slot = node.In(input);
    return resolved.slot ? &resolved.slot->link : nullptr;
}

bool RequiresSingleValue(const InputDef* d)
{
    return d && (d->structural || !d->field);
}

// Follow the outputs that would become fields, including consumers wired to vector rows.
std::string DownstreamFieldRefusal(const Graph& g, const Node& through, const std::vector<int>* outputMap = nullptr)
{
    std::vector<uint32_t> pending = {through.id};
    std::set<uint32_t> seen = {through.id};
    while (!pending.empty()) {
        const uint32_t from = pending.back();
        pending.pop_back();
        const auto feeds = [&](const Link& link) {
            if (link.from != from) return false;
            // Formula edits may remove a source output. Its wire won't carry a field.
            return !outputMap || from != through.id ||
                   (link.output >= 0 && link.output < (int)outputMap->size() && (*outputMap)[link.output] >= 0);
        };
        for (const Node& n : g.nodes) {
            for (int k = 0; k < (int)n.inputs.size(); k++) {
                const InputSlot& s = n.inputs[k];
                const bool whole = feeds(s.link) && LinkActive(g, n, k);
                const auto part = std::find_if(std::begin(s.part), std::end(s.part), feeds);
                if (!whole && part == std::end(s.part)) continue;
                if (RequiresSingleValue(DefOf(g, n.id, s.name))) {
                    const std::string suffix = whole ? "" : std::string(".") + "xyz"[part - std::begin(s.part)];
                    return n.key + "." + s.name + suffix + " cannot vary per element (through " + through.key + ")";
                }
                const auto names = n.type == "expr" ? NamesIn(n.text) : std::set<std::string>{};
                if (PropagatesField(n, s.name, names) && seen.insert(n.id).second) pending.push_back(n.id);
            }
        }
    }
    return "";
}

std::string FieldConnectionRefusal(const Graph& g, uint32_t from, int output, const Node& to,
                                   const PartRef& target, const InputDef* def, const std::string& input)
{
    if (!IsField(g, from, output)) return "";
    if (RequiresSingleValue(def)) return input + " cannot vary per element";
    // Connect has checked the type. A hidden Math operand still won't be read.
    if (target.axis < 0 && !InputVisible(g, to, (int)(target.slot - to.inputs.data()))) return "";
    const auto names = to.type == "expr" ? NamesIn(to.text) : std::set<std::string>{};
    return PropagatesField(to, target.slot->name, names) ? DownstreamFieldRefusal(g, to) : "";
}

void SetComponent(InputSlot* s, int axis, double v)
{
    Value vec;
    if (!Convert(s->value, Type::Vector, &vec)) vec = Value::V({});
    (axis == 0 ? vec.v.x : axis == 1 ? vec.v.y : vec.v.z) = v;
    s->value = vec;
}
}  // namespace

Link* InputLink(Graph& g, uint32_t to, const std::string& input)
{
    Node* node = g.Find(to);
    PartRef resolved;
    return node ? InputLink(g, *node, input, resolved) : nullptr;
}

bool Connect(Graph& g, uint32_t from, int output, uint32_t to, const std::string& input, std::string* why)
{
    auto no = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    const Node* a = g.Find(from);
    Node* b = g.Find(to);
    if (!a || !b || from == to) return no("no such node");
    PartRef target;
    Link* link = InputLink(g, *b, input, target);
    if (!link) return no(b->key + " has no input " + input);
    if (target.axis >= 0) {
        // a wire into one component: the adapter (Rack design 6.6)
        if (output < 0 || output >= (int)OutputsOf(g, *a).size()) return no(a->key + " has no output " + std::to_string(output));
        const Type ot = OutputType(g, *a, output);
        if (!(ot == Type::Float || ot == Type::Int || ot == Type::Bool || ot == Type::Any))
            return no(std::string("type mismatch: ") + input + " wants a number, got " + TypeName(ot));
        if (Feeds(g, from, output, to, input)) return no("that would make a loop");
        const std::string refusal = FieldConnectionRefusal(g, from, output, *b, target, target.def, input);
        if (!refusal.empty()) return no(refusal);
        *link = {from, output, 0};
        target.slot->link = {};
        TidyViewParts(g);
        return true;
    }
    const std::vector<OutputDef> outs = OutputsOf(g, *a);
    const InputDef* in = DefOf(g, to, input);
    if (output < 0 || output >= (int)outs.size()) return no(a->key + " has no output " + std::to_string(output));
    const Type ot = OutputType(g, *a, output);
    const Type it = in ? in->type : Type::Any;
    if ((ot == Type::Geometry) != (it == Type::Geometry)) return no(std::string("type mismatch: ") + input + " wants " + TypeName(it));
    if (ot != Type::Geometry && it != Type::Any && ot != Type::Any && ot != it) {
        Value probe;
        const bool scalar = ot == Type::Float || ot == Type::Int || ot == Type::Bool;
        const bool ok = (it == Type::Float || it == Type::Int) ? scalar : it == Type::Vector ? (ot == Type::Float || ot == Type::Int) : false;
        if (!ok) return no(std::string("type mismatch: ") + input + " wants " + TypeName(it) + ", got " + TypeName(ot));
    }
    // a math node's input takes what its operator takes (design v5 6.2: rot_apply's a is a Rotation)
    if (ot != Type::Geometry) {
        const std::string r = LinkRefusal(g, to, input, ot);
        if (!r.empty()) return no(r);
    }
    if (Feeds(g, from, output, to, input)) return no("that would make a loop");
    if (ot != Type::Geometry) {
        const std::string refusal = FieldConnectionRefusal(g, from, output, *b, target, in, input);
        if (!refusal.empty()) return no(refusal);
    }
    *link = {from, output, 0};
    for (Link& p : target.slot->part) p = {};  // a whole vector takes off the components' wires
    TidyViewParts(g);
    return true;
}

bool SupportsVectorRows(const Graph& g, const Node& n, int k)
{
    if (k < 0 || k >= (int)n.inputs.size() || n.type == "expr") return false;
    if (n.type == "vmath") return MathInputType(g, n, k) == Type::Vector;
    if (IsMathFamily(n.type)) return false;
    const NodeDef* d = DefFor(g, n.type);
    const int in = d ? d->Input(n.inputs[k].name) : -1;
    return in >= 0 && d->inputs[in].type == Type::Vector;
}

namespace {

bool ScalarType(Type t) { return t == Type::Float || t == Type::Int || t == Type::Bool; }

bool ScalarOutput(const Graph& g, const Node& n, int output, std::map<uint32_t, bool>& checked)
{
    const Type type = OutputType(g, n, output);
    if (type != Type::Any || n.type != "math") return ScalarType(type);

    // Math's operators are polymorphic. Scalar operands give a scalar result.
    const MathOpDef* m = MathOpOf(n);
    if (!m || m->arity > (int)n.inputs.size()) return false;
    const auto [result, firstVisit] = checked.emplace(n.id, false);
    if (!firstVisit) return result->second;
    for (int k = 0; k < m->arity; k++) {
        const InputSlot& s = n.inputs[k];
        if (HasAdapter(s)) return false;
        if (!s.link.from) {
            if (!ScalarType(s.value.type)) return false;
        } else {
            const Node* from = g.Find(s.link.from);
            if (!from || !ScalarOutput(g, *from, s.link.output, checked)) return false;
        }
    }
    return result->second = true;
}

}  // namespace

bool IsScalarOutput(const Graph& g, uint32_t node, int output)
{
    const Node* n = g.Find(node);
    if (!n || output < 0 || output >= (int)OutputsOf(g, *n).size()) return false;
    std::map<uint32_t, bool> checked;
    return ScalarOutput(g, *n, output, checked);
}

bool ShowsRows(const Graph& g, const Node& n, int k)
{
    return SupportsVectorRows(g, n, k) && !n.inputs[k].link.from;
}

bool ConnectSpread(Graph& g, uint32_t from, int output, uint32_t to, const std::string& input, std::string* why)
{
    Node* b = g.Find(to);
    InputSlot* slot = b ? b->In(input) : nullptr;
    const InputDef* d = slot ? DefOf(g, to, input) : nullptr;
    if (d && d->dims == 3 && !PartName(input, nullptr, nullptr) &&
        SupportsVectorRows(g, *b, (int)(slot - b->inputs.data())) && IsScalarOutput(g, from, output)) {
        // The same type, field and cycle checks apply to each part.
        if (!Connect(g, from, output, to, input + ".x", why)) return false;
        slot->part[1] = slot->part[2] = Link{from, output, 0};
        TidyViewParts(g);
        return true;
    }
    return Connect(g, from, output, to, input, why);
}

bool SetMathOp(Graph& g, uint32_t id, const std::string& op, std::string* why)
{
    Node* n = g.Find(id);
    if (!n || !IsMathFamily(n->type)) {
        if (why) *why = "not a math node";
        return false;
    }
    const MathOpDef* next = FindMathOp(n->type, op);
    if (!next) {
        if (why) *why = n->type + " has no operation " + op;
        return false;
    }
    // An operator change can reactivate a stored wire.
    Node proposed = *n;
    proposed.text = op;
    if (IsFieldValue(g, proposed, 0) && !IsField(g, id, 0)) {
        const std::string refusal = DownstreamFieldRefusal(g, *n);
        if (!refusal.empty()) {
            if (why) *why = refusal;
            return false;
        }
    }

    const MathOpDef* previous = MathOpOf(*n);
    for (int k = 0; k < next->arity && k < (int)n->inputs.size(); ++k) {
        InputSlot& s = n->inputs[k];
        if (s.link.from || HasAdapter(s)) continue;
        const Type type = next->inTypes[k];
        const bool wasVisible = previous && k < previous->arity;
        if (wasVisible ? type == previous->inTypes[k] : type == Type::Any || type == s.value.type) continue;
        s.value = Value{};
        if (type != Type::Any) s.value.type = type;
    }
    n->text = std::move(proposed.text);
    return true;
}

bool Disconnect(Graph& g, uint32_t to, const std::string& input)
{
    if (PartRef pr; ResolvePart(g, to, input, &pr)) {
        if (!pr.slot->part[pr.axis].from) return false;
        pr.slot->part[pr.axis] = {};
        TidyViewParts(g);
        return true;
    }
    Node* n = g.Find(to);
    InputSlot* s = n ? n->In(input) : nullptr;
    if (!s || (!s->link.from && !HasAdapter(*s))) return false;
    s->link = {};
    for (Link& p : s->part) p = {};
    TidyViewParts(g);
    return true;
}

bool SetConst(Graph& g, uint32_t id, const std::string& input, double v)
{
    if (PartRef pr; ResolvePart(g, id, input, &pr)) {
        if (!std::isfinite(v)) return false;
        v = CleanFloat(v);
        SetComponent(pr.slot, pr.axis, pr.def->structural ? (double)RoundHalfAway(v) : v);
        pr.slot->part[pr.axis] = {};
        return true;
    }
    Node* n = g.Find(id);
    InputSlot* s = n ? n->In(input) : nullptr;
    if (!s || !std::isfinite(v)) return false;
    v = CleanFloat(v);  // the decimal the edit stands for (a drag of 0.1 steps, a typed 0.1 + 0.2)
    const InputDef* d = DefOf(g, id, input);
    if ((d && d->type == Type::Xform) ||
        MathInputType(g, *n, static_cast<int>(s - n->inputs.data())) == Type::Xform)
        return false;
    Value x = Value::F(v);
    if (d) {
        if (!d->choices.empty()) {
            const int64_t cnt = 1 + std::count(d->choices.begin(), d->choices.end(), '|');
            x = Value::I(std::clamp<int64_t>(RoundHalfAway(v), 0, cnt - 1));
        } else if (d->type == Type::Int || d->structural) {
            x = Value::I(RoundHalfAway(v));
        } else if (d->type == Type::Vector) {
            x = Value::V({v, v, v});
        } else if (d->type == Type::Bool) {
            x = Value::B(v != 0);
        }
    }
    s->value = x;
    s->link = {};
    for (Link& p : s->part) p = {};
    return true;
}

bool SetConstText(Graph& g, uint32_t id, const std::string& input, const std::string& text, std::string* why)
{
    auto no = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    Node* n = g.Find(id);
    PartRef pr;
    const bool part = ResolvePart(g, id, input, &pr);
    if (!n || (!n->In(input) && !part)) return no("no such input");
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(text, &e, &d)) return no("col " + std::to_string(d.pos.col) + ": " + d.msg);
    Value v;
    if (!EvalConst(*e, &v)) return no("a formula goes in an Expression node");
    if (part) {
        if (v.type == Type::Vector || v.type == Type::Xform) return no(input + " is one number");
        return SetConst(g, id, input, AsFloat(v)) || no("cannot set " + input);
    }
    const InputDef* def = DefOf(g, id, input);
    if (v.type == Type::Vector || v.type == Type::Xform) {
        InputSlot* s = n->In(input);
        Value c;
        if (def && !Convert(v, def->type, &c)) return no(std::string("type mismatch: ") + input + " wants " + TypeName(def->type));
        s->value = def ? c : v;
        if (s->value.type == Type::Vector)
            s->value.v = {CleanFloat(s->value.v.x), CleanFloat(s->value.v.y), CleanFloat(s->value.v.z)};
        s->link = {};
        return true;
    }
    return SetConst(g, id, input, AsFloat(v)) || no("cannot set " + input);
}

namespace {

// `random()` without a salt gets one (written into the text, so rewriting the formula keeps the numbers)
std::string SaltRandoms(const std::string& text, uint64_t seed)
{
    std::string out;
    size_t k = 0;
    uint64_t h = seed;
    while (k < text.size()) {
        const size_t p = text.find("random", k);
        if (p == std::string::npos) break;
        size_t q = p + 6;
        const bool word = (p == 0 || !(std::isalnum((unsigned char)text[p - 1]) || text[p - 1] == '_'));
        while (q < text.size() && text[q] == ' ') q++;
        size_t r = q < text.size() && text[q] == '(' ? q + 1 : std::string::npos;
        if (word && r != std::string::npos) {
            while (r < text.size() && text[r] == ' ') r++;
            if (r < text.size() && text[r] == ')') {
                h = h * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
                char b[48];
                std::snprintf(b, sizeof(b), "random(salt: 0x%llx)", (unsigned long long)((h >> 20) & 0xffffffull));
                out += text.substr(k, p - k) + b;
                k = r + 1;
                continue;
            }
        }
        out += text.substr(k, p + 6 - k);
        k = p + 6;
    }
    return out + text.substr(k);
}

uint32_t FindOrphanMacroNode(const Graph& g, const Node& expr, bool isInt, int k)
{
    std::set<uint32_t> connected;
    for (const Node& n : g.nodes)
        for (const InputSlot& in : n.inputs)
            for (const Link& link : {in.link, in.part[0], in.part[1], in.part[2]})
                if (link.from) connected.insert(link.from);

    const char* type = isInt ? "int_macro" : "macro";
    uint32_t nearest = 0;
    double nearestDistance = 0;
    for (const Node& n : g.nodes) {
        if (n.type != type || n.setting != k + 1 || connected.count(n.id)) continue;
        const double distance = std::hypot(n.x - expr.x, n.y - expr.y);
        if (!nearest || distance < nearestDistance) {
            nearest = n.id;
            nearestDistance = distance;
        }
    }
    return nearest;
}

}  // namespace

bool SetFormula(Graph& g, uint32_t exprNode, const std::string& text, std::string* why)
{
    Node* n = g.Find(exprNode);
    if (!n || n->type != "expr") {
        if (why) *why = "not an Expression node";
        return false;
    }
    const FormulaSockets s = ReadFormula(text);
    if (!s.ok) {
        if (why) *why = "line " + std::to_string(s.error.pos.line) + " col " + std::to_string(s.error.pos.col) + ": " + s.error.msg;
        return false;
    }
    Node proposed;
    proposed.type = n->type;
    proposed.text = SaltRandoms(text, HashStr(n->key) ^ (uint64_t)g.revision * 0x9E3779B97F4A7C15ull ^ (uint64_t)text.size());
    // inputs: kept by name (their wire and value), new ones unwired, the others go
    bool isInt = false;
    int mk = 0;
    for (const std::string& name : s.inputs) {
        if (const InputSlot* have = n->In(name)) proposed.inputs.push_back(*have);
        else if (!MacroName(name, &isInt, &mk)) {  // a new macro's input comes wired (WireExprMacros, below)
            InputSlot x;
            x.name = name;
            x.value = Value::F(0);
            proposed.inputs.push_back(x);
        }
    }
    // The wires follow the output names that survive the edit.
    std::vector<int> outputMap;
    for (const OutputDef& out : OutputsOf(g, *n)) {
        const auto it = std::find(s.outputs.begin(), s.outputs.end(), out.name);
        outputMap.push_back(it == s.outputs.end() ? -1 : (int)(it - s.outputs.begin()));
    }
    if (IsFieldValue(g, proposed, 0)) {
        const std::string refusal = DownstreamFieldRefusal(g, *n, &outputMap);
        if (!refusal.empty()) {
            if (why) *why = refusal;
            return false;
        }
    }
    n->inputs = std::move(proposed.inputs);
    n->text = std::move(proposed.text);
    WireExprMacros(g, exprNode);
    auto remapOutput = [&](Link& link) {
        if (link.from != exprNode) return;
        const int output = link.output >= 0 && link.output < (int)outputMap.size() ? outputMap[link.output] : -1;
        if (output < 0) link = {};
        else if (link.output != output) link = {exprNode, output, 0};
    };
    for (Node& m : g.nodes)
        for (InputSlot& in : m.inputs) {
            remapOutput(in.link);
            for (Link& part : in.part) remapOutput(part);
        }
    TidyViewParts(g);
    return true;
}

bool WireExprMacros(Graph& g, uint32_t exprNode)
{
    const Node* n = g.Find(exprNode);
    if (!n || n->type != "expr") return false;
    const FormulaSockets fs = ReadFormula(n->text);
    if (!fs.ok) return false;
    bool changed = false;
    int row = 0;
    for (const std::string& name : fs.inputs) {
        bool isInt = false;
        int k = 0;
        n = g.Find(exprNode);
        if (!MacroName(name, &isInt, &k) || n->In(name)) continue;
        uint32_t m = FindOrphanMacroNode(g, *n, isInt, k);
        if (!m) m = PlaceMacroNode(g, isInt, k, n->x - 200, n->y + 50.0 * row);
        row++;
        Node* e = g.Find(exprNode);
        InputSlot x;
        x.name = name;
        x.value = Value::F(0);
        x.link = {m, 0};
        // in the formula's order (the inputs are its unknown names in order: design v5 8.3)
        std::vector<InputSlot> ins;
        for (const std::string& nm : fs.inputs) {
            if (nm == name) ins.push_back(x);
            else if (const InputSlot* have = e->In(nm)) ins.push_back(*have);
        }
        for (const InputSlot& have : e->inputs)  // inputs the formula does not name (kept as they were)
            if (std::find(fs.inputs.begin(), fs.inputs.end(), have.name) == fs.inputs.end()) ins.push_back(have);
        e->inputs = ins;
        changed = true;
    }
    return changed;
}

void WireAllExprMacros(Graph& g)
{
    std::vector<uint32_t> ids;
    for (const Node& n : g.nodes)
        if (n.type == "expr") ids.push_back(n.id);
    for (uint32_t id : ids) WireExprMacros(g, id);
    for (UserGroup& u : g.groups)
        if (u.body) {  // a body is shared: a copy of it
            auto b = std::make_shared<Graph>(*u.body);
            WireAllExprMacros(*b);
            u.body = b;
        }
}

bool ConnectExpression(Graph& g, uint32_t id, const std::string& input)
{
    if (PartRef pr; ResolvePart(g, id, input, &pr)) {  // one component: an Expression into it (Rack design 6.6)
        const Node* n = g.Find(id);
        const std::string now = OldPartName(n->type, input).empty() ? input : OldPartName(n->type, input);
        const uint32_t ex = AddNode(g, "expr", UniqueKey(g, n->key + "." + now), n->x - 220, n->y);
        g.Find(ex)->text = "0";
        ResolvePart(g, id, input, &pr);
        pr.slot->part[pr.axis] = {ex, 0};
        pr.slot->link = {};
        TidyViewParts(g);
        return true;
    }
    Node* n = g.Find(id);
    if (!n || !n->In(input)) return false;
    const InputDef* d = DefOf(g, id, input);
    if (d && (d->type == Type::Geometry || !d->choices.empty())) return false;
    const std::string key = UniqueKey(g, n->key + "." + input);
    const double x = n->x - 220, y = n->y;
    const uint32_t ex = AddNode(g, "expr", key, x, y);
    g.Find(ex)->text = "0";
    InputSlot* s = g.Find(id)->In(input);
    s->link = {ex, 0};
    for (Link& p : s->part) p = {};
    TidyViewParts(g);
    return true;
}

std::string LinkRefusal(const Graph& g, uint32_t id, const std::string& input, Type from)
{
    const Node* n = g.Find(id);
    if (!n) return "no such node";
    int k = -1;
    for (int i = 0; i < (int)n->inputs.size(); i++)
        if (n->inputs[i].name == input) k = i;
    Type want = MathInputType(g, *n, k);
    if (want == Type::Any) {
        if (const InputDef* d = DefOf(g, id, input)) want = d->type;
    }
    if (TypeFits(from, want)) return "";
    const MathOpDef* m = MathOpOf(*n);
    return input + " of " + (m ? m->op : n->type) + " is a " + TypeName(want) + ": a " + TypeName(from) + " cannot go in";
}

bool LinkMacro(Graph& g, uint32_t id, const std::string& input, bool isInt, int k)
{
    if (PartRef pr; ResolvePart(g, id, input, &pr)) {
        if (k < 0 || k >= 32) return false;
        const Node* n = g.Find(id);
        const uint32_t m = MacroNode(g, isInt, k, n->x, n->y);
        ResolvePart(g, id, input, &pr);  // MacroNode may have moved the nodes
        pr.slot->part[pr.axis] = {m, 0};
        pr.slot->link = {};
        TidyViewParts(g);
        return true;
    }
    Node* n = g.Find(id);
    if (!n || !n->In(input) || k < 0 || k >= 32) return false;
    const InputDef* d = DefOf(g, id, input);
    if (d && (!d->choices.empty() || d->type == Type::Geometry)) return false;
    if (!LinkRefusal(g, id, input, isInt ? Type::Int : Type::Float).empty()) return false;
    const double x = n->x, y = n->y;
    const uint32_t m = MacroNode(g, isInt, k, x, y);
    InputSlot* s = g.Find(id)->In(input);
    s->link = {m, 0};
    for (Link& p : s->part) p = {};  // a whole wire takes the rows' off (as Connect does: 12/01 review)
    TidyViewParts(g);
    return true;
}

uint32_t UsedMacros(const Graph& g)
{
    uint32_t m = 0;
    for (const Node& n : g.nodes) {
        if (n.type == "expr")
            for (const std::string& s : NamesIn(n.text)) {
                bool isInt = false;
                int k = 0;
                if (MacroName(s, &isInt, &k) && !isInt && !n.In(s)) m |= 1u << k;
            }
        for (const InputSlot& s : n.inputs)
            for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]}) {  // with a vector's components
                const Node* f = l.from ? g.Find(l.from) : nullptr;
                if (f && f->type == "macro" && f->setting >= 1 && f->setting <= 32) m |= 1u << (f->setting - 1);
            }
    }
    // the user's groups read them too (their rows must show in the Effect Controls)
    for (const UserGroup& u : g.groups)
        if (u.body) m |= UsedMacros(*u.body);
    return m;
}

uint32_t UsedIntMacros(const Graph& g)
{
    uint32_t m = 0;
    for (const Node& n : g.nodes) {
        if (n.type == "expr")
            for (const std::string& s : NamesIn(n.text)) {
                bool isInt = false;
                int k = 0;
                if (MacroName(s, &isInt, &k) && isInt && !n.In(s)) m |= 1u << k;
            }
        for (const InputSlot& s : n.inputs)
            for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]}) {
                const Node* f = l.from ? g.Find(l.from) : nullptr;
                if (f && f->type == "int_macro" && f->setting >= 1 && f->setting <= 32) m |= 1u << (f->setting - 1);
            }
    }
    // the user's groups read them too (their rows must show in the Effect Controls)
    for (const UserGroup& u : g.groups)
        if (u.body) m |= UsedIntMacros(*u.body);
    return m;
}

bool NumberMacroNodes(Graph& g)
{
    bool changed = false;
    for (size_t i = 0; i < g.nodes.size(); i++) {
        Node& n = g.nodes[i];
        if ((n.type != "macro" && n.type != "int_macro") || (n.setting >= 1 && n.setting <= 32)) continue;
        const bool isInt = n.type == "int_macro";
        const int k = FreeMacro(g, isInt);
        if (k < 0) continue;
        MacroSetting& m = isInt ? g.intMacros[k] : g.macros[k];
        m.name = std::string(isInt ? "Int Macro " : "Macro ") + std::to_string(k + 1);
        g.nodes[i].setting = k + 1;
        const std::string key = std::string(isInt ? "i" : "m") + std::to_string(k + 1);
        if (!g.FindKey(key)) g.nodes[i].key = key;
        changed = true;
    }
    return changed;
}

uint32_t MacroNodeBits(const Graph& g, bool isInt)
{
    uint32_t m = 0;
    for (const Node& n : g.nodes)
        if (n.type == (isInt ? "int_macro" : "macro") && n.setting >= 1 && n.setting <= 32) m |= 1u << (n.setting - 1);
    return m;
}

uint32_t UsedLayers(const Graph& g)
{
    uint32_t m = 0;
    for (const Node& n : g.nodes) {
        if (n.type == "layer_set") return (1u << kNumLayers) - 1;
        // Set Source: Layer value + 1 (a wired value may be any layer; 12/01: a Source set this way was never checked
        // out, so it drew nothing)
        if (n.type == "set_source") {
            const InputSlot* s = n.In("source");
            if (!s) continue;
            if (s->link.from) return (1u << kNumLayers) - 1;
            const int64_t k = AsInt(s->value);
            if (k >= 0 && k < kNumLayers) m |= 1u << k;
            continue;
        }
        // a Layer: its field and the next count - 1 (Rack design 4.2)
        if (n.type != "layer") continue;
        const InputSlot* f = n.In("layer");
        const InputSlot* c = n.In("count");
        if (!f || !c) continue;
        if (f->link.from || c->link.from) return (1u << kNumLayers) - 1;
        const int64_t first = AsInt(f->value), count = AsInt(c->value);
        if (first < 1) continue;  // this layer
        for (int64_t i = 0; i < count; i++) {
            const int64_t k = first - 1 + i;
            if (k >= 0 && k < kNumLayers) m |= 1u << k;
        }
    }
    return m;
}

int FreeMacro(const Graph& g, bool isInt)
{
    const uint32_t used = isInt ? UsedIntMacros(g) : UsedMacros(g);
    const MacroSetting* ms = isInt ? g.intMacros : g.macros;
    for (int k = 0; k < 32; k++) {
        if (used >> k & 1 || !ms[k].name.empty()) continue;
        // a Macro node with no wire still holds the number
        if (g.FindKey(std::string(isInt ? "i" : "m") + std::to_string(k + 1))) continue;
        return k;
    }
    return -1;
}

bool Expose(Graph& g, uint32_t id, const std::string& input, MacroWrite* write)
{
    if (PartRef pr; ResolvePart(g, id, input, &pr)) {  // one component (Rack design 6.6)
        if (pr.slot->part[pr.axis].from) return false;
        const bool isInt = pr.def->structural;
        const int k = FreeMacro(g, isInt);
        if (k < 0) return false;
        Value vec;
        if (!Convert(pr.slot->value, Type::Vector, &vec)) vec = Value::V({});
        const double v = pr.axis == 0 ? vec.v.x : pr.axis == 1 ? vec.v.y : vec.v.z;
        if (!LinkMacro(g, id, input, isInt, k)) return false;
        MacroSetting& m = isInt ? g.intMacros[k] : g.macros[k];
        m.name = InputLabel(*pr.def) + " " + char('X' + pr.axis);
        m.sliderMin = std::min(pr.def->softMin, v), m.sliderMax = std::max(pr.def->softMax, v);
        if (write) *write = {isInt, k, v};
        return true;
    }
    Node* n = g.Find(id);
    InputSlot* s = n ? n->In(input) : nullptr;
    const InputDef* d = DefOf(g, id, input);
    if (!s || !d || s->link.from || !d->choices.empty() || d->type == Type::Geometry || d->type == Type::Vector ||
        d->type == Type::Bool || d->type == Type::Rotation || d->type == Type::Xform)
        return false;
    const bool isInt = d->type == Type::Int || d->structural;
    const int k = FreeMacro(g, isInt);
    if (k < 0) return false;
    const double v = AsFloat(s->value);
    if (!LinkMacro(g, id, input, isInt, k)) return false;
    MacroSetting& m = isInt ? g.intMacros[k] : g.macros[k];
    m.name = Label(input);
    m.sliderMin = std::min(d->softMin, v), m.sliderMax = std::max(d->softMax, v);
    if (write) *write = {isInt, k, v};
    return true;
}

bool RenameMacro(Graph& g, bool isInt, int k, const std::string& name)
{
    if (k < 0 || k >= 32) return false;
    (isInt ? g.intMacros : g.macros)[k].name = name;
    return true;
}

bool SetMacroRange(Graph& g, bool isInt, int k, double lo, double hi)
{
    if (k < 0 || k >= 32 || !(lo < hi)) return false;
    MacroSetting& m = (isInt ? g.intMacros : g.macros)[k];
    m.sliderMin = lo, m.sliderMax = hi;
    return true;
}

// ---- Expression <-> Math nodes ----
bool ExpandExpression(Graph& g, uint32_t exprNode)
{
    const Node* e0 = g.Find(exprNode);
    if (!e0 || e0->type != "expr") return false;
    const Node ex = *e0;
    std::unique_ptr<Expr> ast;
    Diag d;
    if (!ParseExpr(ex.text, &ast, &d)) return false;
    int made = 0;
    double row = 0;
    struct R {
        bool constant = false;
        Value v;
        Link link;
    };
    std::function<bool(const Expr&, int, R*)> build = [&](const Expr& x, int depth, R* out) -> bool {
        auto node = [&](const std::string& type) {
            const uint32_t id = AddNode(g, type, ex.key + "." + std::to_string(++made), ex.x - 180.0 * (depth + 1), ex.y + 60 * row++);
            return id;
        };
        auto setIn = [&](uint32_t id, const char* name, const R& r) {
            InputSlot* s = g.Find(id)->In(name);
            if (r.constant) s->value = r.v;
            else s->link = r.link;
        };
        if (x.kind == Expr::Num || (x.kind == Expr::Name && (x.text == "true" || x.text == "false"))) {
            out->constant = true;
            return EvalConst(x, &out->v);
        }
        if (x.kind == Expr::Name) {
            if (const InputSlot* s = ex.In(x.text)) {
                if (s->link.from) out->link = s->link;
                else out->constant = true, out->v = s->value;
                return true;
            }
            bool isInt = false;
            int k = 0;
            if (MacroName(x.text, &isInt, &k)) {
                out->link = {MacroNode(g, isInt, k, ex.x - 180.0 * (depth + 1), ex.y), 0};
                return true;
            }
            const uint32_t id = node(IsReaderName(x.text) ? x.text : "attr");
            if (!IsReaderName(x.text)) g.Find(id)->text = x.text;
            out->link = {id, 0};
            return true;
        }
        if (x.kind == Expr::Member) {
            if (x.args[0]->kind == Expr::Name && x.args[0]->text == "parent") {
                const uint32_t id = node("attr");
                g.Find(id)->text = "parent." + x.text;
                out->link = {id, 0};
                return true;
            }
            const int output = FindDef("separate_xyz")->Output(x.text);
            if (output < 0) return false;
            R a;
            if (!build(*x.args[0], depth + 1, &a)) return false;
            const uint32_t id = node("separate_xyz");
            setIn(id, "vector", a);
            out->link = {id, output};
            return true;
        }
        if (x.kind == Expr::Call && x.text == "attr" && x.args.size() == 1 && x.args[0]->kind == Expr::Str) {
            const uint32_t id = node("attr");
            g.Find(id)->text = x.args[0]->text;
            out->link = {id, 0};
            return true;
        }
        if (x.kind == Expr::Call && x.text == "random" && x.args.empty()) {
            const uint32_t id = node("random");
            for (const auto& a : x.named)
                if (a.first == "salt") g.Find(id)->salt = (uint64_t)AsInt(NumberValue(a.second->text));
            out->link = {id, 0};
            return true;
        }
        std::string op;
        if (x.kind == Expr::Unary || x.kind == Expr::Binary) op = OpName(x.text, x.kind == Expr::Unary);
        else if (x.kind == Expr::Cond) op = "switch";
        else if (x.kind == Expr::Call && IsMathFunction(x.text)) op = x.text;
        else return false;
        const char* legacyXYZ = LegacyXYZOutput("math_" + op);
        const bool combine = legacyXYZ && *legacyXYZ == 'v';
        const std::string type = legacyXYZ ? (combine ? "combine_xyz" : "separate_xyz") : "math_" + op;
        const NodeDef* d = FindDef(type);
        if (!d || x.args.size() > d->inputs.size()) return false;
        const uint32_t id = node(type);
        for (size_t k = 0; k < x.args.size() && k < 3; k++) {
            R a;
            if (!build(*x.args[k], depth + 1, &a)) return false;
            setIn(id, d->inputs[k].name.c_str(), a);
        }
        out->link = {id, legacyXYZ ? d->Output(legacyXYZ) : 0};
        return true;
    };
    R root;
    const Graph before = g;
    if (!build(*ast, 0, &root)) {
        g = before;
        return false;
    }
    for (Node& n : g.nodes)
        for (InputSlot& s : n.inputs)
            if (s.link.from == ex.id) {
                if (root.constant) s.link = {}, s.value = root.v;
                else s.link = root.link;
            }
    // the top Math node takes the Expression's key (and place)
    if (!root.constant) {
        Node* r = g.Find(root.link.from);
        if (r && r->key.rfind(ex.key + ".", 0) == 0) {
            RemoveNode(g, ex.id);
            r = g.Find(root.link.from);
            r->key = ex.key, r->x = ex.x, r->y = ex.y;
            return true;
        }
    }
    RemoveNode(g, ex.id);
    return true;
}

bool CollapseToExpression(Graph& g, const std::vector<uint32_t>& nodes)
{
    std::set<uint32_t> S(nodes.begin(), nodes.end());
    for (uint32_t id : S) {
        const Node* n = g.Find(id);
        if (!n) return false;
        const std::string& t = n->type;
        if (t == "xform") return false;
        if (!(IsMathFamily(t) || t == "combine_xyz" || t == "separate_xyz" || t == "expr" || IsReaderName(t) ||
              t == "attr" || t == "random")) return false;
        for (const InputSlot& in : n->inputs)
            if (HasAdapter(in)) return false;
    }
    // the outputs used outside the set, in order (one line of the formula each)
    std::vector<std::pair<uint32_t, int>> exits;
    std::vector<std::string> exitNames;
    std::set<std::string> taken;
    for (const Node& n : g.nodes) {
        if (S.count(n.id)) continue;
        for (const InputSlot& s : n.inputs) {
            for (const Link& part : s.part)
                if (S.count(part.from)) return false;
            if (s.link.from && S.count(s.link.from)) {
                if (s.link.output != 0 && g.Find(s.link.from)->type != "separate_xyz") return false;
                const auto source = std::make_pair(s.link.from, s.link.output);
                if (std::find(exits.begin(), exits.end(), source) != exits.end()) continue;
                exits.push_back(source);
                std::string nm = s.name;
                if (nm.empty() || nm[0] == '_' || IsFormulaBuiltinName(nm)) nm = "out";
                std::string u = nm;
                for (int k = 2; taken.count(u); k++) u = nm + "_" + std::to_string(k);
                taken.insert(u);
                exitNames.push_back(u);
            }
        }
    }
    if (exits.empty()) return false;
    const uint32_t exit = exits[0].first;
    std::map<std::string, Link> inputs;
    std::map<std::string, Value> consts;
    int next = 1;
    static const std::map<std::string, std::string> ops = {
        {"add", "+"}, {"sub", "-"}, {"mul", "*"}, {"div", "/"}, {"mod", "%"}, {"pow", "**"}, {"eq", "=="}, {"ne", "!="},
        {"lt", "<"},  {"le", "<="}, {"gt", ">"},  {"ge", ">="}, {"and", "&&"}, {"or", "||"}};
    std::function<std::string(const InputSlot&)> slot;
    std::function<std::string(const Node&, int)> text = [&](const Node& n, int output) -> std::string {
        const std::string& t = n.type;
        if (t == "combine_xyz")
            return "vec(" + slot(*n.In("x")) + ", " + slot(*n.In("y")) + ", " + slot(*n.In("z")) + ")";
        if (t == "separate_xyz")
            return "(" + slot(*n.In("vector")) + ")." + char('x' + output);
        if (IsReaderName(t)) return t;
        // a named attribute is read as attr("...") in a formula (design v5 16 4)
        if (t == "attr") return n.text.rfind("parent.", 0) == 0 ? n.text : "attr(\"" + n.text + "\")";
        if (t == "random") {
            char b[48];
            std::snprintf(b, sizeof(b), "random(salt: 0x%llx)", (unsigned long long)n.salt);
            return n.salt ? std::string(b) : std::string("random()");
        }
        if (t == "expr") {
            std::unique_ptr<Expr> e;
            Diag d;
            if (!ParseExpr(n.text, &e, &d)) return "0";
            std::function<void(Expr&)> sub = [&](Expr& x) {
                if (x.kind == Expr::Name)
                    if (const InputSlot* s = n.In(x.text)) {
                        std::unique_ptr<Expr> r;
                        if (ParseExpr(slot(*s), &r, &d)) x = std::move(*r);
                        return;
                    }
                for (auto& a : x.args) sub(*a);
            };
            sub(*e);
            return "(" + PrintExpr(*e) + ")";
        }
        const MathOpDef* m = MathOpOf(n);
        if (!m) return "0";
        const std::string op = m->impl;
        std::vector<std::string> a;
        for (int k = 0; k < m->arity && k < (int)n.inputs.size(); k++) a.push_back(slot(n.inputs[k]));
        auto it = ops.find(op);
        if (it != ops.end() && a.size() == 2) return "(" + a[0] + " " + it->second + " " + a[1] + ")";
        if (op == "neg") return "(-" + a[0] + ")";
        if (op == "not") return "(!" + a[0] + ")";
        if (op == "switch") return "(" + a[0] + " ? " + a[1] + " : " + a[2] + ")";
        std::string s = op + "(";
        for (size_t k = 0; k < a.size(); k++) s += (k ? ", " : "") + a[k];
        return s + ")";
    };
    slot = [&](const InputSlot& s) -> std::string {
        if (!s.link.from) {
            const Value& v = s.value;
            if (v.type == Type::Vector) return "vec(" + Num(v.v.x) + ", " + Num(v.v.y) + ", " + Num(v.v.z) + ")";
            if (v.type == Type::Bool) return v.i ? "true" : "false";
            if (v.type == Type::Int) return std::to_string(v.i);
            return Num(AsFloat(v));
        }
        const Node* f = g.Find(s.link.from);
        if (!f) return "0";
        if (f->type == "macro" || f->type == "int_macro") return std::string(f->type == "macro" ? "m" : "i") + std::to_string(f->setting);
        if (S.count(f->id)) return text(*f, s.link.output);
        for (const auto& kv : inputs)
            if (kv.second.from == s.link.from && kv.second.output == s.link.output) return kv.first;
        const std::string name = "_" + std::to_string(next++);
        inputs[name] = s.link;
        return name;
    };
    const Node exitNode = *g.Find(exit);
    std::string formula;
    for (size_t k = 0; k < exits.size(); k++) {
        std::unique_ptr<Expr> e;
        Diag d;
        if (!ParseExpr(text(*g.Find(exits[k].first), exits[k].second), &e, &d)) return false;
        if (exits.size() == 1) formula = PrintExpr(*e);
        else formula += (k ? "\n" : "") + exitNames[k] + " = " + PrintExpr(*e);
    }
    // the users of the exits (to wire to the Expression's outputs)
    struct User {
        uint32_t node;
        std::string input;
        int output;
    };
    std::vector<User> users;
    for (const Node& n : g.nodes)
        if (!S.count(n.id))
            for (const InputSlot& s : n.inputs) {
                auto it = std::find(exits.begin(), exits.end(), std::make_pair(s.link.from, s.link.output));
                if (s.link.from && it != exits.end()) users.push_back({n.id, s.name, (int)(it - exits.begin())});
            }
    // the set goes, the Expression takes the exit's key and place
    for (uint32_t id : S) RemoveNode(g, id);
    const uint32_t ex = AddNode(g, "expr", exitNode.key, exitNode.x, exitNode.y);
    Node* en = g.Find(ex);
    en->text = formula;
    for (const auto& kv : inputs) {
        InputSlot s;
        s.name = kv.first;
        s.link = kv.second;
        en->inputs.push_back(s);
    }
    for (const auto& u : users)
        if (Node* n = g.Find(u.node))
            if (InputSlot* s = n->In(u.input)) s->link = {ex, u.output};
    TidyViewParts(g);
    return true;
}

bool ApplyCode(Graph& g, const std::string& code, std::vector<Diag>* errors, std::vector<Diag>* notes)
{
    Graph out;
    if (!CodeToGraph(code, g, &out, errors, notes)) return false;
    out.revision = g.revision;
    g = out;
    return true;
}

// ---- presets ----
double MacroDefault(int k)
{
    switch (k) {
    case 0: return 5;
    case 1: return 100;
    case 2: return 100;
    default: return 0;
    }
}
int64_t IntMacroDefault(int k) { return k == 0 ? 5 : 0; }

static Preset FromCode(const char* code)
{
    Preset p;
    std::vector<Diag> e, n;
    CodeToGraph(code, Graph(), &p.graph, &e, &n);
    // Keep the scale expression and its macro below the Grid. The AE mouse fixture also needs room below them.
    const struct {
        const char* key;
        double x, y;
    } places[] = {{"i1", 20, 40}, {"m2", 20, 130}, {"m3", 20, 290}, {"g", 250, 40},
                  {"c", 250, 40}, {"s", 480, 220}, {"s.scale", 250, 290}, {"out", 480, 60}};
    for (const auto& pl : places)
        if (Node* x = p.graph.FindKey(pl.key)) x->x = pl.x, x->y = pl.y;
    return p;
}

Preset DefaultPreset()
{
    // the copies' size: a Set Scale in percent (Macro 3 = 100), not the Output's Copy Scale (removed 11/30)
    Preset p = FromCode("g = grid(count: vec(i1, i1, 1), spacing: vec(m2, m2, 100))\ns = set_scale(g, scale: m3 / 100)\noutput(s)\n");
    p.graph.intMacros[0] = {"Count", 1, 50};
    p.graph.macros[1] = {"Spacing", 0, 400};
    p.graph.macros[2] = {"Scale", 0, 200};
    p.macros = {{true, 0, (double)IntMacroDefault(0)}, {false, 1, MacroDefault(1)}, {false, 2, MacroDefault(2)}};
    return p;
}

Preset CirclePreset()
{
    Preset p = FromCode("c = circle(count: i1, radius: m2)\ns = set_scale(c, scale: m3 / 100)\noutput(s)\n");
    p.graph.intMacros[0] = {"Count", 1, 100};
    p.graph.macros[1] = {"Radius", 0, 1000};
    p.graph.macros[2] = {"Scale", 0, 200};
    p.macros = {{true, 0, 12}, {false, 1, 300}, {false, 2, 100}};
    return p;
}

const std::vector<PresetInfo>& Presets()
{
    static const std::vector<PresetInfo> list = {{"Grid", DefaultPreset}, {"Circle", CirclePreset}};
    return list;
}

// ---- scripts ----
bool RunScript(Graph& g, const std::string& script, std::vector<MacroWrite>* writes, std::string* error)
{
    std::map<std::string, uint32_t> alias;
    size_t pos = 0;
    int lineNo = 0;
    std::string code;
    bool inCode = false;
    while (pos < script.size()) {
        size_t e = script.find('\n', pos);
        if (e == std::string::npos) e = script.size();
        std::string line = script.substr(pos, e - pos);
        pos = e + 1;
        lineNo++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto fail = [&](const std::string& why) {
            if (error) *error = "script line " + std::to_string(lineNo) + ": " + why + " (" + line + ")";
            return false;
        };
        if (inCode) {
            if (line == "end") {
                std::vector<Diag> errs, notes;
                inCode = false;
                if (!ApplyCode(g, code, &errs, &notes))
                    return fail("code: line " + std::to_string(errs.empty() ? 0 : errs[0].pos.line) + ": " + (errs.empty() ? "?" : errs[0].msg));
                code.clear();
            } else {
                code += line + "\n";
            }
            continue;
        }
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::vector<std::string> t;
        {
            size_t i = 0;
            while (i < line.size()) {
                while (i < line.size() && line[i] == ' ') i++;
                if (i >= line.size()) break;
                size_t j = i;
                while (j < line.size() && line[j] != ' ') j++;
                t.push_back(line.substr(i, j - i));
                i = j;
            }
        }
        if (t.empty()) continue;
        auto node = [&](const std::string& s, uint32_t* id) {
            auto it = alias.find(s);
            if (it != alias.end()) return *id = it->second, true;
            if (const Node* n = g.FindKey(s)) return *id = n->id, true;
            double v = 0;
            if (!Num(s, &v) || v < 1) return false;
            *id = (uint32_t)v;
            return g.Find(*id) != nullptr;
        };
        auto tail = [&](size_t from) {
            std::string s;
            for (size_t i = from; i < t.size(); i++) s += (i > from ? " " : "") + t[i];
            return s;
        };
        auto input = [&](uint32_t id, const std::string& k) { return V1Input(*g.Find(id), k); };
        const std::string& c = t[0];
        uint32_t a = 0, b = 0;
        double x = 0, y = 0;
        bool isInt = false;
        int k = 0;
        std::string why;
        if (c == "code") {
            inCode = true;
        } else if (c == "clear") {
            const uint32_t rev = g.revision;
            g = Graph();
            g.revision = rev;
        } else if (c == "preset" && t.size() >= 2) {
            bool found = false;
            for (const PresetInfo& pi : Presets())
                if (t[1] == pi.name) {
                    const uint32_t rev = g.revision;
                    Preset p = pi.make();
                    g = p.graph;
                    g.revision = rev;
                    if (writes) writes->insert(writes->end(), p.macros.begin(), p.macros.end());
                    found = true;
                }
            if (!found) return fail("no such preset");
        } else if (c == "add" && t.size() >= 4) {
            std::string type;
            for (char ch : t[1]) type += (ch >= 'A' && ch <= 'Z') ? (char)(ch - 'A' + 'a') : ch;
            if (type == "source") type = "layer";  // the Source group is gone (Rack design 4.2)
            if (!Num(t[2], &x) || !Num(t[3], &y)) return fail("bad add");
            const uint32_t id = AddNodeAt(g, type, x, y);
            if (!id) return fail("cannot add");
            if (t.size() >= 6 && t[4] == "as") alias[t[5]] = id;
        } else if (c == "remove" && t.size() >= 2) {
            if (!node(t[1], &a) || !RemoveNode(g, a)) return fail("bad remove");
        } else if (c == "move" && t.size() >= 4) {
            if (!node(t[1], &a) || !Num(t[2], &x) || !Num(t[3], &y) || !MoveNode(g, a, x, y)) return fail("bad move");
        } else if (c == "wire" && t.size() >= 3) {
            if (!node(t[1], &a) || !node(t[2], &b)) return fail("bad wire");
            if (!Connect(g, a, 0, b, "geometry", &why)) return fail("cannot wire: " + why);
        } else if (c == "unwire" && t.size() >= 2) {
            if (!node(t[1], &a)) return fail("bad unwire");
            Disconnect(g, a, "geometry");
        } else if (c == "set" && t.size() >= 4) {
            if (!node(t[1], &a) || !Num(t[3], &x) || !SetConst(g, a, input(a, t[2]), x)) return fail("bad set");
        } else if (c == "op" && t.size() >= 3) {
            if (!node(t[1], &a) || !SetMathOp(g, a, t[2], &why)) return fail("bad op: " + why);
        } else if (c == "formula" && t.size() >= 3) {
            std::string f = tail(2), out;
            for (size_t i = 0; i < f.size(); i++) {
                if (f[i] == '\\' && i + 1 < f.size() && f[i + 1] == 'n') out += '\n', i++;
                else out += f[i];
            }
            if (!node(t[1], &a) || !SetFormula(g, a, out, &why)) return fail("bad formula: " + why);
        } else if (c == "connectexpr" && t.size() >= 3) {
            if (!node(t[1], &a) || !ConnectExpression(g, a, input(a, t[2]))) return fail("bad connectexpr");
        } else if (c == "copygroup" && t.size() >= 2) {
            if (!node(t[1], &a) || !CopyGroupForSelf(g, a, &why)) return fail("bad copygroup");
        } else if (c == "group" && t.size() >= 3) {
            std::vector<uint32_t> sel;
            for (size_t i = 2; i < t.size(); i++) {
                if (!node(t[i], &a)) return fail("bad group");
                sel.push_back(a);
            }
            if (!GroupSelection(g, sel, t[1] == "-" ? "" : t[1], &b)) return fail("cannot group");
        } else if (c == "ungroup" && t.size() >= 2) {
            if (!node(t[1], &a) || !UngroupNode(g, a)) return fail("bad ungroup");
        } else if (c == "expr" && t.size() >= 4) {
            if (!node(t[1], &a) || !SetConstText(g, a, input(a, t[2]), tail(3), &why)) return fail("bad expr: " + why);
        } else if (c == "link" && t.size() >= 4) {
            if (!node(t[1], &a) || !MacroName(t[3], &isInt, &k) || !LinkMacro(g, a, input(a, t[2]), isInt, k)) return fail("bad link");
        } else if (c == "unlink" && t.size() >= 3) {
            if (!node(t[1], &a) || !Disconnect(g, a, input(a, t[2]))) return fail("bad unlink");
        } else if (c == "expose" && t.size() >= 3) {
            MacroWrite w;
            if (!node(t[1], &a) || !Expose(g, a, input(a, t[2]), &w)) return fail("cannot expose");
            if (writes) writes->push_back(w);
        } else if (c == "name" && t.size() >= 2) {
            if (!MacroName(t[1], &isInt, &k) || !RenameMacro(g, isInt, k, tail(2))) return fail("bad name");
        } else if (c == "range" && t.size() >= 4) {
            if (!MacroName(t[1], &isInt, &k) || !Num(t[2], &x) || !Num(t[3], &y) || !SetMacroRange(g, isInt, k, x, y))
                return fail("bad range");
        } else if (c == "value" && t.size() >= 3) {
            if (!MacroName(t[1], &isInt, &k) || !Num(t[2], &x)) return fail("bad value");
            if (writes) writes->push_back({isInt, k, x});
        } else {
            return fail("unknown command");
        }
    }
    if (inCode) {
        if (error) *error = "code without end";
        return false;
    }
    return true;
}

}  // namespace dx5
