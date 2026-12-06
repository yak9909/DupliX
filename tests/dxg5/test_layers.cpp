// Layers (design 04 "pick and Layers", 08 "Layers"; D28, D30): the candidates' merge, the placement, pick(..., from:). The
// scenes of the gone Choose made again in that shape: the same elements and ids as the Choose had (the fingerprints
// below were taken from the Choose at the commit before it went, e6fd89c).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "dxg5/nodes.h"
#include "dxg5/rack2.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx8(uint32_t set = 0xff)
{
    EvalContext c;
    c.layersSet = set;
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

std::vector<dxg::Element> Elems(const std::string& code, const EvalContext& c = Ctx8())
{
    Graph g;
    if (!Code(&g, code)) return {};
    return Evaluate(g, c).elements;
}

// the layers the copies show, 1-based ("0" for this layer)
std::string Sources(const std::vector<dxg::Element>& e)
{
    std::string s;
    for (const auto& x : e) s += (s.empty() ? "" : " ") + std::to_string(x.source + 1);
    return s;
}
std::string Sources(const std::string& code, const EvalContext& c = Ctx8()) { return Sources(Elems(code, c)); }

uint64_t Mix(uint64_t h, int64_t v)
{
    for (int i = 0; i < 8; i++) h = (h ^ (uint8_t)(v >> (i * 8))) * 1099511628211ull;
    return h;
}

// the elements' count, ids, sources, positions and scales, as one string
std::string Fingerprint(const std::string& code, const EvalContext& c = Ctx8())
{
    const auto e = Elems(code, c);
    uint64_t h = 1469598103934665603ull;
    for (const auto& x : e) {
        h = Mix(h, (int64_t)x.id);
        h = Mix(h, x.source);
        for (int i = 0; i < 3; i++) h = Mix(h, std::llround(x.pos[i] * 1e6)), h = Mix(h, std::llround(x.scale[i] * 1e6));
    }
    char buf[64];
    std::snprintf(buf, sizeof buf, "n=%zu h=%016llx", e.size(), (unsigned long long)h);
    return buf;
}

#define CHECK_FP(code, ctx, want)                                                   \
    do {                                                                            \
        const std::string got_ = Fingerprint(code, ctx);                            \
        CHECK(got_ == want);                                                        \
        if (got_ != want) std::printf("  got %s, want %s\n", got_.c_str(), want);   \
    } while (0)

std::string RowsText(const LayersSpec& s)
{
    std::string r;
    for (const LayersRow& x : s.rows)
        r += (r.empty() ? "" : " ") + (x.chain.empty() ? std::to_string(x.layer) : x.chain) + (x.count > 1 ? "x" + std::to_string(x.count) : "");
    return r;
}

const Node* Key(const Graph& g, const std::string& key)
{
    for (const Node& n : g.nodes)
        if (n.key == key) return &n;
    return nullptr;
}

}  // namespace

TEST(layers_index_table)
{
    const char* a = "c = merge(layer(1), layer(2))\ng = c |> grid(count_x: 4, count_y: 1)\np = g |> pick(index_table(\"0 1\"), from: c)\noutput(p)\n";
    CHECK(Sources(a) == "1 2 1 2");
    CHECK_FP(a, Ctx8(), "n=4 h=11dcb90d4d80b00f");
    const char* b = "c = merge(layer(1), layer(2), layer(3))\n"
                    "g = c |> grid(count_x: 7, count_y: 1)\np = g |> pick(index_table(\"0 0 1 2 2 2\", offset: 1), from: c)\noutput(p)\n";
    CHECK(Sources(b) == "1 2 3 3 3 1 1");
    CHECK_FP(b, Ctx8(), "n=7 h=3f226ee78238cc4b");
}

