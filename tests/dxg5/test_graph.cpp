// The graph and its current stored form.
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang.h"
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
    g.Find(s)->In("selection")->value = Value::B(false);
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

TEST(selection_is_stored_name)
{
    Graph g;
    const uint32_t scale = AddNode(g, "set_scale", "s", 0, 0);
    const uint32_t del = AddNode(g, "delete", "d", 0, 0);
    const uint32_t store = AddNode(g, "store", "st", 0, 0);
    const Node* s = g.Find(scale);
    const Node* d = g.Find(del);
    const Node* st = g.Find(store);
    CHECK(s && s->In("selection") && !s->In("where"));
    CHECK(d && d->In("selection") && !d->In("selection")->value.b());
    const InputSlot* selection = st ? st->In("selection") : nullptr;
    CHECK(selection && selection->value.type == Type::Bool && selection->value.b() && !st->In("where"));

    const std::string saved = Serialize(g);
    CHECK(saved.find("in " + std::to_string(scale) + " selection const b:1\n") != std::string::npos);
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
    CHECK(s && s->In("position")->value.v.x == 1.5 && s->In("selection")->value.b() == false);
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

TEST(graph_level_and_space_round_trip)
{
    Graph g;
    const uint32_t c = AddNode(g, "circle", "c", 0, 0);
    const uint32_t h = AddNode(g, "grid", "h", 0, 100);
    const uint32_t i = AddNode(g, "index", "i", 0, 200);
    const uint32_t s = AddNode(g, "set_position", "s", 200, 100);
    const uint32_t o = AddNode(g, "output", "out", 400, 100);
    g.Find(h)->In("geometry")->link = {c, 0};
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

TEST(graph_keeps_unknown_node)
{
    const std::string text = "DupliX graph " + std::to_string(kFormatVersion) + "\n"
        "revision 1\n"
        "nextid 6\n"
        "node 5 wobble 10 20 w1\n"
        "in 5 amount const f:0.5\n"
        "in 5 geo link 3 0\n"
        "node 3 points 0 0 pts\n"
        "in 3 count const i:4\n"
        "later 1 2\n";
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

TEST(serialized_quat_from_tiny_components_reads)
{
    Graph g;
    const std::string code = "p = points(1)\nturn = p |> set_rotation(quat(5e-324,5e-324,0,0))\noutput(turn)\n";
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
    checkRotation(g);
    const std::string saved = Serialize(g);
    CHECK(saved.find("rotation const quat(") != std::string::npos);
    Graph back;
    CHECK(Parse(saved, &back));
    CHECK(back.unknownLines.empty());
    checkRotation(back);
    CHECK(Serialize(back) == saved);
}

TEST(invalid_saved_quat_is_ignored)
{
    const std::string header = "DupliX graph " + std::to_string(kFormatVersion) +
                               "\nnode 1 set_rotation 0 0 turn\n";
    for (const char* quat : {"quat(0,0,0,0)", "quat(1,1,0,0)", "quat(inf,0,0,0)"}) {
        const std::string line = std::string("in 1 rotation const ") + quat;
        Graph g;
        CHECK(Parse(header + line + "\n", &g));
        CHECK(g.unknownLines == std::vector<std::string>{line});
        const Node* turn = g.FindKey("turn");
        CHECK(turn && SameRotation(turn->In("rotation")->value.q, Quat{}, 1e-12));
    }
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

// design v5 20.6.1: how a G -> G call changes the depth: +1 Generator, 0 Set, -1 Flatten
TEST(depth_change_kinds)
{
    Graph g;
    std::vector<Diag> errs, notes;
    const std::string code =
        "group ring2(geometry: geometry) {\n  p = points(4, geometry: geometry)\n  q = p |> set_position(vec(100 * index, 0, 0))\n  return q\n}\n"
        "group lift(geometry: geometry) {\n  a = grid(geometry: geometry)\n  return a\n}\n"
        "group keep(geometry: geometry) {\n  a = geometry |> set_opacity(0.5)\n  b = a |> orbit(rotation: vec(0, 0, 10))\n  return b\n}\n"
        "group squash(geometry: geometry) {\n  a = grid(geometry: geometry)\n  b = a |> flatten()\n  return b\n}\n"
        "a = points(2)\nb = grid(geometry: a)\nc = circle()\nd = place(geometry: c, template: b)\ne = d |> set_position(vec(0, 0, 0))\n"
        "f = e |> store(\"n\", 1)\ng = f |> delete(selection: false)\nh = g |> orbit()\ni = h |> flatten()\nj = merge(i, a)\n"
        "k = ring2()\nl = j |> lift()\nm = l |> keep()\nn = m |> squash()\no = merge(n, k)\noutput(o)\n";
    CHECK(CodeToGraph(code, Graph(), &g, &errs, &notes));
    for (const auto& e : errs) std::printf("  line %d: %s\n", e.pos.line, e.msg.c_str());
    auto depth = [&](const char* key) {
        const Node* n = g.FindKey(key);
        CHECK(n != nullptr);
        return n ? DepthChange(g, *n) : 99;
    };
    CHECK(depth("a") == 1);   // points
    CHECK(depth("b") == 1);   // grid
    CHECK(depth("c") == 1);   // circle
    CHECK(depth("d") == 1);   // place
    CHECK(depth("e") == 0);   // set_position
    CHECK(depth("f") == 0);   // store
    CHECK(depth("g") == 0);   // delete
    CHECK(depth("h") == 0);   // orbit
    CHECK(depth("i") == -1);  // flatten
    CHECK(depth("j") == 0);   // merge
    CHECK(depth("k") == 1);   // the user's placement group
    CHECK(depth("l") == 1);   // a group with a grid inside
    CHECK(depth("m") == 0);   // a group of Set nodes
    CHECK(depth("n") == 0);   // grid then flatten inside
    const uint32_t morph = AddNode(g, "morph", "mo", 0, 0);
    CHECK(DepthChange(g, *g.Find(morph)) == kNotGG);
    const uint32_t mac = AddNode(g, "macro", "mc", 0, 0);
    CHECK(DepthChange(g, *g.Find(mac)) == kNotGG);
}
