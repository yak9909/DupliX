// DupliX 2 Editor on its own: a window that draws the graph's copies roughly as After Effects would show them (for
// checking only: AE's default camera, each copy a 100 x 100 shape; docs/superpowers/specs/2026-12-01-preview-exe-design.md).
#pragma once

#include <string>

#include "graph/eval.h"

namespace dx2::preview {

// The result drawn (the window is made the first time).
void PreviewShow(const dxg::EvalResult& r);
// The result drawn on a 960 x 540 picture, saved as a PNG. False when it cannot be written.
bool PreviewShot(const std::wstring& pngPath);
// What a layer shows ("square", "image:C:/a.png" ...; slot 0 This Layer, 1..8 Layer 1..8). False when it does not read.
bool PreviewSetLook(int slot, const std::wstring& look);

}  // namespace dx2::preview