TEST(layers_ids_as_empty_geometry)
{
    const auto a = Elems("g = grid(count_x: 3, count_y: 2)\noutput(g)\n");
    const char* b = "c = merge(layer(1), layer(2))\ng = c |> grid(count_x: 3, count_y: 2)\np = g |> pick(index_table(\"0 1\"), from: c)\noutput(p)\n";
    const auto eb = Elems(b);
    CHECK(a.size() == 6 && eb.size() == 6);
    for (size_t k = 0; k < a.size() && k < eb.size(); k++) CHECK(a[k].id == eb[k].id);
    CHECK_FP(b, Ctx8(), "n=6 h=35c7afa5cf4a7dc3");
    // one layer row: the same ids too, every copy that layer
    const char* l = "s = merge(layer(2))\ng = s |> grid(count_x: 3, count_y: 2)\np = g |> pick(0, from: s)\noutput(p)\n";
    CHECK(Sources(l) == "2 2 2 2 2 2");
    CHECK_FP(l, Ctx8(), "n=6 h=1ec9dd49588a40a2");
}

TEST(layers_shared_subtree)
{
    const char* code = "c = merge(layer(1), layer(2))\nr = c |> circle(count: 6, radius: 10)\nq = r |> pick(index_table(\"0 1\"), from: c)\n"
                       "g = q |> grid(count_x: 3, count_y: 3)\noutput(g)\n";
    const std::string s = Sources(code);
    CHECK(s.find('1') != std::string::npos && s.find('2') != std::string::npos);
    CHECK_FP(code, Ctx8(), "n=54 h=be80de8e669b8de9");
}

TEST(layers_weighted_random)
{
    const char* two = "c = merge(layer(1), layer(2))\n"
                      "g = c |> grid(count_x: 80, count_y: 50)\np = g |> pick(weighted_random(\"3 1\", rows: \"1 2\", seed: 7), from: c)\noutput(p)\n";
    CHECK_FP(two, Ctx8(), "n=4000 h=2bb5bfc02b2a103d");
    const char* three = "c = merge(layer(1), layer(2), layer(3))\n"
                        "g = c |> grid(count_x: 80, count_y: 50)\np = g |> pick(weighted_random(\"3 1 1\", rows: \"1 2 3\", seed: 7), from: c)\noutput(p)\n";
    CHECK_FP(three, Ctx8(), "n=4000 h=43ea799f17da3dad");
    const char* zero = "c = merge(layer(1), layer(2))\n"
                       "g = c |> grid(count_x: 20, count_y: 1)\np = g |> pick(weighted_random(\"0 1\", rows: \"1 2\"), from: c)\noutput(p)\n";
    CHECK(Sources(zero).find('1') == std::string::npos);
    CHECK_FP(zero, Ctx8(), "n=20 h=46556022b3c16b00");
    // layer(1, count: 2): its rows "1-2"
    const char* wc = "c = merge(layer(1, count: 2), layer(3))\n"
                     "g = c |> grid(count_x: 40, count_y: 1)\np = g |> pick(weighted_random(\"3 1 1\", rows: \"1-2 3\", seed: 5), from: c)\noutput(p)\n";
    CHECK_FP(wc, Ctx8(), "n=40 h=f9d53ddcf8841242");
    CHECK_FP(wc, Ctx8(0x5), "n=40 h=c11773268bd2ec2c");
}

TEST(layers_empty_layer_field)
{
    // a layer(k) row whose AE field is empty keeps its place and draws this layer; Random never takes it
    const char* seq = "c = merge(layer(1), layer(2), layer(3))\ng = c |> grid(count_x: 6, count_y: 1)\np = g |> pick(index_table(\"0 1 2\"), from: c)\noutput(p)\n";
    CHECK(Sources(seq, Ctx8(0x5)) == "1 0 3 1 0 3");
    CHECK_FP(seq, Ctx8(), "n=6 h=e072112866a642de");
    CHECK_FP(seq, Ctx8(0x5), "n=6 h=94508eeb23f49eee");
    CHECK_FP(seq, Ctx8(0), "n=6 h=921e220f4bf0b4fe");
    const char* rnd = "c = merge(layer(1), layer(2), layer(3))\n"
                      "g = c |> grid(count_x: 60, count_y: 1)\np = g |> pick(weighted_random(\"30 40 30\", rows: \"1 2 3\", seed: 2), from: c)\noutput(p)\n";
    const std::string some = Sources(rnd, Ctx8(0x5));
    CHECK(some.find('0') == std::string::npos && some.find('2') == std::string::npos);
    CHECK_FP(rnd, Ctx8(), "n=60 h=bcc8ac6e4e609a62");
    CHECK_FP(rnd, Ctx8(0x5), "n=60 h=2ce675050f0608c6");
    CHECK_FP(rnd, Ctx8(0), "n=60 h=64a1a621278c306a");
}

