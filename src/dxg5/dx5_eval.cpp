// DupliX 2 (design v5, 5 and 13): the evaluator. Geometry nodes make whole lists; a field is evaluated by the node
// it feeds, over that node's geometry (design v5 5), column by column.
#include "dxg5/eval_internal.h"
#include "dxg5/graph.h"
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

// an Index Table's or a Weighted Random's numbers (Node::text: "0 0 1 2", "3 1")
std::vector<double> TableOf(const Node& n)
{
    std::vector<double> r;
    const std::string first = TextPart(n.text, "");  // a Weighted Random's rows and keys follow it
    const char* p = first.c_str();
    while (*p) {
        char* end = nullptr;
        const double v = std::strtod(p, &end);
        if (end == p) {
            ++p;
            continue;
        }
        if (std::isfinite(v)) r.push_back(v);
        p = end;
    }
    return r;
}

// weighted rendezvous hashing (Rack design 4.4): option i scores -ln(u_i) / w_i, u_i from (the copy's id, seed, the
// option's fixed key); the smallest wins. A weight of 0 (or none) is never taken.
std::vector<int64_t> WeightedPick(const std::vector<double>& weights, const Geometry& g, const std::vector<uint64_t>& keys,
                                  int64_t seed)
{
    static const uint64_t salt = HashStr("dx5.weighted_random");
    std::vector<int64_t> r(g.count, 0);
    for (size_t k = 0; k < g.count; k++) {
        const uint64_t base = dxg::MixId(dxg::MixId(g.id[k], (uint64_t)seed), salt);
        double best = INFINITY;
        for (size_t i = 0; i < keys.size(); i++) {
            const double w = i < weights.size() ? weights[i] : 0;
            if (!(w > 0)) continue;
            const double u = ((double)(dxg::MixId(base, keys[i]) >> 11) + 0.5) * (1.0 / 9007199254740992.0);
            const double score = -std::log(u) / w;
            if (score < best) best = score, r[k] = (int64_t)i;
        }
    }
    return r;
}

}  // namespace

// a name read from the element (design v5 20.4.2): its own or an outer entry's attribute (the view put those in ctx),
// parent.<name>, world.position / rotation / scale
Column NamedColumn(Evaluator& ev, const Node& n, const Geometry& ctx, const std::string& name)
{
    const size_t cnt = ctx.count;
    auto a = ctx.attrs.find(name);
    if (a != ctx.attrs.end() && a->second.size() == cnt) return a->second;
    if (name == "world.position") return WorldColumn(ctx, 0);
    if (name == "world.rotation") return WorldColumn(ctx, 1);
    if (name == "world.scale") return WorldColumn(ctx, 2);
    if (cnt && name.rfind("parent.", 0) == 0 && !ctx.attrs.count(kParentWorld))
        ev.Warn(n.key + ": no parent at the outermost level");
    else if (cnt)
        ev.Warn("no attribute '" + name + "'");
    return MakeColumn(Type::Float, cnt, Value::F(0));
}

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
    if (trsl.hasL && l == g.attrs.end())
        l = g.attrs.emplace("#L", MakeColumn(Type::Rotation, g.count, Value::R(Quat{}))).first;
    if (l != g.attrs.end()) l->second.r[k] = trsl.L;
}

}  // namespace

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

uint64_t Evaluator::NextExec()
{
    return outer_ ? outer_->NextExec() : ++exec_;
}

std::string Evaluator::LevelRef(const Node& n) const
{
    // inside a group's definition, a key names the body's own node (its level carries the call's key path)
    auto one = [&](const std::string& ref) { return ref.empty() || ref == "leaves" || idPrefix_.empty() ? ref : idPrefix_ + "/" + ref; };
    const size_t dots = n.level.find("..");
    if (dots == std::string::npos) return one(n.level);
    return one(n.level.substr(0, dots)) + ".." + one(n.level.substr(dots + 2));
}

std::string Evaluator::CallLevelRef() const
{
    return outer_ && outerNode_ && !outerNode_->level.empty() ? outer_->LevelRef(*outerNode_) : std::string();
}

