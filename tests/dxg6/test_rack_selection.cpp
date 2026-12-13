// Plan F4c: the rack's Selection (design 08 "Selection"): its formula's fixed shape as rows, the summary, the noun,
// shared Selections and Make Separate.
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "dxg6/rack2.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t TypeId(const Graph& g, const std::string& type, int nth = 0)
{
    for (const Node& n : g.nodes)
        if (n.type == type && nth-- == 0) return n.id;
    return 0;
}

SelRow IndexRow(const std::string& items, SelMode mode = SelMode::Intersect, bool invert = false)
{
    SelRow r;
    r.kind = SelKind::Index, r.indices = items, r.mode = mode, r.invert = invert;
    return r;
}
SelRow EveryRow(int every, int start, SelMode mode = SelMode::Intersect, bool invert = false)
{
    SelRow r;
    r.kind = SelKind::Every, r.every = every, r.start = start, r.mode = mode, r.invert = invert;
    return r;
}
SelRow RandomRow(double percent, int seed, SelMode mode = SelMode::Intersect, bool invert = false)
{
    SelRow r;
    r.kind = SelKind::Random, r.percent = percent, r.seed = seed, r.mode = mode, r.invert = invert;
    return r;
}
SelRow PositionRow(int axis, double lo, double hi, SelMode mode = SelMode::Intersect, bool invert = false)
{
    SelRow r;
    r.kind = SelKind::Position, r.axis = axis, r.lo = lo, r.hi = hi, r.mode = mode, r.invert = invert;
    return r;
}
SelectionSpec Spec(std::vector<SelRow> rows)
{
    SelectionSpec s;
    s.rows = std::move(rows);
    return s;
}

bool SameRow(const SelRow& a, const SelRow& b, bool first)
{
    if (a.kind != b.kind || a.invert != b.invert || (!first && a.mode != b.mode)) return false;
    switch (a.kind) {
    case SelKind::Index: return a.indices == b.indices;
    case SelKind::Every: return a.every == b.every && a.start == b.start;
    case SelKind::Random: return a.percent == b.percent && a.seed == b.seed;
    case SelKind::Position: return a.axis == b.axis && a.lo == b.lo && a.hi == b.hi;
    }
    return false;
}
bool SameRows(const SelectionSpec& a, const SelectionSpec& b)
{
    if (a.broken != b.broken || a.rows.size() != b.rows.size()) return false;
    for (size_t i = 0; i < a.rows.size(); i++)
        if (!SameRow(a.rows[i], b.rows[i], i == 0)) return false;
    return true;
}

Graph Reread(const Graph& g)
{
    Graph out;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(GraphToCode(g), Graph(), &out, &errors, &notes));
    return out;
}

}  // namespace

TEST(selection_rows_round_trip)
{
    const SelRow seconds[] = {IndexRow("1, 3, 10-20"), EveryRow(4, 1), RandomRow(25, 7), PositionRow(1, -50, 50)};
    int cases = 0;
    for (const SelRow& base : seconds)
        for (SelMode mode : {SelMode::Add, SelMode::Intersect, SelMode::Subtract})
            for (bool invert : {false, true}) {
                SelRow second = base;
                second.mode = mode, second.invert = invert;
                const SelectionSpec spec = Spec({EveryRow(3, 2), second});
                SelectionSpec want = spec;
                if (mode == SelMode::Intersect && invert) want.rows[1].mode = SelMode::Subtract, want.rows[1].invert = false;
                Graph g = Read("grid() |> rotate();");
                const uint32_t r = TypeId(g, "rotate");
                CHECK(WriteSelection(g, r, spec));
                const SelectionSpec got = ReadSelection(g, r);
                CHECK(SameRows(got, want));
                const Graph again = Reread(g);
                CHECK(SameRows(ReadSelection(again, TypeId(again, "rotate")), want));
                cases++;
            }
    CHECK(cases == 24);
}

TEST(selection_code_text)
{
    Graph g = Read("grid() |> rotate();");
    const uint32_t r = TypeId(g, "rotate");
    CHECK(WriteSelection(g, r, Spec({IndexRow("1, 3"), RandomRow(50, 0)})));
    CHECK(InputCode(g, r, "selection") == "(@index == 0 || @index == 2) && random() < 0.5");
}

TEST(selection_empty_is_default)
{
    Graph g = Read("grid() |> rotate(selection: @index == 0);");
    const uint32_t r = TypeId(g, "rotate");
    CHECK(WriteSelection(g, r, Spec({})));
    CHECK(GraphToCode(g).find("selection") == std::string::npos);
    CHECK(ReadSelection(g, r).rows.empty() && !ReadSelection(g, r).broken);
    const Graph f = Read("grid() |> rotate(selection: false);");
    const SelectionSpec s = ReadSelection(f, TypeId(f, "rotate"));
    CHECK(s.broken && s.formula == "false");
}

