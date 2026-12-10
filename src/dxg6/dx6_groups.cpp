// DupliX 2 (design 04): the built-in groups' definitions in code, and evaluating a group call (a built-in group or
// the user's) from its body. Each definition is read once; the inputs' names and defaults are the table's
// (dx6_nodes.cpp, GroupDefs). Rotate and Scale turn and widen about `origin` (plan E, decision 7).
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
        {"grid", R"(g = (count_x: 5, count_y: 5, spacing_x: 100.0, spacing_y: 100.0) =>
    points(clamp(count_x, 0, 1000000) * clamp(count_y, 0, 1000000))
      |> @{ @ix = @index % count_x; @iy = floordiv(@index, count_x) }
      |> @{ @u = @ix / max(count_x - 1, 1); @v = @iy / max(count_y - 1, 1);
            @x = (@ix - (count_x - 1) / 2) * spacing_x; @y = (@iy - (count_y - 1) / 2) * spacing_y };
g();)"},
        {"circle", R"(g = (count: 12, radius: 300.0, sweep: 360.0) =>
    points(count)
      |> @{ @t = count <= 1 ? 0 : (abs(sweep) >= 360 ? @index / count : @index / (count - 1)) }
      |> @{ @angle = count <= 1 ? 0 : sweep * (abs(sweep) >= 360 ? @t : @t - 0.5) }
      |> @{ @normal = vec(sin(@angle * 0.017453292519943295), -cos(@angle * 0.017453292519943295), 0) }
      |> @{ @position = @normal * radius };
g();)"},
        {"polar", R"(g = (rings: 3, count: 12, radius: 100.0, step: 100.0) =>
    points(rings * count)
      |> @{ @ring = floordiv(@index, count); @ix = @index % count }
      |> @{ @angle = 360 * @ix / count }
      |> @{ @position = vec((radius + @ring * step) * sin(@angle * 0.017453292519943295),
                            -(radius + @ring * step) * cos(@angle * 0.017453292519943295), 0) };
g();)"},
        {"fibonacci", R"(g = (count: 100, radius: 300.0, shape: 0) =>
    points(count)
      |> @{ @angle = @index * 137.50776405003785; @t = (@index + 0.5) / count }
      |> @{ @h = 1 - 2 * @t }
      |> @{ @position = shape == 0
              ? vec(radius * sqrt(@t) * sin(@angle * 0.017453292519943295), -radius * sqrt(@t) * cos(@angle * 0.017453292519943295), 0)
              : vec(radius * sqrt(1 - @h * @h) * sin(@angle * 0.017453292519943295), -radius * @h,
                    radius * sqrt(1 - @h * @h) * cos(@angle * 0.017453292519943295)) };
g();)"},
        {"sphere", R"(g = (rows: 8, cols: 16, radius: 300.0) =>
    points(rows * cols + 2)
      |> @{ @row = @index == 0 ? 0 : (@index > rows * cols ? rows + 1 : floordiv(@index - 1, cols) + 1);
            @ix = @index == 0 ? 0 : (@index > rows * cols ? 0 : (@index - 1) % cols) }
      |> @{ @lat = 180 * @row / (rows + 1); @lon = 360 * @ix / cols }
      |> @{ @position = vec(radius * sin(@lat * 0.017453292519943295) * sin(@lon * 0.017453292519943295),
                            -radius * cos(@lat * 0.017453292519943295),
                            radius * sin(@lat * 0.017453292519943295) * cos(@lon * 0.017453292519943295)) };
g();)"},
        {"point", R"(g = (count: 10) => points(count);
g();)"},
        {"line", R"(g = (count: 10, offset: vec(100, 0, 0)) =>
    points(count) |> @{ @t = count <= 1 ? 0.5 : @index / (count - 1); @position = (@index - (count - 1) / 2) * offset };
g();)"},
        {"modify", R"(g = (position: vec(0, 0, 0), rotation: vec(0, 0, 0), scale: 0.0, opacity: 0.0) =>
    @{ @position = @position + position * @weight;
       @rotation = @rotation * rot(rotation.x * @weight, rotation.y * @weight, rotation.z * @weight);
       @scale = @scale * max(0, 1 + scale / 100 * @weight);
       @opacity = clamp(@opacity * max(0, 1 + opacity / 100 * @weight), 0, 1) };
g();)"},
        {"orbit", R"(g = (rotation: vec(0, 0, 0), selection: true) =>
    set_attr(selection: selection, @{ @position = rot(rotation.x, rotation.y, rotation.z) * @position });
g();)"},
        {"rotate", R"(g = (rotation: vec(0, 0, 0), local: false, selection: true) =>
    set_attr(selection: selection, @{
        @position = origin + (local ? @rotation * rot(rotation.x, rotation.y, rotation.z) * inverse(@rotation)
                                    : rot(rotation.x, rotation.y, rotation.z)) * (@position - origin);
        @rotation = local ? @rotation * rot(rotation.x, rotation.y, rotation.z) : rot(rotation.x, rotation.y, rotation.z) * @rotation });
g();)"},
        {"scale", R"(g = (scale: vec(100, 100, 100), local: false, selection: true) =>
    set_attr(selection: selection && (local || (scale.x == scale.y && scale.y == scale.z)), @{ @scale = @scale * (scale / 100) })
      |> set_attr(selection: selection && !local && !(scale.x == scale.y && scale.y == scale.z),
                  @{ @conv = xform_mul(affine(position: @position, scale: scale / 100, pivot: @position), @conv) })
      |> set_attr(selection: selection, @{ @position = origin + (@position - origin) * (scale / 100) });
g();)"},
        {"move", R"(g = (position: vec(0, 0, 0), selection: true) =>
    set_attr(selection: selection, @{ @world.position = @world.position + position });
g();)"},
        {"fade", R"(g = (opacity: 100.0, selection: true) =>
    set_attr(selection: selection, @{ @opacity = @opacity * (opacity / 100) });
g();)"},
        // the copy's -Y axis outwards: pitch from the XY plane, then turn around Z
        {"align_outward", R"(g = (selection: true) =>
    set_attr(selection: selection && (@x != 0 || @y != 0 || @z != 0), @{
        @rotation = rot(0, 0, len(vec(@x, @y, 0)) == 0 ? 0 : atan2(@x, -@y) * 57.29577951308232)
                  * rot(atan2(-@z, len(vec(@x, @y, 0))) * 57.29577951308232, 0, 0) });
g();)"},
    };
    return s;
}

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
            if (!CodeToGraph(kv.second, Graph(), &g, &errors, &notes)) continue;  // test: builtin_definitions_read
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
        if (!CodeToGraph(kv.second, Graph(), &g, &errors, &notes))
            out.push_back(kv.first + ": " + std::to_string(errors.empty() ? 0 : errors[0].pos.line) + ":" +
                          std::to_string(errors.empty() ? 0 : errors[0].pos.col) + " " + (errors.empty() ? "" : errors[0].msg));
    }
    return out;
}

GeoIn Evaluator::GroupCall(const Node& n)
{
    std::shared_ptr<const Graph> body;
    uint32_t result = 0;
    if (const UserGroup* u = FindUserGroup(g_, n.type)) {
        body = u->body, result = u->result;
    } else if (const Body* b = Template(n.type)) {
        body = b->graph, result = b->result;
    }
    if (!body) {
        Warn("no definition of " + n.type);
        return InputGeo(n);
    }
    // the body's chain receives what the call receives; its parameters read the call's inputs
    Evaluator sub(*body, *ctx_, res_);
    sub.BindGroup(this, &n);
    sub.scope_ = scope_;
    sub.SetBase(InputGeo(n));
    return sub.GeoOf(result, 0);
}

}  // namespace dx5
