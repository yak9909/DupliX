// Plan P1.5e Task 5: the editor's new operations (design v5 4.4, 8.3, 12, 12.1): copy a built-in group for
// yourself, group a selection (Ctrl+G) and back, an Expression to a group, collapse into an Expression of several
// outputs, the unused macros, and the script's new commands.
#include <cstdio>
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx5()
{
    EvalContext c;
    std::vector<double> m(32);
    std::vector<int64_t> im(32);
    for (int k = 0; k < 32; k++) m[k] = MacroDefault(k), im[k] = IntMacroDefault(k);
    c.macro = [m](int k, double) { return m[k]; };
    c.intMacro = [im](int k, double) { return im[k]; };
    return c;
}

bool SameElements(const dxg::EvalResult& a, const dxg::EvalResult& b, bool ids)
{
    if (a.elements.size() != b.elements.size()) return false;
    for (size_t k = 0; k < a.elements.size(); k++) {
        for (int j = 0; j < 3; j++)
            if (a.elements[k].pos[j] != b.elements[k].pos[j]) return false;
        if (ids && a.elements[k].id != b.elements[k].id) return false;
    }
    return true;
}

bool ReadE(const std::string& code, Graph* g)
{
    std::vector<Diag> errs, notes;
    if (ApplyCode(*g, code, &errs, &notes)) return true;
    std::printf("  cannot read: %s\n", errs.empty() ? "?" : errs[0].msg.c_str());
    return false;
}

}  // namespace

TEST(copy_group_same_elements)
{
    Preset p = DefaultPreset();
    Graph g = p.graph;
    const auto before = Evaluate(g, Ctx5());
    const Node* grid = nullptr;
    for (const Node& n : g.nodes)
        if (n.type == "grid") grid = &n;
    CHECK(grid != nullptr);
    if (!grid) return;
    const std::string key = grid->key;
    std::string name;
    CHECK(CopyGroupForSelf(g, grid->id, &name));
    CHECK(name == "grid_copy" && g.FindKey(key) && g.FindKey(key)->type == "grid_copy");
    CHECK(FindUserGroup(g, "grid_copy") != nullptr);
    const auto after = Evaluate(g, Ctx5());
    CHECK(after.warnings.empty());
    CHECK(SameElements(before, after, true));
    // a second copy gets the next name
    uint32_t other = AddNodeAt(g, "grid", 0, 0);
    CHECK(CopyGroupForSelf(g, other, &name) && name == "grid_copy_2");
    // the code reads back the same
    const std::string code = GraphToCode(g);
    CHECK(code.find("group grid_copy(") != std::string::npos);
    Graph back;
    std::vector<Diag> errs, notes;
    CHECK(CodeToGraph(code, g, &back, &errs, &notes));
    std::string why;
    CHECK(SameGraph(g, back, &why));
    if (!why.empty()) std::printf("  %s\n", why.c_str());
}

TEST(group_selection_wires)
{
    Graph g;
    CHECK(ReadE("g = grid(count_x: 3, count_y: 2)\n"
        "h = g |> set_position(position * 2)\n"
        "output(h)\n", &g));
    const auto before = Evaluate(g, Ctx5());
    const Node* h = g.FindKey("h");
    CHECK(h != nullptr);
    if (!h) return;
    std::vector<uint32_t> sel = {h->id};
    for (const Node& n : g.nodes)
        if (n.key.rfind("h.", 0) == 0) sel.push_back(n.id);  // its formula
    uint32_t gn = 0;
    CHECK(GroupSelection(g, sel, "", &gn));
    const Node* G = g.Find(gn);
    CHECK(G && G->type == "group1");
    const UserGroup* u = G ? FindUserGroup(g, G->type) : nullptr;
    CHECK(u && u->def.inputs.size() == 1 && u->def.inputs[0].type == Type::Geometry && u->def.outputs.size() == 1);
    CHECK(!g.FindKey("h"));
    const auto after = Evaluate(g, Ctx5());
    CHECK(SameElements(before, after, false));
}

