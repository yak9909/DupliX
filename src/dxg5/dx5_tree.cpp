// DupliX 2 (design v5, 20): path IDs and flattening shared geometry.
#include "dxg5/tree.h"
#include "dxg5/xform.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <set>
#include <unordered_map>
#include <unordered_set>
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

bool HasChildren(const Geometry& g)
{
    const size_t count = std::min(g.count, g.child.size());
    for (size_t k = 0; k < count; ++k)
        if (ChildAt(g, k)) return true;
    return false;
}

class LeafCounter {
public:
    explicit LeafCounter(size_t cap, std::string stop = {})
        : limit_(cap == std::numeric_limits<size_t>::max() ? cap : cap + 1), stop_(std::move(stop)) {}

    bool StopsAt(const Geometry& g) const { return !stop_.empty() && g.level == stop_; }

    size_t Count(const Geometry& g)
    {
        if (g.child.empty() || StopsAt(g)) return std::min(g.count, limit_);
        auto cached = counts_.find(&g);
        if (cached != counts_.end()) return cached->second;

        size_t count = 0;
        for (size_t k = 0; k < g.count && count < limit_; ++k) {
            const GeoPtr& child = ChildAt(g, k);
            count += std::min(child ? Count(*child) : size_t{1}, limit_ - count);
        }
        counts_.emplace(&g, count);
        return count;
    }

private:
    size_t limit_;
    std::string stop_;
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

// source, weight, q, s: the value set last along the path wins (its execution number, "#ord:<name>")
const char* const kOrdered[4] = {"source", "weight", "q", "s"};

struct PathState {
    Vec3 position;
    Rot rotation;
    Vec3 scale{1, 1, 1};
    double opacity = 1;
    bool visible = true;
    IdFn id;
    int64_t ord[4] = {0, 0, 0, 0};  // 0: nobody set it on the path so far
    Value ordered[4];
};

bool IsOrdColumn(const std::string& name)
{
    return name.rfind("#ord:", 0) == 0;
}

int32_t SubIndex(Geometry& g, const GeoPtr& sub, std::unordered_map<const Geometry*, int32_t>& indices)
{
    const auto [it, inserted] = indices.emplace(sub.get(), static_cast<int32_t>(g.subs.size()));
    if (inserted) g.subs.push_back(sub);
    return it->second;
}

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
        copy(out.x, col.x);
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
        flat_.level = g.level;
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
            if (!FindBuiltin(attr.first) && attr.first != "#basis" && attr.first != "#L" && !IsOrdColumn(attr.first))
                named.push_back(&attr);