bool Evaluator::ViewFor(const Node& n, const GeoPtr& g, LevelView* view, bool callLevel)
{
    view->flat = g;
    const std::string ref = !n.level.empty() ? LevelRef(n) : callLevel ? CallLevelRef() : std::string();
    if (ref.empty()) return true;
    std::string why;
    if (!ResolveLevel(*g, ref, &why)) {
        Warn(n.key + ": " + why);
        return false;
    }
    *view = ViewLevel(g, ref, ctx_.maxElements);
    if (view->cut) Cap(ctx_.maxElements + 1);  // the cut's warning
    return true;
}

GeoPtr Evaluator::LevelOf(const Node& n, const GeoPtr& g)
{
    LevelView view;
    if (!ViewFor(n, g, &view)) return g;
    keep_.push_back(view.flat);  // fields over it are cached by its address
    return view.flat;
}

Column Evaluator::ToParentSpace(const Node& n, const Geometry& ctx, const std::string& attr, const Column& v,
                                std::vector<char>* skip)
{
    const size_t cnt = ctx.count;
    auto pw = ctx.attrs.find(kParentWorld);
    if (pw == ctx.attrs.end() || pw->second.size() != cnt) return v;  // the outermost level: world is the parent's
    if (attr != "position" && attr != "rotation" && attr != "scale" && attr != "conv") return v;
    skip->assign(cnt, 0);
    Column out = v;
    out.Resize(cnt, v.Get(cnt));
    for (size_t k = 0; k < cnt; ++k) {
        const Mat4 parent = AsXform(pw->second.Get(k));
        Mat4 inv;
        if (!Invert(parent, &inv)) {
            Warn(n.key + ": space: world needs a parent with an inverse");
            (*skip)[k] = 1;
            continue;
        }
        const Value x = v.Get(k);
        if (attr == "position") {
            Value p;
            if (Convert(x, Type::Vector, &p)) out.Set(k, Value::V(Apply(inv, p.v)));
        } else if (attr == "rotation" && v.type == Type::Rotation) {
            out.r[k] = Decompose(Mul(inv, Affine({}, v.RotationMatrix(k), {1, 1, 1}, {}))).rotation;
        } else if (attr == "scale") {
            Value s;
            if (!Convert(x, Type::Vector, &s)) continue;
            const Vec3 ps = Decompose(parent).scale;
            const double d[3] = {ps.x, ps.y, ps.z};
            double r[3] = {s.v.x, s.v.y, s.v.z};
            for (int i = 0; i < 3; ++i)
                if (d[i] != 0) r[i] /= d[i];
            out.Set(k, Value::V({r[0], r[1], r[2]}));
        } else if (x.type == Type::Xform) {
            out.Set(k, Value::X(Mul(inv, AsXform(x))));
        }
    }
    return out;
}

uint64_t Evaluator::ElementId(const Node& n, size_t i, const std::string& inner) const
{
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
        return outer_->OptionalGeo(*outerNode_, source->text);
    }
    return Geo(s->link.from, s->link.output);
}

GeoPtr Evaluator::PlacementInput(const Node& n) { return OptionalGeo(n, "geometry"); }

const Node* Evaluator::SourceNode(const Node& n, const std::string& input, Evaluator** ev)
{
    const InputSlot* s = n.In(input);
    if (!s || !s->link.from) return nullptr;
    const Node* source = g_.Find(s->link.from);
    if (outer_ && source && source->type == "param_geo") {
        return outer_->SourceNode(*outerNode_, source->text, ev);
    }
    *ev = this;
    return source;
}

std::vector<int> Evaluator::LayerSlots(const Node& layer)
{
    const int64_t first = AsInt(Single(layer, "layer")), count = std::clamp<int64_t>(AsInt(Single(layer, "count")), 1, kNumLayers);
    if (first < 1) return {-1};
    std::vector<int> r;
    for (int64_t i = 0; i < count; i++) {
        const int64_t k = first - 1 + i;
        if (k < kNumLayers && (ctx_.layersSet >> k & 1)) r.push_back((int)k);
    }
    return r;
}

GeoPtr Evaluator::PlaceInput(const Node& n, const GeoPtr& g)
{
    Evaluator* ev = nullptr;
    const Node* src = SourceNode(n, "geometry", &ev);
    bool nested = false;
    for (size_t k = 0; g && k < g->count && !nested; k++) nested = ChildAt(*g, k) != nullptr;
    if (src && (src->type == "layer" || src->type == "choose") && g && !nested) {
        // a Layer of several layers alone in geometry is a G of them (a level), as any G
        if (src->type == "choose" || ev->LayerSlots(*src).size() <= 1) return ev->Chosen(*src, g);
    }
    return Place(g, PlacementInput(n));
}

