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
