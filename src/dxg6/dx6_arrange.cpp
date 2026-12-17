// DupliX 2: the automatic placement of the nodes the rack and the code add (design 09 "自動の並べ方", D53). The user's
// arrangement stays unless a placed node overlaps it.
#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "dxg6/viewparts.h"

namespace dx5 {

namespace {

struct Wire {
    uint32_t from = 0;
    int output = 0;
    uint32_t to = 0;
    std::string input;  // the input's name (a component's wire: its input's)
};

std::vector<Wire> Wires(const Graph& g)
{
    std::vector<Wire> out;
    for (const Node& n : g.nodes)
        for (const InputSlot& s : n.inputs) {
            if (s.link.from) out.push_back({s.link.from, s.link.output, n.id, s.name});
            for (const Link& p : s.part)
                if (p.from) out.push_back({p.from, p.output, n.id, s.name});
        }
    return out;
}

bool Hits(const Box& a, const Box& b, double margin)
{
    return a.l < b.r + margin && b.l < a.r + margin && a.t < b.b + margin && b.t < a.b + margin;
}

class Arranger {
public:
    Arranger(Graph& g, const std::set<uint32_t>& toPlace, const ArrangeLayout& at) : g_(g), at_(at), pending_(toPlace)
    {
        wires_ = Wires(g);
        for (const Wire& w : wires_) down_[w.from].push_back(w.to), up_[w.to].push_back(w.from);
    }

    void Run()
    {
        std::set<uint32_t> views;
        for (uint32_t id : pending_)
            if (const Node* n = g_.Find(id)) views.insert(n->owner);
        for (uint32_t v : views) View(v);
    }

private:
    Box BoxOf(const Node& n) const { return at_.nodeBox(n); }
    bool Placed(uint32_t id) const { return g_.Find(id) && !pending_.count(id); }
    void Shift(Node& n, double dx, double dy)
    {
        n.x += dx, n.y += dy;
        moved_.insert(n.id);
    }

    // the nodes reachable over `links` from `start`, in view `view`
    std::set<uint32_t> Reach(const std::map<uint32_t, std::vector<uint32_t>>& links, uint32_t start, uint32_t view) const
    {
        std::set<uint32_t> seen;
        std::vector<uint32_t> todo = {start};
        while (!todo.empty()) {
            const uint32_t id = todo.back();
            todo.pop_back();
            const Node* n = g_.Find(id);
            if (!n || n->owner != view || !seen.insert(id).second) continue;
            if (auto it = links.find(id); it != links.end()) todo.insert(todo.end(), it->second.begin(), it->second.end());
        }
        return seen;
    }

    // the wire into n's main input (its geometry), or null
    const Wire* MainIn(const Node& n) const
    {
        const int k = MainInput(g_, n);
        if (k < 0) return nullptr;
        for (const Wire& w : wires_)
            if (w.to == n.id && w.input == n.inputs[(size_t)k].name) return &w;
        return nullptr;
    }
    // the first wire out of n's main output
    const Wire* MainOut(const Node& n) const
    {
        const int k = MainOutput(g_, n);
        if (k < 0) return nullptr;
        for (const Wire& w : wires_)
            if (w.from == n.id && w.output == k) return &w;
        return nullptr;
    }

    // put between two nodes: right of the one above, the downstream moved right by what it lacks
    void Insert(Node& n, const Wire& in)
    {
        const Node& u = *g_.Find(in.from);
        const Box ub = BoxOf(u);
        const Box nb0 = BoxOf(n);
        n.x = ub.r + at_.margin + (n.x - nb0.l);
        n.y = u.y + at_.outputY(u, in.output) - at_.inputY(n, in.input);
        pending_.erase(n.id);
        moved_.insert(n.id), fixed_.insert(n.id), inserted_.insert(n.id);
        // at a lane's or a chain's bottom there is no wire out (the lane's result): nothing to move
        const Wire* out = MainOut(n);
        const Node* d = out ? g_.Find(out->to) : nullptr;
        if (!d || !Placed(d->id) || d->owner != n.owner) return;
        const double shift = BoxOf(n).r + at_.margin - BoxOf(*d).l;
        // the downstream of the next node, not what feeds this one (a loop), not what is still to be placed
        const std::set<uint32_t> keep = Reach(up_, n.id, n.owner);
        if (shift <= 0) return;
        for (uint32_t id : Reach(down_, d->id, n.owner))
            if (!keep.count(id) && Placed(id)) Shift(*g_.Find(id), shift, 0), fixed_.insert(id);
    }

