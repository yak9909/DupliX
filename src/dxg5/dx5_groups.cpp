// DupliX 2 (design v5, 6.1 and 12): the built-in groups: their inputs (names, types, defaults: P1's values, design
// v4 8.1), their definitions in code (the answer), and the C++ that stands in for an unmodified one whose inputs
// are single values (P1's src/graph/eval.cpp, the same arithmetic in the same order: the tests compare them).
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <unordered_set>

#include "dxg5/eval_internal.h"
#include "dxg5/lang.h"
#include "dxg5/nodes.h"
#include "dxg5/tree.h"

namespace dx5 {

namespace {

constexpr double kDeg = 3.14159265358979323846 / 180.0;

// ---- the definitions ----
const std::map<std::string, std::string>& Sources()
{
    static const std::map<std::string, std::string> s = {
        {"grid", R"(group grid(count_x: int structural = 5, count_y: int structural = 5, spacing_x: float = 100, spacing_y: float = 100, geometry: geometry) {
    cx = clamp(count_x, 0, 1000000)
    cy = clamp(count_y, 0, 1000000)
    pts = geometry |> points(cx * cy)
    a = pts |> store("ix", index % cx)
    b = a |> store("iy", floordiv(index, cx))
    c = b |> store("u", ix / max(cx - 1, 1))
    d = c |> store("v", iy / max(cy - 1, 1))
    g = d |> set_position(vec((ix - (cx - 1) / 2) * spacing_x, (iy - (cy - 1) / 2) * spacing_y, 0))
    return g
})"},
        {"circle", R"(group circle(count: int structural = 12, radius = 300, sweep = 360, geometry: geometry) {
    pts = geometry |> points(count)
    closed = (e) => abs(sweep) >= 360
    a = pts |> store("t", count <= 1 ? 0 : (closed ? index / count : index / (count - 1)))
    b = a |> store("angle", count <= 1 ? 0 : sweep * (closed ? t : t - 0.5))
    c = b |> store("normal", vec(sin(angle * 0.017453292519943295), -cos(angle * 0.017453292519943295), 0))
    return c |> set_position(normal * radius)
})"},
        // P2 (v4 1.1: concentric and radial): rings of `count`, the first at `radius`, `step` apart; 12 o'clock first,
        // clockwise (as Circle)
        {"polar", R"(group polar(rings: int structural = 3, count: int structural = 12, radius = 100, step = 100, geometry: geometry) {
    pts = geometry |> points(rings * count)
    a = pts |> store("ring", floordiv(index, count))
    b = a |> store("ix", index % count)
    c = b |> store("angle", 360 * ix / count)
    g = c |> set_position(vec((radius + ring * step) * sin(angle * 0.017453292519943295), -(radius + ring * step) * cos(angle * 0.017453292519943295), 0))
    return g
})"},
        // P2: the golden-angle spiral (Vogel) on a disc (shape 0) or a sphere (shape 1, from the top down); t = (i + 0.5) / count
        {"fibonacci", R"(group fibonacci(count: int structural = 100, radius = 300, shape: int structural = 0, geometry: geometry) {
    pts = geometry |> points(count)
    a = pts |> store("angle", index * 137.50776405003785)
    b = a |> store("t", (index + 0.5) / count)
    c = b |> store("h", 1 - 2 * t)
    g = c |> set_position(shape == 0 ? vec(radius * sqrt(t) * sin(angle * 0.017453292519943295), -radius * sqrt(t) * cos(angle * 0.017453292519943295), 0) : vec(radius * sqrt(1 - h * h) * sin(angle * 0.017453292519943295), -radius * h, radius * sqrt(1 - h * h) * cos(angle * 0.017453292519943295)))
    return g
})"},
        // P2: latitude and longitude: a pole at the top, `rows` rings of `cols`, a pole at the bottom (no point twice)
        {"sphere", R"(group sphere(rows: int structural = 8, cols: int structural = 16, radius = 300, geometry: geometry) {
    pts = geometry |> points(rows * cols + 2)
    a = pts |> store("row", index == 0 ? 0 : (index > rows * cols ? rows + 1 : floordiv(index - 1, cols) + 1))
    b = a |> store("ix", index == 0 ? 0 : (index > rows * cols ? 0 : (index - 1) % cols))
    c = b |> store("lat", 180 * row / (rows + 1))
    d = c |> store("lon", 360 * ix / cols)
    g = d |> set_position(vec(radius * sin(lat * 0.017453292519943295) * sin(lon * 0.017453292519943295), -radius * cos(lat * 0.017453292519943295), radius * sin(lat * 0.017453292519943295) * cos(lon * 0.017453292519943295)))
    return g
})"},
        // P2 (v4 1.1): every copy at the same place (the origin); others move them (Scatter, Morph, Modulators)
        {"point", R"(group point(count: int structural = 10, geometry: geometry) {
    pts = geometry |> points(count)
    return pts
})"},
        {"line", R"(group line(count: int structural = 10, offset: float3 = vec(100, 0, 0), geometry: geometry) {
    pts = geometry |> points(count)
    a = pts |> store("t", count <= 1 ? 0.5 : index / (count - 1))
    return a |> set_position((index - (count - 1) / 2) * offset)
})"},
        {"modify", R"(group modify(geometry: geometry, position: float3 = vec(0, 0, 0), rotation: float3 = vec(0, 0, 0), scale = 0, opacity = 0) {
    w = (e) => e.weight
    ep = (e) => e.position
    er = (e) => e.rotation
    es = (e) => e.scale
    eo = (e) => e.opacity
    a = geometry |> set_position(ep + position * w)
    b = a |> set_rotation(er * rot(rotation.x * w, rotation.y * w, rotation.z * w), selection: rotation.x != 0 || rotation.y != 0 || rotation.z != 0)
    c = b |> set_scale(es * max(0, 1 + scale / 100 * w))
    g = c |> set_opacity(clamp(eo * max(0, 1 + opacity / 100 * w), 0, 1))
    return g
})"},
        // the source (Rack v2 5.1): count rows from Layer `layer` (-1 or 0: this layer, one row). A row of one layer
        // stays when its AE field is empty (it draws this layer); of several, the empty ones are left out
        {"layer", R"(group layer(layer: int structural = -1, count: int structural = 1) {
    pts = points(layer < 1 ? 1 : clamp(count, 1, 8))
    g = pts |> set_source(layer < 1 || (count <= 1 && !layer_set(layer)) ? -1 : layer - 1 + index)
    return g |> delete(selection: layer >= 1 && count > 1 && !layer_set(layer + index))
})"},
        // Rack design 3: the copies' positions turned about the parent's origin; their facing stays (replaces Turn)
        {"orbit", R"(group orbit(geometry: geometry, rotation: float3 = vec(0, 0, 0), selection: bool = true) {
    return geometry |> set_position(rot(rotation.x, rotation.y, rotation.z) * position, selection: selection)
})"},
        {"rotate", R"(group rotate(geometry: geometry, rotation: float3 = vec(0, 0, 0), local: bool = false, pivot: int structural = 0, selection: bool = true) {
    a, selected = capture(geometry, selection)
    b, own_axes = capture(a, local)
    c, turn = capture(b, rot(rotation.x, rotation.y, rotation.z))
    facing = (e) => e.rotation
    parent_turn = (e) => own_axes ? facing * turn * inverse(facing) : turn
    d = c |> set_position(parent_turn * position, selection: selected && pivot == 1)
    return d |> set_rotation(own_axes ? facing * turn : turn * facing, selection: selected)
})"},
        {"scale", R"(group scale(geometry: geometry, scale: float3 = vec(100, 100, 100), local: bool = false, pivot: int structural = 0, selection: bool = true) {
    a, selected = capture(geometry, selection)
    b, own_axes = capture(a, local)
    c, factor = capture(b, scale / 100)
    uniform = (e) => sep_x(factor) == sep_y(factor) && sep_y(factor) == sep_z(factor)
    own_scale = (e) => e.scale
    parent_scale = (e) => affine(position: e.position, scale: factor, pivot: e.position)
    d = c |> set_scale(own_scale * factor, selection: selected && (own_axes || uniform))
    f = d |> set_conv(xform_mul(parent_scale, conv()), selection: selected && !own_axes && !uniform)
    return f |> set_position(position * factor, selection: selected && pivot == 1)
})"},
        {"move", R"(group move(geometry: geometry, position: float3 = vec(0, 0, 0), selection: bool = true) {
    return geometry |> set_position(world.position + position, space: world, selection: selection)
})"},
        {"fade", R"(group fade(geometry: geometry, opacity = 100, selection: bool = true) {
    own_opacity = (e) => e.opacity
    return geometry |> set_opacity(own_opacity * (opacity / 100), selection: selection)
})"},
        // Aim the copy's -Y axis outwards: pitch from the XY plane, then turn around Z.
        {"align_outward", R"(group align_outward(geometry: geometry, selection: bool = true) {
    x = (e) => sep_x(e.position)
    y = (e) => sep_y(e.position)
    z = (e) => sep_z(e.position)
    planar = (e) => len(vec(x, y, 0))
    yaw = (e) => planar == 0 ? 0 : atan2(x, -y) * 57.29577951308232
    pitch = (e) => atan2(-z, planar) * 57.29577951308232
    return geometry |> set_rotation(rot(0, 0, yaw) * rot(pitch, 0, 0),
                                    selection: selection && (x != 0 || y != 0 || z != 0))
})"},
    };
    return s;
}

