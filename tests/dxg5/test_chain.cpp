// design v5 20.5.2 and 20.5.3: |>, kind#key, the keys of a chain and their matching to the previous graph, level: etc.
#include "dxg5/eval.h"
#include "dxg5/lang.h"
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
    const Graph g = MustRead("g = circle(count: 3) |> grid(cx: 2, cy: 1)\noutput(g)\n");
    CHECK(Has(g, "g_circle", "circle") && Has(g, "g_grid", "grid"));
    CHECK(!g.FindKey("g"));
    const Node* grid = g.FindKey("g_grid");
    const Node* circle = g.FindKey("g_circle");
    CHECK(grid && circle && grid->In("elm")->link.from == circle->id);
    CHECK(Evaluate(g, {}).elements.size() == 6);
}

TEST(nested_same_keys)
{
    const Graph pipe = MustRead("g = circle(count: 3) |> grid(cx: 2)\noutput(g)\n");
    const Graph nested = MustRead("g = grid(elm: circle(count: 3), cx: 2)\noutput(g)\n");
    std::string why;
    CHECK(SameGraph(pipe, nested, &why));
    if (!why.empty()) std::printf("  %s\n", why.c_str());
}

TEST(chain_edit_keeps_keys)
{
    const Graph one = MustRead("g = grid(cx: 2)\noutput(g)\n");
    CHECK(Has(one, "g", "grid"));
    const Graph two = MustRead("g = grid(cx: 2) |> repeat(count: 3)\noutput(g)\n", one);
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
    CHECK(outer && inner && outer->In("elm")->link.from == inner->id);
}

TEST(explicit_key)
{
    const Graph g = MustRead("g = grid#keep(cx: 2) |> repeat()\noutput(g)\n");
    CHECK(Has(g, "keep", "grid") && Has(g, "g_repeat", "repeat"));
}

TEST(pipe_positional_skips_geometry)
{
    const Graph g = MustRead("g = grid(cx: 2)\ns = g |> set_source(3)\noutput(s)\n");
    for (const auto& e : Evaluate(g, {}).elements) CHECK(e.source == 3);
}

TEST(pipe_continues_on_next_line)
{
    const Graph g = MustRead("g = circle(count: 3)\n  |> grid(cx: 2)\noutput(g)\n");
    CHECK(Has(g, "g_circle", "circle") && Has(g, "g_grid", "grid"));
}

TEST(level_arg)
{
    const Graph g = MustRead("h = circle() |> grid()\nr = set_rotation(h, rot(0, 0, 9), level: h_circle)\noutput(r)\n");
    CHECK(g.FindKey("r") && g.FindKey("r")->level == "h_circle");
    const Graph leaves = MustRead("h = circle() |> grid()\nr = set_rotation(h, rot(0, 0, 9), level: leaves, space: world)\noutput(r)\n");
    CHECK(leaves.FindKey("r") && leaves.FindKey("r")->level == "leaves" && leaves.FindKey("r")->space == 1);

    for (const char* ref : {"nosuch", "h"}) {  // h is the chain's variable, not a key
        Graph bad;
        std::vector<Diag> errors;
        CHECK(!Read(std::string("h = circle() |> grid()\nr = set_rotation(h, rot(0, 0, 9), level: ") + ref + ")\noutput(r)\n",
                    Graph{}, &bad, &errors));
        CHECK(!errors.empty() && errors[0].pos.line == 2 && errors[0].msg.find("is not a level upstream") != std::string::npos);
    }
    // a placement on another branch is not upstream
    Graph other;
    std::vector<Diag> errors;
    CHECK(!Read("a = grid()\nb = circle()\nr = set_rotation(a, rot(0, 0, 9), level: b)\noutput(r)\n", Graph{}, &other, &errors));
}

TEST(numbering_args)
{
    const Graph g = MustRead("h = circle() |> grid()\n"
                             "a = store(h, \"n\", index(within: parent), level: leaves)\n"
                             "b = store(a, \"m\", index(level: h_grid), level: leaves)\n"
                             "c = store(b, \"k\", count(levels: h_grid..h_circle), level: leaves)\n"
                             "d = store(c, \"w\", world.position, level: leaves)\noutput(d)\n");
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
