// DupliX 2 (design 03, 05): fields: an input's wire, formula or constant over a geometry's entries, and the value
// nodes. A column of 1 is a single value; a column of ctx.count is a value per entry.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"
#include "dxg6/xform.h"

namespace dx5 {

bool g_slowPathsOnly = false;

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
    if (t == Type::Any || t == Type::Geometry || t == Type::Layer) t = Type::Float;
    Column c = MakeColumn(t, vals.size(), Value::F(0));
    for (size_t k = 0; k < vals.size(); k++) c.Set(k, vals[k]);
    return c;
}

Column One(const Value& v)
{
    Value x = v;
    if (x.type == Type::Any || x.type == Type::Geometry || x.type == Type::Layer) x = Value::F(0);
    return MakeColumn(x.type, 1, x);
}

Column Zeros(size_t n) { return MakeColumn(Type::Float, n, Value::F(0)); }

size_t Size(const Column& c, size_t ctxCount) { return c.size() == 1 ? 1 : ctxCount; }

std::string OpName(const std::string& s, bool unary)
{
    if (unary) return s == "-" ? "neg" : "not";
    static const struct {
        const char* sym;
        const char* op;
    } m[] = {{"+", "add"}, {"-", "sub"}, {"*", "mul"}, {"/", "div"}, {"%", "mod"}, {"**", "pow"}, {"==", "eq"}, {"!=", "ne"},
             {"<", "lt"},  {"<=", "le"}, {">", "gt"},  {">=", "ge"}, {"&&", "and"}, {"||", "or"}};
    for (const auto& x : m)
        if (s == x.sym) return x.op;
    return "";
}

// an operation element by element (a column of 1 is spread)
// ---- plan E2 Task 4: the common operations column by column, with MathOp's arithmetic (dx6_math.cpp) exactly ----
bool IsScalarType(Type t) { return t == Type::Float || t == Type::Int || t == Type::Bool; }
bool IsIntType(Type t) { return t == Type::Int || t == Type::Bool; }
// element e of a scalar column as MathOp reads it (AsFloat)
inline double F(const Column& c, size_t e)
{
    const size_t k = c.size() == 1 ? 0 : e;
    return c.type == Type::Float ? c.f[k] : (double)c.i[k];
}
inline Vec3 V(const Column& c, size_t e)  // AsVec: a scalar spread to all three
{
    const size_t k = c.size() == 1 ? 0 : e;
    if (c.type == Type::Vector) return c.v[k];
    const double x = c.type == Type::Float ? c.f[k] : (double)c.i[k];
    return {x, x, x};
}

template <class Fn>
bool FastArith(const Column& a, const Column& b, size_t size, bool intKeeps, Fn f, Column* out)
{
    if (a.type == Type::Vector || b.type == Type::Vector) {
        if (!(IsScalarType(a.type) || a.type == Type::Vector) || !(IsScalarType(b.type) || b.type == Type::Vector)) return false;
        *out = MakeColumn(Type::Vector, size, Value::V({}));
        for (size_t e = 0; e < size; e++) {
            const Vec3 x = V(a, e), y = V(b, e);
            out->v[e] = {f(x.x, y.x), f(x.y, y.y), f(x.z, y.z)};
        }
        return true;
    }
    if (!IsScalarType(a.type) || !IsScalarType(b.type)) return false;
    if (intKeeps && IsIntType(a.type) && IsIntType(b.type)) {
        // Int stays Int when every result is finite (otherwise the generic way mixes Int and Float as MathOp does)
        Column c = MakeColumn(Type::Int, size, Value::I(0));
        for (size_t e = 0; e < size; e++) {
            const double r = f(F(a, e), F(b, e));
            if (!std::isfinite(r)) return false;
            c.i[e] = (int64_t)std::llround(r);
        }
        *out = std::move(c);
        return true;
    }
    *out = MakeColumn(Type::Float, size, Value::F(0));
    for (size_t e = 0; e < size; e++) out->f[e] = f(F(a, e), F(b, e));
    return true;
}

template <class Fn>
bool FastFloatUnary(const Column& a, size_t size, Fn f, Column* out)
{
    if (a.type == Type::Vector) {
        *out = MakeColumn(Type::Vector, size, Value::V({}));
        for (size_t e = 0; e < size; e++) {
            const Vec3 x = V(a, e);
            out->v[e] = {f(x.x), f(x.y), f(x.z)};
        }
        return true;
    }
    if (!IsScalarType(a.type)) return false;
    *out = MakeColumn(Type::Float, size, Value::F(0));
    for (size_t e = 0; e < size; e++) out->f[e] = f(F(a, e));
    return true;
}