// a group's definition read once (the render threads share it)
const Graph* Template(const std::string& name)
{
    static const std::map<std::string, std::shared_ptr<Graph>> all = [] {
        std::map<std::string, std::shared_ptr<Graph>> m;
        for (const auto& kv : Sources()) {
            auto g = std::make_shared<Graph>();
            std::string n;
            std::vector<Diag> errs;
            if (GroupToGraph(kv.second, g.get(), &n, &errs)) m[kv.first] = g;
            else std::fprintf(stderr, "dx5: built-in group %s does not read: line %d: %s\n", kv.first.c_str(),
                              errs.empty() ? 0 : errs[0].pos.line, errs.empty() ? "?" : errs[0].msg.c_str());
        }
        return m;
    }();
    auto it = all.find(name);
    return it == all.end() ? nullptr : it->second.get();
}

// ---- the C++ stand-ins ----
struct In {
    Evaluator& ev;
    const Node& n;
    bool ok = true;
    double F(const char* name)
    {
        static const GeoPtr none = std::make_shared<Geometry>(MakePoints(0));
        const Column c = ev.Input(n, name, none);
        if (c.size() != 1) ok = false;  // a field: the definition is evaluated instead
        return AsFloat(c.Get(0));
    }
    Vec3 V(const char* name)
    {
        static const GeoPtr none = std::make_shared<Geometry>(MakePoints(0));
        const Column c = ev.Input(n, name, none);
        if (c.size() != 1) ok = false;
        Value v;
        return Convert(c.Get(0), Type::Vector, &v) ? v.v : Vec3{};
    }
    int64_t I(const char* name, int64_t lo, int64_t hi) { return std::clamp<int64_t>(AsInt(ev.Single(n, name)), lo, hi); }
};