GeoPtr Evaluator::Chosen(const Node& src, const GeoPtr& g)
{
    // the options in input order: a Layer gives one per layer; another G is one (keys: input number * 16 + layer)
    struct Option {
        int slot = -1;
        GeoPtr geo;
        uint64_t key = 0;
        bool empty = false;  // a Layer whose field is not set in AE: it keeps its place (the table's numbers and the
                             // weights stay with their inputs: 12/01 review), shows this layer, and Random never takes it
    };
    std::vector<Option> opts;
    auto layers = [&](Evaluator& ev, const Node& l, uint64_t key) {
        const std::vector<int> slots = ev.LayerSlots(l);
        const int64_t first = AsInt(ev.Single(l, "layer")), count = AsInt(ev.Single(l, "count"));
        if (slots.empty() && first >= 1 && count <= 1) {
            opts.push_back({-1, nullptr, key * 16, true});
            return;
        }
        for (size_t j = 0; j < slots.size(); j++) opts.push_back({slots[j], nullptr, key * 16 + j, false});
    };
    if (src.type == "layer") {
        layers(*this, src, 0);
    } else {
        for (int k = 0; k < 16; k++) {
            const std::string name = "in" + std::to_string(k);
            Evaluator* ev = nullptr;
            const Node* in = SourceNode(src, name, &ev);
            if (!in) continue;
            if (in->type == "layer") layers(*ev, *in, (uint64_t)k);
            else if (GeoPtr x = OptionalGeo(src, name)) opts.push_back({-1, x, (uint64_t)k * 16, false});
        }
    }
    auto out = std::make_shared<Geometry>(*g);
    const size_t cnt = out->count, m = opts.size();
    bool any = false;
    for (const Option& o : opts) any |= !o.empty;
    if (!m || !cnt || !any) return out;  // nothing to choose from: this layer, as an empty geometry
    // the number each entry takes (Rack design 4.3: counted over this arrangement's copies)
    std::vector<int64_t> pick(cnt, 0);
    if (src.type == "choose") {
        const InputSlot* ix = src.In("index");
        const Node* wr = ix && ix->link.from ? g_.Find(ix->link.from) : nullptr;
        if (wr && wr->type == "weighted_random") {
            std::vector<uint64_t> keys;
            std::vector<double> weights = TableOf(*wr);
            weights.resize(opts.size(), 0);
            for (size_t i = 0; i < opts.size(); i++) {
                keys.push_back(opts[i].key);
                if (opts[i].empty) weights[i] = 0;  // an empty field takes no share
            }
            pick = WeightedPick(weights, *out, keys, AsInt(Single(*wr, "seed")));
        } else if (std::isfinite(ctx_.frameTime) && ctx_.frameTime != ctx_.time) {
            // a motion blur sample: the number at the frame's time (an evaluator of this graph at that time)
            EvalContext at = ctx_;
            at.time = ctx_.frameTime;
            Evaluator sub(g_, at, res_);
            if (outer_) sub.BindGroup(outer_, outerNode_);
            const Column c = sub.Input(src, "index", out);
            for (size_t k = 0; k < cnt; k++) pick[k] = AsInt(c.Get(c.size() == 1 ? 0 : k));
        } else {
            const Column c = Input(src, "index", out);
            for (size_t k = 0; k < cnt; k++) pick[k] = AsInt(c.Get(c.size() == 1 ? 0 : k));
        }
    }
    Column& source = out->attrs["source"];
    if (source.size() != cnt) source = MakeColumn(Type::Int, cnt, Value::I(-1));
    out->attrs["#ord:source"] = MakeColumn(Type::Int, cnt, Value::I((int64_t)NextExec()));
    std::map<size_t, int32_t> sub;  // option -> its index in subs
    for (size_t k = 0; k < cnt; k++) {
        const size_t j = (size_t)(((pick[k] % (int64_t)m) + (int64_t)m) % (int64_t)m);  // wrapped, -1 is the last
        const Option& o = opts[j];
        if (!o.geo) {
            source.i[k] = o.slot;
            continue;
        }
        if (out->child.size() != cnt) out->child.assign(cnt, -1);
        auto it = sub.find(j);
        if (it == sub.end()) {
            it = sub.emplace(j, (int32_t)out->subs.size()).first;
            out->subs.push_back(o.geo);
        }
        out->child[k] = it->second;
    }
    return out;
}

