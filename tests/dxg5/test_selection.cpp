// The Selection of a Set unit: a list of conditions read from and written to a fixed node shape (design 08
// "Selection"). It counts the copies of the level its Set writes.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "dxg5/rack2.h"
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

uint32_t Id(const Graph& g, const std::string& key)
{
    const Node* n = g.FindKey(key);
    return n ? n->id : 0;
}

SelRow Row(SelKind kind, SelMode mode = SelMode::Intersect, bool invert = false)
{
    SelRow r;
    r.kind = kind, r.mode = mode, r.invert = invert;
    switch (kind) {
    case SelKind::Index: r.indices = "1, 3, 10-20"; break;
    case SelKind::Every: r.every = 3, r.start = 1; break;
    case SelKind::Random: r.percent = 40, r.seed = 7; break;
    case SelKind::Position: r.axis = 1, r.lo = -5, r.hi = 25; break;
    }
    return r;
}

// the fields a row of its kind uses
std::string RowText(const SelRow& r)
{
    static const char* kinds[] = {"index", "every", "random", "position"};
    static const char* modes[] = {"add", "intersect", "subtract"};
    std::string s = std::string(kinds[(int)r.kind]) + " " + modes[(int)r.mode] + (r.invert ? " not" : "") + " ";
    char buf[128];
    switch (r.kind) {
    case SelKind::Index: s += r.indices; break;
    case SelKind::Every: std::snprintf(buf, sizeof buf, "%d %d", r.every, r.start), s += buf; break;
    case SelKind::Random: std::snprintf(buf, sizeof buf, "%g %d", r.percent, r.seed), s += buf; break;
    case SelKind::Position: std::snprintf(buf, sizeof buf, "%d %g %g", r.axis, r.lo, r.hi), s += buf; break;
    }
    return s;
}
std::string SpecText(const SelectionSpec& s)
{
    std::string t = s.broken ? "broken: " + s.formula : "";
    for (size_t i = 0; i < s.rows.size(); i++) {
        SelRow r = s.rows[i];
        if (i == 0) r.mode = SelMode::Intersect;  // the first row's mode is not used
        t += (t.empty() ? "" : " | ") + RowText(r);
    }
    return t;
}

const char* kFade = "c = circle(count: 4, radius: 10)\ng = c |> grid(count_x: 3, count_y: 1)\nf = g |> fade(opacity: 50)\noutput(f)\n";

}  // namespace

TEST(selection_round_trip_all_kinds)
{
    int n = 0;
    for (int k = 0; k < 4; k++)
        for (int m = 0; m < 3; m++)
            for (int inv = 0; inv < 2; inv++) {
                Graph g;
                CHECK(Code(&g, kFade));
                SelectionSpec s;
                s.rows = {Row(SelKind::Random), Row((SelKind)k, (SelMode)m, inv != 0)};
                CHECK(WriteSelection(g, Id(g, "f"), s));
                // Intersect with Invert is the same nodes as Subtract: it reads as Subtract
                SelectionSpec want = s;
                if (want.rows[1].mode == SelMode::Intersect && want.rows[1].invert)
                    want.rows[1].mode = SelMode::Subtract, want.rows[1].invert = false;
                const SelectionSpec back = ReadSelection(g, Id(g, "f"));
                CHECK(SpecText(back) == SpecText(want));
                if (SpecText(back) != SpecText(want)) std::printf("  got  %s\n  want %s\n", SpecText(back).c_str(), SpecText(want).c_str());
                n++;
            }
    CHECK(n == 24);
    // each kind first, inverted
    for (int k = 0; k < 4; k++) {
        Graph g;
        CHECK(Code(&g, kFade));
        SelectionSpec s;
        s.rows = {Row((SelKind)k, SelMode::Intersect, true)};
        CHECK(WriteSelection(g, Id(g, "f"), s));
        CHECK(SpecText(ReadSelection(g, Id(g, "f"))) == SpecText(s));
    }
}

