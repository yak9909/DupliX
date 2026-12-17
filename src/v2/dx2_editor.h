// DupliX 2: what the editor's window (dx2_editor_win.cpp) and its host share. The host is After Effects
// (dx2_editor.cpp) or the editor on its own (src/editor_app: no AE, for trying and testing the editor).
// Main thread only (the window, the idle hook and the UI commands all run on it), except where noted.
#pragma once

#include "v2/dx2.h"

namespace dx2 {
namespace ed {

// An applied effect, found again in the current project each time it is used (dx2_editor.cpp).
// `origin` names the effect: AE's copies of its sequence data each get a new `instance` but keep the origin.
struct EffectTarget {
    A_u_longlong origin = 0;        // also what the render's reports are keyed by (dx2::OriginId)
    A_u_longlong instance = 0;      // the copy the command came from: preferred if two effects share the origin
    A_long compId = 0;
    AEGP_LayerIDVal layerId = 0;
    AEGP_InstalledEffectKey effectKey = AEGP_InstalledEffectKey_NONE;
};

// The instance the editor edits, and its graph as the editor shows it.
struct Session {
    EffectTarget target;
    dx5::Graph graph;               // the editor's copy (written to AE by Commit)
    HWND wnd = nullptr;
    bool closing = false;           // the window is gone: the idle hook retires the session
};
Session* Current();  // nullptr if no editor is open

// The editor's change to `graph` is done: a new revision, queued for the idle hook (one undo step with `macros`).
// `drag` (not 0) names a drag: its writes while it goes on (`live`) and the one when it ends are one undo step, and a
// live write still queued is replaced by the next (the user, 11/30: a value dragged shows while it is dragged).
void Commit(const char* why, const std::vector<dx5::MacroWrite>& macros = {}, uint64_t drag = 0, bool live = false);
// A drag's live write, done at once instead of in the idle hook (AE calls none while the mouse goes on moving),
// at most every 33 ms. From the editor's window (AE's main thread).
void WriteLiveNow();
// AE's Undo / Redo, from the editor's Ctrl+Z / Ctrl+Shift+Z (run by the idle hook).
void RequestUndo(bool redo);
// The window of `s` was destroyed (WM_DESTROY).
void WindowGone(Session* s);
// The node the editor looks at changed: the rack's selected unit, else the node view's selected node (0: none);
// `inGroup`: inside an opened group's or Expression's body (its ids are the body's). The editor on its own passes it
// to its debug window; AE does nothing.
void FocusChanged(uint32_t node, bool inGroup);
// F12: the editor on its own opens its debug window; AE does nothing.
void ShowDebugWindow();

// ---- the window (dx2_editor_win.cpp) ----
// `owner`: the window it stays above (AE's main window), or nullptr.
HWND CreateEditorWindow(Session* s, HWND owner);
// The graph changed outside the editor (AE's undo): redraw it as it is now.
void GraphReloaded(HWND wnd);
// The time of the effect's layer at AE's current time indicator (seconds): the editor's values are made at it (D49:
// a formula of time shows its value now; D50). From the idle hook; the editor on its own stays at 0.
void SetEditorTime(double seconds);
// The macros' values at that time (the streams read by the idle hook; G3b3 final review I1: a render's report could be
// another frame's). Replaces what the editor shows on Macro nodes and in fields.
void SetEditorMacros(const MacroSnapshot& macros);
// Fits the node view of the open editor to the client area.
void EditorFitAll();
// Saves the editor's client area as a PNG. View 0 is Nodes, view 1 is Rack.
bool EditorShot(const std::wstring& path, int view);
// Tests: runs the editor test script at `path` on the open window (one step every 40 ms; see dx2_editor_win.cpp).
// When it ends it logs "EDITOR TEST PASS" or "EDITOR TEST FAIL" and, if `closeAtEnd`, closes the window.
void StartTestScript(const std::string& path, bool closeAtEnd);
// -1 while no test script has ended, else the number of its checks that failed.
int TestFailures();

}  // namespace ed
}  // namespace dx2
