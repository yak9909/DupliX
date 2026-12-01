#include "dxg5/eval_internal.h"
#include "dxg5/edit.h"
#include "dxg5/lang.h"
#include "dxg5/tree.h"
#include "graph/edit.h"
#include "test.h"

#include <chrono>

using namespace dx5;

namespace {

Graph ReadNest(const std::string& code)
{
    Graph g;
    std::vector<Diag> errors, notes;
    const bool ok = CodeToGraph(code, Graph{}, &g, &errors, &notes);
    CHECK(ok);
    if (!ok && !errors.empty()) std::printf("  line %d: %s\n", errors[0].pos.line, errors[0].msg.c_str());
    return g;
}

const char* kNested = "c = circle(count: 3, radius: 10)\ng = grid(cx: 2, cy: 1, sx: 100, elm: c)\n";

}  // namespace

TEST(circle_in_grid)
{
    const Graph g = ReadNest(std::string(kNested) + "output(g)\n");
    for (bool definition : {false, true}) {
        EvalContext ctx;
        ctx.groupsByDefinition = definition;
        dxg::EvalResult result;
        Evaluator ev(g, ctx, result);
        const Node* grid = g.FindKey("g");
        if (!grid) return;
        const auto tree = ev.Geo(grid->id, 0);
        CHECK(tree->level == "g");
        CHECK(tree->child == (std::vector<int32_t>{0, 0}));
        CHECK(tree->subs.size() == 1 && tree->subs[0]->level == "c");
        const auto r = Evaluate(g, ctx);
        CHECK(r.warnings.empty());
        CHECK(r.elements.size() == 6);
        if (r.elements.size() != 6) continue;
        CHECK_NEAR(r.elements[0].pos[0], -50, 1e-9);
        CHECK_NEAR(r.elements[0].pos[1], -10, 1e-9);
        CHECK_NEAR(r.elements[0].pos[2], 0, 1e-9);
        CHECK_NEAR(r.elements[3].pos[0], 50, 1e-9);
    }
}

TEST(elm_unwired_same)
{
    const auto r = Evaluate(ReadNest("g = grid(count: vec(3, 2, 1))\noutput(g)\n"), {});
    CHECK(r.warnings.empty() && r.elements.size() == 6);
    for (size_t i = 0; i < r.elements.size(); ++i) {
        CHECK(r.elements[i].id == dxg::MixId(HashStr("g/pts"), i));
        CHECK_NEAR(r.elements[i].pos[0], (static_cast<double>(i % 3) - 1) * 100, 1e-9);
        CHECK_NEAR(r.elements[i].pos[1], (static_cast<double>(i / 3) - 0.5) * 100, 1e-9);
        CHECK_NEAR(r.elements[i].pos[2], 0, 1e-9);
    }
    const auto empty = Evaluate(ReadNest("e = points(0)\ng = grid(count: vec(3, 2, 1), elm: e)\noutput(g)\n"), {});
    CHECK(empty.warnings.empty() && empty.elements.empty());
}

TEST(place_is_instance)
{
    const auto r = Evaluate(ReadNest("p = points(2)\nc = circle(count: 4)\ng = place(c, p)\noutput(g)\n"), {});
    CHECK(r.warnings.empty() && r.elements.size() == 8);
    for (size_t i = 0; i < r.elements.size(); ++i) {
        const auto outer = IdFnOf(dxg::MixId(HashStr("p"), i / 4));
        const auto inner = IdFnOf(dxg::MixId(HashStr("c/pts"), i % 4));
        CHECK(r.elements[i].id == PathId(Compose(outer, inner)));
    }
}

TEST(merge_first_keeps_ids)
{
    const auto r = Evaluate(ReadNest("g = grid(count: vec(2, 1, 1))\np = points(3)\nm = merge(g, p)\noutput(m)\n"), {});
    CHECK(r.warnings.empty() && r.elements.size() == 5);
    for (size_t i = 0; i < r.elements.size(); ++i) {
        if (i < 2) {
            CHECK(r.elements[i].id == dxg::MixId(HashStr("g/pts"), i));
        } else {
            const auto salt = IdFnOf(dxg::MixId(HashStr("dx5.merge"), 1));
            const auto id = IdFnOf(dxg::MixId(HashStr("p"), i - 2));
            CHECK(r.elements[i].id == PathId(Compose(salt, id)));
        }
    }
}

