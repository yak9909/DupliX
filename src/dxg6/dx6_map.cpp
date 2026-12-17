// DupliX 2 (design 02 "map", "iterate"): map applies the chain inside it to each copy of a level, one unit at a time:
// units that write each copy (Entry -> Entry) work on the copies; from the first unit that works inside a copy on,
// the rest of the chain works on each copy's content (Entry -> G -> Entry). iterate applies its chain n times.
#include <algorithm>
#include <map>

#include "dxg6/eval_internal.h"

namespace dx5 {

namespace {

// the chain inside container c (lane 0), from its start to its result
std::vector<const Node*> ChainOf(const Graph& g, const Node& c)
{
    std::vector<const Node*> out;
    const Node* x = c.results.empty() ? nullptr : g.Find(c.results[0]);
    while (x && x->owner == c.id && out.size() <= g.nodes.size()) {
        out.push_back(x);
        const NodeDef* d = DefFor(g, x->type);
        const int k = d ? d->FirstGeometryInput() : -1;
        const InputSlot* s = k >= 0 ? x->In(d->inputs[k].name) : nullptr;
        x = s && s->link.from ? g.Find(s->link.from) : nullptr;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

}  // namespace

bool EachCopyIn(const Graph& g, const std::string& t, int depth)
{
    if (t == "set_attr" || t == "pick" || t == "set_layer") return true;
    const NodeDef* d = DefFor(g, t);
    if (!d || !d->group) return false;
    if (const UserGroup* u = FindUserGroup(g, t)) {
        // a user's group writes each copy when every unit of its body does (its depth is 0)
        if (!u->body || depth > 32) return false;
        const Graph& b = *u->body;
        const Node* x = b.Find(u->result);
        for (size_t steps = 0; x && steps <= b.nodes.size(); ++steps) {
            if (!EachCopyIn(b, x->type, depth + 1)) return false;
            const NodeDef* xd = DefFor(b, x->type);
            const int k = xd ? xd->FirstGeometryInput() : -1;
            const InputSlot* s = k >= 0 ? x->In(xd->inputs[k].name) : nullptr;
            x = s && s->link.from ? b.Find(s->link.from) : nullptr;
        }
        return true;
    }
    return d->category == "Set";
}

namespace {

// geometry g's entry k holds `content` (a tree, or a Layer value: then k is a leaf)
void PutContent(Geometry& g, size_t k, const GeoIn& content, std::map<const Geometry*, int32_t>& made)
{
    if (g.child.size() < g.count) g.child.resize(g.count, -1);
    if (content.layerValue || !content.geo) {
        g.child[k] = -1;
        if (g.layer.size() < g.count) g.layer.resize(g.count, -1);
        g.layer[k] = static_cast<int8_t>(content.layerValue ? content.layer : -1);
        return;
    }
    auto it = made.find(content.geo.get());
    if (it == made.end()) {
        it = made.emplace(content.geo.get(), static_cast<int32_t>(g.subs.size())).first;
        g.subs.push_back(content.geo);
    }
    g.child[k] = it->second;
}

// row k of g alone (its attributes, id and path; not its content)
Geometry OneRow(const Geometry& g, size_t k)
{
    Geometry row;
    row.count = 1;
    for (const auto& [name, col] : g.attrs)
        if (col.size() == g.count || col.size() == 1) row.attrs.emplace(name, MakeColumn(col.type, 1, col.Get(k)));
    row.id = {k < g.id.size() ? g.id[k] : 0};
    if (k < g.idfn.size()) row.idfn = {g.idfn[k]};
    row.layer = {static_cast<int8_t>(LayerOf(g, k))};
    if (g.viewPaths && k < g.viewPaths->size()) row.viewPaths = std::make_shared<ViewPaths>(ViewPaths{(*g.viewPaths)[k]});
    return row;
}

GeoIn ContentOf(const Geometry& g, size_t k)
{
    if (const GeoPtr& c = ChildAt(g, k)) return GeoIn{c};
    return GeoIn{nullptr, true, LayerOf(g, k)};
}

// row `from` of src into row `to` of dst: its attributes, Layer value and content
void CopyRow(Geometry& dst, size_t to, const Geometry& src, size_t from, std::map<const Geometry*, int32_t>& made)
{
    for (const auto& [name, col] : src.attrs) {
        if (col.size() != src.count) continue;
        auto it = dst.attrs.find(name);
        if (it == dst.attrs.end()) {
            Value fill;
            fill.type = col.type;
            if (const BuiltinAttr* b = FindBuiltin(name)) fill = b->dflt;
            it = dst.attrs.emplace(name, MakeColumn(col.type, dst.count, fill)).first;
        }
        it->second.Set(to, col.Get(from));
    }
    PutContent(dst, to, ContentOf(src, from), made);
}

}  // namespace

bool Evaluator::EachCopy(const std::string& type, int depth) const { return EachCopyIn(g_, type, depth); }

GeoIn Evaluator::ApplyUnit(const Node& u, const GeoIn& input, const FieldScope& scope)
{
    const FieldScope saved = scope_;
    scope_ = scope;
    Scoped here;
    Scoped* const outer = scoped_;
    scoped_ = &here;
    inputFor_[u.id] = input;
    const bool whole = eachCopyPhase_;  // what u evaluates inside is not applied to the whole level
    eachCopyPhase_ = false;
    if (probe_) applying_.emplace_back(u.id, stack_.size());
    const GeoIn out = GeoUncached(u, 0);
    if (probe_) applying_.pop_back();
    eachCopyPhase_ = whole;
    if (probe_ && ProbeOn(u, 0)) ProbeTake(u, input, out, whole);
    inputFor_.erase(u.id);
    scoped_ = outer;
    scope_ = saved;
    return out;
}

GeoIn Evaluator::MapNode(const Node& n)
{
    const GeoPtr g = AsTree(InputGeo(n));
    int level = 1;
    if (n.level == "leaves") level = 0;
    else if (!n.level.empty()) level = std::max(1, std::atoi(n.level.c_str()));
    const LevelView v = ViewLevel(g, level, ctx_->maxElements);
    if (v.cut) Warn("cut to " + std::to_string(ctx_->maxElements) + " elements");
    const size_t cnt = v.flat->count;

    // the level's copies as one geometry, each with its content
    auto rows = std::make_shared<Geometry>(*v.flat);
    if (!v.whole) {
        rows->subs.clear();
        rows->child.assign(cnt, -1);
        std::map<const Geometry*, int32_t> made;
        for (size_t r = 0; r < cnt; r++) {
            const PathStep& st = (*v.paths)[r].back();
            if (const GeoPtr& c = ChildAt(*st.geo, st.entry)) PutContent(*rows, r, GeoIn{c}, made);
        }
    }
    FieldScope base = scope_;
    base.self = rows.get();
    base.origin = {};
    base.origins = nullptr;
    base.index = nullptr;
    base.outerRow = nullptr;
    base.outerIndex = nullptr;

    // order: the numbers @index reads inside (the smallest value first; the copies stay in their order)
    std::vector<int64_t> mapIndex(cnt);
    for (size_t r = 0; r < cnt; r++) mapIndex[r] = static_cast<int64_t>(r);
    const InputSlot* os = n.In("order");
    if (os && (os->link.from || !os->expr.empty())) {
        const Column o = Input(n, "order", *rows, base);
        std::vector<size_t> order(cnt);
        for (size_t r = 0; r < cnt; r++) order[r] = r;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return AsFloat(o.Get(a)) < AsFloat(o.Get(b)); });
        for (size_t r = 0; r < cnt; r++) mapIndex[order[r]] = static_cast<int64_t>(r);
    }
    FieldScope numbered = base;
    numbered.index = &mapIndex;
    const Column selCol = Input(n, "selection", *rows, numbered);
    std::vector<char> keep(cnt);
    std::vector<size_t> chosen;
    std::vector<int64_t> chosenIndex;
    for (size_t r = 0; r < cnt; r++)
        if ((keep[r] = AsFloat(selCol.Get(r)) != 0)) chosen.push_back(r), chosenIndex.push_back(mapIndex[r]);
    const std::vector<const Node*> chain = ChainOf(g_, n);
    if (chain.empty() || chosen.empty()) return GeoIn{g};

