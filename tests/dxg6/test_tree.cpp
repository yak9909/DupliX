// Plan E Task 5: the tree (entries, sharing, ids, levels by number, numbering). The first tests are the current core's
// tests/dxg5/test_tree.cpp with the levels by number.
#include <algorithm>
#include <limits>

#include "dxg6/tree.h"
#include "test.h"

using namespace dx5;

namespace {

// outer entries each holding the same inner geometry (shared)
GeoPtr Nest(size_t outer, const GeoPtr& inner)
{
    auto g = std::make_shared<Geometry>(MakePoints(outer));
    for (size_t k = 0; k < outer; k++) g->id[k] = 100 + k;
    g->child.assign(outer, 0);
    g->subs = {inner};
    return g;
}
GeoPtr Points(size_t n, uint64_t firstId)
{
    auto g = std::make_shared<Geometry>(MakePoints(n));
    for (size_t k = 0; k < n; k++) g->id[k] = firstId + k;
    return g;
}

}  // namespace

TEST(path_id_single_is_own)
{
    const uint64_t ids[] = {0, 1, 0xDEADBEEF, HashStr("grid1/pts")};
    for (uint64_t id : ids) CHECK(PathId(IdFnOf(id)) == id);
}

TEST(path_id_associative)
{
    const IdFn a = IdFnOf(11), b = IdFnOf(22), c = IdFnOf(33);
    CHECK(PathId(Compose(Compose(a, b), c)) == PathId(Compose(a, Compose(b, c))));
    CHECK(PathId(Compose(a, b)) != PathId(Compose(b, a)));
    CHECK(PathId(Compose(a, b)) == 0x3E3081CD780A24D5ULL);
    CHECK(Compose(a, b).n == 2);
    CHECK(PathId(Compose(IdFn{}, a)) == 11);
}

TEST(id_fn_fixed_values)
{
    // the current core's values (plan E, decision 5)
    CHECK(PathId(Compose(IdFnOf(1), IdFnOf(2))) == 0x0CB398C8F8535A0CULL);
    CHECK(PathId(Compose(LaneFn(1), IdFnOf(7))) == 0xE49115601CEEA2DDULL);
    CHECK(PathId(Compose(LaneFn(0), IdFnOf(7))) == 7);  // the first lane adds nothing
}

TEST(flatten_one_level_unchanged)
{
    Geometry g = MakePoints(4);
    g.id = {5, 6, 7, 8};
    g.attrs.at("rotation").r[1] = RotXYZ(10, 20, 30);
    g.attrs.at("scale").v[2] = {0, 2, -1};
    bool cut = true;
    const Geometry flat = FlattenLeaves(g, 100000, &cut);
    CHECK(flat.count == 4);
    CHECK(!cut);
    CHECK(flat.id == g.id);
    CHECK(flat.attrs.count("#basis") == 0);
    for (size_t k = 0; k < flat.count; k++) {
        const Rot& r = g.attrs.at("rotation").r[k];
        const Vec3 s = g.attrs.at("scale").v[k];
        const Vec3 actualScale = flat.attrs.at("scale").v[k];
        CHECK(std::equal(r.m, r.m + 9, flat.attrs.at("rotation").r[k].m));
        CHECK(actualScale.x == s.x && actualScale.y == s.y && actualScale.z == s.z);
    }
}

