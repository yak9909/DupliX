// DupliX 2 Editor on its own: the debug window "DupliX 2 Debug" (docs/superpowers/specs/2026-12-17-debug-window-
// design.md). What the evaluation hides about the unit the editor looks at: its signature, what it received and made,
// the copies' tree, the columns and their types, its inputs. Opened with F12 in the editor; not in After Effects.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dxg6/eval.h"
#include "dxg6/graph.h"

namespace dx2::debugwin {

// The graph or the macros changed (evaluated again unless locked).
void DebugUpdate(const dx5::Graph& g, const dx5::EvalContext& ctx);
// The node the editor looks at (0: none; inGroup: an opened body's id, not the drawn graph's).
void DebugFocus(uint32_t node, bool inGroup);
// The window shown (made the first time).
void DebugShow();
// For --debug-shot: the copy to look at inside containers (outermost first), then the window's content as a PNG.
void DebugSetCopy(const std::vector<int>& copy);
bool DebugShot(const std::wstring& png);

}  // namespace dx2::debugwin