        const size_t outerNames = names_.size();
        const bool stop = counter_.StopsAt(g);
        for (size_t k = 0; k < g.count && row_ < flat_.count; ++k) {
            const GeoPtr& sub = ChildAt(g, k);
            const Geometry* child = stop ? nullptr : sub.get();
            if (child && counter_.Count(*child) == 0) continue;

            for (const auto* attr : named) names_.push_back({&attr->first, &attr->second, k});
            PathState entry;
            entry.position = Read(g, "position", k, Value::V({})).v;
            entry.rotation = Read(g, "rotation", k, Value::R(Rot{})).r;
            entry.scale = Read(g, "scale", k, Value::V({1, 1, 1})).v;
            entry.opacity = Read(g, "opacity", k, Value::F(1)).f;
            entry.visible = Read(g, "visible", k, Value::B(true)).b();
            entry.id = EntryIdFn(g, k);
            if (parent)
                for (int a = 0; a < 4; ++a) entry.ord[a] = parent->ord[a], entry.ordered[a] = parent->ordered[a];
            for (int a = 0; a < 4; ++a) {
                const Column* ord = FindColumn(g, (std::string("#ord:") + kOrdered[a]).c_str());
                const int64_t o = ord ? AsInt(ord->Get(k)) : 0;
                if (o > entry.ord[a]) entry.ord[a] = o, entry.ordered[a] = Read(g, kOrdered[a], k, Value{});
            }
            const Column* basis = FindColumn(g, "#basis");
            const Rot localBasis = basis ? basis->Get(k).r : entry.rotation;

            if (child || parent) {
                const Mat4 m = EntryTransform(g, k);
                for (int i = 0; i < 9; ++i) entry.rotation.m[i] = m.m[(i / 3) * 4 + i % 3];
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
            } else {
                if (stop && sub) {
                    if (flat_.child.empty()) flat_.child.assign(flat_.count, -1);
                    flat_.child[row_] = SubIndex(flat_, sub, subs_);
                }
                if (parent) {
                    const Rot linear = entry.rotation;
                    const bool split = SplitAxes(linear, entry.rotation, entry.scale);
                    if (!split) entry.rotation = Rot{};
                    WriteLeaf(g, k, entry, split ? nullptr : &linear);
                } else {
                    WriteLeaf(g, k, entry, basis ? &localBasis : nullptr);
                    if (const Column* l = FindColumn(g, "#L")) {
                        auto it = flat_.attrs.find("#L");
                        if (it == flat_.attrs.end())
                            it = flat_.attrs.emplace("#L", MakeColumn(Type::Rotation, flat_.count, Value::R(Rot{}))).first;
                        it->second.Set(row_ - 1, l->Get(k));
                    }
                }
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
        (void)g, (void)k;
        // set later wins; unset: source unset, weight 1, q and s the leaves' own order (design v5 20.3.2)
        const double last = flat_.count > 1 ? static_cast<double>(flat_.count - 1) : 1.0;
        const Value unset[4] = {Value::I(kSourceUnset), Value::F(1), Value::F(static_cast<double>(row_) / last),
                                Value::I(static_cast<int64_t>(row_))};
        for (int a = 0; a < 4; ++a) {
            attrs.at(kOrdered[a]).Set(row_, entry.ord[a] ? entry.ordered[a] : unset[a]);
            if (!entry.ord[a]) continue;
            const std::string name = std::string("#ord:") + kOrdered[a];
            auto it = attrs.find(name);
            if (it == attrs.end()) it = attrs.emplace(name, MakeColumn(Type::Int, flat_.count, Value::I(0))).first;
            it->second.i[row_] = entry.ord[a];
        }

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
    std::unordered_map<const Geometry*, int32_t> subs_;
};

GeoPtr PlaceIn(const GeoPtr& tmpl, const GeoPtr& x, std::unordered_map<const Geometry*, GeoPtr>& placed)
{
    if (!tmpl || tmpl->count == 0) return tmpl;
    const auto cached = placed.find(tmpl.get());
    if (cached != placed.end()) return cached->second;

    auto out = std::make_shared<Geometry>(*tmpl);
    out->child.resize(out->count, -1);
    int32_t newChild = -1;
    for (size_t k = 0; k < out->count; ++k) {
        if (const GeoPtr& child = ChildAt(*tmpl, k)) {
            out->subs[out->child[k]] = PlaceIn(child, x, placed);
        } else {
            if (newChild < 0) {
                newChild = static_cast<int32_t>(out->subs.size());
                out->subs.push_back(x);
            }
            out->child[k] = newChild;
        }
    }
    placed.emplace(tmpl.get(), out);
    return out;
}

GeoPtr FlattenFrom(const GeoPtr& g, const std::string& outer, LeafCounter& counter,
                   std::unordered_map<const Geometry*, GeoPtr>& collapsed)
{
    const auto cached = collapsed.find(g.get());
    if (cached != collapsed.end()) return cached->second;
    GeoPtr out = g;
    if (outer.empty() || g->level == outer) {
        if (!counter.StopsAt(*g) && HasChildren(*g))
            out = std::make_shared<Geometry>(Flattener(counter.Count(*g), counter).Run(*g));
    } else if (!counter.StopsAt(*g)) {
        std::shared_ptr<Geometry> copy;
        for (size_t i = 0; i < g->subs.size(); ++i) {
            const GeoPtr& sub = g->subs[i];
            if (!sub) continue;
            const GeoPtr flat = FlattenFrom(sub, outer, counter, collapsed);
            if (flat == sub) continue;
            if (!copy) copy = std::make_shared<Geometry>(*g);
            copy->subs[i] = flat;
        }
        if (copy) out = std::move(copy);
    }
    collapsed.emplace(g.get(), out);
    return out;
}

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
    if (k < g.idfn.size() && g.idfn[k].n != 0) return g.idfn[k];
    return IdFnOf(k < g.id.size() ? g.id[k] : 0);
}

const GeoPtr& ChildAt(const Geometry& g, size_t k)
{
    static const GeoPtr none;
    if (k >= g.count || k >= g.child.size()) return none;
    const int32_t i = g.child[k];
    return i >= 0 && static_cast<size_t>(i) < g.subs.size() ? g.subs[i] : none;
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
    return HasChildren(g) ? Flattener(count, counter).Run(g) : FlattenLevel(g, count);
}

GeoPtr Place(const GeoPtr& tmpl, const GeoPtr& x)
{
    if (!x) return tmpl;
    std::unordered_map<const Geometry*, GeoPtr> placed;
    return PlaceIn(tmpl, x, placed);
}

GeoPtr Merge(const std::vector<GeoPtr>& in)
{
    size_t count = 0;
    for (const auto& g : in)
        if (g) count += g->count;
    auto out = std::make_shared<Geometry>(MakePoints(count));
    for (const auto& g : in) {
        if (!g || !g->count) continue;
        for (const auto& [name, col] : g->attrs) {
            if (out->attrs.find(name) == out->attrs.end())
                out->attrs.emplace(name, MakeColumn(col.type, count, Value{}));
        }
    }

    std::unordered_map<const Geometry*, int32_t> subs;
    size_t offset = 0;
    for (size_t k = 0; k < in.size(); ++k) {
        const auto& g = in[k];
        if (!g || !g->count) continue;
        if (!offset) out->level = g->level;
        else if (out->level != g->level) out->level.clear();

        const IdFn prefix = k == 0 ? IdFn{} : IdFnOf(dxg::MixId(HashStr("dx5.merge"), k));
        if ((k != 0 || !g->idfn.empty()) && out->idfn.empty()) out->idfn.resize(count);
        for (size_t i = 0; i < g->count; ++i) {
            const size_t row = offset + i;
            const IdFn id = Compose(prefix, EntryIdFn(*g, i));
            out->id[row] = k == 0 && i < g->id.size() ? g->id[i] : PathId(id);
            if (!out->idfn.empty()) out->idfn[row] = id;
            if (const GeoPtr& child = ChildAt(*g, i)) {
                if (out->child.empty()) out->child.assign(count, -1);
                out->child[row] = SubIndex(*out, child, subs);
            }
        }
        for (auto& [name, col] : out->attrs) {
            auto src = g->attrs.find(name);
            if (src == g->attrs.end() && name == "#basis") src = g->attrs.find("rotation");
            if (src == g->attrs.end() || !src->second.size()) continue;
            for (size_t i = 0; i < g->count; ++i) col.Set(offset + i, src->second.Get(i));
        }
        offset += g->count;
    }
    return out;
}

GeoPtr FlattenSpan(const GeoPtr& g, const std::string& outer, const std::string& inner)
{
    if (!g || outer == "leaves") return g;
    LeafCounter counter(std::numeric_limits<size_t>::max(), inner == "leaves" ? "" : inner);
    std::unordered_map<const Geometry*, GeoPtr> collapsed;
    return FlattenFrom(g, outer, counter, collapsed);
}

// ---- levels (design v5 20.4) ----

namespace {

bool StartsWith(const std::string& s, const char* prefix)
{
    return s.rfind(prefix, 0) == 0;
}

// a named attribute (looked up outward); the built-ins and the transform's own columns are not
bool IsNamed(const std::string& name)
{
    return !FindBuiltin(name) && name != "#basis" && name != "#L" && !IsOrdColumn(name) && !IsViewOnlyName(name);
}

void CollectLevels(const Geometry& g, std::set<std::string>& out, std::unordered_set<const Geometry*>& seen)
{
    if (!seen.insert(&g).second) return;
    if (!g.level.empty()) out.insert(g.level);
    for (size_t k = 0; k < g.count; ++k)
        if (const GeoPtr& c = ChildAt(g, k)) CollectLevels(*c, out, seen);
}

// the level string `ref` names in g ("" if none)
std::string ConcreteLevel(const Geometry& g, const std::string& ref, std::string* why)
{
    std::set<std::string> levels;
    std::unordered_set<const Geometry*> seen;
    CollectLevels(g, levels, seen);
    if (levels.count(ref)) return ref;
    std::vector<std::string> inner;  // a group's call key names its one level
    for (const std::string& l : levels)
        if (l.size() > ref.size() + 1 && l.compare(0, ref.size() + 1, ref + "/") == 0) inner.push_back(l);
    if (inner.size() == 1) return inner[0];
    if (why) *why = inner.empty() ? "On: target not found" : "On: " + ref + " makes more than one level (" + inner[0] + ", ...)";
    return "";
}

bool IsTarget(const Geometry& g, size_t k, const std::string& level)
{
    return level == "leaves" ? !ChildAt(g, k) : g.level == level;
}

void CollectPaths(const Geometry& g, const std::string& level, size_t cap, std::vector<PathStep>& path, ViewPaths& out)
{
    for (size_t k = 0; k < g.count && out.size() < cap; ++k) {
        path.push_back({&g, static_cast<uint32_t>(k)});
        if (IsTarget(g, k, level)) out.push_back(path);
        else if (const GeoPtr& c = ChildAt(g, k)) CollectPaths(*c, level, cap, path, out);
        path.pop_back();
    }
}

Value DefaultOf(const std::string& name, Type type)
{
    if (const BuiltinAttr* b = FindBuiltin(name)) return b->dflt;
    if (name == "#L") return Value::R(Rot{});
    Value v;
    v.type = type;
    return v;
}

// the column `name` of g, made (filled with its default) if g has none
Column& ColumnFor(Geometry& g, const std::string& name, Type type)
{
    auto it = g.attrs.find(name);
    if (it != g.attrs.end()) return it->second;
    if (name == "#basis") {
        auto rot = g.attrs.find("rotation");
        if (rot != g.attrs.end()) return g.attrs.emplace(name, rot->second).first->second;
    }
    return g.attrs.emplace(name, MakeColumn(type, g.count, DefaultOf(name, type))).first->second;
}

bool SameValue(const Value& a, const Value& b)
{
    if (a.type != b.type) return false;
    switch (a.type) {
    case Type::Float: return a.f == b.f;
    case Type::Int:
    case Type::Bool: return a.i == b.i;
    case Type::Vector: return a.v.x == b.v.x && a.v.y == b.v.y && a.v.z == b.v.z;
    case Type::Rotation: return std::equal(a.r.m, a.r.m + 9, b.r.m);
    case Type::Xform: return std::equal(a.x, a.x + 16, b.x);
    default: return true;
    }
}

class LevelWriter {
public:
    LevelWriter(const LevelView& v, const Geometry& modified, const std::vector<char>* keep)
        : v_(v), modified_(modified), keep_(keep) {}