void Attr(Geometry& g, const char* name, Type t)
{
    if (!g.attrs.count(name)) g.attrs[name] = MakeColumn(t, g.count, Value::F(0));
}

bool Grid(Evaluator& ev, const Node& n, Geometry* out)
{
    In in{ev, n};
    const int64_t cx = in.I("count_x", 0, 1000000), cy = in.I("count_y", 0, 1000000);
    const double sx = in.F("spacing_x"), sy = in.F("spacing_y");
    if (!in.ok) return false;
    const int64_t total = cx * cy;
    const size_t cnt = ev.Cap((size_t)std::min<int64_t>(total, (int64_t)ev.Ctx().maxElements + 1));
    Geometry g = MakePoints(cnt);
    for (const char* a : {"ix", "iy"}) Attr(g, a, Type::Int);
    for (const char* a : {"u", "v"}) Attr(g, a, Type::Float);
    Column &pos = g.attrs["position"], &ix = g.attrs["ix"], &iy = g.attrs["iy"], &u = g.attrs["u"], &v = g.attrs["v"];
    for (size_t i = 0; i < cnt; ++i) {
        const int64_t x = i % cx, y = i / cx;
        g.id[i] = ev.ElementId(n, i, "pts");
        pos.v[i] = {(x - (cx - 1) * 0.5) * sx, (y - (cy - 1) * 0.5) * sy, 0};
        ix.i[i] = x, iy.i[i] = y;
        u.f[i] = (double)x / (double)std::max<int64_t>(cx - 1, 1);
        v.f[i] = (double)y / (double)std::max<int64_t>(cy - 1, 1);
    }
    *out = std::move(g);
    return true;
}