TEST(flatten_keeps_ids)
{
    const auto direct = Evaluate(ReadNest(std::string(kNested) + "output(g)\n"), {});
    const auto flat = Evaluate(ReadNest(std::string(kNested) + "f = flatten(g)\noutput(f)\n"), {});
    CHECK(flat.warnings.empty() && flat.elements.size() == 6);
    CHECK(dxg::FormatElements(flat) == dxg::FormatElements(direct));
}

TEST(nest_merge_keeps_shared_children)
{
    auto child = std::make_shared<Geometry>(MakePoints(2));
    auto root = std::make_shared<Geometry>(MakePoints(1));
    root->attrs["tag"] = MakeColumn(Type::Int, 1, Value::I(9));
    const auto tree = Place(root, child);
    const auto merged = Merge({tree, std::make_shared<Geometry>(MakePoints(1)), tree});
    CHECK(merged->count == 3);
    const std::vector<int32_t> mergedChildren{0, -1, 0};
    CHECK(merged->child == mergedChildren);
    CHECK(merged->subs == (std::vector<GeoPtr>{child}));
    CHECK(merged->attrs.at("tag").i == (std::vector<int64_t>{9, 0, 9}));
    if (merged->child != mergedChildren) return;

    const auto extended = Place(merged, child);
    CHECK(extended->child == (std::vector<int32_t>{0, 1, 0}));
    CHECK(extended->subs.size() == 2 && extended->subs[1] == child);
    CHECK(LeafCount(*extended, 20) == 10);
    CHECK(Place(extended, nullptr) == extended);
}

TEST(nest_flatten_span)
{
    const Graph g = ReadNest(std::string(kNested) +
                            "l = line(count: 2, length: 20, elm: g)\np = points(2, elm: l)\noutput(p)\n");
    dxg::EvalResult result;
    const EvalContext ctx;
    Evaluator ev(g, ctx, result);
    const Node* p = g.FindKey("p");
    if (!p) return;
    const GeoPtr tree = ev.Geo(p->id, 0);
    const GeoPtr flat = FlattenSpan(tree, "l", "g");
    CHECK(flat->count == 2 && flat->level == "p");
    CHECK(flat->subs.size() == 1 && flat->subs[0]->count == 4 && flat->subs[0]->level == "l");
    if (flat->subs.empty()) return;
    CHECK(flat->subs[0]->subs == tree->subs[0]->subs[0]->subs);
    CHECK(FlattenSpan(tree, "missing", "g") == tree);
    const Geometry a = FlattenLeaves(*tree, 100, nullptr);
    const Geometry b = FlattenLeaves(*flat, 100, nullptr);
    CHECK(a.id == b.id && a.count == 24);
    if (a.count != b.count) return;
    for (size_t i = 0; i < a.count; ++i) {
        CHECK_NEAR(a.attrs.at("position").v[i].x, b.attrs.at("position").v[i].x, 1e-9);
        CHECK_NEAR(a.attrs.at("position").v[i].y, b.attrs.at("position").v[i].y, 1e-9);
    }
}

TEST(nest_group_elm)
{
    const Graph g = ReadNest("group implicit(elm: geometry) {\n  p = points(2)\n  return p\n}\n"
                             "group explicit(elm: geometry) {\n  p = points(2, elm: elm)\n  return p\n}\n"
                             "x = line(3)\na = implicit(x)\nb = explicit(x)\nc = explicit()\n"
                             "ab = merge(a, b)\nall = merge(ab, c)\noutput(all)\n");
    const auto r = Evaluate(g, {});
    CHECK(r.warnings.empty() && r.elements.size() == 14);
    const Graph back = ReadNest(GraphToCode(g));
    CHECK(dxg::FormatElements(Evaluate(back, {})) == dxg::FormatElements(r));
    Graph saved;
    CHECK(Parse(Serialize(g), &saved));
    CHECK(dxg::FormatElements(Evaluate(saved, {})) == dxg::FormatElements(r));
}

