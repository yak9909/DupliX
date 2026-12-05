// DupliX 2 (design v5, 4): geometry columns.
#include "dxg5/geometry.h"
#include "dxg5/xform.h"

#include <algorithm>

namespace dx5 {

size_t Column::size() const
{
    switch (type) {
    case Type::Float: return f.size();
    case Type::Int:
    case Type::Bool: return i.size();
    case Type::Int3:
    case Type::Vector: return v.size();
    case Type::Rotation: return r.size();
    case Type::Xform: return x.size();
    default: return 0;
    }
}

Rot Column::RotationMatrix(size_t k) const
{
    return r.empty() ? Rot{} : r[std::min(k, r.size() - 1)];
}

Value Column::Get(size_t k) const
{
    const size_t n = size();
    if (!n) {
        Value z;
        z.type = type;
        return z;
    }
    if (k >= n) k = n - 1;
    switch (type) {
    case Type::Float: return Value::F(f[k]);
    case Type::Int: return Value::I(i[k]);
    case Type::Bool: return Value::B(i[k] != 0);
    case Type::Int3: return Value::I3(RoundHalfAway(v[k].x), RoundHalfAway(v[k].y), RoundHalfAway(v[k].z));
    case Type::Vector: return Value::V(v[k]);
    case Type::Rotation: return Value::R(ToQuat(r[k]));
    case Type::Xform: return Value::X(x[k].data());
    default: return Value{};
    }
}

void Column::Set(size_t k, const Value& value)
{
    Value c;
    if (!Convert(value, type, &c)) return;
    switch (type) {
    case Type::Float: f[k] = c.f; break;
    case Type::Int:
    case Type::Bool: i[k] = type == Type::Bool ? (c.i != 0) : c.i; break;
    case Type::Int3:
    case Type::Vector: v[k] = c.v; break;
    case Type::Rotation: r[k] = ToRot(c.q); break;
    case Type::Xform: std::copy_n(c.x, 16, x[k].begin()); break;
    default: break;
    }
}

void Column::Resize(size_t n, const Value& fill)
{
    Value c;
    if (!Convert(fill, type, &c)) c = Value{}, c.type = type;
    switch (type) {
    case Type::Float: f.resize(n, c.f); break;
    case Type::Int:
    case Type::Bool: i.resize(n, c.i); break;
    case Type::Int3:
    case Type::Vector: v.resize(n, c.v); break;
    case Type::Rotation: r.resize(n, ToRot(c.q)); break;
    case Type::Xform: {
        std::array<double, 16> matrix;
        std::copy_n(c.x, 16, matrix.begin());
        x.resize(n, matrix);
        break;
    }
    default: break;
    }
}

Column MakeColumn(Type t, size_t n, const Value& fill)
{
    Column c;
    c.type = t;
    c.Resize(n, fill);
    return c;
}

const std::vector<BuiltinAttr>& BuiltinAttrs()
{
    static const std::vector<BuiltinAttr> a = {
        {"position", Type::Vector, Value::V({0, 0, 0})},
        {"rotation", Type::Rotation, Value::R(Quat{})},
        {"scale", Type::Vector, Value::V({1, 1, 1})},
        {"opacity", Type::Float, Value::F(1)},
        {"source", Type::Int, Value::I(kSourceUnset)},  // read and drawn as -1 (design v5 20.3.2)
        {"visible", Type::Bool, Value::B(true)},
        {"weight", Type::Float, Value::F(1)},
        {"q", Type::Float, Value::F(0)},
        {"s", Type::Int, Value::I(0)},
    };
    return a;
}

bool IsOrderedAttr(const std::string& name)
{
    return name == "source" || name == "weight" || name == "q" || name == "s";
}

Column ReadBuiltin(const Geometry& g, const std::string& name)
{
    const BuiltinAttr* b = FindBuiltin(name);
    auto a = g.attrs.find(name);
    Column c = a != g.attrs.end() ? a->second : MakeColumn(b->type, g.count, b->dflt);
    if (name == "source")
        for (int64_t& s : c.i)
            if (s == kSourceUnset) s = -1;
    if (name == "pick")
        for (int64_t& s : c.i)
            if (s == kNoPick) s = -1;
    return c;
}

const BuiltinAttr* FindBuiltin(const std::string& name)
{
    static const BuiltinAttr pick = {"pick", Type::Int, Value::I(kNoPick)};
    if (name == "pick") return &pick;
    for (const BuiltinAttr& b : BuiltinAttrs())
        if (name == b.name) return &b;
    return nullptr;
}

void Geometry::Filter(const std::vector<char>& keep)
{
    size_t n = 0;
    for (size_t k = 0; k < count; k++)
        if (keep[k]) n++;
    auto pick = [&](auto& vec) {
        size_t o = 0;
        for (size_t k = 0; k < count && k < vec.size(); k++)
            if (keep[k]) vec[o++] = vec[k];
        vec.resize(std::min(vec.size(), n));
    };
    pick(id);
    pick(child);
    pick(cand);
    pick(candRow);
    pick(idfn);
    pick(entryLevel);
    if (viewPaths && viewPaths->size() == count) {
        auto paths = std::make_shared<ViewPaths>(*viewPaths);
        pick(*paths);
        viewPaths = paths;
    } else {
        viewPaths.reset();
    }
    for (auto& kv : attrs) {
        Column& c = kv.second;
        if (c.size() != count) continue;  // a single value stays
        switch (c.type) {
        case Type::Float: pick(c.f); break;
        case Type::Int:
        case Type::Bool: pick(c.i); break;
        case Type::Int3:
        case Type::Vector: pick(c.v); break;
        case Type::Rotation: pick(c.r); break;
        case Type::Xform: pick(c.x); break;
        default: break;
        }
    }
    count = n;
}

Geometry MakePoints(size_t n)
{
    Geometry g;
    g.count = n;
    g.id.assign(n, 0);
    for (const BuiltinAttr& b : BuiltinAttrs()) g.attrs[b.name] = MakeColumn(b.type, n, b.dflt);
    Column& q = g.attrs["q"];
    Column& s = g.attrs["s"];
    for (size_t k = 0; k < n; k++) {
        q.f[k] = n > 1 ? (double)k / (double)(n - 1) : 0;
        s.i[k] = (int64_t)k;
    }
    return g;
}

Mat4 EntryTransform(const Geometry& g, size_t k)
{
    auto read = [&](const char* name, const Value& fallback) {
        const auto it = g.attrs.find(name);
        return it == g.attrs.end() ? fallback : it->second.Get(k);
    };
    Trsl t;
    t.position = read("position", Value::V({})).v;
    auto rotation = g.attrs.find("#basis");
    if (rotation == g.attrs.end()) rotation = g.attrs.find("rotation");
    if (rotation != g.attrs.end()) t.rotation = rotation->second.RotationMatrix(k);
    t.scale = read("scale", Value::V({1, 1, 1})).v;
    const auto l = g.attrs.find("#L");
    if (l != g.attrs.end()) {
        t.L = l->second.RotationMatrix(k);
        t.hasL = true;
    }
    return Compose(t);
}

}  // namespace dx5
