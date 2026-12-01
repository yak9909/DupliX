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
    CHECK(SetConst(g, id, "spacing.z", 1.0 + -9 * 0.1));
    CHECK(g.Find(id)->In("spacing")->value.v.z == 0.1);
    // back to zero in 0.1 steps from 0.3
    CHECK(SetConst(g, id, "spacing.z", 0.3 + -3 * 0.1));
    CHECK(g.Find(id)->In("spacing")->value.v.z == 0);
    std::string why;
    CHECK(SetConstText(g, id, "spacing.z", "0.1 + 0.2", &why));
    CHECK(g.Find(id)->In("spacing")->value.v.z == 0.3);
    const std::string code = GraphToCode(g);
    CHECK(code.find(", 0.3)") != std::string::npos);
    CHECK(code.find("0000000") == std::string::npos && code.find("e-") == std::string::npos);
    CHECK(SetConstText(g, id, "spacing.z", "0.00001", &why));
    CHECK(GraphToCode(g).find(", 0.00001)") != std::string::npos);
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

// a graph an older editor stored: a dragged 0.09999999999999995, a Macro node with no macro
TEST(older_graph_is_cleaned)
{
    Graph g = DefaultPreset().graph;
    const uint32_t m = AddNode(g, "macro", "", 10, 10);  // as the editor before 11/30 added it: setting 0
    CHECK(g.Find(m)->setting == 0);
    SetConst(g, g.FindKey("g")->id, "spacing.z", 50.5);
    std::string text = Serialize(g);
    const size_t at = text.find(",50.5");
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    text.replace(at, 5, ",0.09999999999999995");
    Graph back;
    CHECK(Parse(text, &back));
    CHECK(back.FindKey("g")->In("spacing")->value.v.z == 0.1);
    CHECK(GraphToCode(back).find("0000000") == std::string::npos);
    CHECK(NumberMacroNodes(back));
    const Node* n = nullptr;
    for (const Node& x : back.nodes)
        if (x.type == "macro" && x.key.rfind("macro", 0) != 0 && !(UsedMacros(DefaultPreset().graph) >> (x.setting - 1) & 1)) n = &x;
    CHECK(n && n->setting >= 1 && MacroLabel(back, false, n->setting - 1) == "Macro " + std::to_string(n->setting));
    CHECK(!NumberMacroNodes(back));  // once
}

// the Output's Copy Scale (removed 11/30) of a stored graph: the copies come out as large as before
TEST(copy_scale_migrates)
{
    const std::string old =
        "DupliX graph 2\nrevision 3\nnextid 4\nnode 1 points 0 0 p\nin 1 count const i:3\nnode 2 set_scale 200 0 s\n"
        "in 2 geometry link 1 0\nin 2 scale const v:0.8,0.8,0.8\nnode 3 output 400 0 out\nin 3 geometry link 2 0\n"
        "in 3 copy_scale const f:50\n";
    Graph g;
    CHECK(Parse(old, &g));
    CHECK(!g.OutputNode()->In("copy_scale"));
    const auto r = Evaluate(g, EvalContext{});
    CHECK(r.elements.size() == 3 && r.copyScale == 1);
    if (r.elements.size() == 3) CHECK_NEAR(r.elements[1].scale[0], 0.4, 1e-12);  // 0.8 x 50%
    // 100% and unwired: nothing added
    std::string same = old;
    same.replace(same.find("f:50"), 4, "f:100");
    Graph h;
    CHECK(Parse(same, &h) && h.nodes.size() == 3);
    // the new default: Macro 3 (a percent) into a Set Scale
    Graph d = DefaultPreset().graph;
    CHECK(MacroLabel(d, false, 2) == "Scale");
    const std::string code = GraphToCode(d);
    CHECK(code.find("set_scale(g, scale: m3") != std::string::npos);
    if (code.find("set_scale(g, scale: m3") == std::string::npos) std::printf("%s", code.c_str());
}

TEST(math_ops_have_columns)
{
    for (const char* fam : {"math", "vmath", "compare", "boolmath", "rotate"})
        for (const MathOpDef* m : MathOps(fam)) {
            CHECK(!m->label.empty() && !m->column.empty());
            if (m->label == m->op) std::printf("  no label: %s %s\n", fam, m->op.c_str());
            CHECK(m->label != m->op);
        }
}
