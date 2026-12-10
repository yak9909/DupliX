// Plan E Task 3: the stored form (design 06): one statement per line, version 12 only, unknown lines kept.
#include <string>

#include "dxg6/eval.h"
#include "dxg6/graph.h"
#include "test.h"

using namespace dx5;

namespace {

bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST(save_round_trip_with_lanes)
{
    Graph g;
    const uint32_t out = AddNode(g, "output", 400, 0);
    const uint32_t merge = AddNode(g, "merge", 0, 0);
    g.Find(merge)->fan = true;
    const uint32_t lane0 = AddNode(g, "points", 0, 50, merge, 0);
    const uint32_t lane1 = AddNode(g, "circle", 0, 100, merge, 1);
    g.Find(merge)->results = {lane0, lane1};
    const uint32_t map = AddNode(g, "map", 200, 0);
    g.Find(map)->level = "leaves";
    const uint32_t inner = AddNode(g, "flatten", 200, 50, map, 0);
    g.Find(map)->results = {inner};
    g.Find(map)->In("geometry")->link = {merge, 0, 0};
    g.Find(out)->In("geometry")->link = {map, 0, 0};

    const uint32_t rnd = AddNode(g, "random", 0, 200);
    g.Find(rnd)->In("seed")->value = Value::I(4821);
    const uint32_t wr = AddNode(g, "weighted_random", 0, 250);
    g.Find(wr)->In("seed")->expr = "m1 + 1";
    g.Find(wr)->text = "3 1\nrows:0 1";
    const uint32_t ex = AddNode(g, "expr", 0, 300);
    g.Find(ex)->text = "tilt = @index * 15";
    g.Find(ex)->label = "a note\nwith \"quotes\"";
    const uint32_t pts = AddNode(g, "points", 0, 350);
    g.Find(pts)->In("count")->expr = "i1 * 2";
    const uint32_t sum = AddNode(g, "math", 0, 400);
    g.Find(sum)->text = "mul";
    g.Find(sum)->In("a")->value = Value::F(3);
    g.Find(sum)->In("b")->value = Value::I(3);
    const uint32_t lyr = AddNode(g, "layer", 0, 450);
    g.Find(lyr)->setting = 2;
    g.macros[1].name = "Spacing";
    g.macros[1].sliderMax = 400;

    const std::string a = Serialize(g);
    CHECK(Has(a, "DupliX graph 12\n"));
    CHECK(Has(a, "form=fan"));
    CHECK(Has(a, "owner=" + std::to_string(merge) + " lane=1"));
    CHECK(Has(a, "level=leaves"));
    CHECK(Has(a, "in " + std::to_string(rnd) + " seed const 4821\n"));
    CHECK(Has(a, "in " + std::to_string(wr) + " seed expr \"m1 + 1\"\n"));
    CHECK(Has(a, "result " + std::to_string(merge) + " 1 " + std::to_string(lane1) + "\n"));
    CHECK(Has(a, "op=mul"));

    Graph r;
    std::string err;
    CHECK(Parse(a, &r, &err));
    if (!err.empty()) std::printf("  parse error: %s\n", err.c_str());
    const std::string b = Serialize(r);
    CHECK(a == b);
    if (a != b) std::printf("--- first\n%s--- second\n%s", a.c_str(), b.c_str());

    // the fields came back
    const Node* m = r.Find(merge);
    CHECK(m && m->fan && m->results.size() == 2 && m->results[1] == lane1);
    const Node* l1 = r.Find(lane1);
    CHECK(l1 && l1->owner == merge && l1->lane == 1);
    CHECK(r.Find(map) && r.Find(map)->level == "leaves");
    CHECK(r.Find(rnd) && r.Find(rnd)->In("seed")->value.type == Type::Int && r.Find(rnd)->In("seed")->value.i == 4821);
    CHECK(r.Find(wr) && r.Find(wr)->In("seed")->expr == "m1 + 1");
    CHECK(r.Find(wr) && r.Find(wr)->text == "3 1\nrows:0 1");
    CHECK(r.Find(ex) && r.Find(ex)->label == "a note\nwith \"quotes\"");
    CHECK(r.Find(sum) && r.Find(sum)->text == "mul" && r.Find(sum)->In("a")->value.type == Type::Float &&
          r.Find(sum)->In("b")->value.type == Type::Int);
    CHECK(r.Find(lyr) && r.Find(lyr)->setting == 2);
    CHECK(r.macros[1].name == "Spacing" && r.macros[1].sliderMax == 400);
    CHECK(r.Find(out) && r.Find(out)->In("geometry")->link.from == map);
}

TEST(save_round_trip_group_and_view_parts)
{
    Graph g;
    UserGroup u;
    u.name = "ring";
    InputDef count;
    count.name = "count", count.type = Type::Int, count.dflt = Value::I(6), count.structural = true;
    InputDef offset;
    offset.name = "offset", offset.type = Type::Vector, offset.dflt = Value::V({1, 2, 3}), offset.field = true;
    InputDef geo;
    geo.name = "geometry", geo.type = Type::Geometry;
    u.params = {count, offset, geo};
    auto body = std::make_shared<Graph>();
    const uint32_t pc = AddNode(*body, "param", 0, 0);
    body->Find(pc)->text = "count";
    const uint32_t pg = AddNode(*body, "param", 0, 50);
    body->Find(pg)->text = "geometry";
    const uint32_t c = AddNode(*body, "circle", 100, 0);
    body->Find(c)->In("count")->link = {pc, 0, 0};
    body->Find(c)->In("geometry")->link = {pg, 0, 0};
    u.body = body;
    u.result = c;
    u.def = UserGroupDef(u);
    g.groups.push_back(u);

    const uint32_t call = AddNode(g, "ring", 0, 0);
    CHECK(g.Find(call) && g.Find(call)->In("count") && g.Find(call)->In("count")->value.i == 6);
    const uint32_t out = AddNode(g, "output", 200, 0);
    g.Find(out)->In("geometry")->link = {call, 0, 0};
    const uint32_t rot = AddNode(g, "rotate", 100, 100);
    g.Find(rot)->In("rotation")->part[2] = {call, 0, 0};
    g.Find(rot)->In("rotation")->value = Value::V({10, 20, 0});

    Reroute re;
    re.id = g.nextId++;
    re.x = 5, re.y = 6, re.fromNode = call;
    g.reroutes.push_back(re);
    g.Find(out)->In("geometry")->link.via = re.id;
    Frame f;
    f.id = g.nextId++;
    f.name = "Main \"frame\"";
    f.color = 0x1000000 | 0x336699;
    f.nodes = {call, out};
    f.reroutes = {re.id};
    g.frames.push_back(f);

    const std::string a = Serialize(g);
    CHECK(Has(a, "group ring 0\n"));
    CHECK(Has(a, "gparam offset float3 0 1 vec(1, 2, 3)\n"));
    CHECK(Has(a, "gresult " + std::to_string(c) + "\n"));
    CHECK(Has(a, "in " + std::to_string(rot) + " rotation.z link " + std::to_string(call) + " 0\n"));

    Graph r;
    CHECK(Parse(a, &r));
    const std::string b = Serialize(r);
    CHECK(a == b);
    if (a != b) std::printf("--- first\n%s--- second\n%s", a.c_str(), b.c_str());
    const UserGroup* ru = FindUserGroup(r, "ring");
    CHECK(ru && ru->params.size() == 3 && ru->result == c && ru->body && ru->body->Find(c));
    CHECK(ru && ru->def.inputs.size() == 3 && ru->def.outputs.size() == 1 && ru->def.outputs[0].type == Type::Geometry);
    CHECK(r.Find(call) && DefFor(r, "ring") != nullptr);
    CHECK(r.frames.size() == 1 && r.frames[0].nodes.size() == 2 && r.frames[0].name == "Main \"frame\"");
    CHECK(r.reroutes.size() == 1 && r.Find(out)->In("geometry")->link.via == re.id);
}

TEST(save_rejects_other_versions)
{
    Graph out;
    out.nextId = 7;
    out.revision = 3;
    std::string err;
    CHECK(!Parse("DupliX graph 11\nrevision 9\nnextid 3\nnode 1 output 0 0\n", &out, &err));
    CHECK(out.nextId == 7 && out.revision == 3 && out.nodes.empty());
    CHECK(!err.empty());
    CHECK(!Parse("DupliX graph 13\nnextid 3\n", &out));
    CHECK(!Parse("not a graph\n", &out));
    CHECK(out.nextId == 7);
}

TEST(save_keeps_unknown_lines)
{
    const std::string text =
        "DupliX graph 12\n"
        "revision 1\n"
        "nextid 6\n"
        "node 5 points 0 0\n"
        "in 5 count const 3\n"
        "in 5 zz const 1\n"
        "wobble 3\n";
    Graph g;
    CHECK(Parse(text, &g));
    const Node* n = g.Find(5);
    CHECK(n && n->In("count") && n->In("count")->value.i == 3);
    const std::string s = Serialize(g);
    CHECK(Has(s, "in 5 zz const 1\n"));
    CHECK(Has(s, "wobble 3\n"));
    // an unknown node type is kept too
    Graph h;
    CHECK(Parse("DupliX graph 12\nnextid 3\nnode 2 sparkle 1 2\nin 2 power const 4\n", &h));
    CHECK(h.Find(2) && h.Find(2)->type == "sparkle");
    const std::string t = Serialize(h);
    CHECK(Has(t, "node 2 sparkle 1 2\n"));
    CHECK(Has(t, "in 2 power const 4\n"));
}

// final review I6: an owner chain that does not end, or an owner that is not a container, is not a graph
TEST(save_rejects_owner_cycles)
{
    const std::string head = "DupliX graph 12\nnextid 9\nnode 1 output 0 0\nin 1 geometry link 5 0\n";
    Graph g;
    CHECK(!Parse(head + "node 5 points 0 0 owner=5 lane=0\n", &g));
    CHECK(!Parse(head + "node 5 map 0 0 owner=6 lane=0\nnode 6 map 0 0 owner=5 lane=0\n", &g));
    CHECK(!Parse(head + "node 5 points 0 0 owner=6 lane=0\nnode 6 points 0 0\n", &g));
    CHECK(Parse(head + "node 5 map 0 0\nnode 6 points 0 0 owner=5 lane=0\n", &g));
    // a graph built in code with such a cycle still evaluates (it ends)
    Graph h;
    CHECK(Parse(head + "node 5 points 0 0\n", &h));
    for (Node& n : h.nodes)
        if (n.id == 5) n.owner = 5;
    CHECK(Evaluate(h, EvalContext()).hasOutput);
}

TEST(save_quat_must_be_unit)
{
    const std::string head = "DupliX graph 12\nnextid 3\nnode 2 rotmath 0 0 op=rot_mul\n";
    Graph g;
    g.nextId = 9;
    CHECK(!Parse(head + "in 2 a const quat(2, 0, 0, 0)\n", &g));
    CHECK(g.nextId == 9);
    CHECK(Parse(head + "in 2 a const quat(1, 0, 0, 0)\n", &g));
    CHECK(g.Find(2) && g.Find(2)->In("a")->value.type == Type::Rotation);
    CHECK(Has(Serialize(g), "in 2 a const quat(1, 0, 0, 0)\n"));
}
