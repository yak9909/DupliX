// Plan F3a: the user's groups on the new core (copy for yourself, open, write back, Ctrl+G, ungroup).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/eval.h"
#include "dxg6/lang.h"
#include "dxg6/viewparts.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t TypeId(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return n.id;
    return 0;
}

// the same elements drawn (place, basis, scale, opacity, visible)
bool SameDraw(const dxg::EvalResult& a, const dxg::EvalResult& b, double eps = 1e-9)
{
    if (a.elements.size() != b.elements.size()) {
        std::printf("  %zu elements, then %zu\n", a.elements.size(), b.elements.size());
        return false;
    }
    for (size_t i = 0; i < a.elements.size(); i++) {
        const dxg::Element &x = a.elements[i], &y = b.elements[i];
        bool same = std::abs(x.opacity - y.opacity) <= eps && x.visible == y.visible;
        for (int k = 0; k < 3; k++) same = same && std::abs(x.pos[k] - y.pos[k]) <= eps && std::abs(x.scale[k] - y.scale[k]) <= eps;
        for (int k = 0; k < 9; k++) same = same && std::abs(x.basis[k] - y.basis[k]) <= eps;
        if (!same) {
            std::printf("  element %zu: (%g, %g, %g) then (%g, %g, %g)\n", i, x.pos[0], x.pos[1], x.pos[2], y.pos[0], y.pos[1], y.pos[2]);
            return false;
        }
    }
    return true;
}

bool RoundTrips(const Graph& g)
{
    Graph back;
    std::vector<Diag> errors, notes;
    const std::string code = GraphToCode(g);
    if (!CodeToGraph(code, Graph(), &back, &errors, &notes)) {
        std::printf("  %s\n%s\n", errors.empty() ? "" : errors[0].msg.c_str(), code.c_str());
        return false;
    }
    std::string why;
    if (!SameGraph(g, back, &why)) {
        std::printf("  %s\n%s\n", why.c_str(), code.c_str());
        return false;
    }
    return true;
}

}  // namespace

// ---- Task 1: copy for yourself, open, the body's frames ----

TEST(copy_group_same_draw)
{
    Graph g = DefaultPreset().graph;
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 1 ? 120.0 : k == 2 ? 80.0 : 0.0; };
    ctx.intMacro = [](int k, double) { return k == 0 ? int64_t(3) : int64_t(0); };
    const auto before = Evaluate(g, ctx);
    const uint32_t grid = TypeId(g, "grid");
    std::string name;
    CHECK(CopyGroupForSelf(g, grid, &name));
    CHECK(name == "grid_copy" && g.Find(grid) && g.Find(grid)->type == "grid_copy" && FindUserGroup(g, "grid_copy"));
    CHECK(SameDraw(before, Evaluate(g, ctx)));
    const uint32_t other = AddNodeAt(g, "grid", 0, 0);
    CHECK(CopyGroupForSelf(g, other, &name) && name == "grid_copy_2");
    CHECK(!CopyGroupForSelf(g, other, &name));  // a user's group is no built-in one
    CHECK(RoundTrips(g));

    Graph h = Read("points(5) |> @{ @x = @index * 10 } |> scale(scale: vec(50, 50, 50)) |> rotate(rotation: vec(0, 0, 30));");
    const auto drawn = Evaluate(h, TestCtx());
    CHECK(CopyGroupForSelf(h, TypeId(h, "scale"), &name) && name == "scale_copy");
    CHECK(CopyGroupForSelf(h, TypeId(h, "rotate"), &name) && name == "rotate_copy");
    CHECK(SameDraw(drawn, Evaluate(h, TestCtx())));
    CHECK(RoundTrips(h));
}

TEST(open_group_inside)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n) |> scale(scale: vec(50, 50, 50));\ng(n: 3);");
    const uint32_t call = TypeId(g, "g");
    Graph inside;
    bool readOnly = true;
    CHECK(OpenGroup(g, call, &inside, &readOnly) && !readOnly);
    const UserGroup* u = FindUserGroup(g, "g");
    const uint32_t out = TypeId(inside, "output");
    CHECK(out && inside.Find(out)->In("geometry")->link.from == u->result);
    const uint32_t param = TypeId(inside, "param");
    CHECK(param && inside.Find(param)->text == "n");

    Graph builtin = Read("grid(count_x: 2);");
    Graph gridInside;
    CHECK(OpenGroup(builtin, TypeId(builtin, "grid"), &gridInside, &readOnly) && readOnly);
    CHECK(TypeId(gridInside, "output") != 0);
    CHECK(!OpenGroup(builtin, TypeId(builtin, "output"), &gridInside, &readOnly));
}

TEST(group_body_view_parts_carried)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n) |> scale(scale: vec(50, 50, 50));\ng(n: 3);");
    UserGroup& u = g.groups[0];
    auto body = std::make_shared<Graph>(*u.body);
    const uint32_t scale = TypeId(*body, "scale");
    Link& wire = body->Find(scale)->In("geometry")->link;
    const uint32_t via = NewViewId(*body);
    body->reroutes.push_back({via, 100, 50, wire.from, wire.output, 0});
    wire.via = via;
    Frame f;
    f.id = NewViewId(*body);
    f.nodes = {scale};
    f.reroutes = {via};
    body->frames.push_back(f);
    u.body = body;
    CHECK(ApplyCode(g, GraphToCode(g), nullptr, nullptr));
    const UserGroup* back = FindUserGroup(g, "g");
    CHECK(back && back->body->frames.size() == 1 && back->body->reroutes.size() == 1);
    if (back && back->body->frames.size() == 1) CHECK(back->body->frames[0].id == f.id);
}