bool FastApply(const std::string& op, std::vector<Column>& args, size_t size, Column* out)
{
    const size_t n = args.size();
    if (!size) return false;
    for (const Column& c : args)
        if (c.size() != 1 && c.size() < size) return false;  // Get would clamp: the generic way
    if (n == 2) {
        const Column &a = args[0], &b = args[1];
        if (op == "add") return FastArith(a, b, size, true, [](double p, double q) { return p + q; }, out);
        if (op == "sub") return FastArith(a, b, size, true, [](double p, double q) { return p - q; }, out);
        if (op == "mul") {
            if (a.type == Type::Rotation && (b.type == Type::Rotation || b.type == Type::Vector)) {
                // with the matrices (plan E2 Task 7): MathOp goes through quaternions (ToQuat of each matrix, ToRot of
                // the product), so the last bits may differ from the slow way (the user allows it, 12/11)
                // into b's own storage when it is one value per entry (no new column)
                const size_t ka = a.size() == 1 ? 0 : 1, kb = b.size() == 1 ? 0 : 1;
                const bool inPlace = kb && b.size() == size;
                Column& o = inPlace ? args[1] : *out;
                if (!inPlace) o = MakeColumn(b.type, size, b.type == Type::Vector ? Value::V({}) : Value::R(Quat{}));
                for (size_t e = 0; e < size; e++) {
                    if (b.type == Type::Rotation) o.r[e] = a.r[e * ka] * b.r[e * kb];
                    else o.v[e] = a.r[e * ka] * b.v[e * kb];
                }
                if (inPlace) *out = std::move(args[1]);
                return true;
            }
            if (a.type == Type::Rotation || b.type == Type::Rotation) return false;
            return FastArith(a, b, size, true, [](double p, double q) { return p * q; }, out);
        }
        if (op == "div") return FastArith(a, b, size, false, [](double p, double q) { return q == 0 ? 0.0 : p / q; }, out);
        if (op == "min") return FastArith(a, b, size, true, [](double p, double q) { return std::min(p, q); }, out);
        if (op == "max") return FastArith(a, b, size, true, [](double p, double q) { return std::max(p, q); }, out);
        if (op == "mod" && !(IsIntType(a.type) && IsIntType(b.type)))
            return FastArith(a, b, size, false, [](double p, double q) { return q == 0 ? 0 : p - std::floor(p / q) * q; }, out);
        if (op == "mod") {
            *out = MakeColumn(Type::Int, size, Value::I(0));
            for (size_t e = 0; e < size; e++) {
                const int64_t p = a.i[a.size() == 1 ? 0 : e], q = b.i[b.size() == 1 ? 0 : e];
                if (q == 0) {
                    out->i[e] = 0;
                    continue;
                }
                int64_t d = p / q;
                if ((p % q != 0) && ((p < 0) != (q < 0))) d--;
                out->i[e] = p - d * q;
            }
            return true;
        }
        if (op == "lt" || op == "le" || op == "gt" || op == "ge") {
            if (!IsScalarType(a.type) || !IsScalarType(b.type)) return false;
            const int which = op == "lt" ? 0 : op == "le" ? 1 : op == "gt" ? 2 : 3;
            *out = MakeColumn(Type::Bool, size, Value::B(false));
            for (size_t e = 0; e < size; e++) {
                const double p = F(a, e), q = F(b, e);
                out->i[e] = which == 0 ? p < q : which == 1 ? p <= q : which == 2 ? p > q : p >= q;
            }
            return true;
        }
        return false;
    }
    if (n == 1) {
        const Column& a = args[0];
        if (op == "sin") return FastFloatUnary(a, size, [](double p) { return std::sin(p); }, out);
        if (op == "cos") return FastFloatUnary(a, size, [](double p) { return std::cos(p); }, out);
        if (op == "neg" && (a.type == Type::Float || a.type == Type::Vector))
            return FastFloatUnary(a, size, [](double p) { return -p; }, out);
        if ((op == "sep_x" || op == "sep_y" || op == "sep_z") && a.type == Type::Vector) {
            const int axis = op.back() - 'x';
            *out = MakeColumn(Type::Float, size, Value::F(0));
            for (size_t e = 0; e < size; e++) {
                const Vec3 x = V(a, e);
                out->f[e] = axis == 0 ? x.x : axis == 1 ? x.y : x.z;
            }
            return true;
        }
        return false;
    }
    if (n == 3 && (op == "vec" || op == "rot")) {
        for (const Column& c : args)
            if (!IsScalarType(c.type)) return false;
        if (op == "vec") {
            *out = MakeColumn(Type::Vector, size, Value::V({}));
            for (size_t e = 0; e < size; e++) out->v[e] = {F(args[0], e), F(args[1], e), F(args[2], e)};
        } else {
            // QuatXYZ's steps, an axis of one value turned once (the same bits)
            *out = MakeColumn(Type::Rotation, size, Value::R(Quat{}));
            Quat one[3];
            for (int a = 0; a < 3; a++)
                if (args[a].size() == 1) one[a] = QuatAxis(a, F(args[a], 0));
            auto axis = [&](int a, size_t e) { return args[a].size() == 1 ? one[a] : QuatAxis(a, F(args[a], e)); };
            const bool xyOne = args[0].size() == 1 && args[1].size() == 1;
            const Quat xy = one[0] * one[1];
            for (size_t e = 0; e < size; e++) out->r[e] = ToRot((xyOne ? xy : axis(0, e) * axis(1, e)) * axis(2, e));
        }
        return true;
    }
    return false;
}

Column Apply(Evaluator& ev, const std::string& op, std::vector<Column> args, size_t cnt)
{
    size_t size = 1;
    for (const Column& a : args)
        if (a.size() != 1) size = cnt;
    Column fast;
    if (!g_slowPathsOnly && FastApply(op, args, size, &fast)) return fast;
    std::vector<Value> out(size);
    Value a[4];
    const int n = static_cast<int>(std::min<size_t>(args.size(), 4));
    std::string err;
    for (size_t e = 0; e < size; e++) {
        for (int k = 0; k < n; k++) a[k] = args[k].Get(args[k].size() == 1 ? 0 : e);
        if (!MathOp(op, a, n, &out[e], &err)) {
            ev.Warn(err);
            out[e] = Value::F(0);
        }
    }
    return FromValues(out, Type::Float);
}

// the first entry of g alone (its attributes and id): what a branch's type is found over (plan E2 Task 3)
Geometry FirstRow(const Geometry& g)
{
    Geometry row;
    row.count = 1;
    for (const auto& [name, col] : g.attrs)
        if (col.size() == g.count || col.size() == 1) row.attrs.emplace(name, MakeColumn(col.type, 1, col.Get(0)));
    row.id = {g.id.empty() ? 0 : g.id[0]};
    return row;
}

