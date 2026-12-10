// DupliX 2 (design 03): the evaluator. Geometry nodes make whole trees; a field is evaluated by the node it feeds,
// over that node's entries, column by column.
#include <algorithm>
#include <cmath>

#include "dxg6/eval_internal.h"
#include "dxg6/xform.h"

namespace dx5 {

uint64_t KeyHash(const std::string& fn, int64_t seed) { return HashStr(fn + "#" + std::to_string(seed)); }

Value ReadMacro(const EvalContext& ctx, MacroKind kind, int k)
{
    const bool valid = k >= 0 && k < MacroDefFor(kind).count;
    switch (kind) {
    case MacroKind::Float: return Value::F(valid && ctx.macro ? ctx.macro(k, ctx.time) : 0);
    case MacroKind::Int: return Value::I(valid && ctx.intMacro ? ctx.intMacro(k, ctx.time) : 0);
    case MacroKind::Float3: return Value::V(valid && ctx.macro3 ? ctx.macro3(k, ctx.time) : Vec3{});
    }
    return Value::F(0);
}

Evaluator::Evaluator(const Graph& g, const EvalContext& ctx, dxg::EvalResult& res) : g_(g), ctx_(ctx), res_(res) {}
Evaluator::~Evaluator() = default;

void Evaluator::Warn(const std::string& w)
{
    if (std::find(res_.warnings.begin(), res_.warnings.end(), w) == res_.warnings.end()) res_.warnings.push_back(w);
}

size_t Evaluator::Cap(size_t n)
{
    if (n > ctx_.maxElements) {
        Warn("cut to " + std::to_string(ctx_.maxElements) + " elements");
        return ctx_.maxElements;
    }
    return n;
}

uint64_t Evaluator::NextExec() { return outer_ ? outer_->NextExec() : ++exec_; }

const NodeDef* Evaluator::Def(const std::string& type) const { return DefFor(g_, type); }

void Evaluator::BindGroup(Evaluator* outer, const Node* node)
{
    outer_ = outer;
    outerNode_ = node;
}

GeoPtr Evaluator::Geo(uint32_t node, int)
{
    // the geometry nodes come with Task 7
    const Node* n = g_.Find(node);
    Warn("not evaluated: " + (n ? n->type : std::string("?")));
    return std::make_shared<Geometry>();
}

dxg::EvalResult Evaluate(const Graph& g, const EvalContext& ctx)
{
    dxg::EvalResult res;
    const Node* out = g.OutputNode();
    if (!out) return res;
    res.hasOutput = true;
    Evaluator ev(g, ctx, res);
    const InputSlot* in = out->In("geometry");
    const GeoPtr geo = in && in->link.from ? ev.Geo(in->link.from, in->link.output) : std::make_shared<Geometry>();
    bool cut = false;
    const Geometry G = FlattenLeaves(*geo, ctx.maxElements, &cut);
    if (cut) ev.Warn("cut to " + std::to_string(ctx.maxElements) + " elements");
    const size_t n = G.count;
    auto col = [&](const char* name) -> const Column* {
        auto it = G.attrs.find(name);
        return it != G.attrs.end() && it->second.size() == G.count ? &it->second : nullptr;
    };
    const Column *pos = col("position"), *rot = col("rotation"), *scl = col("scale"), *op = col("opacity"),
                 *vis = col("visible"), *wt = col("weight");
    // In a mixed result #basis carries the effective basis of every row, with unit scale for shear rows.
    if (const Column* basis = col("#basis")) rot = basis;
    const Column* residual = col("#L");
    res.elements.resize(n);
    for (size_t k = 0; k < n; k++) {
        dxg::Element& e = res.elements[k];
        e.id = G.id[k];
        e.index = (uint32_t)k;
        if (pos) e.pos[0] = pos->v[k].x, e.pos[1] = pos->v[k].y, e.pos[2] = pos->v[k].z;
        if (rot)
            for (int i = 0; i < 9; i++) e.basis[i] = rot->r[k].m[i];
        if (scl) e.scale[0] = scl->v[k].x, e.scale[1] = scl->v[k].y, e.scale[2] = scl->v[k].z;
        if (residual) {
            const Rot identity;
            const Rot& l = residual->r[k];
            if (!std::equal(l.m, l.m + 9, identity.m)) {
                const Mat4 m = EntryTransform(G, k);
                for (int i = 0; i < 9; ++i) e.basis[i] = m.m[(i / 3) * 4 + i % 3];
                e.scale[0] = e.scale[1] = e.scale[2] = 1;
            }
        }
        if (op) e.opacity = std::clamp(op->f[k], 0.0, 1.0);
        e.source = LayerOf(G, k);  // the leaf's Layer value (plan E, decision 8)
        if (vis) e.visible = vis->i[k] != 0;
        if (wt) e.weight = wt->f[k];
    }
    return res;
}

}  // namespace dx5
