#pragma once

#include "dxg5/geometry.h"

namespace dx5 {

IdFn IdFnOf(uint64_t u);
IdFn Compose(const IdFn& outer, const IdFn& inner);
uint64_t PathId(const IdFn& f);
// Missing compositions use the row's ID, which defaults to zero if absent.
IdFn EntryIdFn(const Geometry& g, size_t k);

// Returns an empty pointer for a leaf or an invalid child reference.
const GeoPtr& ChildAt(const Geometry& g, size_t k);

// Returns cap + 1 if the tree has more leaves than cap (saturates at SIZE_MAX).
size_t LeafCount(const Geometry& g, size_t cap);
// Expands leaves in depth-first entry order, up to cap, and reports whether any were omitted.
Geometry FlattenLeaves(const Geometry& g, size_t cap, bool* cut);

// Replaces each template leaf with a reference to x. A null x leaves the template unchanged.
GeoPtr Place(const GeoPtr& tmpl, const GeoPtr& x);
// Concatenates the outer entries in input order, sharing their children.
GeoPtr Merge(const std::vector<GeoPtr>& in, const std::string& level = {});
// Collapses an inclusive range of levels. Empty endpoints select the root and leaves respectively.
// At most `cap` rows come of one collapsed part (*cut: some were left out).
GeoPtr FlattenSpan(const GeoPtr& g, const std::string& outer, const std::string& inner,
                   size_t cap = static_cast<size_t>(-1), bool* cut = nullptr);

// ---- the level an operation works on (design v5 20.4) ----

// Does entry k of g belong to `level` (its level, an alias flatten left, or the per-entry level a merge kept)?
bool AnswersTo(const Geometry& g, size_t k, const std::string& level);

// The names a view adds for reading only: never written back.
constexpr const char* kParentWorld = "#parent_world";  // Xform: the parent's world transform
bool IsViewOnlyName(const std::string& name);         // "#parent_world", "parent.*", "world.*"

// Does `ref` name a level of g? "" (the outermost) and "leaves" always do. A key path names the levels made by that
// placement; a call that makes one level may be named by the call's key alone (a group that makes more needs
// "<call>/<inner>"). If a level shows twice on one path, the outer one is meant.
bool ResolveLevel(const Geometry& g, const std::string& ref, std::string* why);

struct LevelView {
    // The level's entries as one level, in flatten order: their own attributes, the named attributes found outward
    // (nearest first), "parent.<name>" and kParentWorld. flat->viewPaths holds the paths; for the outermost level
    // (and leaves of a one-level tree) flat is g itself and `whole` is true.
    GeoPtr flat;
    std::shared_ptr<const ViewPaths> paths;
    bool whole = true;
    bool cut = false;                 // the cap left some of the level's entries out of the view
    std::string level;                // the resolved level ("leaves" or a level string)
    std::string from;                 // Set Pick: choose the parents of this candidate level
    std::vector<std::string> outward; // named attributes some row read from an outer level
};
// At most `cap` rows (flatten order); the entries past it are not viewed and stay as they were.
LevelView ViewLevel(const GeoPtr& g, const std::string& ref, size_t cap = static_cast<size_t>(-1));
// Rows holding candidates from the given merge, including rows that already picked one.
LevelView ViewPickFrom(const GeoPtr& g, const std::string& from, size_t cap);

// `modified` has the rows of v.flat (same count and order). The levels from the root down to the viewed one are
// rebuilt (each path its own copy); deeper levels stay shared. Ids stay the entries' own. With `keep`, rows whose
// keep is 0 are removed (a parent whose children all go keeps an empty level, not a leaf). A named attribute read
// from an outer level goes back only where the operation changed it, unless it is `wrote` (the one it set).
GeoPtr WriteLevel(const GeoPtr& g, const LevelView& v, const Geometry& modified, const std::vector<char>* keep = nullptr,
                  const std::string& wrote = "");

// ---- pick (design v5 20.6.2) ----
// The visible content candidate floormod(pick, n) of `cands` gives: its entry c's visible content with c's transform and
// attributes (not pick) layered inside, c's own ID and a merge's function left out of the path; `leaf` true when c is
// a leaf (then `asLeaf` holds c's row, to layer onto the entry itself). Ordered attributes (source and weight) c
// set carry `exec`. n = 0: an empty G.
GeoPtr PickContent(const GeoPtr& cands, int64_t pick, uint64_t exec, bool* leaf, Geometry* asLeaf);
// Writes pick on the view's selected rows and remakes their visible content from their candidates (once per
// candidate, shared). A row with no child (a leaf) only takes the attribute.
GeoPtr WritePick(const GeoPtr& g, const LevelView& v, const std::vector<int64_t>& pick, const std::vector<char>& sel,
                 uint64_t exec);

// The level string `ref` names in g: "" if none, "leaves" for "leaves" (the call-key shorthand resolved).
std::string LevelName(const Geometry& g, const std::string& ref);

// ---- numbering (design v5 20.4.4): a read-only view, the tree is not changed ----
enum class NumberScope { Whole = 0, WithinParent = 1, Level = 2, Levels = 3 };
struct Numbering {
    std::vector<int64_t> index, count;
};
// index and count of ctx's rows (ctx: a level's view, or a tree's outermost level). `ref` is the level (Level) or
// "K1..K2" (Levels, K1 outer); an unknown level counts as missing on every path (index 0, count 1).
Numbering NumberRows(const Geometry& ctx, NumberScope scope, const std::string& ref);
// rows with the same parent share a group number (WithinParent); all rows are one group on the outermost level
std::vector<size_t> SiblingGroups(const Geometry& ctx);

// world.position / world.rotation / world.scale of ctx's entries (which = 0, 1, 2): the product along the path
// (kParentWorld), split as in 20.3.1; the entry's own values on the outermost level.
Column WorldColumn(const Geometry& ctx, int which);

}  // namespace dx5
