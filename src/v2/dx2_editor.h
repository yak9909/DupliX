// DupliX 2: what the editor's window (dx2_editor_win.cpp) and its host share. The host is After Effects
// (dx2_editor.cpp) or the editor on its own (src/editor_app: no AE, for trying and testing the editor).
// Main thread only (the window, the idle hook and the UI commands all run on it), except where noted.
#pragma once

#include "v2/dx2.h"

namespace dx2 {
namespace ed {

// The instance the editor edits, and its graph as the editor shows it.
struct Session {
    AEGP_EffectRefH eff = nullptr;  // kept while the editor is open; never used after its instance went away
    A_u_longlong instance = 0;
    A_u_longlong origin = 0;        // what the render's reports are keyed by (dx2::OriginId)
    dx5::Graph graph;               // the editor's copy (written to AE by Commit)
    HWND wnd = nullptr;
    bool closing = false;           // the window is gone: the idle hook disposes the reference after the writes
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

// ---- the window (dx2_editor_win.cpp) ----
// `owner`: the window it stays above (AE's main window), or nullptr.
HWND CreateEditorWindow(Session* s, HWND owner);
// The graph changed outside the editor (AE's undo): redraw it as it is now.
void GraphReloaded(HWND wnd);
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
