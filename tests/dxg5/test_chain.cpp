// design v5 20.5.2 and 20.5.3: |>, kind#key, the keys of a chain and their matching to the previous graph, level: etc.
#include "dxg5/eval.h"
#include "dxg5/eval_internal.h"
#include "dxg5/lang.h"
#include "dxg5/tree.h"
#include "graph/eval.h"
#include "test.h"

#include <map>

using namespace dx5;

namespace {

// reads code over `previous`; errors are printed
bool Read(const std::string& code, const Graph& previous, Graph* out, std::vector<Diag>* errors = nullptr,
          std::vector<Diag>* notes = nullptr)
{
    std::vector<Diag> e, n;
    const bool ok = CodeToGraph(code, previous, out, errors ? errors : &e, notes ? notes : &n);
    if (!ok && !errors)
        for (const auto& d : e) std::printf("  line %d: %s\n", d.pos.line, d.msg.c_str());
    return ok;
}

Graph MustRead(const std::string& code, const Graph& previous = Graph{})
{
    Graph g;
    CHECK(Read(code, previous, &g));
    return g;
}

bool Has(const Graph& g, const std::string& key, const std::string& type)
{
    const Node* n = g.FindKey(key);
    return n && n->type == type;
}

std::map<uint64_t, int> Ids(const Graph& g)
{
    std::map<uint64_t, int> ids;
    for (const auto& e : Evaluate(g, {}).elements) ids[e.id]++;
    return ids;
}

}  // namespace

TEST(pipe_keys)
{
    const Graph g = MustRead("g = circle(count: 3) |> grid(count_x: 2, count_y: 1)\n"
        "output(g)\n");
    CHECK(Has(g, "g_circle", "circle") && Has(g, "g_grid", "grid"));
    CHECK(!g.FindKey("g"));
    const Node* grid = g.FindKey("g_grid");
    const Node* circle = g.FindKey("g_circle");
    CHECK(grid && circle && grid->In("geometry")->link.from == circle->id);
    CHECK(Evaluate(g, {}).elements.size() == 6);
}

TEST(nested_same_keys)
{
    const Graph pipe = MustRead("g = circle(count: 3) |> grid(count_x: 2, count_y: 5)\n"
        "output(g)\n");
    const Graph nested = MustRead("g = grid(geometry: circle(count: 3), count_x: 2, count_y: 5)\n"
        "output(g)\n");
    std::string why;
    CHECK(SameGraph(pipe, nested, &why));
    if (!why.empty()) std::printf("  %s\n", why.c_str());
}

TEST(chain_edit_keeps_keys)
{
    const Graph one = MustRead("g = grid(count_x: 2, count_y: 5)\n"
        "output(g)\n");
    CHECK(Has(one, "g", "grid"));
    const Graph two = MustRead("g = grid(count_x: 2, count_y: 5) |> repeat(count: 3)\n"
        "output(g)\n", one);
    CHECK(Has(two, "g", "grid") && Has(two, "g_repeat", "repeat"));

    const Graph chain = MustRead("g = circle() |> grid()\noutput(g)\n");
    const Graph cut = MustRead("g = grid()\noutput(g)\n", chain);
    CHECK(Has(cut, "g_grid", "grid") && !cut.FindKey("g"));
    // the kept grid's elements keep their ids
    const Graph alone = MustRead("g_grid = grid()\noutput(g_grid)\n");
    CHECK(Ids(cut) == Ids(alone));
}

TEST(same_kind_twice)
{
    const Graph g = MustRead("g = circle() |> grid() |> grid()\noutput(g)\n");
    CHECK(Has(g, "g_circle", "circle") && Has(g, "g_grid", "grid") && Has(g, "g_grid_2", "grid"));
    const Node* outer = g.FindKey("g_grid_2");
    const Node* inner = g.FindKey("g_grid");
    CHECK(outer && inner && outer->In("geometry")->link.from == inner->id);
}

TEST(explicit_key)
{
    const Graph g = MustRead("g = grid#keep(count_x: 2, count_y: 5) |> repeat()\n"
        "output(g)\n");
    CHECK(Has(g, "keep", "grid") && Has(g, "g_repeat", "repeat"));
}

TEST(pipe_positional_skips_geometry)
{
    const Graph g = MustRead("g = grid(count_x: 2, count_y: 5)\n"
        "s = g |> set_source(3)\n"
        "output(s)\n");
    for (const auto& e : Evaluate(g, {}).elements) CHECK(e.source == 3);
}

TEST(pipe_continues_on_next_line)
{
    const Graph g = MustRead("g = circle(count: 3)\n"
        "  |> grid(count_x: 2, count_y: 5)\n"
        "output(g)\n");
    CHECK(Has(g, "g_circle", "circle") && Has(g, "g_grid", "grid"));
}

