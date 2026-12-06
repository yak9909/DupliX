#include "dxg5/edit.h"
#include "dxg5/lang.h"
#include "dxg5/rack2.h"
#include "dxg5/viewparts.h"
#include "test.h"

#include <utility>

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
    CHECK(text.rfind("DupliX graph " + std::to_string(kFormatVersion) + "\n", 0) == 0);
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
    CHECK(Parse("DupliX graph " + std::to_string(kFormatVersion) + "\n"
        "frame 5 5 - X\n", &g));
    CHECK(g.frames.empty());
}

TEST(tidy_frame_drops_empty_mutual_parents)
{
    Graph g;
    CHECK(Parse("DupliX graph " + std::to_string(kFormatVersion) + "\n"
        "frame 5 6 - X\n"
        "frame 6 5 - Y\n", &g));
    CHECK(g.frames.empty());
}

TEST(tidy_frame_breaks_cycle_and_keeps_members)
{
    Graph g;
    CHECK(Parse("DupliX graph " + std::to_string(kFormatVersion) + "\n"
        "node 1 grid 0 0 a\n"
        "node 2 grid 0 0 b\n"
        "node 3 grid 0 0 c\n"
        "frame 4 5 - Tail\n"
        "fnode 4 a\n"
        "frame 5 6 - X\n"
        "fnode 5 b\n"
        "frame 6 5 - Y\n"
        "fnode 6 c\n", &g));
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
    CHECK(Parse("DupliX graph " + std::to_string(kFormatVersion) + "\n"
        "group layout 0\n"
        "gout geometry geometry 0\n"
        "node 1 grid 0 0 g\n"
        "node 2 group_output 0 0 out\n"
        "in 2 geometry link 1 0\n"
        "end\n", &g));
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
    CHECK(Parse("DupliX graph " + std::to_string(kFormatVersion) + "\n"
        "reroute 7 30 40 reroute 6\n"
        "reroute 6 10 20 node 1 1\n"
        "node 1 separate_xyz 0 0 source\n"
        "node 2 set_position 0 0 g\n"
        "in 2 position.x link 1 1 via 7\n", &g));
    const Node* grid = g.Find(2);
    CHECK(grid && grid->In("position"));
    if (!grid || !grid->In("position")) return;
    const Link& wire = grid->In("position")->part[0];
    CHECK(wire.from == 1 && wire.output == 1 && wire.via == 7);
    CHECK((ViaChain(g, wire) == std::vector<uint32_t>{7, 6}));
    uint32_t node = 0;
    int output = 0;
    RerouteRoot(g, 7, &node, &output);
    CHECK(node == 1 && output == 1);
    CHECK(NewViewId(g) == 8);
    const std::string text = Serialize(g);
    CHECK(text.find("in 2 position.x link 1 1 via 7\n") != std::string::npos);
    CHECK(text.find("reroute 7 30 40 reroute 6\n") != std::string::npos);
    Graph back;
    CHECK(Parse(text, &back) && Serialize(back) == text);
}

TEST(tidy_drops_broken_and_cyclic_reroutes)
{
    Graph g;
    CHECK(Parse("DupliX graph " + std::to_string(kFormatVersion) + "\n"
        "node 1 grid 0 0 g\n"
        "node 2 output 0 0 out\n"
        "in 2 geometry link 1 0 via 3\n"
        "reroute 3 0 0 reroute 4\n"
        "reroute 4 0 0 reroute 3\n"
        "reroute 5 0 0 node 99 0\n"
        "reroute 6 0 0 reroute 99\n", &g));
    const Node* out = g.Find(2);
    CHECK(out && out->In("geometry") && out->In("geometry")->link.from == 1 && out->In("geometry")->link.via == 0);
    CHECK(g.reroutes.empty());
    uint32_t node = 99;
    int output = 99;
    RerouteRoot(g, 3, &node, &output);
    CHECK(node == 0 && output == 0);
}

namespace {

uint32_t AddVia(Graph& g, Link& link, double x = 120, double y = 80)
{
    const uint32_t id = NewViewId(g);
    g.reroutes.push_back({id, x, y, link.from, link.output, 0});
    link.via = id;
    return id;
}

uint32_t AddFrame(Graph& g, std::vector<std::string> keys)
{
    Frame frame;
    frame.id = NewViewId(g);
    frame.nodes = std::move(keys);
    g.frames.push_back(frame);
    return frame.id;
}

}  // namespace

