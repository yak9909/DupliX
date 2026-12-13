// DupliX 2 (design 02, 04): the geometry nodes. Each takes what its geometry input gives (its wire, or what its
// container gives: plan E, decision 2) and makes a tree.
#include <algorithm>
#include <cmath>
#include <map>

#include "dxg6/eval_internal.h"
#include "dxg6/xform.h"

#include "graph/eval.h"

namespace dx5 {

namespace {

// entry k's transform from a decomposed matrix: position, rotation, scale, and the shear's L when it has one
void SetEntryTransform(Geometry& g, size_t k, const Trsl& trsl)
{
    g.attrs.at("position").v[k] = trsl.position;
    g.attrs.at("rotation").r[k] = trsl.rotation;
    g.attrs.at("scale").v[k] = trsl.scale;
    auto basis = g.attrs.find("#basis");
    if (basis != g.attrs.end()) basis->second.r[k] = trsl.rotation;
    auto l = g.attrs.find("#L");
    if (trsl.hasL && l == g.attrs.end()) l = g.attrs.emplace("#L", MakeColumn(Type::Rotation, g.count, Value::R(Quat{}))).first;
    if (l != g.attrs.end()) l->second.r[k] = trsl.L;
}

}  // namespace

std::shared_ptr<Geometry> MakeCopies(size_t n, uint64_t key, const GeoIn& in)
{
    auto g = std::make_shared<Geometry>(MakePoints(n));
    for (size_t i = 0; i < n; i++) g->id[i] = dxg::MixId(key, i);
    if (in.layerValue) {
        if (in.layer != -1) g->layer.assign(n, static_cast<int8_t>(in.layer));
    } else if (in.geo) {
        g->child.assign(n, 0);
        g->subs = {in.geo};
    }
    return g;
}

int64_t Evaluator::Seed(int64_t s) const
{
    return mixSeed_ ? static_cast<int64_t>(dxg::MixId(static_cast<uint64_t>(s), callSeed_)) : s;
}

uint64_t Evaluator::UnitKey(const std::string& fn) const
{
    const uint64_t key = KeyHash(fn, Seed(0));
    return scope_.inIterate ? dxg::MixId(key, static_cast<uint64_t>(scope_.iteration + 1)) : key;  // round r: decision 5
}

namespace {

// every leaf of g given Layer value v (the entries inside are copied: design 04 "set_layer")
GeoPtr SetLeaves(const GeoPtr& g, int v, std::map<std::pair<const Geometry*, int>, GeoPtr>& memo)
{
    if (!g) return g;
    auto m = memo.find({g.get(), v});
    if (m != memo.end()) return m->second;
    auto out = std::make_shared<Geometry>(*g);
    out->viewPaths.reset();
    std::map<const Geometry*, int32_t> made;
    for (size_t k = 0; k < out->count; k++) {
        if (const GeoPtr& c = ChildAt(*g, k)) {
            const GeoPtr nc = SetLeaves(c, v, memo);
            auto it = made.find(nc.get());
            if (it == made.end()) {
                it = made.emplace(nc.get(), static_cast<int32_t>(out->subs.size())).first;
                out->subs.push_back(nc);
            }
            out->child[k] = it->second;
        } else {
            if (out->layer.size() < out->count) out->layer.resize(out->count, -1);
            out->layer[k] = static_cast<int8_t>(v);
        }
    }
    memo.emplace(std::make_pair(g.get(), v), out);
    return out;
}

Column& ColumnOf(Geometry& g, const std::string& name, Type type)
{
    auto it = g.attrs.find(name);
    if (it != g.attrs.end()) return it->second;
    Value fill;
    fill.type = type;
    if (const BuiltinAttr* b = FindBuiltin(name)) fill = b->dflt;
    return g.attrs.emplace(name, MakeColumn(type, g.count, fill)).first->second;
}

}  // namespace

GeoPtr Evaluator::SetAttr(const Node& n, const GeoPtr& g, const FieldScope& scope)
{
    // the lines "@name = formula": all read the values from before the block (design 03)
    struct Line {
        std::string name;
        Column value;
    };
    std::vector<Line> lines;
    // the parameters this block reads are evaluated once over g (plan E2 Task 2)
    ParamMemo savedMemo = std::move(paramMemo_);
    paramMemo_ = ParamMemo{g.get(), {}};
    struct Restore {
        ParamMemo& memo;
        ParamMemo& saved;
        ~Restore() { memo = std::move(saved); }
    } restore{paramMemo_, savedMemo};
    for (size_t at = 0; at < n.text.size();) {
        const size_t end = std::min(n.text.find('\n', at), n.text.size());
        const std::string line = n.text.substr(at, end - at);
        at = end + 1;
        const size_t eq = line.find(" = ");
        if (line.size() < 2 || line[0] != '@' || eq == std::string::npos) continue;
        const Expr* e = Parsed(line.substr(eq + 3));
        if (!e) continue;
        lines.push_back({line.substr(1, eq - 1), EvalExpr(*e, n, *g, scope)});
    }
    const Column selCol = Input(n, "selection", *g, scope);
    auto out = std::make_shared<Geometry>(*g);
    out->viewPaths = g->viewPaths;
    const size_t cnt = out->count;
    std::vector<char> sel(cnt);
    if (selCol.size() == 1 && !g_slowPathsOnly) std::fill(sel.begin(), sel.end(), AsFloat(selCol.Get(0)) != 0);  // plan E2: once
    else
        for (size_t k = 0; k < cnt; k++) sel[k] = AsFloat(selCol.Get(k)) != 0;
    uint64_t exec = 0;
    const bool all = std::all_of(sel.begin(), sel.end(), [](char s) { return s != 0; });
    for (Line& l : lines) {
        const std::string& a = l.name;
        auto each = [&](auto write) {
            for (size_t k = 0; k < cnt; k++)
                if (sel[k]) write(k, l.value.Get(k));
        };
        if (a == "x" || a == "y" || a == "z") {
            Column& p = ColumnOf(*out, "position", Type::Vector);
            const int axis = a[0] - 'x';
            const Column& src = l.value;
            if (!g_slowPathsOnly && src.type == Type::Float && (src.size() == 1 || src.size() >= cnt)) {
                // AsFloat of a Float is the number itself (plan E2)
                const size_t step = src.size() == 1 ? 0 : 1;
                for (size_t k = 0; k < cnt; k++)
                    if (sel[k]) (axis == 0 ? p.v[k].x : axis == 1 ? p.v[k].y : p.v[k].z) = src.f[k * step];
            } else {
                each([&](size_t k, const Value& v) {
                    const double x = AsFloat(v);
                    (axis == 0 ? p.v[k].x : axis == 1 ? p.v[k].y : p.v[k].z) = x;
                });
            }
        } else if (a == "conv") {
            each([&](size_t k, const Value& v) { SetEntryTransform(*out, k, Decompose(AsXform(v))); });
        } else if (a == "world.position") {
            Column& p = ColumnOf(*out, "position", Type::Vector);
            auto pw = out->attrs.find(kParentWorld);
            each([&](size_t k, const Value& v) {
                Value w;
                if (!Convert(v, Type::Vector, &w)) return;
                if (pw != out->attrs.end() && pw->second.size() == cnt) {
                    Mat4 inv;
                    if (!Invert(AsXform(pw->second.Get(k)), &inv)) return;
                    p.v[k] = Apply(inv, w.v);
                } else {
                    p.v[k] = w.v;
                }
            });
        } else if (a == "index" || a == "id" || a == "count" || a == "pick" || a == "iteration" || a.rfind("world.", 0) == 0 ||
                   a.rfind("index.", 0) == 0 || a.rfind("parent.", 0) == 0 || a == "L") {
            Warn("@" + a + " cannot be set");
        } else {
            const BuiltinAttr* b = FindBuiltin(a);
            // every entry written with a column of the attribute's type: that column itself (the same values, without
            // a copy of the old column and of the new one; Task 7)
            bool put = false;
            if (!g_slowPathsOnly && all && cnt && l.value.size() == cnt) {
                const Attrs& now = out->attrs;  // read without making the level's own copy
                const auto old = now.find(a);
                const Type type = old != now.end() ? old->second.type : b ? b->type : l.value.type;
                const bool kind = type == Type::Float || type == Type::Int || type == Type::Vector || type == Type::Rotation;
                if (kind && l.value.type == type && (old == now.end() || old->second.size() == cnt)) {
                    out->attrs.Put(a, std::move(l.value));
                    put = true;
                }
            }
            Column& c = ColumnOf(*out, a, b ? b->type : l.value.type);
            // the same type: what Set(Get) gives, without the Values (plan E2); a rotation as it is (Set(Get) goes
            // ToQuat then ToRot: the last bits may differ, Task 7)
            const Column& src = l.value;
            const size_t step = src.size() == 1 ? 0 : 1;
            const bool direct = !g_slowPathsOnly && src.type == c.type && src.size() && (src.size() == 1 || src.size() >= cnt) &&
                                (c.type == Type::Float || c.type == Type::Int || c.type == Type::Vector || c.type == Type::Rotation);
            if (put) {
                // written above
            } else if (direct) {
                for (size_t k = 0; k < cnt; k++) {
                    if (!sel[k]) continue;
                    switch (c.type) {
                    case Type::Float: c.f[k] = src.f[k * step]; break;
                    case Type::Int: c.i[k] = src.i[k * step]; break;
                    case Type::Vector: c.v[k] = src.v[k * step]; break;
                    default: c.r[k] = src.r[k * step]; break;
                    }
                }
            } else {
                each([&](size_t k, const Value& v) { c.Set(k, v); });
            }
            if (a == "rotation")
                if (auto basis = out->attrs.find("#basis"); basis != out->attrs.end())
                    for (size_t k = 0; k < cnt; k++)
                        if (sel[k]) basis->second.r[k] = c.r[k];
            if (IsOrderedAttr(a)) {
                if (!exec) exec = NextExec();
                Column& ord = ColumnOf(*out, "#ord:" + a, Type::Int);
                for (size_t k = 0; k < cnt; k++)
                    if (sel[k]) ord.i[k] = static_cast<int64_t>(exec);
            }
        }
    }
    return out;
}

const Node* PickCandidates(const Graph& g, const Node& pick)
{
    // the candidate merge nearest upstream (design 02 "pick"; plan E, decision 3): along the geometry inputs, out of a
    // container's chain into the container's input
    const Node* cur = &pick;
    for (size_t steps = 0; cur && steps <= 2 * g.nodes.size() + 2; ++steps) {
        const NodeDef* d = DefFor(g, cur->type);
        const int k = d ? d->FirstGeometryInput() : -1;
        const InputSlot* s = k >= 0 ? cur->In(d->inputs[k].name) : nullptr;
        if (s && s->link.from) {
            const Node* up = g.Find(s->link.from);
            if (up && IsCandidateMerge(*up)) return up;
            cur = up;
            continue;
        }
        if (k < 0 || !cur->owner) break;  // a source, or the start of the body
        cur = g.Find(cur->owner);
    }
    return nullptr;
}

GeoPtr Evaluator::Pick(const Node& n, const GeoPtr& g, const FieldScope& scope)
{
    const Node* merge = PickCandidates(g_, n);
    // the entries that hold the merge's result, on each path at its own depth (final review I1)
    LevelView view;
    if (merge) view = ViewHolders(g, Depth(*Geo(merge->id, 0)), ctx_->maxElements);
    if (!merge || !view.flat || view.flat->count == 0) {
        Warn("pick: 候補を受け取る配置がありません");
        return g;
    }
    // the values and the Selection at the frame's time (design 02 "選ぶ時刻")
    EvalContext frame = *ctx_;
    if (!std::isnan(frame.frameTime)) frame.time = frame.frameTime;
    const EvalContext* saved = ctx_;
    ctx_ = &frame;
    const Column value = Input(n, "value", *view.flat, scope);
    const Column selCol = Input(n, "selection", *view.flat, scope);
    ctx_ = saved;
    const size_t cnt = view.flat->count;
    std::vector<int64_t> picks(cnt);
    std::vector<char> sel(cnt);
    for (size_t r = 0; r < cnt; r++) {
        picks[r] = AsInt(value.Get(r));
        sel[r] = AsFloat(selCol.Get(r)) != 0;
    }
    return WritePick(g, view, picks, sel, NextExec());
}

GeoPtr Evaluator::SetLayerNode(const Node& n, const GeoPtr& g, const FieldScope& scope)
{
    const Column value = Input(n, "value", *g, scope);
    const Column selCol = Input(n, "selection", *g, scope);
    auto out = std::make_shared<Geometry>(*g);
    std::map<std::pair<const Geometry*, int>, GeoPtr> memo;
    std::map<const Geometry*, int32_t> made;
    for (size_t k = 0; k < out->count; k++) {
        if (AsFloat(selCol.Get(k)) == 0) continue;
        const int v = static_cast<int>(std::clamp<int64_t>(AsInt(value.Get(k)), -1, kNumLayers - 1));
        if (const GeoPtr& c = ChildAt(*g, k)) {
            const GeoPtr nc = SetLeaves(c, v, memo);
            auto it = made.find(nc.get());
            if (it == made.end()) {
                it = made.emplace(nc.get(), static_cast<int32_t>(out->subs.size())).first;
                out->subs.push_back(nc);
            }
            out->child[k] = it->second;
        } else {
            if (out->layer.size() < out->count) out->layer.resize(out->count, -1);
            out->layer[k] = static_cast<int8_t>(v);
        }
    }
    return out;
}

GeoIn Evaluator::GeoUncached(const Node& n, int output)
{
    (void)output;
    const std::string& t = n.type;
    const FieldScope& scope = scope_;
    if (t == "layer") return GeoIn{nullptr, true, std::clamp(n.setting, -1, kNumLayers - 1)};
    if (t == "layer_range") {
        // count layers from k; with more than one, the empty fields are left out (design 04 "Layers")
        const int64_t k = AsInt(Single(n, "k", scope)), c = std::max<int64_t>(1, AsInt(Single(n, "count", scope)));
        auto g = std::make_shared<Geometry>();
        std::vector<int> layers;
        for (int64_t l = k; l < k + c && l < kNumLayers; l++)
            if (l >= 0 && (c == 1 || (ctx_->layersSet >> l & 1))) layers.push_back(static_cast<int>(l));
        *g = MakePoints(layers.size());
        g->layer.resize(layers.size());
        const uint64_t key = KeyHash("layer_range", Seed(0));
        for (size_t i = 0; i < layers.size(); i++) g->id[i] = dxg::MixId(key, layers[i]), g->layer[i] = static_cast<int8_t>(layers[i]);
        return GeoIn{g};
    }
    if (t == "points" || t == "ident" || t == "repeat") {
        const GeoIn in = InputGeo(n);
        const int64_t want = t == "ident" ? 1 : std::max<int64_t>(0, AsInt(Single(n, "count", scope)));
        const size_t cnt = Cap(static_cast<size_t>(want));
        auto g = MakeCopies(cnt, UnitKey(t), in);
        if (t == "repeat") {
            // entry i is step^(i + offset) (design 02): step is evaluated per copy
            const Column step = Input(n, "step", *g, scope);
            const int64_t offset = AsInt(Single(n, "offset", scope));
            std::vector<char> keep(cnt, 1);
            bool dropped = false;
            for (size_t i = 0; i < cnt; i++) {
                Mat4 m;
                if (!Pow(AsXform(step.Get(i)), (int64_t)i + offset, &m)) {
                    keep[i] = 0, dropped = true;
                    continue;
                }
                SetEntryTransform(*g, i, Decompose(m));
            }
            if (dropped) {
                Warn("repeat: a copy with no inverse of its step was left out");
                g->Filter(keep);
            }
        }
        return GeoIn{g};
    }
    if (t == "place") {
        const GeoPtr tmpl = AsTree(InputGeo(n, "template"));
        const GeoIn x = InputGeo(n);
        if (x.layerValue) {
            std::map<std::pair<const Geometry*, int>, GeoPtr> memo;
            return GeoIn{SetLeaves(tmpl, x.layer, memo)};
        }
        return GeoIn{Place(tmpl, x.geo)};
    }
    if (t == "merge") {
        std::vector<GeoPtr> lanes;
        for (uint32_t r : n.results) lanes.push_back(r ? Geo(r, 0) : AsTree(InputGeo(n)));
        return GeoIn{Merge(lanes)};
    }
    if (t == "flatten") {
        const GeoPtr g = AsTree(InputGeo(n));
        int outer = 1, inner = 0;
        const std::string& l = n.level;
        if (!l.empty() && l != "leaves") {
            const size_t dots = l.find("..");
            outer = std::atoi(l.c_str());
            if (dots != std::string::npos) inner = std::atoi(l.c_str() + dots + 2);
        }
        bool cut = false;
        const GeoPtr out = FlattenRange(g, outer, inner, ctx_->maxElements, &cut);
        if (cut) Warn("cut to " + std::to_string(ctx_->maxElements) + " elements");
        return GeoIn{out};
    }
    if (t == "delete") {
        const GeoPtr g = AsTree(InputGeo(n));
        const Column sel = Input(n, "selection", *g, scope);
        std::vector<char> keep(g->count);
        for (size_t k = 0; k < g->count; k++) keep[k] = AsFloat(sel.Get(k)) == 0;
        auto out = std::make_shared<Geometry>(*g);
        out->Filter(keep);
        return GeoIn{out};
    }
    if (t == "map") return MapNode(n);
    if (t == "iterate") return IterateNode(n);
    if (t == "set_attr") return GeoIn{SetAttr(n, AsTree(InputGeo(n)), scope)};
    if (t == "pick") return GeoIn{Pick(n, AsTree(InputGeo(n)), scope)};
    if (t == "set_layer") return GeoIn{SetLayerNode(n, AsTree(InputGeo(n)), scope)};
    const NodeDef* d = Def(t);
    if (d && d->group) return GroupCall(n);
    Warn("not evaluated: " + t);
    return InputGeo(n);
}

}  // namespace dx5