bool Circle(Evaluator& ev, const Node& n, Geometry* out)
{
    In in{ev, n};
    const int64_t cnt0 = in.I("count", 0, (int64_t)std::min<size_t>(ev.Ctx().maxElements + 1, 1000000));
    const double r = in.F("radius"), sweep = in.F("sweep");
    if (!in.ok) return false;
    const size_t cnt = ev.Cap((size_t)cnt0);
    const bool closed = std::fabs(sweep) >= 360;
    const double steps = static_cast<double>(closed ? cnt0 : cnt0 - 1);
    Geometry g = MakePoints(cnt);
    Attr(g, "angle", Type::Float), Attr(g, "t", Type::Float), Attr(g, "normal", Type::Vector);
    Column &pos = g.attrs["position"], &ang = g.attrs["angle"], &t = g.attrs["t"], &nrm = g.attrs["normal"];
    for (size_t i = 0; i < cnt; i++) {
        const double tt = cnt0 <= 1 ? 0 : static_cast<double>(i) / steps;
        const double a = cnt0 <= 1 ? 0 : sweep * (closed ? tt : tt - 0.5);
        g.id[i] = ev.ElementId(n, i, "pts");
        ang.f[i] = a;
        t.f[i] = tt;
        nrm.v[i] = {std::sin(a * kDeg), -std::cos(a * kDeg), 0};
        pos.v[i] = nrm.v[i] * r;
    }
    *out = std::move(g);
    return true;
}

bool Polar(Evaluator& ev, const Node& n, Geometry* out)
{
    In in{ev, n};
    const int64_t lim = (int64_t)std::min<size_t>(ev.Ctx().maxElements + 1, 1000000);
    const int64_t rings = in.I("rings", 0, lim), count = in.I("count", 0, lim);
    const double r0 = in.F("radius"), step = in.F("step");
    if (!in.ok) return false;
    const size_t cnt = ev.Cap((size_t)std::min<int64_t>(rings * count, lim));
    Geometry g = MakePoints(cnt);
    Attr(g, "ring", Type::Int), Attr(g, "ix", Type::Int), Attr(g, "angle", Type::Float);
    Column &pos = g.attrs["position"], &ring = g.attrs["ring"], &ix = g.attrs["ix"], &ang = g.attrs["angle"];
    for (size_t i = 0; i < cnt; i++) {
        const int64_t rg = (int64_t)i / count, k = (int64_t)i % count;
        const double a = 360.0 * (double)k / (double)count, r = r0 + (double)rg * step;
        g.id[i] = ev.ElementId(n, i, "pts");
        pos.v[i] = {r * std::sin(a * kDeg), -r * std::cos(a * kDeg), 0};
        ring.i[i] = rg, ix.i[i] = k, ang.f[i] = a;
    }
    *out = std::move(g);
    return true;
}

