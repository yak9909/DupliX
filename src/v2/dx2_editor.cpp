// DupliX 2 (design v4, 1.2 and 7): the editor's link to After Effects. What P0 settled (spike/P0Graph):
//   - a change is queued and written by AE's idle hook (a write from the window's own message handling never
//     returned from AEGP_SetStreamValue), as one undo group: the graph data, and the macros it set (Expose, presets)
//   - after the write, PF_RefreshAllWindows (else the Overview and UPDATE_PARAMS_UI wait for another action)
//   - the graph's revision: the idle hook compares it and reloads after AE's own undo
//   - project close can omit SEQUENCE_SETDOWN for the editor's instance. Find it in the current project before
//     using an effect reference, and keep that reference only for the current operation.
// The window itself is dx2_editor_win.cpp.
//
// Tests: DUPLIX2_TEST_SCRIPT=<file> opens the editor on an instance when its Random Seed changes and runs that
// editor script (dxg6/edit.h RunScript) on the editor's graph, committed like any edit.
#include "v2/dx2_editor.h"
#include "v2/dx2_write_queue.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <type_traits>

namespace dx2 {
namespace {

struct Write {
    ed::EffectTarget target;
    std::string text;               // the new graph data
    std::vector<dx5::MacroWrite> macros;
    std::string why;
    std::chrono::steady_clock::time_point notBefore{};  // the idle hook waits until then
    uint64_t drag = 0;              // the drag it is part of (0: none)
    bool live = false;              // written while the drag goes on (replaced by the next while queued)
};

// The drag whose writes were done last, and how many: its last write (at the release) first undoes them all, so that
// a drag is one undo step however many times it was written (main thread). Not before each write: AE's Undo took the
// mouse from the editor, which ended the drag at its second write (11/30).
A_u_longlong g_dragOrigin = 0;
uint64_t g_dragDone = 0;
int g_dragWrites = 0;

std::mutex g_mu;                 // the queue
std::vector<Write> g_queue;
ed::Session* g_session = nullptr;  // main thread only
int g_undo = 0;                  // AE commands asked by the editor: +1 undo, -1 redo (main thread)

// What PF_Cmd_COMPLETELY_GENERAL answers to FindEffect: the instance AE called, and its origin.
struct Identity {
    A_u_longlong instance = 0, origin = 0;
};
thread_local Identity* g_identityQuery = nullptr;

AEGP_StreamRefH Stream(AEGP_EffectRefH eff, int index)
{
    Suite<AEGP_StreamSuite6> ss(g_pica, kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
    AEGP_StreamRefH st = nullptr;
    if (!ss || ss->AEGP_GetNewEffectStreamByIndex(g_pluginId, eff, index, &st)) return nullptr;
    return st;
}

// The graph data of an instance now (through AEGP).
bool ReadGraphText(AEGP_EffectRefH eff, std::string* out)
{
    Suite<AEGP_StreamSuite6> ss(g_pica, kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
    AEGP_StreamRefH st = Stream(eff, P_GRAPH);
    if (!ss || !st) return false;
    AEGP_StreamValue2 v{};
    A_Time t{0, 1};
    bool ok = false;
    if (!ss->AEGP_GetNewStreamValue(g_pluginId, st, AEGP_LTimeMode_LayerTime, &t, FALSE, &v)) {
        *out = GraphText((PF_Handle)v.val.arbH);
        ok = true;
        ss->AEGP_DisposeStreamValue(&v);
    }
    ss->AEGP_DisposeStream(st);
    return ok;
}

struct EffectDisposer {
    void operator()(AEGP_EffectRefH eff) const
    {
        Suite<AEGP_EffectSuite4> es(g_pica, kAEGPEffectSuite, kAEGPEffectSuiteVersion4);
        if (es) es->AEGP_DisposeEffect(eff);
    }
};
using EffectRef = std::unique_ptr<std::remove_pointer_t<AEGP_EffectRefH>, EffectDisposer>;

EffectRef EffectFromCommand(PF_InData* in_data)
{
    Suite<AEGP_PFInterfaceSuite1> pfi(in_data->pica_basicP, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    AEGP_EffectRefH eff = nullptr;
    if (!pfi || pfi->AEGP_GetNewEffectForEffect(g_pluginId, in_data->effect_ref, &eff)) return {};
    return EffectRef(eff);
}

ed::EffectTarget TargetOf(PF_InData* in_data, AEGP_EffectRefH eff)
{
    Suite<AEGP_PFInterfaceSuite1> pfi(in_data->pica_basicP, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    Suite<AEGP_LayerSuite9> ls(g_pica, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
    Suite<AEGP_CompSuite12> cs(g_pica, kAEGPCompSuite, kAEGPCompSuiteVersion12);
    Suite<AEGP_ItemSuite9> is(g_pica, kAEGPItemSuite, kAEGPItemSuiteVersion9);
    Suite<AEGP_EffectSuite4> es(g_pica, kAEGPEffectSuite, kAEGPEffectSuiteVersion4);
    ed::EffectTarget target;
    AEGP_LayerH layer = nullptr;
    AEGP_CompH comp = nullptr;
    AEGP_ItemH item = nullptr;
    if (!pfi || !ls || !cs || !is || !es || pfi->AEGP_GetEffectLayer(in_data->effect_ref, &layer) || !layer ||
        ls->AEGP_GetLayerParentComp(layer, &comp) || !comp || cs->AEGP_GetItemFromComp(comp, &item) || !item ||
        is->AEGP_GetItemID(item, &target.compId) || ls->AEGP_GetLayerID(layer, &target.layerId) ||
        es->AEGP_GetInstalledKeyFromLayerEffect(eff, &target.effectKey)) return {};
    target.instance = InstanceId(in_data);
    target.origin = OriginId(in_data);
    return target;
}

// The effect of `target` in the current project, or none (its project was closed, or it was deleted). Not
// SEQUENCE_SETDOWN: it does not come for every instance when a project closes, and AE's copies of the sequence data
// (the render's) are set down while the effect stays.
// `*unknown` (if given) is set when the project could not be read now (AEGP fails while a script runs, 12/05): the
// effect may still be there, so that is not a reason to close the editor or drop a write.
EffectRef FindEffect(const ed::EffectTarget& target, bool* unknown = nullptr)
{
    if (unknown) *unknown = false;
    // why it was not found, logged when it changes (TendSession asks on every idle call)
    static std::string lastWhy;
    auto fail = [&](const std::string& why) {
        if (why != lastWhy) Log("find effect %llu: %s", target.origin, why.c_str());
        lastWhy = why;
        return EffectRef();
    };
    auto cannotRead = [&](const std::string& why) {
        if (unknown) *unknown = true;
        return fail("the project cannot be read now (" + why + ")");
    };
    if (!target.origin) return fail("no origin");
    Suite<AEGP_ProjSuite6> ps(g_pica, kAEGPProjSuite, kAEGPProjSuiteVersion6);
    Suite<AEGP_ItemSuite9> is(g_pica, kAEGPItemSuite, kAEGPItemSuiteVersion9);
    Suite<AEGP_CompSuite12> cs(g_pica, kAEGPCompSuite, kAEGPCompSuiteVersion12);
    Suite<AEGP_LayerSuite9> ls(g_pica, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
    Suite<AEGP_EffectSuite4> es(g_pica, kAEGPEffectSuite, kAEGPEffectSuiteVersion4);
    A_long projects = 0;
    AEGP_ProjectH project = nullptr;
    AEGP_ItemH item = nullptr;
    if (!ps || !is || !cs || !ls || !es) return cannotRead("suites");
    A_Err e = ps->AEGP_GetNumProjects(&projects);
    if (e || projects == 0) return cannotRead("GetNumProjects " + std::to_string(e) + ", " + std::to_string(projects));
    if ((e = ps->AEGP_GetProjectByIndex(0, &project)) || !project) return cannotRead("GetProjectByIndex " + std::to_string(e));
    if ((e = is->AEGP_GetFirstProjItem(project, &item))) return cannotRead("GetFirstProjItem " + std::to_string(e));
    while (item) {
        A_long id = 0;
        AEGP_ItemH next = nullptr;
        if (!is->AEGP_GetItemID(item, &id) && id == target.compId) break;
        if ((e = is->AEGP_GetNextProjItem(project, item, &next))) return cannotRead("GetNextProjItem " + std::to_string(e));
        item = next;
    }
    AEGP_ItemType type = AEGP_ItemType_NONE;
    AEGP_CompH comp = nullptr;
    AEGP_LayerH layer = nullptr;
    A_long count = 0;
    if (!item || is->AEGP_GetItemType(item, &type) || type != AEGP_ItemType_COMP ||
        cs->AEGP_GetCompFromItem(item, &comp) || !comp || ls->AEGP_GetLayerFromLayerID(comp, target.layerId, &layer) ||
        !layer || es->AEGP_GetLayerNumEffects(layer, &count))
        return fail("no comp " + std::to_string(target.compId) + " layer " + std::to_string(target.layerId));

    // Comp and layer IDs can repeat when an AEP is reopened; origins are new in each session (sequence setup).
    // Scan the layer's effects so changing their order keeps the editor on its effect. The command that opened the
    // editor may have come from a copy of the sequence data (another instance, the same origin) while AE answers
    // here from the effect's own, so the origin is matched; the instance only picks between effects that share
    // an origin (a duplicated effect may keep it: not checked).
    EffectRef found;
    struct Seen {
        A_long index;
        A_Err err;
        Identity id;
    };
    std::vector<Seen> seen;  // for the log when it is not found
    for (A_long i = 0; i < count; ++i) {
        AEGP_EffectRefH handle = nullptr;
        if (es->AEGP_GetLayerEffectByIndex(g_pluginId, layer, i, &handle) || !handle) continue;
        EffectRef eff(handle);
        AEGP_InstalledEffectKey key = AEGP_InstalledEffectKey_NONE;
        if (es->AEGP_GetInstalledKeyFromLayerEffect(eff.get(), &key) || key != target.effectKey) continue;
        Identity id;
        const A_Time t{0, 1};
        g_identityQuery = &id;
        const A_Err err = es->AEGP_EffectCallGeneric(g_pluginId, eff.get(), &t, PF_Cmd_COMPLETELY_GENERAL, &id);
        g_identityQuery = nullptr;
        seen.push_back({i, err, id});
        if (err || id.origin != target.origin) continue;
        if (id.instance == target.instance) {
            lastWhy.clear();
            return eff;
        }
        if (!found) found = std::move(eff);
    }
    if (found) {
        lastWhy.clear();
        return found;
    }
    std::string why = "not among the layer's " + std::to_string(count) + " effect(s):";
    for (const Seen& s : seen)
        why += " [" + std::to_string(s.index) + ": err " + std::to_string(s.err) + ", instance " +
               std::to_string(s.id.instance) + ", origin " + std::to_string(s.id.origin) + "]";
    return fail(why);
}

// One undo step: the graph data and the macros that go with it. Returns false if it is to be tried again later
// (the project cannot be read now).
bool DoWrite(const Write& w)
{
    bool unknown = false;
    EffectRef effect = FindEffect(w.target, &unknown);
    if (unknown) return false;
    if (!effect) {
        Log("write (%s): effect %llu is no longer in the current project, dropped", w.why.c_str(), w.target.origin);
        return true;
    }
    const auto t0 = std::chrono::steady_clock::now();
    Suite<AEGP_UtilitySuite6> util(g_pica, kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
    Suite<AEGP_StreamSuite6> ss(g_pica, kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
    Suite<AEGP_KeyframeSuite5> ks(g_pica, kAEGPKeyframeSuite, kAEGPKeyframeSuiteVersion5);
    if (!util || !ss) return true;
    // a drag's last write: the writes made while it was dragged are undone first (one undo step for the drag, 11/30)
    int undone = 0;
    const bool sameDrag = w.drag && w.drag == g_dragDone && w.target.origin == g_dragOrigin;
    if (sameDrag && !w.live) {
        effect.reset();
        Suite<AEGP_CommandSuite1> cs(g_pica, kAEGPCommandSuite, kAEGPCommandSuiteVersion1);
        for (; cs && undone < g_dragWrites && !cs->AEGP_DoCommand(16); undone++) {}  // Edit > Undo
        effect = FindEffect(w.target);
        g_dragDone = 0, g_dragWrites = 0, g_dragOrigin = 0;
        if (!effect) {
            Log("write (%s): effect %llu went away during undo, dropped", w.why.c_str(), w.target.origin);
            return true;
        }
    }
    A_Err eStart = util->AEGP_StartUndoGroup("Edit DupliX Graph");
    A_Err eGraph = -1;
    AEGP_StreamRefH st = Stream(effect.get(), P_GRAPH);
    AEGP_StreamValue2 v{};
    A_Time t{0, 1};
    if (st && !ss->AEGP_GetNewStreamValue(g_pluginId, st, AEGP_LTimeMode_LayerTime, &t, FALSE, &v)) {
        PF_Handle nh = NewGraphHandle(w.text);
        if (nh) {
            AEGP_StreamValue2 nv = v;
            nv.val.arbH = (AEGP_ArbBlockVal)nh;
            eGraph = ss->AEGP_SetStreamValue(g_pluginId, st, &nv);
            Suite<PF_HandleSuite1> hs(g_pica, kPFHandleSuite, kPFHandleSuiteVersion1);
            if (hs) hs->host_dispose_handle(nh);  // SetStreamValue copies it (COPY_FUNC), it does not adopt it
        }
        ss->AEGP_DisposeStreamValue(&v);
    }
    if (st) ss->AEGP_DisposeStream(st);
    // the hidden revision, always with the graph: the graph's number (GraphRevision). Its change makes AE draw the frame
    // again (the graph data's does not: 11/29), and PreRender finds the graph by it without checking the data out. The
    // same number means the same graph (an undo back to a graph gives its number back, and its picture is that one).
    int revSet = 0;
    if (!eGraph) {
        AEGP_StreamRefH rs = Stream(effect.get(), P_REVISION);
        AEGP_StreamValue2 rv{};
        if (rs && !ss->AEGP_GetNewStreamValue(g_pluginId, rs, AEGP_LTimeMode_LayerTime, &t, FALSE, &rv)) {
            AEGP_StreamValue2 nv = rv;
            nv.val.one_d = (double)GraphRevision(w.text);
            if (!ss->AEGP_SetStreamValue(g_pluginId, rs, &nv)) revSet = 1;
            ss->AEGP_DisposeStreamValue(&rv);
        }
        if (rs) ss->AEGP_DisposeStream(rs);
        // the graph went in without its number: a graph PreRender found by the old number would be drawn for the new
        // one until AE restarts. Forgotten: PreRender checks the data out again (G3b speed review I1)
        if (!revSet) {
            Log("write (%s): the revision was not set: the graphs found by revision are forgotten", w.why.c_str());
            ForgetGraphRevisions();
        }
    }
    int macrosSet = 0, macroStreams = 0;
    for (const dx5::MacroWrite& m : w.macros) {
        if (eGraph || m.k < 0 || m.k >= dx5::MacroDefFor(m.kind).count) continue;
        const bool triple = dx5::IsMacro3(m.kind);
        const int count = triple ? 3 : 1;
        const double values[] = {m.value3.x, m.value3.y, m.value3.z};
        macroStreams += count;
        for (int axis = 0; axis < count; ++axis) {
            AEGP_StreamRefH ms = Stream(effect.get(), MacroValueParam(m.kind, m.k, axis));
            if (!ms) continue;
            A_long nk = 0;
            if (ks) ks->AEGP_GetStreamNumKFs(ms, &nk);
            if (nk > 0) {
                Log("write: %s %d stream %d has keys: its value is left as it is", dx5::MacroDefFor(m.kind).label, m.k + 1, axis);
            } else {
                AEGP_StreamValue2 mv{};
                if (!ss->AEGP_GetNewStreamValue(g_pluginId, ms, AEGP_LTimeMode_LayerTime, &t, FALSE, &mv)) {
                    AEGP_StreamValue2 nv = mv;
                    nv.val.one_d = triple ? values[axis] : m.value;
                    if (!ss->AEGP_SetStreamValue(g_pluginId, ms, &nv)) macrosSet++;
                    ss->AEGP_DisposeStreamValue(&mv);
                }
            }
            ss->AEGP_DisposeStream(ms);
        }
    }
    // the macro rows the new graph reads are shown at once (UPDATE_PARAMS_UI comes only when the Effect Controls show
    // this layer, and a hidden row takes no keys: an Expose'd macro must be keyable now). Hiding stays with it.
    int shown = 0;
    if (!eGraph) {
        Suite<AEGP_DynamicStreamSuite4> ds(g_pica, kAEGPDynamicStreamSuite, kAEGPDynamicStreamSuiteVersion4);
        const std::shared_ptr<const dx5::Graph> ng = GraphOfText(w.text);
        const uint32_t usedM = dx5::UsedMacros(*ng), usedI = dx5::UsedIntMacros(*ng);
        auto show = [&](int index) {
            AEGP_StreamRefH s = Stream(effect.get(), index);
            if (!s) return;
            // AE twirls the layer open in the Timeline here (12/08, run_dx2_twirl.ps1; the user keeps it so)
            if (ds && !ds->AEGP_SetDynamicStreamFlag(s, AEGP_DynStreamFlag_HIDDEN, FALSE, FALSE)) shown++;
            ss->AEGP_DisposeStream(s);
        };
        if (usedM) show(P_MACRO_TOPIC);
        if (usedI) show(P_INT_TOPIC);
        for (int k = 0; k < 32; k++) {
            if (usedM >> k & 1) show(MacroParam(k));
            if (usedI >> k & 1) show(IntParam(k));
        }
        constexpr dx5::MacroKind kind = dx5::MacroKind::Float3;
        if (const uint32_t used = dx5::UsedMacrosK(*ng, kind)) {
            if (!usedM) show(P_MACRO_TOPIC);
            show(P_F3_TOPIC);
            for (int k = 0; k < dx5::MacroDefFor(kind).count; ++k) {
                if (!(used >> k & 1)) continue;
                const int slot = Float3Group(k);
                for (int index = slot; index < slot + kMacro3SlotSize; ++index) show(index);
            }
        }
    }
    A_Err eEnd = util->AEGP_EndUndoGroup();
    effect.reset();
    if (!eGraph && w.live) {
        g_dragWrites = sameDrag ? g_dragWrites + 1 : 1;
        g_dragDone = w.drag, g_dragOrigin = w.target.origin;
    } else {
        g_dragDone = 0, g_dragWrites = 0, g_dragOrigin = 0;
    }
    // the Overview and UPDATE_PARAMS_UI at once (P0)
    Suite<PF_AdvAppSuite2> adv(g_pica, kPFAdvAppSuite, kPFAdvAppSuiteVersion2);
    if (adv) adv->PF_RefreshAllWindows();
    Log("write (%s%s): graph %zu bytes (start %d set %d end %d), revision %s, %d of %d macro stream(s) set, %d row(s) shown, %.2f ms%s",
        w.why.c_str(), w.live ? ", live" : "", w.text.size(), (int)eStart, (int)eGraph, (int)eEnd, revSet ? "set" : "NOT set", macrosSet,
        macroStreams, shown, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(),
        undone ? (" (the drag's " + std::to_string(undone) + " write(s) undone first)").c_str() : "");
    return true;
}

bool QueuedFor(A_u_longlong origin)
{
    std::lock_guard<std::mutex> lk(g_mu);
    for (const Write& w : g_queue)
        if (w.target.origin == origin) return true;
    return false;
}

// `gone`: the effect is no longer in the current project; its queued writes are dropped.
void CloseSession(bool gone)
{
    ed::Session* s = g_session;
    g_session = nullptr;
    const A_u_longlong origin = s->target.origin;
    if (gone) {
        std::lock_guard<std::mutex> lk(g_mu);
        g_queue.erase(std::remove_if(g_queue.begin(), g_queue.end(), [origin](const Write& w) {
            if (w.target.origin != origin) return false;
            Log("write (%s): effect %llu is no longer in the current project, dropped", w.why.c_str(), origin);
            return true;
        }), g_queue.end());
        if (g_dragOrigin == origin) g_dragDone = 0, g_dragWrites = 0, g_dragOrigin = 0;
    }
    g_undo = 0;
    if (s->wnd) DestroyWindow(s->wnd);
    Log("editor: session closed (effect %llu%s)", origin, gone ? ", gone" : "");
    delete s;
}

// Reload after AE's undo, or close the editor when the effect leaves the current project.
// The effect's layer time at the comp's current time indicator (not updated while AE renders), or false.
bool LayerTimeNow(const ed::EffectTarget& target, double* seconds, A_Time* at = nullptr)
{
    Suite<AEGP_ProjSuite6> ps(g_pica, kAEGPProjSuite, kAEGPProjSuiteVersion6);
    Suite<AEGP_ItemSuite9> is(g_pica, kAEGPItemSuite, kAEGPItemSuiteVersion9);
    Suite<AEGP_CompSuite12> cs(g_pica, kAEGPCompSuite, kAEGPCompSuiteVersion12);
    Suite<AEGP_LayerSuite9> ls(g_pica, kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
    A_long projects = 0;
    AEGP_ProjectH project = nullptr;
    AEGP_ItemH item = nullptr;
    if (!ps || !is || !cs || !ls || ps->AEGP_GetNumProjects(&projects) || !projects ||
        ps->AEGP_GetProjectByIndex(0, &project) || !project || is->AEGP_GetFirstProjItem(project, &item))
        return false;
    while (item) {
        A_long id = 0;
        AEGP_ItemH next = nullptr;
        if (!is->AEGP_GetItemID(item, &id) && id == target.compId) break;
        if (is->AEGP_GetNextProjItem(project, item, &next)) return false;
        item = next;
    }
    AEGP_CompH comp = nullptr;
    AEGP_LayerH layer = nullptr;
    A_Time compTime{0, 1}, layerTime{0, 1};
    if (!item || cs->AEGP_GetCompFromItem(item, &comp) || !comp || ls->AEGP_GetLayerFromLayerID(comp, target.layerId, &layer) ||
        !layer || is->AEGP_GetItemCurrentTime(item, &compTime) ||
        ls->AEGP_ConvertCompToLayerTime(layer, &compTime, &layerTime) || !layerTime.scale)
        return false;
    *seconds = (double)layerTime.value / (double)layerTime.scale;
    if (at) *at = layerTime;
    return true;
}

// The values of the macros `g` reads, at layer time `t` (Effect Controls' streams: keyed ones too)
MacroSnapshot MacrosAt(AEGP_EffectRefH eff, const dx5::Graph& g, const A_Time& t)
{
    MacroSnapshot m;
    Suite<AEGP_StreamSuite6> ss(g_pica, kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
    if (!ss) return m;
    for (dx5::MacroKind kind : dx5::kMacroKinds) {
        const uint32_t used = dx5::UsedMacrosK(g, kind);
        const int axes = dx5::IsMacro3(kind) ? 3 : 1;
        for (int k = 0; k < dx5::MacroDefFor(kind).count; ++k) {
            if (!(used >> k & 1)) continue;
            bool all = true;
            for (int a = 0; a < axes; ++a) {
                AEGP_StreamRefH st = Stream(eff, MacroValueParam(kind, k, a));
                AEGP_StreamValue2 v{};
                A_Time at = t;
                if (st && !ss->AEGP_GetNewStreamValue(g_pluginId, st, AEGP_LTimeMode_LayerTime, &at, FALSE, &v)) {
                    m.At(kind, k)[a] = v.val.one_d;
                    ss->AEGP_DisposeStreamValue(&v);
                } else {
                    all = false;
                }
                if (st) ss->AEGP_DisposeStream(st);
            }
            if (all) m.known[static_cast<int>(kind)] |= 1u << k;
        }
    }
    return m;
}

void TendSession()
{
    ed::Session* s = g_session;
    if (!s) return;
    if (s->closing) {
        CloseSession(false);
        return;
    }
    static const bool prof = GetEnvironmentVariableA("DUPLIX_PROFILE", nullptr, 0) > 0;
    using PClock = std::chrono::steady_clock;
    const auto q0 = PClock::now();
    // at most every 200 ms: finding the effect and reading its graph take about 2 ms of AE's main thread, and the idle
    // hook came about 25 times a second (12/07, tests/ae/run_dx2_vs_v1_perf.ps1). AE's undo shows in the editor that much later.
    static PClock::time_point lastLook{};
    if (q0 - lastLook < std::chrono::milliseconds(200)) return;
    lastLook = q0;
    auto ms = [](PClock::time_point a, PClock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    bool unknown = false;
    EffectRef effect = FindEffect(s->target, &unknown);
    if (unknown) return;  // asked again at the next idle call
    if (!effect) {
        CloseSession(true);
        return;
    }
    // the time at AE's current time indicator and the macros there (D49, D50; G3b3 final review I1)
    if (double t = 0; true) {
        A_Time at{0, 1};
        if (LayerTimeNow(s->target, &t, &at)) {
            ed::SetEditorTime(t);
            ed::SetEditorMacros(MacrosAt(effect.get(), s->graph, at));
        }
    }
    if (QueuedFor(s->target.origin)) return;  // our own write comes first
    const auto q1 = PClock::now();
    std::string text;
    const bool read = ReadGraphText(effect.get(), &text);
    effect.reset();
    const auto q2 = PClock::now();
    dx5::Graph g;
    const bool parsed = read && dx5::Parse(text, &g);
    if (prof) Log("prof: tend find %.3f ms, read %.3f ms (%zu bytes), parse %.3f ms", ms(q0, q1), ms(q1, q2), text.size(), ms(q2, PClock::now()));
    if (!parsed) return;
    if (g.revision != s->graph.revision) {
        Log("editor: the graph changed outside the editor: revision %u -> %u (reloaded)", (unsigned)s->graph.revision,
            (unsigned)g.revision);
        s->graph = g;
        if (s->wnd) ed::GraphReloaded(s->wnd);
    }
}

// Opens (or brings up) the editor on the instance of `in_data`. Returns the session, or nullptr.
ed::Session* Open(PF_InData* in_data)
{
    const A_u_longlong inst = InstanceId(in_data);
    if (g_session && g_session->target.origin == OriginId(in_data) && !g_session->closing) {
        if (g_session->wnd) SetForegroundWindow(g_session->wnd);
        return g_session;
    }
    if (g_session) CloseSession(false);  // queued writes carry their own target
    EffectRef effect = EffectFromCommand(in_data);
    if (!effect) {
        Log("editor: no effect reference");
        return nullptr;
    }
    const ed::EffectTarget target = TargetOf(in_data, effect.get());
    if (!target.origin) {
        Log("editor: no effect identity");
        return nullptr;
    }
    auto* s = new ed::Session();
    s->target = target;
    std::string text;
    const bool read = ReadGraphText(effect.get(), &text);
    effect.reset();
    if (!read || !dx5::Parse(text, &s->graph)) s->graph = dx5::DefaultPreset().graph;
    g_session = s;
    // owned by AE's main window: it stays above it and goes with it
    void* owner = nullptr;
    Suite<AEGP_UtilitySuite6> util(g_pica, kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
    if (util) util->AEGP_GetMainHWND(&owner);
    s->wnd = ed::CreateEditorWindow(s, (HWND)owner);
    Log("editor: opened on instance %llu (effect %llu, revision %u, window %p)", (unsigned long long)inst,
        (unsigned long long)target.origin, (unsigned)s->graph.revision, (void*)s->wnd);
    if (!s->wnd) s->closing = true;
    // tests: DUPLIX2_EDITOR_TEST=<file> drives the editor as a user would, once (dx2_editor_win.cpp's test script);
    // with DUPLIX2_EDITOR_TEST_SEED=<n> only after the test script of seed n (MaybeRunTestScript)
    static bool tested = false;
    char test[MAX_PATH] = {0};
    if (s->wnd && !tested && GetEnvironmentVariableA("DUPLIX2_EDITOR_TEST_SEED", nullptr, 0) == 0 &&
        GetEnvironmentVariableA("DUPLIX2_EDITOR_TEST", test, sizeof(test))) {
        tested = true;
        ed::StartTestScript(test, false);
    }
    return s;
}

}  // namespace

namespace ed {

Session* Current() { return g_session && !g_session->closing ? g_session : nullptr; }

void Commit(const char* why, const std::vector<dx5::MacroWrite>& macros, uint64_t drag, bool live)
{
    Session* s = Current();
    if (!s) return;
    s->graph.revision++;
    Write w;
    w.target = s->target;
    w.text = dx5::Serialize(s->graph);
    w.macros = macros;
    w.why = why;
    w.drag = drag;
    w.live = live;
    std::lock_guard<std::mutex> lk(g_mu);
    // a drag's write still queued is replaced by its next one (the idle hook comes about 10 times a second)
    const auto key = [](const Write& x) {
        return ::ed::QueuedWriteKey{x.drag, x.live, (uint64_t)x.target.origin, (uint64_t)x.target.instance};
    };
    if (!g_queue.empty() && ::ed::ReplacesQueuedWrite(key(g_queue.back()), key(w))) {
        g_queue.back() = std::move(w);
        return;
    }
    g_queue.push_back(std::move(w));
}

void RequestUndo(bool redo) { g_undo += redo ? -1 : 1; }

void WindowGone(Session* s)
{
    if (!s) return;
    s->wnd = nullptr;
    s->closing = true;
}

}  // namespace ed

void EditorInstanceGone(A_u_longlong instance)
{
    if (instance) Log("sequence setdown: instance %llu", (unsigned long long)instance);
}

void EditorQueryInstance(PF_InData* in_data, void* extra)
{
    if (!g_identityQuery || extra != g_identityQuery) return;
    g_identityQuery->instance = InstanceId(in_data);
    g_identityQuery->origin = OriginId(in_data);
}

namespace {
// The queued writes that are due, done now (main thread)
void WriteDue(bool trace)
{
    std::vector<Write> todo;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        const auto now = std::chrono::steady_clock::now();
        std::vector<Write> later;
        for (Write& w : g_queue) (w.notBefore <= now ? todo : later).push_back(std::move(w));
        g_queue.swap(later);
    }
    for (size_t i = 0; i < todo.size(); ++i) {
        if (trace) Log("idle: applying queued write (%s)", todo[i].why.c_str());
        if (DoWrite(todo[i])) continue;
        // the project cannot be read now: this write and the ones after it wait, in order, for the next idle call
        std::lock_guard<std::mutex> lk(g_mu);
        g_queue.insert(g_queue.begin(), std::make_move_iterator(todo.begin() + i), std::make_move_iterator(todo.end()));
        return;
    }
}
}  // namespace

namespace ed {
// the debug window is the editor on its own's only (docs/superpowers/specs/2026-12-17-debug-window-design.md)
void FocusChanged(uint32_t, bool) {}
void ShowDebugWindow() {}

// A drag's write while the mouse moves: AE calls no idle hook while the mouse goes on moving (the writes waited for
// it to stop, 12/01, run_dx2_drag_live.ps1). Written straight from the editor's window, AEGP refused (err 3) and AE
// showed "{no current context}": the write stays in the idle hook, and AE is asked to call it now (the SDK: safe
// from any thread). At most every 33 ms.
void WriteLiveNow()
{
    static std::chrono::steady_clock::time_point last{};
    const auto now = std::chrono::steady_clock::now();
    if (now - last < std::chrono::milliseconds(33)) return;
    last = now;
    Suite<AEGP_UtilitySuite6> util(g_pica, kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
    if (util) util->AEGP_CauseIdleRoutinesToBeCalled();
}
}  // namespace ed

static void Idle(A_long* max_sleep);

// A C++ exception must not go on into AE (it ends AE: 0xc0000409, Task 6 review).
A_Err IdleHook(AEGP_GlobalRefcon, AEGP_IdleRefcon, A_long* max_sleep)
{
    try {
        static const bool prof = GetEnvironmentVariableA("DUPLIX_PROFILE", nullptr, 0) > 0;
        const auto t0 = std::chrono::steady_clock::now();
        ULONG64 c0 = 0, c1 = 0;
        if (prof) QueryThreadCycleTime(GetCurrentThread(), &c0);
        Idle(max_sleep);
        if (prof) {
            QueryThreadCycleTime(GetCurrentThread(), &c1);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            // the cycles this thread ran (a wall time much longer than them: the thread waited, not our work)
            if (ms >= 0.5) Log("prof: idle %.3f ms, %.0f k cycles", ms, (c1 - c0) / 1000.0);
        }
    } catch (const std::exception& e) {
        Log("idle: exception: %s", e.what());
    } catch (...) {
        Log("idle: exception");
    }
    return A_Err_NONE;
}

static void Idle(A_long* max_sleep)
{
    // tests: DUPLIX2_IDLE_LOG=1 logs that AE's main loop is alive (once every 2 s)
    static auto lastBeat = std::chrono::steady_clock::now();
    static const bool beat = GetEnvironmentVariableA("DUPLIX2_IDLE_LOG", nullptr, 0) > 0;
    if (beat && std::chrono::steady_clock::now() - lastBeat > std::chrono::seconds(2)) {
        lastBeat = std::chrono::steady_clock::now();
        Log("idle: alive (editor %s)", g_session ? (g_session->wnd ? "open" : "closing") : "none");
    }
    static const bool prof = GetEnvironmentVariableA("DUPLIX_PROFILE", nullptr, 0) > 0;
    const auto p0 = std::chrono::steady_clock::now();
    WriteDue(beat);
    if (prof) {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - p0).count();
        if (ms >= 0.5) Log("prof: idle writes %.3f ms", ms);
    }
    bool unknown = false;
    // the undo waits for the next idle call while the project cannot be read
    if (g_undo && (!g_session || FindEffect(g_session->target, &unknown) || !unknown)) {
        const int undo = g_undo;
        g_undo = 0;
        // FindEffect again: its reference is not kept across AE's commands
        if (g_session && FindEffect(g_session->target)) {
            Suite<AEGP_CommandSuite1> cs(g_pica, kAEGPCommandSuite, kAEGPCommandSuiteVersion1);
            for (int n = undo; cs && n > 0; --n) cs->AEGP_DoCommand(16);    // Edit > Undo
            for (int n = undo; cs && n < 0; ++n) cs->AEGP_DoCommand(2035);  // Edit > Redo
        }
    }
    TendSession();
    if (g_session && max_sleep && *max_sleep > 6) *max_sleep = 6;  // the editor is open: come back soon (1/10 s)
}

void OpenEditor(PF_InData* in_data) { Open(in_data); }

void QueuePreset(PF_InData* in_data, int index, int delayMs)
{
    if (index < 0 || index >= (int)dx5::Presets().size()) return;
    const dx5::PresetInfo& info = dx5::Presets()[index];
    EffectRef effect = EffectFromCommand(in_data);
    if (!effect) {
        Log("preset %s: no effect reference", info.name);
        return;
    }
    const ed::EffectTarget target = TargetOf(in_data, effect.get());
    if (!target.origin) {
        Log("preset %s: no effect identity", info.name);
        return;
    }
    std::string text;
    const bool read = ReadGraphText(effect.get(), &text);
    effect.reset();
    dx5::Graph old;
    const uint32_t rev = read && dx5::Parse(text, &old) ? old.revision : 0;
    dx5::Preset p = info.make();
    p.graph.revision = rev + 1;  // an open editor sees the change and reloads
    Write w;
    w.target = target;
    w.text = dx5::Serialize(p.graph);
    w.macros = p.macros;
    w.why = std::string("preset ") + info.name;
    w.notBefore = std::chrono::steady_clock::now() + std::chrono::milliseconds(delayMs);
    Log("preset %s: queued (revision %u)", info.name, (unsigned)p.graph.revision);
    std::lock_guard<std::mutex> lk(g_mu);
    g_queue.push_back(std::move(w));
}

void MaybeRunTestScript(PF_InData* in_data, int changed, int seed)
{
    char path[MAX_PATH] = {0};
    if (changed != P_SEED || !GetEnvironmentVariableA("DUPLIX2_TEST_SCRIPT", path, sizeof(path))) return;
    std::ifstream f(path, std::ios::binary);
    if (!f) return;
    std::stringstream buf;
    buf << f.rdbuf();
    std::string script = buf.str();
    const std::string mark = "== seed " + std::to_string(seed) + " ==";
    if (script.find("== seed ") != std::string::npos) {  // one script per seed value
        const size_t a = script.find(mark);
        if (a == std::string::npos) return;
        const size_t from = script.find('\n', a);
        const size_t to = script.find("\n== seed ", from == std::string::npos ? a : from);
        script = from == std::string::npos ? "" : script.substr(from + 1, to == std::string::npos ? std::string::npos : to - from - 1);
    }
    const A_u_longlong inst = InstanceId(in_data);
    static std::set<std::pair<A_u_longlong, size_t>> done;  // main thread only
    const auto key = std::make_pair(inst, std::hash<std::string>()(script));
    if (!inst || done.count(key)) return;
    done.insert(key);
    // "uipreset <name>": what the Overview's preset button does (the same function), no editor
    const size_t up = script.find("uipreset ");
    if (up != std::string::npos) {
        std::string name = script.substr(up + 9);
        name = name.substr(0, name.find_first_of("\r\n"));
        for (int i = 0; i < (int)dx5::Presets().size(); i++)
            if (name == dx5::Presets()[i].name) QueuePreset(in_data, i, 1500);
        return;
    }
    ed::Session* s = Open(in_data);
    if (!s) {
        Log("test script: the editor did not open");
        return;
    }
    std::vector<dx5::MacroWrite> macros;
    std::string err;
    if (!dx5::RunScript(s->graph, script, &macros, &err)) {
        Log("test script: %s", err.c_str());
        return;
    }
    if (s->wnd) ed::GraphReloaded(s->wnd);
    ed::Commit("test script", macros);
    // the idle hook also runs while the script that set the seed is still running, and AEGP_SetStreamValue did
    // not return when it wrote then (11/28): wait until the script is over
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_queue.empty()) g_queue.back().notBefore = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    Log("test script: queued (revision %u, %zu macro(s))", (unsigned)s->graph.revision, macros.size());
    // DUPLIX2_EDITOR_TEST_SEED=<n> (tests/ae/run_dx2_graph.ps1): this seed's editor is then driven as a hand would,
    // by the editor test script DUPLIX2_EDITOR_TEST
    char testSeed[16] = {0}, test[MAX_PATH] = {0};
    if (s->wnd && GetEnvironmentVariableA("DUPLIX2_EDITOR_TEST_SEED", testSeed, sizeof(testSeed)) && std::atoi(testSeed) == seed &&
        GetEnvironmentVariableA("DUPLIX2_EDITOR_TEST", test, sizeof(test)))
        ed::StartTestScript(test, false);
    // DUPLIX2_TEST_SCRIPT_CLOSE=1 (tests/ae/run_dx2_vs_v1_perf.ps1): the editor closes now (the queued write has its own target)
    char close[8] = {0};
    if (GetEnvironmentVariableA("DUPLIX2_TEST_SCRIPT_CLOSE", close, sizeof(close)) && close[0] == '1' && s->wnd)
        PostMessageW(s->wnd, WM_CLOSE, 0, 0);
}

}  // namespace dx2
