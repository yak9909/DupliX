// Plan E Task 4: reading the code into a graph (design 05).
#include <cmath>
#include <string>
#include <vector>

#include "dxg6/lang.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

int Count(const Graph& g, const std::string& type)
{
    int n = 0;
    for (const Node& x : g.nodes)
        if (x.type == type) n++;
    return n;
}
const Node* First(const Graph& g, const std::string& type)
{
    for (const Node& x : g.nodes)
        if (x.type == type) return &x;
    return nullptr;
}

// The first error of `code`, with its position.
Diag FirstError(const std::string& code)
{
    Graph out;
    std::vector<Diag> errors, notes;
    if (CodeToGraph(code, Graph(), &out, &errors, &notes) || errors.empty()) return Diag{{0, 0}, ""};
    return errors[0];
}

}  // namespace

TEST(read_value_in_lane_and_map)
{
    const Graph g = Read("tilt = @index * 15;\nlayer[0] |> grid(count_x: 3, count_y: 1) |> map(rotate(rotation: vec(0, 0, tilt)));");
    const Node* map = First(g, "map");
    const Node* rot = First(g, "rotate");
    const Node* grid = First(g, "grid");
    const Node* lyr = First(g, "layer");
    const Node* out = g.OutputNode();
    CHECK(map && rot && grid && lyr && out);
    if (!map || !rot || !grid || !lyr || !out) return;
    CHECK(rot->owner == map->id && rot->lane == 0);
    CHECK(map->results.size() == 1 && map->results[0] == rot->id);
    // 09: a value's name in vec(…) is a component wire (plan G3b1 Task 2)
    CHECK(rot->In("rotation")->expr.empty() && rot->In("rotation")->part[2].from &&
          g.Find(rot->In("rotation")->part[2].from)->type == "expr");
    CHECK(rot->In("geometry")->link.from == 0);  // receives each copy
    CHECK(map->In("geometry")->link.from == grid->id);
    CHECK(grid->In("geometry")->link.from == lyr->id);
    CHECK(lyr->setting == 0);
    CHECK(grid->In("count_x")->value.type == Type::Int && grid->In("count_x")->value.i == 3);
    CHECK(out->In("geometry")->link.from == map->id);
    const Node* ex = First(g, "expr");
    CHECK(ex && ex->text == "tilt = @index * 15" && ex->owner == 0);
    // no wire into the Expression node's users
    for (const Node& n : g.nodes)
        for (const InputSlot& s : n.inputs) CHECK(!ex || s.link.from != ex->id);

    // a value statement read inside a merge lane
    const Graph h = Read("tilt = @index * 15;\nmerge(grid() |> rotate(rotation: vec(0, 0, tilt)), line());");
    const Node* r2 = First(h, "rotate");
    const Node* m2 = First(h, "merge");
    CHECK(r2 && m2 && r2->owner == m2->id && r2->lane == 0 && First(h, "expr") && r2->In("rotation")->part[2].from == First(h, "expr")->id);
}

TEST(read_value_in_group_body_is_unknown)
{
    CHECK(Has(ReadError("tilt = 1;\nh = () => rotate(rotation: vec(0, 0, tilt));\nh();"), "知らない名前"));
    CHECK(Has(ReadError("points(wobble);"), "知らない名前"));
    CHECK(Has(ReadError("points(sparkle(1));"), "知らない名前"));
    // a group's parameter, macros and built-in values are known
    CHECK(ReadError("h = (n: 3) => points(n);\nh(n: i1 + 1);") == "");
    CHECK(ReadError("grid(spacing_x: m2 * time + random_seed);") == "");
}

TEST(read_structural_field_refused_outside_map)
{
    CHECK(Has(ReadError("points(@index);"), "Count は要素ごとに変えられない"));
    CHECK(ReadError("grid(count_x: 3, count_y: 1) |> map(points(@index));") == "");
    // through a value statement
    CHECK(Has(ReadError("n = @index + 1;\npoints(n);"), "Count は要素ごとに変えられない"));
    // seed: one value
    CHECK(Has(ReadError("grid(spacing_x: random(seed: @index));"), "Seed は要素ごとに変えられない"));
    CHECK(ReadError("grid(spacing_x: random(seed: m1 + 1));") == "");
    // a Field elsewhere is fine
    CHECK(ReadError("grid(spacing_x: @index * 10);") == "");
    // a group's parameter that reaches a structural input becomes structural
    const Graph g = Read("ring = (n: 6) => circle(count: n);\nring(n: 3);");
    const UserGroup* u = FindUserGroup(g, "ring");
    CHECK(u && u->params.size() >= 1 && u->params[0].name == "n" && u->params[0].structural);
    CHECK(Has(ReadError("ring = (n: 6) => circle(count: n);\nring(n: @index);"), "N は要素ごとに変えられない"));
}