TEST(join_makes_frame)
{
    Graph g;
    AddNode(g, "grid", "a", 0, 0);
    AddNode(g, "grid", "b", 100, 0);
    CHECK(JoinInFrame(g, {}, {}) == 0 && g.frames.empty());
    const uint32_t id = JoinInFrame(g, {"a", "b"}, {});
    const Frame* frame = g.FindFrame(id);
    CHECK(id != 0 && g.frames.size() == 1);
    CHECK(frame && frame->parent == 0 && frame->name == "Frame");
    CHECK((frame && frame->nodes == std::vector<std::string>{"a", "b"}));
    CHECK(RenameFrame(g, id, "Geometry"));
    CHECK(frame && frame->name == "Geometry");
    CHECK(RenameFrame(g, id, ""));
    CHECK(frame && frame->name == "Frame");
}

TEST(join_moves_out_of_old_frame)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t b = AddNode(g, "set_scale", "b", 100, 0);
    AddNode(g, "grid", "c", 200, 0);
    Link& wire = g.Find(b)->In("geometry")->link;
    wire = {a, 0};
    const uint32_t via = AddVia(g, wire);
    const uint32_t old = AddFrame(g, {"a", "b"});
    g.FindFrame(old)->reroutes = {via};

    const uint32_t id = JoinInFrame(g, {"a", "c"}, {via});
    const Frame* frame = g.FindFrame(id);
    const Frame* previous = g.FindFrame(old);
    CHECK(frame && frame->parent == 0);
    CHECK((frame && frame->nodes == std::vector<std::string>{"a", "c"}));
    CHECK(frame && frame->reroutes == std::vector<uint32_t>{via});
    CHECK(previous && previous->nodes == std::vector<std::string>{"b"} && previous->reroutes.empty());
    CHECK(wire.via == via && g.FindReroute(via));
}

TEST(join_parent_is_innermost_common)
{
    for (bool childFirst : {false, true}) {
        Graph g;
        AddNode(g, "grid", "a", 0, 0);
        AddNode(g, "grid", "b", 100, 0);
        const uint32_t outer = AddFrame(g, {});
        const uint32_t parent = AddFrame(g, {"b"});
        const uint32_t child = AddFrame(g, {"a"});
        g.FindFrame(parent)->parent = outer;
        g.FindFrame(child)->parent = parent;
        if (childFirst) std::swap(g.frames.front(), g.frames.back());

        const Frame* frame = g.FindFrame(JoinInFrame(g, {"a", "b"}, {}));
        CHECK(frame && frame->parent == parent);
        CHECK(!g.FindFrame(child));
        CHECK(g.FindFrame(parent) && g.FindFrame(outer));
    }
}

TEST(remove_frame_keeps_contents)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t b = AddNode(g, "set_scale", "b", 100, 0);
    Link& wire = g.Find(b)->In("geometry")->link;
    wire = {a, 0};
    const uint32_t via = AddVia(g, wire);
    const uint32_t parent = AddFrame(g, {});
    const uint32_t removed = AddFrame(g, {"a"});
    const uint32_t child = AddFrame(g, {"b"});
    g.FindFrame(removed)->parent = parent;
    g.FindFrame(removed)->reroutes = {via};
    g.FindFrame(child)->parent = removed;

    CHECK(RemoveFrame(g, removed));
    CHECK(!g.FindFrame(removed));
    CHECK(FrameOfNode(g, "a") == parent && FrameOfReroute(g, via) == parent);
    CHECK(g.FindFrame(child) && g.FindFrame(child)->parent == parent);
    CHECK(FrameOfNode(g, "b") == child && wire.via == via);
    CHECK(!RemoveFrame(g, removed));
}

