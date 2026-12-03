// Task 2: the graph, its stored form (version 2) and the conversion of version 1 graphs.
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang.h"
#include "graph/edit.h"
#include "graph/graph.h"
#include "test.h"

using namespace dx5;

static Graph Sample()
{
    Graph g;
    const uint32_t p = AddNode(g, "points", "pts", 10, 20);
    const uint32_t s = AddNode(g, "set_position", "", 200, 20);
    const uint32_t m = AddNode(g, "macro", "m4", 0, 120);
    const uint32_t o = AddNode(g, "output", "out", 400, 20);
    g.Find(m)->setting = 4;
    g.Find(p)->In("count")->value = Value::I(7);
    g.Find(s)->In("geometry")->link = {p, 0};
    g.Find(s)->In("position")->value = Value::V({1.5, -2, 0.1});
    g.Find(s)->In("where")->value = Value::B(false);
    g.Find(o)->In("geometry")->link = {s, 0};
    const uint32_t e = AddNode(g, "expr", "out.copy_scale", 300, 120);
    g.Find(e)->text = "m4 * 2 + 0.5";
    g.Find(e)->salt = 0x3fa1;
    g.macros[3] = {"Spread Out", -5, 500};
    g.intMacros[0] = {"Count", 1, 50};
    g.revision = 9;
    g.unknownLines.push_back("future thing 1 2 3");
    WireExprMacros(g, e);  // as an editor stores it: the formula's m4 is an input (Rack design 5)
    return g;
}

TEST(v2_roundtrip)
{
    const Graph g = Sample();
    const std::string a = Serialize(g);
    CHECK(a.rfind("DupliX graph " + std::to_string(kFormatVersion) + "\n", 0) == 0);
    Graph h;
    std::string err;
    CHECK(Parse(a, &h, &err));
    CHECK(Serialize(h) == a);
    CHECK(h.revision == 9);
    CHECK(h.macros[3].name == "Spread Out");
    CHECK(h.intMacros[0].sliderMax == 50);
    const Node* s = h.FindKey("set_position1");
    CHECK(s && s->In("position")->value.v.x == 1.5 && s->In("where")->value.b() == false);
    CHECK(h.FindKey("out.copy_scale") && h.FindKey("out.copy_scale")->text == "m4 * 2 + 0.5");
    CHECK(h.FindKey("out.copy_scale")->salt == 0x3fa1);
    CHECK(h.FindKey("m4")->setting == 4);
    CHECK(h.OutputNode() && h.OutputNode()->key == "out");
    CHECK(h.nextId == g.nextId);
    // CRLF reads the same
    std::string crlf;
    for (char c : a) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    Graph k;
    CHECK(Parse(crlf, &k, &err) && Serialize(k) == a);
}

TEST(v3_round_trip)
{
    Graph g;
    const uint32_t c = AddNode(g, "circle", "c", 0, 0);
    const uint32_t h = AddNode(g, "grid", "h", 0, 100);
    const uint32_t i = AddNode(g, "index", "i", 0, 200);
    const uint32_t s = AddNode(g, "set_position", "s", 200, 100);
    const uint32_t o = AddNode(g, "output", "out", 400, 100);
    g.Find(h)->In("elm")->link = {c, 0};
    g.Find(i)->setting = 3;
    g.Find(i)->level = "h..c";
    g.Find(s)->In("geometry")->link = {h, 0};
    g.Find(s)->level = "leaves";
    g.Find(s)->space = 1;
    g.Find(o)->In("geometry")->link = {s, 0};
    const std::string text = Serialize(g);
    CHECK(text.rfind("DupliX graph " + std::to_string(kFormatVersion) + "\n", 0) == 0);
    CHECK(text.find(" level=leaves space=world") != std::string::npos);
    Graph back;
    std::string err;
    CHECK(Parse(text, &back, &err));
    CHECK(Serialize(back) == text);
    CHECK(back.nodes.size() == g.nodes.size());
    for (const Node& n : g.nodes) {
        const Node* m = back.FindKey(n.key);
        CHECK(m != nullptr);
        if (!m) continue;
        CHECK(m->type == n.type && m->level == n.level && m->space == n.space && m->setting == n.setting && m->text == n.text);
        CHECK(m->inputs.size() == n.inputs.size());
        for (size_t k = 0; k < n.inputs.size() && k < m->inputs.size(); ++k)
            CHECK(m->inputs[k].name == n.inputs[k].name && m->inputs[k].link.from == n.inputs[k].link.from &&
                  m->inputs[k].link.output == n.inputs[k].link.output);
    }
}