bool Fibonacci(Evaluator& ev, const Node& n, Geometry* out)
{
    In in{ev, n};
    const int64_t cnt0 = in.I("count", 0, (int64_t)std::min<size_t>(ev.Ctx().maxElements + 1, 1000000));
    const double radius = in.F("radius");
    const bool sphere = in.I("shape", 0, 1) == 1;
    if (!in.ok) return false;
    const size_t cnt = ev.Cap((size_t)cnt0);
    Geometry g = MakePoints(cnt);
    Attr(g, "angle", Type::Float), Attr(g, "t", Type::Float), Attr(g, "h", Type::Float);
    Column &pos = g.attrs["position"], &ang = g.attrs["angle"], &tc = g.attrs["t"], &hc = g.attrs["h"];
    for (size_t i = 0; i < cnt; i++) {
        const double a = (double)i * 137.50776405003785, t = ((double)i + 0.5) / (double)cnt0, h = 1 - 2 * t;
        const double s = std::sin(a * 0.017453292519943295), c = std::cos(a * 0.017453292519943295);
        g.id[i] = ev.ElementId(n, i, "pts");
        if (sphere) {
            const double rr = radius * std::sqrt(1 - h * h);
            pos.v[i] = {rr * s, -radius * h, rr * c};
        } else {
            pos.v[i] = {radius * std::sqrt(t) * s, -radius * std::sqrt(t) * c, 0};
        }
        ang.f[i] = a, tc.f[i] = t, hc.f[i] = h;
    }
    *out = std::move(g);
    return true;
}

bool Sphere(Evaluator& ev, const Node& n, Geometry* out)
{
    In in{ev, n};
    const int64_t lim = (int64_t)std::min<size_t>(ev.Ctx().maxElements + 1, 1000000);
    const int64_t rows = in.I("rows", 0, lim), cols = in.I("cols", 0, lim);
    const double radius = in.F("radius");
    if (!in.ok) return false;
    const int64_t ring = rows * cols;
    const size_t cnt = ev.Cap((size_t)std::min<int64_t>(ring + 2, lim));
    Geometry g = MakePoints(cnt);
    Attr(g, "row", Type::Int), Attr(g, "ix", Type::Int), Attr(g, "lat", Type::Float), Attr(g, "lon", Type::Float);
    Column &pos = g.attrs["position"], &rc = g.attrs["row"], &xc = g.attrs["ix"], &la = g.attrs["lat"], &lo = g.attrs["lon"];
    constexpr double D = 0.017453292519943295;
    for (size_t i = 0; i < cnt; i++) {
        const int64_t k = (int64_t)i;
        const int64_t row = k == 0 ? 0 : (k > ring ? rows + 1 : (k - 1) / cols + 1);
        const int64_t ix = k == 0 ? 0 : (k > ring ? 0 : (k - 1) % cols);
        const double lat = 180.0 * (double)row / (double)(rows + 1), lon = 360.0 * (double)ix / (double)cols;
        g.id[i] = ev.ElementId(n, i, "pts");
        pos.v[i] = {radius * std::sin(lat * D) * std::sin(lon * D), -radius * std::cos(lat * D), radius * std::sin(lat * D) * std::cos(lon * D)};
        rc.i[i] = row, xc.i[i] = ix, la.f[i] = lat, lo.f[i] = lon;
    }
    *out = std::move(g);
    return true;
}

