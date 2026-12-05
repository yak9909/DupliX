// Task 8: the editor's operations, the presets and the test scripts.
#include <algorithm>
#include <set>
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx(const std::vector<MacroWrite>& w = {})
{
    EvalContext c;
    double m[32];
    int64_t im[32];
    for (int k = 0; k < 32; k++) m[k] = MacroDefault(k), im[k] = IntMacroDefault(k);
    for (const MacroWrite& x : w) {
        if (x.kind == MacroKind::Int) im[x.k] = (int64_t)x.value;
        if (x.kind == MacroKind::Float) m[x.k] = x.value;
    }
    std::vector<double> mv(m, m + 32);
    std::vector<int64_t> iv(im, im + 32);
    c.macro = [mv](int k, double) { return mv[k]; };
    c.intMacro = [iv](int k, double) { return iv[k]; };
    return c;
}

}  // namespace

TEST(default_preset_5x5)
{
    const Preset p = DefaultPreset();
    const auto r = Evaluate(p.graph, Ctx());
    CHECK(r.elements.size() == 25 && r.warnings.empty());
    if (r.elements.size() == 25) {
        CHECK_NEAR(r.elements[0].pos[0], -200, 1e-9);
        CHECK_NEAR(r.elements[24].pos[1], 200, 1e-9);
    }
    CHECK(MacroLabel(p.graph, true, 0) == "Count");
    CHECK(MacroLabel(p.graph, false, 1) == "Spacing");
    CHECK(IntMacroDefault(0) == 5);
    CHECK(UsedIntMacros(p.graph) == 1u && UsedMacros(p.graph) == 6u);
    // the preset's macro values are the effect's defaults (a new instance draws without a write)
    for (const MacroWrite& w : p.macros)
        CHECK(w.value == (w.kind == MacroKind::Int ? (double)IntMacroDefault(w.k) : MacroDefault(w.k)));
    const auto c = Evaluate(CirclePreset().graph, Ctx(CirclePreset().macros));
    CHECK(c.elements.size() == 12);
}

TEST(expose_int_for_count)
{
    Graph g;
    const uint32_t c = AddNodeAt(g, "circle", 0, 0);
    const uint32_t o = AddNodeAt(g, "output", 300, 0);
    std::string why;
    CHECK(Connect(g, c, 0, o, "geometry", &why));
    MacroWrite w;
    CHECK(Expose(g, c, "count", &w));
    CHECK(w.kind == MacroKind::Int && w.k == 0 && w.value == 12);
    CHECK(g.Find(g.Find(c)->In("count")->link.from)->type == "int_macro");
    CHECK(g.intMacros[0].name == "Count");
    CHECK(Expose(g, c, "radius", &w));
    CHECK(w.kind == MacroKind::Float && w.k == 0 && w.value == 300);
    CHECK(g.macros[0].name == "Radius" && g.macros[0].sliderMax >= 1000);
    CHECK(Expose(g, c, "start_angle", &w) && w.k == 1 && g.macros[1].name == "Start Angle");
    CHECK(!Expose(g, c, "align", &w));  // a choice
    CHECK(UsedMacros(g) == 3u && UsedIntMacros(g) == 1u);
}

TEST(expose_vector_takes_f3m)
{
    Graph g;
    g.float3Macros[0].name = "Reserved";
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    MacroWrite w;
    CHECK(Expose(g, grid, "spacing", &w));
    const Node* macro = g.Find(g.Find(grid)->In("spacing")->link.from);
    CHECK(macro && macro->type == "f3_macro" && macro->setting == 2);
    CHECK(w.kind == MacroKind::Float3 && w.k == 1);
    CHECK(w.value3.x == 100 && w.value3.y == 100 && w.value3.z == 100);
    CHECK(g.float3Macros[0].name == "Reserved");
    const MacroSetting& spacing = g.float3Macros[1];
    CHECK(spacing.name == "Spacing" && spacing.sliderMin == 0 && spacing.sliderMax == 400);
    CHECK(UsedMacrosK(g, MacroKind::Float3) == 2u);

    CHECK(Expose(g, grid, "count", &w));
    macro = g.Find(g.Find(grid)->In("count")->link.from);
    CHECK(macro && macro->type == "i3_macro" && macro->setting == 1);
    CHECK(w.kind == MacroKind::Int3 && w.k == 0 && UsedMacrosK(g, MacroKind::Int3) == 1u);
    CHECK(w.value3.x == 5 && w.value3.y == 5 && w.value3.z == 1);
    CHECK(g.int3Macros[0].sliderMin == 1 && g.int3Macros[0].sliderMax == 50);
    CHECK(!LinkMacroK(g, grid, "spacing.x", MacroKind::Float3, 0));
}

