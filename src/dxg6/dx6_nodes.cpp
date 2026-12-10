// DupliX 2 (design 04): the basic nodes and the built-in groups' table entries.
#include "dxg6/nodes.h"

#include <cctype>

#include "dxg6/xform.h"

namespace dx5 {

namespace {

InputDef In(const char* n, Type t, Value d)
{
    InputDef i;
    i.name = n, i.type = t, i.dflt = d;
    if (t == Type::Rotation) i.dims = 0;
    return i;
}
InputDef Field(const char* n, Type t, Value d)
{
    InputDef i = In(n, t, d);
    i.field = true;
    return i;
}
InputDef Struct(const char* n, int64_t d, double lo, double hi)
{
    InputDef i = In(n, Type::Int, Value::I(d));
    i.structural = true, i.softMin = lo, i.softMax = hi;
    return i;
}
// `seed:` (plan E, decision 4): an Int taken as one value, like a structural input
InputDef Seed() { return Struct("seed", 0, 0, 10000); }
InputDef Geo(const char* n = "geometry")
{
    Value none;
    none.type = Type::Geometry;  // a geometry input has no value of its own (not stored)
    return In(n, Type::Geometry, none);
}
InputDef Selection(bool dflt = true) { return Field("selection", Type::Bool, Value::B(dflt)); }
OutputDef Out(const char* n, Type t, bool field = false) { return {n, t, field}; }

NodeDef Def(const char* name, const char* label, const char* cat, std::vector<InputDef> in, std::vector<OutputDef> out)
{
    NodeDef d;
    d.name = name, d.label = label, d.category = cat, d.inputs = std::move(in), d.outputs = std::move(out);
    return d;
}
NodeDef GeoDef(const char* name, const char* label, const char* cat, std::vector<InputDef> in)
{
    return Def(name, label, cat, std::move(in), {Out("geometry", Type::Geometry)});
}

NodeDef Math(const char* name, const char* label, int args, Type out = Type::Any)
{
    std::vector<InputDef> in;
    const char* names[3] = {"a", "b", "c"};
    for (int k = 0; k < args; k++) in.push_back(Field(names[k], Type::Any, Value::F(0)));
    return Def(name, label, "Math", in, {Out("value", out, true)});
}

std::vector<NodeDef> Base()
{
    std::vector<NodeDef> d;
    // ---- geometry (design 02, 04) ----
    d.push_back(GeoDef("points", "Points", "Generate", {Struct("count", 1, 0, 100), Geo()}));
    d.push_back(GeoDef("ident", "Ident", "Generate", {Geo()}));
    // the turtle placement: entry i is step^(i + offset)
    d.push_back(GeoDef("repeat", "Repeat", "Generate",
                       {Struct("count", 5, 0, 100), In("step", Type::Xform, Value::X(Affine({100, 0, 0}, Rot{}, {1, 1, 1}, {}))),
                        Struct("offset", 0, -100, 100), Geo()}));
    d.push_back(GeoDef("place", "Place", "Geometry", {Geo(), Geo("template")}));
    {
        // the lanes are chains inside (plan E, decision 1): Node::owner / lane / results
        NodeDef m = GeoDef("merge", "Merge", "Geometry", {Geo()});
        m.container = true;
        d.push_back(m);
    }
    d.push_back(GeoDef("flatten", "Flatten", "Geometry", {Geo()}));  // levels: Node::level
    {
        // level: Node::level; order: the @index read inside (unwired: 0 for all, so the copies keep their order)
        NodeDef m = GeoDef("map", "Map", "Zone", {Geo(), Field("order", Type::Float, Value::F(0)), Selection()});
        m.container = true;
        d.push_back(m);
        NodeDef it = GeoDef("iterate", "Iterate", "Zone", {Geo(), Struct("count", 1, 0, 100)});
        it.container = true;
        d.push_back(it);
    }
    {
        NodeDef s = GeoDef("set_attr", "Set Attributes", "Set", {Geo(), Selection()});
        s.text = "sets";
        d.push_back(s);
    }
    d.push_back(GeoDef("delete", "Delete", "Geometry", {Geo(), Selection(false)}));
    d.push_back(GeoDef("pick", "Set Pick", "Set", {Geo(), Field("value", Type::Int, Value::I(0)), Selection()}));
    d.push_back(GeoDef("set_layer", "Set Layer", "Set", {Geo(), Field("value", Type::Int, Value::I(0)), Selection()}));
    d.push_back(Def("output", "Output", "Output", {Geo()}, {}));

    // ---- sources: a Layer value (design 01, 02) ----
    {
        NodeDef l = Def("layer", "Layer", "Input", {}, {Out("value", Type::Layer)});
        l.setting = "layer";  // -1: layer, 0..7: layer[k]
        d.push_back(l);
        d.push_back(Def("layer_range", "Layer Range", "Input", {Struct("k", 0, 0, 7), Struct("count", 1, 1, 8)},
                        {Out("value", Type::Layer)}));
    }

    // ---- values ----
    {
        NodeDef e = Def("expr", "Expression", "Math", {}, {Out("value", Type::Any, true)});
        e.text = "expr";
        d.push_back(e);
        // @position, @index, @ix, @world.position, @parent.ix, @index.1, ... (plan E, decision 10)
        NodeDef a = Def("attr", "Attribute", "Input", {}, {Out("value", Type::Any, true)});
        a.text = "name";
        d.push_back(a);
    }
    d.push_back(Def("time", "Time", "Input", {}, {Out("value", Type::Float)}));
    d.push_back(Def("random_seed", "Random Seed", "Input", {}, {Out("value", Type::Int)}));
    // map's center (plan E, decision 7)
    d.push_back(Def("origin", "Origin", "Input", {}, {Out("value", Type::Vector)}));
    {
        NodeDef m = Def("macro", "Macro", "Input", {}, {Out("value", Type::Float)});
        m.setting = "macro";
        d.push_back(m);
        NodeDef i = Def("int_macro", "Int Macro", "Input", {}, {Out("value", Type::Int)});
        i.setting = "int_macro";
        d.push_back(i);
        NodeDef f3 = Def("f3_macro", "Float3 Macro", "Input", {}, {Out("value", Type::Vector)});
        f3.setting = "f3_macro";
        d.push_back(f3);
    }
    {
        NodeDef r = Def("random", "Random", "Utility", {Seed()}, {Out("value", Type::Float, true)});
        r.usesSeed = true;
        d.push_back(r);
    }
    {
        InputDef k = In("k", Type::Int, Value::I(0));
        k.softMin = 0, k.softMax = 7;
        d.push_back(Def("layer_set", "Layer Set", "Input", {k}, {Out("value", Type::Bool)}));
    }
    {
        // the numbers a pick takes (design 04 "Index Table"): table[(index + offset) mod its length]
        NodeDef t = Def("index_table", "Index Table", "Utility",
                        {Field("index", Type::Int, Value::I(0)), In("offset", Type::Int, Value::I(0))},
                        {Out("value", Type::Int, true)});
        t.text = "name";
        d.push_back(t);
        // a number by weight (design 04 "Weighted Random"); weights, rows: and keys: in Node::text (TextPart)
        NodeDef w = Def("weighted_random", "Weighted Random", "Utility", {Seed()}, {Out("value", Type::Int, true)});
        w.text = "name";
        w.usesSeed = true;
        d.push_back(w);
    }
    d.push_back(Def("affine", "Affine", "Math",
                    {Field("position", Type::Vector, Value::V({})), Field("rotation", Type::Rotation, Value::R(Quat{})),
                     Field("scale", Type::Vector, Value::V({1, 1, 1})), Field("pivot", Type::Vector, Value::V({}))},
                    {Out("value", Type::Xform, true)}));
    d.push_back(Def("decompose", "Decompose", "Math", {Field("conv", Type::Xform, Value::X(Mat4{}))},
                    {Out("position", Type::Vector, true), Out("rotation", Type::Rotation, true),
                     Out("scale", Type::Vector, true), Out("L", Type::Xform, true)}));

    // the operator is chosen on the node (design 04 "演算のノード")
    for (const auto& f : std::vector<std::pair<const char*, const char*>>{
             {"math", "Math"}, {"vmath", "Vector Math"}, {"compare", "Compare"}, {"boolmath", "Boolean Math"},
             {"rotmath", "Rotation Math"}, {"xform", "Xform Math"}}) {
        NodeDef m = Math(f.first, f.second, 3);
        m.text = "op";
        d.push_back(m);
    }

    d.push_back(Def("combine_xyz", "Combine XYZ", "Utility",
                    {Field("x", Type::Float, Value::F(0)), Field("y", Type::Float, Value::F(0)),
                     Field("z", Type::Float, Value::F(0))},
                    {Out("vector", Type::Vector, true)}));
    d.push_back(Def("separate_xyz", "Separate XYZ", "Utility", {Field("vector", Type::Vector, Value::V({}))},
                    {Out("x", Type::Float, true), Out("y", Type::Float, true), Out("z", Type::Float, true)}));

    // reading other elements and the whole list
    d.push_back(Def("at", "Sample Index", "Utility",
                    {Geo(), Field("index", Type::Int, Value::I(0)), Field("value", Type::Any, Value::F(0))},
                    {Out("value", Type::Any, true)}));
    d.push_back(Def("rank", "Rank", "Utility", {Field("value", Type::Any, Value::F(0))}, {Out("value", Type::Int, true)}));
    d.push_back(Def("accumulate", "Accumulate", "Utility", {Field("value", Type::Any, Value::F(0))},
                    {Out("value", Type::Any, true)}));
    d.push_back(Def("bounds", "Bounds", "Utility", {Geo(), Field("value", Type::Vector, Value::V({0, 0, 0}))},
                    {Out("min", Type::Vector), Out("max", Type::Vector), Out("center", Type::Vector)}));
    {
        NodeDef r = Def("reduce", "Reduce", "Utility", {Geo(), Field("value", Type::Any, Value::F(0))}, {Out("value", Type::Any)});
        r.setting = "op";
        d.push_back(r);
    }
    {
        // inside a group's body: one of its parameters (text: the parameter's name)
        NodeDef p = Def("param", "Group Input", "Hidden", {}, {Out("value", Type::Any, true)});
        p.text = "name";
        d.push_back(p);
    }
    return d;
}

const std::vector<MathOpDef>& Ops()
{
    static const std::vector<MathOpDef> ops = [] {
        std::vector<MathOpDef> o;
        const Type A = Type::Any, F = Type::Float, V = Type::Vector, R = Type::Rotation, B = Type::Bool;
        auto add = [&](const char* fam, const char* op, std::vector<Type> in, Type out, const char* impl = nullptr) {
            MathOpDef m;
            m.family = fam, m.op = op, m.arity = (int)in.size(), m.inTypes = in, m.out = out, m.impl = impl ? impl : op;
            o.push_back(m);
        };
        for (const char* n : {"add", "sub", "mul", "div", "floordiv", "mod", "pow", "min", "max", "atan2"}) add("math", n, {A, A}, A);
        for (const char* n : {"neg", "sin", "cos", "tan", "asin", "acos", "sqrt", "abs", "floor", "ceil", "round"})
            add("math", n, {A}, A);
        for (const char* n : {"clamp", "mix", "smoothstep", "switch"}) add("math", n, {A, A, A}, A);
        add("vmath", "add", {V, V}, V);
        add("vmath", "sub", {V, V}, V);
        add("vmath", "mul", {V, V}, V);
        add("vmath", "scale", {V, F}, V, "mul");
        add("vmath", "len", {V}, F);
        add("vmath", "normalize", {V}, V);
        add("vmath", "dot", {V, V}, F);
        add("vmath", "cross", {V, V}, V);
        for (const char* n : {"eq", "ne", "lt", "le", "gt", "ge"}) add("compare", n, {A, A}, B);
        add("boolmath", "and", {B, B}, B);
        add("boolmath", "or", {B, B}, B);
        add("boolmath", "not", {B}, B);
        add("rotmath", "rot", {F, F, F}, R);
        add("rotmath", "rot_mul", {R, R}, R);
        add("rotmath", "rot_apply", {R, V}, V);
        add("rotmath", "inverse", {R}, R);
        const Type X = Type::Xform;
        add("xform", "mul", {X, X}, X, "xform_mul");
        add("xform", "inverse", {X}, X, "xform_inverse");
        add("xform", "pow", {X, Type::Int}, X, "xform_pow");
        add("xform", "apply", {X, V}, V, "xform_apply");
        // the editor's names and menu columns (Blender's Math and Vector Math menus: the user, 11/30)
        struct Lab {
            const char *fam, *op, *label, *column;
        };
        static const Lab labs[] = {
            {"math", "add", "Add", "Functions"},           {"math", "sub", "Subtract", "Functions"},
            {"math", "mul", "Multiply", "Functions"},      {"math", "div", "Divide", "Functions"},
            {"math", "pow", "Power", "Functions"},         {"math", "sqrt", "Square Root", "Functions"},
            {"math", "abs", "Absolute", "Functions"},      {"math", "neg", "Negate", "Functions"},
            {"math", "min", "Minimum", "Comparison"},      {"math", "max", "Maximum", "Comparison"},
            {"math", "clamp", "Clamp", "Comparison"},      {"math", "switch", "Switch", "Comparison"},
            {"math", "round", "Round", "Rounding"},        {"math", "floor", "Floor", "Rounding"},
            {"math", "ceil", "Ceil", "Rounding"},          {"math", "floordiv", "Floor Divide", "Rounding"},
            {"math", "mod", "Modulo", "Rounding"},         {"math", "sin", "Sine", "Trigonometric"},
            {"math", "cos", "Cosine", "Trigonometric"},    {"math", "tan", "Tangent", "Trigonometric"},
            {"math", "asin", "Arcsine", "Trigonometric"},  {"math", "acos", "Arccosine", "Trigonometric"},
            {"math", "atan2", "Arctan2", "Trigonometric"}, {"math", "mix", "Mix", "Interpolation"},
            {"math", "smoothstep", "Smooth Step", "Interpolation"},
            {"vmath", "add", "Add", "Functions"},          {"vmath", "sub", "Subtract", "Functions"},
            {"vmath", "mul", "Multiply", "Functions"},     {"vmath", "scale", "Scale", "Functions"},
            {"vmath", "dot", "Dot Product", "Products"},   {"vmath", "cross", "Cross Product", "Products"},
            {"vmath", "len", "Length", "Length"},          {"vmath", "normalize", "Normalize", "Length"},
            {"compare", "eq", "Equal", "Compare"},         {"compare", "ne", "Not Equal", "Compare"},
            {"compare", "lt", "Less Than", "Compare"},     {"compare", "le", "Less Than or Equal", "Compare"},
            {"compare", "gt", "Greater Than", "Compare"},  {"compare", "ge", "Greater Than or Equal", "Compare"},
            {"boolmath", "and", "And", "Boolean"},         {"boolmath", "or", "Or", "Boolean"},
            {"boolmath", "not", "Not", "Boolean"},         {"rotmath", "rot", "Euler to Rotation", "Rotation"},
            {"rotmath", "rot_mul", "Combine Rotations", "Rotation"},
            {"rotmath", "rot_apply", "Rotate Vector", "Rotation"},
            {"rotmath", "inverse", "Invert Rotation", "Rotation"},
            {"xform", "mul", "Multiply", "Functions"}, {"xform", "inverse", "Inverse", "Functions"},
            {"xform", "pow", "Power", "Functions"}, {"xform", "apply", "Apply to Point", "Functions"},
        };
        for (MathOpDef& m : o) {
            m.label = m.op, m.column = "Functions";
            for (const Lab& l : labs)
                if (m.family == l.fam && m.op == l.op) m.label = l.label, m.column = l.column;
        }
        return o;
    }();
    return ops;
}

// One definition per operation, under its code name.
const std::vector<NodeDef>& OpDefs()
{
    static const std::vector<NodeDef> defs = [] {
        std::vector<NodeDef> d;
        for (const MathOpDef& m : Ops()) {
            NodeDef n = Math(m.CodeName().c_str(), m.op.c_str(), m.arity, m.out);
            n.category = "Hidden";
            d.push_back(n);
        }
        return d;
    }();
    return defs;
}

// ---- the built-in groups' inputs (design 04; the values of the current core's dx5_groups.cpp) ----
InputDef GF(const char* n, double d, double lo, double hi)
{
    InputDef i = Field(n, Type::Float, Value::F(d));
    i.softMin = lo, i.softMax = hi;
    return i;
}
InputDef GI(const char* n, int64_t d, double lo, double hi, const char* choices = "")
{
    InputDef i = Struct(n, d, lo, hi);
    i.choices = choices;
    return i;
}
InputDef GV(const char* n, Vec3 d, double lo, double hi)
{
    InputDef i = Field(n, Type::Vector, Value::V(d));
    i.softMin = lo, i.softMax = hi;
    return i;
}
NodeDef Group(const char* name, const char* label, const char* cat, std::vector<InputDef> in)
{
    NodeDef d = GeoDef(name, label, cat, std::move(in));
    d.group = true;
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
    InputDef local = Selection(false);
    local.name = "local", local.label = "Local Space";
    d.push_back(Group("orbit", "Orbit", "Set", {Geo(), GV("rotation", {0, 0, 0}, -180, 180), Selection()}));
    d.push_back(Group("align_outward", "Align Outward", "Set", {Geo(), Selection()}));
    d.push_back(Group("rotate", "Rotate", "Set", {Geo(), GV("rotation", {0, 0, 0}, -180, 180), local, Selection()}));
    d.push_back(Group("scale", "Scale", "Set", {Geo(), GV("scale", {100, 100, 100}, 0, 200), local, Selection()}));
    d.push_back(Group("move", "Move", "Set", {Geo(), GV("position", {0, 0, 0}, -1000, 1000), Selection()}));
    d.push_back(Group("fade", "Fade", "Set", {Geo(), GF("opacity", 100, 0, 100), Selection()}));
    return d;
}

bool IsMathFamily(const std::string& t)
{
    return t == "math" || t == "vmath" || t == "compare" || t == "boolmath" || t == "rotmath" || t == "xform";
}

const MathOpDef* FindMathOp(const std::string& family, const std::string& op)
{
    for (const MathOpDef& m : Ops())
        if (m.family == family && m.op == op) return &m;
    return nullptr;
}

const MathOpDef* FindMathOpByCodeName(const std::string& name)
{
    const size_t u = name.find('_');
    if (u == std::string::npos) return nullptr;
    const std::string fam = name.substr(0, u), op = name.substr(u + 1);
    if (!IsMathFamily(fam)) return nullptr;
    if (const MathOpDef* m = FindMathOp(fam, op)) return m;
    if (fam != "math") return nullptr;
    for (const MathOpDef& m : Ops())  // expression expansion names operations as math_<op> across families
        if (m.op == op && m.family != "xform") return &m;
    return nullptr;
}

std::vector<const MathOpDef*> MathOps(const std::string& family)
{
    std::vector<const MathOpDef*> r;
    for (const MathOpDef& m : Ops())
        if (m.family == family) r.push_back(&m);
    return r;
}

std::string DefaultMathOp(const std::string& family)
{
    if (family == "compare") return "lt";
    if (family == "boolmath") return "and";
    if (family == "rotmath") return "rot";
    if (family == "xform") return "mul";
    return "add";
}

std::string InputLabel(const InputDef& in)
{
    if (!in.label.empty()) return in.label;
    if (in.name == "k") return "Layer";
    return SocketLabel(in.name);
}

std::string SocketLabel(const std::string& name)
{
    std::string r;
    bool up = true;
    for (char c : name) {
        if (c == '_') {
            r += ' ', up = true;
            continue;
        }
        r += up ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        up = false;
    }
    return r;
}

bool PartName(const std::string& name, std::string* base, int* axis)
{
    const size_t n = name.size();
    if (n < 3 || name[n - 2] != '.' || name[n - 1] < 'x' || name[n - 1] > 'z') return false;
    if (base) *base = name.substr(0, n - 2);
    if (axis) *axis = name[n - 1] - 'x';
    return true;
}

int NodeDef::FirstGeometryInput() const
{
    for (size_t k = 0; k < inputs.size(); ++k)
        if (inputs[k].type == Type::Geometry) return static_cast<int>(k);
    return -1;
}

int NodeDef::PipeOnlyInput() const
{
    if (outputs.size() != 1 || outputs.front().type != Type::Geometry) return -1;
    int geometry = -1;
    for (size_t k = 0; k < inputs.size(); ++k) {
        if (inputs[k].type != Type::Geometry) continue;
        if (geometry >= 0) return -1;
        geometry = static_cast<int>(k);
    }
    return geometry;
}

int NodeDef::Input(const std::string& n) const
{
    for (size_t k = 0; k < inputs.size(); k++)
        if (inputs[k].name == n) return (int)k;
    return -1;
}
int NodeDef::Output(const std::string& n) const
{
    for (size_t k = 0; k < outputs.size(); k++)
        if (outputs[k].name == n) return (int)k;
    return -1;
}

const std::vector<NodeDef>& AllDefs()
{
    static const std::vector<NodeDef> all = [] {
        std::vector<NodeDef> d = Base();
        for (NodeDef& g : GroupDefs()) d.push_back(g);
        return d;
    }();
    return all;
}

const NodeDef* FindDef(const std::string& name)
{
    for (const NodeDef& d : AllDefs())
        if (d.name == name) return &d;
    if (const MathOpDef* m = FindMathOpByCodeName(name)) {
        const std::string code = m->CodeName();
        for (const NodeDef& d : OpDefs())
            if (d.name == code) return &d;
    }
    return nullptr;
}

}  // namespace dx5