TEST(read_fan_and_candidate_merge)
{
    {
        const Graph g = Read("h = () => points(2);\nh() |> merge(grid(), line());");
        const Node* m = First(g, "merge");
        CHECK(m && m->fan);
        CHECK(m && m->results.size() == 2);
        CHECK(Count(g, "h") == 1);
        const Node* h = First(g, "h");
        CHECK(m && h && m->In("geometry")->link.from == h->id);
    }
    {
        const Graph g = Read("h = () => points(2);\nmerge(h() |> grid(), h() |> line());");
        const Node* m = First(g, "merge");
        const Node* h = First(g, "h");
        CHECK(m && !m->fan);
        CHECK(Count(g, "h") == 1);
        CHECK(m && h && m->In("geometry")->link.from == h->id && h->owner == 0);
        const Node* grid = First(g, "grid");
        const Node* line = First(g, "line");
        CHECK(grid && line && grid->owner == m->id && grid->lane == 0 && line->lane == 1);
        CHECK(grid && grid->In("geometry")->link.from == 0);
        CHECK(m && grid && line && m->results.size() == 2 && m->results[0] == grid->id && m->results[1] == line->id);
    }
    {
        const Graph g = Read("h = () => points(2);\nmerge(h() |> grid(), line());");
        const Node* m = First(g, "merge");
        const Node* h = First(g, "h");
        CHECK(m && !m->fan && m->In("geometry")->link.from == 0);
        CHECK(h && m && h->owner == m->id && h->lane == 0);
    }
    {
        // a source starts its own lane and does not stop the shared start
        const Graph g = Read("h = () => points(2);\nmerge(h() |> grid(), layer[2] |> circle(), h() |> line());");
        const Node* m = First(g, "merge");
        CHECK(Count(g, "h") == 1);
        const Node* l = First(g, "layer");
        CHECK(m && l && l->owner == m->id && l->lane == 1 && l->setting == 2);
    }
    // the same group call with the same arguments in one container is one node; two hand-written units are two
    {
        const Graph g = Read("h = () => points(2);\nh() |> place(h());");
        CHECK(Count(g, "h") == 1);
        const Graph p = Read("points(2) |> place(points(2));");
        CHECK(Count(p, "points") == 2);
    }
}

TEST(read_errors_have_positions)
{
    Diag d = FirstError("a = b + 1;\nb = a * 2;\npoints(1);");
    CHECK(d.pos.line == 1 && d.pos.col == 1 && Has(d.msg, "輪"));
    d = FirstError("points(1);\npoints(2);");
    CHECK(d.pos.line == 2 && d.pos.col == 1);
    d = FirstError("a = 1;");
    CHECK(d.pos.line >= 1 && d.pos.col >= 1 && Has(d.msg, "描く本体"));
    d = FirstError("a = 1;\na = 2;\npoints(1);");
    CHECK(d.pos.line == 2 && d.pos.col == 1 && Has(d.msg, "a"));
    d = FirstError("grid = () => points(1);\ngrid();");
    CHECK(d.pos.line == 1 && d.pos.col == 1 && Has(d.msg, "grid"));
    d = FirstError("h = () => h();\nh();");
    CHECK(d.pos.line == 1 && Has(d.msg, "再帰"));
    d = FirstError("f = () => g();\ng = () => f();\nf();");
    CHECK(d.pos.line >= 1 && Has(d.msg, "再帰"));
    d = FirstError("points(1);\n  points(2);");
    CHECK(d.pos.line == 2 && d.pos.col == 3 && Has(d.msg, "描く本体"));
    d = FirstError("grid(count_x: 3,\n     count_y: wobble);");
    CHECK(d.pos.line == 2 && d.pos.col == 15 && Has(d.msg, "wobble"));
    // a syntax error has its position too
    d = FirstError("points(1;");
    CHECK(d.pos.line == 1 && d.pos.col >= 1 && !d.msg.empty());
    // a value cannot hold a geometry
    CHECK(Has(ReadError("a = points(1);\npoints(1);"), "ジオメトリ"));
    // the types of constants are checked
    CHECK(Has(ReadError("points(vec(1, 2, 3));"), "型"));
}

TEST(read_failure_leaves_out_untouched)
{
    Graph out = Read("points(3);");
    const std::string before = Serialize(out);
    std::vector<Diag> errors, notes;
    CHECK(!CodeToGraph("points(@index);", out, &out, &errors, &notes));
    CHECK(!errors.empty());
    CHECK(Serialize(out) == before);
    errors.clear();
    CHECK(!CodeToGraph("points(1;", out, &out, &errors, &notes));
    CHECK(Serialize(out) == before);
}