TEST(remove_from_frame_to_parent)
{
    for (bool childFirst : {false, true}) {
        Graph g;
        const uint32_t a = AddNode(g, "grid", "a", 0, 0);
        const uint32_t b = AddNode(g, "set_scale", "b", 100, 0);
        Link& wire = g.Find(b)->In("geometry")->link;
        wire = {a, 0};
        const uint32_t via = AddVia(g, wire);
        const uint32_t parent = AddFrame(g, {"b"});
        const uint32_t child = AddFrame(g, {"a"});
        g.FindFrame(child)->parent = parent;
        g.FindFrame(child)->reroutes = {via};
        if (childFirst) std::swap(g.frames.front(), g.frames.back());

        CHECK(RemoveFromFrame(g, {"a", "b"}, {via}));
        CHECK(g.frames.size() == 1 && !g.FindFrame(child));
        CHECK(FrameOfNode(g, "a") == parent && FrameOfReroute(g, via) == parent);
        CHECK(FrameOfNode(g, "b") == 0 && wire.via == via);
        CHECK(!RemoveFromFrame(g, {"b"}, {}));
    }
}

TEST(frame_box_from_contents)
{
    Graph g;
    AddNode(g, "grid", "a", -20, 40);
    AddNode(g, "grid", "b", 100, -30);
    const uint32_t frame = AddFrame(g, {"a", "b"});
    const FrameLayout at{[](const Node& n) { return Box{n.x, n.y, n.x + 50, n.y + 20}; }};

    const Box nodes = FrameBox(g, frame, at);
    CHECK(nodes.l == -32 && nodes.t == -64 && nodes.r == 162 && nodes.b == 72);

    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 180, 80});
    g.FindFrame(frame)->reroutes = {via};
    const Box withReroute = FrameBox(g, frame, at);
    CHECK(withReroute.l == -32 && withReroute.t == -64 && withReroute.r == 198 && withReroute.b == 98);
}

TEST(move_frame_moves_nested)
{
    Graph g;
    AddNode(g, "grid", "a", 20, 30);
    AddNode(g, "grid", "outside", 50, 60);
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 40, 50});
    const uint32_t parent = AddFrame(g, {});
    const uint32_t child = AddFrame(g, {"a"});
    g.FindFrame(child)->parent = parent;
    g.FindFrame(child)->reroutes = {via};

    CHECK(MoveFrame(g, parent, 10, 5));
    CHECK(g.FindKey("a")->x == 30 && g.FindKey("a")->y == 35);
    CHECK(g.FindReroute(via)->x == 50 && g.FindReroute(via)->y == 55);
    CHECK(g.FindKey("outside")->x == 50 && g.FindKey("outside")->y == 60);
}

TEST(frame_at_innermost)
{
    Graph g;
    AddNode(g, "grid", "a", 20, 30);
    const uint32_t parent = AddFrame(g, {});
    const uint32_t child = AddFrame(g, {"a"});
    g.FindFrame(child)->parent = parent;
    const FrameLayout at{[](const Node& n) { return Box{n.x, n.y, n.x + 50, n.y + 20}; }};

    for (bool childFirst : {false, true}) {
        if (childFirst) std::swap(g.frames.front(), g.frames.back());
        const Box box = FrameBox(g, parent, at);
        CHECK(box.l == -4 && box.t == -38 && box.r == 94 && box.b == 74);
        CHECK(FrameAt(g, {30, 40}, at) == child);
        CHECK(FrameAt(g, {30, -20}, at) == parent);
        CHECK(FrameAt(g, {200, 200}, at) == 0);
    }
}