TEST(ungroup_restores)
{
    Graph g;
    CHECK(ReadE("g = grid(count_x: 3, count_y: 2)\n"
        "h = g |> set_position(position * 2)\n"
        "output(h)\n", &g));
    const Graph orig = g;
    std::vector<uint32_t> sel;
    for (const Node& n : g.nodes)
        if (n.key == "h" || n.key.rfind("h.", 0) == 0) sel.push_back(n.id);
    uint32_t gn = 0;
    CHECK(GroupSelection(g, sel, "", &gn));
    CHECK(UngroupNode(g, gn));
    CHECK(g.groups.empty());
    std::string why;
    CHECK(SameGraph(orig, g, &why));
    if (!why.empty()) std::printf("  %s\n", why.c_str());
}

TEST(ungroup_remaps_vector_parts)
{
    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", "src", 0, 0);
    const uint32_t grid = AddNode(g, "set_position", "set_position", 220, 0);
    for (const char* part : {"position.x", "position.y", "position.z"})
        CHECK(Connect(g, src, 1, grid, part, nullptr));
    uint32_t group = 0;
    CHECK(GroupSelection(g, {src, grid}, "", &group));
    CHECK(UngroupNode(g, group));

    const Node* restoredSource = g.FindKey("src");
    const Node* restoredGrid = g.FindKey("set_position");
    CHECK(restoredSource && restoredSource->id != src && restoredGrid);
    if (!restoredSource || !restoredGrid) return;
    const InputSlot& spacing = *restoredGrid->In("position");
    CHECK(!spacing.link.from);
    for (const Link& part : spacing.part) CHECK(part.from == restoredSource->id && part.output == 1);
}

TEST(ungroup_rotation_part_keeps_rotation)
{
    for (const double tilt : {20.0, 120.0}) {
        Graph g;
        CHECK(ReadE("group turn(geometry: geometry, tilt: float = " + Num(tilt) + ", angle: float = 45) {\n"
                    "  r = geometry |> set_rotation(vec(10, tilt, angle))\n  return r\n}\n"
                    "g = turn(geometry: points(1))\noutput(g)\n", &g));
        const Node* output = g.OutputNode();
        const Node* group = output ? g.Find(output->In("geometry")->link.from) : nullptr;
        CHECK(group && group->type == "turn");
        if (!group || group->type != "turn") continue;
        const auto before = Evaluate(g, Ctx5());
        CHECK(UngroupNode(g, group->id));
        output = g.OutputNode();
        const Node* r = output ? g.Find(output->In("geometry")->link.from) : nullptr;
        CHECK(r && r->type == "set_rotation");
        if (!r || r->type != "set_rotation") continue;
        const InputSlot& rotation = *r->In("rotation");
        CHECK(rotation.value.type == Type::Rotation && !HasAdapter(rotation));
        CHECK(SameRotation(rotation.value.q, QuatXYZ(10, tilt, 45), 1e-12));
        const auto after = Evaluate(g, Ctx5());
        CHECK(before.elements.size() == 1 && after.elements.size() == 1);
        if (before.elements.size() == 1 && after.elements.size() == 1)
            for (int i = 0; i < 9; ++i) CHECK_NEAR(after.elements[0].basis[i], before.elements[0].basis[i], 1e-12);
    }
}

TEST(ungroup_rotation_part_keeps_wired_axis)
{
    Graph g;
    CHECK(ReadE("group turn(geometry: geometry, a: float, angle: float = 45) {\n"
                "  r = geometry |> set_rotation(vec(a, 20, angle))\n  return r\n}\n"
                "g = turn(geometry: points(1), a: m1)\noutput(g)\n", &g));
    const Node* output = g.OutputNode();
    const Node* group = output ? g.Find(output->In("geometry")->link.from) : nullptr;
    CHECK(group && group->type == "turn");
    if (!group || group->type != "turn") return;
    const Link x = group->In("a")->link;
    CHECK(x.from != 0);

    EvalContext ctx = Ctx5();
    ctx.macro = [](int k, double) { return k == 0 ? 10.0 : 0.0; };
    const auto before = Evaluate(g, ctx);
    CHECK(UngroupNode(g, group->id));
    output = g.OutputNode();
    const Node* r = output ? g.Find(output->In("geometry")->link.from) : nullptr;
    CHECK(r && r->type == "set_rotation");
    if (!r || r->type != "set_rotation") return;
    const InputSlot& rotation = *r->In("rotation");
    CHECK(!rotation.link.from && rotation.part[0].from == x.from && rotation.part[0].output == x.output);
    CHECK(!rotation.part[1].from && !rotation.part[2].from);

    const auto after = Evaluate(g, ctx);
    CHECK(before.elements.size() == 1 && after.elements.size() == 1);
    if (before.elements.size() != 1 || after.elements.size() != 1) return;
    const Rot expected = RotXYZ(10, 20, 45);
    for (int i = 0; i < 9; ++i) {
        CHECK_NEAR(before.elements[0].basis[i], expected.m[i], 1e-12);
        CHECK_NEAR(after.elements[0].basis[i], expected.m[i], 1e-12);
    }
}

