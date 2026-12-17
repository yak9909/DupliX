// DupliX 2 (design 03): the evaluator's inside, shared by the files that evaluate parts of it (fields, geometry nodes,
// map and iterate, the built-in groups). Not for the effect: use eval.h.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "dxg6/eval.h"
#include "dxg6/geometry.h"
#include "dxg6/lang_ast.h"
#include "dxg6/tree.h"

namespace dx5 {

// What a field reads from the place it is evaluated in (design 02 "map", "iterate"; plan E, decision 7).
struct FieldScope {
    const Geometry* self = nullptr;  // `this`: the level's entries as a whole (null: the ctx itself)
    Vec3 origin;                     // `origin`: (0, 0, 0) outside map; inside, the copy's position
    const std::vector<Vec3>* origins = nullptr;  // map's units on each copy: each copy's own position (per row)
    int64_t iteration = 0;           // @iteration
    bool inIterate = false;          // inside an iterate: the placements' ids take the round (plan E, decision 5)
    const std::vector<int64_t>* index = nullptr;  // @index as map's `order:` numbers it (null: the flatten order)
    // inside a map, the copy a structural input reads (design 02: "外側の map のコピーの番号を読む"): one row, and its
    // number as map gives it
    const Geometry* outerRow = nullptr;
    const std::vector<int64_t>* outerIndex = nullptr;
    // inside a map's copy (its units inside each copy): that copy's path; @id and the random numbers compose it with
    // the entries' own, so they are the path from the outermost (design 02 "経路の ID", 121 and 247)
    const IdFn* outerId = nullptr;
};

// What a geometry output gives: a tree, or a Layer value (design 02 "G の形": `layer`, `layer[k]`). A Layer value
// becomes a tree of one leaf where a tree is needed, and goes into a placement's copies as it is.
struct GeoIn {
    GeoPtr geo;
    bool layerValue = false;
    int layer = -1;
};
// A Layer value as a tree: one leaf holding it (its id 0).
GeoPtr AsTree(const GeoIn& in);

// The key of a unit (plan E, decision 4): its function's name and its seed.
uint64_t KeyHash(const std::string& fn, int64_t seed);
Value ReadMacro(const EvalContext& ctx, MacroKind kind, int k);
// Element-wise operations of the math nodes and the expressions ("add", "sin", ...): a, b, c are values of one
// element. False when the types do not fit (`err` says why).
bool MathOp(const std::string& op, const Value* args, int n, Value* out, std::string* err);
// The slow ways only: MathOp element by element, both branches of ?:, SetAttr writing through Values (a test compares
// them bit for bit with the fast ways, plan E2).
extern bool g_slowPathsOnly;

// The built-in groups' definitions that do not read (dx6_groups.cpp; a test keeps it empty).
std::vector<std::string> BuiltinDefinitionErrors();
// A built-in group's definition in code (`grid = (count_x: 5, ...) => ...;`), or null.
const std::string* GroupSource(const std::string& name);
// n copies with entry i's own id MixId(key, i), each holding `in` (a tree; a Layer value makes them leaves).
std::shared_ptr<Geometry> MakeCopies(size_t n, uint64_t key, const GeoIn& in);
// Does a unit of this type, inside a map, write each copy (Entry -> Entry) rather than work inside it (dx6_map.cpp)?
bool EachCopyIn(const Graph& g, const std::string& type, int depth = 0);
// The candidate merge a pick picks from: the nearest upstream, out of a container's chain into its input (null: none).
const Node* PickCandidates(const Graph& g, const Node& pick);

struct InspectAt;   // inspect.h
struct Inspection;

class Evaluator {
public:
    Evaluator(const Graph& g, const EvalContext& ctx, dxg::EvalResult& res);
    ~Evaluator();

