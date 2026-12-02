// DupliX 2 (design v5, 6.2): the basic nodes. Changing a name breaks saved graphs and code: add new ones instead.
#include "dxg5/nodes.h"

#include <cctype>

#include "dxg5/xform.h"

namespace dx5 {

namespace {

InputDef In(const char* n, Type t, Value d, const char* ctx = "")
{
    InputDef i;
    i.name = n, i.type = t, i.dflt = d, i.context = ctx;
    return i;
}
InputDef Field(const char* n, Type t, Value d, const char* ctx = "geometry")
{
    InputDef i = In(n, t, d, ctx);
    i.field = true;
    return i;
}
InputDef Struct(const char* n, int64_t d, double lo, double hi)
{
    InputDef i = In(n, Type::Int, Value::I(d));
    i.structural = true, i.softMin = lo, i.softMax = hi;
    return i;
}
InputDef Geo(const char* n = "geometry") { return In(n, Type::Geometry, Value{}); }
OutputDef Out(const char* n, Type t, bool field = false) { return {n, t, field}; }

NodeDef Def(const char* name, const char* label, const char* cat, std::vector<InputDef> in, std::vector<OutputDef> out)
{
    NodeDef d;
    d.name = name, d.label = label, d.category = cat, d.inputs = std::move(in), d.outputs = std::move(out);
    return d;
}

NodeDef Set(const char* name, const char* label, const char* attr, Type t, Value dflt)
{
    return Def(name, label, "Set", {Geo(), Field(attr, t, dflt), Field("where", Type::Bool, Value::B(true))},
               {Out("geometry", Type::Geometry)});
}

NodeDef Read(const char* name, const char* label, Type t, bool field = true)
{
    NodeDef d = Def(name, label, "Geometry", {}, {Out("value", t, field)});
    d.menu = "Read";
    return d;
}

NodeDef Math(const char* name, const char* label, int args, Type out = Type::Any)
{
    std::vector<InputDef> in;
    const char* names[3] = {"a", "b", "c"};
    for (int k = 0; k < args; k++) in.push_back(Field(names[k], Type::Any, Value::F(0), ""));
    return Def(name, label, "Math", in, {Out("value", out, true)});
}

std::vector<NodeDef> Base()
{
    std::vector<NodeDef> d;
    d.push_back(Def("points", "Points", "Generate", {Struct("count", 1, 0, 100), Geo("elm")},
                    {Out("geometry", Type::Geometry)}));
    // the turtle placement: entry i is step^(i + offset) (design v5 20.3)
    d.push_back(Def("repeat", "Repeat", "Generate",
                    {Struct("count", 5, 0, 100), In("step", Type::Xform, Value::X(Affine({100, 0, 0}, Rot{}, {1, 1, 1}, {}))),
                     Struct("offset", 0, -100, 100), Geo("elm")},
                    {Out("geometry", Type::Geometry)}));
    d.push_back(Def("place", "Place", "Geometry", {Geo("elm"), Geo("template")}, {Out("geometry", Type::Geometry)}));
    {
        // a..z: as many as the rack's duplications (Rack design 6.5 1). Input k's elements are salted by k, so a
        // stored two-input Merge reads the same; the node view shows the wired ones and one more.
        std::vector<InputDef> in;
        for (char c = 'a'; c <= 'z'; c++) in.push_back(Geo(std::string(1, c).c_str()));
        d.push_back(Def("merge", "Merge", "Geometry", in, {Out("geometry", Type::Geometry)}));
    }
    d.push_back(Def("flatten", "Flatten", "Geometry", {Geo()}, {Out("geometry", Type::Geometry)}));
    // the source (Rack design 4.2): layer -1 is this layer, 1..8 the Layer fields; count > 1 takes the next ones too
    // (empty fields skipped). In an arrangement's elm (alone or through Choose) a copy is that layer: no level added.
    d.push_back(Def("layer", "Layer", "Geometry", {In("layer", Type::Int, Value::I(-1)), Struct("count", 1, 1, 8)},
                    {Out("geometry", Type::Geometry)}));
    {
        // each copy of the arrangement that takes it in elm takes input `index` (wrapped); in0..in15 are fixed keys
        // (Weighted Random's), unwiring one keeps the others' (as Merge's a..z)
        std::vector<InputDef> in;
        for (int k = 0; k < 16; k++) in.push_back(Geo(("in" + std::to_string(k)).c_str()));
        in.push_back(Field("index", Type::Int, Value::I(0), ""));
        d.push_back(Def("choose", "Choose", "Geometry", in, {Out("geometry", Type::Geometry)}));
    }
    d.push_back(Set("set_position", "Set Position", "position", Type::Vector, Value::V({0, 0, 0})));
    d.push_back(Set("set_rotation", "Set Rotation", "rotation", Type::Rotation, Value::R(Rot{})));
    d.push_back(Set("set_scale", "Set Scale", "scale", Type::Vector, Value::V({1, 1, 1})));
    d.push_back(Set("set_conv", "Set Conv", "conv", Type::Xform, Value::X(Mat4{})));
    d.push_back(Set("set_opacity", "Set Opacity", "opacity", Type::Float, Value::F(1)));
    d.push_back(Set("set_source", "Set Source", "source", Type::Int, Value::I(-1)));
    d.push_back(Set("set_visible", "Set Visible", "visible", Type::Bool, Value::B(true)));
    d.push_back(Set("set_weight", "Set Weight", "weight", Type::Float, Value::F(1)));
    {
        NodeDef s = Def("store", "Store", "Set",
                        {Geo(), Field("value", Type::Any, Value::F(0)), Field("where", Type::Bool, Value::B(true))},
                        {Out("geometry", Type::Geometry)});
        s.text = "name";
        d.push_back(s);
    }
    d.push_back(Def("capture", "Capture", "Set", {Geo(), Field("value", Type::Any, Value::F(0))},
                    {Out("geometry", Type::Geometry), Out("value", Type::Any, true)}));
    d.push_back(Def("delete", "Delete", "Geometry", {Geo(), Field("where", Type::Bool, Value::B(false))},
                    {Out("geometry", Type::Geometry)}));
    // no Copy Scale: a Set Scale before the Output does it (the user, 11/30; older graphs: MigrateCopyScale)
    d.push_back(Def("output", "Output", "Output", {Geo()}, {}));
    // a zone: `inner` starts the chain inside it, `body` is where that chain ends (design v5 9)
    d.push_back(Def("each", "Each", "Zone", {Geo(), Geo("body")}, {Out("geometry", Type::Geometry), Out("inner", Type::Geometry)}));

    // values read from the element (design v5 4.4)
    d.push_back(Read("position", "Position", Type::Vector));
    d.push_back(Read("index", "Index", Type::Int));
    d.push_back(Read("id", "ID", Type::Int));
    d.push_back(Read("rotation", "Rotation", Type::Rotation));
    d.push_back(Read("scale", "Scale", Type::Vector));
    d.push_back(Read("conv", "Conv", Type::Xform));
    // the product along the path (design v5 20.4.2); on the outermost level the entry's own values
    d.push_back(Read("world_position", "World Position", Type::Vector));
    d.push_back(Read("world_rotation", "World Rotation", Type::Rotation));
    d.push_back(Read("world_scale", "World Scale", Type::Vector));
    d.push_back(Read("opacity", "Opacity", Type::Float));
    d.push_back(Read("source", "Source", Type::Int));
    d.push_back(Read("visible", "Visible", Type::Bool));
    d.push_back(Read("weight", "Weight", Type::Float));
    d.push_back(Read("q", "Order Q", Type::Float));
    d.push_back(Read("s", "Order Step", Type::Int));
    {
        NodeDef a = Read("attr", "Named Attribute", Type::Any);
        a.text = "name";
        d.push_back(a);
    }
    d.push_back(Read("count", "Count", Type::Int, false));

    {
        InputDef k = Struct("k", 1, 1, 8);
        d.push_back(Def("layer_set", "Layer Set", "Input", {k}, {Out("value", Type::Bool)}));
    }
    d.push_back(Def("time", "Time", "Input", {}, {Out("value", Type::Float)}));
    d.push_back(Def("seed", "Seed", "Input", {}, {Out("value", Type::Int)}));
    {
        NodeDef m = Def("macro", "Macro", "Input", {}, {Out("value", Type::Float)});
        m.setting = "macro";
        d.push_back(m);
        NodeDef i = Def("int_macro", "Int Macro", "Input", {}, {Out("value", Type::Int)});
        i.setting = "int_macro";
        d.push_back(i);
    }
    d.push_back(Def("random", "Random", "Utility", {}, {Out("value", Type::Float, true)}));  // salt: Node::salt
    {
        NodeDef e = Def("expr", "Expression", "Math", {}, {Out("value", Type::Any, true)});
        e.text = "expr";
        d.push_back(e);
    }

    d.push_back(Def("affine", "Affine", "Math",
                    {Field("position", Type::Vector, Value::V({}), ""),
                     Field("rotation", Type::Rotation, Value::R(Rot{}), ""),
                     Field("scale", Type::Vector, Value::V({1, 1, 1}), ""),
                     Field("pivot", Type::Vector, Value::V({}), "")},
                    {Out("value", Type::Xform, true)}));
    d.push_back(Def("decompose", "Decompose", "Math", {Field("conv", Type::Xform, Value::X(Mat4{}), "")},
                    {Out("position", Type::Vector, true), Out("rotation", Type::Rotation, true),
                     Out("scale", Type::Vector, true), Out("L", Type::Rotation, true)}));

    // The operator is chosen on the node (design v5 6.2).
    for (const auto& f : std::vector<std::pair<const char*, const char*>>{
             {"math", "Math"}, {"vmath", "Vector Math"}, {"compare", "Compare"}, {"boolmath", "Boolean Math"},
             {"rotate", "Rotate"}, {"xform", "Xform Math"}}) {
        NodeDef m = Math(f.first, f.second, 3);
        m.text = "op";
        d.push_back(m);
    }

    d.push_back(Def("combine_xyz", "Combine XYZ", "Utility",
                    {Field("x", Type::Float, Value::F(0), ""), Field("y", Type::Float, Value::F(0), ""),
                     Field("z", Type::Float, Value::F(0), "")},
                    {Out("vector", Type::Vector, true)}));
    d.push_back(Def("separate_xyz", "Separate XYZ", "Utility", {Field("vector", Type::Vector, Value::V({}), "")},
                    {Out("x", Type::Float, true), Out("y", Type::Float, true), Out("z", Type::Float, true)}));

    // reading other elements and the whole list (design v5 5, 6.2)
    d.push_back(Def("at", "Sample Index", "Utility",
                    {Geo(), Field("index", Type::Int, Value::I(0), ""), Field("value", Type::Any, Value::F(0))},
                    {Out("value", Type::Any, true)}));
    // the order of the values, smallest first (Node::setting 1: within the parent; design v5 20.4.4)
    d.push_back(Def("rank", "Rank", "Utility", {Field("value", Type::Any, Value::F(0), "")}, {Out("value", Type::Int, true)}));
    d.push_back(Def("accumulate", "Accumulate", "Utility", {Field("value", Type::Any, Value::F(0), "")},
                    {Out("value", Type::Any, true)}));
    d.push_back(Def("bounds", "Bounds", "Utility", {Geo(), Field("value", Type::Vector, Value::V({0, 0, 0}))},
                    {Out("min", Type::Vector), Out("max", Type::Vector), Out("center", Type::Vector)}));
    {
        NodeDef r = Def("reduce", "Reduce", "Utility", {Geo(), Field("value", Type::Any, Value::F(0))}, {Out("value", Type::Any)});
        r.setting = "op";
        d.push_back(r);
    }
    {
        // the numbers a Choose takes (Rack design 4.2), the table in Node::text ("0 0 1 2 2 2"): table[(index +
        // offset) mod its length]; index unwired: the copy's number
        NodeDef t = Def("index_table", "Index Table", "Utility",
                        {Field("index", Type::Int, Value::I(0), ""), In("offset", Type::Int, Value::I(0))},
                        {Out("value", Type::Int, true)});
        t.text = "name";
        d.push_back(t);
        // a number by weight (Rack design 4.4), the weights in Node::text ("3 1")
        NodeDef w = Def("weighted_random", "Weighted Random", "Utility", {In("seed", Type::Int, Value::I(0))},
                        {Out("value", Type::Int, true)});
        w.text = "name";
        d.push_back(w);
    }
    // inside a group's definition: its inputs (text: the input's name)
    {
        NodeDef p = Def("param", "Group Input", "Hidden", {}, {Out("value", Type::Any, true)});
        p.text = "name";
        d.push_back(p);
        NodeDef q = Def("param_geo", "Group Geometry", "Hidden", {}, {Out("geometry", Type::Geometry)});
        q.text = "name";
        d.push_back(q);
        // a user's group's outputs: one input per output, by name (design v5 12.1)
        d.push_back(Def("group_output", "Group Output", "Hidden", {}, {}));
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
        add("rotate", "rot", {F, F, F}, R);
        add("rotate", "rot_mul", {R, R}, R);
        add("rotate", "rot_apply", {R, V}, V);
        add("rotate", "inverse", {R}, R);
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
            {"boolmath", "not", "Not", "Boolean"},         {"rotate", "rot", "Euler to Rotation", "Rotation"},
            {"rotate", "rot_mul", "Combine Rotations", "Rotation"},
            {"rotate", "rot_apply", "Rotate Vector", "Rotation"},
            {"rotate", "inverse", "Invert Rotation", "Rotation"},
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

// one def per operation, under its code name and (for the older code) math_<op>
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

}  // namespace

bool IsMathFamily(const std::string& t)
{
    return t == "math" || t == "vmath" || t == "compare" || t == "boolmath" || t == "rotate" || t == "xform";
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
    for (const MathOpDef& m : Ops())  // the older math_<op> of the other families
        if (m.op == op && m.family != "xform") return &m;
    return nullptr;
}

const char* LegacyXYZOutput(const std::string& name)
{
    const size_t start = name.rfind("vmath_", 0) == 0 ? 6 : name.rfind("math_", 0) == 0 ? 5 : 0;
    if (!start) return nullptr;
    if (name.compare(start, std::string::npos, "vec") == 0) return "vector";
    if (name.compare(start, std::string::npos, "sep_x") == 0) return "x";
    if (name.compare(start, std::string::npos, "sep_y") == 0) return "y";
    if (name.compare(start, std::string::npos, "sep_z") == 0) return "z";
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
    if (family == "rotate") return "rot";
    if (family == "xform") return "mul";
    return "add";
}

std::string InputLabel(const InputDef& in)
{
    if (!in.label.empty()) return in.label;
    static const std::pair<const char*, const char*> fixed[] = {
        {"where", "Selection"}, {"elm", "Element"},
        {"q", "Order Q"},    {"s", "Order Step"},   {"k", "Layer"},
    };
    for (const auto& f : fixed)
        if (in.name == f.first) return f.second;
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

std::string OldPartName(const std::string& type, const std::string& name)
{
    static const struct {
        const char *type, *old, *now;
    } map[] = {
        {"grid", "cx", "count.x"},           {"grid", "cy", "count.y"},           {"grid", "cz", "count.z"},
        {"grid", "sx", "spacing.x"},         {"grid", "sy", "spacing.y"},         {"grid", "sz", "spacing.z"},
        {"transform", "rotation_x", "rotation.x"}, {"transform", "rotation_y", "rotation.y"}, {"transform", "rotation_z", "rotation.z"},
        {"modify", "rotation_x", "rotation.x"},    {"modify", "rotation_y", "rotation.y"},    {"modify", "rotation_z", "rotation.z"},
    };
    for (const auto& m : map)
        if (type == m.type && name == m.old) return m.now;
    return "";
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
    if (const char* out = LegacyXYZOutput(name)) return FindDef(*out == 'v' ? "combine_xyz" : "separate_xyz");
    if (const MathOpDef* m = FindMathOpByCodeName(name)) {
        const std::string code = m->CodeName();
        for (const NodeDef& d : OpDefs())
            if (d.name == code) return &d;
    }
    return nullptr;
}

}  // namespace dx5