TEST(flatten_two_levels)
{
    Geometry inner = MakePoints(2);
    inner.attrs.at("position").v = {{10, 0, 0}, {20, 0, 0}};
    inner.attrs.at("opacity").f[1] = 0.8;
    inner.attrs.at("t_i").f = {0.25, 0.5};
    inner.attrs["shared"] = MakeColumn(Type::Int, 2, Value::I(21));
    inner.id = {11, 12};
    Geometry outer = MakePoints(3);
    outer.attrs.at("position").v = {{0, 0, 0}, {0, 100, 0}, {0, 200, 0}};
    outer.attrs.at("rotation").r[1] = RotXYZ(0, 0, 90);
    outer.attrs.at("opacity").f[2] = 0.5;
    outer.attrs.at("visible").i[0] = 0;
    outer.attrs.at("t_i").f = {1, 2, 3};
    outer.attrs["shared"] = MakeColumn(Type::Int, 3, Value::I(10));
    outer.attrs["inherited"] = MakeColumn(Type::Int, 1, Value::I(42));
    outer.id = {1, 2, 3};
    outer.child = {0, 0, 0};
    outer.subs = {std::make_shared<Geometry>(inner)};

    bool cut = true;
    const Geometry flat = FlattenLeaves(outer, 6, &cut);
    CHECK(flat.count == 6);
    CHECK(!cut);
    if (flat.count != 6) return;
    const Vec3 p = flat.attrs.at("position").v[2];
    CHECK_NEAR(p.x, 0, 1e-9);
    CHECK_NEAR(p.y, 110, 1e-9);
    CHECK_NEAR(p.z, 0, 1e-9);
    CHECK_NEAR(flat.attrs.at("opacity").f[4], 0.5, 1e-9);
    CHECK_NEAR(flat.attrs.at("opacity").f[5], 0.4, 1e-9);
    CHECK(!flat.attrs.at("visible").i[0] && !flat.attrs.at("visible").i[1]);
    CHECK(flat.attrs.at("visible").i[2]);
    CHECK(flat.attrs.at("shared").i[3] == 21);
    CHECK(flat.attrs.at("inherited").i[3] == 42);
    CHECK_NEAR(flat.attrs.at("t_i").f[3], 2.5, 1e-12);  // t_i adds up along the path (design 02)
    CHECK(flat.id[3] == PathId(Compose(IdFnOf(2), IdFnOf(12))));
    CHECK(EntryIdFn(flat, 3).n == 2);
    CHECK(FlattenLeaves(flat, 6, nullptr).id == flat.id);
}

TEST(leaf_count_saturates)
{
    Geometry outer = MakePoints(1000);
    outer.child.assign(1000, 0);
    outer.subs = {std::make_shared<Geometry>(MakePoints(1000))};
    CHECK(LeafCount(outer, 100000) == 100001);
    CHECK(LeafCount(outer, std::numeric_limits<size_t>::max()) == 1000000);
    bool cut = false;
    CHECK(FlattenLeaves(outer, 100000, &cut).count == 100000);
    CHECK(cut);
    CHECK(FlattenLeaves(outer, 0, &cut).count == 0);
    CHECK(cut);
    CHECK(FlattenLeaves(MakePoints(0), 0, &cut).count == 0);
    CHECK(!cut);
}

TEST(flatten_mixed_depth_basis)
{
    Geometry inner = MakePoints(2);
    inner.attrs.at("rotation").r[0] = RotXYZ(0, 0, 45);
    Geometry outer = MakePoints(2);
    const Vec3 outerScale{2, -3, 4};
    const Rot shallowRotation = RotXYZ(10, 20, 30);
    outer.attrs.at("scale").v = {{0, 2, -1}, outerScale};
    outer.attrs.at("rotation").r[0] = shallowRotation;
    outer.child = {-1, 0};
    outer.subs = {std::make_shared<Geometry>(inner)};

    const Geometry flat = FlattenLeaves(outer, 3, nullptr);
    CHECK(flat.count == 3);
    const auto basis = flat.attrs.find("#basis");
    CHECK(basis != flat.attrs.end());
    if (flat.count != 3 || basis == flat.attrs.end()) return;
    const auto& scales = flat.attrs.at("scale").v;
    CHECK(scales[0].x == 0 && scales[0].y == 2 && scales[0].z == -1);
    CHECK(std::equal(shallowRotation.m, shallowRotation.m + 9, basis->second.r[0].m));
    CHECK(scales[1].x == 1 && scales[1].y == 1 && scales[1].z == 1);
    CHECK(scales[2].x == -2 && scales[2].y == 3 && scales[2].z == 4);
    const Vec3 sample{5, 6, 7};
    const Vec3 expected = (inner.attrs.at("rotation").r[0] * sample) * outerScale;
    const Vec3 actual = basis->second.r[1] * sample;
    CHECK_NEAR(actual.x, expected.x, 1e-9);
    CHECK_NEAR(actual.y, expected.y, 1e-9);
    CHECK_NEAR(actual.z, expected.z, 1e-9);
}