TEST(level_arg)
{
    const Graph g = MustRead("h = circle() |> grid()\nr = h |> set_rotation(rot(0, 0, 9), level: h_circle)\noutput(r)\n");
    CHECK(g.FindKey("r") && g.FindKey("r")->level == "h_circle");
    const Graph leaves = MustRead("h = circle() |> grid()\nr = h |> set_rotation(rot(0, 0, 9), level: leaves, space: world)\noutput(r)\n");
    CHECK(leaves.FindKey("r") && leaves.FindKey("r")->level == "leaves" && leaves.FindKey("r")->space == 1);

    for (const char* ref : {"nosuch", "h"}) {  // h is the chain's variable, not a key
        Graph bad;
        std::vector<Diag> errors;
        CHECK(!Read(std::string("h = circle() |> grid()\nr = h |> set_rotation(rot(0, 0, 9), level: ") + ref + ")\noutput(r)\n",
                    Graph{}, &bad, &errors));
        CHECK(!errors.empty() && errors[0].pos.line == 2 && errors[0].msg.find("is not a level upstream") != std::string::npos);
    }
    // a placement on another branch is not upstream
    Graph other;
    std::vector<Diag> errors;
    CHECK(!Read("a = grid()\nb = circle()\nr = a |> set_rotation(rot(0, 0, 9), level: b)\noutput(r)\n", Graph{}, &other, &errors));
}

TEST(numbering_args)
{
    const Graph g = MustRead("h = circle() |> grid()\n"
                             "a = h |> store(\"n\", index(within: parent), level: leaves)\n"
                             "b = a |> store(\"m\", index(level: h_grid), level: leaves)\n"
                             "c = b |> store(\"k\", count(levels: h_grid..h_circle), level: leaves)\n"
                             "d = c |> store(\"w\", world.position, level: leaves)\noutput(d)\n");
    int found = 0;
    for (const Node& n : g.nodes) {
        if (n.type == "index" && n.setting == 1) found++;
        if (n.type == "index" && n.setting == 2 && n.level == "h_grid") found++;
        if (n.type == "count" && n.setting == 3 && n.level == "h_grid..h_circle") found++;
        if (n.type == "world_position") found++;
    }
    CHECK(found == 4);
    // a counted range differs per element: not for a structural input
    Graph bad;
    std::vector<Diag> errors;
    CHECK(!Read("h = circle() |> grid()\np = points(count(within: parent))\noutput(p)\n", Graph{}, &bad, &errors));
    CHECK(!errors.empty() && errors[0].msg.find("cannot vary per element") != std::string::npos);
}

TEST(pipe_into_no_geometry_errors)
{
    for (const char* code : {"g = circle() |> layer_set(1)\noutput(g)\n", "g = circle() |> sin()\noutput(g)\n"}) {
        Graph g;
        std::vector<Diag> errors;
        CHECK(!Read(code, Graph{}, &g, &errors));
        CHECK(!errors.empty() && errors[0].msg.find("this function takes no geometry") != std::string::npos);
    }
}

namespace {

// prints g, reads it back over g: the same graph; returns the code
std::string PrintBack(const Graph& g, Graph* back = nullptr)
{
    const std::string code = GraphToCode(g);
    Graph b;
    CHECK(Read(code, g, &b));
    std::string why;
    const bool same = SameGraph(g, b, &why);
    if (!same) std::printf("  not the same: %s\n--- code:\n%s", why.c_str(), code.c_str());
    CHECK(same);
    if (back) *back = b;
    return code;
}

bool HasLine(const std::string& code, const std::string& line)
{
    return ("\n" + code).find("\n" + line + "\n") != std::string::npos;
}

}  // namespace

TEST(print_chain)
{
    const Graph g = MustRead("g = circle(count: 3) |> grid(count_x: 2, count_y: 5)\n"
        "output(g)\n");
    const std::string code = PrintBack(g);
    CHECK(HasLine(code, "g = circle(count: 3) |> grid(count_x: 2)"));
    if (!HasLine(code, "g = circle(count: 3) |> grid(count_x: 2)")) std::printf("%s", code.c_str());
}

TEST(print_one_stage_chain)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "g_grid", 0, 0);
    const uint32_t out = AddNode(g, "output", "out", 0, 0);
    g.Find(out)->In("geometry")->link = {grid, 0};
    const std::string code = PrintBack(g);
    CHECK(code.find("g_grid = grid(") != std::string::npos);
    Graph fresh;
    CHECK(Read(code, Graph{}, &fresh) && Has(fresh, "g_grid", "grid"));
}

