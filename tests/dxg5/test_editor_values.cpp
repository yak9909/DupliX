// The user's trial (11/30): numbers an edit makes are the decimals they stand for (no 0.09999999999999995 in the
// code, no 1e-05 anywhere), and a Macro node added from the menu takes a macro and is listed.
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

TEST(clean_float)
{
    CHECK(CleanFloat(0.1 + 0.2) == 0.3);
    CHECK(CleanFloat(0.09999999999999995) == 0.1);
    CHECK(CleanFloat(1.0 - 9 * 0.1) == 0.1);
    CHECK(CleanFloat(0.3 - 3 * 0.1) == 0);
    CHECK(CleanFloat(-1e-17) == 0 && !std::signbit(CleanFloat(-1e-17)));
    CHECK(CleanFloat(-0.0) == 0 && !std::signbit(CleanFloat(-0.0)));
    CHECK(CleanFloat(123.456) == 123.456);
    CHECK(CleanFloat(0.00001) == 0.00001);
}

TEST(num_no_exponent)
{
    CHECK(Num(0.1) == "0.1");
    CHECK(Num(0.00001) == "0.00001");
    CHECK(Num(-0.0) == "0");
    CHECK(Num(100) == "100");
    CHECK(Num(1234567.5) == "1234567.5");
    double back = 0;
    CHECK(std::sscanf(Num(1e20).c_str(), "%lf", &back) == 1 && back == 1e20);  // huge: an exponent is fine
}

TEST(set_const_is_clean)
{
    Graph g = DefaultPreset().graph;
    const Node* grid = g.FindKey("g");
    CHECK(grid != nullptr);
    if (!grid) return;
    const uint32_t id = grid->id;
    // a drag in 0.1 steps from 1.0, 9 pixels left: 1.0 - 9 * 0.1
    CHECK(SetConst(g, id, "spacing_x", 1.0 + -9 * 0.1));
    CHECK(g.Find(id)->In("spacing_x")->value.f == 0.1);
    // back to zero in 0.1 steps from 0.3
    CHECK(SetConst(g, id, "spacing_x", 0.3 + -3 * 0.1));
    CHECK(g.Find(id)->In("spacing_x")->value.f == 0);
    std::string why;
    CHECK(SetConstText(g, id, "spacing_x", "0.1 + 0.2", &why));
    CHECK(g.Find(id)->In("spacing_x")->value.f == 0.3);
    const std::string code = GraphToCode(g);
    CHECK(code.find("spacing_x: 0.3") != std::string::npos);
    CHECK(code.find("0000000") == std::string::npos && code.find("e-") == std::string::npos);
    CHECK(SetConstText(g, id, "spacing_x", "0.00001", &why));
    CHECK(GraphToCode(g).find("spacing_x: 0.00001") != std::string::npos);
}

TEST(add_macro_node_takes_a_macro)
{
    Graph g = DefaultPreset().graph;  // uses Int Macro 1, Macro 2 and 3
    const uint32_t m = AddNodeAt(g, "macro", 100, 100);
    CHECK(m != 0);
    const Node* n = m ? g.Find(m) : nullptr;
    CHECK(n && n->type == "macro" && n->setting >= 1);
    if (!n) return;
    const int k = n->setting - 1;
    CHECK(!(UsedMacros(DefaultPreset().graph) >> k & 1));  // not a macro the graph already reads
    CHECK(MacroLabel(g, false, k) == "Macro " + std::to_string(k + 1));
    CHECK(MacroNodeBits(g, false) >> k & 1);
    // listed with the used ones (it has a node), not folded under "unused"
    for (int u : UnusedNamedMacros(g, false)) CHECK(u != k);
    // a second one takes another macro
    const uint32_t m2 = AddNodeAt(g, "macro", 100, 200);
    CHECK(m2 && g.Find(m2)->setting != n->setting);
    const uint32_t i = AddNodeAt(g, "int_macro", 100, 300);
    CHECK(i && g.Find(i)->type == "int_macro" && g.Find(i)->setting >= 2);  // Int Macro 1 is the Count
}

TEST(math_ops_have_columns)
{
    for (const char* fam : {"math", "vmath", "compare", "boolmath", "rotmath"})
        for (const MathOpDef* m : MathOps(fam)) {
            CHECK(!m->label.empty() && !m->column.empty());
            if (m->label == m->op) std::printf("  no label: %s %s\n", fam, m->op.c_str());
            CHECK(m->label != m->op);
        }
}
