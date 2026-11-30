// The stack view's rows and operations (design v5 14, 20.4.1; dx5_stack.cpp).
#include <algorithm>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext CtxS()
{
    EvalContext c;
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

// "key key ...", a branch's first row as "[key", a collapsed one as "(key)"
std::string Rows(const Graph& g)
{
    std::string s;
    for (const StackRow& r : StackRows(g)) {
        const Node* n = g.Find(r.node);
        std::string k = n ? n->key : "?";
        if (r.collapsedGraph) k = "(" + k + ")";
        if (r.branchOf) k = "[" + k;
        if (r.depth) k = std::to_string(r.depth) + k;
        s += (s.empty() ? "" : " ") + k;
    }
    return s;
}

const Node* OfType(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return &n;
    return nullptr;
}

}  // namespace

TEST(stack_rows_default)
{
    const Graph g = DefaultPreset().graph;
    CHECK(Rows(g) == "g s output1" || Rows(g) == "g s out");
    std::printf("  rows: %s\n", Rows(g).c_str());
    CHECK(StackRows(Graph{}).empty());
}

TEST(stack_rows_branch_and_shared)
{
    Graph g;
    CHECK(Code(&g, "a = grid(cx: 2, cy: 2, sx: 10, sy: 10)\nb = circle(count: 3, radius: 20)\nm = merge(a, b)\noutput(m)\n"));
    const std::vector<StackRow> rows = StackRows(g);
    CHECK(rows.size() == 4);
    if (rows.size() == 4) {
        CHECK(g.Find(rows[0].node)->key == "a" && rows[0].depth == 0);
        CHECK(g.Find(rows[1].node)->key == "m");
        CHECK(g.Find(rows[2].node)->key == "b" && rows[2].depth == 1 && rows[2].branchOf == rows[1].node && rows[2].branchInput == "b");
        CHECK(g.Find(rows[3].node)->type == "output");
    }
    // one output read twice: from there up is one row that opens the node view
    Graph h;
    CHECK(Code(&h, "h = grid(cx: 2, cy: 2, sx: 10, sy: 10)\na = set_opacity(h, 0.5)\nb = set_opacity(h, 1)\nm = merge(a, b)\noutput(m)\n"));
    std::printf("  shared: %s\n", Rows(h).c_str());
    const std::vector<StackRow> hr = StackRows(h);
    CHECK(hr.size() == 6);
    if (hr.size() == 6) {
        CHECK(hr[0].collapsedGraph && h.Find(hr[0].node)->key == "h");
        CHECK(h.Find(hr[1].node)->key == "a" && h.Find(hr[2].node)->key == "m");
        CHECK(hr[3].collapsedGraph && hr[3].depth == 1);
        CHECK(h.Find(hr[4].node)->key == "b" && hr[4].depth == 1);
    }
}

TEST(stack_insert_move_remove)
{
    Graph g = DefaultPreset().graph;
    const std::string code0 = GraphToCode(g);
    const size_t n0 = Evaluate(g, CtxS()).elements.size();
    const uint32_t s = g.FindKey("s")->id;
    std::string why;
    const uint32_t r = StackInsertAfter(g, s, "set_opacity", &why);
    CHECK(r != 0);
    CHECK(g.Find(r) && g.Find(r)->key == "s_set_opacity");
    std::printf("  inserted: %s\n", Rows(g).c_str());
    const std::vector<StackRow> rows = StackRows(g);
    CHECK(rows.size() == 4 && rows[2].node == r);
    CHECK(Evaluate(g, CtxS()).elements.size() == n0);
    // up: g, s_set_opacity, s
    CHECK(StackMove(g, r, -1, &why));
    const std::vector<StackRow> up = StackRows(g);
    CHECK(up.size() == 4 && up[1].node == r && up[2].node == s);
    CHECK(Evaluate(g, CtxS()).elements.size() == n0);
    // the grid has no row above it to swap with (a generator with nothing in its elm)
    CHECK(!StackMove(g, g.FindKey("g")->id, -1, &why));
    // down again, then out: the code is what it was
    CHECK(StackMove(g, r, +1, &why));
    CHECK(StackRows(g)[2].node == r);
    CHECK(StackRemove(g, r, &why));
    CHECK(GraphToCode(g) == code0);
    if (GraphToCode(g) != code0) std::printf("  before:\n%s  after:\n%s  rows: %s\n", code0.c_str(), GraphToCode(g).c_str(), Rows(g).c_str());
    CHECK(!StackRemove(g, g.OutputNode()->id, &why));
    // the Output's input: a row at the bottom
    const uint32_t b = StackInsertInto(g, g.OutputNode()->id, g.OutputNode()->inputs[0].name, "set_rotation", &why);
    CHECK(b != 0 && StackRows(g).size() == 4 && StackRows(g)[2].node == b);
    // the add menu holds rows only
    const std::vector<std::string> types = StackAddTypes(g);
    auto has = [&](const std::string& t) { return std::find(types.begin(), types.end(), t) != types.end(); };
    CHECK(has("set_position") && has("delete") && has("repeat") && has("grid"));
    CHECK(!has("output") && !has("each") && !has("math") && !has("position"));
    CHECK(StackInsertAfter(g, s, "math", &why) == 0);
}

TEST(stack_levels)
{
    Graph g;
    CHECK(Code(&g, "h = circle(count: 6, radius: 20) |> grid(cx: 2, cy: 2, sx: 100, sy: 100)\ns = set_opacity(h, 0.5)\noutput(s)\n"));
    const Node* s = g.FindKey("s");
    CHECK(s && TakesLevel(g, *s));
    if (!s) return;
    const std::vector<StackLevel> lv = StackLevels(g, s->id);
    std::string all;
    for (const StackLevel& l : lv) all += "[" + l.ref + "=" + l.label + "]";
    std::printf("  levels: %s\n", all.c_str());
    CHECK(lv.size() == 4);
    if (lv.size() == 4) {
        CHECK(lv[0].ref.empty() && lv[0].label == "Auto (Grid)");
        CHECK(lv[1].label == "Grid" && lv[2].label == "Circle");
        CHECK(lv[3].ref == "leaves" && lv[3].label == "Each copy");
    }
    CHECK(StackLevelLabel(g, s->id) == "Auto (Grid)");
    std::string why;
    CHECK(SetLevel(g, s->id, "leaves", &why));
    CHECK(StackLevelLabel(g, s->id) == "Each copy");
    CHECK(GraphToCode(g).find("level: leaves") != std::string::npos);
    const size_t leaves = Evaluate(g, CtxS()).elements.size();
    CHECK(leaves == 24);
    CHECK(lv.size() == 4 && SetLevel(g, s->id, lv[2].ref, &why));
    CHECK(StackLevelLabel(g, s->id) == "Circle");
    CHECK(!SetLevel(g, s->id, "nowhere", &why));
    CHECK(!TakesLevel(g, *OfType(g, "grid")));
    // the code reads back the level the stack set
    Graph back;
    CHECK(Code(&back, GraphToCode(g)));
    CHECK(back.FindKey("s") && back.FindKey("s")->level == g.FindKey("s")->level);
}