// an Index Table's or a Weighted Random's numbers (Node::text: "0 0 1 2", "3 1")
std::vector<double> TableOf(const std::string& first)
{
    std::vector<double> r;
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

// weighted rendezvous hashing (design 04 "Weighted Random", from the current core): option i scores -ln(u_i) / w_i,
// u_i from (the copy's id, seed, the option's fixed key); the smallest wins. A weight of 0 (or none) is never taken.
std::vector<int64_t> WeightedPick(const std::vector<double>& weights, const Geometry& g, const std::vector<uint64_t>& keys,
                                  int64_t seed)
{
    static const uint64_t salt = HashStr("dx5.weighted_random");
    std::vector<int64_t> r(g.count, 0);
    for (size_t k = 0; k < g.count; k++) {
        const uint64_t base = dxg::MixId(dxg::MixId(k < g.id.size() ? g.id[k] : 0, (uint64_t)seed), salt);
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

// Index Table (design 04): table[(index + offset) mod its length]; idx null: the copy's number. The node and the
// formula `index_table("0 1", index: …, offset: …)` share it (final review I4).
Column IndexTableColumn(const std::string& tableText, const Column* idx, size_t cnt, int64_t offset)
{
    const std::vector<double> table = TableOf(tableText);
    const int64_t m = (int64_t)table.size();
    const size_t size = idx ? Size(*idx, cnt) : cnt;
    Column c = MakeColumn(Type::Int, size, Value::I(0));
    for (size_t k = 0; k < size && m; k++) {
        const int64_t i = (idx ? AsInt(idx->Get(k)) : (int64_t)k) + offset;
        c.i[k] = (int64_t)std::llround(table[(size_t)(((i % m) + m) % m)]);
    }
    return c;
}

// Weighted Random (design 04). Each row has a key (stored with it; by default its place * 16). With rows (the layers
// each row reads), a row of several layers leaves the empty ones out (key + its place among the rest), a row of one
// keeps its place with weight 0 when its layer is empty. A left-out layer takes its weight with it. The node and the
// formula share it (final review I4).
Column WeightedRandomColumn(const std::string& weightsText, const std::string& rows, const std::string& keysText,
                            const Geometry& ctx, uint64_t layersSet, int64_t seed)
{
    const std::vector<double> given = TableOf(weightsText);
    const std::vector<double> rowKeys = TableOf(keysText);
    auto keyOf = [&](size_t row) { return row < rowKeys.size() ? (uint64_t)(int64_t)rowKeys[row] : (uint64_t)row * 16; };
    std::vector<double> w;
    std::vector<uint64_t> keys;
    std::vector<char> empty;
    auto weight = [&](size_t full) { return full < given.size() ? given[full] : 0.0; };
    if (rows.empty()) {
        w = given;
        for (size_t i = 0; i < w.size(); i++) keys.push_back(keyOf(i)), empty.push_back(0);
    } else {
        size_t row = 0, full = 0;
        for (size_t at = 0; at < rows.size(); row++) {
            const size_t sp = std::min(rows.find(' ', at), rows.size());
            const std::string tok = rows.substr(at, sp - at);
            at = rows.find_first_not_of(' ', sp);
            if (at == std::string::npos) at = rows.size();
            if (tok.empty()) {
                row--;
                continue;
            }
            // rows count layers from 0 (layer[k]); a range "a-b"
            const size_t dash = tok.find('-', 1);
            const int64_t a = std::atoll(tok.c_str()), b = dash == std::string::npos ? a : std::atoll(tok.c_str() + dash + 1);
            auto set = [&](int64_t k) { return k >= 0 && k < kNumLayers && (layersSet >> k & 1); };
            if (b <= a) {
                keys.push_back(keyOf(row)), empty.push_back(a >= 0 && !set(a));
                w.push_back(weight(full++));
                continue;
            }
            uint64_t j = 0;
            for (int64_t k = a; k <= b; k++, full++)
                if (set(k)) keys.push_back(keyOf(row) + j++), empty.push_back(0), w.push_back(weight(full));
        }
    }
    w.resize(keys.size(), 0);
    for (size_t i = 0; i < keys.size(); i++)
        if (empty[i]) w[i] = 0;  // an empty field takes no share
    Column c = MakeColumn(Type::Int, ctx.count, Value::I(0));
    c.i = WeightedPick(w, ctx, keys, seed);
    return c;
}

const Expr* NamedArg(const Expr& call, const char* name)
{
    for (const auto& a : call.named)
        if (a.first == name) return a.second.get();
    return nullptr;
}

Column Ids(const Geometry& ctx)
{
    Column c = MakeColumn(Type::Int, ctx.count, Value::I(0));
    for (size_t k = 0; k < ctx.count; k++) c.i[k] = (int64_t)(k < ctx.id.size() ? ctx.id[k] : 0);
    return c;
}

Column RankOf(const Column& v, size_t cnt)
{
    std::vector<size_t> order(cnt);
    for (size_t k = 0; k < cnt; ++k) order[k] = k;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return AsFloat(v.Get(a)) < AsFloat(v.Get(b)); });
    Column c = MakeColumn(Type::Int, cnt, Value::I(0));
    for (size_t r = 0; r < cnt; ++r) c.i[order[r]] = (int64_t)r;
    return c;
}

Column Accumulate(const Column& v, size_t cnt, bool exclusive)
{
    std::vector<Value> out(cnt);
    Value sum;
    bool any = false;
    for (size_t e = 0; e < cnt; e++) {
        const Value x = v.Get(e);
        const Value before = any ? sum : Value::F(0);
        if (!any) sum = x, any = true;
        else {
            const Value pair[2] = {sum, x};
            Value s;
            std::string err;
            if (MathOp("add", pair, 2, &s, &err)) sum = s;
        }
        out[e] = exclusive ? (e == 0 ? Value::F(0) : before) : sum;
    }
    return FromValues(out, v.type);
}

// bounds: 0 min, 1 max, 2 center
Value BoundsOf(const Column& v, size_t cnt, int which)
{
    Vec3 lo{0, 0, 0}, hi{0, 0, 0};
    bool first = true;
    for (size_t e = 0; e < cnt; e++) {
        Value x;
        if (!Convert(v.Get(e), Type::Vector, &x)) continue;
        if (first) lo = hi = x.v, first = false;
        lo = {std::min(lo.x, x.v.x), std::min(lo.y, x.v.y), std::min(lo.z, x.v.z)};
        hi = {std::max(hi.x, x.v.x), std::max(hi.y, x.v.y), std::max(hi.z, x.v.z)};
    }
    return Value::V(which == 0 ? lo : which == 1 ? hi : (lo + hi) * 0.5);
}

// reduce: 0 sum, 1 min, 2 max, 3 mean
Value ReduceOf(const Column& v, size_t cnt, int op)
{
    if (!cnt) return Value::F(0);
    Value acc = v.Get(0);
    for (size_t e = 1; e < cnt; e++) {
        const Value pair[2] = {acc, v.Get(e)};
        std::string err;
        Value r;
        if (MathOp(op == 1 ? "min" : op == 2 ? "max" : "add", pair, 2, &r, &err)) acc = r;
    }
    if (op == 3) {
        const Value pair[2] = {acc, Value::F((double)cnt)};
        Value r;
        std::string err;
        if (MathOp("div", pair, 2, &r, &err)) acc = r;
    }
    return acc;
}

}  // namespace

// ---- inputs ----

