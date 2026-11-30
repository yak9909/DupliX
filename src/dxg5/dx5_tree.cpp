// DupliX 2 (design v5, 20): path IDs and flattening shared geometry.
#include "dxg5/tree.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <utility>

#include "graph/eval.h"

namespace dx5 {

namespace {

constexpr uint64_t kPathSeed = 0x9E3779B97F4A7C15ULL;

uint64_t Mix64(uint64_t z)
{
    z ^= z >> 30;
    z *= 0xBF58476D1CE4E5B9ULL;
    z ^= z >> 27;
    z *= 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

const Geometry* ChildAt(const Geometry& g, size_t k)
{
    return g.child.empty() || g.child[k] < 0 ? nullptr : g.subs[g.child[k]].get();
}

class LeafCounter {
public:
    explicit LeafCounter(size_t cap)
        : limit_(cap == std::numeric_limits<size_t>::max() ? cap : cap + 1) {}

    size_t Count(const Geometry& g)
    {
        if (g.child.empty()) return std::min(g.count, limit_);
        auto cached = counts_.find(&g);
        if (cached != counts_.end()) return cached->second;

        size_t count = 0;
        for (size_t k = 0; k < g.count && count < limit_; ++k) {
            const Geometry* child = ChildAt(g, k);
            count += std::min(child ? Count(*child) : size_t{1}, limit_ - count);
        }
        counts_.emplace(&g, count);
        return count;
    }

private:
    size_t limit_;
    std::unordered_map<const Geometry*, size_t> counts_;
};

const Column* FindColumn(const Geometry& g, const char* name)
{
    const auto it = g.attrs.find(name);
    return it == g.attrs.end() ? nullptr : &it->second;
}

Value Read(const Geometry& g, const char* name, size_t k, const Value& fallback)
{
    const Column* col = FindColumn(g, name);
    return col ? col->Get(k) : fallback;
}

Rot ScaleAxes(Rot r, Vec3 s)
{
    for (int i = 0; i < 9; i += 3) {
        r.m[i] *= s.x;
        r.m[i + 1] *= s.y;
        r.m[i + 2] *= s.z;
    }
    return r;
}

double Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Cross(Vec3 a, Vec3 b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// A linear transform is rotation times diagonal scale when its nonzero columns are orthogonal.
bool SplitAxes(const Rot& linear, Rot& rotation, Vec3& scale)
{
    Vec3 axes[3];
    double lengths[3];
    int nonzero = 0, known = 0;
    for (int i = 0; i < 3; ++i) {
        const Vec3 a{linear.m[i], linear.m[i + 3], linear.m[i + 6]};
        const double length = std::hypot(a.x, a.y, a.z);
        if (!std::isfinite(length)) return false;
        lengths[i] = length;
        if (length == 0) continue;
        ++nonzero;
        known = i;
        axes[i] = a / Vec3{length, length, length};
    }
    if (std::abs(Dot(axes[0], axes[1])) > 1e-9 || std::abs(Dot(axes[0], axes[2])) > 1e-9 ||
        std::abs(Dot(axes[1], axes[2])) > 1e-9) return false;

    scale = {lengths[0], lengths[1], lengths[2]};
    if (nonzero == 0) {
        rotation = Rot{};
        return true;
    }
    if (nonzero == 1) {
        const Vec3 axis = axes[known];
        const Vec3 ref = std::abs(axis.x) < 0.5 ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        const Vec3 next = Cross(axis, ref);
        axes[(known + 1) % 3] = next * (1.0 / std::sqrt(Dot(next, next)));
    }
    for (int i = 0; i < 3; ++i)
        if (Dot(axes[i], axes[i]) == 0) axes[i] = Cross(axes[(i + 1) % 3], axes[(i + 2) % 3]);
    if (Dot(Cross(axes[0], axes[1]), axes[2]) < 0) {
        axes[0] = axes[0] * -1;
        scale.x = -scale.x;
    }
    for (int i = 0; i < 3; ++i) {
        rotation.m[i] = axes[i].x;
        rotation.m[i + 3] = axes[i].y;
        rotation.m[i + 6] = axes[i].z;
    }
    return true;
}

struct PathState {
    Vec3 position;
    Rot rotation;
    Vec3 scale{1, 1, 1};
    double opacity = 1;
    bool visible = true;
    IdFn id;
};

Geometry FlattenLevel(const Geometry& g, size_t count)
{
    Geometry flat;
    flat.count = count;
    flat.level = g.level;
    for (const auto& [name, col] : g.attrs) {
        Column& out = flat.attrs[name];
        out.type = col.type;
        auto copy = [count](auto& to, const auto& from) {
            to.assign(from.begin(), from.begin() + std::min(count, from.size()));
        };
        copy(out.f, col.f);
        copy(out.i, col.i);
        copy(out.v, col.v);
        copy(out.r, col.r);
    }
    flat.id.reserve(count);
    flat.idfn.reserve(count);
    for (size_t k = 0; k < count; ++k) {
        const IdFn id = EntryIdFn(g, k);
        flat.idfn.push_back(id);
        flat.id.push_back(PathId(id));
    }
    return flat;
}

class Flattener {
public:
    Flattener(size_t count, LeafCounter& counter) : flat_(MakePoints(count)), counter_(counter)
    {
        flat_.idfn.resize(count);
    }

    Geometry Run(const Geometry& g)
    {
        Visit(g, nullptr);
        return std::move(flat_);
    }

private:
    struct NamedValue {
        const std::string* name;
        const Column* column;
        size_t index;
    };
    struct NamedOutput {
        Column* column = nullptr;
        size_t nextRow = 0;
    };

    void Visit(const Geometry& g, const PathState* parent)
    {
        if (row_ == flat_.count) return;
        std::vector<const std::map<std::string, Column>::value_type*> named;
        for (const auto& attr : g.attrs)
            if (!FindBuiltin(attr.first) && attr.first != "#basis") named.push_back(&attr);

        const size_t outerNames = names_.size();
        for (size_t k = 0; k < g.count && row_ < flat_.count; ++k) {
            const Geometry* child = ChildAt(g, k);
            if (child && counter_.Count(*child) == 0) continue;

            for (const auto* attr : named) names_.push_back({&attr->first, &attr->second, k});
            PathState entry;
            entry.position = Read(g, "position", k, Value::V({})).v;
            entry.rotation = Read(g, "rotation", k, Value::R(Rot{})).r;
            entry.scale = Read(g, "scale", k, Value::V({1, 1, 1})).v;
            entry.opacity = Read(g, "opacity", k, Value::F(1)).f;
            entry.visible = Read(g, "visible", k, Value::B(true)).b();
            entry.id = EntryIdFn(g, k);
            const Column* basis = FindColumn(g, "#basis");
            const Rot localBasis = basis ? basis->Get(k).r : entry.rotation;

            if (child || parent) {
                entry.rotation = ScaleAxes(localBasis, entry.scale);
                entry.scale = {1, 1, 1};
            }
            if (parent) {
                entry.position = parent->position + parent->rotation * entry.position;
                entry.rotation = parent->rotation * entry.rotation;
                entry.opacity = parent->opacity * entry.opacity;
                entry.visible = parent->visible && entry.visible;
                entry.id = Compose(parent->id, entry.id);
            }

            if (child) {
                Visit(*child, &entry);
            } else if (parent) {
                const Rot linear = entry.rotation;
                const bool split = SplitAxes(linear, entry.rotation, entry.scale);
                if (!split) entry.rotation = Rot{};
                WriteLeaf(g, k, entry, split ? nullptr : &linear);
            } else {
                WriteLeaf(g, k, entry, basis ? &localBasis : nullptr);
            }
            names_.resize(outerNames);
        }
    }

    void WriteLeaf(const Geometry& g, size_t k, const PathState& entry, const Rot* basis)
    {
        auto& attrs = flat_.attrs;
        attrs.at("position").v[row_] = entry.position;
        attrs.at("rotation").r[row_] = entry.rotation;
        attrs.at("scale").v[row_] = entry.scale;
        attrs.at("opacity").f[row_] = entry.opacity;
        attrs.at("visible").i[row_] = entry.visible;
        for (const char* name : {"source", "weight", "q", "s"})
            if (const Column* col = FindColumn(g, name)) attrs.at(name).Set(row_, col->Get(k));

        if (basis && !basis_) basis_ = &attrs.emplace("#basis", attrs.at("rotation")).first->second;
        if (basis_) basis_->r[row_] = basis ? *basis : entry.rotation;

        for (auto it = names_.rbegin(); it != names_.rend(); ++it) {
            NamedOutput& out = namedOutputs_[*it->name];
            if (out.nextRow > row_) continue;  // a nearer entry already wrote this attribute
            if (!out.column) {
                Column col;
                col.type = it->column->type;
                col.Resize(flat_.count, Value{});
                out.column = &attrs.emplace(*it->name, std::move(col)).first->second;
            }
            out.column->Set(row_, it->column->Get(it->index));
            out.nextRow = row_ + 1;
        }
        flat_.id[row_] = PathId(entry.id);
        flat_.idfn[row_] = entry.id;
        ++row_;
    }

    Geometry flat_;
    LeafCounter& counter_;
    size_t row_ = 0;
    Column* basis_ = nullptr;
    std::vector<NamedValue> names_;
    std::map<std::string, NamedOutput> namedOutputs_;
};

}  // namespace

IdFn IdFnOf(uint64_t u)
{
    static const uint64_t salt = HashStr("dx5.path.a");
    const uint64_t a = dxg::MixId(u, salt) | 1;
    return {a, u - a * kPathSeed, 1};
}

IdFn Compose(const IdFn& outer, const IdFn& inner)
{
    return {outer.a * inner.a, outer.a * inner.b + outer.b, outer.n + inner.n};
}

uint64_t PathId(const IdFn& f)
{
    const uint64_t id = f.a * kPathSeed + f.b;
    return f.n <= 1 ? id : Mix64(id);
}

IdFn EntryIdFn(const Geometry& g, size_t k)
{
    return g.idfn.empty() || g.idfn[k].n == 0 ? IdFnOf(g.id[k]) : g.idfn[k];
}

size_t LeafCount(const Geometry& g, size_t cap)
{
    return LeafCounter(cap).Count(g);
}

Geometry FlattenLeaves(const Geometry& g, size_t cap, bool* cut)
{
    LeafCounter counter(cap);
    const size_t leaves = counter.Count(g);
    if (cut) *cut = leaves > cap;
    const size_t count = std::min(leaves, cap);
    const bool oneLevel = std::none_of(g.child.begin(), g.child.end(), [](int32_t k) { return k >= 0; });
    return oneLevel ? FlattenLevel(g, count) : Flattener(count, counter).Run(g);
}

}  // namespace dx5