    // a run of nodes put between: the first placed node above and below; they join the frame those two share
    void JoinFrames()
    {
        for (uint32_t id : inserted_) {
            const Node* up = g_.Find(id);
            for (size_t s = 0; up && inserted_.count(up->id) && s <= inserted_.size(); ++s) {
                const Wire* w = MainIn(*up);
                up = w ? g_.Find(w->from) : nullptr;
            }
            const Node* down = g_.Find(id);
            for (size_t s = 0; down && inserted_.count(down->id) && s <= inserted_.size(); ++s) {
                const Wire* w = MainOut(*down);
                down = w ? g_.Find(w->to) : nullptr;
            }
            if (!up || !down) continue;
            const uint32_t frame = FrameOfNode(g_, up->id);
            if (frame && frame == FrameOfNode(g_, down->id)) AttachToFrame(g_, {id}, frame);
        }
    }

    // left of what it feeds; where that is taken, under or over the nearest node there
    void Beside(Node& n, const Node& target, const Wire& w)
    {
        const Box nb = BoxOf(n);
        const double wdt = nb.r - nb.l, hgt = nb.b - nb.t;
        const double ox = n.x - nb.l, oy = n.y - nb.t;  // the node's x, y from its box's corner
        const Box tb = BoxOf(target);
        Box want{tb.l - at_.margin - wdt, 0, tb.l - at_.margin, 0};
        want.t = target.y + at_.inputY(target, w.input) - at_.outputY(n, w.output) - oy;
        want.b = want.t + hgt;
        const std::vector<Box> others = Others(n);
        auto free = [&](const Box& b) {
            for (const Box& o : others)
                if (Hits(b, o, at_.margin)) return false;
            return true;
        };
        Box best = want;
        if (!free(want)) {
            // the x of the node nearest the wanted spot among those in the way
            double nearest = 1e300;
            for (const Box& o : others) {
                if (!Hits(want, o, at_.margin)) continue;
                const double dx = (o.l + o.r - want.l - want.r) / 2, dy = (o.t + o.b - want.t - want.b) / 2;
                if (dx * dx + dy * dy < nearest) nearest = dx * dx + dy * dy, best.l = o.l;
            }
            best.r = best.l + wdt;
            std::vector<double> tops;
            for (const Box& o : others)
                if (o.l < best.r + at_.margin && best.l < o.r + at_.margin) tops.push_back(o.b + at_.margin), tops.push_back(o.t - at_.margin - hgt);
            double pick = 0, dist = 1e300;
            bool found = false;
            for (double t : tops) {
                Box c = best;
                c.t = t, c.b = t + hgt;
                const double d = std::abs(t - want.t);
                // nearer, or as near and lower (down)
                if (free(c) && (!found || d < dist - 1e-9 || (std::abs(d - dist) <= 1e-9 && t > pick))) pick = t, dist = d, found = true;
            }
            best.t = found ? pick : want.t;
        }
        n.x = best.l + ox, n.y = best.t + oy;
        pending_.erase(n.id);
        moved_.insert(n.id), fixed_.insert(n.id);
    }

    std::vector<Box> Others(const Node& n) const
    {
        std::vector<Box> out;
        for (const Node& o : g_.nodes)
            if (o.id != n.id && o.owner == n.owner && Placed(o.id)) out.push_back(BoxOf(o));
        return out;
    }

    // with nothing placed to go beside: under the view's lowest node, at its leftmost x
    void Below(Node& n)
    {
        const Box nb = BoxOf(n);
        double left = 1e300, low = -1e300;
        for (const Node& o : g_.nodes)
            if (o.id != n.id && o.owner == n.owner && Placed(o.id)) {
                const Box b = BoxOf(o);
                left = std::min(left, b.l), low = std::max(low, b.b);
            }
        if (left > 1e299) left = 0, low = -at_.margin;
        n.x = left + (n.x - nb.l), n.y = low + at_.margin + (n.y - nb.t);
        pending_.erase(n.id);
        moved_.insert(n.id), fixed_.insert(n.id);
    }

