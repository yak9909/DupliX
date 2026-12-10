// DupliX 2 (design 02): the tree: path ids, sharing, flattening, levels by number, pick and numbering.
#pragma once

#include <functional>
#include <unordered_map>

#include "dxg6/geometry.h"

namespace dx5 {

IdFn IdFnOf(uint64_t u);
IdFn Compose(const IdFn& outer, const IdFn& inner);
uint64_t PathId(const IdFn& f);
// Missing compositions use the row's ID, which defaults to zero if absent.
IdFn EntryIdFn(const Geometry& g, size_t k);
// The function a merge puts over lane `lane`'s entries (the first lane: none). Plan E, decision 5.
IdFn LaneFn(size_t lane);

// Returns an empty pointer for a leaf or an invalid child reference.
const GeoPtr& ChildAt(const Geometry& g, size_t k);

// Returns cap + 1 if the tree has more leaves than cap (saturates at SIZE_MAX). Shared parts are counted as
// products, not expanded.
size_t LeafCount(const Geometry& g, size_t cap);
// Expands leaves in depth-first entry order, up to cap, and reports whether any were omitted. The leaves' Layer
// values come along.
Geometry FlattenLeaves(const Geometry& g, size_t cap, bool* cut);

// Replaces each template leaf with a reference to x. A null x leaves the template unchanged.
GeoPtr Place(const GeoPtr& tmpl, const GeoPtr& x);
// Concatenates the outer entries in input order, sharing their children; lane k's entries get LaneFn(k).
GeoPtr Merge(const std::vector<GeoPtr>& lanes);
// Collapses the levels outer..inner (counted from the outside, from 1; inner 0: down to the leaves) into one. At most
// `cap` rows come of one collapsed part (*cut: some were left out). flatten() is FlattenRange(g, 1, 0, ...).
GeoPtr FlattenRange(const GeoPtr& g, int outer, int inner, size_t cap, bool* cut);

// ---- levels by number (design 02 "階層の数") ----

// The number of levels on the deepest path (a geometry of leaves only: 1).
int Depth(const Geometry& g);

// The names a view adds for reading only: never written back.
constexpr const char* kParentWorld = "#parent_world";  // Xform: the parent's world transform
bool IsViewOnlyName(const std::string& name);         // "#parent_world", "parent.*", "world.*"

struct LevelView {
    // The level's entries as one level, in flatten order: their own attributes, the named attributes found outward
    // (nearest first), "parent.<name>" and kParentWorld. flat->viewPaths holds the paths; for the outermost level
    // (and leaves of a one-level tree) flat is g itself and `whole` is true.
    GeoPtr flat;
    std::shared_ptr<const ViewPaths> paths;
    bool whole = true;
    bool cut = false;                 // the cap left some of the level's entries out of the view
    int level = 1;                    // the viewed level: 1 the outermost, 0 the leaves
    std::vector<std::string> outward; // named attributes some row read from an outer level
    // ViewHolders: the entries whose child is `holdDepth` levels deep, the outermost on each path (0: by `level`)
    int holdDepth = 0;
    std::shared_ptr<std::unordered_map<const Geometry*, int>> depths;  // Depth of the subtrees seen
};
// Level `level` (1 the outermost, 0 the leaves). Paths without that level are not viewed (they pass through). At most
// `cap` rows (flatten order); the entries past it are not viewed and stay as they were.
LevelView ViewLevel(const GeoPtr& g, int level, size_t cap = static_cast<size_t>(-1));
// The entries that hold a geometry `holdDepth` levels deep (pick: the entries that received the candidate merge's
// result, at whatever depth each path has them; final review I1). Written back with WriteLevel / WritePick.
LevelView ViewHolders(const GeoPtr& g, int holdDepth, size_t cap = static_cast<size_t>(-1));

// `modified` has the rows of v.flat (same count and order). The levels from the root down to the viewed one are
// rebuilt (each path its own copy); deeper levels stay shared. Ids stay the entries' own. With `keep`, rows whose
// keep is 0 are removed (a parent whose children all go keeps an empty level, not a leaf). A named attribute read
// from an outer level goes back only where the operation changed it, unless it is `wrote` (the one it set).
// onRow(out, k, row): called after view row `row` is written into entry k of `out` (map puts the copy's content back).
GeoPtr WriteLevel(const GeoPtr& g, const LevelView& v, const Geometry& modified, const std::vector<char>* keep = nullptr,
                  const std::string& wrote = "",
                  const std::function<void(Geometry&, size_t, size_t)>& onRow = {});

// ---- pick (design 02 "pick") ----
// The visible content candidate floormod(pick, n) of `cands` gives: its entry c's visible content with c's transform and
// attributes (not pick) layered inside, c's own ID and a merge's function left out of the path; `leaf` true when c is
// a leaf (then `asLeaf` holds c's row and Layer value, to layer onto the entry itself). The weight c set carries
// `exec`. n = 0: an empty G.
GeoPtr PickContent(const GeoPtr& cands, int64_t pick, uint64_t exec, bool* leaf, Geometry* asLeaf);
// Writes pick on the view's selected rows and remakes their visible content from their candidates (once per
// candidate, shared). A row with no child (a leaf) only takes the attribute.
GeoPtr WritePick(const GeoPtr& g, const LevelView& v, const std::vector<int64_t>& pick, const std::vector<char>& sel,
                 uint64_t exec);

// ---- numbering (design 02 "採番"): a read-only view, the tree is not changed ----
enum class NumberScope { Whole = 0, WithinParent = 1, Level = 2 };
struct Numbering {
    std::vector<int64_t> index, count;
};
// index and count of ctx's rows (ctx: a level's view, or a tree's outermost level). Whole: @index / @count. Level k:
// @index.k / @count.k, the number among its siblings of the path's entry at level k + 1 from the outside (a path
// without that level: 0 of 1). WithinParent: among the rows with the same parent.
Numbering NumberRows(const Geometry& ctx, NumberScope scope, int k);
// rows with the same parent share a group number (WithinParent); all rows are one group on the outermost level
std::vector<size_t> SiblingGroups(const Geometry& ctx);

// world.position / world.rotation / world.scale of ctx's entries (which = 0, 1, 2): the product along the path
// (kParentWorld), split as in design 02; the entry's own values on the outermost level.
Column WorldColumn(const Geometry& ctx, int which);

}  // namespace dx5