TEST(selection_list_code_round_trip)
{
    Graph g;
    CHECK(Code(&g, kFade));
    SelectionSpec s;
    s.rows = {Row(SelKind::Index), Row(SelKind::Every, SelMode::Add), Row(SelKind::Random, SelMode::Subtract, true),
              Row(SelKind::Position, SelMode::Intersect)};
    CHECK(WriteSelection(g, Id(g, "f"), s));
    const std::string code = GraphToCode(g);
    std::printf("%s", code.c_str());
    Graph back;
    CHECK(Code(&back, code));
    CHECK(SpecText(ReadSelection(back, Id(back, "f"))) == SpecText(s));
    CHECK(GraphToCode(back) == code);
    // the same copies are faded
    const auto a = Evaluate(g, Ctx8()).elements, b = Evaluate(back, Ctx8()).elements;
    CHECK(a.size() == 12 && a.size() == b.size());
    for (size_t k = 0; k < a.size() && k < b.size(); k++) CHECK(a[k].opacity == b[k].opacity);
}

TEST(selection_copy_numbers_round_trip_through_zero_based_code)
{
    Graph g, back;
    CHECK(Code(&g, kFade));
    SelectionSpec s;
    s.rows = {SelRow{}, Row(SelKind::Every, SelMode::Add)};
    s.rows[0].indices = "1, 3, 5, 10-20";
    s.rows[1].start = 3;
    CHECK(WriteSelection(g, Id(g, "f"), s));
    const std::string code = GraphToCode(g);
    CHECK(code.find("compare_eq(index, 0)") != std::string::npos);
    CHECK(code.find("compare_eq(index, 2)") != std::string::npos);
    CHECK(code.find("compare_eq(index, 4)") != std::string::npos);
    CHECK(code.find("compare_ge(index, 9)") != std::string::npos);
    CHECK(code.find("compare_le(index, 19)") != std::string::npos);
    CHECK(code.find("compare_eq(math_mod(index, 3), 2)") != std::string::npos);
    CHECK(Code(&back, code));
    CHECK(SpecText(ReadSelection(back, Id(back, "f"))) == SpecText(s));
    CHECK(SelectionSummary(back, Id(back, "f")) == "Index of grid = 1, 3, 5, 10-20 or Every 3 of grid, from 3");
    CHECK(GraphToCode(back) == code);

    CHECK(Code(&back, "g = grid()\nf = g |> fade(selection: compare_eq(index, 0))\noutput(f)\n"));
    CHECK(SelectionSummary(back, Id(back, "f")) == "Index of grid = 1");
    CHECK(Code(&back, "g = grid()\nf = g |> fade(selection: compare_eq(math_mod(index, 3), 0))\noutput(f)\n"));
    CHECK(SpecText(ReadSelection(back, Id(back, "f"))) == "every intersect 3 1");
}

TEST(selection_copy_numbers_reject_zero_in_rack_rows)
{
    Graph g;
    CHECK(Code(&g, kFade));
    const std::string before = Serialize(g);
    SelectionSpec s;
    s.rows = {SelRow{}};
    s.rows[0].indices = "0-2";
    CHECK(!WriteSelection(g, Id(g, "f"), s));
    CHECK(Serialize(g) == before);
    s.rows[0] = Row(SelKind::Every);
    s.rows[0].start = 0;
    CHECK(!WriteSelection(g, Id(g, "f"), s));
    CHECK(Serialize(g) == before);
}

TEST(selection_empty_is_unwired)
{
    Graph g;
    CHECK(Code(&g, kFade));
    SelectionSpec s;
    s.rows = {Row(SelKind::Index)};
    CHECK(WriteSelection(g, Id(g, "f"), s));
    CHECK(g.Find(Id(g, "f"))->In("selection")->link.from != 0);
    const size_t withRows = g.nodes.size();
    CHECK(WriteSelection(g, Id(g, "f"), SelectionSpec{}));
    CHECK(g.Find(Id(g, "f"))->In("selection")->link.from == 0);
    CHECK(g.nodes.size() < withRows);  // the block's nodes went
    CHECK(SelectionSummary(g, Id(g, "f")) == "All");
    CHECK(ReadSelection(g, Id(g, "f")).rows.empty() && !ReadSelection(g, Id(g, "f")).broken);
    CHECK(GraphToCode(g).find("selection") == std::string::npos);
    // the Frame around the block goes with it
    for (const Frame& fr : g.frames) CHECK(fr.name != "Selection");
}

