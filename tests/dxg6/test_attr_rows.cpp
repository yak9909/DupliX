// D56 (the user, 12/18): Set Attributes' rows are the node's inputs `@<attribute>`, each on or off (plan
// docs/superpowers/plans/2026-12-18-attr-rows.md).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t Id(const Graph& g, const std::string& type, int nth = 0)
{
    for (const Node& n : g.nodes)
        if (n.type == type && nth-- == 0) return n.id;
    return 0;
}

std::vector<std::string> Rows(const Node& n)
{
    std::vector<std::string> out;
    for (const InputSlot& s : n.inputs)
        if (IsAttrRow(s.name)) out.push_back(s.name + (s.off ? " off" : ""));
    return out;
}

std::string Code(const Graph& g) { return GraphToCode(g); }

}  // namespace

TEST(attr_rows_read)
{
    const Graph g = Read("grid() |> @{ @x = @index * 10; @scale = vec(50, 50, 50) };");
    const Node* s = g.Find(Id(g, "set_attr"));
    CHECK(s && s->text.empty());
    if (!s) return;
    CHECK((Rows(*s) == std::vector<std::string>{"@x", "@scale"}));
    const InputSlot* x = s->In("@x");
    CHECK(x && x->expr == "@index * 10");
    const InputSlot* sc = s->In("@scale");
    CHECK(sc && sc->expr.empty() && !sc->link.from && std::abs(sc->value.v.x - 50) < 1e-12);
    const InputDef* d = InputDefOf(g, *s, "@scale");
    CHECK(d && d->type == Type::Vector);
}

TEST(attr_rows_round_trip)
{
    for (const char* code : {"grid()\n  |> @{ @x = @index * 10; @scale = vec(50, 50, 50) };\n",
                             "grid()\n  |> set_attr(selection: @index > 2, @{ @opacity = 0.5 });\n"}) {
        const Graph g = Read(code);
        const std::string back = Code(g);
        if (back != code) std::printf("   got:\n%s\n", back.c_str());
        CHECK(back == code);
    }
}

TEST(attr_rows_off_comment)
{
    const char* code = "grid()\n  |> @{\n    @x = @index;\n    // @y = @scale\n  };\n";
    const Graph g = Read(code);
    const Node* s = g.Find(Id(g, "set_attr"));
    CHECK(s && (Rows(*s) == std::vector<std::string>{"@x", "@y off"}));
    const std::string back = Code(g);
    if (back != code) std::printf("   got:\n%s\n", back.c_str());
    CHECK(back == code);
    // the off row does nothing: y stays as the grid made it
    const auto on = Evaluate(g, TestCtx());
    const auto plain = Evaluate(Read("grid() |> @{ @x = @index };"), TestCtx());
    CHECK(on.elements.size() == plain.elements.size());
    for (size_t k = 0; k < on.elements.size() && k < plain.elements.size(); k++)
        CHECK(on.elements[k].pos[1] == plain.elements[k].pos[1]);
}

TEST(attr_rows_name_wires)
{
    const Graph g = Read("k = m2;\ngrid() |> @{ @x = k };");
    const Node* s = g.Find(Id(g, "set_attr"));
    const InputSlot* x = s ? s->In("@x") : nullptr;
    CHECK(x && x->link.from == Id(g, "expr") && x->expr.empty());
}

TEST(attr_rows_save_load)
{
    const Graph g = Read("grid()\n  |> @{\n    @x = @index;\n    // @y = @scale\n  };\n");
    const std::string saved = Serialize(g);
    CHECK(saved.find(" off") != std::string::npos);
    Graph back;
    std::string err;
    CHECK(Parse(saved, &back, &err));
    const Node* s = back.Find(Id(back, "set_attr"));
    CHECK(s && (Rows(*s) == std::vector<std::string>{"@x", "@y off"}));
}

TEST(attr_rows_duplicate)
{
    CHECK(!ReadError("grid() |> @{ @x = 1; @x = 2 };").empty());
    CHECK(ReadError("grid()\n  |> @{\n    @x = 1;\n    // @x = 2\n  };\n").empty());
}

TEST(attr_rows_empty_and_all_off)
{
    for (const char* code : {"grid()\n  |> @{  };\n", "grid()\n  |> @{\n    // @x = 3\n  };\n"}) {
        const Graph g = Read(code);
        CHECK(Evaluate(g, TestCtx()).elements.size() == Evaluate(Read("grid();"), TestCtx()).elements.size());
        const std::string back = Code(g);
        if (back != code) std::printf("   got:\n%s\n", back.c_str());
        CHECK(back == code);
    }
}
