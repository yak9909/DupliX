// Plan F1: the editor's operations on the new core (src/dxg6/edit.h).
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/eval.h"
#include "dxg6/lang.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t FindType(const Graph& g, const std::string& type, int setting = -1)
{
    for (const Node& n : g.nodes)
        if (n.type == type && (setting < 0 || n.setting == setting)) return n.id;
    return 0;
}

int CountType(const Graph& g, const std::string& type)
{
    int k = 0;
    for (const Node& n : g.nodes) k += n.type == type;
    return k;
}

std::vector<std::string> InputNames(const Node& n)
{
    std::vector<std::string> r;
    for (const InputSlot& s : n.inputs) r.push_back(s.name);
    return r;
}

// a value statement `a` read by the body's @x: its Expression node and the graph
Graph WithValue(uint32_t* expr)
{
    Graph g = Read("a = 1;\npoints(1) |> @{ @x = a };");
    *expr = FindType(g, "expr");
    return g;
}

double FirstX(const Graph& g, const EvalContext& ctx = TestCtx())
{
    const dxg::EvalResult r = Evaluate(g, ctx);
    return r.elements.empty() ? -1e300 : r.elements[0].pos[0];
}

}  // namespace

// ---- Task 1: an Expression node's inputs ----

TEST(expr_unknown_names_become_inputs)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = x * 2 + y", &why));
    CHECK((InputNames(*g.Find(e)) == std::vector<std::string>{"x", "y"}));
    g.Find(e)->In("y")->value = Value::F(3);
    CHECK(FirstX(g) == 3);  // x 0, y 3
    CHECK(SetFormula(g, e, "a = y + 1", &why));
    CHECK((InputNames(*g.Find(e)) == std::vector<std::string>{"y"}));
    CHECK(FirstX(g) == 4);  // y kept its value
}

TEST(expr_macro_input_gets_macro_node)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * 2", &why));
    const InputSlot* in = g.Find(e)->In("m3");
    CHECK(in && in->link.from);
    const Node* m = in ? g.Find(in->link.from) : nullptr;
    CHECK(m && m->type == "macro" && m->setting == 3);
    CHECK(SetFormula(g, e, "a = m3 * 2", &why));
    CHECK(CountType(g, "macro") == 1);
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 2 ? 7.0 : 0.0; };
    CHECK(FirstX(g, ctx) == 14);
}

TEST(expr_input_shadows_builtin)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * 2", &why));
    InputSlot* in = g.Find(e)->In("m3");
    in->link = {};
    in->value = Value::F(5);
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 2 ? 7.0 : 0.0; };
    CHECK(FirstX(g, ctx) == 10);
}

TEST(expr_inputs_survive_save)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * k", &why));
    g.Find(e)->In("k")->value = Value::F(4);
    Graph back;
    CHECK(Parse(Serialize(g), &back, &why));
    const Node* n = back.Find(e);
    CHECK(n && n->unknownInputs.empty());
    CHECK(n && (InputNames(*n) == std::vector<std::string>{"m3", "k"}));
    const InputSlot* m3 = n ? n->In("m3") : nullptr;
    const InputSlot* k = n ? n->In("k") : nullptr;
    CHECK(m3 && m3->link.from == g.Find(e)->In("m3")->link.from);
    CHECK(k && k->value.f == 4);
}

TEST(expr_inputs_fold_in_code)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * p.x + k", &why));
    const uint32_t attr = AddNode(g, "attr", -300, 0);
    g.Find(attr)->text = "position";
    g.Find(e)->In("p")->link = {attr, 0};
    g.Find(e)->In("k")->value = Value::F(4);
    const std::string code = GraphToCode(g);
    CHECK(code.find("a = m3 * @position.x + 4;") != std::string::npos);
    if (code.find("a = m3 * @position.x + 4;") == std::string::npos) std::printf("  code:\n%s\n", code.c_str());
    Graph back;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(code, Graph(), &back, &errors, &notes));
    CHECK(SameGraph(g, back, &why));
    if (!why.empty()) std::printf("  why: %s\n", why.c_str());
}

TEST(expr_formula_refused_keeps_graph)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!SetFormula(g, e, "a = (", &why));
    CHECK(why.rfind("line 1 col", 0) == 0);
    CHECK(Serialize(g) == before);
}