TEST(filter_keeps_tree_columns_aligned)
{
    Geometry g = MakePoints(3);
    g.child = {-1, 0, -1};
    g.subs = {std::make_shared<Geometry>(MakePoints(0))};
    g.id = {1, 2, 3};
    g.idfn = {{}, {}, Compose(IdFnOf(2), IdFnOf(3))};
    g.layer = {0, -1, 4};
    g.Filter({false, true, true});

    CHECK(g.count == 2);
    CHECK(g.child == (std::vector<int32_t>{0, -1}));
    CHECK(g.layer == (std::vector<int8_t>{-1, 4}));
    CHECK(g.subs.size() == 1);
    CHECK(LeafCount(g, 1) == 1);
    const Geometry flat = FlattenLeaves(g, 1, nullptr);
    CHECK(flat.id == std::vector<uint64_t>{PathId(Compose(IdFnOf(2), IdFnOf(3)))});
}

TEST(tree_invariant_invalid_rows)
{
    auto root = std::make_shared<Geometry>(MakePoints(6));
    auto child = std::make_shared<Geometry>(MakePoints(1));
    child->id[0] = 7;
    root->child = {0, -1, 9, 1, -2};
    root->subs = {child, nullptr};
    root->id = {11, 12, 13, 14, 15};
    root->idfn = {IdFnOf(21), {}};

    CHECK(EntryIdFn(*root, 0).n == 1 && PathId(EntryIdFn(*root, 0)) == 21);
    CHECK(PathId(EntryIdFn(*root, 2)) == 13);
    CHECK(PathId(EntryIdFn(*root, 5)) == 0);
    CHECK(LeafCount(*root, 6) == 6);
    const std::vector<uint64_t> ids{PathId(Compose(IdFnOf(21), IdFnOf(7))), 12, 13, 14, 15, 0};
    CHECK(FlattenLeaves(*root, 6, nullptr).id == ids);
    CHECK(FlattenRange(root, 1, 0, 100, nullptr)->id == ids);

    const auto merged = Merge({root});
    CHECK(merged->child == (std::vector<int32_t>{0, -1, -1, -1, -1, -1}));
    CHECK(merged->subs == (std::vector<GeoPtr>{child}));
    CHECK(FlattenLeaves(*merged, 6, nullptr).id == ids);

    const auto geometry = std::make_shared<Geometry>(MakePoints(2));
    const auto placed = Place(root, geometry);
    CHECK(placed->child.size() == placed->count);
    CHECK(placed->subs.back() == geometry);
    CHECK(LeafCount(*placed, 12) == 12);
}

TEST(leaf_layer_carried_by_flatten)
{
    auto inner = std::make_shared<Geometry>(MakePoints(2));
    inner->layer = {2, 5};
    const GeoPtr g = Nest(3, inner);
    const Geometry flat = FlattenLeaves(*g, 100, nullptr);
    CHECK(flat.layer == (std::vector<int8_t>{2, 5, 2, 5, 2, 5}));
    // one level: as it is; none set: all -1 (empty)
    CHECK(FlattenLeaves(*inner, 100, nullptr).layer == inner->layer);
    const Geometry plain = FlattenLeaves(*Nest(2, Points(2, 1)), 100, nullptr);
    CHECK(plain.layer.empty() || plain.layer == std::vector<int8_t>(4, -1));
    // a merge keeps each entry's layer
    const GeoPtr m = Merge({inner, Points(1, 9)});
    CHECK(m->layer == (std::vector<int8_t>{2, 5, -1}));
    // FlattenRange too
    CHECK(FlattenRange(g, 1, 0, 100, nullptr)->layer == (std::vector<int8_t>{2, 5, 2, 5, 2, 5}));
}

TEST(view_level_by_number)
{
    const GeoPtr g = Nest(2, Points(3, 1));  // 2 outer entries, 3 leaves each
    CHECK(Depth(*g) == 2);
    CHECK(Depth(*Points(4, 1)) == 1);
    const LevelView v1 = ViewLevel(g, 1, 100);
    CHECK(v1.whole && v1.flat->count == 2);
    const LevelView v2 = ViewLevel(g, 2, 100);
    CHECK(!v2.whole && v2.flat->count == 6);
    const LevelView v0 = ViewLevel(g, 0, 100);
    CHECK(v0.flat->count == 6);
    CHECK(v2.flat->id[4] == PathId(Compose(IdFnOf(101), IdFnOf(2))));
    // depths that do not agree: the level only on the paths that have it
    const GeoPtr mixed = Merge({Points(2, 50), g});
    CHECK(Depth(*mixed) == 2);
    const LevelView m2 = ViewLevel(mixed, 2, 100);
    CHECK(m2.flat->count == 6);
    CHECK(ViewLevel(mixed, 0, 100).flat->count == 8);
    CHECK(ViewLevel(mixed, 3, 100).flat->count == 0);
    // the cap
    const LevelView capped = ViewLevel(g, 2, 4);
    CHECK(capped.flat->count == 4 && capped.cut);
}