TEST(expose_macro3_requires_unwired_components_and_extends_range)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    CHECK(LinkMacro(g, grid, "spacing.x", false, 0));
    const std::string wired = Serialize(g);
    CHECK(!Expose(g, grid, "spacing", nullptr));
    CHECK(Serialize(g) == wired);

    CHECK(Disconnect(g, grid, "spacing.x"));
    g.Find(grid)->In("spacing")->value = Value::V({-25, 60, 450});
    MacroWrite w;
    CHECK(Expose(g, grid, "spacing", &w) && w.kind == MacroKind::Float3 && w.k == 0);
    CHECK(w.value3.x == -25 && w.value3.y == 60 && w.value3.z == 450);
    CHECK(g.float3Macros[0].sliderMin == -25 && g.float3Macros[0].sliderMax == 450);
}

TEST(expr_reads_f3m1)
{
    Graph g;
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    CHECK(SetFormula(g, expr, "f3m1.x * 2", nullptr));
    const InputSlot* input = g.Find(expr)->In("f3m1");
    const Node* macro = input ? g.Find(input->link.from) : nullptr;
    CHECK(macro && macro->type == "f3_macro" && macro->setting == 1);
    CHECK(UsedMacrosK(g, MacroKind::Float3) == 1u);
}

TEST(script_writes_only_the_addressed_macro_family)
{
    Graph g;
    CHECK(AddNode(g, "grid", "g", 0, 0) != 0);
    for (int k = 0; k < kNumMacros; ++k) g.macros[k] = {"Float " + std::to_string(k), -20.0 - k, 30.0 + k};
    for (int k = 0; k < kNumIntMacros; ++k) g.intMacros[k] = {"Int " + std::to_string(k), 1.0 + k, 12.0 + k};
    std::vector<MacroWrite> writes;
    CHECK(RunScript(g, "value m1 18\nvalue i1 7\nset g spacing.x 80\nset g count.z 9\n"
                       "expose g spacing\nexpose g count\nvalue f3m2 50.5 -60.5 70\nvalue i3m2 2.5 -3.5 4",
                    &writes, nullptr));
    CHECK(writes.size() == 6);
    if (writes.size() != 6) return;
    CHECK(writes[0].kind == MacroKind::Float && writes[0].k == 0 && writes[0].value == 18);
    CHECK(writes[1].kind == MacroKind::Int && writes[1].k == 0 && writes[1].value == 7);
    CHECK(writes[2].kind == MacroKind::Float3 && writes[2].k == 0 && writes[2].value3.x == 80);
    CHECK(writes[3].kind == MacroKind::Int3 && writes[3].k == 0 && writes[3].value3.z == 9);
    CHECK(writes[4].kind == MacroKind::Float3 && writes[4].k == 1);
    CHECK(writes[4].value3.x == 50.5 && writes[4].value3.y == -60.5 && writes[4].value3.z == 70);
    CHECK(writes[5].kind == MacroKind::Int3 && writes[5].k == 1);
    CHECK(writes[5].value3.x == 3 && writes[5].value3.y == -4 && writes[5].value3.z == 4);
    // every Float and Int macro's settings stay as they were (32 + 32)
    bool same = true;
    for (int k = 0; k < kNumMacros; ++k)
        same = same && g.macros[k].name == "Float " + std::to_string(k) && g.macros[k].sliderMin == -20.0 - k &&
               g.macros[k].sliderMax == 30.0 + k;
    for (int k = 0; k < kNumIntMacros; ++k)
        same = same && g.intMacros[k].name == "Int " + std::to_string(k) && g.intMacros[k].sliderMin == 1.0 + k &&
               g.intMacros[k].sliderMax == 12.0 + k;
    CHECK(same);
    CHECK(!RunScript(g, "value f3m1 10", &writes, nullptr) && writes.size() == 6);
}