    GeoPtr Rebuild(const GeoPtr& g)
    {
        std::shared_ptr<Geometry> out;
        std::vector<char> keepHere;
        auto ensure = [&] {
            if (out) return;
            out = std::make_shared<Geometry>(*g);
            out->viewPaths.reset();
            keepHere.assign(out->count, 1);
        };
        for (size_t k = 0; k < g->count; ++k) {
            if (IsTarget(*g, k, v_.level)) {
                if (row_ >= modified_.count) continue;  // past the view's cap: left as it was
                ensure();
                WriteRow(*g, *out, k);
                if (keep_ && row_ < keep_->size()) keepHere[k] = (*keep_)[row_];
                ++row_;
            } else if (const GeoPtr& child = ChildAt(*g, k)) {
                const size_t before = row_;
                const GeoPtr rebuilt = Rebuild(child);
                if (row_ == before) continue;  // nothing of this path was viewed: stays shared
                ensure();
                if (out->child.size() < out->count) out->child.resize(out->count, -1);
                out->child[k] = static_cast<int32_t>(out->subs.size());  // this path's own copy
                out->subs.push_back(rebuilt);
            }
        }
        if (!out) return g;
        if (std::find(keepHere.begin(), keepHere.end(), 0) != keepHere.end()) out->Filter(keepHere);
        return out;
    }

private:
    void WriteRow(const Geometry& from, Geometry& out, size_t k)
    {
        const Geometry& flat = *v_.flat;
        for (const auto& [name, col] : modified_.attrs) {
            if (IsViewOnlyName(name) || col.size() != modified_.count) continue;
            const Value value = col.Get(row_);
            if (!from.attrs.count(name) &&
                std::find(v_.outward.begin(), v_.outward.end(), name) != v_.outward.end()) {
                // read from outside: written only when the operation changed it
                auto seen = flat.attrs.find(name);
                if (seen != flat.attrs.end() && SameValue(seen->second.Get(row_), value)) continue;
            }
            ColumnFor(out, name, col.type).Set(k, value);
        }
    }

