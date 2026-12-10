// DupliX 2 (design 04): the built-in groups' definitions in code, and evaluating a group call (a built-in group or
// the user's) from its body. Each definition is read once; the inputs' names and defaults are the table's
// (dx6_nodes.cpp, GroupDefs). Rotate and Scale turn and widen about `origin` (plan E, decision 7).
#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <memory>

#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"

namespace dx5 {

namespace {

// D = degrees to radians; the copies of a placement start at 12 o'clock (-y) and go clockwise
const std::map<std::string, std::string>& Sources()
{
    static const std::map<std::string, std::string> s = {
        {"grid", R"(grid = (count_x: 5, count_y: 5, spacing_x: 100.0, spacing_y: 100.0) =>
    points(clamp(count_x, 0, 1000000) * clamp(count_y, 0, 1000000))
      |> @{ @ix = @index % count_x; @iy = floordiv(@index, count_x) }
      |> @{ @u = @ix / max(count_x - 1, 1); @v = @iy / max(count_y - 1, 1);
            @x = (@ix - (count_x - 1) / 2) * spacing_x; @y = (@iy - (count_y - 1) / 2) * spacing_y };)"},
        {"circle", R"(circle = (count: 12, radius: 300.0, sweep: 360.0) =>
    points(count)
      |> @{ @t = count <= 1 ? 0 : (abs(sweep) >= 360 ? @index / count : @index / (count - 1)) }
      |> @{ @angle = count <= 1 ? 0 : sweep * (abs(sweep) >= 360 ? @t : @t - 0.5) }
      |> @{ @normal = vec(sin(@angle * 0.017453292519943295), -cos(@angle * 0.017453292519943295), 0) }
      |> @{ @position = @normal * radius };)"},
        {"polar", R"(polar = (rings: 3, count: 12, radius: 100.0, step: 100.0) =>
    points(rings * count)
      |> @{ @ring = floordiv(@index, count); @ix = @index % count }
      |> @{ @angle = 360 * @ix / count }
      |> @{ @position = vec((radius + @ring * step) * sin(@angle * 0.017453292519943295),
                            -(radius + @ring * step) * cos(@angle * 0.017453292519943295), 0) };)"},
        {"fibonacci", R"(fibonacci = (count: 100, radius: 300.0, shape: 0) =>
    points(count)
      |> @{ @angle = @index * 137.50776405003785; @t = (@index + 0.5) / count }
      |> @{ @h = 1 - 2 * @t }
      |> @{ @position = shape == 0
              ? vec(radius * sqrt(@t) * sin(@angle * 0.017453292519943295), -radius * sqrt(@t) * cos(@angle * 0.017453292519943295), 0)
              : vec(radius * sqrt(1 - @h * @h) * sin(@angle * 0.017453292519943295), -radius * @h,
                    radius * sqrt(1 - @h * @h) * cos(@angle * 0.017453292519943295)) };)"},
        {"sphere", R"(sphere = (rows: 8, cols: 16, radius: 300.0) =>
    points(rows * cols + 2)
      |> @{ @row = @index == 0 ? 0 : (@index > rows * cols ? rows + 1 : floordiv(@index - 1, cols) + 1);
            @ix = @index == 0 ? 0 : (@index > rows * cols ? 0 : (@index - 1) % cols) }
      |> @{ @lat = 180 * @row / (rows + 1); @lon = 360 * @ix / cols }
      |> @{ @position = vec(radius * sin(@lat * 0.017453292519943295) * sin(@lon * 0.017453292519943295),
                            -radius * cos(@lat * 0.017453292519943295),
                            radius * sin(@lat * 0.017453292519943295) * cos(@lon * 0.017453292519943295)) };)"},
        {"point", R"(point = (count: 10) => points(count);)"},
        {"line", R"(line = (count: 10, offset: vec(100, 0, 0)) =>
    points(count) |> @{ @t = count <= 1 ? 0.5 : @index / (count - 1); @position = (@index - (count - 1) / 2) * offset };)"},
        {"modify", R"(modify = (position: vec(0, 0, 0), rotation: vec(0, 0, 0), scale: 0.0, opacity: 0.0) =>
    @{ @position = @position + position * @weight;
       @rotation = @rotation * rot(rotation.x * @weight, rotation.y * @weight, rotation.z * @weight);
       @scale = @scale * max(0, 1 + scale / 100 * @weight);
       @opacity = clamp(@opacity * max(0, 1 + opacity / 100 * @weight), 0, 1) };)"},
        {"orbit", R"(orbit = (rotation: vec(0, 0, 0), selection: true) =>
    set_attr(selection: selection, @{ @position = rot(rotation.x, rotation.y, rotation.z) * @position });)"},
        {"rotate", R"(rotate = (rotation: vec(0, 0, 0), local: false, selection: true) =>
    set_attr(selection: selection, @{
        @position = origin + (local ? @rotation * rot(rotation.x, rotation.y, rotation.z) * inverse(@rotation)
                                    : rot(rotation.x, rotation.y, rotation.z)) * (@position - origin);
        @rotation = local ? @rotation * rot(rotation.x, rotation.y, rotation.z) : rot(rotation.x, rotation.y, rotation.z) * @rotation });)"},
        {"scale", R"(scale = (scale: vec(100, 100, 100), local: false, selection: true) =>
    set_attr(selection: selection && (local || (scale.x == scale.y && scale.y == scale.z)), @{ @scale = @scale * (scale / 100) })
      |> set_attr(selection: selection && !local && !(scale.x == scale.y && scale.y == scale.z),
                  @{ @conv = xform_mul(affine(position: @position, scale: scale / 100, pivot: @position), @conv) })
      |> set_attr(selection: selection, @{ @position = origin + (@position - origin) * (scale / 100) });)"},
        {"move", R"(move = (position: vec(0, 0, 0), selection: true) =>
    set_attr(selection: selection, @{ @world.position = @world.position + position });)"},
        {"fade", R"(fade = (opacity: 100.0, selection: true) =>
    set_attr(selection: selection, @{ @opacity = @opacity * (opacity / 100) });)"},
        // the copy's -Y axis outwards: pitch from the XY plane, then turn around Z
        {"align_outward", R"(align_outward = (selection: true) =>
    set_attr(selection: selection && (@x != 0 || @y != 0 || @z != 0), @{
        @rotation = rot(0, 0, len(vec(@x, @y, 0)) == 0 ? 0 : atan2(@x, -@y) * 57.29577951308232)
                  * rot(atan2(-@z, len(vec(@x, @y, 0))) * 57.29577951308232, 0, 0) });)"},
    };
    return s;
}

// a definition as code that reads: the group under the name g (a built-in name cannot be defined), then a call
std::string Readable(const std::string& name, const std::string& src) { return "g" + src.substr(name.size()) + "\ng();"; }

struct Body {
    std::shared_ptr<const Graph> graph;
    uint32_t result = 0;
};

// a built-in group's definition read once (the render threads share it); null if it has none
const Body* Template(const std::string& name)
{
    static const std::map<std::string, Body> all = [] {
        std::map<std::string, Body> m;
        for (const auto& kv : Sources()) {
            Graph g;
            std::vector<Diag> errors, notes;
            if (!CodeToGraph(Readable(kv.first, kv.second), Graph(), &g, &errors, &notes)) continue;  // test: geo_builtin_definitions_read
            const UserGroup* u = FindUserGroup(g, "g");
            if (u && u->body) m[kv.first] = {u->body, u->result};
        }
        return m;
    }();
    auto it = all.find(name);
    return it == all.end() ? nullptr : &it->second;
}

}  // namespace

// The definitions that do not read (for the test).
std::vector<std::string> BuiltinDefinitionErrors()
{
    std::vector<std::string> out;
    for (const auto& kv : Sources()) {
        Graph g;
        std::vector<Diag> errors, notes;
        if (!CodeToGraph(Readable(kv.first, kv.second), Graph(), &g, &errors, &notes))
            out.push_back(kv.first + ": " + std::to_string(errors.empty() ? 0 : errors[0].pos.line) + ":" +
                          std::to_string(errors.empty() ? 0 : errors[0].pos.col) + " " + (errors.empty() ? "" : errors[0].msg));
    }
    return out;
}

bool BuiltinGroupBody(const std::string& name, std::shared_ptr<const Graph>* body, uint32_t* result)
{
    const Body* b = Template(name);
    if (!b) return false;
    *body = b->graph, *result = b->result;
    return true;
}

const std::string* GroupSource(const std::string& name)
{
    auto it = Sources().find(name);
    return it == Sources().end() ? nullptr : &it->second;
}

// ---- the table entries (design 04; the values of the current core's dx5_groups.cpp, without pivot) ----
namespace {

InputDef Geo()
{
    InputDef i;
    i.name = "geometry", i.type = Type::Geometry, i.dflt.type = Type::Geometry;
    return i;
}
InputDef GF(const char* n, double d, double lo, double hi)
{
    InputDef i;
    i.name = n, i.type = Type::Float, i.dflt = Value::F(d), i.field = true, i.softMin = lo, i.softMax = hi;
    return i;
}
InputDef GI(const char* n, int64_t d, double lo, double hi, const char* choices = "")
{
    InputDef i;
    i.name = n, i.type = Type::Int, i.dflt = Value::I(d), i.structural = true, i.softMin = lo, i.softMax = hi;
    i.choices = choices;
    return i;
}
InputDef GV(const char* n, Vec3 d, double lo, double hi)
{
    InputDef i;
    i.name = n, i.type = Type::Vector, i.dflt = Value::V(d), i.field = true, i.softMin = lo, i.softMax = hi;
    return i;
}
InputDef GB(const char* n, bool d, const char* label = "")
{
    InputDef i;
    i.name = n, i.type = Type::Bool, i.dflt = Value::B(d), i.field = true, i.label = label;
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
                      {GI("count_x", 5, 1, 50), GI("count_y", 5, 1, 50), GF("spacing_x", 100, 0, 400),
                       GF("spacing_y", 100, 0, 400), Geo()}));
    d.push_back(Group("circle", "Circle", "Generate",
                      {GI("count", 12, 1, 100), GF("radius", 300, 0, 1000), GF("sweep", 360, 0, 360), Geo()}));
    d.push_back(Group("polar", "Polar", "Generate",
                      {GI("rings", 3, 1, 50), GI("count", 12, 1, 100), GF("radius", 100, 0, 1000), GF("step", 100, 0, 1000),
                       Geo()}));
    d.push_back(Group("point", "Point", "Generate", {GI("count", 10, 1, 1000), Geo()}));
    d.push_back(Group("sphere", "Sphere", "Generate",
                      {GI("rows", 8, 1, 50), GI("cols", 16, 1, 100), GF("radius", 300, 0, 1000), Geo()}));
    d.push_back(Group("fibonacci", "Fibonacci", "Generate",
                      {GI("count", 100, 1, 1000), GF("radius", 300, 0, 1000), GI("shape", 0, 0, 1, "Disc|Sphere"), Geo()}));
    d.push_back(Group("line", "Line", "Generate", {GI("count", 10, 1, 100), GV("offset", {100, 0, 0}, -2000, 2000), Geo()}));
    d.push_back(Group("modify", "Modify", "Set",
                      {Geo(), GV("position", {0, 0, 0}, -1000, 1000), GV("rotation", {0, 0, 0}, -180, 180),
                       GF("scale", 0, -100, 200), GF("opacity", 0, -100, 100)}));
    d.push_back(Group("orbit", "Orbit", "Set", {Geo(), GV("rotation", {0, 0, 0}, -180, 180), GB("selection", true)}));
    d.push_back(Group("align_outward", "Align Outward", "Set", {Geo(), GB("selection", true)}));
    d.push_back(Group("rotate", "Rotate", "Set",
                      {Geo(), GV("rotation", {0, 0, 0}, -180, 180), GB("local", false, "Local Space"), GB("selection", true)}));
    d.push_back(Group("scale", "Scale", "Set",
                      {Geo(), GV("scale", {100, 100, 100}, 0, 200), GB("local", false, "Local Space"), GB("selection", true)}));
    d.push_back(Group("move", "Move", "Set", {Geo(), GV("position", {0, 0, 0}, -1000, 1000), GB("selection", true)}));
    d.push_back(Group("fade", "Fade", "Set", {Geo(), GF("opacity", 100, 0, 100), GB("selection", true)}));
    return d;
}