TEST(write_level_by_number)
{
    const GeoPtr g = Nest(2, Points(3, 1));
    const LevelView v = ViewLevel(g, 2, 100);
    Geometry modified = *v.flat;
    for (size_t r = 0; r < modified.count; r++) modified.attrs.at("opacity").f[r] = 0.1 * (r + 1);
    const GeoPtr w = WriteLevel(g, v, modified);
    const Geometry flat = FlattenLeaves(*w, 100, nullptr);
    CHECK(flat.count == 6);
    for (size_t r = 0; r < 6; r++) CHECK_NEAR(flat.attrs.at("opacity").f[r], 0.1 * (r + 1), 1e-12);
    CHECK(flat.id == FlattenLeaves(*g, 100, nullptr).id);
    // the original stays as it was (shared)
    CHECK_NEAR(FlattenLeaves(*g, 100, nullptr).attrs.at("opacity").f[5], 1, 1e-12);
    // Delete through a view: an outer entry whose children all go keeps an empty level
    std::vector<char> keep = {0, 0, 0, 1, 0, 1};
    const GeoPtr d = WriteLevel(g, v, *v.flat, &keep);
    CHECK(LeafCount(*d, 100) == 2);
    CHECK(d->count == 2);
}

TEST(flatten_range_by_number)
{
    const GeoPtr g = Nest(2, Nest(3, Points(4, 1)));  // 3 levels: 2 x 3 x 4
    CHECK(Depth(*g) == 3);
    const GeoPtr a = FlattenRange(g, 2, 3, 1000, nullptr);  // the inner two levels become one
    CHECK(Depth(*a) == 2 && a->count == 2);
    CHECK(LeafCount(*a, 1000) == 24);
    const GeoPtr b = FlattenRange(g, 1, 2, 1000, nullptr);  // the outer two
    CHECK(Depth(*b) == 2 && b->count == 6);
    const GeoPtr c = FlattenRange(g, 1, 0, 1000, nullptr);  // all
    CHECK(Depth(*c) == 1 && c->count == 24);
    // ids and drawn values do not change
    CHECK(FlattenLeaves(*a, 100, nullptr).id == FlattenLeaves(*g, 100, nullptr).id);
    CHECK(FlattenLeaves(*b, 100, nullptr).id == FlattenLeaves(*g, 100, nullptr).id);
}

TEST(leaf_count_shared_not_expanded)
{
    const GeoPtr grid = Points(160000, 1);
    const GeoPtr g = Nest(160000, grid);
    CHECK(LeafCount(*g, 100000) == 100001);
    CHECK(g->subs.size() == 1);
}

TEST(number_rows_index_k)
{
    const GeoPtr g = Nest(2, Points(3, 1));
    const LevelView v = ViewLevel(g, 0, 100);
    const Geometry& ctx = *v.flat;
    const Numbering whole = NumberRows(ctx, NumberScope::Whole, 0);
    CHECK(whole.index == (std::vector<int64_t>{0, 1, 2, 3, 4, 5}) && whole.count[0] == 6);
    const Numbering k0 = NumberRows(ctx, NumberScope::Level, 0);
    CHECK(k0.index == (std::vector<int64_t>{0, 0, 0, 1, 1, 1}) && k0.count[0] == 2);
    const Numbering k1 = NumberRows(ctx, NumberScope::Level, 1);
    CHECK(k1.index == (std::vector<int64_t>{0, 1, 2, 0, 1, 2}) && k1.count[0] == 3);
    const Numbering parent = NumberRows(ctx, NumberScope::WithinParent, 0);
    CHECK(parent.index == k1.index && parent.count == k1.count);
    // a level the path does not have: 0 of 1
    const Numbering k2 = NumberRows(ctx, NumberScope::Level, 2);
    CHECK(k2.index == std::vector<int64_t>(6, 0) && k2.count == std::vector<int64_t>(6, 1));
    // the outermost level of a tree: each row is its own path
    const Numbering top = NumberRows(*g, NumberScope::Level, 0);
    CHECK(top.index == (std::vector<int64_t>{0, 1}));
}
