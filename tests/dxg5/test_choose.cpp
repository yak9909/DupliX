// Layer, Choose, Index Table, Weighted Random (Rack design 4.2 - 4.4).
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx8()
{
    EvalContext c;
    c.layersSet = 0xff;
    c.macro = [](int k, double) { return MacroDefault(k); };
    c.intMacro = [](int k, double) { return IntMacroDefault(k); };
    return c;
}

bool Code(Graph* g, const std::string& code)
{
    std::vector<Diag> errs, notes;
    if (ApplyCode(*g, code, &errs, &notes)) return true;
    std::printf("  cannot read: %s\n", errs.empty() ? "?" : errs[0].msg.c_str());
    return false;
}

const Node* OfType(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return &n;
    return nullptr;
}

// the layers the copies show, 1-based ("0" for this layer)
std::string Sources(const Graph& g, const EvalContext& c)
{
    std::string s;
    for (const auto& e : Evaluate(g, c).elements) s += (s.empty() ? "" : " ") + std::to_string(e.source + 1);
    return s;
}

}  // namespace

TEST(choose_index_table)
{
    Graph g;
    CHECK(Code(&g, "c = choose(layer(1), layer(2), index: index_table(\"0 1\"))\ng = grid(count_x: 4, count_y: 1, geometry: c)\noutput(g)\n"));
    CHECK(Sources(g, Ctx8()) == "1 2 1 2");
    Graph h;
    CHECK(Code(&h, "c = choose(layer(1), layer(2), layer(3), index: index_table(\"0 0 1 2 2 2\", offset: 1))\n"
                   "g = grid(count_x: 7, count_y: 1, geometry: c)\noutput(g)\n"));
    CHECK(Sources(h, Ctx8()) == "1 2 3 3 3 1 1");
    std::printf("  %s\n", Sources(h, Ctx8()).c_str());
}

TEST(choose_empty_layer_field)
{
    // a Layer whose field is not set in AE keeps its place: the table's numbers stay with their inputs, the copy
    // shows this layer ("0"), and Random never takes it (12/01 review)
    EvalContext c = Ctx8();
    c.layersSet = 0x5;  // layers 1 and 3
    Graph g;
    CHECK(Code(&g, "c = choose(layer(1), layer(2), layer(3), index: index_table(\"0 1 2\"))\ng = grid(count_x: 6, count_y: 1, geometry: c)\noutput(g)\n"));
    CHECK(Sources(g, c) == "1 0 3 1 0 3");
    std::printf("  sequence: %s\n", Sources(g, c).c_str());
    Graph r;
    CHECK(Code(&r, "c = choose(layer(1), layer(2), layer(3), index: weighted_random(\"30 40 30\", seed: 2))\ng = grid(count_x: 60, count_y: 1, geometry: c)\noutput(g)\n"));
    const std::string all = Sources(r, Ctx8()), some = Sources(r, c);
    std::printf("  random: %s\n", some.substr(0, 40).c_str());
    CHECK(some.find('0') == std::string::npos && some.find('2') == std::string::npos);
    CHECK(some.find('1') != std::string::npos && some.find('3') != std::string::npos);
    // the copies that took 1 or 3 with every field set keep it
    for (size_t k = 0; k < all.size() && k < some.size(); k += 2)
        if (all[k] != '2') CHECK(some[k] == all[k]);
    // nothing set at all: this layer everywhere
    c.layersSet = 0;
    CHECK(Sources(g, c) == "0 0 0 0 0 0" && Sources(r, c).find_first_not_of("0 ") == std::string::npos);
}

TEST(choose_ids_as_empty_elm)
{
    Graph a, b;
    CHECK(Code(&a, "g = grid(count_x: 3, count_y: 2)\noutput(g)\n"));
    CHECK(Code(&b, "c = choose(layer(1), layer(2), index: index_table(\"0 1\"))\ng = grid(count_x: 3, count_y: 2, geometry: c)\noutput(g)\n"));
    const auto ea = Evaluate(a, Ctx8()).elements, eb = Evaluate(b, Ctx8()).elements;
    CHECK(ea.size() == 6 && eb.size() == 6);
    for (size_t k = 0; k < ea.size() && k < eb.size(); k++) {
        CHECK(ea[k].id == eb[k].id);
        CHECK_NEAR(ea[k].pos[0], eb[k].pos[0], 1e-9);
    }
    // a Layer alone in geometry: the same ids too, every copy that layer
    Graph l;
    CHECK(Code(&l, "s = layer(2)\ng = grid(count_x: 3, count_y: 2, geometry: s)\noutput(g)\n"));
    const auto el = Evaluate(l, Ctx8()).elements;
    CHECK(el.size() == 6 && Sources(l, Ctx8()) == "2 2 2 2 2 2");
    for (size_t k = 0; k < ea.size() && k < el.size(); k++) CHECK(ea[k].id == el[k].id);
}