TEST(nest_group_skips_invalid_child_references)
{
    const Graph g = ReadNest("group wrapper(elm: geometry) {\n  p = points(1, elm: elm)\n  return p\n}\n"
                             "x = points(3)\ny = wrapper(x)\noutput(y)\n");
    const Node* x = g.FindKey("x");
    const Node* y = g.FindKey("y");
    if (!x || !y) return;
    dxg::EvalResult result;
    const EvalContext ctx;
    Evaluator ev(g, ctx, result);
    // Inject malformed child references into the evaluator's cached points.
    const auto elm = std::const_pointer_cast<Geometry>(ev.Geo(x->id, 0));
    elm->child = {0, 4};
    elm->subs = {nullptr};

    const auto out = ev.Geo(y->id, 0);
    CHECK(out->level == "y");
    CHECK(LeafCount(*out, 3) == 3);
}

TEST(legacy_ids_unchanged)
{
    const auto preset = dxg::DefaultPreset();
    Graph g;
    CHECK(Parse(dxg::Serialize(preset.graph), &g));
    dxg::EvalContext old;
    old.macro = [](int k, double) { return k == 0 ? 3.0 : 100.0; };
    const auto expected = dxg::Evaluate(preset.graph, old);
    EvalContext ctx;
    ctx.macro = old.macro;
    const auto actual = Evaluate(g, ctx);
    CHECK(actual.elements.size() == 9 && expected.elements.size() == 9);
    if (actual.elements.size() != expected.elements.size()) return;
    for (size_t i = 0; i < actual.elements.size(); ++i) CHECK(actual.elements[i].id == expected.elements[i].id);
}

TEST(huge_nesting_cut)
{
    const std::string nested = "a = grid(count: vec(1000, 1000, 1))\nb = grid(count: vec(1000, 1000, 1), elm: a)\n";
    for (const char* tail : {"output(b)\n", "f = flatten(b)\noutput(f)\n"}) {
        const Graph g = ReadNest(nested + tail);
        const auto start = std::chrono::steady_clock::now();
        const auto r = Evaluate(g, {});
        CHECK(r.elements.size() == 100000);
        CHECK(r.warnings == std::vector<std::string>{"cut to 100000 elements"});
        CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
    }
}

// a Merge of three or more (Rack design 6.5 1): input k (a = 0, b = 1, c = 2 ...) is salted by k
TEST(merge_three_inputs)
{
    const Graph g = ReadNest("g = grid(count: vec(2, 1, 1))\np = points(3)\nq = points(2)\nm = merge(g, p, q)\noutput(m)\n");
    const auto r = Evaluate(g, {});
    CHECK(r.warnings.empty() && r.elements.size() == 7);
    for (size_t i = 5; i < r.elements.size(); ++i) {
        const auto salt = IdFnOf(dxg::MixId(HashStr("dx5.merge"), 2));
        const auto id = IdFnOf(dxg::MixId(HashStr("q"), i - 5));
        CHECK(r.elements[i].id == PathId(Compose(salt, id)));
    }
    const std::string code = GraphToCode(g);
    CHECK(code.find("merge(g, p, q)") != std::string::npos);
    if (code.find("merge(g, p, q)") == std::string::npos) std::printf("%s", code.c_str());
    // an input more, one less (unwired: the others keep their numbers, so their ids)
    Graph h = g;
    const uint32_t m = h.FindKey("m")->id;
    const std::string d = MergeAddInput(h, m);
    CHECK(d == "d");
    CHECK(MergeRemoveInput(h, m, "b"));
    const auto s = Evaluate(h, {});
    CHECK(s.elements.size() == 4);
    if (s.elements.size() == 4) CHECK(s.elements[3].id == r.elements[6].id);
}

// a stored two-input Merge (version 3) reads the same elements and ids
TEST(merge_stored_two_inputs)
{
    const std::string v3 = "DupliX graph 3\nrevision 1\nnextid 5\n"
                           "node 1 points 0 0 p\nin 1 count const i:2\n"
                           "node 2 points 0 100 q\nin 2 count const i:3\n"
                           "node 3 merge 200 0 m\nin 3 a link 1 0\nin 3 b link 2 0\n"
                           "node 4 output 400 0 out\nin 4 geometry link 3 0\n";
    Graph g;
    std::string err;
    CHECK(Parse(v3, &g, &err));
    const auto r = Evaluate(g, {});
    const auto s = Evaluate(ReadNest("p = points(2)\nq = points(3)\nm = merge(p, q)\noutput(m)\n"), {});
    CHECK(r.elements.size() == 5 && dxg::FormatElements(r) == dxg::FormatElements(s));
}
