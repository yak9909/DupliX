// D56 (the user, 12/18): Set Attributes' rows are the node's inputs `@<attribute>`, each on or off (plan
// docs/superpowers/plans/2026-12-18-attr-rows.md).
#include <algorithm>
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
    // one row per attribute, an off one too (a row is named by its attribute)
    CHECK(!ReadError("grid() |> @{ @x = 1; @x = 2 };").empty());
    CHECK(!ReadError("grid()\n  |> @{\n    @x = 1;\n    // @x = 2\n  };\n").empty());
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

// ---- Task 2: editing the rows ----

TEST(attr_row_choices)
{
    const Graph g = Read("grid() |> @{ @x = 1 };");
    const auto c = AttrRowChoices(g, Id(g, "set_attr"));
    CHECK(c.size() >= 3 && c[0] == "x" && c[1] == "y" && c[2] == "z");
    for (const std::string& a : c)
        CHECK(a != "index" && a != "id" && a != "count" && a != "pick" && a != "iteration" && a.rfind("parent.", 0) != 0);
    CHECK(std::find(c.begin(), c.end(), "scale") != c.end() && std::find(c.begin(), c.end(), "world.position") != c.end());
}

TEST(attr_row_add)
{
    Graph g = Read("grid() |> @{ @x = 1 };");
    const uint32_t s = Id(g, "set_attr");
    std::string why;
    CHECK(AddAttrRow(g, s, &why));
    // the first built-in no row on uses: y, its default 0
    CHECK((Rows(*g.Find(s)) == std::vector<std::string>{"@x", "@y"}));
    CHECK(Code(g).find("@{ @x = 1; @y = 0 }") != std::string::npos);
    // an empty block takes rows too
    Graph h = Read("grid() |> @{  };");
    CHECK(AddAttrRow(h, Id(h, "set_attr"), &why) && h.Find(Id(h, "set_attr"))->In("@x"));
}

TEST(attr_row_remove)
{
    Graph g = Read("grid() |> @{ @x = 1; @y = 2 };");
    const uint32_t s = Id(g, "set_attr");
    CHECK(RemoveAttrRow(g, s, "@x"));
    CHECK((Rows(*g.Find(s)) == std::vector<std::string>{"@y"}));
    CHECK(!RemoveAttrRow(g, s, "@nothing"));
    CHECK(!RemoveAttrRow(g, s, "selection"));
}

TEST(attr_row_toggle)
{
    Graph g = Read("grid()\n  |> @{\n    @x = 1;\n    // @y = 2\n  };\n");
    const uint32_t s = Id(g, "set_attr");
    std::string why;
    CHECK(SetAttrRowOn(g, s, "@x", false, &why) && g.Find(s)->In("@x")->off);
    CHECK(SetAttrRowOn(g, s, "@y", true, &why) && !g.Find(s)->In("@y")->off);
    CHECK(Code(g).find("// @x = 1") != std::string::npos);
    CHECK(!SetAttrRowOn(g, s, "@nothing", true, &why) && !why.empty());
}

TEST(attr_row_rename)
{
    Graph g = Read("grid() |> @{ @opacity = 0.5; @y = @index * 3 };");
    const uint32_t s = Id(g, "set_attr");
    std::string why;
    // a constant stays (the user, 12/21); of another type, through the implicit conversion (a number to all three)
    CHECK(SetAttrRowName(g, s, "@opacity", "position", &why));
    const InputSlot* p = g.Find(s)->In("@position");
    CHECK(p && !g.Find(s)->In("@opacity") && p->value.type == Type::Vector && p->value.v.x == 0.5 &&
          p->value.v.y == 0.5 && p->value.v.z == 0.5);
    // a formula stays
    CHECK(SetAttrRowName(g, s, "@y", "x", &why) && g.Find(s)->In("@x")->expr == "@index * 3");
    // the order stays
    CHECK((Rows(*g.Find(s)) == std::vector<std::string>{"@position", "@x"}));
    // refused: another row has it, it cannot be written, an empty name
    CHECK(!SetAttrRowName(g, s, "@x", "position", &why));
    CHECK(!SetAttrRowName(g, s, "@x", "index", &why));
    CHECK(!SetAttrRowName(g, s, "@x", "", &why));
    // a named attribute
    CHECK(SetAttrRowName(g, s, "@x", "wave", &why) && g.Find(s)->In("@wave"));
}

// a constant of the same type stays; one with no implicit conversion (a vector to a number) takes the default
TEST(attr_row_rename_keeps_the_value)
{
    Graph g = Read("grid() |> @{ @y = 7; @position = vec(1, 2, 3) };");
    const uint32_t s = Id(g, "set_attr");
    std::string why;
    CHECK(SetAttrRowName(g, s, "@y", "x", &why));
    const InputSlot* x = g.Find(s)->In("@x");
    CHECK(x && AsFloat(x->value) == 7);
    CHECK(SetAttrRowName(g, s, "@x", "wave", &why));
    const InputSlot* w = g.Find(s)->In("@wave");
    CHECK(w && AsFloat(w->value) == 7);
    CHECK(SetAttrRowName(g, s, "@position", "opacity", &why));
    const InputSlot* o = g.Find(s)->In("@opacity");
    CHECK(o && o->value.type == Type::Float && o->value.f == 1);  // opacity's default
    CHECK(ReadError(Code(g)).empty());
}

