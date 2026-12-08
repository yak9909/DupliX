// DupliX 2 (design v4): the parts that go through AEGP in UI commands (never in a render): the instance id, the
// rows shown in the Effect Controls, the macros' slider ranges, which Layer rows are set.
#include "v2/dx2.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <share.h>
#include <mutex>
#include <vector>

namespace dx2 {

AEGP_PluginID g_pluginId = 0;

void Log(const char* fmt, ...)
{
    char path[MAX_PATH] = {0};
    // DUPLIX2_LOG, else the tests' DUPLIX_LOG (the same file as DupliX's, lines start with "dx2:")
    if (GetEnvironmentVariableA("DUPLIX2_LOG", path, sizeof(path)) == 0 &&
        GetEnvironmentVariableA("DUPLIX_LOG", path, sizeof(path)) == 0)
        return;
    // shared: fopen_s denies a second writer, and a line logged by a render thread at the same time was lost (12/01:
    // the drag test counted one live write less than the release undid)
    static std::mutex mu;
    std::lock_guard<std::mutex> lk(mu);
    FILE* fp = _fsopen(path, "a", _SH_DENYNO);
    if (!fp) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(fp, "[%02d:%02d:%02d.%03d][tid %lu] dx2: ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
            GetCurrentThreadId());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(fp, fmt, ap);
    va_end(ap);
    fputc('\n', fp);
    fclose(fp);
}

namespace {

// per instance, keyed by the id in its sequence data (AE passes another effect_ref on every command)
struct Instance {
    std::vector<signed char> hidden;  // what this instance last set per stream (-1 = never set)
};
std::mutex g_mu;
std::map<A_u_longlong, Instance> g_inst;
// Ids start at random high bits in each AE session: they are saved in the aep (sequence data), and an aep from another
// session must not bring an origin that is live in this one.
A_u_longlong FirstId()
{
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    A_u_longlong x = (A_u_longlong)t.QuadPart ^ ((A_u_longlong)GetCurrentProcessId() << 20) ^ GetTickCount64();
    x ^= x >> 33, x *= 0xff51afd7ed558ccdULL, x ^= x >> 33;  // mixed
    return (x & 0x7fffffff00000000ULL) | 1;
}
std::atomic<A_u_longlong> g_nextId{FirstId()};

// The live instances (main and render threads): which origin each has, and its handle. Sequence setup on the handle of
// a live instance replaces it (AE re-sets up an instance in place when it saves, with no setdown before).
struct LiveSeq {
    PF_Handle handle;
    A_u_longlong origin;
};
std::mutex g_seqMu;
std::map<A_u_longlong, LiveSeq> g_live;
// the origin given to sequence data read from an aep, by the origin it was saved with (its other copies, such as the
// render thread's, are also read from the aep and get the same one)
std::map<A_u_longlong, A_u_longlong> g_loaded;

bool OriginLive(A_u_longlong origin)  // g_seqMu held
{
    for (const auto& kv : g_live)
        if (kv.second.origin == origin) return true;
    return false;
}
// which Layer rows are set, per instance: read in UPDATE_PARAMS_UI (AEGP), shown by the Overview, which draws without
// AEGP (AEGP from a custom UI's drawing: AE's alert "{no current context}" at times, 12/01)
std::mutex g_layersMu;
std::map<A_u_longlong, uint32_t> g_layersSet;

struct SeqData {
    A_u_longlong magic;
    A_u_longlong id;  // this session's id of the instance (a new one after loading or duplicating)
    A_u_longlong origin;  // the id of the instance this one was copied from (the render's copies), else its own
};
constexpr A_u_longlong kSeqMagic = 0x44583253455132ULL;  // "DX2SEQ2"

// id 0 (no sequence data): nothing is remembered, every row is set each time
Instance& Inst(PF_InData* in_data)
{
    const A_u_longlong id = InstanceId(in_data);
    Instance& s = g_inst[id];
    if (s.hidden.size() != (size_t)P_NUM || id == 0) s.hidden.assign(P_NUM, -1);
    return s;
}

// The effect's streams (one AEGP effect handle for the call).
struct Streams {
    SPBasicSuite* sp;
    Suite<AEGP_PFInterfaceSuite1> pfi;
    Suite<AEGP_EffectSuite4> es;
    Suite<AEGP_StreamSuite6> ss;
    Suite<AEGP_KeyframeSuite5> ks;
    AEGP_EffectRefH eff = nullptr;
    explicit Streams(PF_InData* in_data)
        : sp(in_data->pica_basicP), pfi(sp, kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1),
          es(sp, kAEGPEffectSuite, kAEGPEffectSuiteVersion4), ss(sp, kAEGPStreamSuite, kAEGPStreamSuiteVersion6),
          ks(sp, kAEGPKeyframeSuite, kAEGPKeyframeSuiteVersion5)
    {
        if (pfi && es && ss && g_pluginId) pfi->AEGP_GetNewEffectForEffect(g_pluginId, in_data->effect_ref, &eff);
    }
    ~Streams()
    {
        if (eff) es->AEGP_DisposeEffect(eff);
    }
    explicit operator bool() const { return eff != nullptr; }
    AEGP_StreamRefH Get(int index) const
    {
        AEGP_StreamRefH s = nullptr;
        if (eff && ss->AEGP_GetNewEffectStreamByIndex(g_pluginId, eff, index, &s)) s = nullptr;
        return s;
    }
    void Dispose(AEGP_StreamRefH s) const
    {
        if (s) ss->AEGP_DisposeStream(s);
    }
    // keys or an expression: the row must stay shown (hiding it would hide the user's work)
    bool Animated(int index) const
    {
        AEGP_StreamRefH s = Get(index);
        if (!s) return false;
        A_long n = 0;
        A_Boolean expr = FALSE;
        if (ks) ks->AEGP_GetStreamNumKFs(s, &n);
        ss->AEGP_GetExpressionState(g_pluginId, s, &expr);
        Dispose(s);
        return n > 0 || expr;
    }
    A_long LayerId(PF_InData* in_data, int index) const
    {
        AEGP_StreamRefH s = Get(index);
        if (!s) return 0;
        A_Time t = {in_data->current_time, (A_u_long)(in_data->time_scale ? in_data->time_scale : 1)};
        AEGP_StreamValue2 v;
        AEFX_CLR_STRUCT(v);
        A_long id = 0;
        if (!ss->AEGP_GetNewStreamValue(g_pluginId, s, AEGP_LTimeMode_LayerTime, &t, TRUE, &v)) {
            id = v.val.layer_id;
            ss->AEGP_DisposeStreamValue(&v);
        }
        Dispose(s);
        return id;
    }
};

std::string Utf8(const A_UTF16Char* w)
{
    if (!w) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, (const wchar_t*)w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, (const wchar_t*)w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

// Hides / shows the rows whose state differs from what this instance last set. Two ways at once:
// AEGP's HIDDEN flag (the Effect Controls and the timeline) and PF_PUI_INVISIBLE through PF_UpdateParamUI.
bool ApplyHidden(PF_InData* in_data, PF_ParamDef* params[], const Streams& st, const std::vector<signed char>& want)
{
    std::vector<int> change;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        Instance& s = Inst(in_data);
        for (int i = 1; i < P_NUM; i++)
            if (want[i] >= 0 && s.hidden[i] != want[i]) change.push_back(i);
    }
    if (change.empty()) return false;
    Suite<AEGP_DynamicStreamSuite4> ds(in_data->pica_basicP, kAEGPDynamicStreamSuite, kAEGPDynamicStreamSuiteVersion4);
    Suite<PF_ParamUtilsSuite3> pu(in_data->pica_basicP, kPFParamUtilsSuite, kPFParamUtilsSuiteVersion3);
    if (!ds) return false;
    // tests (run_dx2_twirl.ps1): a row shown without one of the two ways, to tell which one twirls a panel open
    static const bool noUiShow = GetEnvironmentVariableA("DUPLIX2_TEST_SHOW_NO_UI", nullptr, 0) > 0;
    static const bool noAegpShow = GetEnvironmentVariableA("DUPLIX2_TEST_SHOW_NO_AEGP", nullptr, 0) > 0;
    std::vector<int> done;
    for (int i : change) {
        static const bool uiOnly = GetEnvironmentVariableA("DUPLIX2_TEST_HIDE_UI_ONLY", nullptr, 0) > 0;  // tests: never AEGP
        const bool skipUi = !want[i] && noUiShow, skipAegp = (!want[i] && noAegpShow) || uiOnly;
        if (!skipUi && pu && params && params[i] && params[i]->param_type != PF_Param_GROUP_END && i != P_GRAPH) {
            PF_ParamDef d = *params[i];
            if (want[i]) d.ui_flags |= PF_PUI_INVISIBLE;
            else d.ui_flags &= ~PF_PUI_INVISIBLE;
            pu->PF_UpdateParamUI(in_data->effect_ref, i, &d);
            params[i]->ui_flags = d.ui_flags;
        }
        if (skipAegp) {
            done.push_back(i);
            continue;
        }
        AEGP_StreamRefH s = st.Get(i);
        if (!s) continue;  // a group's end has no stream
        static const bool undoable = GetEnvironmentVariableA("DUPLIX2_TEST_SHOW_UNDOABLE", nullptr, 0) > 0;  // tests
        if (!ds->AEGP_SetDynamicStreamFlag(s, AEGP_DynStreamFlag_HIDDEN, undoable, want[i] ? TRUE : FALSE)) done.push_back(i);
        st.Dispose(s);
    }
    std::lock_guard<std::mutex> lk(g_mu);
    Instance& s = Inst(in_data);
    for (int i : done) s.hidden[i] = want[i];
    return true;
}

}  // namespace

// Tests (run_dx2_rename.ps1): with DUPLIX2_TEST_RENAME="<name>" set, a Random Seed change to 7 tries to show
// Macro 3 under that name, both ways AE might allow, and logs what each returned. The question (the user, 11/30):
// can a macro row show the macro's name while expressions keep reading it as "Macro 3"?
void MaybeTestRename(PF_InData* in_data, PF_ParamDef* params[], int changed, int seed)
{
    char name[64] = {0};
    if (changed != P_SEED || seed != 7 || !GetEnvironmentVariableA("DUPLIX2_TEST_RENAME", name, sizeof(name))) return;
    const int index = MacroParam(2);  // Macro 3
    std::u16string u16;
    for (const char* p = name; *p; ++p) u16.push_back((char16_t)(unsigned char)*p);
    // (a) the AEGP stream's name
    Streams st(in_data);
    Suite<AEGP_DynamicStreamSuite4> ds(in_data->pica_basicP, kAEGPDynamicStreamSuite, kAEGPDynamicStreamSuiteVersion4);
    A_Err ea = -1;
    if (st && ds) {
        AEGP_StreamRefH s = st.Get(index);
        if (s) ea = ds->AEGP_SetStreamName(s, (const A_UTF16Char*)u16.c_str());
        st.Dispose(s);
    }
    Log("test rename: AEGP_SetStreamName -> %d", (int)ea);
    // (b) the parameter's name through PF_UpdateParamUI
    Suite<PF_ParamUtilsSuite3> pu(in_data->pica_basicP, kPFParamUtilsSuite, kPFParamUtilsSuiteVersion3);
    PF_Err eb = -1;
    if (pu && params && params[index]) {
        PF_ParamDef d = *params[index];
        PF_STRNNCPY(d.PF_DEF_NAME, name, sizeof(d.PF_DEF_NAME));
        eb = pu->PF_UpdateParamUI(in_data->effect_ref, index, &d);
    }
    Log("test rename: PF_UpdateParamUI -> %d", (int)eb);
}

A_u_longlong InstanceId(PF_InData* in_data)
{
    if (in_data && !in_data->sequence_data) {
        // a render thread: in_data has no sequence data, the suite gives its (read only) copy (11/30: the render
        // reported its problems and macro values under instance 0, so the editor never showed them)
        Suite<PF_EffectSequenceDataSuite1> sds(in_data->pica_basicP, kPFEffectSequenceDataSuite, kPFEffectSequenceDataSuiteVersion1);
        PF_ConstHandle h = nullptr;
        if (!sds || sds->PF_GetConstSequenceData(in_data->effect_ref, &h) || !h || !*h) return 0;
        const SeqData* sd = (const SeqData*)*h;
        return sd->magic == kSeqMagic ? sd->id : 0;
    }
    if (!in_data || !in_data->sequence_data || PF_GET_HANDLE_SIZE(in_data->sequence_data) < sizeof(SeqData)) return 0;
    const SeqData* sd = (const SeqData*)PF_LOCK_HANDLE(in_data->sequence_data);
    const A_u_longlong id = sd->magic == kSeqMagic ? sd->id : 0;
    PF_UNLOCK_HANDLE(in_data->sequence_data);
    return id;
}

PF_Err SequenceSetup(PF_InData* in_data, PF_OutData* out_data)
{
    PF_Handle h = in_data->sequence_data;
    if (!h || PF_GET_HANDLE_SIZE(h) < sizeof(SeqData)) {
        if (h) PF_DISPOSE_HANDLE(h);
        h = PF_NEW_HANDLE(sizeof(SeqData));
        if (!h) return PF_Err_OUT_OF_MEMORY;
    }
    SeqData* sd = (SeqData*)PF_LOCK_HANDLE(h);
    const bool had = h == in_data->sequence_data && sd->magic == kSeqMagic && sd->origin;
    const A_u_longlong inId = had ? sd->id : 0, inOrigin = had ? sd->origin : 0;
    sd->magic = kSeqMagic;
    sd->id = g_nextId.fetch_add(1);  // a loaded or duplicated instance starts with nothing remembered
    // A copy of a live instance (the render's, 11/30; the one AE makes when it saves) keeps its origin: its reports
    // reach that instance's editor, and the editor finds the effect by it. Sequence data read from an aep (in this
    // AE session too, after its project was closed) gets a new origin: the editor of the closed project must not take
    // the reopened effect for its own (12/05).
    const char* how = "new";
    {
        std::lock_guard<std::mutex> lk(g_seqMu);
        if (!had) {
            sd->origin = sd->id;
        } else if (OriginLive(inOrigin)) {
            sd->origin = inOrigin;
            how = "a copy";
        } else {
            const auto it = g_loaded.find(inOrigin);
            if (it != g_loaded.end() && OriginLive(it->second)) {
                sd->origin = it->second;
            } else {
                sd->origin = sd->id;
                g_loaded[inOrigin] = sd->id;
            }
            how = "read from an aep";
        }
        const auto old = g_live.find(inId);
        if (had && old != g_live.end() && old->second.handle == h) g_live.erase(old);  // re-set up in place
        g_live[sd->id] = {h, sd->origin};
    }
    const A_u_longlong id = sd->id, origin = sd->origin;
    PF_UNLOCK_HANDLE(h);
    out_data->sequence_data = h;
    static std::atomic<int> logged{0};
    if (logged++ < 64)
        Log("sequence setup: instance %llu (origin %llu, %s; was instance %llu origin %llu)", id, origin, how, inId, inOrigin);
    return PF_Err_NONE;
}

A_u_longlong OriginId(PF_InData* in_data)
{
    const SeqData* sd = nullptr;
    PF_ConstHandle ch = nullptr;
    if (in_data && !in_data->sequence_data) {
        Suite<PF_EffectSequenceDataSuite1> sds(in_data->pica_basicP, kPFEffectSequenceDataSuite, kPFEffectSequenceDataSuiteVersion1);
        if (!sds || sds->PF_GetConstSequenceData(in_data->effect_ref, &ch) || !ch || !*ch) return 0;
        sd = (const SeqData*)*ch;
        return sd->magic == kSeqMagic ? sd->origin : 0;
    }
    if (!in_data || !in_data->sequence_data || PF_GET_HANDLE_SIZE(in_data->sequence_data) < sizeof(SeqData)) return 0;
    sd = (const SeqData*)PF_LOCK_HANDLE(in_data->sequence_data);
    const A_u_longlong o = sd->magic == kSeqMagic ? sd->origin : 0;
    PF_UNLOCK_HANDLE(in_data->sequence_data);
    return o;
}

void SequenceSetdown(PF_InData* in_data, PF_OutData* out_data)
{
    {
        std::lock_guard<std::mutex> lk(g_mu);
        const A_u_longlong id = InstanceId(in_data);
        if (id) g_inst.erase(id);
        std::lock_guard<std::mutex> lk2(g_layersMu);
        if (id) g_layersSet.erase(id);
        std::lock_guard<std::mutex> lk3(g_seqMu);
        if (id) g_live.erase(id);
    }
    if (in_data->sequence_data) {
        PF_DISPOSE_HANDLE(in_data->sequence_data);
        out_data->sequence_data = nullptr;
    }
}

bool UpdateParamsUI(PF_InData* in_data, PF_ParamDef* params[])
{
    if (!params || !params[P_GRAPH]) return false;
    const auto t0 = std::chrono::steady_clock::now();
    Streams st(in_data);
    if (!st) return false;
    const std::shared_ptr<const dx5::Graph> g = GraphOf(params[P_GRAPH]->u.arb_d.value);
    const uint32_t usedM = dx5::UsedMacros(*g), usedI = dx5::UsedIntMacros(*g), usedL = dx5::UsedLayers(*g);
    // the macros' names on their rows in the Effect Controls (dx2_rowname.cpp): a new name draws the rows again
    const bool names = RegisterRowNames(in_data, *g);
    std::vector<signed char> want(P_NUM, 0);
    // tests only: DUPLIX2_SHOW_ALL=1 shows every row (a script cannot set a hidden parameter)
    const bool all = GetEnvironmentVariableA("DUPLIX2_SHOW_ALL", nullptr, 0) > 0;
    // rows `first` .. `first + count - 1`; the topic and its end go with the rows
    auto group = [&](int topic, int end, int first, int count, auto shown) {
        bool any = false;
        for (int k = 0; k < count; k++) {
            const bool on = all || shown(k);
            want[first + k] = on ? 0 : 1;
            any |= on;
        }
        want[topic] = want[end] = any ? 0 : 1;
    };
    group(P_MACRO_TOPIC, P_MACRO_TOPIC_END, P_MACRO, kMacros, [&](int k) { return (usedM >> k & 1) || st.Animated(MacroParam(k)); });
    group(P_INT_TOPIC, P_INT_TOPIC_END, P_INT, kIntMacros, [&](int k) { return (usedI >> k & 1) || st.Animated(IntParam(k)); });
    const uint32_t usedF3 = dx5::UsedMacrosK(*g, dx5::MacroKind::Float3);
    {
        constexpr dx5::MacroKind kind = dx5::MacroKind::Float3;
        bool any = false;
        for (int k = 0; k < dx5::MacroDefFor(kind).count; ++k) {
            bool on = all || (usedF3 >> k & 1);
            for (int axis = 0; axis < 3 && !on; ++axis)
                on = st.Animated(MacroValueParam(kind, k, axis));
            const int first = Float3Group(k);
            std::fill_n(want.begin() + first, kMacro3SlotSize, on ? 0 : 1);
            any |= on;
        }
        want[P_F3_TOPIC] = want[P_F3_TOPIC_END] = any ? 0 : 1;
        if (any) want[P_MACRO_TOPIC] = want[P_MACRO_TOPIC_END] = 0;
    }
    group(P_COLOR_TOPIC, P_COLOR_TOPIC_END, P_COLOR, kColorMacros, [&](int k) { return st.Animated(P_COLOR + k); });
    group(P_POINT_TOPIC, P_POINT_TOPIC_END, P_POINT, kPointMacros, [&](int k) { return st.Animated(P_POINT + k); });
    uint32_t layersSet = 0;
    for (int k = 0; k < kLayers; k++)
        if (st.LayerId(in_data, P_LAYER + k) != 0) layersSet |= 1u << k;
    {
        std::lock_guard<std::mutex> lk(g_layersMu);
        g_layersSet[InstanceId(in_data)] = layersSet;
    }
    group(P_LAYER_TOPIC, P_LAYER_TOPIC_END, P_LAYER, kLayers, [&](int k) { return (usedL >> k & 1) || (layersSet >> k & 1); });
    want[P_GRAPH] = 1;  // never shown (PF_PUI_NO_ECW_UI; the flag keeps it out of the timeline too)
    // the revision keeps the PF_PUI_INVISIBLE it was made with and never gets AEGP's HIDDEN (AE ignores the change of
    // a row AEGP hides: the frame was not drawn again, 11/29)
    want[P_REVISION] = -1;
    bool changed = ApplyHidden(in_data, params, st, want);

    // the macros' slider ranges from the graph (PF_UpdateParamUI is not saved: applied again every time)
    Suite<PF_ParamUtilsSuite3> pu(in_data->pica_basicP, kPFParamUtilsSuite, kPFParamUtilsSuiteVersion3);
    int ranges = 0;
    auto floatRange = [&](int index, const dx5::MacroSetting& m) {
        PF_ParamDef* p = params[index];
        if (!p || p->param_type != PF_Param_FLOAT_SLIDER) return;
        const PF_FpShort lo = (PF_FpShort)m.sliderMin, hi = (PF_FpShort)m.sliderMax;
        if (p->u.fs_d.slider_min == lo && p->u.fs_d.slider_max == hi) return;
        PF_ParamDef d = *p;
        d.u.fs_d.slider_min = lo;
        d.u.fs_d.slider_max = hi;
        if (!pu->PF_UpdateParamUI(in_data->effect_ref, index, &d)) {
            p->u.fs_d.slider_min = lo, p->u.fs_d.slider_max = hi;
            ranges++;
        }
    };
    auto intRange = [&](int index, const dx5::MacroSetting& m) {
        PF_ParamDef* p = params[index];
        if (!p || p->param_type != PF_Param_SLIDER) return;
        const PF_ParamValue lo = (PF_ParamValue)std::llround(m.sliderMin), hi = (PF_ParamValue)std::llround(m.sliderMax);
        if (p->u.sd.slider_min == lo && p->u.sd.slider_max == hi) return;
        PF_ParamDef d = *p;
        d.u.sd.slider_min = lo;
        d.u.sd.slider_max = hi;
        if (!pu->PF_UpdateParamUI(in_data->effect_ref, index, &d)) {
            p->u.sd.slider_min = lo, p->u.sd.slider_max = hi;
            ranges++;
        }
    };
    if (pu) {
        for (dx5::MacroKind kind : dx5::kMacroKinds) {
            const auto* settings = dx5::MacroSettings(*g, kind);
            const int axes = dx5::IsMacro3(kind) ? 3 : 1;
            for (int k = 0; k < dx5::MacroDefFor(kind).count; ++k)
                for (int axis = 0; axis < axes; ++axis) {
                    const int index = MacroValueParam(kind, k, axis);
                    if (dx5::IsIntMacro(kind)) intRange(index, settings[k]);
                    else floatRange(index, settings[k]);
                }
        }
    }
    changed |= ranges > 0 || names;
    Log("params ui: macros used %08x, int macros used %08x, float3 %02x, layers used %02x, %d range(s) set, %.1f ms (instance %llu)",
        usedM, usedI, usedF3, usedL, ranges,
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(),
        (unsigned long long)InstanceId(in_data));
    return changed;
}

uint32_t LayersSet(PF_InData* in_data)
{
    std::lock_guard<std::mutex> lk(g_layersMu);
    const auto it = g_layersSet.find(InstanceId(in_data));
    return it == g_layersSet.end() ? 0 : it->second;
}

}  // namespace dx2

