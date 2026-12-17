// DupliX 2 Editor on its own: the editor's window (src/v2/dx2_editor_win.cpp, the very same) without After Effects,
// to try the editor and to test it (the user, 11/30). Here the host keeps the graph, its undo steps and the macros'
// values itself, and works the graph out to show what a render would find wrong.
//   DupliX2Editor.exe [--graph FILE] [--out FILE] [--log FILE] [--test SCRIPT]
//                     [--editor-shot FILE | --rack-shot FILE]
//     --graph  the graph to open (its stored text; default: the default preset)
//     --out    where each change is written (the stored text; FILE.code.txt gets its code). Default: --graph's file
//     --log    the log (as the effect's; the test script's results go there)
//     --test   runs that editor test script (dx2_editor_win.cpp) and closes; the exit code is the failures
//     --debug-shot FILE [--debug-node ID] [--debug-copy 1/0]   the debug window's content (F12) as a PNG, then out
#include "v2/dx2_editor.h"
#include "editor_app/debug_win.h"
#include "editor_app/preview_win.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>

namespace dx2 {

AEGP_PluginID g_pluginId = 0;
SPBasicSuite* g_pica = nullptr;  // no AE: every suite is missing

namespace {
std::string g_logPath, g_outPath;
std::mutex g_logMu;
std::vector<std::string> g_problems;
uint32_t g_problemRevision = 0;
MacroSnapshot g_macros;
// the undo steps: the stored text after each change; g_at is the one shown
std::vector<std::string> g_history;
size_t g_at = 0;
uint64_t g_lastDrag = 0;
ed::Session g_session;
bool g_open = false;

std::string ReadFile(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    std::stringstream b;
    b << f.rdbuf();
    return b.str();
}

void WriteFile(const std::string& path, const std::string& text)
{
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << text;
}

void ApplyMacroWrites(const std::vector<dx5::MacroWrite>& macros)
{
    for (const dx5::MacroWrite& m : macros) {
        if (m.k < 0 || m.k >= dx5::MacroDefFor(m.kind).count) continue;
        auto& value = g_macros.At(m.kind, m.k);
        if (dx5::IsMacro3(m.kind)) value = {m.value3.x, m.value3.y, m.value3.z};
        else value[0] = m.kind == dx5::MacroKind::Int ? (double)std::llround(m.value) : m.value;
    }
}

// what a render would find wrong, and the macros' values it would read
void Evaluate()
{
    dx5::EvalContext ctx;
    ctx.macro = [](int k, double) { return g_macros.At(dx5::MacroKind::Float, k)[0]; };
    ctx.intMacro = [](int k, double) { return (int64_t)g_macros.At(dx5::MacroKind::Int, k)[0]; };
    ctx.macro3 = [](int k, double) { return g_macros.Triple(dx5::MacroKind::Float3, k); };
    ctx.layersSet = 0xff;  // the preview: every layer has something to show
    const dxg::EvalResult r = dx5::Evaluate(g_session.graph, ctx);
    g_problems = r.warnings;
    g_problemRevision = g_session.graph.revision;
    preview::PreviewShow(r);
    debugwin::DebugUpdate(g_session.graph, ctx);
}

void Written(const char* why, bool live)
{
    const std::string text = dx5::Serialize(g_session.graph);
    if (!g_outPath.empty()) {
        WriteFile(g_outPath, text);
        WriteFile(g_outPath + ".code.txt", dx5::GraphToCode(g_session.graph));
    }
    Evaluate();
    Log("write (%s%s): graph %zu bytes, revision %u, undo step %zu of %zu", why, live ? ", live" : "", text.size(),
        (unsigned)g_session.graph.revision, g_at + 1, g_history.size());
}
}  // namespace

void Log(const char* fmt, ...)
{
    if (g_logPath.empty()) return;
    char msg[8192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::lock_guard<std::mutex> lk(g_logMu);
    FILE* f = nullptr;
    if (fopen_s(&f, g_logPath.c_str(), "a") || !f) return;
    fprintf(f, "[%02d:%02d:%02d.%03d] dx2: %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, msg);
    fclose(f);
}

void ReportProblems(A_u_longlong, uint32_t, const std::vector<std::string>&) {}
bool Problems(A_u_longlong, uint32_t revision, std::vector<std::string>* out)
{
    if (revision != g_problemRevision) return false;
    *out = g_problems;
    return true;
}
void ReportMacroValues(A_u_longlong, const MacroSnapshot&) {}
bool MacroValues(A_u_longlong, MacroSnapshot* snapshot)
{
    *snapshot = g_macros;
    snapshot->known.fill(UINT32_MAX);
    return true;
}

namespace ed {

Session* Current() { return g_open ? &g_session : nullptr; }

void Commit(const char* why, const std::vector<dx5::MacroWrite>& macros, uint64_t drag, bool live)
{
    if (!g_open) return;
    g_session.graph.revision++;
    ApplyMacroWrites(macros);
    const std::string text = dx5::Serialize(g_session.graph);
    // a drag's writes are one undo step (as in AE)
    if (drag && drag == g_lastDrag && !g_history.empty()) {
        g_history[g_at] = text;
    } else {
        g_history.resize(g_at + 1);
        g_history.push_back(text);
        g_at = g_history.size() - 1;
    }
    g_lastDrag = drag;
    Written(why, live);
}

void RequestUndo(bool redo)
{
    if (redo ? g_at + 1 >= g_history.size() : g_at == 0) return;
    g_at += redo ? 1 : -1;
    dx5::Graph g;
    if (!dx5::Parse(g_history[g_at], &g)) return;
    const uint32_t rev = g_session.graph.revision + 1;
    g_session.graph = g;
    g_session.graph.revision = rev;  // as AE's undo: the editor sees a new revision
    g_lastDrag = 0;
    Log("editor: %s: undo step %zu of %zu", redo ? "redo" : "undo", g_at + 1, g_history.size());
    Written(redo ? "redo" : "undo", false);
    GraphReloaded(g_session.wnd);
}

void WindowGone(Session*)
{
    g_open = false;
    PostQuitMessage(0);
}

// on its own the writes are made at once (Commit): no idle hook to ask for
void WriteLiveNow() {}

void FocusChanged(uint32_t node, bool inGroup) { debugwin::DebugFocus(node, inGroup); }
void ShowDebugWindow() { debugwin::DebugShow(); }

}  // namespace ed
}  // namespace dx2

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    using namespace dx2;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::string graphPath, testPath;
    std::wstring shotPath, editorShotPath;
    int editorShotView = -1;
    std::vector<std::wstring> looks;  // --look N=WHAT (the preview: 0 This Layer, 1..8)
    std::wstring debugShotPath;
    std::string debugNodeText;  // an id, or a node type (its first node)
    std::vector<int> debugCopy;
    auto u8 = [](const wchar_t* w) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        std::string s((size_t)std::max(n - 1, 0), '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
        return s;
    };
    for (int i = 1; i < argc; i += 2) {
        const std::string k = u8(argv[i]);
        if (k == "--editor-shot" || k == "--rack-shot") {
            editorShotView = k == "--editor-shot" ? 0 : 1;
            editorShotPath = i + 1 < argc ? argv[i + 1] : L"";
            continue;
        }
        if (i + 1 == argc) break;
        const std::string v = u8(argv[i + 1]);
        if (k == "--graph") graphPath = v;
        else if (k == "--out") g_outPath = v;
        else if (k == "--log") g_logPath = v;
        else if (k == "--test") testPath = v;
        else if (k == "--shot") shotPath = argv[i + 1];
        else if (k == "--look") looks.push_back(argv[i + 1]);
        else if (k == "--debug-shot") debugShotPath = argv[i + 1];
        else if (k == "--debug-node") debugNodeText = v;
        else if (k == "--debug-copy")
            for (size_t a = 0; a < v.size();) {
                const size_t b = v.find('/', a);
                debugCopy.push_back(std::atoi(v.substr(a, b == std::string::npos ? std::string::npos : b - a).c_str()));
                if (b == std::string::npos) break;
                a = b + 1;
            }
    }
    for (const std::wstring& lk : looks) {
        const size_t eq = lk.find(L'=');
        if (eq == std::wstring::npos || !preview::PreviewSetLook(_wtoi(lk.substr(0, eq).c_str()), lk.substr(eq + 1)))
            Log("editor app: --look %s does not read", u8(lk.c_str()).c_str());
    }
    LocalFree(argv);
    if (g_outPath.empty()) g_outPath = graphPath;
    for (int k = 0; k < dx5::kNumMacros; ++k) g_macros.At(dx5::MacroKind::Float, k)[0] = dx5::MacroDefault(k);
    for (int k = 0; k < dx5::kNumIntMacros; ++k) g_macros.At(dx5::MacroKind::Int, k)[0] = (double)dx5::IntMacroDefault(k);
    const dx5::Preset preset = dx5::DefaultPreset();
    g_session.graph = preset.graph;
    ApplyMacroWrites(preset.macros);
    if (!graphPath.empty()) {
        std::string err;
        dx5::Graph g;
        const std::string text = ReadFile(graphPath);
        std::vector<dx5::Diag> errs, notes;
        if (!text.empty() && dx5::Parse(text, &g, &err)) g_session.graph = g;
        else if (dx5::Graph c; !text.empty() && dx5::ApplyCode(c, text, &errs, &notes)) g_session.graph = c;  // its code
        else if (!text.empty()) Log("editor app: %s does not read (%s): the default preset instead", graphPath.c_str(), err.c_str());
    }
    g_history = {dx5::Serialize(g_session.graph)};
    g_at = 0;
    Evaluate();
    if (!debugShotPath.empty()) {
        // the debug window's content for that node and copy, as a PNG, then out (no editor window)
        uint32_t debugNode = 0;
        if (!debugNodeText.empty() && std::isdigit((unsigned char)debugNodeText[0])) {
            debugNode = (uint32_t)std::strtoul(debugNodeText.c_str(), nullptr, 10);
        } else {
            // TYPE or TYPE:N (its Nth node of that type, from 0)
            const size_t colon = debugNodeText.find(':');
            const std::string type = debugNodeText.substr(0, colon);
            int nth = colon == std::string::npos ? 0 : std::atoi(debugNodeText.c_str() + colon + 1);
            for (const dx5::Node& n : g_session.graph.nodes)
                if (n.type == type && nth-- == 0) {
                    debugNode = n.id;
                    break;
                }
        }
        debugwin::DebugFocus(debugNode, false);
        debugwin::DebugSetCopy(debugCopy);
        return debugwin::DebugShot(debugShotPath) ? 0 : 4;
    }
    g_open = true;
    g_session.wnd = ed::CreateEditorWindow(&g_session, nullptr);
    Log("editor app: opened (%s)", graphPath.empty() ? "the default preset" : graphPath.c_str());
    if (!g_session.wnd) return editorShotView >= 0 ? 4 : 2;
    if (editorShotView >= 0) {
        ed::EditorFitAll();
        return ed::EditorShot(editorShotPath, editorShotView) ? 0 : 4;
    }
    if (!shotPath.empty()) return preview::PreviewShot(shotPath) ? 0 : 4;  // the preview as a PNG, then out
    if (!testPath.empty()) ed::StartTestScript(testPath, true);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    const int failures = ed::TestFailures();
    Log("editor app: closed");
    return testPath.empty() ? 0 : (failures < 0 ? 3 : failures);
}