TEST(script_edits_macro3_without_value_writes)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "g", 0, 0);
    std::vector<MacroWrite> writes;
    CHECK(RunScript(g, "link g spacing f3m8", &writes, nullptr));
    CHECK(RunScript(g, "link g count i3m3", &writes, nullptr));
    CHECK(RunScript(g, "name f3m8 Wide spacing", &writes, nullptr));
    CHECK(RunScript(g, "name i3m3 Copy counts", &writes, nullptr));
    CHECK(RunScript(g, "range f3m8 -12.5 42.5", &writes, nullptr));
    CHECK(RunScript(g, "range i3m3 1 12", &writes, nullptr));
    CHECK(!RunScript(g, "range f3m8 42.5 -12.5", &writes, nullptr));
    CHECK(writes.empty());
    const Node* spacing = g.Find(g.Find(grid)->In("spacing")->link.from);
    const Node* count = g.Find(g.Find(grid)->In("count")->link.from);
    CHECK(spacing && spacing->type == "f3_macro" && spacing->setting == 8);
    CHECK(count && count->type == "i3_macro" && count->setting == 3);
    const MacroSetting& f3 = g.float3Macros[7];
    CHECK(f3.name == "Wide spacing" && f3.sliderMin == -12.5 && f3.sliderMax == 42.5);
    const MacroSetting& i3 = g.int3Macros[2];
    CHECK(i3.name == "Copy counts" && i3.sliderMin == 1 && i3.sliderMax == 12);
}

TEST(expand_collapse)
{
    Graph g;
    std::vector<Diag> errs, notes;
    CHECK(ApplyCode(g, "g = points(3)\ng = set_position(g, vec(index * 2 + 1, m2, 0))\noutput(g)\n", &errs, &notes));
    const auto before = Evaluate(g, Ctx());
    const Node* e = g.FindKey("g_2.position");
    CHECK(e && e->type == "expr");
    if (!e) return;
    CHECK(ExpandExpression(g, e->id));
    int math = 0, exprs = 0, combines = 0;
    for (const Node& n : g.nodes) {
        math += IsMathFamily(n.type);
        exprs += n.type == "expr";
        combines += n.type == "combine_xyz";
    }
    CHECK(math == 2 && combines == 1 && exprs == 0);  // add, mul and Combine XYZ
    const auto mid = Evaluate(g, Ctx());
    CHECK(mid.elements.size() == 3 && mid.elements[2].pos[0] == before.elements[2].pos[0] && mid.elements[2].pos[1] == 100);
    std::vector<uint32_t> sel;
    for (const Node& n : g.nodes)
        if (IsMathFamily(n.type) || n.type == "combine_xyz" || n.type == "index") sel.push_back(n.id);
    CHECK(CollapseToExpression(g, sel));
    exprs = 0, math = 0;
    for (const Node& n : g.nodes) math += IsMathFamily(n.type), exprs += n.type == "expr";
    CHECK(math == 0 && exprs == 1);
    const auto after = Evaluate(g, Ctx());
    CHECK(after.elements.size() == 3 && after.elements[2].pos[0] == before.elements[2].pos[0]);
}

TEST(expand_separate_xyz_outputs)
{
    for (int axis = 0; axis < 3; ++axis) {
        const std::string outputName(1, "xyz"[axis]);
        const std::string code = "g = points(3)\n"
                                 "h = set_position(g, vec(index * 0.1, index * 0.2, index * 0.3))\n"
                                 "k = set_opacity(h, sep_" + outputName + "(position))\noutput(k)\n";
        Graph g;
        CHECK(ApplyCode(g, code, nullptr, nullptr));
        const Node* expr = g.FindKey("k.opacity");
        CHECK(expr && expr->type == "expr");
        if (!expr) continue;
        const auto before = Evaluate(g, Ctx());
        CHECK(ExpandExpression(g, expr->id));
        const Node* target = g.FindKey("k");
        CHECK(target != nullptr);
        if (!target) continue;
        const Link wire = target->In("opacity")->link;
        const Node* separate = g.Find(wire.from);
        CHECK(separate && separate->type == "separate_xyz");
        const NodeDef* def = FindDef("separate_xyz");
        CHECK(def && wire.output == def->Output(outputName));
        const auto after = Evaluate(g, Ctx());
        CHECK(before.warnings.empty() && after.warnings.empty());
        CHECK(before.elements.size() == 3 && after.elements.size() == 3);
        if (before.elements.size() != 3 || after.elements.size() != 3) continue;
        CHECK_NEAR(before.elements.back().opacity, 0.2 * (axis + 1), 1e-9);
        for (int i = 0; i < 3; ++i) {
            CHECK(after.elements[i].id == before.elements[i].id);
            CHECK_NEAR(after.elements[i].opacity, before.elements[i].opacity, 1e-9);
            for (int component = 0; component < 3; ++component)
                CHECK_NEAR(after.elements[i].pos[component], before.elements[i].pos[component], 1e-9);
        }
    }
}