Column Evaluator::EvalField(const Node& owner, const InputSlot& in, const Geometry& ctx, const FieldScope& scope)
{
    if (HasAdapter(in)) {
        // the components one by one: a wired one from its wire, the others from the value
        const Vec3 base = XYZComponents(in.value);
        const double defaults[] = {base.x, base.y, base.z};
        Column parts[3];
        size_t n0 = 1;
        for (int a = 0; a < 3; a++) {
            parts[a] = in.part[a].from ? Field(in.part[a].from, in.part[a].output, ctx, scope) : One(Value::F(defaults[a]));
            if (parts[a].size() != 1) n0 = ctx.count;
        }
        const Type type = in.value.type == Type::Rotation ? in.value.type : Type::Vector;
        Column c = MakeColumn(type, n0, in.value);
        for (size_t k = 0; k < n0; k++) {
            double x[3];
            for (int a = 0; a < 3; a++) x[a] = AsFloat(parts[a].Get(parts[a].size() == 1 ? 0 : k));
            c.Set(k, Value::V({x[0], x[1], x[2]}));
        }
        return c;
    }
    Column source;
    if (in.link.from) {
        const int index = static_cast<int>(&in - owner.inputs.data());
        if (index >= 0 && index < (int)owner.inputs.size() && !LinkActive(g_, owner, index)) return One(in.value);
        source = Field(in.link.from, in.link.output, ctx, scope);
    } else if (!in.expr.empty()) {
        const Expr* e = Parsed(in.expr);
        if (!e) return One(in.value);
        const Node* saved = inputFormulaOf_;
        inputFormulaOf_ = &owner;
        source = EvalExpr(*e, owner, ctx, scope);
        inputFormulaOf_ = saved;
    } else {
        return One(in.value);
    }
    // a wire or formula into a float3 or rotation input gives that type
    const NodeDef* d = Def(owner.type);
    const int k = d ? d->Input(in.name) : -1;
    const Type expected = k >= 0 ? d->inputs[k].type : Type::Any;
    if ((!IsXYZ(expected) && expected != Type::Rotation) || expected == source.type || !TypeFits(source.type, expected))
        return source;
    Column converted = MakeColumn(expected, source.size(), Value::V({}));
    for (size_t r = 0; r < source.size(); ++r) converted.Set(r, source.Get(r));
    return converted;
}

Value Evaluator::EvalSingle(const Node& owner, const InputSlot& in, const FieldScope& scope)
{
    static const Geometry none = MakePoints(0);
    const NodeDef* d = Def(owner.type);
    const int k = d ? d->Input(in.name) : -1;
    const InputDef* def = k >= 0 ? &d->inputs[k] : nullptr;
    const Geometry& ctx = scope.outerRow ? *scope.outerRow : none;
    // a bare @count here is the number of entries the unit receives (design 02 "採番"; final review I7)
    const auto savedSingle = single_;
    single_ = {&owner, &ctx};
    const Column c = EvalField(owner, in, ctx, scope);
    single_ = savedSingle;
    if (c.size() != 1) {
        Warn(owner.type + "." + in.name + " は要素ごとに変えられない");
        return def ? def->dflt : Value::F(0);
    }
    Value v = c.Get(0);
    if (def && def->type == Type::Int && v.type == Type::Float) return Value::I(RoundHalfAway(v.f));
    Value out;
    if (def && def->type != Type::Any && v.type != def->type && Convert(v, def->type, &out)) return out;
    return v;
}

Column Evaluator::Input(const Node& n, const std::string& input, const Geometry& ctx, const FieldScope& scope)
{
    if (const InputSlot* s = n.In(input)) return EvalField(n, *s, ctx, scope);
    const NodeDef* d = Def(n.type);
    const int k = d ? d->Input(input) : -1;
    return One(k >= 0 ? d->inputs[k].dflt : Value::F(0));
}

Value Evaluator::Single(const Node& n, const std::string& input, const FieldScope& scope)
{
    if (const InputSlot* s = n.In(input)) return EvalSingle(n, *s, scope);
    const NodeDef* d = Def(n.type);
    const int k = d ? d->Input(input) : -1;
    return k >= 0 ? d->inputs[k].dflt : Value::F(0);
}

// ---- formulas ----

const Expr* Evaluator::Parsed(const std::string& text)
{
    auto it = parsed_.find(text);
    if (it != parsed_.end()) return it->second.get();
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(text, &e, &d)) {
        Warn("cannot read the formula '" + text + "': " + d.msg);
        e.reset();
    }
    return parsed_.emplace(text, std::move(e)).first->second.get();
}

const Evaluator::ValueStmt* Evaluator::ValueNamed(const std::string& name)
{
    if (!valuesRead_) {
        valuesRead_ = true;
        for (const Node& n : g_.nodes) {
            if (n.type != "expr") continue;
            auto prog = std::make_shared<Program>();
            Diag d;
            if (!ParseProgram(n.text + ";", prog.get(), &d) || prog->stmts.size() != 1 || prog->stmts[0].kind != Stmt::Value)
                continue;
            values_[prog->stmts[0].name] = {&n, prog};
        }
    }
    auto it = values_.find(name);
    return it == values_.end() ? nullptr : &it->second;
}

Value Evaluator::SingleExpr(const Expr& e, const Node& owner, const FieldScope& scope)
{
    static const Geometry none = MakePoints(0);
    const Column c = EvalExpr(e, owner, none, scope);
    if (c.size() != 1) {
        Warn(PrintExpr(e) + " は要素ごとに変えられない");
        return Value::I(0);
    }
    return c.Get(0);
}

const Geometry* Evaluator::GeoArg(const Expr& e, const Geometry& ctx, const FieldScope& scope)
{
    if (e.kind == Expr::This) return scope.self ? scope.self : &ctx;
    // a call of a group (or a node that makes a geometry): its result, made once per call text (final review I3)
    const NodeDef* d = e.kind == Expr::Call || e.kind == Expr::Name ? Def(e.text) : nullptr;
    if (!d || d->outputs.empty() || d->outputs[0].type != Type::Geometry) {
        Warn("not a geometry: " + PrintExpr(e));
        return nullptr;
    }
    const std::string key = PrintExpr(e);
    if (auto it = geoArgs_.find(key); it != geoArgs_.end()) return it->second.get();
    Graph scratch;
    scratch.groups = g_.groups;
    Node n = *scratch.Find(AddNode(scratch, e.text, 0, 0));
    n.id = 0;  // not a node of the graph: it receives what the graph receives
    // the arguments as the reader gives them: positional in the inputs' order (not the pipe-only geometry), then named
    std::vector<std::string> targets;
    for (int k = 0; k < (int)d->inputs.size(); k++)
        if (k != d->PipeOnlyInput() && d->inputs[k].type != Type::Geometry) targets.push_back(d->inputs[k].name);
    auto put = [&](const std::string& name, const Expr& a) {
        InputSlot* s = n.In(name);
        if (!s) return Warn("unknown argument " + name + " in " + key);
        Value v;
        if (EvalConst(a, &v)) s->value = v, s->expr.clear();
        else s->expr = PrintExpr(a);
    };
    for (size_t k = 0; k < e.args.size() && k < targets.size(); k++) put(targets[k], *e.args[k]);
    for (const auto& a : e.named) put(a.first, *a.second);
    // its fields read its own entries, outside any map
    const FieldScope saved = scope_;
    scope_ = FieldScope{};
    const GeoPtr out = AsTree(GeoUncached(n, 0));
    scope_ = saved;
    geoArgs_[key] = out;
    return out.get();
}

