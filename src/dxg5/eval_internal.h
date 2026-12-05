// DupliX 2 (design v5, 5 and 13): the evaluator's inside, shared by the files that evaluate parts of it (the
// Expression node's formula, the built-in groups). Not for the effect: use eval.h.
#pragma once

#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "dxg5/eval.h"
#include "dxg5/geometry.h"
#include "dxg5/tree.h"

namespace dx5 {

class Evaluator;
Value ReadMacro(const EvalContext& ctx, MacroKind kind, int k);
// A name read from the element: own / outer attributes, parent.<name>, world.* (design v5 20.4.2); 0 with a warning.
Column NamedColumn(Evaluator& ev, const Node& n, const Geometry& ctx, const std::string& name);

class Evaluator {
public:
    Evaluator(const Graph& g, const EvalContext& ctx, dxg::EvalResult& res) : g_(g), ctx_(ctx), res_(res) {}

    // The geometry an output of a node makes (once per evaluation).
    GeoPtr Geo(uint32_t node, int output);
    // A value output of a node over `ctx` (a column of ctx->count, or of 1 for a single value).
    Column Field(uint32_t node, int output, const GeoPtr& ctx);
    // An input of a node over `ctx`: its wire's field, or its constant as a single value.
    Column Input(const Node& n, const std::string& input, const GeoPtr& ctx);
    // A structural input: a single value (a field there is read as its first value, with a warning).
    Value Single(const Node& n, const std::string& input);
    // The geometry wired into an input (empty if none).
    GeoPtr InputGeo(const Node& n, const std::string& input);
    // Placement inputs distinguish an unwired socket from a wired empty geometry.
    GeoPtr InputElm(const Node& n);
    // g with n's elm put in each entry (Place), or, when elm is a Layer or a Choose (Rack design 4.3), each entry of g
    // made that layer (its source; no level added) or the G its Choose takes for it
    GeoPtr PlaceElm(const Node& n, const GeoPtr& g);
    bool UsedElm() const { return usedElm_; }
    std::string KeyPath(const Node& n) const;

    void Warn(const std::string& w);
    const EvalContext& Ctx() const { return ctx_; }
    const Graph& G() const { return g_; }
    dxg::EvalResult& Result() { return res_; }
    size_t Cap(size_t n);  // n cut to maxElements (with the warning)
    // the next execution number (design v5 20.3.2): from 1 over the whole evaluation; a group's evaluator uses the
    // outer one's, so each call numbers its own operations
    uint64_t NextExec();
    uint64_t ElementId(const Node& n, size_t i, const std::string& inner = "") const;

    // Evaluating a group's definition: this evaluator runs the group's graph; its param nodes read `node`'s inputs
    // through `outer`; element ids are made from the group node's key (design v5 11).
    void BindGroup(Evaluator* outer, const Node* node);
    // A node type's table entry: the graph's own, or (inside a group's body) the top graph's user groups.
    const NodeDef* Def(const std::string& type) const;
    const UserGroup* UserGroupOf(const std::string& type) const;

private:
    // n's level of g (design v5 20.4.1); false (with the warning) when n.level names no level of g. `callLevel`: a Set
    // node with no level of its own, in a group's body, works on the call's level (design v5 12: a depth-0 group's
    // level:); only the call's own body, not the groups it calls in turn
    bool ViewFor(const Node& n, const GeoPtr& g, LevelView* view, bool callLevel = false);
    // the level of the group call this evaluator runs the body of, as the trees carry it ("" = none)
    std::string CallLevelRef() const;
    // n.level as the key path the trees carry (inside a group's body: prefixed with the call's); "K1..K2" kept
    std::string LevelRef(const Node& n) const;
    // the entries a reading node (at, bounds, reduce) reads: n's level of g as one level (g itself if unresolved)
    GeoPtr LevelOf(const Node& n, const GeoPtr& g);
    // Set ... space: world: the values (world coordinates) in each entry's parent's coordinates; skip[k] when the
    // parent's transform has no inverse
    Column ToParentSpace(const Node& n, const Geometry& ctx, const std::string& attr, const Column& v,
                         std::vector<char>* skip);
    GeoPtr OptionalGeo(const Node& n, const std::string& input);
    // the node wired into n's input through the group inputs it passes (its evaluator in *ev); null: none
    const Node* SourceNode(const Node& n, const std::string& input, Evaluator** ev);
    // a Layer node's layers (-1: this layer; empty fields skipped)
    std::vector<int> LayerSlots(const Node& layer);
    // each entry of g made the layer or the G that `src` (a Layer or a Choose of this evaluator) takes for it
    GeoPtr Chosen(const Node& src, const GeoPtr& g);
    Column FieldUncached(const Node& n, int output, const GeoPtr& ctx);
    GeoPtr GeoUncached(const Node& n, int output);

    const Graph& g_;
    const EvalContext& ctx_;
    dxg::EvalResult& res_;
    std::map<std::pair<uint32_t, int>, GeoPtr> geo_;
    std::map<std::tuple<uint32_t, int, const Geometry*>, Column> field_;
    std::vector<GeoPtr> keep_;     // contexts used by field_ stay alive (their addresses are keys)
    std::vector<uint32_t> stack_;  // to stop at a loop
    Evaluator* outer_ = nullptr;   // a group's definition: the evaluator of the graph the group node is in
    const Node* outerNode_ = nullptr;
    std::string idPrefix_;         // the group node's key path
    uint64_t exec_ = 0;            // the last execution number given (NextExec)
    bool usedElm_ = false;
};

// A built-in group's definition evaluated (dx5_groups.cpp). False if it has none.
bool GroupByDefinition(Evaluator& ev, const Node& n, Geometry* out);
// A user's group's output (design v5 12.1): its geometry, or its value over ctx.
GeoPtr UserGroupGeo(Evaluator& ev, const Node& n, int output);
bool UserGroupValue(Evaluator& ev, const Node& n, int output, const GeoPtr& ctx, Column* out);

// Element-wise operations of the math nodes and the Expression node ("add", "sin", ...): a, b, c are values of one
// element. False when the types do not fit (`err` says why).
bool MathOp(const std::string& op, const Value* args, int n, Value* out, std::string* err);

// The Expression node (dx5_expr.cpp): its formula over ctx.
Column EvalExpressionNode(Evaluator& ev, const Node& n, const GeoPtr& ctx, int output);
// A built-in group computed in C++ (dx5_groups.cpp). False when it must be evaluated from its definition.
bool NativeGroup(Evaluator& ev, const Node& n, Geometry* out);

}  // namespace dx5
