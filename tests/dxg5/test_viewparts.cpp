#include "dxg5/edit.h"
#include "dxg5/viewparts.h"
#include "test.h"

using namespace dx5;

TEST(viewparts_roundtrip_v5)
{
    Graph g = DefaultPreset().graph;
    const Node* grid = g.FindKey("g");
    Node* scale = g.FindKey("s");
    CHECK(grid && scale && scale->In("geometry"));
    if (!grid || !scale || !scale->In("geometry")) return;
    Link& wire = scale->In("geometry")->link;
    CHECK(wire.from == grid->id && wire.output == 0);
    const Reroute r{NewViewId(g), 300, 40, grid->id, 0, 0};
    g.reroutes.push_back(r);
    wire.via = r.id;
    Frame f;
    f.id = NewViewId(g);
    f.name = "Grid part";
    f.color = 0x1000000 | 0x336699;
    f.nodes = {"g"};
    f.reroutes = {r.id};
    g.frames.push_back(f);

    const std::string text = Serialize(g);
    CHECK(text.rfind("DupliX graph 5\n", 0) == 0);
    CHECK(text.find("frame " + std::to_string(f.id) + " 0 336699 Grid part\n") != std::string::npos);
    Graph back;
    CHECK(Parse(text, &back));
    const Graph& saved = back;
    const Reroute* rr = saved.FindReroute(r.id);
    const Frame* ff = saved.FindFrame(f.id);
    CHECK(back.reroutes.size() == 1 && rr && rr->x == 300 && rr->y == 40 && rr->fromNode == grid->id);
    CHECK(back.frames.size() == 1 && ff && ff->name == f.name && ff->color == f.color);
    CHECK(ff && ff->nodes == f.nodes && ff->reroutes == f.reroutes);
    CHECK(FrameOfNode(saved, "g") == f.id && FrameOfReroute(saved, r.id) == f.id);
    const Node* sc = saved.FindKey("s");
    CHECK(sc && sc->In("geometry") && sc->In("geometry")->link.via == r.id);
    CHECK(Serialize(back) == text);
}

TEST(viewparts_old_version_reads_without_parts)
{
    const std::string current = Serialize(DefaultPreset().graph);
    std::string old = current;
    old.replace(0, old.find('\n'), "DupliX graph 4");
    Graph back;
    CHECK(Parse(old, &back));
    CHECK(back.frames.empty() && back.reroutes.empty());
    CHECK(Serialize(back) == current);
}

TEST(viewparts_frame_name_with_spaces_escaped)
{
    Graph g = DefaultPreset().graph;
    Frame f;
    f.id = NewViewId(g);
    f.name = "A  b\\c";
    f.nodes = {"g"};
    g.frames.push_back(f);
    const std::string text = Serialize(g);
    CHECK(text.find("frame " + std::to_string(f.id) + " 0 - A  b\\\\c\n") != std::string::npos);
    Graph back;
    CHECK(Parse(text, &back));
    const Frame* ff = back.FindFrame(f.id);
    CHECK(ff && ff->name == f.name && ff->color == 0);

    g.frames[0].name = "  leading\ntrailing  ";
    g.frames[0].color = 0x1000000;
    const std::string black = Serialize(g);
    CHECK(black.find(" 0 000000   leading\\ntrailing  \n") != std::string::npos);
    CHECK(Parse(black, &back));
    ff = back.FindFrame(f.id);
    CHECK(ff && ff->name == g.frames[0].name && ff->color == 0x1000000);
}

TEST(tidy_drops_unused_reroute)
{
    Graph g;
    const uint32_t node = AddNode(g, "grid", "g", 0, 0);
    const uint32_t root = NewViewId(g), leaf = NewViewId(g);
    g.reroutes = {{root, 0, 0, node, 0, 0}, {leaf, 0, 0, 0, 0, root}};
    CHECK(TidyViewParts(g));
    CHECK(g.reroutes.empty());
    CHECK(!TidyViewParts(g));
}

TEST(tidy_clears_via_of_other_source)
{
    Graph g;
    const uint32_t first = AddNode(g, "grid", "a", 0, 0);
    const uint32_t second = AddNode(g, "grid", "b", 0, 0);
    const uint32_t out = AddNode(g, "output", "out", 0, 0);
    const uint32_t r = NewViewId(g);
    g.reroutes.push_back({r, 0, 0, first, 0, 0});
    Link& wire = g.Find(out)->In("geometry")->link;
    wire = {first, 0, r};
    CHECK(!TidyViewParts(g));
    wire.from = second;
    CHECK(TidyViewParts(g));
    CHECK(wire.from == second && wire.output == 0 && wire.via == 0);
    CHECK(g.reroutes.empty());
}

TEST(tidy_drops_empty_frame_and_reparents)
{
    Graph g;
    AddNode(g, "grid", "g", 0, 0);
    Frame parent, child;
    parent.id = NewViewId(g);
    child.id = NewViewId(g);
    child.parent = parent.id;
    child.nodes = {"g"};
    g.frames = {parent, child};
    CHECK(!TidyViewParts(g));
    g.nodes.clear();
    CHECK(TidyViewParts(g));
    CHECK(g.frames.empty());
}