Column Evaluator::EvalExpr(const Expr& e, const Node& owner, const Geometry& ctx, const FieldScope& scope)
{
    const size_t cnt = ctx.count;
    // the operands' columns in the written order, moved in (a braced list of columns would copy each one)
    auto operands = [&](std::initializer_list<const Expr*> xs) {
        std::vector<Column> v;
        v.reserve(xs.size());
        for (const Expr* x : xs) v.push_back(EvalExpr(*x, owner, ctx, scope));
        return v;
    };
    switch (e.kind) {
    case Expr::Num: return One(NumberValue(e.text));
    case Expr::Attr: return Attribute(e.text, owner, ctx, scope);
    case Expr::Name: {
        const std::string& n = e.text;
        if (n == "true" || n == "false") return One(Value::B(n == "true"));
        // 0. an Expression node's own input (its unknown names and macros: design 05, plan F1); before the rest, so a
        // macro's input the user rewired reads its wire
        if (owner.type == "expr" && inputFormulaOf_ != &owner)
            if (const InputSlot* s = owner.In(n)) return EvalField(owner, *s, ctx, scope);
        // 1. a group's parameter (inside its body)
        if (outer_ && outerNode_) {
            const NodeDef* d = outer_->Def(outerNode_->type);
            if (d && d->Input(n) >= 0) {
                // a structural parameter is one value for the call (design 05 "構造の入力")
                if (d->inputs[d->Input(n)].structural) return One(outer_->Single(*outerNode_, n, scope));
                // one column per parameter while one block is evaluated over ctx (plan E2 Task 2)
                if (paramMemo_.ctx == &ctx) {
                    auto hit = paramMemo_.columns.find(n);
                    if (hit != paramMemo_.columns.end()) return hit->second;
                    return paramMemo_.columns.emplace(n, outer_->Input(*outerNode_, n, ctx, scope)).first->second;
                }
                return outer_->Input(*outerNode_, n, ctx, scope);
            }
        }
        // 2. a value statement (not inside a group's body)
        if (!outer_)
            if (const ValueStmt* v = ValueNamed(n)) {
                const Stmt& st = v->prog->stmts[0];
                if (std::find(nameStack_.begin(), nameStack_.end(), n) != nameStack_.end()) {
                    Warn("a loop at " + n);
                    return Zeros(1);
                }
                if (st.value->kind == Expr::Tuple) {
                    Warn(n + " has several outputs: write " + n + "." + st.value->named[0].first);
                    return Zeros(1);
                }
                nameStack_.push_back(n);
                Column c = EvalExpr(*st.value, *v->node, ctx, scope);
                nameStack_.pop_back();
                return c;
            }
        // 3. built-in values
        if (n == "time") return One(Value::F(ctx_->time));
        if (n == "random_seed") return One(Value::I(ctx_->seed));
        if (n == "origin") {
            if (scope.origins && scope.origins->size() == cnt) {
                Column c = MakeColumn(Type::Vector, cnt, Value::V({}));
                c.v = *scope.origins;
                return c;
            }
            return One(Value::V(scope.origin));
        }
        MacroKind kind;
        int k = 0;
        if (MacroName(n, &kind, &k)) return One(ReadMacro(*ctx_, kind, k));
        Warn("unknown name '" + n + "'");
        return Zeros(1);
    }
    case Expr::Member: {
        const Expr& base = *e.args[0];
        // a value statement's output: p.x
        if (base.kind == Expr::Name && !outer_)
            if (const ValueStmt* v = ValueNamed(base.text); v && v->prog->stmts[0].value->kind == Expr::Tuple) {
                for (const auto& part : v->prog->stmts[0].value->named)
                    if (part.first == e.text) return EvalExpr(*part.second, *v->node, ctx, scope);
                Warn(base.text + " has no output " + e.text);
                return Zeros(1);
            }
        // bounds(h, v).min / .max / .center
        if (base.kind == Expr::Call && base.text == "bounds" && (e.text == "min" || e.text == "max" || e.text == "center")) {
            const Geometry* h = base.args.size() >= 1 ? GeoArg(*base.args[0], ctx, scope) : nullptr;
            if (!h) return Zeros(1);
            const Column v = base.args.size() >= 2 ? EvalExpr(*base.args[1], owner, *h, scope) : Attribute("position", owner, *h, scope);
            return One(BoundsOf(v, h->count, e.text == "min" ? 0 : e.text == "max" ? 1 : 2));
        }
        if (e.text == "x" || e.text == "y" || e.text == "z")
            return Apply(*this, std::string("sep_") + e.text, operands({&base}), cnt);
        EvalExpr(base, owner, ctx, scope);  // its warnings
        Warn("no member ." + e.text);
        return Zeros(1);
    }
    case Expr::Unary: return Apply(*this, OpName(e.text, true), operands({e.args[0].get()}), cnt);
    case Expr::Binary: return Apply(*this, OpName(e.text, false), operands({e.args[0].get(), e.args[1].get()}), cnt);
    case Expr::Cond: {
        // one value for the condition: only the branch it takes, over all the entries (plan E2 Task 3). switch converts
        // to the type both branches can take, so the other branch is evaluated over the first entry alone for its
        // type; another type takes the full way. Only a Float, Vector or rotation taken: switch widens an Int (or Bool)
        // to the other branch's Float row by row, and a branch's type can differ between rows (Int ** a negative
        // number is Float), so those take the full way (final review I1). The branches are evaluated in the written
        // order, as the full way does (its warnings come in that order).
        if (cnt > 1 && !g_slowPathsOnly) {
            const Column c = EvalExpr(*e.args[0], owner, ctx, scope);
            if (c.size() == 1 && (c.type == Type::Float || c.type == Type::Int || c.type == Type::Bool)) {
                const bool yes = AsFloat(c.Get(0)) != 0;
                const Geometry first = FirstRow(ctx);
                Column a = EvalExpr(*e.args[1], owner, yes ? ctx : first, scope);
                Column b = EvalExpr(*e.args[2], owner, yes ? first : ctx, scope);
                Column& taken = yes ? a : b;
                const Column& other = yes ? b : a;
                // switch keeps the taken value's type when the other is the same type, or a number beside a Float or
                // a Vector (a Float beside a Vector becomes a Vector: the full way)
                const bool number = other.type == Type::Float || other.type == Type::Int || other.type == Type::Bool;
                const bool keeps = other.type == taken.type ? taken.type == Type::Float || taken.type == Type::Vector ||
                                                                  taken.type == Type::Rotation
                                                            : (taken.type == Type::Float || taken.type == Type::Vector) && number;
                // as switch gives it, but a rotation without switch's ToRot(ToQuat(...)) (its last bits; Task 7)
                if (keeps) return std::move(taken);
            }
        }
        return Apply(*this, "switch", operands({e.args[0].get(), e.args[1].get(), e.args[2].get()}), cnt);
    }
    case Expr::Call: {
        // inside one block every line reads the values from before it, over the same entries: the same call gives the
        // same column (plan E2 Task 5b; not on the slow ways, so the comparison test watches it)
        if (paramMemo_.ctx != &ctx || g_slowPathsOnly) return Call(e, owner, ctx, scope);
        auto t = callText_.find(&e);
        if (t == callText_.end()) t = callText_.emplace(&e, PrintExpr(e)).first;
        const auto key = std::make_pair(owner.id, t->second);
        auto hit = paramMemo_.calls.find(key);
        if (hit != paramMemo_.calls.end()) return hit->second;
        Column c = Call(e, owner, ctx, scope);
        return paramMemo_.calls.emplace(key, std::move(c)).first->second;
    }
    default:
        Warn("not a value: " + PrintExpr(e));
        return Zeros(1);
    }
}

