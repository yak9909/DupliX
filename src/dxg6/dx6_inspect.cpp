// DupliX 2: the debug window's probe (inspect.h). The evaluation itself copies what the probed node received and made
// (dx6_eval.cpp GeoOf / Field, dx6_map.cpp ApplyUnit, MapNode and IterateNode): nothing is evaluated a second way.
#include "dxg6/inspect.h"

#include "dxg6/rack_internal.h"

namespace dx5 {

bool Evaluator::ProbePath() const
{
    if (!probe_ || !probe_->at || !probe_->out || probe_->out->found) return false;
    const std::vector<int>& want = probe_->at->copy;
    for (size_t i = 0; i < probe_->path.size(); i++)
        if (probe_->path[i] != (i < want.size() ? want[i] : 0)) return false;
    return true;
}

bool Evaluator::ProbeOn(const Node& n) const { return probe_ && probe_->at && n.id == probe_->at->node && ProbePath(); }

bool Evaluator::ProbeInside(const Node& container) const
{
    if (!probe_ || !probe_->at) return false;
    const Node* x = g_.Find(probe_->at->node);
    for (size_t steps = 0; x && x->owner && steps <= g_.nodes.size(); ++steps) {
        if (x->owner == container.id) return true;
        x = g_.Find(x->owner);
    }
    return false;
}

void Evaluator::ProbeCount(size_t depth, size_t count)
{
    if (!probe_ || !probe_->out || !ProbePath()) return;
    std::vector<int>& c = probe_->out->copyCount;
    if (c.size() <= depth) c.resize(depth + 1, 0);
    c[depth] = static_cast<int>(count);
}

void Evaluator::ProbeTake(const Node& n, const GeoIn& in, const GeoIn& out, bool whole)
{
    Inspection& r = *probe_->out;
    r.found = true;
    r.in = in;
    r.out = out;
    r.wholeLevel = whole;
    if (n.type != "merge") return;
    // its lanes as the merge just made them (the same cache: no second evaluation)
    size_t first = 0;
    for (uint32_t lane : n.results) {
        InspectLane l;
        l.received = in;
        l.out = lane ? GeoOf(lane, 0) : in;
        l.first = first;
        l.count = AsTree(l.out)->count;
        first += l.count;
        r.lanes.push_back(l);
    }
}

void Evaluator::ProbeValue(const Node& n, const Column& c)
{
    (void)n;
    Inspection& r = *probe_->out;
    r.found = true;
    r.value = true;
    r.values = c;
    // the unit whose input is being evaluated: the innermost geometry node on the stack
    for (size_t i = stack_.size(); i-- > 0;) {
        const Node* u = g_.Find(stack_[i]);
        const NodeDef* d = u ? Def(u->type) : nullptr;
        if (d && !d->outputs.empty() && d->outputs[0].type == Type::Geometry) {
            r.readBy = u->id;
            break;
        }
    }
}

bool Inspect(const Graph& g, const EvalContext& ctx, const InspectAt& at, Inspection* out, dxg::EvalResult* drawn)
{
    *out = Inspection{};
    Evaluator::Probe probe;
    probe.at = &at;
    probe.out = out;
    dxg::EvalResult res = EvaluateProbed(g, ctx, &probe);
    if (drawn) *drawn = std::move(res);
    if (out->found) {
        // a lane that starts from a source takes nothing the merge is given (design 02 "merge")
        if (const Node* m = g.Find(at.node))
            for (size_t k = 0; k < out->lanes.size() && k < m->results.size(); k++) {
                const Node* head = m->results[k] ? rackx::HeadOf(g, m->results[k]) : nullptr;
                out->lanes[k].ignoresInput = head && (rackx::IsLayerSource(*head) || rackx::IsSourceGroupCall(g, *head));
            }
        return true;
    }
    for (size_t i = 0; i < out->copyCount.size(); i++) {
        const int want = i < at.copy.size() ? at.copy[i] : 0;
        if (want < 0 || want >= out->copyCount[i]) {
            out->why = "no copy " + std::to_string(want) + " (0.." + std::to_string(out->copyCount[i] - 1) + ")";
            return false;
        }
    }
    out->why = "not evaluated";
    return false;
}

}  // namespace dx5