bool PointG(Evaluator& ev, const Node& n, Geometry* out)
{
    In in{ev, n};
    const int64_t cnt0 = in.I("count", 0, (int64_t)std::min<size_t>(ev.Ctx().maxElements + 1, 1000000));
    if (!in.ok) return false;
    const size_t cnt = ev.Cap((size_t)cnt0);
    Geometry g = MakePoints(cnt);
    for (size_t i = 0; i < cnt; i++) g.id[i] = ev.ElementId(n, i, "pts");
    *out = std::move(g);
    return true;
}

bool Line(Evaluator& ev, const Node& n, Geometry* out)
{
    In in{ev, n};
    const int64_t cnt0 = in.I("count", 0, (int64_t)std::min<size_t>(ev.Ctx().maxElements + 1, 1000000));
    const Vec3 offset = in.V("offset");
    if (!in.ok) return false;
    const size_t cnt = ev.Cap((size_t)cnt0);
    Geometry g = MakePoints(cnt);
    Attr(g, "t", Type::Float);
    Column &pos = g.attrs["position"], &t = g.attrs["t"];
    const double centre = static_cast<double>(cnt0 - 1) / 2;
    for (size_t i = 0; i < cnt; i++) {
        g.id[i] = ev.ElementId(n, i, "pts");
        pos.v[i] = offset * (static_cast<double>(i) - centre);
        t.f[i] = cnt0 <= 1 ? 0.5 : static_cast<double>(i) / static_cast<double>(cnt0 - 1);
    }
    *out = std::move(g);
    return true;
}

bool ModifyG(Evaluator& ev, const Node& n, Geometry* out)
{
    In in{ev, n};
    const Vec3 dp = in.V("position");
    const Vec3 ra = in.V("rotation");
    const double dr[3] = {ra.x, ra.y, ra.z};
    const double ds = in.F("scale") / 100.0, dop = in.F("opacity") / 100.0;
    if (!in.ok) return false;
    Geometry g = *ev.InputGeo(n, "geometry");
    Column &pos = g.attrs["position"], &rot = g.attrs["rotation"], &scl = g.attrs["scale"], &op = g.attrs["opacity"], &wt = g.attrs["weight"];
    for (size_t i = 0; i < g.count; i++) {
        const double w = wt.f[i];
        pos.v[i] = pos.v[i] + dp * w;
        if (dr[0] != 0 || dr[1] != 0 || dr[2] != 0) rot.r[i] = rot.r[i] * RotXYZ(dr[0] * w, dr[1] * w, dr[2] * w);
        const double ks = std::max(0.0, 1 + ds * w);
        scl.v[i] = scl.v[i] * ks;
        op.f[i] = std::clamp(op.f[i] * std::max(0.0, 1 + dop * w), 0.0, 1.0);
    }
    *out = std::move(g);
    return true;
}

}  // namespace

const std::string* GroupSource(const std::string& name)
{
    auto it = Sources().find(name);
    return it == Sources().end() ? nullptr : &it->second;
}

bool NativeGroup(Evaluator& ev, const Node& n, Geometry* out)
{
    const std::string& t = n.type;
    if (t == "grid") return Grid(ev, n, out);
    if (t == "circle") return Circle(ev, n, out);
    if (t == "polar") return Polar(ev, n, out);
    if (t == "fibonacci") return Fibonacci(ev, n, out);
    if (t == "sphere") return Sphere(ev, n, out);
    if (t == "point") return PointG(ev, n, out);
    if (t == "line") return Line(ev, n, out);
    if (t == "modify") return ModifyG(ev, n, out);
    return false;
}

bool GroupByDefinition(Evaluator& ev, const Node& n, Geometry* out)
{
    const Graph* tmpl = Template(n.type);
    if (!tmpl || !tmpl->OutputNode()) return false;
    Evaluator sub(*tmpl, ev.Ctx(), ev.Result());
    sub.BindGroup(&ev, &n);
    *out = *sub.InputGeo(*tmpl->OutputNode(), "geometry");
    return true;
}