std::vector<uint64_t> Evaluator::PathIds(const Geometry& ctx, const FieldScope& scope)
{
    std::vector<uint64_t> ids(ctx.count, 0);
    for (size_t k = 0; k < ctx.count; k++) ids[k] = k < ctx.id.size() ? ctx.id[k] : 0;
    if (!scope.outerId) return ids;
    MarkRowRead();  // they differ per copy: map does not share this content between copies
    MarkPathRead();
    for (size_t k = 0; k < ctx.count; k++) ids[k] = PathId(Compose(*scope.outerId, EntryIdFn(ctx, k)));
    return ids;
}

Geometry Evaluator::IdsCtx(const Geometry& ctx, const FieldScope& scope)
{
    if (!scope.outerId) return ctx;
    Geometry g = ctx;  // the columns are shared, not copied
    g.id = PathIds(ctx, scope);
    return g;
}

Column Evaluator::Attribute(const std::string& name, const Node& owner, const Geometry& ctx, const FieldScope& scope)
{
    (void)owner;
    const size_t cnt = ctx.count;
    if (name == "count" && single_.owner && single_.ctx == &ctx)
        return One(Value::I(static_cast<int64_t>(AsTree(InputGeo(*single_.owner))->count)));
    if (scope.outerRow == &ctx) MarkRowRead();  // the content depends on the copy (map shares it otherwise)
    auto numbered = [&](const char* what, NumberScope s, int k) {
        const Numbering num = NumberRows(ctx, s, k);
        Column c = MakeColumn(Type::Int, cnt, Value::I(0));
        c.i = std::string(what) == "index" ? num.index : num.count;
        return c;
    };
    if (name == "index") {
        if (scope.outerRow == &ctx && scope.outerIndex && scope.outerIndex->size() == cnt) {
            Column c = MakeColumn(Type::Int, cnt, Value::I(0));
            c.i = *scope.outerIndex;
            return c;
        }
        if (scope.index && scope.index->size() == cnt) {
            Column c = MakeColumn(Type::Int, cnt, Value::I(0));
            c.i = *scope.index;
            return c;
        }
        return numbered("index", NumberScope::Whole, 0);
    }
    if (name == "count") return One(Value::I((int64_t)cnt));
    for (const char* what : {"index", "count"}) {
        const std::string head = std::string(what) + ".";
        if (name.size() > head.size() && name.compare(0, head.size(), head) == 0)
            return numbered(what, NumberScope::Level, std::atoi(name.c_str() + head.size()));
    }
    if (name == "id") {
        const std::vector<uint64_t> ids = PathIds(ctx, scope);
        Column c = MakeColumn(Type::Int, cnt, Value::I(0));
        for (size_t k = 0; k < cnt; k++) c.i[k] = (int64_t)ids[k];
        return c;
    }
    if (name == "iteration") return One(Value::I(scope.iteration));
    if (name == "x" || name == "y" || name == "z") {
        std::vector<Column> p;
        p.push_back(ReadBuiltin(ctx, "position"));
        return Apply(*this, std::string("sep_") + name, std::move(p), cnt);
    }
    if (FindBuiltin(name)) return ReadBuiltin(ctx, name);
    if (name == "conv") {
        Column c = MakeColumn(Type::Xform, cnt, Value::X(Mat4{}));
        for (size_t k = 0; k < cnt; ++k) c.Set(k, Value::X(EntryTransform(ctx, k)));
        return c;
    }
    if (name == "L") {
        Column c = MakeColumn(Type::Xform, cnt, Value::X(Mat4{}));
        auto l = ctx.attrs.find("#L");
        if (l != ctx.attrs.end())
            for (size_t k = 0; k < cnt; ++k) c.Set(k, Value::X(Affine({}, l->second.RotationMatrix(k), {1, 1, 1}, {})));
        return c;
    }
    if (name == "world.position") return WorldColumn(ctx, 0);
    if (name == "world.rotation") return WorldColumn(ctx, 1);
    if (name == "world.scale") return WorldColumn(ctx, 2);
    auto a = ctx.attrs.find(name);
    if (a != ctx.attrs.end() && (a->second.size() == cnt || a->second.size() == 1)) return a->second;
    if (cnt && name.rfind("parent.", 0) == 0 && !ctx.attrs.count(kParentWorld))
        Warn("no parent at the outermost level: @" + name);
    else if (cnt)
        Warn("no attribute '" + name + "'");
    return Zeros(cnt);
}