    // the debug window's probe inside this map: its copies are numbered by their rows here
    const bool probeHere = probe_ && ProbeInside(n);
    if (probeHere) ProbeCount(probe_->path.size(), cnt);
    // units on each copy, as long as the chain starts with them
    auto cur = std::make_shared<Geometry>(*rows);
    if (chosen.size() != cnt) cur->Filter(keep);
    size_t i = 0;
    for (; i < chain.size() && EachCopy(chain[i]->type); ++i) {
        const std::vector<Vec3> origins = ReadBuiltin(*cur, "position").v;  // rotate and scale in place (decision 7)
        FieldScope s = base;
        s.self = cur.get();
        s.index = &chosenIndex;
        s.origins = &origins;
        const bool phase = eachCopyPhase_;
        eachCopyPhase_ = true;
        const GeoPtr t = AsTree(ApplyUnit(*chain[i], GeoIn{cur}, s));
        eachCopyPhase_ = phase;
        if (t->count != cur->count) {
            Warn("map: " + chain[i]->type + " changed the number of copies");
            break;
        }
        cur = std::make_shared<Geometry>(*t);
    }
    // the rest inside each copy: the copy's content through the units, then back into the copy. Content made without
    // reading the copy is shared by every copy with the same content (design 02 "共有と持ち方"); the leaves are counted
    // while they are made, and the copies past the cap get no content (design 02 "上限": they are cut at the output)
    if (i < chain.size()) {
        auto out = std::make_shared<Geometry>(*cur);
        std::map<const Geometry*, int32_t> made;
        std::map<std::pair<const void*, int>, GeoIn> shared;
        const auto empty = std::make_shared<Geometry>();
        const size_t cap = ctx_->maxElements;
        size_t total = 0;
        const bool readBefore = rowRead_;
        const bool pathBefore = pathRead_;
        pathRead_ = false;
        for (size_t r = 0; r < cur->count; r++) {
            if (total > cap) {
                PutContent(*out, r, GeoIn{empty}, made);
                continue;
            }
            GeoIn content = ContentOf(*cur, r);
            const std::pair<const void*, int> same{content.layerValue ? nullptr : content.geo.get(),
                                                   content.layerValue ? content.layer : -2};
            // the probe's copy is worked out even where it could share (the same content: the same result)
            if (probeHere) probe_->path.push_back(static_cast<int>(chosen[r]));
            const bool probeRow = probeHere && ProbePath();
            auto hit = shared.find(same);
            // the probe's copy where it could share: worked out for the probe only, then given the shared result and
            // the execution numbers as they were (what Evaluate makes stays the same: #ord:*, final review M6)
            Evaluator* root = this;  // NextExec counts on the outermost evaluator (a group's body uses its caller's)
            while (root->outer_) root = root->outer_;
            const uint64_t execBefore = root->exec_;
            if (hit != shared.end() && !probeRow) {
                content = hit->second;
            } else {
                const Geometry row = OneRow(*cur, r);  // the copy as one row: what the structural inputs read
                const std::vector<int64_t> rowIndex = {chosenIndex[r]};
                // the copy's path, from the outermost (inside another map's copy: composed with that one's)
                const IdFn own = EntryIdFn(*cur, r);
                const IdFn path = scope_.outerId ? Compose(*scope_.outerId, own) : own;
                FieldScope s = base;
                s.outerId = &path;
                s.self = cur.get();
                s.outerRow = &row;
                s.outerIndex = &rowIndex;
                rowRead_ = false;
                for (size_t j = i; j < chain.size(); ++j) content = ApplyUnit(*chain[j], content, s);
                if (hit != shared.end()) {
                    content = hit->second;
                    root->exec_ = execBefore;
                } else if (!rowRead_) {
                    shared.emplace(same, content);
                }
            }
            if (probeHere) probe_->path.pop_back();
            total += content.layerValue ? 1 : LeafCount(*AsTree(content), cap + 1);
            PutContent(*out, r, content, made);
        }
        // ids read inside these copies were composed with the copy's path, and that with the outer map's copy (when this
        // map is inside one): that outer content differs per copy too, so it is not shared there either
        const bool readPath = pathRead_;
        pathRead_ = pathBefore || readPath;
        rowRead_ = readBefore || (readPath && scope_.outerId != nullptr);
        if (total > cap) Warn("cut to " + std::to_string(cap) + " elements");
        cur = out;
    }
    // the chosen copies back among all, then into the tree
    std::map<const Geometry*, int32_t> made;
    for (size_t m = 0; m < chosen.size(); m++) CopyRow(*rows, chosen[m], *cur, m, made);
    if (v.whole) {
        auto out = std::make_shared<Geometry>(*rows);
        for (auto it = out->attrs.begin(); it != out->attrs.end();)
            it = IsViewOnlyName(it->first) ? out->attrs.erase(it) : std::next(it);
        out->viewPaths.reset();
        return GeoIn{out};
    }
    std::map<Geometry*, std::map<const Geometry*, int32_t>> placed;
    return GeoIn{WriteLevel(g, v, *rows, nullptr, "", [&](Geometry& out, size_t k, size_t row) {
        PutContent(out, k, ContentOf(*rows, row), placed[&out]);
    })};
}

GeoIn Evaluator::IterateNode(const Node& n)
{
    GeoIn cur = InputGeo(n);
    const int64_t count = std::max<int64_t>(0, AsInt(Single(n, "count", scope_)));
    const std::vector<const Node*> chain = ChainOf(g_, n);
    if (chain.empty()) return cur;
    // rounds times the elements each round works on, past the cap: stop (design 02 "iterate"; final review I2)
    const size_t cap = ctx_->maxElements;
    size_t total = 0;
    // the debug window's probe inside: its rounds are numbered
    const bool probeHere = probe_ && ProbeInside(n);
    if (probeHere) ProbeCount(probe_->path.size(), static_cast<size_t>(count));
    for (int64_t r = 0; r < count; r++) {
        total += std::max<size_t>(1, cur.layerValue ? 1 : LeafCount(*AsTree(cur), cap + 1));
        if (total > cap) {
            Warn("cut to " + std::to_string(cap) + " elements");
            break;
        }
        FieldScope s = scope_;
        s.iteration = r;
        s.inIterate = true;
        if (probeHere) probe_->path.push_back(static_cast<int>(r));
        for (const Node* u : chain) cur = ApplyUnit(*u, cur, s);
        if (probeHere) probe_->path.pop_back();
    }
    return cur;
}

}  // namespace dx5