    const LevelView& v_;
    const Geometry& modified_;
    const std::vector<char>* keep_;
    size_t row_ = 0;
};

}  // namespace

bool IsViewOnlyName(const std::string& name)
{
    return name == kParentWorld || StartsWith(name, "parent.") || StartsWith(name, "world.");
}

bool ResolveLevel(const Geometry& g, const std::string& ref, std::string* why)
{
    if (ref.empty() || ref == "leaves") return true;
    return !ConcreteLevel(g, ref, why).empty();
}

LevelView ViewLevel(const GeoPtr& g, const std::string& ref, size_t cap)
{
    LevelView v;
    v.flat = g;
    if (!g || ref.empty()) return v;
    v.level = ref == "leaves" ? ref : ConcreteLevel(*g, ref, nullptr);
    if (v.level.empty()) return v;                             // unresolved: the caller warns
    if (v.level == "leaves" ? !HasChildren(*g) : g->level == v.level) return v;  // the outermost level itself

    auto paths = std::make_shared<ViewPaths>();
    std::vector<PathStep> path;
    CollectPaths(*g, v.level, cap, path, *paths);
    const size_t n = paths->size();

    auto flat = std::make_shared<Geometry>();
    flat->count = n;
    flat->level = v.level;
    flat->id.resize(n);
    flat->idfn.resize(n);
    for (const BuiltinAttr& b : BuiltinAttrs()) flat->attrs.emplace(b.name, MakeColumn(b.type, n, b.dflt));
    Column& parentWorld = flat->attrs.emplace(kParentWorld, MakeColumn(Type::Xform, n, Value::X(Mat4{}))).first->second;
    std::set<std::string> outward;
    for (size_t r = 0; r < n; ++r) {
        const std::vector<PathStep>& p = (*paths)[r];
        const Geometry& own = *p.back().geo;
        const size_t k = p.back().entry;
        for (const auto& [name, col] : own.attrs) ColumnFor(*flat, name, col.type).Set(r, col.Get(k));
        if (!own.attrs.count("#basis") && flat->attrs.count("#basis"))
            flat->attrs.at("#basis").Set(r, flat->attrs.at("rotation").Get(r));

        // outward: the nearest outer entry that has the name
        std::set<std::string> found;
        for (const auto& [name, col] : own.attrs) found.insert(name);
        IdFn id;
        Mat4 world;
        for (size_t i = 0; i + 1 < p.size(); ++i) world = Mul(world, EntryTransform(*p[i].geo, p[i].entry));
        for (size_t i = p.size(); i-- > 0;) {
            id = i + 1 == p.size() ? EntryIdFn(*p[i].geo, p[i].entry) : Compose(EntryIdFn(*p[i].geo, p[i].entry), id);
            if (i + 1 == p.size()) continue;
            const Geometry& outer = *p[i].geo;
            for (const auto& [name, col] : outer.attrs) {
                if (i + 2 == p.size() && name[0] != '#') ColumnFor(*flat, "parent." + name, col.type).Set(r, col.Get(p[i].entry));
                if (!IsNamed(name) || !found.insert(name).second) continue;
                ColumnFor(*flat, name, col.type).Set(r, col.Get(p[i].entry));
                outward.insert(name);
            }
        }
        parentWorld.Set(r, Value::X(world));
        flat->idfn[r] = id;
        flat->id[r] = PathId(id);
    }
    // a column only some rows have: the others keep its default (a #basis: their rotation)
    if (auto basis = flat->attrs.find("#basis"); basis != flat->attrs.end())
        for (size_t r = 0; r < n; ++r)
            if (!(*paths)[r].back().geo->attrs.count("#basis")) basis->second.Set(r, flat->attrs.at("rotation").Get(r));
    flat->viewPaths = paths;
    v.outward.assign(outward.begin(), outward.end());
    v.paths = paths;
    v.flat = flat;
    v.whole = false;
    return v;
}

GeoPtr WriteLevel(const GeoPtr& g, const LevelView& v, const Geometry& modified, const std::vector<char>* keep)
{
    if (v.whole) {
        auto out = std::make_shared<Geometry>(modified);
        for (auto it = out->attrs.begin(); it != out->attrs.end();)
            it = IsViewOnlyName(it->first) ? out->attrs.erase(it) : std::next(it);
        if (keep) out->Filter(*keep);
        return out;
    }
    return LevelWriter(v, modified, keep).Rebuild(g);
}

std::string LevelName(const Geometry& g, const std::string& ref)
{
    if (ref == "leaves") return ref;
    return ConcreteLevel(g, ref, nullptr);
}

namespace {

// ctx's paths (a tree's own outermost level: each row is its own one-step path)
ViewPaths PathsOf(const Geometry& ctx)
{
    if (ctx.viewPaths && ctx.viewPaths->size() == ctx.count) return *ctx.viewPaths;
    ViewPaths p(ctx.count);
    for (size_t k = 0; k < ctx.count; ++k) p[k] = {{&ctx, static_cast<uint32_t>(k)}};
    return p;
}

bool AtLevel(const PathStep& s, const std::string& level)
{
    return level == "leaves" ? !ChildAt(*s.geo, s.entry) : s.geo->level == level;
}

// the outermost step of the path at `level` (-1 if none)
int StepAt(const std::vector<PathStep>& p, const std::string& level)
{
    if (level.empty()) return -1;
    for (size_t i = 0; i < p.size(); ++i)
        if (AtLevel(p[i], level)) return static_cast<int>(i);
    return -1;
}

// how many entries of the range end below entry k of g (the range ends at `inner`, or at a leaf)
class RangeCounter {
public:
    explicit RangeCounter(std::string inner) : inner_(std::move(inner)) {}
    int64_t Entry(const Geometry& g, size_t k)
    {
        const GeoPtr& c = ChildAt(g, k);
        if (!c || AtLevel({&g, static_cast<uint32_t>(k)}, inner_)) return 1;
        return Total(*c);
    }
    int64_t Total(const Geometry& g)
    {
        auto it = memo_.find(&g);
        if (it != memo_.end()) return it->second;
        int64_t n = 0;
        for (size_t k = 0; k < g.count; ++k) n += Entry(g, k);
        memo_[&g] = n;
        return n;
    }

private:
    std::string inner_;
    std::unordered_map<const Geometry*, int64_t> memo_;
};

}  // namespace

std::vector<size_t> SiblingGroups(const Geometry& ctx)
{
    const ViewPaths paths = PathsOf(ctx);
    std::map<std::vector<std::pair<const Geometry*, uint32_t>>, size_t> groups;
    std::vector<size_t> out(ctx.count);
    for (size_t r = 0; r < ctx.count; ++r) {
        std::vector<std::pair<const Geometry*, uint32_t>> parent;
        for (size_t i = 0; i + 1 < paths[r].size(); ++i) parent.push_back({paths[r][i].geo, paths[r][i].entry});
        out[r] = groups.emplace(parent, groups.size()).first->second;
    }
    return out;
}

Numbering NumberRows(const Geometry& ctx, NumberScope scope, const std::string& ref)
{
    const size_t n = ctx.count;
    Numbering out;
    out.index.assign(n, 0);
    out.count.assign(n, 1);
    if (scope == NumberScope::Whole) {
        for (size_t r = 0; r < n; ++r) out.index[r] = static_cast<int64_t>(r), out.count[r] = static_cast<int64_t>(n);
        return out;
    }
    if (scope == NumberScope::WithinParent) {
        const std::vector<size_t> group = SiblingGroups(ctx);
        std::vector<int64_t> seen(n, 0);
        for (size_t r = 0; r < n; ++r) out.index[r] = seen[group[r]]++;
        for (size_t r = 0; r < n; ++r) out.count[r] = seen[group[r]];
        return out;
    }
    const ViewPaths paths = PathsOf(ctx);
    if (!n) return out;
    const Geometry& root = *paths[0][0].geo;
    if (scope == NumberScope::Level) {
        const std::string level = LevelName(root, ref);
        for (size_t r = 0; r < n; ++r) {
            const int i = StepAt(paths[r], level);
            if (i < 0) continue;
            out.index[r] = paths[r][i].entry;
            out.count[r] = static_cast<int64_t>(paths[r][i].geo->count);
        }
        return out;
    }
    // Levels: K1..K2 counted as one (flatten order of the range)
    const size_t dots = ref.find("..");
    const std::string outer = LevelName(root, dots == std::string::npos ? ref : ref.substr(0, dots));
    const std::string inner = dots == std::string::npos ? std::string() : LevelName(root, ref.substr(dots + 2));
    RangeCounter counter(inner);
    for (size_t r = 0; r < n; ++r) {
        const std::vector<PathStep>& p = paths[r];
        int start = StepAt(p, outer), end = StepAt(p, inner);
        if (start < 0 && end < 0) continue;
        if (start < 0) start = end;  // a missing level counts as one
        if (end < start) end = static_cast<int>(p.size()) - 1;
        int64_t index = 0;
        for (int i = start; i <= end; ++i)
            for (uint32_t j = 0; j < p[i].entry; ++j) index += i == end ? 1 : counter.Entry(*p[i].geo, j);
        out.index[r] = index;
        out.count[r] = counter.Total(*p[start].geo);
    }
    return out;
}

Column WorldColumn(const Geometry& ctx, int which)
{
    static const char* own[3] = {"position", "rotation", "scale"};
    const size_t n = ctx.count;
    auto pw = ctx.attrs.find(kParentWorld);
    if (pw == ctx.attrs.end() || pw->second.size() != n) {
        auto it = ctx.attrs.find(own[which]);
        if (it != ctx.attrs.end() && it->second.size() == n) return it->second;
        const BuiltinAttr* b = FindBuiltin(own[which]);
        return MakeColumn(b->type, n, b->dflt);
    }
    Column c = MakeColumn(which == 1 ? Type::Rotation : Type::Vector, n, which == 1 ? Value::R(Rot{}) : Value::V({}));
    for (size_t k = 0; k < n; ++k) {
        const Mat4 w = Mul(AsXform(pw->second.Get(k)), EntryTransform(ctx, k));
        if (which == 0) {
            c.v[k] = {w.m[3], w.m[7], w.m[11]};
            continue;
        }
        const Trsl t = Decompose(w);
        if (which == 1) c.r[k] = t.rotation;
        else c.v[k] = t.scale;
    }
    return c;
}

}  // namespace dx5