TEST(connect_rejects)
{
    Graph g;
    const uint32_t p = AddNodeAt(g, "points", 0, 0);
    const uint32_t idx = AddNodeAt(g, "index", 0, 0);
    const uint32_t sp = AddNodeAt(g, "set_position", 0, 0);
    const uint32_t sp2 = AddNodeAt(g, "set_position", 0, 0);
    std::string why;
    CHECK(!Connect(g, idx, 0, p, "count", &why) && why.find("cannot vary per element") != std::string::npos);
    CHECK(!Connect(g, idx, 0, sp, "geometry", &why));
    CHECK(!Connect(g, p, 0, sp, "position", &why));
    CHECK(Connect(g, p, 0, sp, "geometry", &why));
    CHECK(Connect(g, sp, 0, sp2, "geometry", &why));
    CHECK(!Connect(g, sp2, 0, sp, "geometry", &why) && why.find("loop") != std::string::npos);
    CHECK(Disconnect(g, sp2, "geometry"));
    CHECK(RemoveNode(g, sp));
    CHECK(!g.Find(sp));
}

TEST(field_through_math_refused_late)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t math = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddNodeAt(g, "index", 0, 0);
    std::string why;
    CHECK(Connect(g, math, 0, grid, "count.x", &why));
    const std::string before = Serialize(g);
    CHECK(!Connect(g, index, 0, math, "a", &why));
    CHECK(why == "g.count.x cannot vary per element (through math1)");
    CHECK(Serialize(g) == before);
}

TEST(field_through_math_chain_refused)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t first = AddNodeAt(g, "math", 0, 0);
    const uint32_t second = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddNodeAt(g, "index", 0, 0);
    std::string why;
    CHECK(Connect(g, second, 0, grid, "count.x", &why));
    CHECK(Connect(g, first, 0, second, "a", &why));
    CHECK(!Connect(g, index, 0, first, "a", &why));
    CHECK(why == "g.count.x cannot vary per element (through math1)");
}

TEST(field_through_combine_refused)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t combine = AddNodeAt(g, "combine_xyz", 0, 0);
    const uint32_t index = AddNodeAt(g, "index", 0, 0);
    std::string why;
    CHECK(Connect(g, combine, 0, grid, "count", &why));
    CHECK(!Connect(g, index, 0, combine, "x", &why));
    CHECK(why == "g.count cannot vary per element (through " + g.Find(combine)->key + ")");
}

TEST(field_into_math_feeding_field_input_ok)
{
    Graph g;
    const uint32_t position = AddNodeAt(g, "set_position", 0, 0);
    const uint32_t math = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddNodeAt(g, "index", 0, 0);
    std::string why;
    CHECK(Connect(g, math, 0, position, "position", &why));
    CHECK(Connect(g, index, 0, math, "a", &why));
    CHECK(IsField(g, math, 0));
}

TEST(expr_formula_adds_field_refused)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    std::string why;
    CHECK(SetFormula(g, expr, "2", &why));
    CHECK(Connect(g, expr, 0, grid, "count.x", &why));
    const std::string before = Serialize(g);
    CHECK(!SetFormula(g, expr, "index + 1", &why));
    CHECK(why.find("g.count.x cannot vary per element") != std::string::npos);
    CHECK(g.Find(expr)->text == "2");
    CHECK(Serialize(g) == before);
}

TEST(expr_formula_adds_field_after_removing_wired_output_ok)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    std::string why;
    CHECK(SetFormula(g, expr, "old = 2", &why));
    CHECK(Connect(g, expr, 0, grid, "count.x", &why));
    CHECK(SetFormula(g, expr, "value = index + 1", &why));
    CHECK(IsField(g, expr, 0));
    CHECK(g.Find(grid)->In("count")->part[0].from == 0);
}