// ---- the C++ stand-ins of the placements: the definitions' arithmetic in the same order ----
namespace {

constexpr double kD = 0.017453292519943295;

double Div(double p, double q) { return q == 0 ? 0.0 : p / q; }  // the `/` of the expressions
int64_t FloorDivI(int64_t a, int64_t b)
{
    if (b == 0) return 0;
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}
int64_t FloorModI(int64_t a, int64_t b) { return b == 0 ? 0 : a - FloorDivI(a, b) * b; }
double Sqrt(double p) { return p > 0 ? std::sqrt(p) : 0.0; }

Column& Named(Geometry& g, const char* name, Type t)
{
    Value fill;
    fill.type = t;
    return g.attrs.emplace(name, MakeColumn(t, g.count, fill)).first->second;
}

}  // namespace

bool Evaluator::NativeGroup(const Node& n, GeoIn* out)
{
    const std::string& t = n.type;
    static const char* placements[] = {"grid", "circle", "polar", "fibonacci", "sphere", "point", "line"};
    if (std::find(std::begin(placements), std::end(placements), t) == std::end(placements)) return false;
    const FieldScope& sc = scope_;
    const GeoIn in = InputGeo(n);
    auto I = [&](const char* name) { return AsInt(Single(n, name, sc)); };
    auto Make = [&](int64_t want) { return MakeCopies(Cap(static_cast<size_t>(std::max<int64_t>(0, want))), UnitKey("points"), in); };
    std::shared_ptr<Geometry> g;
    if (t == "grid") {
        const int64_t cx = I("count_x"), cy = I("count_y");
        g = Make(std::clamp<int64_t>(cx, 0, 1000000) * std::clamp<int64_t>(cy, 0, 1000000));
        const size_t cnt = g->count;
        // each block's fields read what the blocks before it wrote (final review I5)
        Column &ix = Named(*g, "ix", Type::Int), &iy = Named(*g, "iy", Type::Int);
        for (size_t i = 0; i < cnt; i++) ix.i[i] = FloorModI((int64_t)i, cx), iy.i[i] = FloorDivI((int64_t)i, cx);
        const Column sx = Input(n, "spacing_x", *g, sc), sy = Input(n, "spacing_y", *g, sc);
        Column &u = Named(*g, "u", Type::Float), &v = Named(*g, "v", Type::Float);
        Column& p = g->attrs.at("position");
        for (size_t i = 0; i < cnt; i++) {
            u.f[i] = Div((double)ix.i[i], (double)std::max<int64_t>(cx - 1, 1));
            v.f[i] = Div((double)iy.i[i], (double)std::max<int64_t>(cy - 1, 1));
            p.v[i].x = ((double)ix.i[i] - Div((double)(cx - 1), 2)) * AsFloat(sx.Get(i));
            p.v[i].y = ((double)iy.i[i] - Div((double)(cy - 1), 2)) * AsFloat(sy.Get(i));
        }
    } else if (t == "circle") {
        const int64_t count = I("count");
        g = Make(count);
        const size_t cnt = g->count;
        // sweep is read in the blocks of @t and of @angle, radius in the last one (final review I5)
        const Column sweepT = Input(n, "sweep", *g, sc);
        Column& tc = Named(*g, "t", Type::Float);
        for (size_t i = 0; i < cnt; i++) {
            const bool closed = std::fabs(AsFloat(sweepT.Get(i))) >= 360;
            tc.f[i] = count <= 1 ? 0.0 : (closed ? Div((double)i, (double)count) : Div((double)i, (double)(count - 1)));
        }
        const Column sweepA = Input(n, "sweep", *g, sc);
        Column &ac = Named(*g, "angle", Type::Float), &nc = Named(*g, "normal", Type::Vector);
        for (size_t i = 0; i < cnt; i++) {
            const double sw = AsFloat(sweepA.Get(i));
            ac.f[i] = count <= 1 ? 0.0 : sw * (std::fabs(sw) >= 360 ? tc.f[i] : tc.f[i] - 0.5);
            nc.v[i] = {std::sin(ac.f[i] * kD), -std::cos(ac.f[i] * kD), 0};
        }
        const Column radius = Input(n, "radius", *g, sc);
        Column& p = g->attrs.at("position");
        for (size_t i = 0; i < cnt; i++) {
            const double r = AsFloat(radius.Get(i));
            p.v[i] = {nc.v[i].x * r, nc.v[i].y * r, nc.v[i].z * r};
        }
    } else if (t == "polar") {
        const int64_t rings = I("rings"), count = I("count");
        g = Make(rings * count);
        const size_t cnt = g->count;
        Column &rc = Named(*g, "ring", Type::Int), &ic = Named(*g, "ix", Type::Int), &ac = Named(*g, "angle", Type::Float);
        for (size_t i = 0; i < cnt; i++) {
            rc.i[i] = FloorDivI((int64_t)i, count), ic.i[i] = FloorModI((int64_t)i, count);
            ac.f[i] = Div((double)(360 * ic.i[i]), (double)count);
        }
        const Column radius = Input(n, "radius", *g, sc), step = Input(n, "step", *g, sc);
        Column& p = g->attrs.at("position");
        for (size_t i = 0; i < cnt; i++) {
            const double reach = AsFloat(radius.Get(i)) + (double)rc.i[i] * AsFloat(step.Get(i));
            p.v[i] = {reach * std::sin(ac.f[i] * kD), -reach * std::cos(ac.f[i] * kD), 0};
        }
    } else if (t == "fibonacci") {
        const int64_t count = I("count"), shape = I("shape");
        g = Make(count);
        const size_t cnt = g->count;
        Column &ac = Named(*g, "angle", Type::Float), &tc = Named(*g, "t", Type::Float), &hc = Named(*g, "h", Type::Float);
        for (size_t i = 0; i < cnt; i++) {
            ac.f[i] = (double)i * 137.50776405003785;
            tc.f[i] = Div((double)i + 0.5, (double)count);
            hc.f[i] = 1 - 2 * tc.f[i];
        }
        const Column radius = Input(n, "radius", *g, sc);
        Column& p = g->attrs.at("position");
        for (size_t i = 0; i < cnt; i++) {
            const double r = AsFloat(radius.Get(i)), a = ac.f[i] * kD, h = hc.f[i];
            if (shape == 0) p.v[i] = {r * Sqrt(tc.f[i]) * std::sin(a), -r * Sqrt(tc.f[i]) * std::cos(a), 0};
            else p.v[i] = {r * Sqrt(1 - h * h) * std::sin(a), -r * h, r * Sqrt(1 - h * h) * std::cos(a)};
        }
    } else if (t == "sphere") {
        const int64_t rows = I("rows"), cols = I("cols");
        g = Make(rows * cols + 2);
        const size_t cnt = g->count;
        Column &rc = Named(*g, "row", Type::Int), &ic = Named(*g, "ix", Type::Int);
        Column &lat = Named(*g, "lat", Type::Float), &lon = Named(*g, "lon", Type::Float);
        for (size_t i = 0; i < cnt; i++) {
            const int64_t k = (int64_t)i;
            rc.i[i] = k == 0 ? 0 : (k > rows * cols ? rows + 1 : FloorDivI(k - 1, cols) + 1);
            ic.i[i] = k == 0 ? 0 : (k > rows * cols ? 0 : FloorModI(k - 1, cols));
            lat.f[i] = Div((double)(180 * rc.i[i]), (double)(rows + 1));
            lon.f[i] = Div((double)(360 * ic.i[i]), (double)cols);
        }
        const Column radius = Input(n, "radius", *g, sc);
        Column& p = g->attrs.at("position");
        for (size_t i = 0; i < cnt; i++) {
            const double r = AsFloat(radius.Get(i));
            p.v[i] = {r * std::sin(lat.f[i] * kD) * std::sin(lon.f[i] * kD), -r * std::cos(lat.f[i] * kD),
                      r * std::sin(lat.f[i] * kD) * std::cos(lon.f[i] * kD)};
        }
    } else if (t == "point") {
        g = Make(I("count"));
    } else if (t == "line") {
        const int64_t count = I("count");
        g = Make(count);
        const size_t cnt = g->count;
        const Column offset = Input(n, "offset", *g, sc);
        Column& tc = Named(*g, "t", Type::Float);
        Column& p = g->attrs.at("position");
        for (size_t i = 0; i < cnt; i++) {
            tc.f[i] = count <= 1 ? 0.5 : Div((double)i, (double)(count - 1));
            const double s = (double)i - Div((double)(count - 1), 2);
            Value o;
            if (!Convert(offset.Get(i), Type::Vector, &o)) o = Value::V({});
            p.v[i] = {s * o.v.x, s * o.v.y, s * o.v.z};
        }
    }
    *out = GeoIn{g};
    return true;
}

