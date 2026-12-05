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
    CHECK(CodeToGraph("g = points(4)\nh = g |> set_position(combine_xyz(x: 1, y: 2, z: index))\noutput(h)\n",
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
    CHECK(CodeToGraph("g = points(4)\nh = g |> set_position(vec(0, index, 0))\n"
                      "s = separate_xyz(position)\nk = h |> set_position(combine_xyz(x: s.y, y: 0, z: 0))\noutput(k)\n",
                      Graph(), &g, nullptr, nullptr));
    const auto r = Evaluate(g, EvalContext{});
    CHECK(r.elements.size() == 4);
    if (r.elements.size() != 4) return;
    CHECK(r.elements[3].pos[0] == 3);
}

TEST(xyz_code_round_trip)
{
    Graph g;
    CHECK(CodeToGraph("g = points(4)\nh = g |> set_position(combine_xyz(1, 2, separate_xyz(position).z))\n"
                      "s = separate_xyz(position)\nw = (e) => s.y + 1\n"
                      "k = h |> set_position(combine_xyz(x: w, y: s.x, z: s.z))\noutput(k)\n",
                      Graph(), &g, nullptr, nullptr));
    const std::string code = GraphToCode(g);
    CHECK(code.find("combine_xyz(x:") != std::string::npos);
    CHECK(code.find("s = separate_xyz(position)") != std::string::npos);
    CHECK(code.find("s.y") != std::string::npos);
    Graph back;
    CHECK(CodeToGraph(code, g, &back, nullptr, nullptr));
    CHECK(GraphToCode(back) == code);
}

TEST(xyz_code_rejects_removed_names)
{
    for (const char* name : {"vmath_vec", "vmath_sep_x", "vmath_sep_y", "vmath_sep_z",
                             "math_vec", "math_sep_x", "math_sep_y", "math_sep_z"}) {
        CHECK(FindDef(name) == nullptr);
        const bool combine = std::string(name).find("_vec") != std::string::npos;
        const std::string call = std::string(name) + (combine ? "(1, 2, 3)" : "(vec(1, 2, 3))");
        Graph graph;
        std::vector<Diag> errors;
        CHECK(!CodeToGraph("p = points(1)\nx = " + call + "\noutput(p)\n", Graph{}, &graph, &errors, nullptr));
        CHECK(!errors.empty() && errors[0].msg.find(std::string("unknown function '") + name + "'") != std::string::npos);
        Graph raw;
        const uint32_t id = AddNode(raw, name, "literal_type", 0, 0);
        CHECK(raw.Find(id)->type == name);
    }
}