TEST(tidy_drops_missing_members)
{
    Graph g;
    AddNode(g, "grid", "g", 0, 0);
    Frame f;
    f.id = NewViewId(g);
    f.nodes = {"missing", "g"};
    f.parent = 900;
    f.reroutes = {901};
    g.frames.push_back(f);
    CHECK(TidyViewParts(g));
    const Frame* ff = g.FindFrame(f.id);
    CHECK(ff && ff->nodes == std::vector<std::string>{"g"} && !ff->parent && ff->reroutes.empty());
    CHECK(FrameOfNode(g, "missing") == 0 && FrameOfReroute(g, 901) == 0);
    CHECK(!TidyViewParts(g));
}

TEST(tidy_frame_drops_empty_self_parent)
{
    Graph g;
    CHECK(Parse("DupliX graph 5\nframe 5 5 - X\n", &g));
    CHECK(g.frames.empty());
}

TEST(tidy_frame_drops_empty_mutual_parents)
{
    Graph g;
    CHECK(Parse("DupliX graph 5\nframe 5 6 - X\nframe 6 5 - Y\n", &g));
    CHECK(g.frames.empty());
}

TEST(tidy_frame_breaks_cycle_and_keeps_members)
{
    Graph g;
    CHECK(Parse("DupliX graph 5\n"
                "node 1 grid 0 0 a\nnode 2 grid 0 0 b\nnode 3 grid 0 0 c\n"
                "frame 4 5 - Tail\nfnode 4 a\n"
                "frame 5 6 - X\nfnode 5 b\n"
                "frame 6 5 - Y\nfnode 6 c\n", &g));
    CHECK(g.frames.size() == 3);
    CHECK(FrameOfNode(g, "a") == 4 && FrameOfNode(g, "b") == 5 && FrameOfNode(g, "c") == 6);
    const Frame* tail = g.FindFrame(4);
    const Frame* x = g.FindFrame(5);
    const Frame* y = g.FindFrame(6);
    CHECK(tail && x && y && tail->parent == x->id && x->parent == y->id && y->parent == 0);
    CHECK(!TidyViewParts(g));
}

TEST(viewparts_in_group_body_saved)
{
    Graph g;
    CHECK(Parse("DupliX graph 4\n"
                "group layout 0\ngout geometry geometry 0\n"
                "node 1 grid 0 0 g\nnode 2 group_output 0 0 out\nin 2 geometry link 1 0\nend\n", &g));
    CHECK(g.groups.size() == 1 && g.groups[0].body);
    if (g.groups.empty() || !g.groups[0].body) return;
    auto body = std::make_shared<Graph>(*g.groups[0].body);
    const uint32_t r = NewViewId(*body);
    body->reroutes.push_back({r, 10, 20, 1, 0, 0});
    body->Find(2)->In("geometry")->link.via = r;
    Frame f;
    f.id = NewViewId(*body);
    f.reroutes = {r};
    body->frames.push_back(f);
    g.groups[0].body = body;

    const std::string text = Serialize(g);
    Graph back;
    CHECK(Parse(text, &back));
    CHECK(back.frames.empty() && back.reroutes.empty());
    CHECK(back.groups.size() == 1 && back.groups[0].body);
    if (back.groups.empty() || !back.groups[0].body) return;
    const Graph& read = *back.groups[0].body;
    CHECK(read.FindReroute(r) && read.FindFrame(f.id));
    CHECK(FrameOfReroute(read, r) == f.id);
    CHECK(Serialize(back) == text);
}

TEST(viewparts_component_chain_reads_before_nodes)
{
    Graph g;
    CHECK(Parse("DupliX graph 5\n"
                "reroute 7 30 40 reroute 6\nreroute 6 10 20 node 1 1\n"
                "node 1 separate_xyz 0 0 source\nnode 2 grid 0 0 g\nin 2 count.x link 1 1 via 7\n", &g));
    const Node* grid = g.Find(2);
    CHECK(grid && grid->In("count"));
    if (!grid || !grid->In("count")) return;
    const Link& wire = grid->In("count")->part[0];
    CHECK(wire.from == 1 && wire.output == 1 && wire.via == 7);
    CHECK((ViaChain(g, wire) == std::vector<uint32_t>{7, 6}));
    uint32_t node = 0;
    int output = 0;
    RerouteRoot(g, 7, &node, &output);
    CHECK(node == 1 && output == 1);
    CHECK(NewViewId(g) == 8);
    const std::string text = Serialize(g);
    CHECK(text.find("in 2 count.x link 1 1 via 7\n") != std::string::npos);
    CHECK(text.find("reroute 7 30 40 reroute 6\n") != std::string::npos);
    Graph back;
    CHECK(Parse(text, &back) && Serialize(back) == text);
}

TEST(tidy_drops_broken_and_cyclic_reroutes)
{
    Graph g;
    CHECK(Parse("DupliX graph 5\n"
                "node 1 grid 0 0 g\nnode 2 output 0 0 out\nin 2 geometry link 1 0 via 3\n"
                "reroute 3 0 0 reroute 4\nreroute 4 0 0 reroute 3\n"
                "reroute 5 0 0 node 99 0\nreroute 6 0 0 reroute 99\n", &g));
    const Node* out = g.Find(2);
    CHECK(out && out->In("geometry") && out->In("geometry")->link.from == 1 && out->In("geometry")->link.via == 0);
    CHECK(g.reroutes.empty());
    uint32_t node = 99;
    int output = 99;
    RerouteRoot(g, 3, &node, &output);
    CHECK(node == 0 && output == 0);
}