TEST(layers_wrap_and_empty)
{
    const char* wrap = "c = merge(layer(1), layer(2), layer(3))\ng = c |> grid(count_x: 2, count_y: 1)\np = g |> pick(index_table(\"5 -1\"), from: c)\noutput(p)\n";
    CHECK(Sources(wrap) == "3 3");  // 5 mod 3 = 2, -1 -> 2
    CHECK_FP(wrap, Ctx8(), "n=2 h=8e22e81c8541b010");
    // no rows: This Layer, the geometry empty
    const char* none = "g = grid(count_x: 2, count_y: 1)\noutput(g)\n";
    CHECK(Sources(none) == "0 0");
    CHECK_FP(none, Ctx8(), "n=2 h=0bf56807364a2df0");
    // layer(1, count: 3): three candidates; an empty field is left out
    const char* m = "c = merge(layer(1, count: 3))\ng = c |> grid(count_x: 3, count_y: 1)\np = g |> pick(index_table(\"0 1 2\"), from: c)\noutput(p)\n";
    CHECK(Sources(m) == "1 2 3");
    CHECK(Sources(m, Ctx8(0b101)) == "1 3 1");
    CHECK_FP(m, Ctx8(), "n=3 h=71b226cd39de785c");
    CHECK_FP(m, Ctx8(0b101), "n=3 h=0f09ce712140f129");
}

TEST(layers_once_a_frame)
{
    const char* code = "c = merge(layer(1), layer(2))\ng = c |> grid(count_x: 4, count_y: 1)\np = g |> pick(floor(time) + index, from: c)\noutput(p)\n";
    EvalContext frame = Ctx8(), later = Ctx8(), sample = Ctx8();
    frame.time = 0, later.time = 1.5, sample.time = 1.5, sample.frameTime = 0;
    CHECK_FP(code, frame, "n=4 h=11dcb90d4d80b00f");
    CHECK_FP(code, later, "n=4 h=37641e6e14e91417");
    CHECK_FP(code, sample, "n=4 h=11dcb90d4d80b00f");
}

TEST(layers_choose_not_after_placement)
{
    // a Choose straight into the output was one entry at the origin: points(1) |> pick(..., from:)
    const char* code = "c = merge(layer(1), layer(2))\np = c |> points(1) |> pick(1, from: c)\noutput(p)\n";
    CHECK(Sources(code) == "2");  // its id may change (Rack v2 5.1: a Choose not right after a placement)
}

TEST(layers_all_empty_draws_nothing)
{
    // count 2 or more, every field empty: no candidate, nothing is drawn (the Choose drew this layer)
    const char* code = "c = merge(layer(1, count: 2))\ng = c |> grid(count_x: 3, count_y: 1)\np = g |> pick(index, from: c)\noutput(p)\n";
    CHECK(Elems(code, Ctx8(0)).empty());
    CHECK(Elems("c = merge(layer(1, count: 2))\ng = c |> grid(count_x: 3, count_y: 1)\noutput(g)\n", Ctx8(0)).empty());
}

