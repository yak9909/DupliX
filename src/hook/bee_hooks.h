// Installs the BEE.dll / AEGPDriver.aex replacements that make AE render a registered layer as n
// classic-3D sub-layers. Spec: docs/superpowers/specs/2026-11-24-duplix-sublayer-design.md section 3.
#pragma once

#include <vector>

#include "AE_GeneralPlug.h"
#include "SPBasic.h"

namespace rnd {

enum class HookStatus { NotInstalled, Installed, MissingSymbols };

// Call once from PF_Cmd_GLOBAL_SETUP. The calling thread is remembered as AE's main thread:
// hooks never call AEGP on it (doing so from inside BEE virtuals hung AE in the spike).
HookStatus InstallHooks(SPBasicSuite* pica, AEGP_PluginID pluginId);
HookStatus GetHookStatus();
// The front and back groups of the group drawing may be planned (their reorder hook is in and they are switched on)
bool FrontBackGroupsOn();
bool IsMainThread();  // the thread that ran InstallHooks (GLOBAL_SETUP)
// Finds BEE's internal type key of this effect (not the AEGP installed key) once per process:
// `layer` has this effect at AEGP index `effectIndex`. Call from the effect's own render commands.
// The hooks then also require BEE_Layer::HasEffectApplied(key): AE sends no command when the effect
// is deleted (it keeps the instance for undo), so a stale registration must not keep turning the
// layer into copies.
void ResolveEffectTypeKey(const void* layer, int effectIndex);
bool EffectTypeKeyKnown();
bool LayerHasThisEffect(const void* layer);  // AEGP_LayerH is a BEE_Layer*; true while the key is unknown
// 3D switch on and this effect present and switched on (BEE/FLT reads only; any thread).
bool LayerIsLive(const void* layer);

struct ParamSnapshot;
// Reads the DupliX parameters of `eff` and the anchor point of its layer L at layer time t.
// valid = false when the effect is switched off or L is not a 3D layer. Returns false if a read failed.
// Needs InstallHooks to have run (it stores the suite pointer and plugin ID).
bool ReadParamsFromEffect(AEGP_EffectRefH eff, AEGP_LayerH L, const A_Time& t, ParamSnapshot* out);
// Anchor point of L at layer time t (layer-space px). Needs InstallHooks to have run.
bool ReadLayerAnchor(AEGP_LayerH L, const A_Time& t, double* x, double* y);
// Finds L's DupliX effect and reads it at layer time t (render threads only). False if a read failed; an absent
// or switched-off effect gives true with out->valid = false. *effectIndex (optional): its AEGP index, *otherActive
// (optional): the layer's other active effects. Needs InstallHooks to have run.
bool ReadLayerParams(AEGP_LayerH L, const A_Time& t, ParamSnapshot* out, int* effectIndex = nullptr,
                     int* otherActive = nullptr);
SPBasicSuite* HookPica();
AEGP_PluginID HookPluginId();

// Occlusion in Fast (2D) (the user, 11/30): the textures classic 3D asks for its 3D layers while a frame is drawn,
// kept for a Fast render later in that frame on the same thread (AE asks them after the Fast layer's PreRender and
// before its SmartRender: tests/ae/occ_spike.jsx). Begin (from PreRender) empties this thread's list and keeps the
// next textures; Take hands them over (the caller disposes each world with AEGP_WorldSuite) and stops keeping.
struct OccTexture {
    int compItemId = 0, layerId = 0;
    AEGP_WorldH world = nullptr;  // a copy of AE's texture
    double m3[9] = {};            // texture px -> the render's (downsampled) layer px, row vectors
};
void OccCaptureBegin();
void OccCaptureTake(std::vector<OccTexture>* out);

}  // namespace rnd