Column Evaluator::Call(const Expr& e, const Node& owner, const Geometry& ctx, const FieldScope& scope)
{
    const size_t cnt = ctx.count;
    const std::string& f = e.text;
    auto arg = [&](size_t k, const char* name) -> const Expr* {
        if (const Expr* x = NamedArg(e, name)) return x;
        return k < e.args.size() ? e.args[k].get() : nullptr;
    };
    // the tables written as strings (final review I4)
    auto text = [&](const Expr* x) { return x && x->kind == Expr::Str ? x->text : std::string(); };
    if (f == "index_table") {
        const Expr* ie = arg(1, "index");
        const Expr* oe = arg(2, "offset");
        const Column idx = ie ? EvalExpr(*ie, owner, ctx, scope) : Column{};
        return IndexTableColumn(text(arg(0, "table")), ie ? &idx : nullptr, cnt,
                                oe ? AsInt(SingleExpr(*oe, owner, scope)) : 0);
    }
    if (f == "weighted_random") {
        const Expr* s = NamedArg(e, "seed");
        return WeightedRandomColumn(text(arg(0, "weights")), text(NamedArg(e, "rows")), text(NamedArg(e, "keys")), IdsCtx(ctx, scope),
                                    ctx_->layersSet, Seed(s ? AsInt(SingleExpr(*s, owner, scope)) : 0));
    }
    if (f == "random") {
        const Expr* s = arg(0, "seed");
        const int64_t seed = Seed(s ? AsInt(SingleExpr(*s, owner, scope)) : 0);
        const uint32_t salt = uint32_t(KeyHash("random", seed));
        Column c = MakeColumn(Type::Float, cnt, Value::F(0));
        const std::vector<uint64_t> ids = PathIds(ctx, scope);
        for (size_t k = 0; k < cnt; k++) c.f[k] = dxg::Rand01(ids[k], ctx_->seed, salt);
        return c;
    }
    if (f == "affine") {
        const Expr* p = arg(0, "position");
        const Expr* r = arg(1, "rotation");
        const Expr* s = arg(2, "scale");
        const Expr* v = arg(3, "pivot");
        const Column pos = p ? EvalExpr(*p, owner, ctx, scope) : One(Value::V({}));
        const Column rot = r ? EvalExpr(*r, owner, ctx, scope) : One(Value::R(Quat{}));
        const Column scl = s ? EvalExpr(*s, owner, ctx, scope) : One(Value::V({1, 1, 1}));
        const Column piv = v ? EvalExpr(*v, owner, ctx, scope) : One(Value::V({}));
        const size_t size = pos.size() == 1 && rot.size() == 1 && scl.size() == 1 && piv.size() == 1 ? 1 : cnt;
        Column c = MakeColumn(Type::Xform, size, Value::X(Mat4{}));
        for (size_t k = 0; k < size; ++k) {
            Value pv = Value::V({}), sv = Value::V({1, 1, 1}), vv = Value::V({}), rv = Value::R(Quat{});
            Convert(pos.Get(k), Type::Vector, &pv);
            Convert(scl.Get(k), Type::Vector, &sv);
            Convert(piv.Get(k), Type::Vector, &vv);
            Convert(rot.Get(k), Type::Rotation, &rv);
            c.Set(k, Value::X(Affine(pv.v, ToRot(rv.q), sv.v, vv.v)));
        }
        return c;
    }
    if (f == "at") {
        const Geometry* h = e.args.size() >= 1 ? GeoArg(*e.args[0], ctx, scope) : nullptr;
        const Expr* ie = arg(1, "index");
        if (!h || !ie) return Zeros(cnt);
        const Column idx = EvalExpr(*ie, owner, ctx, scope);
        const Expr* ve = e.args.size() >= 3 ? e.args[2].get() : NamedArg(e, "value");
        const Column val = ve ? EvalExpr(*ve, owner, *h, scope) : ReadBuiltin(*h, "position");
        const Expr* we = NamedArg(e, "wrap");
        const bool wrap = we && AsFloat(SingleExpr(*we, owner, scope)) != 0;
        std::vector<Value> out(Size(idx, cnt));
        for (size_t r = 0; r < out.size(); r++) {
            const int64_t n = (int64_t)h->count;
            if (!n) {
                out[r] = Value::F(0);
                continue;
            }
            int64_t i = AsInt(idx.Get(r));
            i = wrap ? ((i % n) + n) % n : std::clamp<int64_t>(i, 0, n - 1);
            out[r] = val.Get((size_t)i);
        }
        return FromValues(out, val.type);
    }
    if (f == "accumulate") {
        const Expr* v = arg(0, "value");
        const Expr* x = NamedArg(e, "exclusive");
        if (!v) return Zeros(cnt);
        const bool exclusive = x && AsFloat(SingleExpr(*x, owner, scope)) != 0;
        return Accumulate(EvalExpr(*v, owner, ctx, scope), cnt, exclusive);
    }
    if (f == "rank") {
        const Expr* v = arg(0, "value");
        return v ? RankOf(EvalExpr(*v, owner, ctx, scope), cnt) : Zeros(cnt);
    }
    if (f == "bounds" || f == "reduce") {
        const Geometry* h = e.args.size() >= 1 ? GeoArg(*e.args[0], ctx, scope) : nullptr;
        if (!h) return Zeros(1);
        const Expr* v = arg(1, "value");
        const Column col = v ? EvalExpr(*v, owner, *h, scope) : ReadBuiltin(*h, "position");
        if (f == "bounds") return One(BoundsOf(col, h->count, 2));
        const Expr* op = NamedArg(e, "op");
        return One(ReduceOf(col, h->count, op ? (int)AsInt(SingleExpr(*op, owner, scope)) : 0));
    }
    if (f == "layer_set") {
        const Expr* k = arg(0, "k");
        const int64_t layer = k ? AsInt(SingleExpr(*k, owner, scope)) : 0;
        return One(Value::B(layer >= 0 && layer < kNumLayers && (ctx_->layersSet >> layer & 1)));
    }
    std::vector<Column> args;
    for (const auto& a : e.args) args.push_back(EvalExpr(*a, owner, ctx, scope));
    for (const auto& a : e.named) args.push_back(EvalExpr(*a.second, owner, ctx, scope));
    if (const MathOpDef* m = FindMathOpByCodeName(f)) return Apply(*this, m->impl, std::move(args), cnt);
    return Apply(*this, f, std::move(args), cnt);
}

// ---- value nodes ----

Column Evaluator::Field(uint32_t node, int output, const Geometry& ctx, const FieldScope& scope)
{
    const Node* n = g_.Find(node);
    if (!n) return Zeros(1);
    if (std::find(stack_.begin(), stack_.end(), node) != stack_.end()) {
        Warn("a loop at " + n->type);
        return Zeros(1);
    }
    stack_.push_back(node);
    Column c = FieldUncached(*n, output, ctx, scope);
    stack_.pop_back();
    if (probe_ && ProbeOn(*n, output)) ProbeValue(*n, c);
    return c;
}