TEST(float_refused_by_rotation)
{
    Graph g;
    const uint32_t from = AddNode(g, "macro", "from", 0, 0);
    const uint32_t to = AddNode(g, "set_rotation", "to", 220, 0);
    CHECK(!TypeFits(Type::Float, Type::Rotation));
    CHECK(!Connect(g, from, 0, to, "rotation", nullptr));
}

TEST(field_through_whole_vector_refused)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t math = AddNodeAt(g, "vmath", 0, 0);
    const uint32_t index = AddNodeAt(g, "index", 0, 0);
    std::string why;
    CHECK(Connect(g, math, 0, grid, "count", &why));
    const std::string before = Serialize(g);
    CHECK(!Connect(g, index, 0, math, "a", &why));
    CHECK(why == "g.count cannot vary per element (through " + g.Find(math)->key + ")");
    CHECK(Serialize(g) == before);
}

TEST(field_through_inactive_math_link_ok)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t first = AddNodeAt(g, "math", 0, 0);
    const uint32_t second = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddNodeAt(g, "index", 0, 0);
    std::string why;
    CHECK(Connect(g, second, 0, grid, "count.x", &why));
    CHECK(Connect(g, first, 0, second, "b", &why));
    CHECK(SetMathOp(g, second, "sin", &why));
    CHECK(!LinkActive(g, *g.Find(second), 1));
    CHECK(Connect(g, index, 0, first, "a", &why));
    CHECK(IsField(g, first, 0));
    CHECK(!IsField(g, second, 0));

    const std::string before = Serialize(g);
    CHECK(!SetMathOp(g, second, "add", &why));
    CHECK(why == "g.count.x cannot vary per element (through math2)");
    CHECK(Serialize(g) == before);
}

TEST(field_connected_to_hidden_math_input_refused_on_activation)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t math = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddNodeAt(g, "index", 0, 0);
    std::string why;
    CHECK(SetMathOp(g, math, "sin", &why));
    CHECK(Connect(g, math, 0, grid, "count.x", &why));
    CHECK(Connect(g, index, 0, math, "b", &why));
    CHECK(g.Find(math)->In("b")->link.from == index);
    CHECK(!LinkActive(g, *g.Find(math), 1));
    CHECK(!IsField(g, math, 0));

    const std::string before = Serialize(g);
    CHECK(!SetMathOp(g, math, "add", &why));
    CHECK(why == "g.count.x cannot vary per element (through math1)");
    CHECK(Serialize(g) == before);
}

TEST(field_through_expression_refused)
{
    Graph g = DefaultPreset().graph;
    const uint32_t grid = g.FindKey("g")->id;
    const uint32_t math = AddNodeAt(g, "math", 0, 0);
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    const uint32_t index = AddNodeAt(g, "index", 0, 0);
    std::string why;
    CHECK(SetFormula(g, expr, "factor + 2", &why));
    CHECK(Connect(g, expr, 0, grid, "count.x", &why));
    CHECK(Connect(g, math, 0, expr, "factor", &why));
    CHECK(!Connect(g, index, 0, math, "a", &why));
    CHECK(why == "g.count.x cannot vary per element (through math1)");
}

TEST(copy_paste_keeps_inner_links)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const uint32_t position = AddNodeAt(g, "set_position", 200, 0);
    std::string why;
    CHECK(Connect(g, grid, 0, position, "geometry", &why));
    const auto ids = PasteNodes(g, CopyNodes(g, {grid, position}), 500, 100, &why);
    CHECK(ids.size() == 2);
    if (ids.size() != 2) return;
    CHECK(ids[0] != grid && ids[1] != position);
    CHECK(g.Find(ids[0])->type == "grid" && g.Find(ids[1])->type == "set_position");
    CHECK(g.Find(ids[1])->In("geometry")->link.from == ids[0]);
    CHECK(g.Find(position)->In("geometry")->link.from == grid);
}

TEST(paste_drops_outside_links)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const uint32_t position = AddNodeAt(g, "set_position", 200, 0);
    std::string why;
    CHECK(Connect(g, grid, 0, position, "geometry", &why));
    const auto ids = PasteNodes(g, CopyNodes(g, {position}), 500, 100, &why);
    CHECK(ids.size() == 1);
    if (ids.size() != 1) return;
    CHECK(!g.Find(ids[0])->In("geometry")->link.from);
    CHECK(g.Find(position)->In("geometry")->link.from == grid);
}

