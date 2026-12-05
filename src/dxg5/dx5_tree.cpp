// DupliX 2 (design v5, 20): path IDs and flattening shared geometry.
#include "dxg5/tree.h"
#include "dxg5/xform.h"

#include <algorithm>
#include <cmath>
#include <functional>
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

// g's own level or one flatten collapsed into it (entries a merge gave their own levels: AnswersTo)
bool HasAlias(const Geometry& g, const std::string& level)
{
    return !level.empty() && (g.level == level || std::find(g.aliases.begin(), g.aliases.end(), level) != g.aliases.end());
}

// every level g's entries answer to
void AddLevels(const Geometry& g, std::set<std::string>& out)
{
    if (!g.level.empty()) out.insert(g.level);
    for (const std::string& a : g.aliases) out.insert(a);
    for (const auto& set : g.levelSets)
        for (const std::string& l : set) out.insert(l);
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

    bool StopsAt(const Geometry& g) const { return HasAlias(g, stop_); }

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

// dst[r] = src[k]: copy matrices directly, including #basis and the residual #L.
void CopyCell(Column& dst, size_t r, const Column& src, size_t k)
{
    const size_t n = src.size();
    if (!n) return;
    if (k >= n) k = n - 1;
    if (dst.type == src.type) {
        switch (dst.type) {
        case Type::Float: dst.f[r] = src.f[k]; return;
        case Type::Int:
        case Type::Bool: dst.i[r] = src.i[k]; return;
        case Type::Vector: dst.v[r] = src.v[k]; return;
        case Type::Rotation: dst.r[r] = src.r[k]; return;
        case Type::Xform: dst.x[r] = src.x[k]; return;
        default: break;
        }
    }
    dst.Set(r, src.Get(k));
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

// source and weight: the value set last along the path wins (its execution number, "#ord:<name>")
constexpr const char* kOrdered[] = {"source", "weight"};
constexpr int kOrderedCount = sizeof(kOrdered) / sizeof(kOrdered[0]);

struct PathState {
    Vec3 position;
    Rot rotation;
    Vec3 scale{1, 1, 1};
    double opacity = 1;
    bool visible = true;
    IdFn id;
    int64_t ord[kOrderedCount] = {};  // 0: nobody set it on the path so far
    Value ordered[kOrderedCount];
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
    flat.aliases = g.aliases;
    flat.levelSets = g.levelSets;
    if (!g.entryLevel.empty()) flat.entryLevel.assign(g.entryLevel.begin(), g.entryLevel.begin() + std::min(count, g.entryLevel.size()));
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
        // a level: ref to any collapsed level names the result (design v5 20.4.1)
        levels_.erase(flat_.level);
        flat_.aliases.assign(levels_.begin(), levels_.end());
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
        AddLevels(g, levels_);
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
            if (const Column* rotation = FindColumn(g, "rotation")) entry.rotation = rotation->RotationMatrix(k);
            entry.scale = Read(g, "scale", k, Value::V({1, 1, 1})).v;
            entry.opacity = Read(g, "opacity", k, Value::F(1)).f;
            entry.visible = Read(g, "visible", k, Value::B(true)).b();
            entry.id = EntryIdFn(g, k);
            if (parent)
                for (int a = 0; a < kOrderedCount; ++a) entry.ord[a] = parent->ord[a], entry.ordered[a] = parent->ordered[a];
            for (int a = 0; a < kOrderedCount; ++a) {
                const Column* ord = FindColumn(g, (std::string("#ord:") + kOrdered[a]).c_str());
                const int64_t o = ord ? AsInt(ord->Get(k)) : 0;
                if (o > entry.ord[a]) entry.ord[a] = o, entry.ordered[a] = Read(g, kOrdered[a], k, Value{});
            }
            const Column* basis = FindColumn(g, "#basis");
            const Rot localBasis = basis ? basis->RotationMatrix(k) : entry.rotation;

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
                            it = flat_.attrs.emplace("#L", MakeColumn(Type::Rotation, flat_.count, Value::R(Quat{}))).first;
                        it->second.r[row_ - 1] = l->RotationMatrix(k);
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
        const Value unset[kOrderedCount] = {Value::I(kSourceUnset), Value::F(1)};
        for (int a = 0; a < kOrderedCount; ++a) {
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
            CopyCell(*out.column, row_, *it->column, it->index);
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
    std::set<std::string> levels_;  // the levels collapsed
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
                   std::unordered_map<const Geometry*, GeoPtr>& collapsed, size_t cap, bool* cut)
{
    const auto cached = collapsed.find(g.get());
    if (cached != collapsed.end()) return cached->second;
    GeoPtr out = g;
    if (outer.empty() || HasAlias(*g, outer)) {
        if (!counter.StopsAt(*g) && HasChildren(*g))
        {
            const size_t rows = counter.Count(*g);
            if (rows > cap && cut) *cut = true;
            out = std::make_shared<Geometry>(Flattener(std::min(rows, cap), counter).Run(*g));
        }
    } else if (!counter.StopsAt(*g)) {
        std::shared_ptr<Geometry> copy;
        for (size_t i = 0; i < g->subs.size(); ++i) {
            const GeoPtr& sub = g->subs[i];
            if (!sub) continue;
            const GeoPtr flat = FlattenFrom(sub, outer, counter, collapsed, cap, cut);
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

GeoPtr Merge(const std::vector<GeoPtr>& in, const std::string& level)
{
    size_t count = 0;
    for (const auto& g : in)
        if (g) count += g->count;
    auto out = std::make_shared<Geometry>(MakePoints(count));
    for (const auto& g : in) {
        if (!g || !g->count) continue;
        for (const auto& [name, col] : g->attrs) {
            if (out->attrs.find(name) == out->attrs.end()) {
                const BuiltinAttr* b = FindBuiltin(name);  // pick: only some inputs have it (the others: none)
                out->attrs.emplace(name, MakeColumn(col.type, count, b ? b->dflt : Value{}));
            }
        }
    }

    // the levels: one for all when the inputs agree, else each entry keeps its own (design v5 20.4.1)
    bool uniform = true;
    const Geometry* first = nullptr;
    for (const auto& g : in) {
        if (!g || !g->count) continue;
        if (!first) first = g.get();
        uniform &= g->entryLevel.empty() && g->level == first->level && g->aliases == first->aliases;
    }
    if (first && uniform) out->level = first->level, out->aliases = first->aliases;
    if (!level.empty()) {
        if (!out->level.empty() && out->level != level) out->aliases.push_back(out->level);
        out->level = level;
    }
    auto setIndex = [&](std::vector<std::string> set) {
        if (!level.empty() && std::find(set.begin(), set.end(), level) == set.end()) set.push_back(level);
        const auto it = std::find(out->levelSets.begin(), out->levelSets.end(), set);
        if (it != out->levelSets.end()) return static_cast<uint32_t>(it - out->levelSets.begin());
        out->levelSets.push_back(std::move(set));
        return static_cast<uint32_t>(out->levelSets.size() - 1);
    };
    if (first && !uniform) out->entryLevel.assign(count, 0);

    std::unordered_map<const Geometry*, int32_t> subs;
    size_t offset = 0;
    for (size_t k = 0; k < in.size(); ++k) {
        const auto& g = in[k];
        if (!g || !g->count) continue;
        if (!uniform) {
            std::vector<std::string> own;
            if (!g->level.empty()) own.push_back(g->level);
            own.insert(own.end(), g->aliases.begin(), g->aliases.end());
            std::vector<uint32_t> map;  // g's level sets in out, including its geometry-wide aliases
            for (auto set : g->levelSets) {
                for (const std::string& tag : own)
                    if (std::find(set.begin(), set.end(), tag) == set.end()) set.push_back(tag);
                map.push_back(setIndex(std::move(set)));
            }
            const uint32_t whole = setIndex(std::move(own));
            for (size_t i = 0; i < g->count; ++i)
                out->entryLevel[offset + i] = i < g->entryLevel.size() && g->entryLevel[i] < map.size() ? map[g->entryLevel[i]] : whole;
        }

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
            // its candidates go with it (a pick written later on the merge's entries chooses among them again)
            const int32_t c = i < g->cand.size() ? g->cand[i] : -1;
            if (c >= 0 && static_cast<size_t>(c) < g->subs.size()) {
                if (out->cand.empty()) out->cand.assign(count, -1);
                out->cand[row] = SubIndex(*out, g->subs[c], subs);
            }
            const int32_t before = i < g->candRow.size() ? g->candRow[i] : -1;
            if (before >= 0 && static_cast<size_t>(before) < g->subs.size()) {
                if (out->candRow.empty()) out->candRow.assign(count, -1);
                out->candRow[row] = SubIndex(*out, g->subs[before], subs);
            }
        }
        for (auto& [name, col] : out->attrs) {
            auto src = g->attrs.find(name);
            if (src == g->attrs.end() && name == "#basis") src = g->attrs.find("rotation");
            if (src == g->attrs.end() || !src->second.size()) continue;
            for (size_t i = 0; i < g->count; ++i) CopyCell(col, offset + i, src->second, i);
        }
        offset += g->count;
    }
    return out;
}

GeoPtr FlattenSpan(const GeoPtr& g, const std::string& outer, const std::string& inner, size_t cap, bool* cut)
{
    if (!g || outer == "leaves") return g;
    LeafCounter counter(cap, inner == "leaves" ? "" : inner);
    std::unordered_map<const Geometry*, GeoPtr> collapsed;
    return FlattenFrom(g, outer, counter, collapsed, cap, cut);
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
    AddLevels(g, out);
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

const GeoPtr& CandidatesAt(const Geometry& g, size_t k)
{
    const int32_t c = k < g.cand.size() ? g.cand[k] : -1;
    if (c >= 0 && static_cast<size_t>(c) < g.subs.size() && g.subs[c]) return g.subs[c];
    return ChildAt(g, k);
}

bool IsTarget(const Geometry& g, size_t k, const LevelView& view)
{
    if (view.from.empty()) return view.level == "leaves" ? !ChildAt(g, k) : AnswersTo(g, k, view.level);
    const GeoPtr& candidates = CandidatesAt(g, k);
    if (!candidates) return false;
    if (HasAlias(*candidates, view.from)) return true;
    if (candidates->entryLevel.empty()) return false;
    for (size_t i = 0; i < candidates->count; ++i)
        if (AnswersTo(*candidates, i, view.from)) return true;
    return false;
}

// The paths to the requested rows in flatten order. Shared subtrees without any target are visited once.
void CollectPaths(const Geometry& g, const LevelView& view, size_t cap, std::vector<PathStep>& path, ViewPaths& out,
                  bool* cut, std::unordered_set<const Geometry*>& unmatched)
{
    if (unmatched.count(&g)) return;
    const size_t before = out.size();
    for (size_t k = 0; k < g.count; ++k) {
        if (out.size() >= cap) {
            *cut = true;
            return;
        }
        path.push_back({&g, static_cast<uint32_t>(k)});
        if (IsTarget(g, k, view)) out.push_back(path);
        else if (const GeoPtr& c = ChildAt(g, k)) CollectPaths(*c, view, cap, path, out, cut, unmatched);
        path.pop_back();
    }
    if (!*cut && out.size() == before) unmatched.insert(&g);
}

Value DefaultOf(const std::string& name, Type type)
{
    if (const BuiltinAttr* b = FindBuiltin(name)) return b->dflt;
    if (name == "#L") return Value::R(Quat{});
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
    case Type::Rotation: return SameRotation(a.q, b.q, 1e-12);
    case Type::Xform: return std::equal(a.x, a.x + 16, b.x);
    default: return true;
    }
}

class LevelWriter {
public:
    // onRow(out, k, row): after row `row` of the view is written into entry k of `out` (WritePick remakes its content)
    using OnRow = std::function<void(Geometry&, size_t, size_t)>;
    LevelWriter(const LevelView& v, const Geometry& modified, const std::vector<char>* keep, const std::string& wrote,
                OnRow onRow = {})
        : v_(v), modified_(modified), keep_(keep), wrote_(wrote), onRow_(std::move(onRow)) {}

    GeoPtr Rebuild(const GeoPtr& g)
    {
        if (unmatched_.count(g.get())) return g;
        const size_t beforeRows = row_;
        std::shared_ptr<Geometry> out;
        std::vector<char> keepHere;
        std::vector<Write> plan;
        auto ensure = [&] {
            if (out) return;
            out = std::make_shared<Geometry>(*g);
            out->viewPaths.reset();
            keepHere.assign(out->count, 1);
            plan = Plan(*g, *out);
        };
        for (size_t k = 0; k < g->count; ++k) {
            if (row_ >= modified_.count) break;  // past the view's cap: the rest stays as it was (not walked)
            if (IsTarget(*g, k, v_)) {
                ensure();
                WriteRow(plan, *out, k);
                if (onRow_) onRow_(*out, k, row_);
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
        if (!out) {
            if (row_ == beforeRows && row_ < modified_.count) unmatched_.insert(g.get());
            return g;
        }
        if (std::find(keepHere.begin(), keepHere.end(), 0) != keepHere.end()) out->Filter(keepHere);
        return out;
    }

private:
    struct Write {
        const Column* src;
        Column* dst;         // made on the first changed value when !always
        const Column* seen;  // the view's value (an attribute read from outside)
        const std::string* name;
        bool always;
    };

    // which columns go back to a geometry: its own, the built-in and transform ones, the one the operation wrote,
    // ones the operation made; a named attribute read from an outer level only where the operation changed it
    std::vector<Write> Plan(const Geometry& from, Geometry& out) const
    {
        std::vector<Write> plan;
        const Geometry& flat = *v_.flat;
        for (const auto& [name, col] : modified_.attrs) {
            if (IsViewOnlyName(name) || col.size() != modified_.count) continue;
            auto seen = flat.attrs.find(name);
            const bool always = from.attrs.count(name) || !IsNamed(name) || name == wrote_ || seen == flat.attrs.end();
            const bool outward = std::find(v_.outward.begin(), v_.outward.end(), name) != v_.outward.end();
            if (!always && !outward) continue;  // a column only other rows have: not filled in here
            plan.push_back({&col, always ? &ColumnFor(out, name, col.type) : nullptr, always ? nullptr : &seen->second, &name, always});
        }
        return plan;
    }

    void WriteRow(std::vector<Write>& plan, Geometry& out, size_t k)
    {
        for (Write& w : plan) {
            if (!w.always) {
                if (SameValue(w.seen->Get(row_), w.src->Get(row_))) continue;
                if (!w.dst) w.dst = &ColumnFor(out, *w.name, w.src->type);
            }
            CopyCell(*w.dst, k, *w.src, row_);
        }
    }

    const LevelView& v_;
    const Geometry& modified_;
    const std::vector<char>* keep_;
    const std::string& wrote_;
    OnRow onRow_;
    std::unordered_set<const Geometry*> unmatched_;
    size_t row_ = 0;
};

}  // namespace

bool AnswersTo(const Geometry& g, size_t k, const std::string& level)
{
    if (HasAlias(g, level)) return true;
    if (level.empty()) return false;
    if (!g.entryLevel.empty()) {
        if (k >= g.entryLevel.size() || g.entryLevel[k] >= g.levelSets.size()) return false;
        const auto& set = g.levelSets[g.entryLevel[k]];
        return std::find(set.begin(), set.end(), level) != set.end();
    }
    return false;
}

bool IsViewOnlyName(const std::string& name)
{
    return name == kParentWorld || StartsWith(name, "parent.") || StartsWith(name, "world.");
}

bool ResolveLevel(const Geometry& g, const std::string& ref, std::string* why)
{
    if (ref.empty() || ref == "leaves") return true;
    return !ConcreteLevel(g, ref, why).empty();
}

static LevelView ViewRows(const GeoPtr& g, LevelView v, size_t cap)
{
    auto paths = std::make_shared<ViewPaths>();
    std::vector<PathStep> path;
    std::unordered_set<const Geometry*> unmatched;
    CollectPaths(*g, v, cap, path, *paths, &v.cut, unmatched);
    const size_t n = paths->size();

    auto flat = std::make_shared<Geometry>();
    flat->count = n;
    flat->level = v.level;
    flat->id.resize(n);
    flat->idfn.resize(n);
    for (const BuiltinAttr& b : BuiltinAttrs()) flat->attrs.emplace(b.name, MakeColumn(b.type, n, b.dflt));
    Column& parentWorld = flat->attrs.emplace(kParentWorld, MakeColumn(Type::Xform, n, Value::X(Mat4{}))).first->second;

    // what a row copies depends only on the geometries along its path: worked out once per such path
    struct Copy {
        size_t step;
        const Column* src;
        Column* dst;
    };
    std::map<std::vector<const Geometry*>, std::vector<Copy>> plans;
    std::set<std::string> outward;
    auto planFor = [&](const std::vector<PathStep>& p) -> const std::vector<Copy>& {
        std::vector<const Geometry*> sig;
        for (const PathStep& s : p) sig.push_back(s.geo);
        auto it = plans.find(sig);
        if (it != plans.end()) return it->second;
        std::vector<Copy> copies;
        const size_t last = p.size() - 1;
        const Geometry& own = *p.back().geo;
        std::set<std::string> found;
        for (const auto& [name, col] : own.attrs) {
            copies.push_back({last, &col, &ColumnFor(*flat, name, col.type)});
            found.insert(name);
        }
        for (size_t i = last; i-- > 0;) {
            const Geometry& outer = *p[i].geo;
            for (const auto& [name, col] : outer.attrs) {
                if (i + 1 == last && name[0] != '#') copies.push_back({i, &col, &ColumnFor(*flat, "parent." + name, col.type)});
                if (!IsNamed(name) || !found.insert(name).second) continue;  // the nearest outer entry that has it
                copies.push_back({i, &col, &ColumnFor(*flat, name, col.type)});
                outward.insert(name);
            }
        }
        return plans.emplace(std::move(sig), std::move(copies)).first->second;
    };

    const std::vector<PathStep>* prev = nullptr;
    const std::vector<Copy>* plan = nullptr;
    Mat4 world;   // the parent's world transform (shared by the rows with the same parent path)
    IdFn prefix;  // the parent path's ids composed
    for (size_t r = 0; r < n; ++r) {
        const std::vector<PathStep>& p = (*paths)[r];
        bool sameGeos = prev && prev->size() == p.size(), sameParent = sameGeos;
        for (size_t i = 0; sameGeos && i < p.size(); ++i) {
            sameGeos = (*prev)[i].geo == p[i].geo;
            if (i + 1 < p.size()) sameParent = sameParent && sameGeos && (*prev)[i].entry == p[i].entry;
        }
        if (!sameGeos) plan = &planFor(p);
        if (!sameParent || !sameGeos) {
            world = Mat4{};
            for (size_t i = 0; i + 1 < p.size(); ++i) {
                world = Mul(world, EntryTransform(*p[i].geo, p[i].entry));
                const IdFn f = EntryIdFn(*p[i].geo, p[i].entry);
                prefix = i == 0 ? f : Compose(prefix, f);
            }
        }
        for (const Copy& c : *plan) CopyCell(*c.dst, r, *c.src, p[c.step].entry);
        std::copy(world.m, world.m + 16, parentWorld.x[r].begin());
        const IdFn own = EntryIdFn(*p.back().geo, p.back().entry);
        flat->idfn[r] = p.size() > 1 ? Compose(prefix, own) : own;
        flat->id[r] = PathId(flat->idfn[r]);
        prev = &p;
    }
    // a #basis only some rows have: the others' is their rotation
    if (auto basis = flat->attrs.find("#basis"); basis != flat->attrs.end())
        for (size_t r = 0; r < n; ++r)
            if (!(*paths)[r].back().geo->attrs.count("#basis")) basis->second.r[r] = flat->attrs.at("rotation").r[r];
    flat->viewPaths = paths;
    v.outward.assign(outward.begin(), outward.end());
    v.paths = paths;
    v.flat = flat;
    v.whole = false;
    return v;
}

LevelView ViewLevel(const GeoPtr& g, const std::string& ref, size_t cap)
{
    LevelView v;
    v.flat = g;
    if (!g || ref.empty()) return v;
    v.level = ref == "leaves" ? ref : ConcreteLevel(*g, ref, nullptr);
    if (v.level.empty()) return v;  // unresolved: the caller warns
    if (v.level == "leaves" ? !HasChildren(*g) : HasAlias(*g, v.level)) return v;
    return ViewRows(g, std::move(v), cap);
}

LevelView ViewPickFrom(const GeoPtr& g, const std::string& from, size_t cap)
{
    LevelView v;
    v.from = from;
    return ViewRows(g, std::move(v), cap);
}

GeoPtr WriteLevel(const GeoPtr& g, const LevelView& v, const Geometry& modified, const std::vector<char>* keep,
                  const std::string& wrote)
{
    if (v.whole) {
        auto out = std::make_shared<Geometry>(modified);
        for (auto it = out->attrs.begin(); it != out->attrs.end();)
            it = IsViewOnlyName(it->first) ? out->attrs.erase(it) : std::next(it);
        if (keep) out->Filter(*keep);
        return out;
    }
    return LevelWriter(v, modified, keep, wrote).Rebuild(g);
}

// ---- pick (design v5 20.6.2) ----

namespace {

bool IsIdentity(const Mat4& m)
{
    const Mat4 one;
    return std::equal(m.m, m.m + 16, one.m);
}

void PutTransform(Geometry& g, size_t k, const Mat4& m)
{
    const Trsl t = Decompose(m);
    ColumnFor(g, "position", Type::Vector).v[k] = t.position;
    ColumnFor(g, "rotation", Type::Rotation).r[k] = t.rotation;
    ColumnFor(g, "scale", Type::Vector).v[k] = t.scale;
    if (auto basis = g.attrs.find("#basis"); basis != g.attrs.end()) basis->second.r[k] = t.rotation;
    auto l = g.attrs.find("#L");
    if (t.hasL && l == g.attrs.end()) l = g.attrs.emplace("#L", MakeColumn(Type::Rotation, g.count, Value::R(Quat{}))).first;
    if (l != g.attrs.end()) l->second.r[k] = t.L;
}

// row r of `into` takes c (row j of `from`) layered on it: c outside (content rows) or inside (a leaf c onto e)
void LayerRow(Geometry& into, size_t r, const Geometry& from, size_t j, bool cOutside, uint64_t exec)
{
    const Mat4 tc = EntryTransform(from, j);
    if (!IsIdentity(tc)) {
        const Mat4 te = EntryTransform(into, r);
        PutTransform(into, r, cOutside ? Mul(tc, te) : Mul(te, tc));
    }
    ColumnFor(into, "opacity", Type::Float).f[r] *= Read(from, "opacity", j, Value::F(1)).f;
    if (!Read(from, "visible", j, Value::B(true)).b()) ColumnFor(into, "visible", Type::Bool).i[r] = 0;
    for (const char* a : kOrdered) {
        const Column* ord = FindColumn(from, (std::string("#ord:") + a).c_str());
        if (!ord || AsInt(ord->Get(j)) <= 0) continue;  // c never set it: the inner value stays
        const Column* v = FindColumn(from, a);
        if (!v) continue;
        Column& to = ColumnFor(into, a, v->type);
        CopyCell(to, r, *v, j);
        ColumnFor(into, std::string("#ord:") + a, Type::Int).i[r] = static_cast<int64_t>(exec);
    }
    for (const auto& [name, col] : from.attrs) {
        if (!IsNamed(name) || name.rfind("#capture:", 0) == 0) continue;
        // named: the inner one wins (a content row's own; a leaf c's over e's)
        if (cOutside && into.attrs.count(name)) continue;
        CopyCell(ColumnFor(into, name, col.type), r, col, j);
    }
}

// does c (row j) change anything when layered on its content?
bool Plain(const Geometry& from, size_t j)
{
    if (!IsIdentity(EntryTransform(from, j)) || Read(from, "opacity", j, Value::F(1)).f != 1 ||
        !Read(from, "visible", j, Value::B(true)).b())
        return false;
    for (const char* a : kOrdered)
        if (const Column* ord = FindColumn(from, (std::string("#ord:") + a).c_str()); ord && AsInt(ord->Get(j)) > 0) return false;
    for (const auto& kv : from.attrs)
        if (IsNamed(kv.first) && kv.first.rfind("#capture:", 0) != 0) return false;
    return true;
}

// row k of g alone: its attributes (the columns g has now)
Geometry RowOf(const Geometry& g, size_t k)
{
    Geometry r;
    r.count = 1;
    for (const auto& [name, col] : g.attrs) {
        Column c = MakeColumn(col.type, 1, DefaultOf(name, col.type));
        CopyCell(c, 0, col, k);
        r.attrs.emplace(name, std::move(c));
    }
    return r;
}

// row k of g back to `row` (RowOf): a column g made since goes back to its default there
void RestoreRow(Geometry& g, size_t k, const Geometry& row)
{
    for (auto& [name, col] : g.attrs) {
        auto it = row.attrs.find(name);
        if (it != row.attrs.end()) CopyCell(col, k, it->second, 0);
        else col.Set(k, DefaultOf(name, col.type));
    }
}

class PickWriter {
public:
    PickWriter(uint64_t exec, const std::string& from) : exec_(exec), from_(from) {}

    void Repick(Geometry& out, size_t k, int64_t p)
    {
        // a leaf candidate chosen before was layered onto this row: take it off (with what was written on the row
        // since, which went into the chosen leaf)
        if (k < out.candRow.size() && out.candRow[k] >= 0) {
            RestoreRow(out, k, *out.subs[out.candRow[k]]);
            out.candRow[k] = -1;
        }
        ColumnFor(out, "pick", Type::Int).i[k] = p;
        int32_t c = k < out.cand.size() ? out.cand[k] : -1;
        if (c < 0) {
            c = k < out.child.size() ? out.child[k] : -1;
            if (c < 0 || static_cast<size_t>(c) >= out.subs.size() || !out.subs[c]) return;  // a leaf: the attribute only
            if (out.cand.size() < out.count) out.cand.resize(out.count, -1);
            out.cand[k] = c;  // the first pick: its child as it is now (what was written inside so far stays)
        }
        Chosen& ch = Choose(CandidateRows(out.subs[c]), p);
        if (out.child.size() < out.count) out.child.resize(out.count, -1);
        if (ch.leaf) {
            out.child[k] = -1;
            if (out.candRow.size() < out.count) out.candRow.resize(out.count, -1);
            out.candRow[k] = static_cast<int32_t>(out.subs.size());
            out.subs.push_back(std::make_shared<Geometry>(RowOf(out, k)));
            LayerRow(out, k, ch.row, 0, false, exec_);
            return;
        }
        auto& index = subIndex_[&out];
        const auto [it, added] = index.emplace(ch.content.get(), static_cast<int32_t>(out.subs.size()));
        if (added) out.subs.push_back(ch.content);
        out.child[k] = it->second;
    }

private:
    struct Chosen {
        GeoPtr content;
        bool leaf = false;
        Geometry row;
    };
    const GeoPtr& CandidateRows(const GeoPtr& candidates)
    {
        if (from_.empty() || HasAlias(*candidates, from_)) return candidates;
        GeoPtr& filtered = filtered_[candidates.get()];
        if (!filtered) {
            auto rows = std::make_shared<Geometry>(*candidates);
            std::vector<char> keep(rows->count);
            for (size_t k = 0; k < rows->count; ++k) keep[k] = AnswersTo(*rows, k, from_);
            rows->Filter(keep);
            filtered = std::move(rows);
        }
        return filtered;
    }

    Chosen& Choose(const GeoPtr& cands, int64_t p)
    {
        const int64_t n = static_cast<int64_t>(cands->count);
        const int64_t j = n ? ((p % n) + n) % n : 0;
        auto it = chosen_.find({cands.get(), j});
        if (it != chosen_.end()) return it->second;
        Chosen ch;
        ch.content = PickContent(cands, p, exec_, &ch.leaf, &ch.row);
        return chosen_.emplace(std::make_pair(cands.get(), j), std::move(ch)).first->second;
    }

    uint64_t exec_;
    const std::string& from_;
    std::unordered_map<const Geometry*, GeoPtr> filtered_;
    std::map<std::pair<const Geometry*, int64_t>, Chosen> chosen_;
    std::unordered_map<const Geometry*, std::unordered_map<const Geometry*, int32_t>> subIndex_;
};

}  // namespace

GeoPtr PickContent(const GeoPtr& cands, int64_t pick, uint64_t exec, bool* leaf, Geometry* asLeaf)
{
    *leaf = false;
    static const GeoPtr empty = std::make_shared<Geometry>();
    if (!cands || cands->count == 0) return empty;
    const int64_t n = static_cast<int64_t>(cands->count);
    const size_t j = static_cast<size_t>(((pick % n) + n) % n);
    const GeoPtr& inner = ChildAt(*cands, j);
    if (!inner) {
        // a leaf: its row, to layer onto the entry that picked it
        *leaf = true;
        *asLeaf = Geometry{};
        asLeaf->count = 1;
        for (auto& [name, col] : cands->attrs) {
            Column one = MakeColumn(col.type, 1, Value{});
            CopyCell(one, 0, col, j);
            asLeaf->attrs[name] = std::move(one);
        }
        return nullptr;
    }
    if (Plain(*cands, j)) return inner;  // nothing to layer: shared as it is
    auto content = std::make_shared<Geometry>(*inner);
    content->viewPaths.reset();
    for (size_t r = 0; r < content->count; ++r) LayerRow(*content, r, *cands, j, true, exec);
    return content;
}

GeoPtr WritePick(const GeoPtr& g, const LevelView& v, const std::vector<int64_t>& pick, const std::vector<char>& sel,
                 uint64_t exec)
{
    if (!g) return g;
    PickWriter w(exec, v.from);
    if (v.whole) {
        auto out = std::make_shared<Geometry>(*g);
        for (size_t k = 0; k < out->count && k < pick.size(); ++k)
            if (sel[k]) w.Repick(*out, k, pick[k]);
        return out;
    }
    // the pick column goes back through the level's rows; each selected row's content is remade where it is written
    Geometry modified = *v.flat;
    Column& col = ColumnFor(modified, "pick", Type::Int);
    for (size_t r = 0; r < modified.count && r < pick.size(); ++r)
        if (sel[r]) col.i[r] = pick[r];
    return LevelWriter(v, modified, nullptr, "", [&](Geometry& out, size_t k, size_t row) {
               if (row < sel.size() && sel[row]) w.Repick(out, k, pick[row]);
           }).Rebuild(g);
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
    return level == "leaves" ? !ChildAt(*s.geo, s.entry) : AnswersTo(*s.geo, s.entry, level);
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
        // a path without K1 counts from the root (K1 as one); the index counts the same units as the count: the range
        // ends below each earlier sibling (design v5 20.4.4)
        int start = StepAt(p, outer), end = StepAt(p, inner);
        if (start < 0) start = 0;
        if (end < start) end = static_cast<int>(p.size()) - 1;
        int64_t index = 0;
        for (int i = start; i <= end; ++i)
            for (uint32_t j = 0; j < p[i].entry; ++j) index += counter.Entry(*p[i].geo, j);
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
    Column c = MakeColumn(which == 1 ? Type::Rotation : Type::Vector, n, which == 1 ? Value::R(Quat{}) : Value::V({}));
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
