// DupliX 2: Hidden by 3D Layers (DupliX's Fast (2D), the user 11/30 and 12/01): the textures classic 3D asks for the
// comp's 3D layers while a frame is drawn are kept for this effect's SmartRender later in that frame on the same thread
// (AE asks them after this layer's PreRender and before its SmartRender: DupliX's tests/ae/occ_spike.jsx).
// Only AEGPDriver's two texture entry points into BEE.dll are replaced (its import table); a replacement there already
// (DupliX's, when both are loaded) is called in turn, so the two plugins' replacements chain whichever came first.
#pragma once

#include <vector>

#include "AE_GeneralPlug.h"
#include "SPBasic.h"

namespace dx2 {

struct OccTexture {
    int compItemId = 0, layerId = 0;
    AEGP_WorldH world = nullptr;  // a copy of AE's texture (disposed with OccDispose)
    double m3[9] = {};            // texture px -> the render's (downsampled) layer px, row vectors
};

// GlobalSetup (AE's main thread). False when AEGPDriver's entry points or BEE's helpers are not there.
bool InstallOccHooks(SPBasicSuite* pica, AEGP_PluginID pluginId);
bool OccHooksOn();
// PreRender: this thread's kept textures are emptied and the next ones kept; SmartRender takes them (and stops keeping).
void OccCaptureBegin();
void OccCaptureTake(std::vector<OccTexture>* out);
void OccDispose(std::vector<OccTexture>& v);

}  // namespace dx2