    void View(uint32_t view)
    {
        std::vector<uint32_t> mine;  // upstream first: the graph's order is the code's, a wire's source first mostly
        for (const Node& n : g_.nodes)
            if (pending_.count(n.id) && n.owner == view) mine.push_back(n.id);
        // put between: as long as one has its above placed and a main output
        for (bool again = true; again;) {
            again = false;
            for (uint32_t id : mine) {
                Node* n = g_.Find(id);
                if (!pending_.count(id)) continue;
                const Wire* in = MainIn(*n);
                // a unit of a chain (its main input is the geometry): a value node goes beside what it feeds
                const InputDef* d = in ? InputDefOf(g_, *n, in->input) : nullptr;
                if (!in || !d || d->type != Type::Geometry || !Placed(in->from) || g_.Find(in->from)->owner != view) continue;
                Insert(*n, *in);
                again = true;
            }
        }
        // the rest: beside what they feed, nearest the placed nodes first; else below
        for (size_t guard = 0; guard <= mine.size(); ++guard) {
            bool progress = false;
            for (uint32_t id : mine) {
                if (!pending_.count(id)) continue;
                Node* n = g_.Find(id);
                const Wire* to = nullptr;
                for (const Wire& w : wires_)
                    if (w.from == id && Placed(w.to) && g_.Find(w.to)->owner == view) {
                        to = &w;
                        break;
                    }
                if (!to) continue;
                Beside(*n, *g_.Find(to->to), *to);
                progress = true;
            }
            if (progress) continue;
            // nothing beside a placed node: the most downstream one (feeding no other pending one) goes below
            uint32_t seed = 0, any = 0;
            for (uint32_t id : mine) {
                if (!pending_.count(id)) continue;
                if (!any) any = id;
                bool feeds = false;
                for (const Wire& w : wires_)
                    if (w.from == id && pending_.count(w.to)) feeds = true;
                if (!feeds) {
                    seed = id;
                    break;
                }
            }
            if (!seed) seed = any;  // a loop of pending nodes
            if (!seed) break;
            Below(*g_.Find(seed));
            guard = 0;
        }
        JoinFrames();
        Resolve(view);
    }

    // the nodes a moved one overlaps move the shortest way off it, until none does. What was placed and the shifted
    // downstream stay; a node pushed off one may be pushed again off another (final review M1)
    void Resolve(uint32_t view)
    {
        const size_t limit = g_.nodes.size() * 4 + 4;
        for (size_t round = 0; round < limit; ++round) {
            bool any = false;
            for (Node& x : g_.nodes) {
                if (x.owner != view || fixed_.count(x.id)) continue;
                const Box xb = BoxOf(x);
                for (uint32_t mid : moved_) {
                    const Node* m = g_.Find(mid);
                    if (!m || m->owner != view || mid == x.id) continue;
                    const Box mb = BoxOf(*m);
                    if (!Hits(xb, mb, at_.margin)) continue;
                    const double down = mb.b + at_.margin - xb.t, up = xb.b - (mb.t - at_.margin);
                    const double right = mb.r + at_.margin - xb.l, left = xb.r - (mb.l - at_.margin);
                    const double best = std::min({down, up, right, left});
                    if (best == down) Shift(x, 0, down);
                    else if (best == up) Shift(x, 0, -up);
                    else if (best == right) Shift(x, right, 0);
                    else Shift(x, -left, 0);
                    any = true;
                    break;
                }
            }
            if (!any) return;
        }
    }

    Graph& g_;
    const ArrangeLayout& at_;
    std::set<uint32_t> pending_, moved_;
    std::set<uint32_t> fixed_;     // placed or shifted with the downstream: never pushed
    std::set<uint32_t> inserted_;  // put between (JoinFrames)
    std::vector<Wire> wires_;
    std::map<uint32_t, std::vector<uint32_t>> down_, up_;
};

}  // namespace

void ArrangeAdded(Graph& g, const std::set<uint32_t>& toPlace, const ArrangeLayout& at)
{
    if (!at.nodeBox || !at.inputY || !at.outputY || toPlace.empty()) return;
    Arranger(g, toPlace, at).Run();
}

std::set<uint32_t> NewNodes(const Graph& before, const Graph& after)
{
    std::set<uint32_t> out;
    for (const Node& n : after.nodes)
        if (!before.Find(n.id)) out.insert(n.id);
    return out;
}

}  // namespace dx5
