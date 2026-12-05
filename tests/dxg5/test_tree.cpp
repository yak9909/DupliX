#include "test.h"
#include "dxg5/tree.h"

#include <algorithm>
#include <limits>

using namespace dx5;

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
    inner.attrs["shared"] = MakeColumn(Type::Int, 2, Value::I(21));
    inner.id = {11, 12};
    Geometry outer = MakePoints(3);
    outer.attrs.at("position").v = {{0, 0, 0}, {0, 100, 0}, {0, 200, 0}};
    outer.attrs.at("rotation").r[1] = RotXYZ(0, 0, 90);
    outer.attrs.at("opacity").f[2] = 0.5;
    outer.attrs.at("visible").i[0] = 0;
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
    g.level = "grid/pts";
    g.Filter({false, true, true});

    CHECK(g.count == 2);
    CHECK(g.child == (std::vector<int32_t>{0, -1}));
    CHECK(g.subs.size() == 1);
    CHECK(g.level == "grid/pts");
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
    CHECK(FlattenSpan(root, "", "")->id == ids);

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