TEST(selection_from_nodes)
{
    Graph g = Read("grid() |> rotate();");
    const uint32_t r = TypeId(g, "rotate");
    const uint32_t a = AddNodeAt(g, "attr", -400, 200);
    g.Find(a)->text = "index";
    const uint32_t c = AddNodeAt(g, "compare", -200, 200);
    std::string why;
    CHECK(SetMathOp(g, c, "eq", &why));
    g.Find(c)->In("b")->value = Value::I(2);
    CHECK(Connect(g, a, 0, c, "a", &why));
    CHECK(Connect(g, c, 0, r, "selection", &why));
    CHECK(SameRows(ReadSelection(g, r), Spec({IndexRow("3")})));
}

TEST(selection_broken_shows_formula)
{
    const Graph g = Read("grid() |> rotate(rotation: vec(0, 0, 30), selection: @index % 3 >= 0);");
    const uint32_t r = TypeId(g, "rotate");
    const SelectionSpec s = ReadSelection(g, r);
    CHECK(s.broken && s.rows.empty() && s.formula == "@index % 3 >= 0");
    CHECK(SelectionSummary(g, r) == "\xC6\x92 @index % 3 >= 0");
    const Graph ok = Read("grid() |> rotate(selection: @index % 3 == 0);");
    CHECK(SameRows(ReadSelection(ok, TypeId(ok, "rotate")), Spec({EveryRow(3, 1)})));
}

TEST(selection_write_refuses)
{
    Graph g = Read("grid() |> rotate(selection: @index == 0);");
    const uint32_t r = TypeId(g, "rotate");
    const std::string before = GraphToCode(g);
    CHECK(!WriteSelection(g, r, Spec({IndexRow("0")})));
    CHECK(!WriteSelection(g, r, Spec({IndexRow("3-1")})));
    CHECK(!WriteSelection(g, r, Spec({IndexRow("a")})));
    CHECK(!WriteSelection(g, r, Spec({EveryRow(0, 1)})));
    CHECK(!WriteSelection(g, r, Spec({RandomRow(50, -1)})));
    CHECK(!WriteSelection(g, r, Spec({PositionRow(3, 0, 1)})));
    CHECK(!WriteSelection(g, TypeId(g, "grid"), Spec({IndexRow("1")})));
    CHECK(GraphToCode(g) == before);
}

TEST(selection_summary)
{
    Graph g = Read("grid() |> rotate();");
    const uint32_t r = TypeId(g, "rotate");
    CHECK(SelectionSummary(g, r) == "All");
    CHECK(WriteSelection(g, r, Spec({IndexRow("1, 3"), RandomRow(50, 0)})));
    CHECK(SelectionSummary(g, r) == "Index of grid = 1, 3 and Random 50%");
    CHECK(WriteSelection(g, r, Spec({IndexRow("1"), RandomRow(50, 0), EveryRow(2, 1)})));
    CHECK(SelectionSummary(g, r) == "Index of grid = 1 and Random 50% ... and 1 more");
    CHECK(WriteSelection(g, r, Spec({EveryRow(2, 2)})));
    CHECK(SelectionSummary(g, r) == "Every 2 of grid, from 2");
    CHECK(WriteSelection(g, r, Spec({IndexRow("1", SelMode::Intersect, true)})));
    CHECK(SelectionSummary(g, r) == "not Index of grid = 1");
    CHECK(WriteSelection(g, r, Spec({IndexRow("1"), EveryRow(2, 1, SelMode::Subtract)})));
    CHECK(SelectionSummary(g, r) == "Index of grid = 1 except Every 2 of grid");
    CHECK(WriteSelection(g, r, Spec({PositionRow(0, 0, 100), IndexRow("2", SelMode::Add)})));
    CHECK(SelectionSummary(g, r) == "Position X 0 to 100 or Index of grid = 2");
}

TEST(selection_noun)
{
    const Graph a = Read("grid() |> rotate();");
    CHECK(SelectionNoun(a, TypeId(a, "rotate")) == "grid");
    const Graph b = Read("grid() |> circle() |> rotate();");
    CHECK(SelectionNoun(b, TypeId(b, "rotate")) == "circle");
    const Graph c = Read("rotate();");
    CHECK(SelectionNoun(c, TypeId(c, "rotate")) == "copy");
}

TEST(selection_noun_in_map)
{
    const Graph g = Read("grid() |> circle(count: 4) |> map(level: 2, rotate());");
    CHECK(SelectionNoun(g, TypeId(g, "rotate")) == "grid");
    CHECK(SelectionNoun(g, TypeId(g, "map")) == "grid");
}