TEST(attach_to_frame_membership)
{
    Graph g;
    const uint32_t loose = AddNode(g, "grid", "loose", 0, 0);
    const uint32_t nested = AddNode(g, "grid", "nested", 40, 40);
    AddNode(g, "grid", "anchor", 100, 80);
    AddNode(g, "grid", "other", 200, 80);
    const uint32_t parent = AddFrame(g, {"nested"});
    const uint32_t child = AddFrame(g, {"anchor"});
    const uint32_t other = AddFrame(g, {"other"});
    g.FindFrame(child)->parent = parent;

    CHECK(CanAttachToFrame(g, loose, parent));
    CHECK(AttachToFrame(g, {loose, loose}, parent));
    CHECK(FrameOfNode(g, "loose") == parent);
    CHECK(g.FindFrame(parent)->nodes.size() == 2);
    CHECK(!CanAttachToFrame(g, loose, parent));
    CHECK(!AttachToFrame(g, {loose}, parent));
    CHECK(CanAttachToFrame(g, nested, child));
    CHECK(AttachToFrame(g, {nested}, child));
    CHECK(FrameOfNode(g, "nested") == child);
    CHECK(!AttachToFrame(g, {nested}, other));
    CHECK(!AttachToFrame(g, {nested}, parent));
    CHECK(FrameOfNode(g, "nested") == child);
    CHECK(!CanAttachToFrame(g, parent, child));
    CHECK(!AttachToFrame(g, {parent, child}, child));
    CHECK(AttachToFrame(g, {other}, child));
    CHECK(g.FindFrame(other)->parent == child);
    CHECK(g.Find(nested)->x == 40 && g.Find(nested)->y == 40);
}

TEST(attach_reroute_to_frame)
{
    Graph g = DefaultPreset().graph;
    Link& wire = g.FindKey("s")->In("geometry")->link;
    const uint32_t via = AddVia(g, wire);
    const uint32_t parent = AddFrame(g, {"g"});
    const uint32_t child = AddFrame(g, {"s"});
    g.FindFrame(child)->parent = parent;

    CHECK(FrameOfReroute(g, via) == 0);
    CHECK(AttachToFrame(g, {via}, parent));
    CHECK(FrameOfReroute(g, via) == parent);
    CHECK(AttachToFrame(g, {via}, child));
    CHECK(g.FindFrame(parent)->reroutes.empty());
    CHECK(g.FindFrame(child)->reroutes == std::vector<uint32_t>{via});
    CHECK(!AttachToFrame(g, {via}, child));
    CHECK(!AttachToFrame(g, {via}, parent));
    CHECK(FrameOfReroute(g, via) == child);
    CHECK(wire.via == via);
}

TEST(detach_from_frames_to_root)
{
    Graph g = DefaultPreset().graph;
    const uint32_t scale = g.FindKey("s")->id;
    Link& wire = g.Find(scale)->In("geometry")->link;
    const uint32_t via = AddVia(g, wire);
    const uint32_t parent = AddFrame(g, {"g"});
    const uint32_t inner = AddFrame(g, {"s"});
    const uint32_t child = AddFrame(g, {"out"});
    g.FindFrame(inner)->parent = parent;
    g.FindFrame(inner)->reroutes = {via};
    g.FindFrame(child)->parent = inner;

    CHECK(DetachFromFrames(g, {scale, via, child}));
    CHECK(FrameOfNode(g, "s") == 0);
    CHECK(FrameOfReroute(g, via) == 0);
    CHECK(g.FindFrame(child) && g.FindFrame(child)->parent == 0);
    CHECK(FrameOfNode(g, "out") == child);
    CHECK(FrameOfNode(g, "g") == parent);
    CHECK(!g.FindFrame(inner));
    CHECK(wire.via == via && g.FindReroute(via));
    CHECK(!DetachFromFrames(g, {scale, via, child}));
}

TEST(frame_to_attach_uses_draw_order_and_skips_selection)
{
    Graph g;
    AddNode(g, "grid", "a", 20, 30);
    AddNode(g, "grid", "b", 20, 30);
    const uint32_t child = AddFrame(g, {"a"});
    const uint32_t parent = AddFrame(g, {});
    const uint32_t overlay = AddFrame(g, {"b"});
    g.FindFrame(child)->parent = parent;
    const FrameLayout at{[](const Node& n) { return Box{n.x, n.y, n.x + 50, n.y + 20}; }};

    CHECK(FrameToAttach(g, {30, 40}, at, {}) == child);
    CHECK(FrameToAttach(g, {30, 40}, at, {child}) == overlay);
    CHECK(FrameToAttach(g, {30, 40}, at, {child, overlay}) == parent);
    CHECK(FrameToAttach(g, {30, 40}, at, {child, overlay, parent}) == 0);
    CHECK(FrameToAttach(g, {200, 200}, at, {}) == 0);
}