TEST(layers_choose_is_gone)
{
    Graph g;
    std::vector<Diag> errs, notes;
    CHECK(!ApplyCode(g, "c = choose(layer(1), layer(2), index: 0)\ng = grid(geometry: c)\noutput(g)\n", &errs, &notes));
    CHECK(FindDef("choose") == nullptr);
    // a stored Choose is not read as one (no migration): an unknown node, kept as text, that makes nothing
    Graph stored;
    if (Parse("DupliX graph 11\nnextid 3\nnode 1 choose 0 0 c\nnode 2 output 200 0 out\nin 2 geometry link 1 0\n", &stored)) {
        const auto r = Evaluate(stored, Ctx8());
        CHECK(r.elements.empty() && !r.warnings.empty());
    }
}

TEST(layers_round_trip)
{
    Graph g;
    CHECK(Code(&g, "a = circle(count: 3, radius: 10)\ng = grid(count_x: 3, count_y: 1)\noutput(g)\n"));
    const Node* grid = Key(g, "g");
    CHECK(grid != nullptr);
    if (!grid) return;
    const uint32_t top = grid->id;
    LayersSpec s;
    s.rows = {{1, 1, ""}, {2, 3, ""}, {-1, 1, "a"}};
    CHECK(WriteLayers(g, top, s));
    LayersSpec back;
    CHECK(ReadLayers(g, top, &back));
    CHECK(RowsText(back) == "1 2x3 a");
    std::printf("  %s\n", GraphToCode(g).c_str());
    // the merge is one statement, "layers"; the grid's geometry is it
    const Node* m = Key(g, "layers");
    CHECK(m && m->type == "merge");
    CHECK(m && g.Find(top)->In("geometry")->link.from == m->id);
    // written again with fewer rows: the same merge (so a from: on it stays)
    s.rows = {{3, 1, ""}};
    CHECK(WriteLayers(g, top, s));
    CHECK(ReadLayers(g, top, &back) && RowsText(back) == "3");
    CHECK(Key(g, "layers") && Key(g, "layers")->id == m->id);
    // the left chain is not removed with its row
    CHECK(Key(g, "a") != nullptr);
    CHECK(Sources(Evaluate(g, Ctx8()).elements) == "3 3 3");
}

TEST(layers_this_layer_only_is_null_geometry)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 2, count_y: 1)\noutput(g)\n"));
    const uint32_t top = Key(g, "g") ? Key(g, "g")->id : 0;
    LayersSpec s;
    CHECK(ReadLayers(g, top, &s) && RowsText(s) == "-1");
    s.rows = {{-1, 1, ""}};
    CHECK(WriteLayers(g, top, s));
    CHECK(!g.Find(top)->In("geometry")->link.from);
    for (const Node& n : g.nodes) CHECK(n.type != "merge" && n.type != "layer");
}

TEST(layers_remove_all_rows_is_this_layer)
{
    Graph g;
    CHECK(Code(&g, "layers = merge(layer(1), layer(2))\ng = layers |> grid(count_x: 2, count_y: 1)\noutput(g)\n"));
    const uint32_t top = Key(g, "g") ? Key(g, "g")->id : 0;
    LayersSpec s;
    CHECK(ReadLayers(g, top, &s) && RowsText(s) == "1 2");
    CHECK(WriteLayers(g, top, LayersSpec{}));
    CHECK(!g.Find(top)->In("geometry")->link.from);
    for (const Node& n : g.nodes) CHECK(n.type != "merge" && n.type != "layer");
    CHECK(ReadLayers(g, top, &s) && RowsText(s) == "-1");
    CHECK(Sources(Evaluate(g, Ctx8()).elements) == "0 0");
}

TEST(layers_not_the_shape)
{
    // a merge whose input is not a layer row or a chain |> points(1): not the Layers (a text unit)
    Graph g;
    CHECK(Code(&g, "a = circle(count: 3, radius: 10)\nm = merge(layer(1), a)\ng = m |> grid(count_x: 2, count_y: 1)\noutput(g)\n"));
    LayersSpec s;
    CHECK(!ReadLayers(g, Key(g, "g") ? Key(g, "g")->id : 0, &s));
}