Column Evaluator::FieldUncached(const Node& n, int output, const Geometry& ctx, const FieldScope& scope)
{
    const std::string& t = n.type;
    const size_t cnt = ctx.count;
    if (t == "expr") {
        // read once per text and kept while the evaluator lives: the call memo keys calls by their Expr's address
        // (plan E2 final review C1: a freed formula's address came back under another call)
        auto it = exprProgs_.find(n.text);
        if (it == exprProgs_.end()) {
            auto prog = std::make_shared<Program>();
            Diag d;
            if (!ParseProgram(n.text + ";", prog.get(), &d) || prog->stmts.size() != 1 || prog->stmts[0].kind != Stmt::Value)
                prog.reset();
            it = exprProgs_.emplace(n.text, std::move(prog)).first;
        }
        if (!it->second) {
            Warn("cannot read the formula '" + n.text + "'");
            return Zeros(1);
        }
        const Expr& v = *it->second->stmts[0].value;
        if (v.kind == Expr::Tuple) {
            if (output < 0 || output >= (int)v.named.size()) return Zeros(1);
            return EvalExpr(*v.named[output].second, n, ctx, scope);
        }
        return EvalExpr(v, n, ctx, scope);
    }
    if (t == "attr") return Attribute(n.text, n, ctx, scope);
    if (t == "time") return One(Value::F(ctx_->time));
    if (t == "random_seed") return One(Value::I(ctx_->seed));
    if (t == "origin") {
        // inside a map's unit on each copy: each copy's own position, as `origin` in a formula (04: Origin)
        if (scope.origins && scope.origins->size() == cnt) {
            Column c = MakeColumn(Type::Vector, cnt, Value::V({}));
            c.v = *scope.origins;
            return c;
        }
        return One(Value::V(scope.origin));
    }
    MacroKind kind;
    if (MacroKindOfNode(t, &kind)) return One(ReadMacro(*ctx_, kind, n.setting > 0 ? n.setting - 1 : -1));
    if (t == "random") {
        const int64_t seed = Seed(AsInt(Single(n, "seed", scope)));
        const uint32_t salt = uint32_t(KeyHash("random", seed));
        Column c = MakeColumn(Type::Float, cnt, Value::F(0));
        const std::vector<uint64_t> ids = PathIds(ctx, scope);
        for (size_t k = 0; k < cnt; k++) c.f[k] = dxg::Rand01(ids[k], ctx_->seed, salt);
        return c;
    }
    if (t == "param") {
        if (outer_ && outerNode_) return outer_->Input(*outerNode_, n.text, ctx, scope);
        Warn("a group's input outside a group: " + n.text);
        return Zeros(cnt);
    }
    if (t == "affine") {
        const Column pos = Input(n, "position", ctx, scope), rot = Input(n, "rotation", ctx, scope),
                     scale = Input(n, "scale", ctx, scope), pivot = Input(n, "pivot", ctx, scope);
        const size_t size = pos.size() == 1 && rot.size() == 1 && scale.size() == 1 && pivot.size() == 1 ? 1 : cnt;
        Column c = MakeColumn(Type::Xform, size, Value::X(Mat4{}));
        for (size_t k = 0; k < size; ++k) {
            Value p = Value::V({}), s = Value::V({1, 1, 1}), pv = Value::V({});
            Convert(pos.Get(k), Type::Vector, &p);
            Convert(scale.Get(k), Type::Vector, &s);
            Convert(pivot.Get(k), Type::Vector, &pv);
            c.Set(k, Value::X(Affine(p.v, rot.RotationMatrix(k), s.v, pv.v)));
        }
        return c;
    }
    if (t == "decompose") {
        const Column conv = Input(n, "conv", ctx, scope);
        const Type type = output == 1 ? Type::Rotation : output == 3 ? Type::Xform : Type::Vector;
        Column c = MakeColumn(type, Size(conv, cnt), Value{});
        for (size_t k = 0; k < c.size(); ++k) {
            const Trsl trsl = Decompose(AsXform(conv.Get(k)));
            if (trsl.singularShear) Warn("decompose: shear dropped (singular transform)");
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
        const Column x = Input(n, "x", ctx, scope), y = Input(n, "y", ctx, scope), z = Input(n, "z", ctx, scope);
        const size_t size = x.size() == 1 && y.size() == 1 && z.size() == 1 ? 1 : cnt;
        Column c = MakeColumn(Type::Vector, size, Value::V({}));
        for (size_t k = 0; k < size; ++k) c.v[k] = {AsFloat(x.Get(k)), AsFloat(y.Get(k)), AsFloat(z.Get(k))};
        return c;
    }
    if (t == "separate_xyz") {
        const Column vector = Input(n, "vector", ctx, scope);
        Column c = MakeColumn(Type::Float, Size(vector, cnt), Value::F(0));
        for (size_t k = 0; k < c.size(); ++k) {
            const Value v = vector.Get(k);
            c.Set(k, IsXYZ(v.type) ? XYZComponent(v, output) : Value::F(AsFloat(v)));
        }
        return c;
    }
    if (IsMathFamily(t)) {
        const MathOpDef* m = MathOpOf(n);
        if (!m) {
            Warn("no operation " + t + " " + n.text);
            return Zeros(cnt);
        }
        const int na = std::min<int>(m->arity, (int)n.inputs.size());
        std::vector<Column> in;
        for (int k = 0; k < na && k < 3; k++) {
            Column c = Input(n, n.inputs[k].name, ctx, scope);
            if (m->inTypes[k] == Type::Xform && !n.inputs[k].link.from && n.inputs[k].expr.empty() &&
                (c.type == Type::Float || c.type == Type::Int) && AsFloat(c.Get(0)) == 0)
                c = One(Value::X(Mat4{}));  // the operator family's empty slot
            in.push_back(std::move(c));
        }
        return Apply(*this, m->impl, std::move(in), cnt);
    }
    if (t == "rank") return RankOf(Input(n, "value", ctx, scope), cnt);
    if (t == "accumulate") return Accumulate(Input(n, "value", ctx, scope), cnt, false);
    if (t == "at" || t == "bounds" || t == "reduce") {
        const InputSlot* gs = n.In("geometry");
        const GeoPtr h = gs && gs->link.from ? Geo(gs->link.from, gs->link.output) : std::make_shared<Geometry>(ctx);
        if (t == "at") {
            const Column idx = Input(n, "index", ctx, scope);
            const Column val = Input(n, "value", *h, scope);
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
        const Column v = Input(n, "value", *h, scope);
        if (t == "bounds") return One(BoundsOf(v, h->count, output));
        return One(ReduceOf(v, h->count, n.setting));
    }
    if (t == "index_table") {
        const InputSlot* is = n.In("index");
        const bool own = !is || (!is->link.from && is->expr.empty() && !HasAdapter(*is));
        const Column idx = own ? Column{} : Input(n, "index", ctx, scope);
        return IndexTableColumn(TextPart(n.text, ""), own ? nullptr : &idx, cnt, AsInt(Single(n, "offset", scope)));
    }
    if (t == "weighted_random")
        return WeightedRandomColumn(TextPart(n.text, ""), TextPart(n.text, "rows"), TextPart(n.text, "keys"), IdsCtx(ctx, scope),
                                    ctx_->layersSet, Seed(AsInt(Single(n, "seed", scope))));
    if (t == "layer_set") {
        const int64_t k = AsInt(Single(n, "k", scope));
        return One(Value::B(k >= 0 && k < kNumLayers && (ctx_->layersSet >> k & 1)));
    }
    Warn("no value from " + t);
    return Zeros(cnt);
}

}  // namespace dx5