TEST(connect_replaces_via)
{
    Graph g = DefaultPreset().graph;
    const uint32_t other = AddNode(g, "grid", "other", 0, 0);
    Node* scale = g.FindKey("s");
    Link& wire = scale->In("geometry")->link;
    const uint32_t via = AddVia(g, wire);
    CHECK(Connect(g, other, 0, scale->id, "geometry", nullptr));
    CHECK(wire.from == other && wire.via == 0);
    CHECK(!g.FindReroute(via));

    const uint32_t scaleId = scale->id;
    CHECK(LinkMacro(g, scaleId, "scale.x", false, 1));
    CHECK(LinkMacro(g, scaleId, "scale.y", false, 1));
    InputSlot* count = g.Find(scaleId)->In("scale");
    const uint32_t x = AddVia(g, count->part[0]);
    const uint32_t y = AddVia(g, count->part[1]);
    CHECK(Connect(g, g.FindKey("i1")->id, 0, scaleId, "scale", nullptr));
    CHECK(count->link.from == g.FindKey("i1")->id && count->link.via == 0);
    CHECK(!HasAdapter(*count));
    CHECK(!g.FindReroute(x) && !g.FindReroute(y));
}

TEST(disconnect_drops_reroute)
{
    Graph g = DefaultPreset().graph;
    Node* scale = g.FindKey("s");
    const uint32_t via = AddVia(g, scale->In("geometry")->link);
    CHECK(Disconnect(g, scale->id, "geometry"));
    CHECK(!scale->In("geometry")->link.via && !g.FindReroute(via));
}

TEST(remove_node_drops_its_reroutes)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t via = AddVia(g, g.FindKey("s")->In("geometry")->link);
    const uint32_t frame = AddFrame(g, {"g", "s"});
    g.FindFrame(frame)->reroutes = {via};
    CHECK(RemoveNode(g, grid));
    CHECK(!g.FindReroute(via));
    const Frame* kept = g.FindFrame(frame);
    CHECK(kept && kept->nodes == std::vector<std::string>{"s"} && kept->reroutes.empty());
}

TEST(code_reapply_keeps_parts)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    Link& output = g.FindKey("out")->In("geometry")->link;
    output = {grid, 0};
    const uint32_t via = AddVia(g, output);
    const uint32_t frame = AddFrame(g, {"g", "s"});
    CHECK(ApplyCode(g, GraphToCode(g), nullptr, nullptr));
    const Frame* kept = g.FindFrame(frame);
    CHECK((kept && kept->nodes == std::vector<std::string>{"g", "s"}));
    const Reroute* reroute = g.FindReroute(via);
    CHECK(reroute && reroute->fromNode == grid && reroute->x == 120 && reroute->y == 80);
    CHECK(g.FindKey("out")->In("geometry")->link.via == via);

    CHECK(ApplyCode(g, "g = circle()\ns = g |> set_scale(scale: 1)\noutput(g)\n", nullptr, nullptr));
    const uint32_t circle = g.FindKey("g")->id;
    CHECK(circle != grid);
    reroute = g.FindReroute(via);
    CHECK(reroute && reroute->fromNode == circle);
    CHECK(g.FindKey("out")->In("geometry")->link.via == via);
}

TEST(code_reapply_drops_gone)
{
    Graph g = DefaultPreset().graph;
    const uint32_t via = AddVia(g, g.FindKey("s")->In("geometry")->link);
    const uint32_t gone = AddFrame(g, {"g"});
    const uint32_t kept = AddFrame(g, {"s"});
    CHECK(ApplyCode(g, "c = circle()\ns = c |> set_scale(scale: 1)\noutput(s)\n", nullptr, nullptr));
    CHECK(!g.FindKey("g") && !g.FindFrame(gone) && !g.FindReroute(via));
    CHECK(g.FindFrame(kept));
    CHECK(g.FindKey("s")->In("geometry")->link.via == 0);
}

TEST(code_text_unchanged_by_parts)
{
    Graph g = DefaultPreset().graph;
    const std::string code = GraphToCode(g);
    const auto chains = RackModel(g);
    const uint32_t via = AddVia(g, g.FindKey("s")->In("geometry")->link);
    const uint32_t frame = AddFrame(g, {"g", "s"});
    g.FindFrame(frame)->reroutes = {via};
    CHECK(GraphToCode(g) == code);
    const auto withParts = RackModel(g);
    CHECK(withParts.size() == chains.size());
    for (size_t i = 0; i < chains.size() && i < withParts.size(); ++i)
        CHECK(withParts[i].name == chains[i].name);
}

