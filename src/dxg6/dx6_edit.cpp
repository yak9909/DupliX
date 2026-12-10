// DupliX 2 (plan F1): the editor's operations on the new core (from src/dxg5/dx5_edit.cpp, without keys, salts and
// Set Block bodies: nodes are ids in containers, inputs may hold formulas).
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <set>

#include "dxg6/edit.h"
#include "dxg6/lang.h"

namespace dx5 {

namespace {

// an Expression node's statement name ("a" of "a = x * 2")
std::string ExprName(const Node& n) { return n.type == "expr" ? n.text.substr(0, n.text.find(' ')) : std::string(); }

// what an Expression's formula reads and gives: its inputs (unknown names and macros, in the written order) and its
// outputs' names
struct FormulaSockets {
    bool ok = false;
    Diag error;
    std::string name;
    std::vector<std::string> inputs, outputs;
};

FormulaSockets ReadFormula(const Graph& g, uint32_t self, const std::string& text)
{
    FormulaSockets s;
    Program p;
    if (!ParseProgram(text + ";", &p, &s.error)) return s;
    if (p.stmts.size() != 1 || p.stmts[0].kind != Stmt::Value) {
        s.error.msg = "write one statement: name = formula";
        return s;
    }
    const Stmt& st = p.stmts[0];
    s.name = st.name;
    // the names something else gives: other value statements, the built-in values (05 "名前の解き方")
    std::set<std::string> known = {"true", "false", "time", "random_seed", "origin"};
    for (const Node& n : g.nodes)
        if (n.type == "expr" && n.id != self) known.insert(ExprName(n));
    std::function<void(const Expr&)> walk = [&](const Expr& x) {
        if (x.kind == Expr::Name && !known.count(x.text) &&
            std::find(s.inputs.begin(), s.inputs.end(), x.text) == s.inputs.end())
            s.inputs.push_back(x.text);
        for (const auto& a : x.args) walk(*a);
        for (const auto& a : x.named) walk(*a.second);
    };
    walk(*st.value);
    if (st.value->kind == Expr::Tuple)
        for (const auto& part : st.value->named) s.outputs.push_back(part.first);
    else
        s.outputs.push_back("value");
    s.ok = true;
    return s;
}

// the nearest Macro node of macro k+1 that no input is wired from
uint32_t FindOrphanMacroNode(const Graph& g, const Node& expr, MacroKind kind, int k)
{
    std::set<uint32_t> connected;
    for (const Node& n : g.nodes)
        for (const InputSlot& in : n.inputs)
            for (const Link& link : {in.link, in.part[0], in.part[1], in.part[2]})
                if (link.from) connected.insert(link.from);
    const char* type = MacroDefFor(kind).nodeType;
    uint32_t nearest = 0;
    double nearestDistance = 0;
    for (const Node& n : g.nodes) {
        if (n.type != type || n.setting != k + 1 || connected.count(n.id) || n.owner != expr.owner) continue;
        const double distance = std::hypot(n.x - expr.x, n.y - expr.y);
        if (!nearest || distance < nearestDistance) nearest = n.id, nearestDistance = distance;
    }
    return nearest;
}

InputSlot NewExprInput(const std::string& name)
{
    InputSlot x;
    x.name = name;
    x.value = Value::F(0);
    MacroKind kind;
    if (MacroName(name, &kind) && IsMacro3(kind)) Convert(Value::F(0), MacroDefFor(kind).type, &x.value);
    return x;
}

}  // namespace

// ---- Expression nodes ----

bool SetFormula(Graph& g, uint32_t exprNode, const std::string& text, std::string* why)
{
    Node* n = g.Find(exprNode);
    if (!n || n->type != "expr") {
        if (why) *why = "not an Expression node";
        return false;
    }
    const FormulaSockets s = ReadFormula(g, exprNode, text);
    if (!s.ok) {
        if (why) *why = "line " + std::to_string(s.error.pos.line) + " col " + std::to_string(s.error.pos.col) + ": " + s.error.msg;
        return false;
    }
    if (FindUserGroup(g, s.name) || FindDef(s.name)) {
        if (why) *why = "'" + s.name + "' is the name of a group or a node";
        return false;
    }
    // inputs: kept by name (their wire and value), new ones unwired, the others go; a new macro's input comes wired
    // (WireExprMacros, below)
    std::vector<InputSlot> inputs;
    for (const std::string& name : s.inputs) {
        if (const InputSlot* have = n->In(name)) inputs.push_back(*have);
        else if (!MacroName(name)) inputs.push_back(NewExprInput(name));
    }
    // the wires follow the output names that stay
    std::vector<int> outputMap;
    for (const OutputDef& out : OutputsOf(g, *n)) {
        const auto it = std::find(s.outputs.begin(), s.outputs.end(), out.name);
        outputMap.push_back(it == s.outputs.end() ? -1 : (int)(it - s.outputs.begin()));
    }
    n->inputs = std::move(inputs);
    n->text = text;
    WireExprMacros(g, exprNode);
    auto remapOutput = [&](Link& link) {
        if (link.from != exprNode) return;
        const int output = link.output >= 0 && link.output < (int)outputMap.size() ? outputMap[link.output] : -1;
        if (output < 0) link = {};
        else link.output = output;
    };
    for (Node& m : g.nodes)
        for (InputSlot& in : m.inputs) {
            remapOutput(in.link);
            for (Link& part : in.part) remapOutput(part);
        }
    return true;
}

bool WireExprMacros(Graph& g, uint32_t exprNode)
{
    const Node* n = g.Find(exprNode);
    if (!n || n->type != "expr") return false;
    const FormulaSockets fs = ReadFormula(g, exprNode, n->text);
    if (!fs.ok) return false;
    bool changed = false;
    int row = 0;
    for (const std::string& name : fs.inputs) {
        MacroKind kind;
        int k = 0;
        n = g.Find(exprNode);
        if (!MacroName(name, &kind, &k) || n->In(name)) continue;
        uint32_t m = FindOrphanMacroNode(g, *n, kind, k);
        if (!m) {
            const double x = n->x - 200, y = n->y + 50.0 * row;
            const uint32_t owner = n->owner;
            const int lane = n->lane;
            m = PlaceMacroNodeK(g, kind, k, x, y);
            if (Node* placed = g.Find(m)) placed->owner = owner, placed->lane = lane;
        }
        row++;
        Node* e = g.Find(exprNode);
        InputSlot x = NewExprInput(name);
        x.link = {m, 0};
        // in the formula's order; inputs the formula does not name are kept as they were, after them
        std::vector<InputSlot> ins;
        for (const std::string& nm : fs.inputs) {
            if (nm == name) ins.push_back(x);
            else if (const InputSlot* have = e->In(nm)) ins.push_back(*have);
        }
        for (const InputSlot& have : e->inputs)
            if (std::find(fs.inputs.begin(), fs.inputs.end(), have.name) == fs.inputs.end()) ins.push_back(have);
        e->inputs = std::move(ins);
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

// ---- macros ----

uint32_t PlaceMacroNode(Graph& g, bool isInt, int k, double x, double y)
{
    return PlaceMacroNodeK(g, ScalarMacroKind(isInt), k, x, y);
}

uint32_t PlaceMacroNodeK(Graph& g, MacroKind kind, int k, double x, double y)
{
    const MacroDef& def = MacroDefFor(kind);
    if (k < 0 || k >= def.count) return 0;
    const uint32_t id = AddNode(g, def.nodeType, x, y);
    g.Find(id)->setting = k + 1;
    return id;
}

}  // namespace dx5
