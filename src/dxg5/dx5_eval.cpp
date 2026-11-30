// DupliX 2 (design v5, 5 and 13): the evaluator. Geometry nodes make whole lists; a field is evaluated by the node
// it feeds, over that node's geometry (design v5 5), column by column.
#include "dxg5/eval_internal.h"
#include "dxg5/tree.h"
#include "dxg5/xform.h"

#include <algorithm>
#include <cmath>

namespace dx5 {

namespace {

// a column holding these values (mixed Int and Float become Float; a Vector among scalars makes all Vectors)
Column FromValues(const std::vector<Value>& vals, Type fallback)
{
    Type t = vals.empty() ? fallback : vals[0].type;
    for (const Value& v : vals) {
        if (v.type == t) continue;
        if (v.type == Type::Vector || t == Type::Vector) t = Type::Vector;
        else if ((v.type == Type::Float || t == Type::Float) && v.type != Type::Rotation && t != Type::Rotation) t = Type::Float;
    }
    if (t == Type::Any || t == Type::Geometry) t = Type::Float;
    Column c = MakeColumn(t, vals.size(), Value::F(0));
    for (size_t k = 0; k < vals.size(); k++) c.Set(k, vals[k]);
    return c;
}

Column One(const Value& v)
{
    Value x = v;
    if (x.type == Type::Any || x.type == Type::Geometry) x = Value::F(0);
    return MakeColumn(x.type, 1, x);
}

size_t Size(const Column& c, size_t ctxCount) { return c.size() == 1 ? 1 : ctxCount; }

// entry k's transform from a decomposed matrix: position, rotation, scale, and the shear's L when it has one
void SetEntryTransform(Geometry& g, size_t k, const Trsl& trsl)
{
    g.attrs.at("position").v[k] = trsl.position;
    g.attrs.at("rotation").r[k] = trsl.rotation;
    g.attrs.at("scale").v[k] = trsl.scale;
    auto basis = g.attrs.find("#basis");
    if (basis != g.attrs.end()) basis->second.r[k] = trsl.rotation;
    auto l = g.attrs.find("#L");
    if (trsl.hasL && l == g.attrs.end())
        l = g.attrs.emplace("#L", MakeColumn(Type::Rotation, g.count, Value::R(Rot{}))).first;
    if (l != g.attrs.end()) l->second.r[k] = trsl.L;
}

}  // namespace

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

uint64_t Evaluator::ElementId(const Node& n, size_t i, const std::string& inner) const
{
    if (n.legacyId) return dxg::MixId(n.legacyId, i);
    // inside a group's definition: the group node's key, then the inner node's (a group from a version 1 graph
    // keeps P1's ids for the points it makes)
    if (outerLegacy_ && inner.empty() && n.key == "pts") return dxg::MixId(outerLegacy_, i);
    const std::string k = inner.empty() ? KeyPath(n) : KeyPath(n) + "/" + inner;
    return dxg::MixId(HashStr(k), i);
}

std::string Evaluator::KeyPath(const Node& n) const
{
    return idPrefix_.empty() ? n.key : idPrefix_ + "/" + n.key;
}

const UserGroup* Evaluator::UserGroupOf(const std::string& type) const
{
    for (const Evaluator* e = outer_; e; e = e->outer_)
        if (!e->outer_)
            if (const UserGroup* u = FindUserGroup(e->g_, type)) return u;
    return FindUserGroup(g_, type);
}

const NodeDef* Evaluator::Def(const std::string& type) const
{
    if (const NodeDef* d = FindDef(type)) return d;
    const UserGroup* u = UserGroupOf(type);
    return u ? &u->def : nullptr;
}

void Evaluator::BindGroup(Evaluator* outer, const Node* node)
{
    outer_ = outer, outerNode_ = node;
    idPrefix_ = outer->KeyPath(*node);
    outerLegacy_ = node->legacyId;
}

GeoPtr Evaluator::InputGeo(const Node& n, const std::string& input)
{
    const InputSlot* s = n.In(input);
    if (!s || !s->link.from) return std::make_shared<Geometry>(MakePoints(0));
    return Geo(s->link.from, s->link.output);
}

GeoPtr Evaluator::OptionalGeo(const Node& n, const std::string& input)
{
    const InputSlot* s = n.In(input);
    if (!s || !s->link.from) return nullptr;
    const Node* source = g_.Find(s->link.from);
    if (outer_ && source && source->type == "param_geo") {
        if (source->text == "elm") usedElm_ = true;
        return outer_->OptionalGeo(*outerNode_, source->text);
    }
    return Geo(s->link.from, s->link.output);
}

GeoPtr Evaluator::InputElm(const Node& n) { return OptionalGeo(n, "elm"); }

Column Evaluator::Input(const Node& n, const std::string& input, const GeoPtr& ctx)
{
    const InputSlot* s = n.In(input);
    if (!s) {
        const NodeDef* d = Def(n.type);
        const int k = d ? d->Input(input) : -1;
        return One(k >= 0 ? d->inputs[k].dflt : Value::F(0));
    }
    if (!s->link.from) return One(s->value);
    return Field(s->link.from, s->link.output, ctx);
}

Value Evaluator::Single(const Node& n, const std::string& input)
{
    static const GeoPtr none = std::make_shared<Geometry>(MakePoints(0));
    const InputSlot* s = n.In(input);
    if (!s || !s->link.from) return Input(n, input, none).Get(0);
    const Column c = Field(s->link.from, s->link.output, none);
    if (c.size() != 1) {
        Warn(n.key + "." + input + " cannot vary per element");
        const NodeDef* d = Def(n.type);
        const int k = d ? d->Input(input) : -1;
        return k >= 0 ? d->inputs[k].dflt : Value::F(0);
    }
    return c.Get(0);
}

GeoPtr Evaluator::Geo(uint32_t node, int output)
{
    const auto key = std::make_pair(node, output);
    auto it = geo_.find(key);
    if (it != geo_.end()) return it->second;
    const Node* n = g_.Find(node);
    GeoPtr r;
    if (!n) {
        r = std::make_shared<Geometry>(MakePoints(0));
    } else if (n->type == "each" && output == 1) {
        // where the chain inside starts: the zone's input only (the zone itself is being evaluated)
        r = InputGeo(*n, "geometry");
    } else if (std::find(stack_.begin(), stack_.end(), node) != stack_.end()) {
        Warn("a loop at " + n->key);
        r = std::make_shared<Geometry>(MakePoints(0));
    } else {
        stack_.push_back(node);
        r = GeoUncached(*n, output);
        stack_.pop_back();
    }
    geo_[key] = r;
    return r;
}

GeoPtr Evaluator::GeoUncached(const Node& n, int output)
{
    const std::string& t = n.type;
    if (t == "points") {
        const int64_t want = std::max<int64_t>(0, AsInt(Single(n, "count")));
        const size_t cnt = Cap((size_t)std::min<int64_t>(want, (int64_t)ctx_.maxElements + 1));
        auto g = std::make_shared<Geometry>(MakePoints(cnt));
        g->level = KeyPath(n);
        for (size_t k = 0; k < cnt; k++) g->id[k] = ElementId(n, k);
        return Place(g, InputElm(n));
    }
    if (t == "repeat") {
        // the turtle placement: entry i is step^(i + offset) (design v5 20.3); a power with no inverse makes no entry
        const int64_t want = std::max<int64_t>(0, AsInt(Single(n, "count")));
        const size_t cnt = Cap((size_t)std::min<int64_t>(want, (int64_t)ctx_.maxElements + 1));
        const Mat4 step = AsXform(Single(n, "step"));
        const int64_t offset = AsInt(Single(n, "offset"));
        std::vector<size_t> made;
        std::vector<Trsl> entries;
        for (size_t i = 0; i < cnt; ++i) {
            Mat4 m;
            if (!Pow(step, (int64_t)i + offset, &m)) {
                Warn(n.key + ": step has no inverse");
                continue;
            }
            made.push_back(i);
            entries.push_back(Decompose(m));
            if (entries.back().singularShear) Warn(n.key + ": shear dropped (singular step)");
        }
        auto g = std::make_shared<Geometry>(MakePoints(made.size()));
        g->level = KeyPath(n);
        for (size_t k = 0; k < made.size(); ++k) {
            g->id[k] = ElementId(n, made[k]);
            SetEntryTransform(*g, k, entries[k]);
        }
        return Place(g, InputElm(n));
    }
    if (t == "place") return Place(InputGeo(n, "template"), InputElm(n));
    if (t == "merge") return Merge({InputGeo(n, "a"), InputGeo(n, "b")});
    if (t == "flatten") {
        const GeoPtr g = InputGeo(n, "geometry");
        const size_t leaves = LeafCount(*g, ctx_.maxElements);
        const size_t count = Cap(leaves);
        if (count < leaves) return std::make_shared<Geometry>(FlattenLeaves(*g, count, nullptr));
        return FlattenSpan(g, "", "");
    }
    if (t.rfind("set_", 0) == 0 || t == "store" || t == "capture" || t == "delete") {
        const GeoPtr base = InputGeo(n, "geometry");
        auto g = std::make_shared<Geometry>(*base);
        const size_t cnt = g->count;
        if (t == "capture") {
            if (output != 0) return g;
            const Column v = Input(n, "value", base);
            Column c = MakeColumn(v.type, cnt, Value::F(0));
            for (size_t k = 0; k < cnt; k++) c.Set(k, v.Get(k));
            g->attrs["#capture:" + n.key] = c;
            return g;
        }
        const Column where = Input(n, "where", base);
        if (t == "delete") {
            std::vector<char> keep(cnt);
            for (size_t k = 0; k < cnt; k++) keep[k] = !where.Get(k).b() && AsFloat(where.Get(k)) == 0;
            g->Filter(keep);
            return g;
        }
        std::string attr = t == "store" ? n.text : t.substr(4);
        const Column v = Input(n, t == "store" ? "value" : attr, base);
        if (t == "set_conv") {
            if (v.type != Type::Xform) {
                if (cnt) Warn(n.key + ": conv wants Xform, got " + TypeName(v.type));
                return g;
            }
            for (size_t k = 0; k < cnt; ++k) {
                if (AsFloat(where.Get(k)) == 0) continue;
                const Trsl trsl = Decompose(AsXform(v.Get(k)));
                SetEntryTransform(*g, k, trsl);
                if (trsl.singularShear) Warn(n.key + ": shear dropped (singular transform)");
            }
            return g;
        }
        if (attr.empty()) {
            Warn(n.key + ": Store needs a name");
            return g;
        }
        auto it = g->attrs.find(attr);
        if (it == g->attrs.end() || (t == "store" && it->second.type != v.type)) {
            Column c = MakeColumn(v.type == Type::Any ? Type::Float : v.type, cnt, Value::F(0));
            if (it != g->attrs.end())
                for (size_t k = 0; k < cnt; k++) c.Set(k, it->second.Get(k));
            g->attrs[attr] = c;
            it = g->attrs.find(attr);
        }
        Column& c = it->second;
        Value probe;
        if (cnt && !Convert(v.Get(0), c.type, &probe)) {
            Warn(n.key + ": " + attr + " wants " + TypeName(c.type) + ", got " + TypeName(v.type));
            return g;
        }
        auto basis = t == "set_rotation" ? g->attrs.find("#basis") : g->attrs.end();
        for (size_t k = 0; k < cnt; k++) {
            if (AsFloat(where.Get(k)) == 0) continue;
            if (basis != g->attrs.end()) {
                const Rot previous = c.Get(k).r;
                Rot& current = basis->second.r[k];
                if (std::equal(previous.m, previous.m + 9, current.m)) basis->second.Set(k, v.Get(k));
            }
            c.Set(k, v.Get(k));
        }
        return g;
    }
    if (t == "each") return output == 1 ? InputGeo(n, "geometry") : InputGeo(n, "body");
    if (t == "param_geo") {
        if (outer_) {
            if (n.text == "elm") usedElm_ = true;
            return outer_->InputGeo(*outerNode_, n.text);
        }
        Warn(n.key + ": a group's input outside a group");
        return std::make_shared<Geometry>(MakePoints(0));
    }
    if (UserGroupOf(t)) {
        if (GeoPtr out = UserGroupGeo(*this, n, output)) return out;
        return std::make_shared<Geometry>(MakePoints(0));
    }
    const NodeDef* d = FindDef(t);
    if (d && d->group) {
        Geometry out;
        const bool native = !ctx_.groupsByDefinition && NativeGroup(*this, n, &out);
        if (native || GroupByDefinition(*this, n, &out)) {
            if (d->Input("elm") >= 0) out.level = KeyPath(n);
            auto g = std::make_shared<Geometry>(std::move(out));
            return native ? Place(g, InputElm(n)) : g;
        }
        Warn(n.key + ": " + t + " has no definition");
        return std::make_shared<Geometry>(MakePoints(0));
    }
    Warn(n.key + ": no geometry from " + t);
    return std::make_shared<Geometry>(MakePoints(0));
}

Column Evaluator::Field(uint32_t node, int output, const GeoPtr& ctx)
{
    const auto key = std::make_tuple(node, output, ctx.get());
    auto it = field_.find(key);
    if (it != field_.end()) return it->second;
    const Node* n = g_.Find(node);
    Column c;
    if (!n) {
        c = One(Value::F(0));
    } else if (std::find(stack_.begin(), stack_.end(), node) != stack_.end()) {
        Warn("a loop at " + n->key);
        c = One(Value::F(0));
    } else {
        stack_.push_back(node);
        c = FieldUncached(*n, output, ctx);
        stack_.pop_back();
    }
    keep_.push_back(ctx);
    field_[key] = c;
    return c;
}

Column Evaluator::FieldUncached(const Node& n, int output, const GeoPtr& ctx)
{
    const std::string& t = n.type;
    const size_t cnt = ctx->count;
    if (t == "conv") {
        Column c = MakeColumn(Type::Xform, cnt, Value::X(Mat4{}));
        for (size_t k = 0; k < cnt; ++k) c.Set(k, Value::X(EntryTransform(*ctx, k)));
        return c;
    }
    if (t == "affine") {
        const Column pos = Input(n, "position", ctx), rot = Input(n, "rotation", ctx),
                     scale = Input(n, "scale", ctx), pivot = Input(n, "pivot", ctx);
        const size_t size = pos.size() == 1 && rot.size() == 1 && scale.size() == 1 && pivot.size() == 1 ? 1 : cnt;
        Column c = MakeColumn(Type::Xform, size, Value::X(Mat4{}));
        for (size_t k = 0; k < size; ++k) {
            Value p = Value::V({}), s = Value::V({1, 1, 1}), pivotValue = Value::V({});
            Convert(pos.Get(k), Type::Vector, &p);
            Convert(scale.Get(k), Type::Vector, &s);
            Convert(pivot.Get(k), Type::Vector, &pivotValue);
            c.Set(k, Value::X(Affine(p.v, rot.Get(k).r, s.v, pivotValue.v)));
        }
        return c;
    }
    if (t == "decompose") {
        const Column conv = Input(n, "conv", ctx);
        const Type type = output == 1 || output == 3 ? Type::Rotation : Type::Vector;
        Column c = MakeColumn(type, Size(conv, cnt), Value{});
        for (size_t k = 0; k < c.size(); ++k) {
            const Trsl trsl = Decompose(AsXform(conv.Get(k)));
            if (trsl.singularShear) Warn(n.key + ": shear dropped (singular transform)");
            switch (output) {
            case 0: c.v[k] = trsl.position; break;
            case 1: c.r[k] = trsl.rotation; break;
            case 2: c.v[k] = trsl.scale; break;
            case 3: c.r[k] = trsl.L; break;
            }
        }
        return c;
    }
    if (FindBuiltin(t)) {
        auto a = ctx->attrs.find(t);
        if (a != ctx->attrs.end()) return a->second;
        return MakeColumn(FindBuiltin(t)->type, cnt, FindBuiltin(t)->dflt);
    }
    if (t == "index" || t == "id") {
        Column c = MakeColumn(Type::Int, cnt, Value::I(0));
        for (size_t k = 0; k < cnt; k++) c.i[k] = t == "index" ? (int64_t)k : (int64_t)ctx->id[k];
        return c;
    }
    if (t == "count") return One(Value::I((int64_t)cnt));
    if (t == "time") return One(Value::F(ctx_.time));
    if (t == "seed") return One(Value::I(ctx_.seed));
    if (t == "macro" || t == "int_macro") {
        const int k = n.setting - 1;
        if (k < 0 || k >= 32) return One(t == "macro" ? Value::F(0) : Value::I(0));
        if (t == "macro") return One(Value::F(ctx_.macro ? ctx_.macro(k, ctx_.time) : 0));
        return One(Value::I(ctx_.intMacro ? ctx_.intMacro(k, ctx_.time) : 0));
    }
    if (t == "attr") {
        auto a = ctx->attrs.find(n.text);
        if (a != ctx->attrs.end() && a->second.size() == cnt) return a->second;
        if (cnt) Warn("no attribute '" + n.text + "'");
        return MakeColumn(Type::Float, cnt, Value::F(0));
    }
    if (t == "random") {
        const uint32_t salt = n.salt ? (uint32_t)n.salt : (uint32_t)HashStr(n.key);
        Column c = MakeColumn(Type::Float, cnt, Value::F(0));
        for (size_t k = 0; k < cnt; k++) c.f[k] = dxg::Rand01(ctx->id[k], ctx_.seed, salt);
        return c;
    }
    if (t == "capture") {
        auto a = ctx->attrs.find("#capture:" + n.key);
        if (a != ctx->attrs.end() && a->second.size() == cnt) return a->second;
        return MakeColumn(Type::Float, cnt, Value::F(0));
    }
    if (t == "expr") return EvalExpressionNode(*this, n, ctx, output);
    if (UserGroupOf(t)) {
        Column c;
        if (UserGroupValue(*this, n, output, ctx, &c)) return c;
        return MakeColumn(Type::Float, cnt, Value::F(0));
    }
    if (t == "param") {
        if (outer_) return outer_->Input(*outerNode_, n.text, ctx);
        Warn(n.key + ": a group's input outside a group");
        return MakeColumn(Type::Float, cnt, Value::F(0));
    }
    if (IsMathFamily(t)) {
        const MathOpDef* m = MathOpOf(n);
        if (!m) {
            Warn(n.key + ": no operation " + n.text);
            return MakeColumn(Type::Float, cnt, Value::F(0));
        }
        const int na = std::min<int>(m->arity, (int)n.inputs.size());
        Column in[3];
        size_t size = 1;
        for (int k = 0; k < na && k < 3; k++) {
            // a wire that does not fit the operator's input is kept but not read (design v5 6.2)
            if (LinkActive(g_, n, k)) in[k] = Input(n, n.inputs[k].name, ctx);
            else in[k] = MakeColumn(n.inputs[k].value.type, 1, n.inputs[k].value);
            if (m->inTypes[k] == Type::Xform &&
                (!n.inputs[k].link.from || !LinkActive(g_, n, k)) &&
                (in[k].type == Type::Float || in[k].type == Type::Int) && AsFloat(in[k].Get(0)) == 0)
                in[k] = One(Value::X(Mat4{}));  // the operator family's empty slot
            if (in[k].size() != 1) size = cnt;
        }
        std::vector<Value> out(size);
        const std::string op = m->impl;
        for (size_t e = 0; e < size; e++) {
            Value a[3];
            for (int k = 0; k < na && k < 3; k++) a[k] = in[k].Get(e);
            std::string err;
            if (!MathOp(op, a, na, &out[e], &err)) {
                Warn(n.key + ": " + err);
                out[e].type = m->out == Type::Any ? Type::Float : m->out;
            }
        }
        return FromValues(out, m->out);
    }
    if (t == "at") {
        const GeoPtr h = InputGeo(n, "geometry");
        const Column idx = Input(n, "index", ctx);
        const Column val = Input(n, "value", h);
        std::vector<Value> out(Size(idx, cnt));
        for (size_t e = 0; e < out.size(); e++) {
            if (!h->count) {
                out[e] = Value::F(0);
                continue;
            }
            const int64_t i = std::clamp<int64_t>(AsInt(idx.Get(e)), 0, (int64_t)h->count - 1);
            out[e] = val.Get((size_t)i);
        }
        return FromValues(out, val.type);
    }
    if (t == "accumulate") {
        const Column v = Input(n, "value", ctx);
        std::vector<Value> out(cnt);
        Value sum;
        for (size_t e = 0; e < cnt; e++) {
            const Value x = v.Get(e);
            if (e == 0) {
                sum = x;
            } else {
                const Value pair[2] = {sum, x};
                Value s;
                std::string err;
                if (MathOp("add", pair, 2, &s, &err)) sum = s;
            }
            out[e] = sum;
        }
        return FromValues(out, v.type);
    }
    if (t == "bounds" || t == "reduce") {
        const GeoPtr h = InputGeo(n, "geometry");
        const Column v = Input(n, "value", h);
        if (t == "bounds") {
            Vec3 lo{0, 0, 0}, hi{0, 0, 0};
            for (size_t e = 0; e < h->count; e++) {
                Value x;
                if (!Convert(v.Get(e), Type::Vector, &x)) continue;
                if (e == 0) lo = hi = x.v;
                lo = {std::min(lo.x, x.v.x), std::min(lo.y, x.v.y), std::min(lo.z, x.v.z)};
                hi = {std::max(hi.x, x.v.x), std::max(hi.y, x.v.y), std::max(hi.z, x.v.z)};
            }
            const Vec3 r = output == 0 ? lo : output == 1 ? hi : (lo + hi) * 0.5;
            return One(Value::V(r));
        }
        if (!h->count) return One(Value::F(0));
        Value acc = v.Get(0);
        for (size_t e = 1; e < h->count; e++) {
            const Value pair[2] = {acc, v.Get(e)};
            const char* op = n.setting == 1 ? "min" : n.setting == 2 ? "max" : "add";
            std::string err;
            Value r;
            if (MathOp(op, pair, 2, &r, &err)) acc = r;
        }
        if (n.setting == 3) {
            const Value pair[2] = {acc, Value::F((double)h->count)};
            Value r;
            std::string err;
            if (MathOp("div", pair, 2, &r, &err)) acc = r;
        }
        return One(acc);
    }
    if (t == "layer_set") {
        const int64_t k = AsInt(Single(n, "k"));
        return One(Value::B(k >= 1 && k <= kNumLayers && (ctx_.layersSet >> (k - 1) & 1)));
    }
    Warn(n.key + ": no value from " + t);
    return MakeColumn(Type::Float, cnt, Value::F(0));
}

dxg::EvalResult Evaluate(const Graph& g, const EvalContext& ctx)
{
    dxg::EvalResult res;
    const Node* out = g.OutputNode();
    if (!out) return res;
    res.hasOutput = true;
    Evaluator ev(g, ctx, res);
    // res.copyScale stays 1: the Output has no Copy Scale (a Set Scale does it: the user, 11/30)
    const GeoPtr geo = ev.InputGeo(*out, "geometry");
    bool cut = false;
    const Geometry G = FlattenLeaves(*geo, ctx.maxElements, &cut);
    if (cut) ev.Warn("cut to " + std::to_string(ctx.maxElements) + " elements");
    const size_t n = G.count;
    auto col = [&](const char* name) -> const Column* {
        auto it = G.attrs.find(name);
        return it != G.attrs.end() && it->second.size() == G.count ? &it->second : nullptr;
    };
    const Column *pos = col("position"), *rot = col("rotation"), *scl = col("scale"), *op = col("opacity"), *src = col("source"),
                 *vis = col("visible"), *wt = col("weight"), *q = col("q"), *s = col("s");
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
        if (src) e.source = (int)src->i[k];
        if (vis) e.visible = vis->i[k] != 0;
        if (wt) e.weight = wt->f[k];
        if (q) e.q = q->f[k];
        if (s) e.s = (int)s->i[k];
    }
    return res;
}

}  // namespace dx5