TEST(copy_frame_with_contents)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t b = AddNode(g, "set_scale", "b", 200, 0);
    Link& wire = g.Find(b)->In("geometry")->link;
    wire = {a, 0};
    const uint32_t root = AddVia(g, wire);
    const uint32_t leaf = NewViewId(g);
    g.reroutes.push_back({leaf, 160, 40, 0, 0, root});
    wire.via = leaf;
    const uint32_t parent = AddFrame(g, {"a"});
    const uint32_t child = AddFrame(g, {"b"});
    g.FindFrame(child)->parent = parent;
    g.FindFrame(child)->reroutes = {leaf};
    const auto ids = PasteNodes(g, CopyNodes(g, {parent}), 400, 100, nullptr);
    CHECK(ids.size() == 6);
    if (ids.size() != 6) return;
    const Node* pastedA = g.Find(ids[0]);
    const Node* pastedB = g.Find(ids[1]);
    CHECK(pastedA && pastedB && pastedA->key != "a" && pastedB->key != "b");
    if (!pastedA || !pastedB) return;
    const std::vector<uint32_t> chain = ViaChain(g, pastedB->In("geometry")->link);
    CHECK(chain.size() == 2);
    if (chain.size() != 2) return;
    const Reroute* pastedRoot = g.FindReroute(chain[1]);
    const Reroute* pastedLeaf = g.FindReroute(chain[0]);
    CHECK(pastedRoot && pastedRoot->id != root && pastedRoot->fromNode == pastedA->id);
    CHECK(pastedLeaf && pastedLeaf->id != leaf && pastedLeaf->fromReroute == chain[1]);
    CHECK(pastedLeaf && pastedLeaf->x - pastedA->x == 160 && pastedLeaf->y - pastedA->y == 40);
    const Frame* pastedParent = g.FindFrame(FrameOfNode(g, pastedA->key));
    const Frame* pastedChild = g.FindFrame(FrameOfNode(g, pastedB->key));
    CHECK(pastedParent && pastedParent->id != parent && pastedParent->nodes == std::vector<std::string>{pastedA->key});
    CHECK(pastedChild && pastedChild->id != child && pastedChild->nodes == std::vector<std::string>{pastedB->key});
    CHECK(pastedChild && pastedParent && pastedChild->parent == pastedParent->id);
    CHECK(pastedChild && pastedChild->reroutes == std::vector<uint32_t>{chain[0]});
}

TEST(copy_keeps_inner_reroute_only)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t b = AddNode(g, "set_scale", "b", 200, 0);
    const uint32_t c = AddNode(g, "set_scale", "c", 200, 200);
    Link& inner = g.Find(b)->In("geometry")->link;
    Link& outer = g.Find(c)->In("geometry")->link;
    inner = outer = {a, 0};
    const uint32_t r1 = AddVia(g, inner);
    const uint32_t r2 = AddVia(g, outer);
    const std::string clip = CopyNodes(g, {a, b});
    CHECK(CopyNodes(g, {a, b, r2}) == clip);
    const auto ids = PasteNodes(g, clip, 400, 100, nullptr);
    CHECK(ids.size() == 3);
    if (ids.size() != 3) return;
    const Node* pastedB = g.Find(ids[1]);
    const Reroute* pasted = g.FindReroute(ids[2]);
    CHECK(pastedB && pastedB->In("geometry")->link.via == ids[2]);
    CHECK(pasted && pasted->fromNode == ids[0] && pasted->id != r1 && pasted->id != r2);
    CHECK(g.reroutes.size() == 3 && g.FindReroute(r1) && g.FindReroute(r2));
}