// ---- the final review's fixes ----

namespace {
bool CodeReads(const Graph& g)
{
    const std::string code = Code(g);
    const std::string err = ReadError(code);
    if (!err.empty()) std::printf("   code:\n%s\n   error: %s\n", code.c_str(), err.c_str());
    return err.empty();
}
}  // namespace

// I3: a vector row with a part wire, renamed to a float attribute, is the new attribute's default
TEST(attr_row_rename_part_wired_vector)
{
    Graph g = Read("grid() |> @{ @position = vec(m1, 0, 0) };");
    const uint32_t s = Id(g, "set_attr");
    CHECK(g.Find(s)->In("@position") && g.Find(s)->In("@position")->part[0].from);
    std::string why;
    CHECK(SetAttrRowName(g, s, "@position", "opacity", &why));
    const InputSlot* o = g.Find(s)->In("@opacity");
    CHECK(o && o->value.type != Type::Vector);
    CHECK(CodeReads(g));
}

// I1: Ctrl+G on a Set Attributes with wired rows names the parameters after the attributes (no '@')
TEST(attr_row_group_wired)
{
    Graph g = Read("k = m2;\nw = m3;\ngrid() |> @{ @x = k; @scale = w };");
    uint32_t group = 0;
    CHECK(GroupSelection(g, {Id(g, "set_attr")}, "group1", &group));
    const std::string code = Code(g);
    CHECK(code.find("@x:") == std::string::npos && code.find("@scale:") == std::string::npos);
    CHECK(CodeReads(g));
}

// I2: Connect Expression and Expand into Nodes on a row
TEST(attr_row_connect_and_expand)
{
    Graph g = Read("grid() |> @{ @x = 1 };");
    CHECK(ConnectExpression(g, Id(g, "set_attr"), "@x"));
    CHECK(Code(g).find("set_attr_x") != std::string::npos);
    CHECK(CodeReads(g));
    Graph h = Read("grid() |> @{ @x = @index * 10 };");
    const auto before = Evaluate(h, TestCtx());
    std::string why;
    CHECK(ExpandFieldFormula(h, Id(h, "set_attr"), "@x", &why, false));
    if (!why.empty()) std::printf("   why: %s\n", why.c_str());
    CHECK(CodeReads(h));
    const auto after = Evaluate(h, TestCtx());
    CHECK(before.elements.size() == after.elements.size());
    for (size_t k = 0; k < before.elements.size() && k < after.elements.size(); k++)
        CHECK(before.elements[k].pos[0] == after.elements[k].pos[0]);
}

// a formula row renamed to an attribute of another type: the code still reads
TEST(attr_row_rename_formula_other_type)
{
    struct Case { const char *code, *from, *to; };
    for (const Case& c : {Case{"grid() |> @{ @position = vec(@index * 10, 0, 0) };", "@position", "opacity"},
                          Case{"grid() |> @{ @opacity = @index * 0.1 };", "@opacity", "position"}}) {
        Graph g = Read(c.code);
        std::string why;
        const bool ok = SetAttrRowName(g, Id(g, "set_attr"), c.from, c.to, &why);
        if (!ok) std::printf("   refused: %s\n", why.c_str());
        CHECK(ok);
        CHECK(CodeReads(g));
    }
}

// I1, I2 for every attribute a row can choose: Ctrl+G with the row wired, Connect Expression on the row
TEST(attr_row_group_and_connect_every_attribute)
{
    const Graph base = Read("grid() |> @{ @x = 1 };");
    for (const std::string& a : AttrRowChoices(base, Id(base, "set_attr"))) {
        for (const char* value : {"k", "kv"}) {
            const std::string code = std::string("k = m2;\nkv = vec(m2, 0, 0);\ngrid() |> @{ @") + a + " = " + value + " };";
            if (!ReadError(code).empty()) continue;  // a float wire into a vector row, and so on
            Graph g = Read(code);
            uint32_t group = 0;
            CHECK(GroupSelection(g, {Id(g, "set_attr")}, "group1", &group));
            const bool reads = CodeReads(g);
            if (!reads) std::printf("   (Ctrl+G, @%s = %s)\n", a.c_str(), value);
            CHECK(reads);
        }
        // a constant the attribute takes
        std::string code;
        for (const char* v : {"1.5", "vec(1, 1, 1)", "true", "1"})
            if (ReadError("grid() |> @{ @" + a + " = " + v + " };").empty()) {
                code = "grid() |> @{ @" + a + " = " + v + " };";
                break;
            }
        if (code.empty()) continue;  // conv: no plain constant (its wired case is above)
        Graph h = Read(code);
        if (!ConnectExpression(h, Id(h, "set_attr"), "@" + a)) continue;
        const bool reads = CodeReads(h);
        if (!reads) std::printf("   (Connect Expression, @%s)\n", a.c_str());
        CHECK(reads);
    }
}

// M2: an off row cannot name an attribute that cannot be written (its check box would turn it on)
TEST(attr_row_off_unwritable)
{
    CHECK(!ReadError("grid()\n  |> @{\n    // @index = 3\n  };\n").empty());
}