TEST(read_keeps_ids_of_matching_nodes)
{
    const std::string code =
        "ring = (count: 6) => circle(count: count, radius: 20);\n"
        "tilt = @index * 15;\n"
        "// the main\n"
        "ring(count: i1)\n"
        "  |> grid(count_x: 3)\n"
        "  // turn each\n"
        "  |> map(rotate(rotation: vec(0, 0, tilt)))\n"
        "  |> @{ @y = @y + 10 };";
    Graph first = Read(code);
    CHECK(!first.nodes.empty());
    // move the nodes and the group body's nodes
    double x = 10;
    for (Node& n : first.nodes) n.x = x, n.y = x * 2, x += 10;
    Graph second;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(code, first, &second, &errors, &notes));
    CHECK(second.nodes.size() == first.nodes.size());
    for (const Node& n : first.nodes) {
        const Node* m = second.Find(n.id);
        CHECK(m && m->type == n.type && m->x == n.x && m->y == n.y);
    }
    const UserGroup* a = FindUserGroup(first, "ring");
    const UserGroup* b = FindUserGroup(second, "ring");
    CHECK(a && b && a->body && b->body && a->result == b->result);
    if (a && b && a->body && b->body)
        for (const Node& n : a->body->nodes) CHECK(b->body->Find(n.id) && b->body->Find(n.id)->type == n.type);
    // notes: before a |> line, and before the body statement
    const Node* rot = First(second, "map");
    CHECK(rot && rot->label == "turn each");
    // a changed code keeps the ids of what still matches and gives new nodes new ids
    Graph third;
    CHECK(CodeToGraph("ring = (count: 6) => circle(count: count, radius: 20);\n"
                      "ring(count: i1)\n  |> grid(count_x: 3)\n  |> line(count: 2);",
                      second, &third, &errors, &notes));
    const Node* g2 = First(second, "grid");
    const Node* g3 = First(third, "grid");
    CHECK(g2 && g3 && g2->id == g3->id && g2->x == g3->x);
    const Node* l3 = First(third, "line");
    CHECK(l3 && !second.Find(l3->id));
    CHECK(l3 && g3 && third.OutputNode() && l3->x < third.OutputNode()->x);
    CHECK(l3 && third.nextId > l3->id);
}

TEST(read_set_block_and_math_nodes)
{
    const Graph g = Read("points(3) |> set_attr(selection: @index > 0, @{ @x = @index * 10; @opacity = 0.5 });");
    const Node* s = First(g, "set_attr");
    // the rows are the node's inputs "@<attribute>", in order (D56)
    CHECK(s && s->In("@x") && s->In("@x")->expr == "@index * 10" && s->In("@opacity") &&
          std::abs(AsFloat(s->In("@opacity")->value) - 0.5) < 1e-12);
    if (s) {
        std::vector<std::string> rows;
        for (const InputSlot& in : s->inputs)
            if (IsAttrRow(in.name)) rows.push_back(in.name);
        CHECK((rows == std::vector<std::string>{"@x", "@opacity"}));
    }
    CHECK(s && s->In("selection")->expr == "@index > 0");
    const Graph h = Read("points(3) |> @{ @x = 1 } |> grid(spacing_x: math_add(m1, 2));");
    const Node* add = First(h, "math");
    const Node* grid = First(h, "grid");
    CHECK(add && add->text == "add" && grid && grid->In("spacing_x")->link.from == add->id);
    CHECK(add && add->In("a")->expr == "m1" && add->In("b")->value.i == 2);
    // a hidden input's wire: `_` arguments are read without a type check
    const Graph k = Read("grid(spacing_x: math_sin(m1, _b: math_add(1, 2)));");
    const Node* sin = nullptr;
    for (const Node& n : k.nodes)
        if (n.type == "math" && n.text == "sin") sin = &n;
    CHECK(sin && sin->In("b")->link.from != 0);
    // flatten's levels, map's level, iterate's count
    const Graph f = Read("grid() |> line() |> flatten(levels: 1..2) |> map(level: leaves, points(2)) |> iterate(count: 3, ident);");
    CHECK(First(f, "flatten") && First(f, "flatten")->level == "1..2");
    CHECK(First(f, "map") && First(f, "map")->level == "leaves");
    CHECK(First(f, "iterate") && First(f, "iterate")->In("count")->value.i == 3);
    CHECK(First(f, "ident") && First(f, "ident")->owner == First(f, "iterate")->id);
    // layer_range is a source
    const Graph r = Read("layer_range(1, count: 3) |> grid();");
    CHECK(First(r, "layer_range") && First(r, "grid")->In("geometry")->link.from == First(r, "layer_range")->id);
}