TEST(selection_frame_around_the_block)
{
    Graph g;
    CHECK(Code(&g, kFade));
    SelectionSpec s;
    s.rows = {Row(SelKind::Index), Row(SelKind::Position)};
    CHECK(WriteSelection(g, Id(g, "f"), s));
    int frames = 0;
    size_t inside = 0;
    for (const Frame& fr : g.frames)
        if (fr.name == "Selection") frames++, inside = fr.nodes.size();
    CHECK(frames == 1 && inside > 4);
    // written again: still one
    CHECK(WriteSelection(g, Id(g, "f"), s));
    frames = 0;
    for (const Frame& fr : g.frames) frames += fr.name == "Selection";
    CHECK(frames == 1);
}

TEST(selection_broken_shows_formula)
{
    Graph g;
    CHECK(Code(&g, kFade));
    SelectionSpec s;
    s.rows = {SelRow{}};
    s.rows[0].indices = "1";
    CHECK(WriteSelection(g, Id(g, "f"), s));
    CHECK(SpecText(ReadSelection(g, Id(g, "f"))) == "index intersect 1");
    // the Compare's operation changed in the node view: not the fixed shape
    for (Node& n : g.nodes)
        if (n.type == "compare") n.text = "gt";
    const SelectionSpec b = ReadSelection(g, Id(g, "f"));
    CHECK(b.broken && b.rows.empty());
    std::printf("  %s\n", b.formula.c_str());
    CHECK(b.formula.find("compare_gt") != std::string::npos && b.formula.find("index") != std::string::npos);
    CHECK(SelectionSummary(g, Id(g, "f")).find(b.formula) != std::string::npos);
    // a Selection written in code by hand that is not the shape
    Graph h;
    CHECK(Code(&h, "g = grid(count_x: 4, count_y: 1)\nf = g |> fade(opacity: 50, selection: index % 3 == 0)\noutput(f)\n"));
    CHECK(ReadSelection(h, Id(h, "f")).broken);
}

TEST(selection_summary_text)
{
    Graph g;
    CHECK(Code(&g, "c = circle(count: 6, radius: 10)\nf = c |> fade(opacity: 50)\noutput(f)\n"));
    SelectionSpec s;
    s.rows = {SelRow{}, Row(SelKind::Random)};
    s.rows[0].indices = "1, 3, 5";
    s.rows[1].percent = 50;
    CHECK(WriteSelection(g, Id(g, "f"), s));
    std::printf("  %s\n", SelectionSummary(g, Id(g, "f")).c_str());
    CHECK(SelectionSummary(g, Id(g, "f")) == "Index of circle = 1, 3, 5 and Random 50%");
    s.rows.push_back(Row(SelKind::Every, SelMode::Add));
    s.rows.push_back(Row(SelKind::Position, SelMode::Subtract, true));
    CHECK(WriteSelection(g, Id(g, "f"), s));
    std::printf("  %s\n", SelectionSummary(g, Id(g, "f")).c_str());
    CHECK(SelectionSummary(g, Id(g, "f")) == "Index of circle = 1, 3, 5 and Random 50% ... and 2 more");
    s.rows = {Row(SelKind::Every, SelMode::Add, true)};
    CHECK(WriteSelection(g, Id(g, "f"), s));
    CHECK(SelectionSummary(g, Id(g, "f")).rfind("not ", 0) == 0);
}

TEST(selection_shared_and_separate)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 4, count_y: 1)\nf = g |> fade(opacity: 50)\nm = f |> move(position: vec(0, 10, 0))\noutput(m)\n"));
    SelectionSpec s;
    s.rows = {SelRow{}};
    s.rows[0].indices = "1, 2";
    CHECK(WriteSelection(g, Id(g, "f"), s));
    CHECK(SelectionShared(g, Id(g, "f")) == 0);
    // the same block into the Move too
    std::string why;
    const Link sel = g.Find(Id(g, "f"))->In("selection")->link;
    CHECK(Connect(g, sel.from, sel.output, Id(g, "m"), "selection", &why));
    const int a = SelectionShared(g, Id(g, "f")), b = SelectionShared(g, Id(g, "m"));
    CHECK(a != 0 && a == b);
    // writing one writes both
    s.rows[0].indices = "3";
    CHECK(WriteSelection(g, Id(g, "f"), s));
    CHECK(SpecText(ReadSelection(g, Id(g, "m"))) == "index intersect 3");
    const auto before = Evaluate(g, Ctx8()).elements;
    // separate: two blocks, the same copies
    CHECK(MakeSeparate(g, Id(g, "m")));
    CHECK(SelectionShared(g, Id(g, "f")) == 0 && SelectionShared(g, Id(g, "m")) == 0);
    CHECK(g.Find(Id(g, "f"))->In("selection")->link.from != g.Find(Id(g, "m"))->In("selection")->link.from);
    const auto after = Evaluate(g, Ctx8()).elements;
    CHECK(before.size() == 4 && after.size() == 4);
    for (size_t k = 0; k < before.size() && k < after.size(); k++)
        CHECK(before[k].opacity == after[k].opacity && before[k].pos[1] == after[k].pos[1]);
    s.rows[0].indices = "1";
    CHECK(WriteSelection(g, Id(g, "m"), s));
    CHECK(SpecText(ReadSelection(g, Id(g, "f"))) == "index intersect 3");
}