// groups inside groups: a limit on the depth (a graph whose groups call round in a ring stops with a warning)
struct Depth {
    static int& N()
    {
        thread_local int n = 0;
        return n;
    }
    bool ok;
    Depth() : ok(++N() <= 64) {}
    ~Depth() { --N(); }
};

namespace {

bool HasInnerLevel(const Geometry& g, const std::string& prefix, std::unordered_set<const Geometry*>& seen)
{
    const size_t count = std::min(g.count, g.child.size());
    for (size_t k = 0; k < count; ++k) {
        const GeoPtr& child = ChildAt(g, k);
        if (child && seen.insert(child.get()).second &&
            (child->level.compare(0, prefix.size(), prefix) == 0 || HasInnerLevel(*child, prefix, seen))) return true;
    }
    return false;
}

}  // namespace

GeoPtr UserGroupGeo(Evaluator& ev, const Node& n, int output)
{
    Depth depth;
    if (!depth.ok) {
        ev.Warn(n.key + ": groups call each other too deep");
        return nullptr;
    }
    const UserGroup* u = ev.UserGroupOf(n.type);
    if (!u || !u->body || output < 0 || output >= (int)u->def.outputs.size()) return nullptr;
    const Node* ret = nullptr;
    for (const Node& x : u->body->nodes)
        if (x.type == "group_output") ret = &x;
    if (!ret) return nullptr;
    Evaluator sub(*u->body, ev.Ctx(), ev.Result());
    sub.BindGroup(&ev, &n);
    GeoPtr out = sub.InputGeo(*ret, u->def.outputs[output].name);

    const std::string path = ev.KeyPath(n);
    const std::string prefix = path + "/";
    if (out->level.compare(0, prefix.size(), prefix) == 0) {
        std::unordered_set<const Geometry*> seen;
        if (!HasInnerLevel(*out, prefix, seen)) {
            auto renamed = std::make_shared<Geometry>(*out);
            renamed->aliases.push_back(renamed->level);
            renamed->level = path;
            out = std::move(renamed);
        }
    }
    return out;
}

bool UserGroupValue(Evaluator& ev, const Node& n, int output, const GeoPtr& ctx, Column* out)
{
    Depth depth;
    if (!depth.ok) {
        ev.Warn(n.key + ": groups call each other too deep");
        return false;
    }
    const UserGroup* u = ev.UserGroupOf(n.type);
    if (!u || !u->body || output < 0 || output >= (int)u->def.outputs.size()) return false;
    const Node* ret = nullptr;
    for (const Node& x : u->body->nodes)
        if (x.type == "group_output") ret = &x;
    if (!ret) return false;
    Evaluator sub(*u->body, ev.Ctx(), ev.Result());
    sub.BindGroup(&ev, &n);
    *out = sub.Input(*ret, u->def.outputs[output].name, ctx);
    return true;
}

namespace {

InputDef F(const char* n, double d, double lo, double hi, const char* ctx)
{
    InputDef i;
    i.name = n, i.type = Type::Float, i.dflt = Value::F(d), i.softMin = lo, i.softMax = hi, i.field = true, i.context = ctx;
    return i;
}
InputDef I(const char* n, int64_t d, double lo, double hi, const char* choices = "")
{
    InputDef i;
    i.name = n, i.type = Type::Int, i.dflt = Value::I(d), i.softMin = lo, i.softMax = hi, i.structural = true;
    i.choices = choices;
    return i;
}
InputDef V(const char* n, const char* ctx)
{
    InputDef i;
    i.name = n, i.type = Type::Vector, i.dflt = Value::V({0, 0, 0}), i.softMin = -1000, i.softMax = 1000, i.field = true;
    i.context = ctx;
    return i;
}
// a vector input with its default and slider (Rack design 6.6: one input for X / Y / Z)
InputDef VD(const char* n, Vec3 d, double lo, double hi, const char* ctx)
{
    InputDef i = V(n, ctx);
    i.dflt = Value::V(d), i.softMin = lo, i.softMax = hi;
    return i;
}
InputDef G(const char* name = "geometry")
{
    InputDef i;
    i.name = name, i.type = Type::Geometry;
    return i;
}
NodeDef Group(const char* name, const char* label, const char* cat, std::vector<InputDef> in)
{
    NodeDef d;
    d.name = name, d.label = label, d.category = cat, d.inputs = std::move(in), d.group = true;
    d.outputs = {{"geometry", Type::Geometry, false}};
    return d;
}

}  // namespace