TEST(expr_macro_reuses_orphan_node)
{
    Graph g = DefaultPreset().graph;
    const uint32_t expr = g.FindKey("s.scale")->id;
    const Node macro = *g.FindKey("m3");
    std::string why;

    CHECK(g.Find(expr)->text == "m3 / 100");
    CHECK(SetFormula(g, expr, "5", &why));
    CHECK(!g.Find(expr)->In("m3"));
    CHECK(SetFormula(g, expr, "m3 / 100", &why));

    const auto count = std::count_if(g.nodes.begin(), g.nodes.end(), [](const Node& n) {
        return n.type == "macro" && n.setting == 3;
    });
    CHECK(count == 1);
    const InputSlot* input = g.Find(expr)->In("m3");
    CHECK(input && input->link.from == macro.id);
    const Node* reused = g.Find(macro.id);
    CHECK(reused && reused->x == macro.x && reused->y == macro.y);
}

TEST(expr_macro_keeps_shared_rule)
{
    Graph g = DefaultPreset().graph;
    const uint32_t first = g.FindKey("s.scale")->id;
    const uint32_t firstMacro = g.FindKey("m3")->id;
    // The second Expression's macro is closer to the first Expression.
    const uint32_t second = AddNodeAt(g, "expr", 450, 290);
    std::string why;
    CHECK(SetFormula(g, second, "m3 / 100", &why));
    const InputSlot* secondInput = g.Find(second)->In("m3");
    CHECK(secondInput && secondInput->link.from && secondInput->link.from != firstMacro);
    if (!secondInput) return;
    const uint32_t secondMacro = secondInput->link.from;
    const Node* expression = g.Find(first);
    const Node* nearMacro = g.Find(secondMacro);
    const Node* farMacro = g.Find(firstMacro);
    CHECK(nearMacro && farMacro);
    if (!nearMacro || !farMacro) return;
    CHECK(std::hypot(nearMacro->x - expression->x, nearMacro->y - expression->y) <
          std::hypot(farMacro->x - expression->x, farMacro->y - expression->y));
    const size_t before = g.nodes.size();

    CHECK(SetFormula(g, first, "5", &why));
    CHECK(SetFormula(g, first, "m3 / 100", &why));

    CHECK(g.nodes.size() == before);
    const InputSlot* firstInput = g.Find(first)->In("m3");
    CHECK(firstInput && firstInput->link.from == firstMacro);
    secondInput = g.Find(second)->In("m3");
    CHECK(secondInput && secondInput->link.from == secondMacro);
}

TEST(expr_macro_new_when_none_free)
{
    Graph g;
    const uint32_t macro = PlaceMacroNode(g, false, 2, 0, 0);
    const uint32_t grid = AddNodeAt(g, "grid", 250, 0);
    const uint32_t expr = AddNodeAt(g, "expr", 250, 100);
    std::string why;
    CHECK(Connect(g, macro, 0, grid, "spacing.x", &why));
    const size_t before = g.nodes.size();

    CHECK(SetFormula(g, expr, "m3 / 100", &why));

    CHECK(g.nodes.size() == before + 1);
    const InputSlot* input = g.Find(expr)->In("m3");
    const Node* created = input ? g.Find(input->link.from) : nullptr;
    CHECK(created && created->id != macro && created->type == "macro" && created->setting == 3);
    CHECK(g.Find(grid)->In("spacing")->part[0].from == macro);
}

TEST(expr_macro_picks_nearest_orphan_in_graph_order)
{
    Graph g;
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    PlaceMacroNode(g, true, 2, 0, 50);
    const uint32_t nearest = PlaceMacroNode(g, true, 2, 0, 10);
    PlaceMacroNode(g, true, 2, 0, -10);
    PlaceMacroNode(g, false, 2, 0, 0);
    PlaceMacroNode(g, true, 1, 0, 0);
    const size_t before = g.nodes.size();
    std::string why;

    CHECK(SetFormula(g, expr, "i3 + 1", &why));

    CHECK(g.nodes.size() == before);
    const InputSlot* input = g.Find(expr)->In("i3");
    CHECK(input && input->link.from == nearest);
}