TEST(ungroup_refuses_unrepresentable_rotation_parts)
{
    struct Case {
        const char* vector;
        double angle, y, z;
    };
    const Case cases[] = {{"vec(a, 90, angle)", 45, 90, 45}, {"vec(a, angle, 0)", 120, 120, 0}};
    EvalContext ctx = Ctx5();
    ctx.macro = [](int k, double) { return k == 0 ? 10.0 : 0.0; };
    for (const Case& test : cases) {
        Graph g;
        CHECK(ReadE("group turn(geometry: geometry, a: float, angle: float = " + Num(test.angle) + ") {\n"
                    "  r = geometry |> set_rotation(" + test.vector + ")\n  return r\n}\n"
                    "g = turn(geometry: points(1), a: m1)\noutput(g)\n", &g));
        const Node* output = g.OutputNode();
        const Node* group = output ? g.Find(output->In("geometry")->link.from) : nullptr;
        CHECK(group && group->type == "turn");
        if (!group || group->type != "turn") continue;
        CHECK(group->In("a") && group->In("a")->link.from);
        const UserGroup* def = FindUserGroup(g, group->type);
        const Node* r = nullptr;
        if (def && def->body) {
            for (const Node& candidate : def->body->nodes)
                if (candidate.type == "set_rotation") r = &candidate;
        }
        CHECK(r && r->In("rotation")->part[0].from);
        const auto before = Evaluate(g, ctx);
        const std::string saved = Serialize(g);
        CHECK(!UngroupNode(g, group->id));
        CHECK(Serialize(g) == saved);
        const auto after = Evaluate(g, ctx);
        CHECK(before.elements.size() == 1 && after.elements.size() == 1);
        if (before.elements.size() != 1 || after.elements.size() != 1) continue;
        const Rot expected = RotXYZ(10, test.y, test.z);
        for (int i = 0; i < 9; ++i) {
            CHECK_NEAR(before.elements[0].basis[i], expected.m[i], 1e-12);
            CHECK_NEAR(after.elements[0].basis[i], expected.m[i], 1e-12);
        }
    }
}

TEST(ungroup_keeps_grid_counts)
{
    Graph g;
    CHECK(ReadE("group layout(rows: int = 3) {\n"
                "  grid_node = grid(count_x: 2, count_y: rows)\n  return grid_node\n}\n"
                "g = layout()\noutput(g)\n", &g));
    const Node* group = g.FindKey("g");
    if (!group) return;
    const auto before = Evaluate(g, Ctx5());
    CHECK(UngroupNode(g, group->id));
    const Node* grid = g.FindKey("grid_node");
    CHECK(grid != nullptr);
    if (!grid) return;
    CHECK(grid->In("count_x")->value.type == Type::Int && grid->In("count_x")->value.i == 2);
    CHECK(grid->In("count_y")->value.type == Type::Int && grid->In("count_y")->value.i == 3);
    CHECK(before.elements.size() == 6 && SameElements(before, Evaluate(g, Ctx5()), false));
}

TEST(expression_to_group)
{
    Graph g;
    CHECK(ReadE("g = points(3)\nh = g |> set_position(vec(index * 10 + m2, 0, 0))\noutput(h)\n", &g));
    const auto before = Evaluate(g, Ctx5());
    const Node* e = g.FindKey("h.position");
    CHECK(e && e->type == "expr");
    if (!e) return;
    std::string name;
    CHECK(ExpressionToGroup(g, e->id, &name));
    CHECK(FindUserGroup(g, name) != nullptr);
    CHECK(SameElements(before, Evaluate(g, Ctx5()), true));
}

