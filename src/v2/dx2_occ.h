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
// Which frame a capture is for: the comp, the time and the downsample of the PreRender that began it.
struct OccFrame {
    int compItemId = 0;
    long long time = 0;
    unsigned scale = 0;
    double dsX = 0, dsY = 0;
    bool operator==(const OccFrame& o) const
    {
        return compItemId == o.compItemId && time == o.time && scale == o.scale && dsX == o.dsX && dsY == o.dsY;
    }
};
// PreRender: the next textures on this thread are kept; SmartRender takes them (and stops keeping). The ones kept so far
// are emptied, except while this thread keeps them for the same frame: with this effect's layer 3D, AE asks its texture
// after the 3D layers' and runs its PreRender (several times) and SmartRender inside that request (run_dx2_occ.ps1,
// self3d), so a new start there would drop the 3D layers' textures of this very frame.
void OccCaptureBegin(const OccFrame& frame);
void OccCaptureTake(std::vector<OccTexture>* out);
void OccDispose(std::vector<OccTexture>& v);
// DUPLIX_OCC_TRACE=1 (tests/ae/run_dx2_occ.ps1): one log line per PreRender, draw and texture the entry points see
bool OccTrace();

}  // namespace dx2