TEST(selection_counts_its_level)
{
    // the outermost level by default: the grid's first copy (a ring of 4) fades
    Graph g;
    CHECK(Code(&g, kFade));
    SelectionSpec s;
    s.rows = {SelRow{}};
    s.rows[0].indices = "1";
    CHECK(WriteSelection(g, Id(g, "f"), s));
    CHECK(SelectionNoun(g, Id(g, "f")) == "grid");
    auto e = Evaluate(g, Ctx8()).elements;
    CHECK(e.size() == 12);
    for (size_t k = 0; k < e.size(); k++) CHECK_NEAR(e[k].opacity, k < 4 ? 0.5 : 1, 1e-12);
    // level: c, the circle's copies numbered over the whole level: the rack's 1, 5, 9 are each ring's first
    Graph h;
    CHECK(Code(&h, "c = circle(count: 4, radius: 10)\ng = c |> grid(count_x: 3, count_y: 1)\nf = g |> fade(opacity: 50, level: c)\noutput(f)\n"));
    s.rows[0].indices = "1, 5, 9";
    CHECK(WriteSelection(h, Id(h, "f"), s));
    CHECK(SelectionNoun(h, Id(h, "f")) == "circle");
    e = Evaluate(h, Ctx8()).elements;
    CHECK(e.size() == 12);
    for (size_t k = 0; k < e.size(); k++) CHECK_NEAR(e[k].opacity, k % 4 == 0 ? 0.5 : 1, 1e-12);
    // the placement's name; the leaves: "copy"
    Graph p;
    CHECK(Code(&p, "a = points(1)\nf = a |> fade(opacity: 50)\noutput(f)\n"));
    CHECK(SelectionNoun(p, Id(p, "f")) == "points");
    Graph q;
    CHECK(Code(&q, "a = layer(1)\nf = a |> fade(opacity: 50, level: leaves)\noutput(f)\n"));
    CHECK(SelectionNoun(q, Id(q, "f")) == "copy");
}

TEST(selection_pick_from_counts_its_level)
{
    // pick(..., from: layers) writes the grid's copies: Index 1 re-picks only the first one
    Graph g;
    CHECK(Code(&g, "layers = merge(layer(1), layer(2))\ng = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(1, from: layers)\noutput(p)\n"));
    SelectionSpec s;
    s.rows = {SelRow{}};
    s.rows[0].indices = "1";
    CHECK(WriteSelection(g, Id(g, "p"), s));
    CHECK(SelectionNoun(g, Id(g, "p")) == "grid");
    std::string src;
    for (const auto& x : Evaluate(g, Ctx8()).elements) src += (src.empty() ? "" : " ") + std::to_string(x.source + 1);
    std::printf("  %s\n", src.c_str());
    CHECK(src == "2 1 2 1 2 1 2");
}

TEST(selection_refused_without_input)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 4, count_y: 1)\noutput(g)\n"));
    SelectionSpec s;
    s.rows = {SelRow{}};
    CHECK(!WriteSelection(g, Id(g, "g"), s));
    // and a row it cannot write
    Graph h;
    CHECK(Code(&h, kFade));
    s.rows[0].indices = "one";
    CHECK(!WriteSelection(h, Id(h, "f"), s));
    CHECK(h.Find(Id(h, "f"))->In("selection")->link.from == 0);
}