TEST(paste_expression_cuts_macro)
{
    Graph g = DefaultPreset().graph;
    const uint32_t original = g.FindKey("s.scale")->id;
    const uint32_t originalMacro = g.Find(original)->In("m3")->link.from;
    std::string why;

    // Give the input a non-default value before wiring the macro.
    CHECK(SetConst(g, original, "m3", 37.5));
    CHECK(Connect(g, originalMacro, 0, original, "m3", &why));
    const size_t before = g.nodes.size();
    const auto ids = PasteNodes(g, CopyNodes(g, {original}), 500, 100, &why);
    CHECK(ids.size() == 1);
    CHECK(g.nodes.size() == before + 1);
    if (ids.empty()) return;

    const Node& expr = *g.Find(ids[0]);
    CHECK(expr.type == "expr" && expr.text == "m3 / 100");
    const InputSlot* m3 = expr.In("m3");
    CHECK(m3 && !m3->link.from);
    CHECK(m3 && m3->value.type == Type::Float && m3->value.f == 37.5);
    CHECK(g.Find(original)->In("m3")->link.from == originalMacro);
}

TEST(paste_twice_unique_keys)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const auto text = CopyNodes(g, {grid});
    std::string why;
    CHECK(PasteNodes(g, text, 100, 0, &why).size() == 1);
    CHECK(PasteNodes(g, text, 200, 0, &why).size() == 1);
    std::set<std::string> keys;
    for (const Node& n : g.nodes) CHECK(keys.insert(n.key).second);
}

TEST(paste_centres_on_point)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 20, 10);
    const uint32_t position = AddNodeAt(g, "set_position", 220, 130);
    std::string why;
    const auto ids = PasteNodes(g, CopyNodes(g, {grid, position}), 500, 300, &why);
    CHECK(ids.size() == 2);
    if (ids.size() != 2) return;
    const Node& a = *g.Find(ids[0]);
    const Node& b = *g.Find(ids[1]);
    CHECK_NEAR((a.x + b.x) / 2, 500, 1e-9);
    CHECK_NEAR((a.y + b.y) / 2, 300, 1e-9);
    CHECK_NEAR(b.x - a.x, 200, 1e-9);
    CHECK_NEAR(b.y - a.y, 120, 1e-9);
}

TEST(copy_skips_output)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const uint32_t output = AddNodeAt(g, "output", 200, 0);
    std::string why;
    CHECK(Connect(g, grid, 0, output, "geometry", &why));
    CHECK(CopyNodes(g, {output}).empty());
    const auto ids = PasteNodes(g, CopyNodes(g, {grid, output}), 400, 0, &why);
    CHECK(ids.size() == 1);
    if (ids.size() != 1) return;
    CHECK(g.Find(ids[0])->type == "grid");
    CHECK(g.Find(output)->In("geometry")->link.from == grid);
}

TEST(script_code_block)
{
    Graph g = DefaultPreset().graph;
    std::vector<MacroWrite> w;
    std::string err;
    CHECK(RunScript(g, "code\nc = circle(count: 6, radius: 80)\ns = set_scale(c, scale: 0.5)\noutput(s)\nend\n", &w, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    auto r = Evaluate(g, Ctx());
    CHECK(r.elements.size() == 6);
    // the P1 commands still work (v1 names of the inputs; nodes by alias, key or id)
    Graph h;
    CHECK(RunScript(h, "clear\nadd circle 40 60 as c\nadd modify 200 60 as m\nadd output 360 60 as o\nwire c m\nwire m o\n"
                       "set c count 6\nexpose c radius\nset m rotation.z 45\nset m opacity -50\n",
                    &w, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    r = Evaluate(h, Ctx(w));
    CHECK(r.elements.size() == 6);
    if (r.elements.size() == 6) CHECK_NEAR(r.elements[0].opacity, 0.5, 1e-12);
    Graph d = DefaultPreset().graph;
    w.clear();
    CHECK(RunScript(d, "set 1 count.z 2\nset 1 spacing.z 80\nexpose 1 spacing.z\n", &w, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    CHECK(w.size() == 1 && w[0].kind == MacroKind::Float && w[0].k == 0 && w[0].value == 80);
    CHECK(Evaluate(d, Ctx(w)).elements.size() == 50);
}
