// DupliX 2 (design 02): one level of a geometry tree, kept as columns of attributes. A level is named by its number
// from the outside (design 02 "階層の数"), so a level carries no name.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "dxg6/value.h"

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
    void Set(size_t k, const Value& value); // converted to the column's type
    void Resize(size_t n, const Value& fill);
};
Column MakeColumn(Type t, size_t n, const Value& fill);

// The built-in attributes (design 01). `index`, `count` and `id` are not attributes: the evaluation makes them.
struct BuiltinAttr {
    const char* name;
    Type type;
    Value dflt;
};
const std::vector<BuiltinAttr>& BuiltinAttrs();
// `pick` nobody wrote: read as -1. Built in (FindBuiltin knows it) but not in BuiltinAttrs(): its column is made by
// the first pick, so a geometry without one has no pick anywhere.
constexpr int64_t kNoPick = INT64_MIN;
// The attributes whose value set later along a path wins (design 02); the execution number that set one is in the
// column "#ord:<name>" (0: not set there).
bool IsOrderedAttr(const std::string& name);  // weight
struct Geometry;
// A built-in attribute as a field reads it (an unwritten pick reads -1).
Column ReadBuiltin(const Geometry& g, const std::string& name);
const BuiltinAttr* FindBuiltin(const std::string& name);

using GeoPtr = std::shared_ptr<const Geometry>;

// One entry on the way from the root to a level's entry.
struct PathStep {
    const Geometry* geo;
    uint32_t entry;
};
using ViewPaths = std::vector<std::vector<PathStep>>;

struct IdFn {
    uint64_t a = 1, b = 0;
    uint32_t n = 0;  // number of entry IDs in the composition; zero uses the entry's own ID
};

// The columns of a level by name, shared between copies of the level until one is written (plan E2 Task 5c): copying a
// Geometry copies pointers; a non-const access to a column (at, a non-const iterator's *, emplace's result) first gives
// this level its own copy when another level shares it. The map interface the core uses: find / at / emplace / count
// / erase / begin / end. Thread rule: a Geometry never leaves one Evaluate (the use_count test is only safe then).
// Do not keep a Column& across a copy of its Geometry: the copy shares that column, and a write through the old
// reference changes both.
class Attrs {
public:
    using Map = std::map<std::string, std::shared_ptr<Column>>;
    struct Ref {
        const std::string& first;
        Column& second;
    };
    struct CRef {
        const std::string& first;
        const Column& second;
    };
    template <class R>
    struct Arrow {
        R r;
        R* operator->() { return &r; }
    };
    class iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = Ref;
        using pointer = Arrow<Ref>;
        using reference = Ref;
        iterator() = default;
        explicit iterator(Map::iterator it) : it_(it) {}
        Ref operator*() const { return {it_->first, Own(it_->second)}; }
        Arrow<Ref> operator->() const { return {**this}; }
        iterator& operator++()
        {
            ++it_;
            return *this;
        }
        iterator operator++(int)
        {
            iterator t = *this;
            ++it_;
            return t;
        }
        bool operator==(const iterator& o) const { return it_ == o.it_; }
        bool operator!=(const iterator& o) const { return it_ != o.it_; }
        Map::iterator base() const { return it_; }

    private:
        Map::iterator it_;
    };
    class const_iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = CRef;
        using pointer = Arrow<CRef>;
        using reference = CRef;
        const_iterator() = default;
        explicit const_iterator(Map::const_iterator it) : it_(it) {}
        const_iterator(const iterator& it) : it_(it.base()) {}
        CRef operator*() const { return {it_->first, *it_->second}; }
        Arrow<CRef> operator->() const { return {**this}; }
        const_iterator& operator++()
        {
            ++it_;
            return *this;
        }
        const_iterator operator++(int)
        {
            const_iterator t = *this;
            ++it_;
            return t;
        }
        bool operator==(const const_iterator& o) const { return it_ == o.it_; }
        bool operator!=(const const_iterator& o) const { return it_ != o.it_; }

    private:
        Map::const_iterator it_;
    };

    iterator begin() { return iterator(m_.begin()); }
    iterator end() { return iterator(m_.end()); }
    const_iterator begin() const { return const_iterator(m_.begin()); }
    const_iterator end() const { return const_iterator(m_.end()); }
    iterator find(const std::string& k) { return iterator(m_.find(k)); }
    const_iterator find(const std::string& k) const { return const_iterator(m_.find(k)); }
    size_t count(const std::string& k) const { return m_.count(k); }
    size_t size() const { return m_.size(); }
    bool empty() const { return m_.empty(); }
    void clear() { m_.clear(); }
    Column& at(const std::string& k) { return Own(m_.at(k)); }
    Column& operator[](const std::string& k)
    {
        std::shared_ptr<Column>& p = m_[k];
        if (!p) p = std::make_shared<Column>();
        return Own(p);
    }
    const Column& at(const std::string& k) const { return *m_.at(k); }
    std::pair<iterator, bool> emplace(const std::string& k, Column c)
    {
        auto it = m_.find(k);
        if (it != m_.end()) return {iterator(it), false};
        return {iterator(m_.emplace(k, std::make_shared<Column>(std::move(c))).first), true};
    }
    // k's column replaced by c (no copy of the old one)
    void Put(const std::string& k, Column c) { m_[k] = std::make_shared<Column>(std::move(c)); }
    iterator erase(iterator it) { return iterator(m_.erase(it.base())); }
    size_t erase(const std::string& k) { return m_.erase(k); }

private:
    // this level's own column: a copy first when another level shares it
    static Column& Own(std::shared_ptr<Column>& p)
    {
        if (p.use_count() > 1) p = std::make_shared<Column>(*p);
        return *p;
    }
    Map m_;
};

struct Geometry {
    size_t count = 0;
    std::vector<uint64_t> id;
    Attrs attrs;  // the built-in ones always; named ones ("ix")
    // the Layer value of each entry (plan E, decision 8): -1 layer, 0..7 layer[k]; meaningful on leaves only.
    // Empty: all -1.
    std::vector<int8_t> layer;
    std::vector<int32_t> child;  // -1 is a leaf, otherwise an index into subs; empty means all leaves. The visible
                                 // content: after a pick, the chosen one (design 02 "pick")
    // entry k's candidates (its child as placed, an index into subs) once a pick was written on it; -1: no pick (or a
    // leaf). Empty: no entry has a pick.
    std::vector<int32_t> cand;
    // entry k as it was before the leaf candidate chosen last was layered onto it (an index into subs: one row);
    // -1: none. A pick that chooses again takes that layer off first. Empty: no entry has one.
    std::vector<int32_t> candRow;
    std::vector<GeoPtr> subs;
    std::vector<IdFn> idfn;  // empty means all entries use their own IDs
    // a level's view (ViewLevel): row k is the entry at the end of path k; empty for a tree's own outermost level
    std::shared_ptr<const ViewPaths> viewPaths;
    // Keeps the elements whose `keep` is true, in order (Delete).
    void Filter(const std::vector<char>& keep);
};

// Entry k's Layer value (-1 when none is set).
inline int LayerOf(const Geometry& g, size_t k) { return k < g.layer.size() ? g.layer[k] : -1; }

// n elements at the origin with the built-in attributes at their defaults. The generating node sets their IDs.
Geometry MakePoints(size_t n);

// The entry's local transform, including any residual linear matrix.
Mat4 EntryTransform(const Geometry& g, size_t k);

}  // namespace dx5
