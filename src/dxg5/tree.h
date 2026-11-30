#pragma once

#include "dxg5/geometry.h"

namespace dx5 {

IdFn IdFnOf(uint64_t u);
IdFn Compose(const IdFn& outer, const IdFn& inner);
uint64_t PathId(const IdFn& f);
IdFn EntryIdFn(const Geometry& g, size_t k);

// Returns cap + 1 if the tree has more leaves than cap (saturates at SIZE_MAX).
size_t LeafCount(const Geometry& g, size_t cap);
// Expands leaves in depth-first entry order, up to cap, and reports whether any were omitted.
Geometry FlattenLeaves(const Geometry& g, size_t cap, bool* cut);

}  // namespace dx5