TEST(choose_shared_subtree)
{
    // the ring is made once and placed in each cell; inside a ring the copies differ
    Graph g;
    CHECK(Code(&g, "c = choose(layer(1), layer(2), index: index_table(\"0 1\"))\nr = circle(count: 6, radius: 10, geometry: c)\n"
                   "g = grid(count_x: 3, count_y: 3, geometry: r)\noutput(g)\n"));
    const std::string s = Sources(g, Ctx8());
    CHECK(s.find('1') != std::string::npos && s.find('2') != std::string::npos);
    CHECK(Evaluate(g, Ctx8()).elements.size() == 54);
}

TEST(choose_weighted_random)
{
    Graph g;
    CHECK(Code(&g, "c = choose(layer(1), layer(2), index: weighted_random(\"3 1\", seed: 7))\n"
                   "g = grid(count_x: 80, count_y: 50, geometry: c)\noutput(g)\n"));
    const auto e = Evaluate(g, Ctx8()).elements;
    CHECK(e.size() == 4000);
    size_t first = 0;
    for (const auto& x : e) first += x.source == 0;
    const double share = (double)first / (double)e.size();
    std::printf("  layer 1: %.3f\n", share);
    CHECK(share > 0.72 && share < 0.78);
    // a third input (weight 1): a copy that changed went to it
    Graph h;
    CHECK(Code(&h, "c = choose(layer(1), layer(2), layer(3), index: weighted_random(\"3 1 1\", seed: 7))\n"
                   "g = grid(count_x: 80, count_y: 50, geometry: c)\noutput(g)\n"));
    const auto f = Evaluate(h, Ctx8()).elements;
    bool onlyToNew = f.size() == e.size();
    size_t moved = 0;
    for (size_t k = 0; k < e.size() && k < f.size(); k++)
        if (e[k].source != f[k].source) moved++, onlyToNew &= f[k].source == 2;
    CHECK(onlyToNew && moved > 0);
    // a weight of 0 is never taken
    Graph z;
    CHECK(Code(&z, "c = choose(layer(1), layer(2), index: weighted_random(\"0 1\"))\ng = grid(count_x: 20, count_y: 1, geometry: c)\noutput(g)\n"));
    CHECK(Sources(z, Ctx8()).find('1') == std::string::npos);
}

TEST(choose_wrap_and_empty)
{
    Graph g;
    CHECK(Code(&g, "c = choose(layer(1), layer(2), layer(3), index: index_table(\"5 -1\"))\ng = grid(count_x: 2, count_y: 1, geometry: c)\noutput(g)\n"));
    CHECK(Sources(g, Ctx8()) == "3 3");  // 5 mod 3 = 2, -1 -> 2
    Graph e;
    CHECK(Code(&e, "c = choose(index: index_table(\"0 1\"))\ng = grid(count_x: 2, count_y: 1, geometry: c)\noutput(g)\n"));
    CHECK(Sources(e, Ctx8()) == "0 0");
    // layer(1, count: 3): three inputs; an empty field is skipped
    Graph m;
    CHECK(Code(&m, "c = choose(layer(1, count: 3), index: index_table(\"0 1 2\"))\ng = grid(count_x: 3, count_y: 1, geometry: c)\noutput(g)\n"));
    CHECK(Sources(m, Ctx8()) == "1 2 3");
    EvalContext hole = Ctx8();
    hole.layersSet = 0b101;
    CHECK(Sources(m, hole) == "1 3 1");
}

TEST(choose_once_a_frame)
{
    // the number changes with time; a motion blur sample (frameTime set) picks at the frame's time
    Graph g;
    CHECK(Code(&g, "c = choose(layer(1), layer(2), index: floor(time) + index)\ng = grid(count_x: 4, count_y: 1, geometry: c)\noutput(g)\n"));
    EvalContext frame = Ctx8();
    frame.time = 0;
    const std::string at0 = Sources(g, frame);
    EvalContext later = Ctx8();
    later.time = 1.5;
    CHECK(Sources(g, later) != at0);
    EvalContext sample = later;
    sample.frameTime = 0;
    CHECK(Sources(g, sample) == at0);
    std::printf("  %s / %s\n", at0.c_str(), Sources(g, later).c_str());
}

