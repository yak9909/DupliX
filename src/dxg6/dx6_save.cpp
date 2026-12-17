// DupliX 2 (design 06): the graph's stored form. One statement per line; only kFormatVersion is read; statements and
// inputs this build does not know are kept and written back.
#include <charconv>
#include <cmath>
#include <cstdio>
#include <memory>

#include "dxg6/graph.h"
#include "dxg6/viewparts.h"
#include "dxg6/xform.h"

namespace dx5 {

namespace {

bool ParseNum(const std::string& s, double* v)
{
    auto r = std::from_chars(s.data(), s.data() + s.size(), *v);
    return r.ec == std::errc() && r.ptr == s.data() + s.size() && std::isfinite(*v);
}
template <class T>
bool ParseInt(const std::string& s, T* v, int base = 10)
{
    auto r = std::from_chars(s.data(), s.data() + s.size(), *v, base);
    return r.ec == std::errc() && r.ptr == s.data() + s.size();
}

// The words of a line; with `rest`, stops after `count` words and puts what follows (without its leading spaces) there.
std::vector<std::string> Words(const std::string& line, size_t count = 0, std::string* rest = nullptr)
{
    std::vector<std::string> t;
    size_t i = 0;
    const size_t n = line.size();
    while (i < n) {
        while (i < n && line[i] == ' ') i++;
        if (i >= n) break;
        if (rest && t.size() == count) {
            *rest = line.substr(i);
            return t;
        }
        size_t j = i;
        while (j < n && line[j] != ' ') j++;
        t.push_back(line.substr(i, j - i));
        i = j;
    }
    if (rest) rest->clear();
    return t;
}

// "text" with \\, \" and \n escaped: one line
std::string Quote(const std::string& s)
{
    std::string o = "\"";
    for (char c : s) {
        if (c == '\\') o += "\\\\";
        else if (c == '"') o += "\\\"";
        else if (c == '\n') o += "\\n";
        else if (c != '\r') o += c;
    }
    return o + "\"";
}
bool Unquote(const std::string& s, std::string* out)
{
    if (s.size() < 2 || s.front() != '"' || s.back() != '"') return false;
    std::string o;
    for (size_t k = 1; k + 1 < s.size(); k++) {
        char c = s[k];
        if (c == '"') return false;
        if (c == '\\') {
            if (k + 2 >= s.size()) return false;
            const char e = s[++k];
            if (e == 'n') c = '\n';
            else if (e == '\\' || e == '"') c = e;
            else return false;
        }
        o += c;
    }
    *out = std::move(o);
    return true;
}

std::string NumList(const double* v, int n)
{
    std::string s;
    for (int i = 0; i < n; ++i) s += (i ? ", " : "") + Num(v[i]);
    return s;
}

// A value as written in the code (design 06): a Float always shows a point so it reads back as a Float.
std::string ValueText(const Value& v)
{
    switch (v.type) {
    case Type::Float: {
        std::string s = Num(v.f);
        if (s.find_first_of(".eE") == std::string::npos) s += ".0";
        return s;
    }
    case Type::Int: return std::to_string(v.i);
    case Type::Bool: return v.i ? "true" : "false";
    case Type::Vector: {
        const double c[3] = {v.v.x, v.v.y, v.v.z};
        return "vec(" + NumList(c, 3) + ")";
    }
    case Type::Rotation: {
        const double c[4] = {v.q.w, v.q.x, v.q.y, v.q.z};
        return "quat(" + NumList(c, 4) + ")";
    }
    case Type::Xform: return "xform(" + NumList(v.x, 16) + ")";
    default: return "";
    }
}

bool ParseNumbers(const std::string& text, double* values, int size)
{
    size_t begin = 0;
    for (int i = 0; i < size; ++i) {
        const size_t end = text.find(',', begin);
        if ((end == std::string::npos) != (i == size - 1)) return false;
        std::string part = text.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
        while (!part.empty() && part.front() == ' ') part.erase(part.begin());
        while (!part.empty() && part.back() == ' ') part.pop_back();
        if (!ParseNum(part, &values[i])) return false;
        if (end != std::string::npos) begin = end + 1;
    }
    return true;
}

bool Call(const std::string& s, const char* name, std::string* inside)
{
    const std::string head = std::string(name) + "(";
    if (s.size() <= head.size() || s.compare(0, head.size(), head) != 0 || s.back() != ')') return false;
    *inside = s.substr(head.size(), s.size() - head.size() - 1);
    return true;
}

bool ParseValue(const std::string& s, Value* v)
{
    std::string in;
    if (Call(s, "quat", &in)) {
        double c[4];
        if (!ParseNumbers(in, c, 4)) return false;
        const Quat q{c[0], c[1], c[2], c[3]};
        const double norm = std::hypot(std::hypot(q.w, q.x), std::hypot(q.y, q.z));
        if (std::abs(norm - 1) > 1e-12) return false;  // a rotation is a unit quaternion (design 01, 06)
        *v = Value::R(q);
        return true;
    }
    if (Call(s, "vec", &in)) {
        double c[3];
        if (!ParseNumbers(in, c, 3)) return false;
        *v = Value::V({c[0], c[1], c[2]});
        return true;
    }
    if (Call(s, "xform", &in)) {
        double m[16];
        if (!ParseNumbers(in, m, 16)) return false;
        *v = Value::X(m);
        return true;
    }
    if (s == "true" || s == "false") {
        *v = Value::B(s == "true");
        return true;
    }
    if (s.find_first_of(".eE") == std::string::npos) {
        int64_t i = 0;
        if (!ParseInt(s, &i)) return false;
        *v = Value::I(i);
        return true;
    }
    double f = 0;
    if (!ParseNum(s, &f)) return false;
    *v = Value::F(f);
    return true;
}

// A stored value into an input of type `to` (Any: as written).
bool ValueFor(const std::string& s, Type to, Value* v)
{
    Value read;
    if (!ParseValue(s, &read)) return false;
    if (to == Type::Any || to == read.type) {
        *v = read;
        return true;
    }
    return Convert(read, to, v);
}

std::string LinkText(const Link& link)
{
    std::string s = " link " + std::to_string(link.from) + " " + std::to_string(link.output);
    if (link.via) s += " via " + std::to_string(link.via);
    return s + "\n";
}

std::string FrameColorText(uint32_t color)
{
    if (!color) return "-";
    char hex[7];
    std::snprintf(hex, sizeof(hex), "%06x", static_cast<unsigned>(color & 0xffffff));
    return hex;
}

bool ParseFrameColor(const std::string& text, uint32_t* color)
{
    if (text == "-") {
        *color = 0;
        return true;
    }
    uint32_t rgb = 0;
    if (text.size() != 6 || !ParseInt(text, &rgb, 16)) return false;
    *color = 0x1000000 | rgb;
    return true;
}

std::string MacroWord(MacroKind kind) { return MacroDefFor(kind).settingWord; }

std::string WriteBody(const Graph& g, bool top);

std::string WriteGroup(const UserGroup& u)
{
    std::string s = "group " + u.name + " 0\n";
    for (const InputDef& i : u.params) {
        const bool none = i.type == Type::Geometry || i.type == Type::Layer;  // no value of its own
        const std::string value = none ? "" : ValueText(i.dflt);
        s += "gparam " + i.name + " " + TypeWord(i.type) + " " + (i.structural ? "1" : "0") + " " + (i.field ? "1" : "0") +
             " " + (value.empty() ? "-" : value) + "\n";
        if (!i.choices.empty() || i.softMin != 0 || i.softMax != 100)
            s += "gpui " + i.name + " " + Num(i.softMin) + " " + Num(i.softMax) + " " + Quote(i.choices) + "\n";
        if (!i.label.empty()) s += "gplabel " + i.name + " " + Quote(i.label) + "\n";
    }
    if (u.body) s += WriteBody(*u.body, false);
    s += "gresult " + std::to_string(u.result) + "\n";
    return s + "end\n";
}

std::string WriteBody(const Graph& g, bool top)
{
    std::string s;
    if (top) {
        s = "DupliX graph " + std::to_string(kFormatVersion) + "\n";
        s += "revision " + std::to_string(g.revision) + "\n";
    }
    s += "nextid " + std::to_string(g.nextId) + "\n";
    if (top)
        for (const UserGroup& u : g.groups) s += WriteGroup(u);
    for (MacroKind kind : kMacroKinds) {
        const MacroDef& def = MacroDefFor(kind);
        const MacroSetting* ms = MacroSettings(g, kind);
        for (int k = 0; k < def.count; k++) {
            const MacroSetting& m = ms[k];
            if (m.name.empty() && m.sliderMin == 0 && m.sliderMax == 100) continue;
            s += MacroWord(kind) + " " + std::to_string(k + 1) + " " + Num(m.sliderMin) + " " + Num(m.sliderMax);
            if (!m.name.empty()) s += " " + m.name;
            s += "\n";
        }
    }
    for (const Node& n : g.nodes) {
        const std::string id = std::to_string(n.id);
        s += "node " + id + " " + n.type + " " + Num(n.x) + " " + Num(n.y);
        if (n.setting) s += " setting=" + std::to_string(n.setting);
        if (!n.level.empty()) s += " level=" + n.level;
        const bool math = IsMathFamily(n.type);
        if (math) s += " op=" + n.text;
        if (n.fan) s += " form=fan";
        if (n.owner) s += " owner=" + std::to_string(n.owner) + " lane=" + std::to_string(n.lane);
        s += "\n";
        for (const InputSlot& in : n.inputs) {
            const std::string head = "in " + id + " " + in.name;
            // a Set Attributes row: its place in the order and on / off first (D56; its value follows as any input's)
            if (n.type == "set_attr" && IsAttrRow(in.name)) s += head + " row" + (in.off ? " off" : "") + "\n";
            if (in.link.from) {
                s += head + LinkText(in.link);
                continue;
            }
            if (!in.expr.empty()) {
                s += head + " expr " + Quote(in.expr) + "\n";
            } else {
                const std::string v = ValueText(in.value);
                if (!v.empty()) s += head + " const " + v + "\n";
            }
            for (int a = 0; a < 3; a++)  // a vector input's wired components
                if (in.part[a].from) s += head + "." + char('x' + a) + LinkText(in.part[a]);
        }
        for (const std::string& u : n.unknownInputs) s += "in " + id + " " + u + "\n";
        if (!n.text.empty() && !math) s += "text " + id + " " + Quote(n.text) + "\n";
        if (!n.label.empty()) s += "label " + id + " " + Quote(n.label) + "\n";
    }
    for (const Node& n : g.nodes)
        for (size_t lane = 0; lane < n.results.size(); ++lane)
            s += "result " + std::to_string(n.id) + " " + std::to_string(lane) + " " + std::to_string(n.results[lane]) + "\n";
    for (const Reroute& r : g.reroutes) {
        s += "reroute " + std::to_string(r.id) + " " + Num(r.x) + " " + Num(r.y);
        if (r.toNode) s += " input " + std::to_string(r.toNode) + " " + r.toInput;
        else if (r.fromReroute) s += " reroute " + std::to_string(r.fromReroute);
        else s += " node " + std::to_string(r.fromNode) + " " + std::to_string(r.fromOutput);
        if (r.openEnd) s += " open";
        s += "\n";
    }
    for (const Frame& f : g.frames) {
        const std::string id = std::to_string(f.id);
        s += "frame " + id + " " + std::to_string(f.parent) + " " + FrameColorText(f.color) + " " + Quote(f.name) + "\n";
        for (uint32_t node : f.nodes) s += "fnode " + id + " " + std::to_string(node) + "\n";
        for (uint32_t reroute : f.reroutes) s += "freroute " + id + " " + std::to_string(reroute) + "\n";
    }
    for (const std::string& l : g.unknownLines) s += l + "\n";
    return s;
}

const MacroDef* MacroDefByWord(const std::string& word)
{
    for (MacroKind kind : kMacroKinds)
        if (word == MacroDefFor(kind).settingWord) return &MacroDefFor(kind);
    return nullptr;
}

// Reads lines [pos, until a top-level `end` or the end) into g. A group block reads its own lines and returns at its
// `end`. False on a statement this build knows but cannot read (design 06: an invalid value is not skipped).
bool ReadLines(const std::vector<std::string>& lines, size_t& pos, Graph& g, bool inGroup, UserGroup* group);

bool ReadGroup(const std::vector<std::string>& lines, size_t& pos, Graph& g, const std::string& name)
{
    UserGroup u;
    u.name = name;
    auto body = std::make_shared<Graph>();
    body->groups = g.groups;  // the groups before it
    if (!ReadLines(lines, pos, *body, true, &u)) return false;
    u.body = body;
    u.def = UserGroupDef(u);
    if (FindDef(u.name) || FindUserGroup(g, u.name)) return false;
    g.groups.push_back(std::move(u));
    return true;
}

bool ReadIn(const std::string& line, Graph& g, bool* known)
{
    std::string rest;
    const auto t = Words(line, 3, &rest);  // in <node> <input> <rest>
    uint32_t id = 0;
    Node* n = t.size() == 3 && ParseInt(t[1], &id) ? g.Find(id) : nullptr;
    if (!n) {
        *known = false;
        return true;
    }
    std::string base = t[2];
    int axis = -1;
    const bool part = PartName(t[2], &base, &axis) && n->In(base);
    InputSlot* slot = n->In(part ? base : t[2]);
    if (!slot && n->type == "expr" && !part) {  // an Expression's inputs are its formula's names (plan F1)
        InputSlot made;
        made.name = t[2];
        made.value = Value::F(0);
        n->inputs.push_back(made);
        slot = &n->inputs.back();
    }
    if (!slot && n->type == "set_attr" && IsAttrRow(t[2]) && !part) {  // a Set Attributes row (D56), in the lines' order
        InputSlot made;
        made.name = t[2];
        if (const InputDef* d = InputDefOf(g, *n, made.name)) made.value = d->dflt;
        n->inputs.push_back(made);
        slot = &n->inputs.back();
    }
    if (!slot) {  // an input this build does not know: kept as written
        std::string after;
        Words(line, 2, &after);
        n->unknownInputs.push_back(after);
        return true;
    }
    std::string kindRest;
    const auto k = Words(rest, 1, &kindRest);
    if (k.empty()) return false;
    if (k[0] == "link") {
        const auto w = Words(kindRest);
        Link link;
        if (w.size() != 2 && !(w.size() == 4 && w[2] == "via")) return false;
        if (!ParseInt(w[0], &link.from) || !ParseInt(w[1], &link.output)) return false;
        if (w.size() == 4 && !ParseInt(w[3], &link.via)) return false;
        if (part) slot->part[axis] = link;
        else slot->link = link;
        return true;
    }
    if (part) return false;
    if (k[0] == "row" && IsAttrRow(slot->name)) {
        slot->off = kindRest == "off";
        return kindRest.empty() || kindRest == "off";
    }
    if (k[0] == "expr") return Unquote(kindRest, &slot->expr);
    if (k[0] == "const") {
        const InputDef* def = InputDefOf(g, *n, slot->name);
        Type to = def ? def->type : Type::Any;
        if (const Type m = MathInputType(g, *n, static_cast<int>(slot - n->inputs.data())); m != Type::Any) to = m;
        return ValueFor(kindRest, to, &slot->value);
    }
    return false;
}

bool ReadLines(const std::vector<std::string>& lines, size_t& pos, Graph& g, bool inGroup, UserGroup* group)
{
    struct Result {
        uint32_t container;
        size_t lane;
        uint32_t node;
    };
    std::vector<Result> results;
    bool ended = !inGroup;
    while (pos < lines.size()) {
        const std::string& line = lines[pos++];
        if (line.empty()) continue;
        std::string rest;
        auto t = Words(line);
        if (t.empty()) continue;
        const std::string w = t[0];
        bool known = true;
        if (w == "end" && inGroup) {
            ended = true;
            break;
        } else if (w == "group" && t.size() == 3 && !inGroup) {
            if (!ReadGroup(lines, pos, g, t[1])) return false;
        } else if (w == "gparam" && inGroup && t.size() >= 6) {
            t = Words(line, 5, &rest);
            InputDef in;
            in.name = t[1], in.type = WordType(t[2]), in.structural = t[3] == "1", in.field = t[4] == "1";
            if (rest != "-" && !ValueFor(rest, in.type, &in.dflt)) return false;
            if (rest == "-") in.dflt.type = in.type;
            group->params.push_back(in);
        } else if ((w == "gpui" && inGroup && t.size() >= 5) || (w == "gplabel" && inGroup && t.size() >= 3)) {
            // a parameter's slider range and choices, its label (06)
            t = Words(line, w == "gpui" ? 4 : 2, &rest);
            InputDef* in = nullptr;
            for (InputDef& p : group->params)
                if (p.name == t[1]) in = &p;
            if (in && w == "gpui") known = ParseNum(t[2], &in->softMin) && ParseNum(t[3], &in->softMax) && Unquote(rest, &in->choices);
            else if (in) known = Unquote(rest, &in->label);
            else known = false;
        } else if (w == "gresult" && inGroup && t.size() == 2) {
            if (!ParseInt(t[1], &group->result)) return false;
        } else if (w == "revision" && t.size() == 2) {
            known = ParseInt(t[1], &g.revision);
        } else if (w == "nextid" && t.size() == 2) {
            known = ParseInt(t[1], &g.nextId);
        } else if (const MacroDef* def = MacroDefByWord(w); def && t.size() >= 4) {
            t = Words(line, 4, &rest);
            int k = 0;
            double lo = 0, hi = 0;
            if (ParseInt(t[1], &k) && k >= 1 && k <= def->count && ParseNum(t[2], &lo) && ParseNum(t[3], &hi))
                MacroSettings(g, def->kind)[k - 1] = {rest, lo, hi};
            else known = false;
        } else if (w == "node" && t.size() >= 5) {
            Node n;
            n.type = t[2];
            if (!ParseInt(t[1], &n.id) || !n.id || g.Find(n.id) || !ParseNum(t[3], &n.x) || !ParseNum(t[4], &n.y))
                return false;
            bool hasOwner = false, hasLane = false;
            for (size_t k = 5; k < t.size(); k++) {
                const std::string& o = t[k];
                bool ok = true;
                if (o.rfind("op=", 0) == 0 && IsMathFamily(n.type)) n.text = o.substr(3);
                else if (o.rfind("setting=", 0) == 0) ok = ParseInt(o.substr(8), &n.setting);
                else if (o.rfind("level=", 0) == 0) n.level = o.substr(6);
                else if (o == "form=fan") n.fan = true;
                else if (o.rfind("owner=", 0) == 0) ok = hasOwner = ParseInt(o.substr(6), &n.owner);
                else if (o.rfind("lane=", 0) == 0) ok = hasLane = ParseInt(o.substr(5), &n.lane);
                else ok = false;
                if (!ok) return false;
            }
            if (hasOwner != hasLane || (hasOwner && (!n.owner || n.lane < 0))) return false;
            // the inputs at their defaults, then the `in` statements
            g.nodes.push_back(n);
            Node& added = g.nodes.back();
            for (const InputDef& i : InputsOf(g, added)) {
                InputSlot s;
                s.name = i.name;
                s.value = i.dflt;
        if (i.type == Type::Geometry || i.type == Type::Layer) s.value.type = i.type;  // no value of its own
                const Type type = MathInputType(g, added, static_cast<int>(added.inputs.size()));
                if (type != Type::Any) s.value.type = type;
                added.inputs.push_back(s);
            }
        } else if (w == "in" && t.size() >= 4) {
            if (!ReadIn(line, g, &known)) return false;
        } else if ((w == "text" || w == "label") && t.size() >= 3) {
            t = Words(line, 2, &rest);
            uint32_t id = 0;
            Node* n = ParseInt(t[1], &id) ? g.Find(id) : nullptr;
            if (!n) known = false;
            else if (!Unquote(rest, w == "text" ? &n->text : &n->label)) return false;
        } else if (w == "result" && t.size() == 4) {
            Result r;
            if (!ParseInt(t[1], &r.container) || !ParseInt(t[2], &r.lane) || !ParseInt(t[3], &r.node)) return false;
            results.push_back(r);
        } else if (w == "reroute" && t.size() >= 6) {
            Reroute r;
            known = ParseInt(t[1], &r.id) && r.id && !g.FindReroute(r.id) && ParseNum(t[2], &r.x) && ParseNum(t[3], &r.y);
            if (t[4] == "input") {
                known = known && t.size() >= 7 && ParseInt(t[5], &r.toNode) && r.toNode;
                if (known) r.toInput = t[6];
            } else if (t[4] == "reroute") {
                known = known && ParseInt(t[5], &r.fromReroute);
                r.openEnd = t.size() >= 7 && t[6] == "open";
            } else {
                known = known && t[4] == "node" && t.size() >= 7 && ParseInt(t[5], &r.fromNode) && ParseInt(t[6], &r.fromOutput);
                r.openEnd = t.size() >= 8 && t[7] == "open";
            }
            if (known) g.reroutes.push_back(std::move(r));
        } else if (w == "frame" && t.size() >= 5) {
            Frame f;
            t = Words(line, 4, &rest);
            known = ParseInt(t[1], &f.id) && f.id && !g.FindFrame(f.id) && ParseInt(t[2], &f.parent) &&
                    ParseFrameColor(t[3], &f.color) && Unquote(rest, &f.name);
            if (known) g.frames.push_back(std::move(f));
        } else if ((w == "fnode" || w == "freroute") && t.size() == 3) {
            uint32_t id = 0, member = 0;
            Frame* f = ParseInt(t[1], &id) ? g.FindFrame(id) : nullptr;
            if (f && ParseInt(t[2], &member)) (w == "fnode" ? f->nodes : f->reroutes).push_back(member);
            else known = false;
        } else {
            known = false;
        }
        if (!known) g.unknownLines.push_back(line);
    }
    if (!ended) return false;
    for (const Result& r : results) {
        Node* c = g.Find(r.container);
        if (!c || r.lane > 4096) return false;
        if (c->results.size() <= r.lane) c->results.resize(r.lane + 1, 0);
        c->results[r.lane] = r.node && g.Find(r.node) ? r.node : 0;
    }
    // a node inside a container that is not there
    // an owner that is not a container, or an owner chain that does not end (final review I6)
    for (const Node& n : g.nodes) {
        const Node* x = &n;
        for (size_t steps = 0; x->owner; ++steps) {
            const Node* c = g.Find(x->owner);
            if (!c || steps >= g.nodes.size() || (c->type != "map" && c->type != "iterate" && c->type != "merge")) return false;
            x = c;
        }
    }
    // wires from nodes that are not there are dropped
    for (Node& n : g.nodes)
        for (InputSlot& s : n.inputs) {
            if (s.link.from && !g.Find(s.link.from)) s.link = {};
            for (Link& p : s.part)
                if (p.from && !g.Find(p.from)) p = {};
        }
    for (const Node& n : g.nodes)
        if (n.id >= g.nextId) g.nextId = n.id + 1;
    for (const Frame& f : g.frames)
        if (f.id >= g.nextId) g.nextId = f.id + 1;
    for (const Reroute& r : g.reroutes)
        if (r.id >= g.nextId) g.nextId = r.id + 1;
    TidyViewParts(g);  // what a stored file points at that is not there (the old core's load did the same)
    return true;
}

}  // namespace

std::string Serialize(const Graph& g) { return WriteBody(g, true); }

bool Parse(const std::string& text, Graph* out, std::string* error)
{
    std::vector<std::string> lines;
    for (size_t at = 0; at <= text.size();) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(at, e - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        at = e + 1;
    }
    const auto fields = Words(lines.empty() ? std::string() : lines[0]);
    int version = 0;
    if (fields.size() != 3 || fields[0] != "DupliX" || fields[1] != "graph" || !ParseInt(fields[2], &version)) {
        if (error) *error = "not a DupliX graph";
        return false;
    }
    if (version != kFormatVersion) {
        if (error) *error = "unsupported graph version: " + std::to_string(version);
        return false;
    }
    Graph graph;
    size_t pos = 1;
    if (!ReadLines(lines, pos, graph, false, nullptr)) {
        if (error) *error = "invalid graph data (line " + std::to_string(pos) + ")";
        return false;
    }
    *out = std::move(graph);
    return true;
}

}  // namespace dx5