TEST(code_reapply_remaps_component_via)
{
    Graph g;
    CHECK(ApplyCode(g, "p = points(1)\ng = p |> set_position(vec(i1, 0, 0))\noutput(g)\n", nullptr, nullptr));
    const uint32_t source = g.FindKey("i1")->id;
    Link& x = g.FindKey("g")->In("position")->part[0];
    CHECK(x.from == source && x.output == 0);
    const uint32_t via = AddVia(g, x);
    const std::string code = "p = points(1)\ng = p |> set_position(vec(0, i1, 0))\noutput(g)\n";
    CHECK(ApplyCode(g, code, nullptr, nullptr));
    CHECK(!g.FindReroute(via));
    Link& y = g.FindKey("g")->In("position")->part[1];
    CHECK(y.from == source && y.output == 0 && y.via == 0);
    const uint32_t kept = AddVia(g, y);
    CHECK(ApplyCode(g, code, nullptr, nullptr));
    const Reroute* r = g.FindReroute(kept);
    CHECK(r && r->fromNode == source && r->fromOutput == 0);
    CHECK(g.FindKey("g")->In("position")->part[1].via == kept);
}

TEST(formula_output_reorder_clears_via)
{
    Graph g;
    const uint32_t expr = AddNode(g, "expr", "e", 0, 0);
    const uint32_t scale = AddNode(g, "set_scale", "s", 200, 0);
    CHECK(SetFormula(g, expr, "x = 1\ny = 2", nullptr));
    Link& wire = g.Find(scale)->In("scale")->part[0];
    wire = {expr, 0};
    const uint32_t via = AddVia(g, wire);
    CHECK(SetFormula(g, expr, "y = 2\nx = 1", nullptr));
    CHECK(wire.from == expr && wire.output == 1 && wire.via == 0);
    CHECK(!g.FindReroute(via));
}

TEST(code_reapply_keeps_group_viewparts)
{
    Graph g;
    CHECK(ApplyCode(g, "group layout() {\n  g = grid()\n  s = g |> set_scale(scale: 1)\n  return s\n}\n"
                       "h = layout()\noutput(h)\n", nullptr, nullptr));
    const UserGroup* layout = FindUserGroup(g, "layout");
    CHECK(layout && layout->body);
    if (!layout || !layout->body) return;
    auto body = std::make_shared<Graph>(*layout->body);
    const uint32_t source = body->FindKey("g")->id;
    const uint32_t via = AddVia(*body, body->FindKey("s")->In("geometry")->link);
    const uint32_t frame = AddFrame(*body, {"g", "s"});
    body->FindFrame(frame)->reroutes = {via};
    g.groups[0].body = body;

    CHECK(ApplyCode(g, GraphToCode(g), nullptr, nullptr));
    layout = FindUserGroup(g, "layout");
    CHECK(layout && layout->body);
    if (!layout || !layout->body) return;
    const Graph& reloaded = *layout->body;
    const Frame* kept = reloaded.FindFrame(frame);
    CHECK((kept && kept->nodes == std::vector<std::string>{"g", "s"}));
    CHECK(kept && kept->reroutes == std::vector<uint32_t>{via});
    const Reroute* reroute = reloaded.FindReroute(via);
    CHECK(reroute && reroute->fromNode == source);
    const Node* scale = reloaded.FindKey("s");
    CHECK(scale && scale->In("geometry")->link.via == via);
}

TEST(ungroup_keeps_input_reroute)
{
    Graph g = DefaultPreset().graph;
    uint32_t group = 0;
    CHECK(GroupSelection(g, {g.FindKey("s")->id}, "layout", &group));
    Node* node = g.Find(group);
    CHECK(node && node->In("geometry"));
    if (!node || !node->In("geometry")) return;
    const uint32_t source = g.FindKey("g")->id;
    const uint32_t root = AddVia(g, node->In("geometry")->link);
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 180, 80, 0, 0, root});
    node->In("geometry")->link.via = via;
    const uint32_t frame = AddFrame(g, {});
    g.FindFrame(frame)->reroutes = {via};
    CHECK(UngroupNode(g, group));
    const Node* scale = g.FindKey("s");
    CHECK(scale && scale->In("geometry")->link.from == source);
    CHECK(scale && scale->In("geometry")->link.via == via);
    CHECK(g.FindReroute(root) && g.FindReroute(via));
    CHECK(FrameOfReroute(g, via) == frame);
    CHECK(!TidyViewParts(g));
}