TEST(layers_code_round_trip)
{
    // the fixed shape as written by hand (design 04): the merge is `layers`, its rows layers_a, layers_b, ...
    const char* code = "a = points(1)\n"
                       "layers = merge(layer(1), layer(2, count: 2), a |> points(1))\n"
                       "g = layers |> grid(count_x: 4, count_y: 3)\np = g |> pick(index_table(\"0 0 1\"), from: layers)\n"
                       "output(p)\n";
    Graph g;
    CHECK(Code(&g, code));
    // written out (one statement per geometry node, design 05), read again, written again: the same text
    const std::string text = GraphToCode(g);
    std::printf("%s", text.c_str());
    CHECK(text.find("layers = merge(layers_a, layers_b, layers_c)\n") != std::string::npos);
    CHECK(text.find("from: layers)") != std::string::npos);
    Graph back;
    CHECK(Code(&back, text));
    std::string why;
    CHECK(SameGraph(g, back, &why) && GraphToCode(back) == text);
    // read as Layers and written again: the same graph (the same keys, so the same ids; the statements' order
    // follows the nodes' places, which are new), the same elements
    const uint32_t top = Key(g, "g") ? Key(g, "g")->id : 0;
    LayersSpec s;
    CHECK(ReadLayers(g, top, &s) && RowsText(s) == "1 2x2 a");
    CHECK(WriteLayers(g, top, s));
    why.clear();
    CHECK(SameGraph(g, back, &why));
    if (!why.empty()) std::printf("  %s\n%s", why.c_str(), GraphToCode(g).c_str());
    CHECK(Fingerprint(text) == Fingerprint(GraphToCode(g)));
}

TEST(reader_member_of_unknown_name)
{
    // a name no statement makes, read as a value's owner (the printer once wrote such code): an error, not a crash
    for (const char* code : {"a = grid()\nb = a |> set_opacity(q.index)\noutput(b)\n",
                             "g = merge(layer(1)) |> grid() |> pick(q_pick.index)\noutput(g)\n"}) {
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
    const std::string all = Sources("c = circle(count: 6, radius: 10)\ng = grid(count_x: 3, count_y: 3, geometry: c)\n"
                                    "s = g |> set_source(index_table(\"0 2\", index: weighted_random(\"70 30\", seed: 4)), level: leaves)\noutput(s)\n");
    std::printf("  %s\n", all.c_str());
    // the rings differ (not one pattern nine times), and only Layer 1 and Layer 3 show
    bool same = true;
    for (int r = 1; r < 9; r++) same &= all.substr(r * 12, 11) == all.substr(0, 11);
    CHECK(!same && all.find('2') == std::string::npos && all.find('0') == std::string::npos);
}

TEST(random_inside_a_shared_g_repeats)
{
    // design v5 20.2: x |> grid puts the same x in each copy; a random() worked out inside x (the ring) is the same
    // in every cell
    const auto e = Elems("c = circle(count: 6, radius: 10)\nr = c |> set_opacity(random())\ng = grid(count_x: 3, count_y: 1, geometry: r)\noutput(g)\n");
    CHECK(e.size() == 18);
    bool same = e.size() == 18;
    for (size_t k = 0; k < 6 && same; k++) same &= e[k].opacity == e[6 + k].opacity && e[k].opacity == e[12 + k].opacity;
    CHECK(same);
}

TEST(layers_merge_is_its_own_statement)
{
    // merge takes its inputs as positional arguments (design 02 "|>"): the printer does not pipe into it, also with
    // no Pick Layer naming it and rack-keyed stages after it
    const char* code = "layers = merge(layer(1), layer(2))\ng = layers |> grid(count_x: 2, count_y: 1) |> rotate(rotation: vec(0, 0, 30))\noutput(g)\n";
    Graph g;
    CHECK(Code(&g, code));
    const std::string text = GraphToCode(g);
    std::printf("%s", text.c_str());
    CHECK(text.find("|> merge") == std::string::npos);
    CHECK(text.find("layers = merge(layers_a, layers_b)\n") != std::string::npos);
    Graph back;
    CHECK(Code(&back, text));
    std::string why;
    CHECK(SameGraph(g, back, &why) && GraphToCode(back) == text);
}