    // An input over ctx: its wire's field, its formula (`expr`), or its constant as a single value (a column of 1).
    Column EvalField(const Node& owner, const InputSlot& in, const Geometry& ctx, const FieldScope& scope);
    // A structural input (and seed): one value, rounded half away from zero into an Int input; a field there gives
    // the input's default with a problem.
    Value EvalSingle(const Node& owner, const InputSlot& in, const FieldScope& scope);
    // The same by the input's name (the table's default when the node has no such slot).
    Column Input(const Node& n, const std::string& input, const Geometry& ctx, const FieldScope& scope);
    Value Single(const Node& n, const std::string& input, const FieldScope& scope);
    // A value node's output over ctx.
    Column Field(uint32_t node, int output, const Geometry& ctx, const FieldScope& scope);
    // The geometry an output of a node makes (once per node and what its container gives it), as a tree.
    GeoPtr Geo(uint32_t node, int output);
    // The same, a Layer value kept as one.
    GeoIn GeoOf(uint32_t node, int output);
    // What node n's geometry input gives: its wire, or what n's container gives (plan E, decision 2).
    GeoIn InputGeo(const Node& n, const std::string& input = "geometry");
    // What the chain in n's container receives.
    GeoIn Received(const Node& n);
    // What this evaluator's graph receives: the drawn body `layer`; a group's body, what the call receives.
    void SetBase(const GeoIn& base) { base_ = base; }
    // map and iterate give the chain inside them what they choose (Task 8).
    void SetReceived(uint32_t container, const GeoIn& in) { receivedFor_[container] = in; }
    void ClearReceived(uint32_t container) { receivedFor_.erase(container); }

    void Warn(const std::string& w);
    const EvalContext& Ctx() const { return *ctx_; }
    const Graph& G() const { return g_; }
    dxg::EvalResult& Result() { return res_; }
    size_t Cap(size_t n);  // n cut to maxElements (with the warning)
    // the next execution number (design 02 "後に設定したもの"): from 1 over the whole evaluation; a group's
    // evaluator uses the outer one's
    uint64_t NextExec();
    const NodeDef* Def(const std::string& type) const;
    const FieldScope& Scope() const { return scope_; }
    // A unit's seed as this graph uses it: in the body of a group called with another Seed, mixed with it (plan E,
    // decision 6).
    int64_t Seed(int64_t s) const;
    // The key a placement made by `fn` (no seed of its own) gives its copies' ids (plan E, decisions 4 and 5).
    uint64_t UnitKey(const std::string& fn) const;

    // Evaluating a group's body: this evaluator runs the body; its parameters' names read `node`'s inputs through
    // `outer` (Task 9).
    void BindGroup(Evaluator* outer, const Node* node);

    // The ids @id and the random numbers read: the entries' own, composed with the copy's path inside a map's copy
    // (FieldScope::outerId; the content is then made per copy, as for outerRow).
    std::vector<uint64_t> PathIds(const Geometry& ctx, const FieldScope& scope);
    // ctx with those ids (itself when not inside a map's copy): for what reads the ids from a Geometry
    Geometry IdsCtx(const Geometry& ctx, const FieldScope& scope);
    // A field read an attribute of the copy map is working on (FieldScope::outerRow): map makes that content per copy.
    void MarkRowRead()
    {
        rowRead_ = true;
        if (outer_) outer_->MarkRowRead();
    }
    void MarkPathRead()
    {
        pathRead_ = true;
        if (outer_) outer_->MarkPathRead();
    }

    // A formula over ctx (the expression's names: design 05 "名前の解き方").
    Column EvalExpr(const Expr& e, const Node& owner, const Geometry& ctx, const FieldScope& scope);

    // The debug window (inspect.h): a node whose input and output are copied the first time they are made at the
    // wanted copy (`path`: the rows and rounds of the containers being applied now, outermost first).
    struct Probe {
        const InspectAt* at = nullptr;
        Inspection* out = nullptr;
        std::vector<int> path;
    };
    void SetProbe(Probe* p) { probe_ = p; }

private:
    bool ProbePath() const;                         // the containers applied now are at the wanted copy, not yet copied
    bool ProbeOn(const Node& n, int output) const;  // n's output is the probe's there
    bool ProbeInside(const Node& container) const;  // the probe's node is in container's chain (at any depth)
    void ProbeCount(size_t depth, size_t count);    // copyCount of the container at that depth
    void ProbeTake(const Node& n, const GeoIn& in, const GeoIn& out, bool whole);
    void ProbeValue(const Node& n, const Column& c);
    Probe* probe_ = nullptr;
    // the units ApplyUnit is applying (not on stack_), with stack_'s size then: ProbeValue's reader inside map / iterate
    std::vector<std::pair<uint32_t, size_t>> applying_;
    bool eachCopyPhase_ = false;  // MapNode applies the units on each copy (the whole level at once)
    struct ValueStmt {
        const Node* node = nullptr;
        std::shared_ptr<Program> prog;  // one statement `name = formula`
    };
    const Expr* Parsed(const std::string& text);
    const ValueStmt* ValueNamed(const std::string& name);
    Column Attribute(const std::string& name, const Node& owner, const Geometry& ctx, const FieldScope& scope);
    Column Call(const Expr& e, const Node& owner, const Geometry& ctx, const FieldScope& scope);
    Value SingleExpr(const Expr& e, const Node& owner, const FieldScope& scope);
    const Geometry* GeoArg(const Expr& e, const Geometry& ctx, const FieldScope& scope);
    Column FieldUncached(const Node& n, int output, const Geometry& ctx, const FieldScope& scope);
    GeoIn GeoUncached(const Node& n, int output);
    // map and iterate (dx6_map.cpp)
    GeoIn MapNode(const Node& n);
    GeoIn IterateNode(const Node& n);
    // unit u applied to `input` with `scope` (not cached: map applies a chain one unit at a time)
    GeoIn ApplyUnit(const Node& u, const GeoIn& input, const FieldScope& scope);
    // does unit `type` write each copy (Entry -> Entry) rather than work inside it (design 02 "map")?
    bool EachCopy(const std::string& type, int depth = 0) const;
    GeoPtr SetAttr(const Node& n, const GeoPtr& g, const FieldScope& scope);
    GeoPtr Pick(const Node& n, const GeoPtr& g, const FieldScope& scope);
    GeoPtr SetLayerNode(const Node& n, const GeoPtr& g, const FieldScope& scope);
    GeoIn GroupCall(const Node& n);
    bool NativeGroup(const Node& n, GeoIn* out);  // a built-in placement computed in C++ (dx6_groups.cpp)