GeoIn Evaluator::GroupCall(const Node& n)
{
    std::shared_ptr<const Graph> body;
    uint32_t result = 0;
    const UserGroup* user = FindUserGroup(g_, n.type);
    if (user) {
        body = user->body, result = user->result;
    } else {
        if (!ctx_->groupsByDefinition) {
            GeoIn out;
            if (NativeGroup(n, &out)) return out;
        }
        if (const Body* b = Template(n.type)) body = b->graph, result = b->result;
    }
    if (!body) {
        Warn("no definition of " + n.type);
        return InputGeo(n);
    }
    // the group's Seed (plan E, decision 6): another value than its default mixes the seeds inside
    bool mix = false;
    uint64_t callSeed = 0;
    if (const NodeDef* d = Def(n.type); d && d->Input("seed") >= 0) {
        const int64_t s = Seed(AsInt(Single(n, "seed", scope_)));
        if (s != AsInt(d->inputs[d->Input("seed")].dflt)) mix = true, callSeed = static_cast<uint64_t>(s);
    }
    // the body's chain receives what the call receives; its parameters read the call's inputs
    Evaluator sub(*body, *ctx_, res_);
    sub.BindGroup(this, &n);
    sub.scope_ = scope_;
    sub.mixSeed_ = mix;
    sub.callSeed_ = callSeed;
    sub.SetBase(InputGeo(n));
    return sub.GeoOf(result, 0);
}

}  // namespace dx5