TEST(collapse_multi_output)
{
    Graph g;
    CHECK(ReadE("g = points(3)\nh = g |> set_position(combine_xyz(math_mul(index, 2), math_add(index, 1), 0))\noutput(h)\n", &g));
    const auto before = Evaluate(g, Ctx5());
    std::vector<uint32_t> sel;
    for (const Node& n : g.nodes)
        if (IsMathFamily(n.type) || n.type == "index") sel.push_back(n.id);
    CHECK(CollapseToExpression(g, sel));
    int exprs = 0;
    const Node* ex = nullptr;
    for (const Node& n : g.nodes)
        if (n.type == "expr") exprs++, ex = &n;
    CHECK(exprs == 1 && ex && OutputsOf(g, *ex).size() == 2);
    CHECK(SameElements(before, Evaluate(g, Ctx5()), true));
}

TEST(unused_named_macro)
{
    Preset p = DefaultPreset();
    Graph g = p.graph;
    CHECK(UnusedNamedMacros(g, false).empty());
    // take Spacing (Macro 2) off both of the grid's inputs
    for (Node& n : g.nodes)
        for (InputSlot& s : n.inputs)
            if (s.link.from) {
                const Node* f = g.Find(s.link.from);
                if (f && f->type == "macro" && f->setting == 2) s.link = {};
            }
    // its Macro node is still there: listed with the used ones (11/30), not folded
    CHECK(UnusedNamedMacros(g, false).empty());
    for (const Node& n : std::vector<Node>(g.nodes))
        if (n.type == "macro" && n.setting == 2) RemoveNode(g, n.id);
    CHECK(UnusedNamedMacros(g, false) == std::vector<int>({1}));
    CHECK(FreeMacro(g, false) != 1);
    CHECK(ExposeRefusal(g, false).empty());
}

TEST(expose_refusal_when_full)
{
    Graph g;
    for (int k = 0; k < 32; k++) RenameMacro(g, false, k, "M" + std::to_string(k));
    CHECK(FreeMacro(g, false) < 0);
    CHECK(ExposeRefusal(g, false) == "No free macro (clear the name of an unused macro to use it)");
    CHECK(ExposeRefusal(g, true).empty());
}

TEST(script_new_commands)
{
    Graph g;
    std::string err;
    std::vector<MacroWrite> w;
    const std::string script =
        "preset Grid\n"
        "add math 0 0 as m\n"
        "op m sin\n"
        "add expr 0 100 as e\n"
        "formula e x = index * 2\\ny = 3\n";
    CHECK(RunScript(g, script, &w, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    const Node* m = nullptr;
    const Node* e = nullptr;
    for (const Node& n : g.nodes) {
        if (n.type == "math") m = &n;
        if (n.type == "expr" && n.text.find("y = 3") != std::string::npos) e = &n;
    }
    CHECK(m && m->text == "sin");
    CHECK(e && OutputsOf(g, *e).size() == 2);
    const Node* grid = nullptr;
    for (const Node& n : g.nodes)
        if (n.type == "grid") grid = &n;
    CHECK(grid != nullptr);
    if (!grid) return;
    const std::string gk = grid->key;
    CHECK(RunScript(g, "copygroup " + gk + "\n", &w, &err));
    CHECK(g.FindKey(gk) && g.FindKey(gk)->type == "grid_copy");
    CHECK(RunScript(g, "connectexpr " + gk + " spacing_x\n", &w, &err));
    const InputSlot* sx = g.FindKey(gk)->In("spacing_x");
    CHECK(sx && sx->link.from && g.Find(sx->link.from)->type == "expr");
}

TEST(used_macros_inside_groups)
{
    Graph g;
    CHECK(ReadE("group sp(geometry: geometry) {\n  h = geometry |> set_position(position * m5)\n  return h\n}\ng = points(2)\nh = g |> sp()\noutput(h)\n", &g));
    CHECK((UsedMacros(g) >> 4 & 1) == 1);
}