std::vector<NodeDef> GroupDefs()
{
    std::vector<NodeDef> d;
    d.push_back(Group("grid", "Grid", "Generate",
                      {I("count_x", 5, 1, 50), I("count_y", 5, 1, 50),
                       F("spacing_x", 100, 0, 400, "make"), F("spacing_y", 100, 0, 400, "make"), G()}));
    d.push_back(Group("circle", "Circle", "Generate",
                      {I("count", 12, 1, 100), F("radius", 300, 0, 1000, "make"), F("sweep", 360, 0, 360, "make"), G()}));
    d.push_back(Group("polar", "Polar", "Generate",
                      {I("rings", 3, 1, 50), I("count", 12, 1, 100), F("radius", 100, 0, 1000, "make"), F("step", 100, 0, 1000, "make"),
                       G()}));
    d.push_back(Group("point", "Point", "Generate", {I("count", 10, 1, 1000), G()}));
    d.push_back(Group("sphere", "Sphere", "Generate",
                      {I("rows", 8, 1, 50), I("cols", 16, 1, 100), F("radius", 300, 0, 1000, "make"), G()}));
    d.push_back(Group("fibonacci", "Fibonacci", "Generate",
                      {I("count", 100, 1, 1000), F("radius", 300, 0, 1000, "make"), I("shape", 0, 0, 1, "Disc|Sphere"), G()}));
    d.push_back(Group("line", "Line", "Generate",
                      {I("count", 10, 1, 100), VD("offset", {100, 0, 0}, -2000, 2000, "make"), G()}));
    d.push_back(Group("modify", "Modify", "Set",
                      {G(), V("position", "geometry"), VD("rotation", {0, 0, 0}, -180, 180, "geometry"),
                       F("scale", 0, -100, 200, "geometry"), F("opacity", 0, -100, 100, "geometry")}));
    {
        InputDef sel;
        sel.name = "selection", sel.type = Type::Bool, sel.dflt = Value::B(true), sel.field = true, sel.context = "geometry";
        d.push_back(Group("orbit", "Orbit", "Set", {G(), VD("rotation", {0, 0, 0}, -180, 180, "geometry"), sel}));
        d.push_back(Group("align_outward", "Align Outward", "Set", {G(), sel}));
        InputDef local = sel;
        local.name = "local", local.label = "Local Space", local.dflt = Value::B(false);
        const InputDef pivot = I("pivot", 0, 0, 1, "Each Copy|Origin");
        d.push_back(Group("rotate", "Rotate", "Set",
                          {G(), VD("rotation", {0, 0, 0}, -180, 180, "geometry"), local, pivot, sel}));
        d.push_back(Group("scale", "Scale", "Set",
                          {G(), VD("scale", {100, 100, 100}, 0, 200, "geometry"), local, pivot, sel}));
        d.push_back(Group("move", "Move", "Set", {G(), V("position", "geometry"), sel}));
        d.push_back(Group("fade", "Fade", "Set", {G(), F("opacity", 100, 0, 100, "geometry"), sel}));
    }
    // a Layer: still read by the Choose and an arrangement's geometry (Evaluator::Chosen, PlaceInput) until plan C
    d.push_back(Group("layer", "Layer", "Geometry", {I("layer", -1, -1, 8), I("count", 1, 1, 8)}));
    return d;
}

}  // namespace dx5
