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
GeoPtr Merge(const std::vector<GeoPtr>& in);
// Collapses an inclusive range of levels. Empty endpoints select the root and leaves respectively.
GeoPtr FlattenSpan(const GeoPtr& g, const std::string& outer, const std::string& inner);

}  // namespace dx5
