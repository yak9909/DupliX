#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

TEST(socket_label_capitalised)
{
    CHECK(SocketLabel("geometry") == "Geometry");
    CHECK(SocketLabel("start_angle") == "Start Angle");
    CHECK(SocketLabel("L") == "L");
}

TEST(combine_xyz_evaluates)
{
    Graph g;
    CHECK(CodeToGraph("g = points(4)\nh = set_position(g, combine_xyz(x: 1, y: 2, z: index))\noutput(h)\n",
                      Graph(), &g, nullptr, nullptr));
    const Node* combine = g.FindKey("h.position");
    CHECK(combine && IsField(g, combine->id, 0));
    const auto r = Evaluate(g, EvalContext{});
    CHECK(r.elements.size() == 4);
    if (r.elements.size() != 4) return;
    const auto& p = r.elements[3].pos;
    CHECK(p[0] == 1 && p[1] == 2 && p[2] == 3);
}

TEST(separate_xyz_evaluates)
{
    Graph g;
    CHECK(CodeToGraph("g = points(4)\nh = set_position(g, vec(0, index, 0))\n"
                      "s = separate_xyz(position)\nk = set_position(h, combine_xyz(x: s.y, y: 0, z: 0))\noutput(k)\n",
                      Graph(), &g, nullptr, nullptr));
    const auto r = Evaluate(g, EvalContext{});
    CHECK(r.elements.size() == 4);
    if (r.elements.size() != 4) return;
    CHECK(r.elements[3].pos[0] == 3);
}

TEST(old_vmath_vec_reads_as_combine)
{
    Graph g;
    CHECK(Parse("DupliX graph 4\nrevision 1\nnextid 4\nnode 1 index 0 0 i\nnode 2 vmath 0 0 v op=vec\n"
                "in 2 a const f:1\nin 2 b const f:2\nin 2 c link 1 0\n"
                "node 3 set_position 0 0 h\nin 3 position link 2 0\n", &g));
    const Node* v = g.FindKey("v");
    CHECK(v && v->type == "combine_xyz");
    if (!v || v->type != "combine_xyz") return;
    CHECK(v->In("x") && v->In("x")->value.f == 1);
    CHECK(v->In("y") && v->In("y")->value.f == 2);
    CHECK(v->In("z") && v->In("z")->link.from == 1);
    const Node* h = g.FindKey("h");
    CHECK(h && h->In("position")->link.from == v->id && h->In("position")->link.output == 0);
}

TEST(old_vmath_sep_reads_as_separate)
{
    Graph g;
    CHECK(Parse("DupliX graph 4\nrevision 1\nnextid 4\nnode 1 position 0 0 p\n"
                "node 2 vmath 0 0 s op=sep_y\nin 2 a link 1 0\n"
                "node 3 set_position 0 0 h\nin 3 position.x link 2 0\n", &g));
    const Node* s = g.FindKey("s");
    CHECK(s && s->type == "separate_xyz");
    if (!s || s->type != "separate_xyz") return;
    CHECK(s->In("vector") && s->In("vector")->link.from == 1);
    const Node* h = g.FindKey("h");
    CHECK(h && h->In("position")->part[0].from == s->id && h->In("position")->part[0].output == 1);
}

TEST(xyz_code_round_trip)
{
    Graph g;
    CHECK(CodeToGraph("g = points(4)\nh = set_position(g, vmath_vec(1, 2, vmath_sep_z(position)))\n"
                      "s = separate_xyz(position)\nw = (e) => s.y + 1\n"
                      "k = set_position(h, combine_xyz(x: w, y: s.x, z: s.z))\noutput(k)\n",
                      Graph(), &g, nullptr, nullptr));
    const std::string code = GraphToCode(g);
    CHECK(code.find("combine_xyz(x:") != std::string::npos);
    CHECK(code.find("s = separate_xyz(position)") != std::string::npos);
    CHECK(code.find("s.y") != std::string::npos);
    CHECK(code.find("vmath_") == std::string::npos);
    Graph back;
    CHECK(CodeToGraph(code, g, &back, nullptr, nullptr));
    CHECK(GraphToCode(back) == code);
}