TEST(print_mixed_keys)
{
    const Graph one = MustRead("g = grid(count_x: 2, count_y: 5)\n"
        "output(g)\n");
    const Graph two = MustRead("g = grid(count_x: 2, count_y: 5) |> repeat(count: 3)\n"
        "output(g)\n", one);
    const std::string code = PrintBack(two);
    CHECK(HasLine(code, "g = grid#g(count_x: 2) |> repeat(count: 3)"));
    Graph fresh;
    CHECK(Read(code, Graph{}, &fresh) && Has(fresh, "g", "grid") && Has(fresh, "g_repeat", "repeat"));
}

TEST(print_same_kind)
{
    const Graph g = MustRead("g = circle() |> grid() |> grid()\noutput(g)\n");
    const std::string code = PrintBack(g);
    CHECK(HasLine(code, "g = circle() |> grid#g_grid() |> grid#g_grid_2()"));
    // the first grid deleted in the text: the second keeps its key
    Graph cut;
    CHECK(Read("g = circle() |> grid#g_grid_2()\noutput(g)\n", g, &cut));
    CHECK(Has(cut, "g_grid_2", "grid") && !cut.FindKey("g_grid"));
}

TEST(print_level_space)
{
    const Graph g = MustRead("h = circle() |> grid()\n"
                             "s = h |> set_position(vec(0, 0, 0), level: leaves, space: world)\n"
                             "a = s |> store(\"n\", index(within: parent), level: h_circle)\n"
                             "b = a |> store(\"k\", count(levels: h_grid..h_circle), level: leaves)\n"
                             "c = b |> store(\"r\", rank(world.position.x), level: leaves)\noutput(c)\n");
    const std::string code = PrintBack(g);
    CHECK(code.find("level: leaves, space: world)") != std::string::npos);
    CHECK(code.find("index(within: parent)") != std::string::npos);
    CHECK(code.find("count(levels: h_grid..h_circle)") != std::string::npos);
    CHECK(code.find("level: h_circle)") != std::string::npos);
    if (code.find("index(within: parent)") == std::string::npos) std::printf("%s", code.c_str());
}

TEST(print_single_node_statements)
{
    // Single-node statements use pipes without introducing explicit keys.
    for (const char* c : {"g = points(5)\ng = g |> set_position(position + vec(0, 1, 0))\noutput(g)\n",
                          "c = circle(count: 3, radius: 10)\n"
        "g = grid(geometry: c, count_x: 2, count_y: 1, spacing_x: 100, spacing_y: 100)\n"
        "output(g)\n",
                          "a = grid(count_x: 2, count_y: 5)\n"
        "b = a |> set_source(3)\n"
        "output(b)\n"}) {
        const Graph g = MustRead(c);
        const std::string code = GraphToCode(g);
        CHECK(code.find("|>") != std::string::npos && code.find('#') == std::string::npos);
        if (code.find("|>") == std::string::npos) std::printf("%s", code.c_str());
    }
}

// ---- final review fixes (I3, I4) ----

TEST(flatten_levels_partial)
{
    // h |> flatten(levels: K1..K2) collapses those levels only, and reads back from its code (I3)
    const Graph g = MustRead("h = circle(count: 3) |> grid(count_x: 2, count_y: 1) |> repeat(count: 2)\n"
        "f = h |> flatten(levels: h_grid..h_circle)\n"
        "output(f)\n");
    dxg::EvalResult res;
    const EvalContext ctx;
    Evaluator ev(g, ctx, res);
    const GeoPtr f = ev.Geo(g.FindKey("f")->id, 0);
    CHECK(f->count == 2 && LeafCount(*f, 1000) == 12);
    CHECK(res.warnings.empty());
    const std::string code = PrintBack(g);
    CHECK(code.find("levels: h_grid..h_circle") != std::string::npos);
    const Graph whole = MustRead("h = circle(count: 3) |> grid(count_x: 2, count_y: 1) |> repeat(count: 2)\n"
        "output(h)\n");
    CHECK(dxg::FormatElements(Evaluate(g, {})) == dxg::FormatElements(Evaluate(whole, {})));
}

TEST(print_chain_with_one_more_statement)
{
    // the chain's output feeds one more geometry statement: the chain is still one |> line (I4)
    for (const char* tail : {"r = h |> set_rotation(rot(0, 0, 9), level: h_circle)\noutput(r)\n", "f = h |> flatten()\noutput(f)\n"}) {
        const Graph g = MustRead(std::string("h = circle(count: 3) |> grid(count_x: 2, count_y: 5)\n") + tail);
        const std::string code = PrintBack(g);
        CHECK(HasLine(code, "h = circle(count: 3) |> grid(count_x: 2)"));
        if (!HasLine(code, "h = circle(count: 3) |> grid(count_x: 2)")) std::printf("%s", code.c_str());
    }
}