// final review minor 1: forms the spec makes read errors
TEST(read_refuses_spec_errors)
{
    // 03: the same attribute on two lines of a block; pick (and the other numbers) cannot be written
    CHECK(Has(ReadError("points(1) |> @{ @x = 1; @x = 2 };"), "2 行"));
    CHECK(Has(ReadError("points(1) |> @{ @pick = 1 };"), "書けない"));
    CHECK(Has(ReadError("points(1) |> @{ @index = 1 };"), "書けない"));
    CHECK(ReadError("points(1) |> @{ @world.position = vec(1, 2, 3) };") == "");
    // 02: a group's body does not read its parameter seed
    CHECK(Has(ReadError("h = (seed: 0) => points(3) |> @{ @x = random(seed: seed) };\nh();"), "seed"));
    // 02: a named attribute nothing upstream writes, where the reader can tell
    CHECK(Has(ReadError("points(1) |> @{ @x = @qq };"), "qq"));
    CHECK(ReadError("points(1) |> @{ @qq = 1 } |> @{ @x = @qq };") == "");
    CHECK(ReadError("grid() |> @{ @x = @ix + @u };") == "");
    CHECK(ReadError("circle() |> grid() |> @{ @x = @angle };") == "");
    CHECK(ReadError("ring = () => circle() |> @{ @w = 1 };\nring() |> @{ @x = @w + @t };") == "");
    CHECK(ReadError("points(2) |> @{ @qq = 1 } |> merge(ident, points(3)) |> @{ @x = @qq };") == "");
    CHECK(ReadError("points(2) |> map(@{ @qq = 1 }) |> @{ @x = @qq };") == "");
    CHECK(ReadError("h = () => @{ @x = @qq };\npoints(1) |> @{ @qq = 2 } |> h();") == "");  // a body: cannot tell
    CHECK(ReadError("points(1) |> iterate(count: 2, @{ @x = @qq } |> @{ @qq = 1 });") == "");  // rounds: cannot tell
    // 02: @parent at the outermost level
    CHECK(Has(ReadError("points(1) |> @{ @x = @parent.x };"), "parent"));
    CHECK(ReadError("points(2) |> grid() |> map(level: 2, @{ @x = @parent.x });") == "");
}

// ---- plan G3b1 Task 2: a vec(…) argument whose components are constants, macros or value names becomes component
// wires (09 "XYZ のアダプター": the code) ----
namespace {
const InputSlot& PositionOf(const Graph& g, int nth = 0)
{
    int seen = 0;
    for (const Node& n : g.nodes)
        if (n.type == "move" && seen++ == nth) return *n.In("position");
    static InputSlot none;
    return none;
}
}  // namespace

TEST(read_vec_parts_macro)
{
    const Graph g = Read("grid() |> move(position: vec(m2, m2, 100));");
    const InputSlot& p = PositionOf(g);
    CHECK(p.expr.empty());
    CHECK(p.part[0].from && p.part[0].from == p.part[1].from);  // one Macro node for M2
    CHECK(!p.part[2].from && p.value.v.z == 100);
    const Node* m = g.Find(p.part[0].from);
    MacroKind kind;
    CHECK(m && MacroKindOfNode(m->type, &kind) && m->setting == 2);
}

TEST(read_vec_parts_named)
{
    const Graph g = Read("t = 30;\ngrid() |> move(position: vec(t, 0, 100));");
    const InputSlot& p = PositionOf(g);
    CHECK(p.expr.empty());
    const Node* t = g.Find(p.part[0].from);
    CHECK(t && t->type == "expr" && t->text == "t = 30");
    CHECK(!p.part[1].from && !p.part[2].from && p.value.v.y == 0 && p.value.v.z == 100);
}

TEST(read_vec_stays_formula)
{
    CHECK(PositionOf(Read("grid() |> move(position: vec(m2, m2 * 2, 100));")).expr == "vec(m2, m2 * 2, 100)");
    CHECK(PositionOf(Read("grid() |> move(position: vec(@index, 0, 0));")).expr == "vec(@index, 0, 0)");
}

TEST(read_vec_parts_roundtrip)
{
    for (const char* code : {"grid() |> move(position: vec(m2, m2, 100));",
                             "t = 30;\ngrid() |> move(position: vec(t, 0, 100));",
                             "grid() |> map(move(position: vec(i1, 0, m3)));"}) {
        const Graph a = Read(code);
        const std::string once = GraphToCode(a);
        const Graph b = Read(once);
        CHECK(GraphToCode(b) == once);
        const InputSlot& pa = PositionOf(a);
        const InputSlot& pb = PositionOf(b);
        for (int k = 0; k < 3; k++) CHECK(!pa.part[k].from == !pb.part[k].from);
        if (!pa.part[0].from) std::printf("  no component wire after reading: %s\n", once.c_str());
    }
}

// D52 (32): Set Layer is gone; which layer is drawn is told by the candidates' merge and pick alone
TEST(set_layer_is_gone)
{
    CHECK(!ReadError("points(1) |> set_layer(0);").empty());
    CHECK(FindDef("set_layer") == nullptr);
}