// ---- shared Selections (Task 2) ----

TEST(selection_shared_and_separate)
{
    Graph g = Read("sel = @index % 2 == 0;\ngrid() |> rotate(selection: sel) |> move(selection: sel);");
    const uint32_t r = TypeId(g, "rotate"), m = TypeId(g, "move");
    CHECK(SelectionShared(g, r) == 1 && SelectionShared(g, m) == 1);
    CHECK(SameRows(ReadSelection(g, r), Spec({EveryRow(2, 1)})));
    const SelectionSpec two = Spec({EveryRow(2, 1), RandomRow(50, 0)});
    CHECK(WriteSelection(g, r, two));
    CHECK(SameRows(ReadSelection(g, m), two));
    CHECK(InputCode(g, r, "selection") == "sel");
    CHECK(MakeSeparate(g, r));
    CHECK(SelectionShared(g, r) == 0 && SelectionShared(g, m) == 0);
    CHECK(SameRows(ReadSelection(g, r), two));
    CHECK(InputCode(g, r, "selection") != "sel" && InputCode(g, m, "selection") == "sel");
    CHECK(TypeId(g, "expr") != 0);
}

TEST(selection_shared_numbers)
{
    const Graph g = Read("a = @index == 0;\nb = @index == 1;\n"
                         "grid() |> rotate(selection: a) |> move(selection: a) |> fade(selection: b) |> scale(selection: b);");
    const uint32_t e0 = TypeId(g, "expr"), e1 = TypeId(g, "expr", 1);
    const bool aFirst = g.Find(e0)->text.rfind("a ", 0) == 0 ? e0 < e1 : e1 < e0;
    CHECK(SelectionShared(g, TypeId(g, "rotate")) == (aFirst ? 1 : 2));
    CHECK(SelectionShared(g, TypeId(g, "fade")) == (aFirst ? 2 : 1));
}

TEST(make_separate_refuses_unshared)
{
    Graph g = Read("sel = @index == 0;\ngrid() |> rotate(selection: sel) |> move(selection: @index == 1);");
    const std::string before = GraphToCode(g);
    CHECK(!MakeSeparate(g, TypeId(g, "rotate")));
    CHECK(!MakeSeparate(g, TypeId(g, "move")));
    CHECK(GraphToCode(g) == before);
}

// ---- final review of plan F4c ----

TEST(selection_percent_is_clean_in_code)
{
    // I1: the percent's decimal, not its float noise
    Graph g = Read("grid() |> rotate();");
    const uint32_t r = TypeId(g, "rotate");
    CHECK(WriteSelection(g, r, Spec({RandomRow(33.3, 0)})));
    CHECK(InputCode(g, r, "selection") == "random() < 0.333");
    CHECK(WriteSelection(g, r, Spec({RandomRow(0.7, 0)})));
    CHECK(InputCode(g, r, "selection") == "random() < 0.007");
    CHECK(SameRows(ReadSelection(g, r), Spec({RandomRow(0.7, 0)})));
}

TEST(selection_reversed_range_is_broken)
{
    // I2: a range read must be one it can write
    const Graph g = Read("grid() |> rotate(selection: @index >= 5 && @index <= 2);");
    CHECK(ReadSelection(g, TypeId(g, "rotate")).broken);
}

TEST(selection_named_value_used_elsewhere_is_not_rewritten)
{
    // I3: a value another formula reads is not rewritten through one unit's Selection
    Graph g = Read("sel = @index == 0;\nt = sel || @index == 5;\ngrid() |> rotate(selection: sel) |> move(selection: t);");
    const uint32_t r = TypeId(g, "rotate"), m = TypeId(g, "move");
    const SelectionSpec before = ReadSelection(g, m);
    CHECK(WriteSelection(g, r, Spec({EveryRow(2, 1)})));
    CHECK(SameRows(ReadSelection(g, r), Spec({EveryRow(2, 1)})));
    CHECK(InputCode(g, m, "selection") == "t");
    CHECK(SameRows(ReadSelection(g, m), before));
    for (const Node& n : g.nodes)
        if (n.type == "expr" && n.text.rfind("sel ", 0) == 0) CHECK(n.text == "sel = @index == 0");
}

TEST(selection_value_read_elsewhere_is_not_shared)
{
    const Graph g = Read("sel = @index == 0;\nt = sel || @index == 5;\ngrid() |> rotate(selection: sel) |> move(selection: sel) |> fade(selection: t);");
    CHECK(SelectionShared(g, TypeId(g, "rotate")) == 0);
}
