// DupliX 2 (design v5, 4 and 20): one level of a geometry tree, kept as columns of attributes.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "dxg5/value.h"

namespace dx5 {

// One attribute for every element. Only the vector of the column's type is used (Bool in `i` as 0 / 1).
struct Column {
    Type type = Type::Float;
    std::vector<double> f;
    std::vector<int64_t> i;
    std::vector<Vec3> v;
    std::vector<Rot> r;
    std::vector<std::array<double, 16>> x;
    size_t size() const;
    Rot RotationMatrix(size_t k) const;  // raw matrix for geometry transforms, including #basis and #L
    Value Get(size_t k) const;          // k is clamped to the last element (a column of 1 is a single value)
    void Set(size_t k, const Value& value); // converted to the column's type (design v5 3)
    void Resize(size_t n, const Value& fill);
};
Column MakeColumn(Type t, size_t n, const Value& fill);

// The built-in attributes (design v5 4.1). `index`, `count` and `id` are not attributes: the evaluation makes them.
struct BuiltinAttr {
    const char* name;
    Type type;
    Value dflt;
};
const std::vector<BuiltinAttr>& BuiltinAttrs();
// `source` nobody set (design v5 20.3.2): read and drawn as -1 (the effect's own layer)
constexpr int64_t kSourceUnset = -2;
// `pick` nobody wrote (design v5 4.1): read as -1. Built in (FindBuiltin knows it) but not in BuiltinAttrs(): its
// column is made by the first pick Set, so a geometry without one has no pick anywhere.
constexpr int64_t kNoPick = INT64_MIN;
// The attributes whose value set later along a path wins (design v5 20.3.2); the execution number that set one is
// in the column "#ord:<name>" (0: not set there).
bool IsOrderedAttr(const std::string& name);  // source, weight, q, s
struct Geometry;
// A built-in attribute as a field reads it (an unset source reads -1).
Column ReadBuiltin(const Geometry& g, const std::string& name);
const BuiltinAttr* FindBuiltin(const std::string& name);

struct Geometry;
using GeoPtr = std::shared_ptr<const Geometry>;

// One entry on the way from the root to a level's entry (design v5 20.4).
struct PathStep {
    const Geometry* geo;
    uint32_t entry;
};
using ViewPaths = std::vector<std::vector<PathStep>>;

struct IdFn {
    uint64_t a = 1, b = 0;
    uint32_t n = 0;  // number of entry IDs in the composition; zero uses the entry's own ID
};

struct Geometry {
    size_t count = 0;
    std::vector<uint64_t> id;
    std::map<std::string, Column> attrs;  // the built-in ones always; named ones ("ix"), captures ("#capture:<key>")
    std::vector<int32_t> child;  // -1 is a leaf, otherwise an index into subs; empty means all leaves. The visible
                                 // content: after a pick, the chosen one (design v5 20.6.2)
    // entry k's candidates (its elm as placed, an index into subs) once a pick was written on it; -1: no pick (or a
    // leaf). Empty: no entry has a pick.
    std::vector<int32_t> cand;
    // entry k as it was before the leaf candidate chosen last was layered onto it (an index into subs: one row);
    // -1: none. A pick that chooses again takes that layer off first. Empty: no entry has one.
    std::vector<int32_t> candRow;
    std::vector<GeoPtr> subs;
    std::vector<IdFn> idfn;      // empty means all entries use their own IDs
    std::string level;          // key path of the placement that made this level
    // the levels flatten collapsed into this one: a level: ref to any of them names it (design v5 20.4.1)
    std::vector<std::string> aliases;
    // a merge of entries different placements made: entry k answers to levelSets[entryLevel[k]] (empty: all entries
    // answer to level and aliases)
    std::vector<uint32_t> entryLevel;
    std::vector<std::vector<std::string>> levelSets;
    // a level's view (ViewLevel): row k is the entry at the end of path k; empty for a tree's own outermost level
    std::shared_ptr<const ViewPaths> viewPaths;
    // Keeps the elements whose `keep` is true, in order (Delete).
    void Filter(const std::vector<char>& keep);
};

// n elements at the origin with the built-in attributes at their defaults; q and s are the Index order
// (q = index / (n - 1), s = index). Ids are left 0 (the node that makes them sets them).
Geometry MakePoints(size_t n);

// The entry's local transform, including any residual linear matrix.
Mat4 EntryTransform(const Geometry& g, size_t k);

}  // namespace dx5