TEST(v2_reads_as_before)
{
    const std::string v2 =
        "DupliX graph 2\nrevision 1\nnextid 5\nnode 1 grid 0 0 g\nin 1 cx const i:3\nin 1 cy const i:1\nin 1 sx const f:100\n"
        "node 2 set_source 0 0 s\nin 2 geometry link 1 0\nin 2 source const i:2\nnode 3 output 0 0 out\nin 3 geometry link 2 0\n";
    Graph g;
    std::string err;
    CHECK(Parse(v2, &g, &err));
    for (const Node& n : g.nodes) CHECK(n.level.empty() && n.space == 0);
    Graph again;
    CHECK(Parse(Serialize(g), &again, &err));
    const auto a = Evaluate(g, {}), b = Evaluate(again, {});
    CHECK(a.elements.size() == 3);
    CHECK(dxg::FormatElements(a) == dxg::FormatElements(b));
    for (const auto& e : a.elements) CHECK(e.source == 2);
}

TEST(v2_unknown_node_kept)
{
    const std::string text = "DupliX graph 2\nrevision 1\nnextid 6\nnode 5 wobble 10 20 w1\nin 5 amount const f:0.5\n"
                             "in 5 geo link 3 0\nnode 3 points 0 0 pts\nin 3 count const i:4\nlater 1 2\n";
    Graph g;
    std::string err;
    CHECK(Parse(text, &g, &err));
    const Node* w = g.FindKey("w1");
    CHECK(w && w->type == "wobble" && w->inputs.size() == 2);
    const std::string s = Serialize(g);
    CHECK(s.find("node 5 wobble 10 20 w1") != std::string::npos);
    CHECK(s.find("in 5 amount const f:0.5") != std::string::npos);
    CHECK(s.find("in 5 geo link 3 0") != std::string::npos);
    CHECK(s.find("later 1 2") != std::string::npos);
    Graph h;
    CHECK(!Parse("hello\n", &h, &err));
    CHECK(!Parse("", &h, &err));
}

TEST(v1_default_preset_converts)
{
    const std::string v1 = dxg::Serialize(dxg::DefaultPreset().graph);
    Graph g;
    std::string err;
    CHECK(Parse(v1, &g, &err));
    const Node* grid = g.FindKey("grid1");
    CHECK(grid && grid->type == "grid" && grid->legacyId == 1);
    const Node* out = g.FindKey("output2");
    const Node* m1 = g.FindKey("m1");
    CHECK(m1 && m1->type == "macro" && m1->setting == 1);
    CHECK(grid->In("count")->part[0].from == m1->id && grid->In("count")->part[1].from == m1->id);
    CHECK(grid->In("spacing")->part[0].from == g.FindKey("m2")->id);
    // the Output's Copy Scale (removed 11/30) is a Set Scale before it: scale * (m3 / 100)
    const Node* ss = g.FindKey("copy_scale");
    const Node* mul = g.FindKey("copy_scale_times");
    const Node* pc = g.FindKey("copy_scale_percent");
    CHECK(ss && ss->type == "set_scale" && ss->In("geometry")->link.from == grid->id);
    CHECK(out && out->type == "output" && ss && out->In("geometry")->link.from == ss->id && !out->In("copy_scale"));
    CHECK(mul && mul->type == "vmath" && mul->text == "scale" && ss && ss->In("scale")->link.from == mul->id);
    CHECK(mul && g.Find(mul->In("a")->link.from)->type == "scale");
    CHECK(pc && pc->text == "div" && pc->In("a")->link.from == g.FindKey("m3")->id && mul && mul->In("b")->link.from == pc->id);
    CHECK(grid->In("count")->value.v.z == 1);
    CHECK(g.macros[0].name == "Count" && g.macros[0].sliderMax == 50);
}

TEST(v1_expression_link)
{
    const std::string v1 = "DupliX graph 1\nnextid 3\nnode 1 Grid 0 0\nparam 1 spacingX 10 m2 2\n"
                           "param 1 spacingY 0 m2 -0.5 m3 1\nnode 2 Transform 0 0\nparam 2 posX 5\nparam 2 posY 0 m1 1\n"
                           "param 2 pivot 1\nwire 1 2 0\n";
    Graph g;
    std::string err;
    CHECK(Parse(v1, &g, &err));
    const Node* grid = g.FindKey("grid1");
    CHECK(grid != nullptr);
    if (!grid) return;
    const Node* e = g.Find(grid->In("spacing")->part[0].from);
    CHECK(e && e->type == "expr" && e->text == "10 + 2*m2" && e->key == "grid1.spacing.x");
    const Node* f = g.Find(grid->In("spacing")->part[1].from);
    CHECK(f && f->text == "-0.5*m2 + m3");
    const Node* tr = g.FindKey("transform2");
    CHECK(tr && tr->In("geometry")->link.from == grid->id);
    const Node* p = g.Find(tr->In("position")->link.from);
    CHECK(p && p->text == "vec(5, m1, 0)");
    CHECK(tr->In("pivot")->value.type == Type::Int && tr->In("pivot")->value.i == 1);
    // constants only: a Vector constant
    Graph h;
    CHECK(Parse("DupliX graph 1\nnextid 2\nnode 1 Modify 0 0\nparam 1 posX 5\nparam 1 posZ -1\n", &h, &err));
    const InputSlot* hp = h.FindKey("modify1")->In("position");
    CHECK(hp->link.from == 0 && hp->value.v.x == 5 && hp->value.v.y == 0 && hp->value.v.z == -1);
}