namespace dx2 {
namespace {
struct ProblemReport {
    uint32_t revision = 0;
    std::vector<std::string> problems;
};
std::mutex g_problemMu;
std::map<A_u_longlong, ProblemReport> g_problems;
}  // namespace

void ReportProblems(A_u_longlong instance, uint32_t revision, const std::vector<std::string>& problems)
{
    if (!instance) return;
    std::lock_guard<std::mutex> lk(g_problemMu);
    ProblemReport& r = g_problems[instance];
    r.revision = revision;
    r.problems = problems;
}

bool Problems(A_u_longlong instance, uint32_t revision, std::vector<std::string>* out)
{
    std::lock_guard<std::mutex> lk(g_problemMu);
    auto it = g_problems.find(instance);
    if (it == g_problems.end() || it->second.revision != revision) return false;
    *out = it->second.problems;
    return true;
}

namespace {
std::map<A_u_longlong, MacroSnapshot> g_macroValues;  // behind g_problemMu
}  // namespace

void ReportMacroValues(A_u_longlong instance, const MacroSnapshot& snapshot)
{
    if (!instance) return;
    std::lock_guard<std::mutex> lk(g_problemMu);
    MacroSnapshot& report = g_macroValues[instance];
    for (dx5::MacroKind kind : dx5::kMacroKinds) {
        const int family = static_cast<int>(kind);
        const uint32_t known = snapshot.known[family];
        for (int k = 0; k < dx5::MacroDefFor(kind).count; ++k)
            if (known >> k & 1) report.At(kind, k) = snapshot.At(kind, k);
        report.known[family] |= known;
    }
}

bool MacroValues(A_u_longlong instance, MacroSnapshot* snapshot)
{
    std::lock_guard<std::mutex> lk(g_problemMu);
    auto it = g_macroValues.find(instance);
    if (it == g_macroValues.end()) return false;
    *snapshot = it->second;
    return true;
}

}  // namespace dx2