    const Graph& g_;
    const EvalContext* ctx_;  // a pick's fields read the frame's time (another context for a while)
    GeoIn base_{nullptr, true, -1};
    FieldScope scope_;                       // what the geometry nodes' fields read (map and iterate set it)
    std::map<uint32_t, GeoIn> receivedFor_;
    std::map<uint32_t, GeoIn> inputFor_;     // ApplyUnit: the unit's geometry input for a while
    using GeoCache = std::map<std::tuple<uint32_t, int, const void*, int>, GeoIn>;
    GeoCache geo_;
    std::vector<GeoPtr> keep_;  // trees whose addresses are cache keys stay alive
    // while ApplyUnit runs: the results of the nodes inside containers, for this copy or round only (final review C2)
    struct Scoped {
        GeoCache geo;
        std::vector<GeoPtr> keep;
    };
    Scoped* scoped_ = nullptr;
    dxg::EvalResult& res_;
    std::map<std::string, std::unique_ptr<Expr>> parsed_;
    std::map<std::string, ValueStmt> values_;
    std::map<std::string, GeoPtr> geoArgs_;  // GeoArg: a group called in a formula, by its call text
    // SetAttr: the group's parameters read over the block's entries, while that block is evaluated (plan E2 Task 2)
    struct ParamMemo {
        const Geometry* ctx = nullptr;
        std::map<std::string, Column> columns;
        std::map<std::pair<uint32_t, std::string>, Column> calls;  // a call's column by (owner, its text) (Task 5b)
    } paramMemo_;
    // a parsed call's text, printed once. Every Expr evaluated here lives as long as the evaluator (parsed_, values_,
    // exprProgs_), so an address never comes back under another call
    std::map<const Expr*, std::string> callText_;
    std::map<std::string, std::shared_ptr<Program>> exprProgs_;  // Expression nodes' formulas by text (null: unreadable)
    bool valuesRead_ = false;
    std::vector<uint32_t> stack_;  // to stop at a loop
    std::vector<std::string> nameStack_;
    // the node whose input's own formula is being evaluated: its names are the code's, not the node's inputs (an
    // Expression's input `m3` with the formula `m3 + 1` reads the macro: plan F1 final review C1)
    const Node* inputFormulaOf_ = nullptr;
    Evaluator* outer_ = nullptr;   // a group's body: the evaluator of the graph the call is in
    const Node* outerNode_ = nullptr;
    uint64_t exec_ = 0;            // the last execution number given (NextExec)
    struct SingleOf {
        const Node* owner = nullptr;   // EvalSingle: the unit whose structural input is evaluated
        const Geometry* ctx = nullptr;  // and the rows it is evaluated over
    } single_;
    bool rowRead_ = false;        // MarkRowRead since map last cleared it
    bool pathRead_ = false;  // ids composed with a map copy's path were read (PathIds): see MapNode
    bool mixSeed_ = false;        // a group's body called with another Seed: units' seeds are mixed with callSeed_
    uint64_t callSeed_ = 0;
};

// Evaluate with a probe (null: Evaluate itself). inspect.h's Inspect uses it.
dxg::EvalResult EvaluateProbed(const Graph& g, const EvalContext& ctx, Evaluator::Probe* probe);

}  // namespace dx5