TEST(choose_inputs_shown_and_added)
{
    // the node view shows the wired inputs and one more (as Merge's), index always
    Graph g;
    CHECK(Code(&g, "c = choose(layer(1), layer(2), layer(3), index: index_table(\"0 1 2\"))\ng = grid(geometry: c)\noutput(g)\n"));
    const Node* c = OfType(g, "choose");
    int shown = 0;
    for (int k = 0; k < (int)c->inputs.size(); k++) shown += InputVisible(g, *c, k);
    CHECK(shown == 4 + 1);  // in0..in2, in3 to wire, index
    CHECK(ChooseAddInput(g, c->id) == "in3");
    // unwiring in1 keeps in2 where it is
    CHECK(ChooseRemoveInput(g, c->id, "in1"));
    CHECK(!g.Find(c->id)->In("in1")->link.from && g.Find(c->id)->In("in2")->link.from);
    CHECK(ChooseAddInput(g, c->id) == "in3");
    CHECK(!ChooseRemoveInput(g, c->id, "index"));
}

TEST(reader_member_of_unknown_name)
{
    // a name no statement makes, read as a value's owner (the printer once wrote such code): an error, not a crash
    for (const char* code : {"a = grid()\nb = a |> set_opacity(q.index)\noutput(b)\n",
                             "c = choose(layer(1), index: q_choose.index)\ng = grid(geometry: c)\noutput(g)\n"}) {
        Graph g;
        std::vector<Diag> errs, notes;
        const bool ok = ApplyCode(g, code, &errs, &notes);
        std::printf("  %s -> %s\n", ok ? "read" : "refused", errs.empty() ? "" : errs[0].msg.c_str());
        CHECK(!ok && !errs.empty());
    }
}

TEST(random_over_every_copy_by_set_source)
{
    // the whole: the rings built and placed first, then each copy's layer set on the leaves (every copy its own id)
    Graph g;
    CHECK(Code(&g, "c = circle(count: 6, radius: 10)\ng = grid(count_x: 3, count_y: 3, geometry: c)\n"
                   "s = g |> set_source(index_table(\"0 2\", index: weighted_random(\"70 30\", seed: 4)), level: leaves)\noutput(s)\n"));
    const std::string all = Sources(g, Ctx8());
    std::printf("  %s\n", all.c_str());
    // the rings differ (not one pattern nine times), and only Layer 1 and Layer 3 show
    bool same = true;
    for (int r = 1; r < 9; r++) same &= all.substr(r * 12, 11) == all.substr(0, 11);
    CHECK(!same && all.find('2') == std::string::npos && all.find('0') == std::string::npos);
}

TEST(random_inside_a_shared_g_repeats)
{
    // design v5 20.2: x |> grid puts the same x in each copy; a random() worked out inside x (the ring) is the same
    // in every cell, as a Choose in the ring's geometry is (Rack design 4.3 as built)
    Graph g;
    CHECK(Code(&g, "c = circle(count: 6, radius: 10)\nr = c |> set_opacity(random())\ng = grid(count_x: 3, count_y: 1, geometry: r)\noutput(g)\n"));
    const auto e = Evaluate(g, Ctx8()).elements;
    CHECK(e.size() == 18);
    bool same = e.size() == 18;
    for (size_t k = 0; k < 6 && same; k++) same &= e[k].opacity == e[6 + k].opacity && e[k].opacity == e[12 + k].opacity;
    CHECK(same);
    std::printf("  ring 1: %.3f %.3f ... ring 2: %.3f %.3f\n", e[0].opacity, e[1].opacity, e[6].opacity, e[7].opacity);
}

TEST(choose_code_round_trip)
{
    Graph g;
    const char* code = "c = choose(layer(1, count: 2), layer(-1), index: index_table(\"0 0 1\", offset: 2))\n"
                       "w = choose(layer(3), c, index: weighted_random(\"3 1\", seed: 7))\n"
                       "g = grid(count_x: 4, count_y: 3, geometry: w)\noutput(g)\n";
    CHECK(Code(&g, code));
    const std::string text = GraphToCode(g);
    Graph back;
    CHECK(Code(&back, text));
    std::string why;
    CHECK(SameGraph(g, back, &why));
    if (!why.empty()) std::printf("  %s\n%s", why.c_str(), text.c_str());
    CHECK(Sources(g, Ctx8()) == Sources(back, Ctx8()));
    Graph stored;
    std::string err;
    CHECK(Parse(Serialize(g), &stored, &err));
    CHECK(Sources(stored, Ctx8()) == Sources(g, Ctx8()));
}
