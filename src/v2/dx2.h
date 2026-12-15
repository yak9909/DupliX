// DupliX 2 (design v4): shared declarations of the effect's files.
#pragma once

#define PF_DEEP_COLOR_AWARE 1

#include "AEConfig.h"
#ifdef AE_OS_WIN
#include <Windows.h>
#endif

#include "entry.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_Macros.h"
#include "Param_Utils.h"
#include "AE_EffectCBSuites.h"
#include "AE_EffectSuites.h"
#include "AE_AdvEffectSuites.h"
#include "AE_EffectUI.h"
#include "AE_GeneralPlug.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/eval.h"
#include "dxg6/graph.h"
#include "dxg6/lang.h"
#include "v2/dx2_flags.h"
#include "v2/dx2_occ.h"
#include "v2/dx2_params.h"

namespace dx2 {

// one line to the file named by DUPLIX2_LOG or DUPLIX_LOG (no-op if neither is set)
void Log(const char* fmt, ...);

extern AEGP_PluginID g_pluginId;
extern SPBasicSuite* g_pica;  // set on every command (the idle hook and the editor use it)

template <class T>
struct Suite {
    SPBasicSuite* sp;
    T* s = nullptr;
    const char* name;
    int32 ver;
    Suite(SPBasicSuite* p, const char* n, int32 v) : sp(p), name(n), ver(v)
    {
        if (!sp || sp->AcquireSuite(n, v, (const void**)&s) != kSPNoError) s = nullptr;
    }
    ~Suite()
    {
        if (s) sp->ReleaseSuite(name, ver);
    }
    T* operator->() const { return s; }
    explicit operator bool() const { return s != nullptr; }
};

// ---- the graph data (dx2_arb.cpp) ----
// A new handle holding `text` (the graph's stored form); nullptr if out of memory.
PF_Handle NewGraphHandle(const std::string& text);
// The text in a graph handle ("" if none).
std::string GraphText(PF_Handle h);
// The graph in a handle, parsed once per distinct text (a cache shared by all threads, behind a mutex).
// Never null: a graph that cannot be read is an empty graph.
std::shared_ptr<const dx5::Graph> GraphOf(PF_Handle h);
std::shared_ptr<const dx5::Graph> GraphOfText(const std::string& text);
// Rewrites the handle (resized; it may move, so *h is updated) with `text`: for a change made in a UI event
// through params[].
bool SetGraphHandle(PF_Handle* h, const std::string& text);
PF_Err HandleArb(PF_InData* in_data, PF_OutData* out_data, PF_ArbParamsExtra* x);
std::string DefaultGraphText();
// The graph's number written in the hidden Graph Revision with it (plan 2026-12-15-speed-prerender): FNV-1a 64 of the
// stored text, its low 31 bits (0 taken as 1). The same text, the same number: PreRender finds a graph it read before
// by this number without checking the graph data out. Two different graphs of one session share a number with odds
// of about N^2 / 2^32 for N graphs.
A_long GraphRevision(const std::string& text);
// PreRender forgets the graphs it found by revision (a graph written without its revision: they may be stale).
void ForgetGraphRevisions();

// ---- AEGP (dx2_aegp.cpp): UI commands and the idle hook only, never render ----
// Sequence data: an id per instance (what it remembers in the UI is keyed by it). SEQUENCE_SETUP and RESETUP.
PF_Err SequenceSetup(PF_InData* in_data, PF_OutData* out_data);
void SequenceSetdown(PF_InData* in_data, PF_OutData* out_data);
A_u_longlong InstanceId(PF_InData* in_data);
// The instance a render's copy of the sequence data came from (its own id for the instance itself): what the render
// reports (problems, macro values) is keyed by it, so the instance's editor finds it.
A_u_longlong OriginId(PF_InData* in_data);
// Hides the macro and layer rows the graph does not use (rows with keys or expressions stay), and gives the
// macros their slider ranges from the graph. Returns true if a row changed (then PF_OutFlag_REFRESH_UI).
bool UpdateParamsUI(PF_InData* in_data, PF_ParamDef* params[]);
// Bit k: Layer k+1 is set (as the last UPDATE_PARAMS_UI read it), for the Overview: no AEGP while it draws.
uint32_t LayersSet(PF_InData* in_data);
// Tests: DUPLIX2_TEST_RENAME="<name>" and Random Seed set to 7 try to show Macro 3 under that name (logged).
void MaybeTestRename(PF_InData* in_data, PF_ParamDef* params[], int changed, int seed);
// The problems the last evaluation of an instance's graph found (any thread: PreRender reports, the editor reads).
// Kept with the graph's revision: the editor shows them only for the graph it has.
void ReportProblems(A_u_longlong instance, uint32_t revision, const std::vector<std::string>& problems);
bool Problems(A_u_longlong instance, uint32_t revision, std::vector<std::string>* out);
// The last reported values, indexed by family and slot. Scalar families use X only.
struct MacroSnapshot {
    using Axes = std::array<double, 3>;
    std::array<std::array<Axes, dx5::kNumMacros>, std::size(dx5::kMacroKinds)> values{};
    std::array<uint32_t, std::size(dx5::kMacroKinds)> known{};
    Axes& At(dx5::MacroKind kind, int k) { return values[static_cast<int>(kind)][k]; }
    const Axes& At(dx5::MacroKind kind, int k) const { return values[static_cast<int>(kind)][k]; }
    dx5::Vec3 Triple(dx5::MacroKind kind, int k) const
    {
        const Axes& a = At(kind, k);
        return {a[0], a[1], a[2]};
    }
    bool Knows(dx5::MacroKind kind, int k) const
    {
        return k >= 0 && k < dx5::MacroDefFor(kind).count && (known[static_cast<int>(kind)] >> k & 1);
    }
};
void ReportMacroValues(A_u_longlong instance, const MacroSnapshot& snapshot);
bool MacroValues(A_u_longlong instance, MacroSnapshot* snapshot);

// ---- the editor (dx2_editor.cpp) ----
void OpenEditor(PF_InData* in_data);
// The Overview's preset buttons: the preset's graph and its macros written through the idle hook, one undo step
// (a UI event's in-place change of the Arbitrary Data was not taken by AE: only the macros changed, 11/28).
// `delayMs` holds the write back (tests: the script that asked is still running).
void QueuePreset(PF_InData* in_data, int index, int delayMs = 0);
// SEQUENCE_SETDOWN of an instance (any thread): logged only. The editor finds its effect in the current project
// each time instead (the call does not come for every instance when a project closes).
void EditorInstanceGone(A_u_longlong instance);
// PF_Cmd_COMPLETELY_GENERAL: identify an applied effect found in the current project.
void EditorQueryInstance(PF_InData* in_data, void* extra);
// The idle hook (registered at GLOBAL_SETUP).
A_Err IdleHook(AEGP_GlobalRefcon, AEGP_IdleRefcon, A_long* max_sleep);
// Tests: DUPLIX2_TEST_SCRIPT=<file> runs that editor script on this instance through the editor (once per script
// and instance) when its Random Seed changes (`changed` is the parameter's index, `seed` its new value). A file
// with lines "== seed <n> ==" holds one script per seed value.
void MaybeRunTestScript(PF_InData* in_data, int changed, int seed);

// ---- custom UI (dx2_ui.cpp) ----
PF_Err HandleEvent(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output,
                   PF_EventExtra* extra);
constexpr int kOverviewHeight = 132;

// ---- an experiment (dx2_textprobe.cpp): with DUPLIX2_TEXT_PROBE=1 only, logs the texts AE draws (passed on
// unchanged). GLOBAL_SETUP / GLOBAL_SETDOWN ----
void InstallTextProbe();
void RemoveTextProbe();
bool TextProbeOn();
void TextProbeFlush(const char* label);  // DUPLIX2_TEXT_PROBE=2: the texts counted per panel since the last, logged

// ---- the macros' names on their rows in the Effect Controls (dx2_rowname.cpp): GLOBAL_SETUP / GLOBAL_SETDOWN;
// each instance registers its macros' names from UI commands (true: they changed, the rows must be drawn again) and
// is forgotten at its own SEQUENCE_SETDOWN ----
void InstallRowNames();
void RemoveRowNames();
bool RegisterRowNames(PF_InData* in_data, const dx5::Graph& g);
void ForgetRowNames(PF_InData* in_data);

// ---- render (dx2_render.cpp) ----
PF_Err PreRender(PF_InData* in_data, PF_OutData* out_data, PF_PreRenderExtra* extra);
PF_Err SmartRender(PF_InData* in_data, PF_OutData* out_data, PF_SmartRenderExtra* extra);
// DupliX's Fast on the GPU (CUDA; dx2_render.cpp)
PF_Err GpuDeviceSetup(PF_InData* in_data, PF_OutData* out_data, PF_GPUDeviceSetupExtra* extra);
PF_Err GpuDeviceSetdown(PF_GPUDeviceSetdownExtra* extra);
PF_Err SmartRenderGpu(PF_InData* in_data, PF_OutData* out_data, PF_SmartRenderExtra* extra);

}  // namespace dx2