Column Evaluator::Input(const Node& n, const std::string& input, const GeoPtr& ctx)
{
    const InputSlot* s = n.In(input);
    if (!s) {
        const NodeDef* d = Def(n.type);
        const int k = d ? d->Input(input) : -1;
        return One(k >= 0 ? d->inputs[k].dflt : Value::F(0));
    }
    if (HasAdapter(*s)) {
        // the components one by one (Rack design 6.6): a wired one from its wire, the others from the value
        const Vec3 base = XYZComponents(s->value);
        const double defaults[] = {base.x, base.y, base.z};
        Column parts[3];
        size_t n0 = 1;
        for (int a = 0; a < 3; a++) {
            parts[a] = s->part[a].from ? Field(s->part[a].from, s->part[a].output, ctx) : One(Value::F(defaults[a]));
            n0 = std::max(n0, parts[a].size());
        }
        const Type type = s->value.type == Type::Rotation ? s->value.type : Type::Vector;
        Column c = MakeColumn(type, n0, s->value);
        for (size_t k = 0; k < n0; k++) {
            double x[3];
            for (int a = 0; a < 3; a++) x[a] = AsFloat(parts[a].Get(parts[a].size() == 1 ? 0 : k));
            c.Set(k, Value::V({x[0], x[1], x[2]}));
        }
        return c;
    }
    if (!s->link.from) return One(s->value);
    const int inputIndex = (int)(s - n.inputs.data());
    Type expected = MathInputType(g_, n, inputIndex);
    if (expected == Type::Any) {
        const NodeDef* d = Def(n.type);
        const int k = d ? d->Input(input) : -1;
        if (k >= 0) expected = d->inputs[k].type;
    }
    if (expected == Type::Rotation && !LinkActive(g_, n, inputIndex)) return One(s->value);
    Column source = Field(s->link.from, s->link.output, ctx);
    if ((!IsXYZ(expected) && expected != Type::Rotation) || expected == source.type || !TypeFits(source.type, expected)) return source;

    Column converted = MakeColumn(expected, source.size(), Value::V({}));
    for (size_t k = 0; k < source.size(); ++k) converted.Set(k, source.Get(k));
    return converted;
}

