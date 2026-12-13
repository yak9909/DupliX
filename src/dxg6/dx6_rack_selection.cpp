// DupliX 2 (design 08 "Selection"; plan F4c): a unit's Selection as condition rows. The rows are its `selection`
// formula in a fixed shape (in the new core a formula in an input is no node: D45-25).
#include <cctype>
#include <charconv>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>

#include "dxg6/edit.h"
#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"
#include "dxg6/rack2.h"
#include "dxg6/rack_internal.h"

namespace dx5 {

using namespace rackx;

namespace {

bool Bin(const Expr* e, const char* op) { return e && e->kind == Expr::Binary && e->text == op; }
bool Not(const Expr* e) { return e && e->kind == Expr::Unary && e->text == "!"; }
const Expr* A(const Expr* e) { return e->args[0].get(); }
const Expr* B(const Expr* e) { return e->args[1].get(); }
bool IsAttr(const Expr* e, const char* name) { return e && e->kind == Expr::Attr && e->text == name; }

bool ConstNum(const Expr* e, double* v)
{
    Value x;
    if (!e || !EvalConst(*e, &x) || (x.type != Type::Int && x.type != Type::Float)) return false;
    *v = AsFloat(x);
    return true;
}
bool ConstInt(const Expr* e, int* v)
{
    double d = 0;
    if (!ConstNum(e, &d) || d != std::floor(d) || std::fabs(d) > 1e9) return false;
    *v = (int)d;
    return true;
}
// a code index (from 0) shown as a copy number (from 1)
bool CopyNumber(const Expr* e, int* number)
{
    int i = 0;
    if (!ConstInt(e, &i) || i < 0 || i >= std::numeric_limits<int>::max()) return false;
    *number = i + 1;
    return true;
}

// one item of an Index row
bool IndexItem(const Expr* e, std::string* item)
{
    int k = 0, lo = 0, hi = 0;
    if (Bin(e, "==") && IsAttr(A(e), "index") && CopyNumber(B(e), &k)) {
        *item = std::to_string(k);
        return true;
    }
    if (!Bin(e, "&&")) return false;
    const Expr* a = A(e);
    const Expr* b = B(e);
    if (!Bin(a, ">=") || !Bin(b, "<=") || !IsAttr(A(a), "index") || !IsAttr(A(b), "index") || !CopyNumber(B(a), &lo) ||
        !CopyNumber(B(b), &hi) || lo > hi)  // a range it could not write back is no row (final review of plan F4c, I2)
        return false;
    *item = std::to_string(lo) + "-" + std::to_string(hi);
    return true;
}
// the items joined by ||, folded from the left
bool IndexTree(const Expr* e, std::string* items)
{
    std::string item;
    if (IndexItem(e, &item)) {
        *items = item;
        return true;
    }
    if (!Bin(e, "||")) return false;
    std::string left;
    if (!IndexTree(A(e), &left) || !IndexItem(B(e), &item)) return false;
    *items = left + ", " + item;
    return true;
}

// a condition with no ! around it
bool Condition(const Expr* e, SelRow* r)
{
    if (!e) return false;
    SelRow x;
    if (IndexTree(e, &x.indices)) {
        x.kind = SelKind::Index;
        *r = x;
        return true;
    }
    if (Bin(e, "==")) {  // Every
        const Expr* m = A(e);
        if (Bin(m, "%") && IsAttr(A(m), "index") && ConstInt(B(m), &x.every) && x.every >= 1 && CopyNumber(B(e), &x.start)) {
            x.kind = SelKind::Every;
            *r = x;
            return true;
        }
        return false;
    }
    if (Bin(e, "<")) {  // Random
        const Expr* c = A(e);
        double p = 0;
        if (!c || c->kind != Expr::Call || c->text != "random" || !c->args.empty() || !ConstNum(B(e), &p)) return false;
        for (const auto& a : c->named)
            if (a.first != "seed" || !ConstInt(a.second.get(), &x.seed) || x.seed < 0) return false;
        x.kind = SelKind::Random, x.percent = std::round(p * 100 * 1e9) / 1e9;
        *r = x;
        return true;
    }
    if (Bin(e, "&&")) {  // Position
        const Expr* a = A(e);
        const Expr* b = B(e);
        // @position.y is the member y of @position
        auto axisOf = [](const Expr* m) {
            if (!m || m->kind != Expr::Member || m->text.size() != 1 || m->text[0] < 'x' || m->text[0] > 'z' ||
                !IsAttr(m->args[0].get(), "position"))
                return -1;
            return m->text[0] - 'x';
        };
        if (!Bin(a, ">=") || !Bin(b, "<=")) return false;
        const int axis = axisOf(A(a));
        if (axis < 0 || axisOf(A(b)) != axis || !ConstNum(B(a), &x.lo) || !ConstNum(B(b), &x.hi)) return false;
        x.kind = SelKind::Position, x.axis = axis;
        *r = x;
        return true;
    }
    return false;
}
// a condition, with ! around it for Invert
bool Row(const Expr* e, SelRow* r)
{
    if (Condition(e, r)) return true;
    if (Not(e) && Condition(A(e), r)) {
        r->invert = true;
        return true;
    }
    return false;
}
// the rows, folded from the left
bool Rows(const Expr* e, std::vector<SelRow>* rows)
{
    SelRow r;
    if (Row(e, &r)) {
        rows->push_back(r);
        return true;
    }
    const bool orNode = Bin(e, "||"), andNode = Bin(e, "&&");
    if (!orNode && !andNode) return false;
    if (!Rows(A(e), rows)) return false;
    const Expr* b = B(e);
    if (andNode && Not(b) && Row(A(b), &r)) r.mode = SelMode::Subtract;
    else if (Row(b, &r)) r.mode = orNode ? SelMode::Add : SelMode::Intersect;
    else return false;
    rows->push_back(r);
    return true;
}

// math nodes folded into a formula are written as calls (compare_eq(a, b)): back into the operators the fixed shape is
// written with
void Operators(std::unique_ptr<Expr>& e)
{
    for (auto& a : e->args) Operators(a);
    for (auto& a : e->named) Operators(a.second);
    if (e->kind != Expr::Call || !e->named.empty()) return;
    static const std::pair<const char*, const char*> binary[] = {
        {"compare_eq", "=="}, {"compare_ne", "!="}, {"compare_lt", "<"},     {"compare_le", "<="}, {"compare_gt", ">"},
        {"compare_ge", ">="}, {"boolmath_and", "&&"}, {"boolmath_or", "||"}, {"math_mod", "%"}};
    for (const auto& [name, op] : binary)
        if (e->text == name && e->args.size() == 2) {
            e->kind = Expr::Binary, e->text = op;
            return;
        }
    if (e->text == "boolmath_not" && e->args.size() == 1) e->kind = Expr::Unary, e->text = "!";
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

// one row's condition as code, parenthesised (false: it cannot be written)
bool ConditionText(const SelRow& r, std::string* out)
{
    std::string c;
    switch (r.kind) {
    case SelKind::Index: {
        std::vector<std::pair<int, int>> items;
        if (!IndexItems(r.indices, &items)) return false;
        for (const auto& [lo, hi] : items) {
            const std::string it = lo == hi ? "(@index == " + std::to_string(lo - 1) + ")"
                                            : "(@index >= " + std::to_string(lo - 1) + " && @index <= " + std::to_string(hi - 1) + ")";
            c = c.empty() ? it : "(" + c + " || " + it + ")";
        }
        break;
    }
    case SelKind::Every:
        if (r.every < 1 || r.start < 1) return false;
        c = "(@index % " + std::to_string(r.every) + " == " + std::to_string(r.start - 1) + ")";
        break;
    case SelKind::Random:
        if (r.seed < 0 || !std::isfinite(r.percent)) return false;
        c = "(random(" + (r.seed ? "seed: " + std::to_string(r.seed) : std::string()) + ") < " + Num(CleanFloat(r.percent / 100)) + ")";
        break;
    case SelKind::Position: {
        if (r.axis < 0 || r.axis > 2 || !std::isfinite(r.lo) || !std::isfinite(r.hi)) return false;
        const std::string a = std::string("@position.") + char('x' + r.axis);
        c = "(" + a + " >= " + Num(r.lo) + " && " + a + " <= " + Num(r.hi) + ")";
        break;
    }
    }
    *out = r.invert ? "(!" + c + ")" : c;
    return true;
}

// the rows as the formula's fixed form ("true" for none); false: a row cannot be written
bool SelectionText(const SelectionSpec& spec, std::string* out)
{
    std::string acc;
    for (size_t i = 0; i < spec.rows.size(); i++) {
        const SelRow& r = spec.rows[i];
        std::string c;
        if (!ConditionText(r, &c)) return false;
        if (i == 0) acc = c;
        else if (r.mode == SelMode::Add) acc = "(" + acc + " || " + c + ")";
        else if (r.mode == SelMode::Intersect) acc = "(" + acc + " && " + c + ")";
        else acc = "(" + acc + " && !" + c + ")";
    }
    if (acc.empty()) {
        *out = "true";
        return true;
    }
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(acc, &e, &d)) return false;
    *out = PrintExpr(*e);
    return true;
}

std::string Lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// does the unit write each copy of the map it is in (every unit from the chain's head down to it does)?
bool WritesEachCopy(const Graph& g, const Node& n)
{
    std::vector<const Node*> up;  // n and above, in its chain
    for (const Node* x = &n; x && x->owner == n.owner && x->lane == n.lane && up.size() <= g.nodes.size();) {
        up.push_back(x);
        const uint32_t u = Up(g, *x);
        x = u ? g.Find(u) : nullptr;
    }
    for (const Node* x : up)
        if (!EachCopyIn(g, x->type)) return false;
    return true;
}

std::string MapNoun(const Graph& g, const Node& map)
{
    const std::string l = RackLevelLabel(g, map.id);
    return l.empty() ? "copy" : Lower(l);
}

// the named value a unit's Selection is (its Expression node in the drawn body), or null
const Node* NamedValue(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    if (!n || !n->In("selection")) return nullptr;
    const std::string code = InputCode(g, node, "selection");
    for (const Node& x : g.nodes)
        if (x.type == "expr" && !x.owner && x.text.size() > code.size() && x.text.compare(0, code.size() + 3, code + " = ") == 0)
            return &x;
    return nullptr;
}
std::string ValueName(const Node& e) { return e.text.substr(0, e.text.find(' ')); }
std::string ValueFormula(const Node& e)
{
    const size_t eq = e.text.find(" = ");
    return eq == std::string::npos ? "" : e.text.substr(eq + 3);
}
// how many units' Selection is this value
int Readers(const Graph& g, const Node& e)
{
    int k = 0;
    for (const Node& n : g.nodes)
        k += n.In("selection") && NamedValue(g, n.id) == &e;
    return k;
}

// how many places read this value: wires from its node, and its name in input formulas and other values' formulas
int NameUses(const Graph& g, const Node& e)
{
    const std::string name = ValueName(e);
    std::function<int(const Expr&)> count = [&](const Expr& x) {
        int k = x.kind == Expr::Name && x.text == name;
        for (const auto& a : x.args) k += count(*a);
        for (const auto& a : x.named) k += count(*a.second);
        for (const auto& a : x.sets) k += count(*a.second);
        return k;
    };
    auto in = [&](const std::string& text) {
        std::unique_ptr<Expr> x;
        Diag d;
        return !text.empty() && ParseExpr(text, &x, &d) ? count(*x) : 0;
    };
    int k = 0;
    for (const Node& n : g.nodes) {
        for (const InputSlot& s : n.inputs) {
            k += s.link.from == e.id;
            for (const Link& l : s.part) k += l.from == e.id;
            k += in(s.expr);
        }
        if (n.type == "expr" && &n != &e) k += in(ValueFormula(n));
    }
    return k;
}

}  // namespace

SelectionSpec ReadSelection(const Graph& g, uint32_t node)
{
    SelectionSpec s;
    const Node* n = g.Find(node);
    if (!n || !n->In("selection")) return s;
    const Node* named = NamedValue(g, node);
    const std::string code = named ? ValueFormula(*named) : InputCode(g, node, "selection");
    if (code == "true") return s;
    std::unique_ptr<Expr> e;
    Diag d;
    if (ParseExpr(code, &e, &d)) Operators(e);
    if (!e || !Rows(e.get(), &s.rows)) {
        s.rows.clear();
        s.broken = true;
        s.formula = code;
    }
    return s;
}

bool WriteSelection(Graph& g, uint32_t node, const SelectionSpec& spec)
{
    const Node* n = g.Find(node);
    std::string text, why;
    if (!n || !n->In("selection") || !SelectionText(spec, &text)) return false;
    const Graph before = g;
    if (const Node* named = NamedValue(g, node); named && NameUses(g, *named) == Readers(g, *named)) {
        // a value only Selections read: every unit that reads it changes (one read anywhere else: this unit's own
        // formula instead, final review of plan F4c, I3)
        if (!SetFormula(g, named->id, ValueName(*named) + " = " + text, &why)) {
            g = before;
            return false;
        }
        return true;
    }
    if (!SetConstText(g, node, "selection", text, &why)) {
        g = before;
        return false;
    }
    return true;
}

std::string SelectionNoun(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    if (!n) return "copy";
    if (n->type == "map") return MapNoun(g, *n);
    const Node* cur = n;
    for (size_t steps = 0; cur && steps <= 2 * g.nodes.size() + 2; ++steps) {
        if (const uint32_t up = Up(g, *cur)) {
            const Node* x = g.Find(up);
            if (!x || x->type == "flatten" || x->type == "merge" || x->type == "map" || x->type == "iterate") {
                if (x && DepthOfNode(g, *x) != 0) return "copy";
                if (!x || x->type == "flatten") return "copy";
                cur = x;
                continue;
            }
            if (DepthOfNode(g, *x) > 0) return Lower(Title(g, *x));
            cur = x;
            continue;
        }
        if (!cur->owner) break;
        const Node* c = g.Find(cur->owner);
        if (c && c->type == "map") return WritesEachCopy(g, *n) && n->owner == c->id ? MapNoun(g, *c) : "copy";
        cur = c;  // a merge's lane or an iterate's chain: on from what the container receives
    }
    return "copy";
}

std::string SelectionSummary(const Graph& g, uint32_t node)
{
    const SelectionSpec s = ReadSelection(g, node);
    if (s.broken) return "\xC6\x92 " + s.formula;
    if (s.rows.empty()) return "All";
    const std::string noun = SelectionNoun(g, node);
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

int SelectionShared(const Graph& g, uint32_t node)
{
    const Node* named = NamedValue(g, node);
    auto shared = [&](const Node& e) {
        const int r = Readers(g, e);
        return r >= 2 && NameUses(g, e) == r;  // read elsewhere too: each unit edits its own formula
    };
    if (!named || !shared(*named)) return 0;
    int k = 1;
    for (const Node& x : g.nodes)
        if (x.type == "expr" && !x.owner && x.id < named->id && shared(x)) k++;
    return k;
}

bool MakeSeparate(Graph& g, uint32_t node)
{
    if (!SelectionShared(g, node)) return false;
    const std::string formula = ValueFormula(*NamedValue(g, node));
    const Graph before = g;
    std::string why;
    if (!SetConstText(g, node, "selection", formula, &why)) {
        g = before;
        return false;
    }
    return true;
}

}  // namespace dx5
