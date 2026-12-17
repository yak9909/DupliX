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

Evaluator::Evaluator(const Graph& g, const EvalContext& ctx, dxg::EvalResult& res) : g_(g), ctx_(&ctx), res_(res) {}
Evaluator::~Evaluator() = default;

void Evaluator::Warn(const std::string& w)
{
    if (std::find(res_.warnings.begin(), res_.warnings.end(), w) == res_.warnings.end()) res_.warnings.push_back(w);
}

size_t Evaluator::Cap(size_t n)
{
    // one stage keeps up to 10 times the cap (for memory); the drawn cut is the output's, in flatten order (design 02
    // "上限"), so a Delete after a stage still sees its copies (final review minor 2)
    const size_t stage = ctx_->maxElements > SIZE_MAX / 10 ? SIZE_MAX : ctx_->maxElements * 10;
    if (n > stage) {
        Warn("cut to " + std::to_string(ctx_->maxElements) + " elements");
        return stage;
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

GeoPtr AsTree(const GeoIn& in)
{
    if (!in.layerValue) return in.geo ? in.geo : std::make_shared<Geometry>();
    auto leaf = std::make_shared<Geometry>(MakePoints(1));
    if (in.layer != -1) leaf->layer = {static_cast<int8_t>(in.layer)};
    return leaf;
}

namespace {
const void* Identity(const GeoIn& in) { return in.layerValue ? nullptr : in.geo.get(); }
}  // namespace

GeoIn Evaluator::Received(const Node& n)
{
    size_t steps = 0;
    for (const Node* x = &n; x->owner;) {
        if (++steps > g_.nodes.size()) break;  // an owner cycle (Parse refuses one; a graph built in code may not)
        auto r = receivedFor_.find(x->owner);
        if (r != receivedFor_.end()) return r->second;
        const Node* c = g_.Find(x->owner);
        if (!c) break;
        if (c->type == "merge") {
            // a merge that map or iterate is applying now: its lanes receive what the merge is given (final review C2)
            if (auto o = inputFor_.find(c->id); o != inputFor_.end()) return o->second;
            const InputSlot* s = c->In("geometry");
            if (s && s->link.from) return GeoOf(s->link.from, s->link.output);
        }
        x = c;
    }
    return base_;
}

GeoIn Evaluator::InputGeo(const Node& n, const std::string& input)
{
    if (input == "geometry")
        if (auto o = inputFor_.find(n.id); o != inputFor_.end()) return o->second;
    const InputSlot* s = n.In(input);
    if (s && s->link.from) return GeoOf(s->link.from, s->link.output);
    return Received(n);
}

GeoIn Evaluator::GeoOf(uint32_t node, int output)
{
    const Node* n = g_.Find(node);
    if (!n) return GeoIn{std::make_shared<Geometry>()};
    const GeoIn rec = Received(*n);
    const auto key = std::make_tuple(node, output, Identity(rec), rec.layerValue ? rec.layer : -2);
    // a node inside a container, while map or iterate applies a unit: its result is that copy's or that round's only
    const bool scoped = n->owner && scoped_;
    auto& cache = scoped ? scoped_->geo : geo_;
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    GeoIn out;
    if (std::find(stack_.begin(), stack_.end(), node) != stack_.end()) {
        Warn("a loop at " + n->type);
        out.geo = std::make_shared<Geometry>();
    } else {
        stack_.push_back(node);
        out = GeoUncached(*n, output);
        stack_.pop_back();
        if (probe_ && ProbeOn(*n, output)) ProbeTake(*n, InputGeo(*n), out, false);
    }
    if (rec.geo) (scoped ? scoped_->keep : keep_).push_back(rec.geo);
    cache[key] = out;
    return out;
}

GeoPtr Evaluator::Geo(uint32_t node, int output) { return AsTree(GeoOf(node, output)); }

dxg::EvalResult Evaluate(const Graph& g, const EvalContext& ctx) { return EvaluateProbed(g, ctx, nullptr); }

dxg::EvalResult EvaluateProbed(const Graph& g, const EvalContext& ctx, Evaluator::Probe* probe)
{
    dxg::EvalResult res;
    const Node* out = g.OutputNode();
    if (!out) return res;
    res.hasOutput = true;
    Evaluator ev(g, ctx, res);
    ev.SetProbe(probe);
    const GeoPtr geo = AsTree(ev.InputGeo(*out));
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