Value Evaluator::Single(const Node& n, const std::string& input)
{
    static const GeoPtr none = std::make_shared<Geometry>(MakePoints(0));
    const InputSlot* s = n.In(input);
    if (!s || (!s->link.from && !HasAdapter(*s))) return Input(n, input, none).Get(0);
    const Column c = Input(n, input, none);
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
        // where the chain inside starts: the zone's input only (the zone itself is being evaluated), on its level
        const GeoPtr input = InputGeo(*n, "geometry");
        LevelView view;
        r = ViewFor(*n, input, &view) ? view.flat : input;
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
        return PlaceInput(n, g);
    }
    if (t == "choose") {
        // alone (not in an arrangement's geometry): one entry at the origin that takes its pick (a Layer is a group now)
        auto g = std::make_shared<Geometry>(MakePoints(1));
        g->level = KeyPath(n);
        g->id[0] = ElementId(n, 0);
        return Chosen(n, g);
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
        return PlaceInput(n, g);
    }
    if (t == "place") {
        // inputs in their order (design v5 20.3.2): what is put in first, the template after (its settings win)
        const GeoPtr x = PlacementInput(n);
        const GeoPtr tmpl = InputGeo(n, "template");
        return Place(tmpl, x);
    }
    if (t == "merge") {  // a..z in order: input k is salted by k (Rack design 6.5 1)
        std::vector<GeoPtr> ins;
        int last = 1;  // a and b always (an unwired input adds nothing)
        for (int k = 0; k < (int)n.inputs.size(); k++)
            if (n.inputs[k].link.from) last = std::max(last, k);
        for (int k = 0; k <= last && k < (int)n.inputs.size(); k++) ins.push_back(InputGeo(n, n.inputs[k].name));
        return Merge(ins, KeyPath(n));
    }
    if (t == "flatten") {
        const GeoPtr g = InputGeo(n, "geometry");
        // g |> flatten(levels: K1..K2): those levels only (design v5 20.4.4, 20.6)
        const std::string ref = LevelRef(n);
        if (const size_t dots = ref.find(".."); dots != std::string::npos) {
            const std::string outer = LevelName(*g, ref.substr(0, dots)), inner = LevelName(*g, ref.substr(dots + 2));
            if (outer.empty() || inner.empty()) {
                Warn(n.key + ": On: target not found");
                return g;
            }
            bool cut = false;
            const GeoPtr out = FlattenSpan(g, outer, inner, ctx_.maxElements, &cut);
            if (cut) Cap(ctx_.maxElements + 1);
            return out;
        }
        const size_t leaves = LeafCount(*g, ctx_.maxElements);
        const size_t count = Cap(leaves);
        if (count < leaves) return std::make_shared<Geometry>(FlattenLeaves(*g, count, nullptr));
        return FlattenSpan(g, "", "");
    }
    if (t.rfind("set_", 0) == 0 || t == "store" || t == "capture" || t == "delete" || t == "pick") {
        // the level the node works on (design v5 20.4.1): its entries as one level, written back after
        const GeoPtr input = InputGeo(n, "geometry");
        LevelView view;
        if (t == "pick" && !n.from.empty()) {
            const std::string ref = idPrefix_.empty() ? n.from : idPrefix_ + "/" + n.from;
            view = ViewPickFrom(input, ref, ctx_.maxElements);
            if (view.cut) Cap(ctx_.maxElements + 1);
            if (!view.flat->count) {
                if (!view.cut) Warn(n.key + ": no placement takes the candidates (" + n.from + ")");
                return input;
            }
        } else if (!ViewFor(n, input, &view, true)) {
            return input;
        }
        const GeoPtr base = view.flat;
        const size_t cnt = base->count;
        if (t == "pick") {
            // the value and the Selection at the frame's time, once (design v5 20.6.1): a motion blur sample reads them
            // from an evaluator of this graph at that time
            std::vector<int64_t> pick(cnt, 0);
            std::vector<char> sel(cnt, 0);
            auto read = [&](Evaluator& ev) {
                const Column v = ev.Input(n, "value", base), s = ev.Input(n, "selection", base);
                for (size_t k = 0; k < cnt; k++) {
                    pick[k] = AsInt(v.Get(v.size() == 1 ? 0 : k));
                    const Value x = s.Get(s.size() == 1 ? 0 : k);
                    sel[k] = x.b() || AsFloat(x) != 0;
                }
            };
            if (std::isfinite(ctx_.frameTime) && ctx_.frameTime != ctx_.time) {
                EvalContext at = ctx_;
                at.time = ctx_.frameTime;
                Evaluator sub(g_, at, res_);
                if (outer_) sub.BindGroup(outer_, outerNode_);
                read(sub);
            } else {
                read(*this);
            }
            return WritePick(input, view, pick, sel, NextExec());
        }
        auto g = std::make_shared<Geometry>(*base);
        auto done = [&](const std::vector<char>* keep = nullptr) -> GeoPtr {
            // the attribute this node sets goes back even where it equals an outer one's
            const std::string wrote = t == "store" ? n.text : t == "capture" ? "#capture:" + KeyPath(n) : std::string();
            if (!view.whole) return WriteLevel(input, view, *g, keep, wrote);
            if (keep) g->Filter(*keep);
            return g;
        };
        if (t == "capture") {
            if (output != 0) return done();
            const Column v = Input(n, "value", base);
            Column c = MakeColumn(v.type, cnt, Value::F(0));
            for (size_t k = 0; k < cnt; k++) c.Set(k, v.Get(k));
            g->attrs["#capture:" + KeyPath(n)] = c;
            return done();
        }
        const Column selection = Input(n, "selection", base);
        if (t == "delete") {
            std::vector<char> keep(cnt);
            for (size_t k = 0; k < cnt; k++) keep[k] = !selection.Get(k).b() && AsFloat(selection.Get(k)) == 0;
            return done(&keep);
        }
        std::string attr = t == "store" ? n.text : t.substr(4);
        Column v = Input(n, t == "store" ? "value" : attr, base);
        std::vector<char> skip;
        if (n.space == 1 && t != "store") v = ToParentSpace(n, *base, attr, v, &skip);
        auto skipped = [&](size_t k) { return AsFloat(selection.Get(k)) == 0 || (!skip.empty() && skip[k]); };
        if (t == "set_conv") {
            if (v.type != Type::Xform) {
                if (cnt) Warn(n.key + ": conv wants Xform, got " + TypeName(v.type));
                return done();
            }
            for (size_t k = 0; k < cnt; ++k) {
                if (skipped(k)) continue;
                const Trsl trsl = Decompose(AsXform(v.Get(k)));
                SetEntryTransform(*g, k, trsl);
                if (trsl.singularShear) Warn(n.key + ": shear dropped (singular transform)");
            }
            return done();
        }
        if (attr.empty()) {
            Warn(n.key + ": Store needs a name");
            return done();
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
            return done();
        }
        auto basis = t == "set_rotation" ? g->attrs.find("#basis") : g->attrs.end();
        for (size_t k = 0; k < cnt; k++) {
            if (skipped(k)) continue;
            const bool updateBasis = basis != g->attrs.end() && c.type == Type::Rotation &&
                                     std::equal(c.r[k].m, c.r[k].m + 9, basis->second.r[k].m);
            c.Set(k, v.Get(k));
            if (updateBasis) basis->second.r[k] = c.r[k];
        }
        if (IsOrderedAttr(attr)) {
            // set later wins along the path (design v5 20.3.2): the entries it set carry this execution number
            const int64_t ord = (int64_t)NextExec();
            Column& o = g->attrs.emplace("#ord:" + attr, MakeColumn(Type::Int, cnt, Value::I(0))).first->second;
            for (size_t k = 0; k < cnt; k++)
                if (!skipped(k)) o.i[k] = ord;
        }
        return done();
    }
    if (t == "each") {
        const GeoPtr input = InputGeo(n, "geometry");
        LevelView view;
        if (!ViewFor(n, input, &view)) return input;
        const GeoPtr body = InputGeo(n, "body");
        if (view.whole) return body;
        if (body->count != view.flat->count) {
            Warn(n.key + ": On: the body changed the number of entries");
            return input;
        }
        return WriteLevel(input, view, *body);
    }
    if (t == "param_geo") {
        if (outer_) {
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
            const bool placement = d->category == "Generate";
            if (placement) out.level = KeyPath(n);
            auto g = std::make_shared<Geometry>(std::move(out));
            return native && placement ? PlaceInput(n, g) : g;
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
        if (rot.type != Type::Rotation) Warn(n.key + ": rotation wants Rotation, got " + TypeName(rot.type));
        const size_t size = pos.size() == 1 && rot.size() == 1 && scale.size() == 1 && pivot.size() == 1 ? 1 : cnt;
        Column c = MakeColumn(Type::Xform, size, Value::X(Mat4{}));
        for (size_t k = 0; k < size; ++k) {
            Value p = Value::V({}), s = Value::V({1, 1, 1}), pivotValue = Value::V({});
            Convert(pos.Get(k), Type::Vector, &p);
            Convert(scale.Get(k), Type::Vector, &s);
            Convert(pivot.Get(k), Type::Vector, &pivotValue);
            c.Set(k, Value::X(Affine(p.v, rot.RotationMatrix(k), s.v, pivotValue.v)));
        }
        return c;
    }
    if (t == "decompose") {
        const Column conv = Input(n, "conv", ctx);
        const Type type = output == 1 ? Type::Rotation : output == 3 ? Type::Xform : Type::Vector;
        Column c = MakeColumn(type, Size(conv, cnt), Value{});
        for (size_t k = 0; k < c.size(); ++k) {
            const Trsl trsl = Decompose(AsXform(conv.Get(k)));
            if (trsl.singularShear) Warn(n.key + ": shear dropped (singular transform)");
            switch (output) {
            case 0: c.v[k] = trsl.position; break;
            case 1: c.r[k] = trsl.rotation; break;
            case 2: c.v[k] = trsl.scale; break;
            case 3: c.Set(k, Value::X(Affine({}, trsl.L, {1, 1, 1}, {}))); break;
            }
        }
        return c;
    }
    if (t == "combine_xyz") {
        const Column x = Input(n, "x", ctx), y = Input(n, "y", ctx), z = Input(n, "z", ctx);
        const size_t size = x.size() == 1 && y.size() == 1 && z.size() == 1 ? 1 : cnt;
        Column c = MakeColumn(Type::Vector, size, Value::V({}));
        for (size_t k = 0; k < size; ++k) c.v[k] = {AsFloat(x.Get(k)), AsFloat(y.Get(k)), AsFloat(z.Get(k))};
        return c;
    }
    if (t == "separate_xyz") {
        const Column vector = Input(n, "vector", ctx);
        Column c = MakeColumn(Type::Float, Size(vector, cnt), Value::F(0));
        for (size_t k = 0; k < c.size(); ++k) {
            const Value v = vector.Get(k);
            c.Set(k, IsXYZ(v.type) ? XYZComponent(v, output) : Value::F(AsFloat(v)));
        }
        return c;
    }
    if (FindBuiltin(t)) return ReadBuiltin(*ctx, t);
    if (t == "read_pick") return ReadBuiltin(*ctx, "pick");
    if (t == "read_scale") return ReadBuiltin(*ctx, "scale");
    if (t == "id") {
        Column c = MakeColumn(Type::Int, cnt, Value::I(0));
        for (size_t k = 0; k < cnt; k++) c.i[k] = (int64_t)ctx->id[k];
        return c;
    }
    // numbering (design v5 20.4.4): setting 0 the whole level, 1 within the parent, 2 level:, 3 levels:
    if (t == "index" || (t == "count" && n.setting != 0)) {
        const Numbering num = NumberRows(*ctx, static_cast<NumberScope>(std::clamp(n.setting, 0, 3)), LevelRef(n));
        Column c = MakeColumn(Type::Int, cnt, Value::I(0));
        c.i = t == "index" ? num.index : num.count;
        return c;
    }
    if (t == "count") return One(Value::I((int64_t)cnt));
    if (t == "rank") {
        // the order of the values, smallest first (ties: flatten order); setting 1: within the parent
        const Column v = Input(n, "value", ctx);
        const std::vector<size_t> group = n.setting == 1 ? SiblingGroups(*ctx) : std::vector<size_t>(cnt, 0);
        std::vector<size_t> order(cnt);
        for (size_t k = 0; k < cnt; ++k) order[k] = k;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            if (group[a] != group[b]) return group[a] < group[b];
            return AsFloat(v.Get(a)) < AsFloat(v.Get(b));
        });
        Column c = MakeColumn(Type::Int, cnt, Value::I(0));
        std::vector<int64_t> next(cnt + 1, 0);
        for (size_t k : order) c.i[k] = next[group[k]]++;
        return c;
    }
    if (t == "time") return One(Value::F(ctx_.time));
    if (t == "seed") return One(Value::I(ctx_.seed));
    MacroKind kind;
    if (MacroKindOfNode(t, &kind)) return One(ReadMacro(ctx_, kind, n.setting > 0 ? n.setting - 1 : -1));
    if (t == "world_position") return WorldColumn(*ctx, 0);
    if (t == "world_rotation") return WorldColumn(*ctx, 1);
    if (t == "world_scale") return WorldColumn(*ctx, 2);
    if (t == "attr") return NamedColumn(*this, n, *ctx, n.text);
    if (t == "random") {
        const uint32_t salt = n.salt ? (uint32_t)n.salt : (uint32_t)HashStr(n.key);
        Column c = MakeColumn(Type::Float, cnt, Value::F(0));
        for (size_t k = 0; k < cnt; k++) c.f[k] = dxg::Rand01(ctx->id[k], ctx_.seed, salt);
        return c;
    }
    if (t == "capture") {
        auto a = ctx->attrs.find("#capture:" + KeyPath(n));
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
        const GeoPtr h = LevelOf(n, InputGeo(n, "geometry"));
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
        // the running sum in index order; setting 1: restarted in each parent (design v5 20.4.4)
        const Column v = Input(n, "value", ctx);
        const std::vector<size_t> group = n.setting == 1 ? SiblingGroups(*ctx) : std::vector<size_t>(cnt, 0);
        std::vector<Value> out(cnt);
        std::map<size_t, Value> sums;
        for (size_t e = 0; e < cnt; e++) {
            const Value x = v.Get(e);
            auto it = sums.find(group[e]);
            if (it == sums.end()) {
                it = sums.emplace(group[e], x).first;
            } else {
                const Value pair[2] = {it->second, x};
                Value s;
                std::string err;
                if (MathOp("add", pair, 2, &s, &err)) it->second = s;
            }
            out[e] = it->second;
        }
        return FromValues(out, v.type);
    }
    if (t == "bounds" || t == "reduce") {
        const GeoPtr h = LevelOf(n, InputGeo(n, "geometry"));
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
    if (t == "index_table") {
        // table[(index + offset) mod its length]; index unwired: the copy's number (Rack design 4.2)
        const std::vector<double> table = TableOf(n);
        const InputSlot* is = n.In("index");
        const bool own = !is || (!is->link.from && !HasAdapter(*is));
        const Column idx = own ? Column{} : Input(n, "index", ctx);
        const int64_t offset = AsInt(Single(n, "offset")), m = (int64_t)table.size();
        const size_t size = own ? cnt : Size(idx, cnt);
        Column c = MakeColumn(Type::Int, size, Value::I(0));
        for (size_t k = 0; k < size && m; k++) {
            const int64_t i = (own ? (int64_t)k : AsInt(idx.Get(k))) + offset;
            c.i[k] = (int64_t)std::llround(table[(size_t)(((i % m) + m) % m)]);
        }
        return c;
    }
    if (t == "weighted_random") {
        // alone (not straight into a Choose). Each row has a key (D24: stored with it; by default its place * 16). With
        // rows (the layers each row reads), the candidates are made as the layer group makes them: a row of several
        // layers leaves the empty ones out (key + its place among the rest), a row of one keeps its place with weight 0
        std::vector<double> w = TableOf(n);
        std::vector<double> rowKeys;
        {
            Node k;
            k.text = TextPart(n.text, "keys");
            rowKeys = TableOf(k);
        }
        auto keyOf = [&](size_t row) { return row < rowKeys.size() ? (uint64_t)(int64_t)rowKeys[row] : (uint64_t)row * 16; };
        std::vector<uint64_t> keys;
        std::vector<char> empty;
        const std::string rows = TextPart(n.text, "rows");
        if (rows.empty()) {
            for (size_t i = 0; i < w.size(); i++) keys.push_back(keyOf(i)), empty.push_back(0);
        } else {
            size_t row = 0;
            for (size_t at = 0; at < rows.size(); row++) {
                const size_t sp = std::min(rows.find(' ', at), rows.size());
                const std::string tok = rows.substr(at, sp - at);
                at = rows.find_first_not_of(' ', sp);
                if (at == std::string::npos) at = rows.size();
                if (tok.empty()) {
                    row--;
                    continue;
                }
                const size_t dash = tok.find('-', 1);
                const int64_t a = std::atoll(tok.c_str()), b = dash == std::string::npos ? a : std::atoll(tok.c_str() + dash + 1);
                auto set = [&](int64_t k) { return k >= 1 && k <= kNumLayers && (ctx_.layersSet >> (k - 1) & 1); };
                if (a < 1 || b <= a) {
                    keys.push_back(keyOf(row)), empty.push_back(a >= 1 && !set(a));  // one layer (or not a layer)
                    continue;
                }
                uint64_t j = 0;
                for (int64_t k = a; k <= b; k++)
                    if (set(k)) keys.push_back(keyOf(row) + j++), empty.push_back(0);
            }
        }
        w.resize(keys.size(), 0);
        for (size_t i = 0; i < keys.size(); i++)
            if (empty[i]) w[i] = 0;  // an empty field takes no share
        Column c = MakeColumn(Type::Int, cnt, Value::I(0));
        c.i = WeightedPick(w, *ctx, keys, AsInt(Single(n, "seed")));  // all 0: number 0
        return c;
    }
    if (t == "layer_set") {
        // k may be a field (the layer group's rows: layer + index)
        const Column kc = Input(n, "k", ctx);
        Column c = MakeColumn(Type::Bool, kc.size(), Value::B(false));
        for (size_t i = 0; i < kc.size(); i++) {
            const int64_t k = AsInt(kc.Get(i));
            c.i[i] = k >= 1 && k <= kNumLayers && (ctx_.layersSet >> (k - 1) & 1);
        }
        return c;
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
        if (src) e.source = src->i[k] == kSourceUnset ? -1 : (int)src->i[k];
        if (vis) e.visible = vis->i[k] != 0;
        if (wt) e.weight = wt->f[k];
    }
    return res;
}

}  // namespace dx5