TEST(serialized_quat_from_tiny_components_reads)
{
    Graph g;
    const std::string code = "p = points(1)\nturn = set_rotation(p, quat(5e-324,5e-324,0,0))\noutput(turn)\n";
    const bool lowered = CodeToGraph(code, Graph{}, &g, nullptr, nullptr);
    CHECK(lowered);
    if (!lowered) return;

    auto checkRotation = [](const Graph& graph) {
        const Node* turn = graph.FindKey("turn");
        CHECK(turn != nullptr);
        if (!turn) return;
        const Value& rotation = turn->In("rotation")->value;
        CHECK(rotation.type == Type::Rotation && SameRotation(rotation.q, QuatXYZ(90, 0, 0), 1e-12));
    };
    auto readRotation = [&](const std::string& saved) {
        Graph back;
        CHECK(Parse(saved, &back));
        for (const auto& line : back.unknownLines) std::printf("unread saved line: %s\n", line.c_str());
        CHECK(back.unknownLines.empty());
        checkRotation(back);
        return back;
    };

    checkRotation(g);
    const std::string saved = Serialize(g);
    CHECK(saved.find("rotation const quat(") != std::string::npos);
    CHECK(Serialize(readRotation(saved)) == saved);

    // The current format must also read the non-unit value produced before normalization was fixed.
    const std::string input = "DupliX graph " + std::to_string(kFormatVersion) +
                              "\nnode 1 set_rotation 0 0 turn\nin 1 rotation const ";
    readRotation(input + "quat(1,1,0,0)\n");
    readRotation(input + "quat(1.7e308,1.7e308,0,0)\n");
    Graph zero;
    CHECK(Parse(input + "quat(0,0,0,0)\n", &zero));
    CHECK(zero.unknownLines.size() == 1);
}

TEST(quat_negative_same)
{
    const Quat q = QuatXYZ(42, -17, 63);
    const Quat neg{-q.w, -q.x, -q.y, -q.z};
    CHECK(SameRotation(q, neg, 1e-12));

    Graph a = Sample();
    const uint32_t s = AddNode(a, "set_rotation", "turn", 0, 0);
    a.Find(s)->In("rotation")->value = Value::R(q);
    Graph b = a;
    b.Find(s)->In("rotation")->value = Value::R(neg);
    CHECK(SameGraph(a, b, nullptr));
    b.Find(s)->In("rotation")->value = Value::R(QuatXYZ(42, -17, 62));
    CHECK(!SameGraph(a, b, nullptr));
}

TEST(old_matrix_constant_reads)
{
    const std::string old =
        "DupliX graph 5\nrevision 1\nnextid 4\nnode 1 points 0 0 p\n"
        "node 2 set_rotation 0 0 turn\nin 2 geometry link 1 0\nin 2 rotation const r:0,-1,0,1,0,0,0,0,1\n"
        "node 3 output 0 0 out\nin 3 geometry link 2 0\n";
    Graph g;
    CHECK(Parse(old, &g));
    const Node* turn = g.FindKey("turn");
    CHECK(turn != nullptr);
    if (!turn) return;
    const Value& v = turn->In("rotation")->value;
    CHECK(v.type == Type::Rotation && SameRotation(v.q, QuatXYZ(0, 0, 90), 1e-12));

    const std::string saved = Serialize(g);
    CHECK(saved.rfind("DupliX graph 6\n", 0) == 0);
    CHECK(saved.find("in 2 rotation const quat(") != std::string::npos);
    Graph back;
    CHECK(Parse(saved, &back) && SameGraph(g, back, nullptr));

    const std::string code = GraphToCode(g);
    CHECK(code.find("quat(") != std::string::npos);
    CHECK(CodeToGraph(code, g, &back, nullptr, nullptr) && SameGraph(g, back, nullptr));
}
