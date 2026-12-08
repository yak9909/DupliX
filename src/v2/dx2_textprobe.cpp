// DupliX 2, an experiment (11/30 night): which calls draw the text of AE's own rows in the Effect Controls ("Macro 2")?
// Only with DUPLIX2_TEXT_PROBE=1 (tests): nothing is installed otherwise. Two calls are watched, each only read and
// passed on unchanged (the arguments, the result), so AE, other effects and DupliX draw as before:
//   - dvaui::utils::DrawString, through AfterFXLib.dll's import of it (AfterFXLib draws the Effect Controls; this
//     is the one import of dvaui's that takes the text itself). Only AfterFXLib's calls pass here.
//   - IDWriteFactory::CreateTextLayout / CreateGdiCompatibleTextLayout (dvaui draws text with DirectWrite), in the
//     factory's vtable: every caller in AE passes here.
// Each distinct text is logged once (DUPLIX_LOG), with where it came from. The hooks are taken out at GLOBAL_SETDOWN
// (only where the slot still holds ours: a later hook of someone else's is left alone).
#include "v2/dx2.h"

#include <dwrite.h>

#include <intrin.h>

#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#pragma comment(lib, "dwrite.lib")

namespace dx2 {
namespace {

const char kDrawStringName[] =
    "?DrawString@utils@dvaui@@YAXPEAVDrawbot@drawbot@2@PEB_WAEBVColorRGBA@42@1AEBV?$RectT@M@geom@dvacore@@MW4TextAlignment@"
    "42@W4TextTruncation@42@_N6_K1@Z";

// dvaui::utils::DrawString's own arguments are passed on as they came: the first four are pointers (rcx, rdx, r8,
// r9), the rest are stack slots copied bit for bit (a float there is a stack slot too in the x64 convention). More
// slots than it has are passed: the extra ones are not read.
using DrawStringFn = void (*)(void*, const wchar_t*, void*, void*, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                              uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t);
using LayoutFn = HRESULT(STDMETHODCALLTYPE*)(IDWriteFactory*, const WCHAR*, UINT32, IDWriteTextFormat*, FLOAT, FLOAT,
                                             IDWriteTextLayout**);
using GdiLayoutFn = HRESULT(STDMETHODCALLTYPE*)(IDWriteFactory*, const WCHAR*, UINT32, IDWriteTextFormat*, FLOAT, FLOAT,
                                                FLOAT, const DWRITE_MATRIX*, BOOL, IDWriteTextLayout**);

struct Slot {
    void** where = nullptr;
    void* original = nullptr;
    void* ours = nullptr;
};
Slot g_drawString, g_layout, g_gdiLayout;
std::atomic<bool> g_on{false};

std::mutex g_seenLock;
std::set<std::wstring>* g_seen = nullptr;  // never freed: a hook may still be running when GLOBAL_SETDOWN comes
constexpr size_t kMaxSeen = 4000;

// copies up to `cap` characters of a string the caller gave (nothing if it cannot be read)
size_t CopyText(const wchar_t* s, size_t len, wchar_t* out, size_t cap)
{
    size_t n = 0;
    __try {
        for (; n < cap && (len == (size_t)-1 ? s[n] != 0 : n < len); n++) out[n] = s[n];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = 0;
    }
    return n;
}

// DUPLIX2_TEXT_PROBE=2 (tests, run_dx2_twirl.ps1): every text laid out is counted by the panel that lays it out (the
// Timeline: Properties Palette.aex on the stack; the Effect Controls: AfterFXLib.dll without it), and TextProbeFlush
// logs the counts and starts again. Which rows a panel draws between two flushes shows what it has twirled open.
bool g_count = false;
std::map<std::pair<std::string, std::wstring>, int>* g_counts = nullptr;

const char* PanelOnStack()
{
    void* frames[40] = {};
    const USHORT got = RtlCaptureStackBackTrace(2, 40, frames, nullptr);
    bool fx = false;
    for (USHORT i = 0; i < got; i++) {
        HMODULE mod = nullptr;
        char path[MAX_PATH];
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                (LPCSTR)frames[i], &mod) ||
            !mod || !GetModuleFileNameA(mod, path, MAX_PATH))
            continue;
        const char* b = strrchr(path, '\\');
        b = b ? b + 1 : path;
        if (!_stricmp(b, "Properties Palette.aex")) return "timeline";
        fx |= !_stricmp(b, "AfterFXLib.dll");
    }
    return fx ? "afterfxlib" : "other";
}

void Count(const wchar_t* s, size_t len)
{
    wchar_t buf[200];
    const size_t n = CopyText(s, len, buf, 200);
    if (!n) return;
    const char* panel = PanelOnStack();
    std::lock_guard<std::mutex> lk(g_seenLock);
    if (g_counts) (*g_counts)[{panel, std::wstring(buf, n)}]++;
}

void Note(const char* from, const wchar_t* s, size_t len)
{
    if (!s || !g_on.load(std::memory_order_relaxed)) return;
    if (g_count) return;  // counted in HookLayout instead
    wchar_t buf[200];
    const size_t n = CopyText(s, len, buf, 200);
    if (!n) return;
    std::wstring w(buf, n);
    {
        std::lock_guard<std::mutex> lk(g_seenLock);
        if (!g_seen || g_seen->size() >= kMaxSeen || !g_seen->insert(w).second) return;
    }
    char u8[800];
    const int m = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), u8, sizeof(u8) - 1, nullptr, nullptr);
    u8[m > 0 ? m : 0] = 0;
    Log("text probe: %s [%s] (thread %lu)", from, u8, GetCurrentThreadId());
}

// The callers (module + offset) of a text that names a parameter: which code of AE's draws it (the Effect Controls'
// rows against the Timeline's)? Logged once per text and stack.
void NoteStack(const wchar_t* s, size_t len)
{
    if (!s || !g_on.load(std::memory_order_relaxed)) return;
    wchar_t buf[64];
    const size_t n = CopyText(s, len, buf, 64);
    const std::wstring w(buf, n);
    static const wchar_t* kWatch[] = {L"Macro 2", L"Macro 3", L"Int Macro 1", L"Random Seed", L"Overview", L"不透明度"};
    bool watched = false;
    for (const wchar_t* k : kWatch) watched |= w == k;
    if (!watched) return;
    void* frames[28] = {};
    const USHORT got = RtlCaptureStackBackTrace(2, 28, frames, nullptr);
    std::string line;
    unsigned long long hash = 1469598103934665603ull;
    for (USHORT i = 0; i < got; i++) {
        HMODULE mod = nullptr;
        char name[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)frames[i], &mod) && mod) {
            char path[MAX_PATH];
            if (GetModuleFileNameA(mod, path, MAX_PATH)) {
                const char* b = strrchr(path, '\\');
                strncpy_s(name, b ? b + 1 : path, _TRUNCATE);
            }
        }
        char one[MAX_PATH + 32];
        snprintf(one, sizeof(one), " %s+%llx", name, (unsigned long long)((char*)frames[i] - (char*)mod));
        line += one;
        for (const char* p = one; *p; p++) hash = (hash ^ (unsigned char)*p) * 1099511628211ull;
    }
    {
        static std::set<unsigned long long> seen;
        std::lock_guard<std::mutex> lk(g_seenLock);
        if (seen.size() >= 400 || !seen.insert(hash ^ std::hash<std::wstring>()(w)).second) return;
    }
    char u8[200];
    const int m = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), u8, sizeof(u8) - 1, nullptr, nullptr);
    u8[m > 0 ? m : 0] = 0;
    Log("text probe stack: [%s]%s", u8, line.c_str());
}

void HookDrawString(void* db, const wchar_t* s, void* c, void* d, uintptr_t a5, uintptr_t a6, uintptr_t a7, uintptr_t a8,
                    uintptr_t a9, uintptr_t a10, uintptr_t a11, uintptr_t a12, uintptr_t a13, uintptr_t a14)
{
    Note("dvaui DrawString", s, (size_t)-1);
    ((DrawStringFn)g_drawString.original)(db, s, c, d, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14);
}

HRESULT STDMETHODCALLTYPE HookLayout(IDWriteFactory* f, const WCHAR* s, UINT32 len, IDWriteTextFormat* fmt, FLOAT w, FLOAT h,
                                     IDWriteTextLayout** out)
{
    Note("DWrite CreateTextLayout", s, len);
    if (g_count) {
        if (s && g_on.load(std::memory_order_relaxed)) Count(s, len);
    } else {
        NoteStack(s, len);
    }
    return ((LayoutFn)g_layout.original)(f, s, len, fmt, w, h, out);
}

HRESULT STDMETHODCALLTYPE HookGdiLayout(IDWriteFactory* f, const WCHAR* s, UINT32 len, IDWriteTextFormat* fmt, FLOAT w,
                                        FLOAT h, FLOAT ppd, const DWRITE_MATRIX* m, BOOL natural, IDWriteTextLayout** out)
{
    Note("DWrite CreateGdiCompatibleTextLayout", s, len);
    return ((GdiLayoutFn)g_gdiLayout.original)(f, s, len, fmt, w, h, ppd, m, natural, out);
}

void** FindImport(HMODULE mod, const char* dll, const char* name)
{
    auto base = (unsigned char*)mod;
    auto nt = (IMAGE_NT_HEADERS64*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; d++) {
        if (_stricmp((const char*)(base + d->Name), dll)) continue;
        auto names = (IMAGE_THUNK_DATA64*)(base + d->OriginalFirstThunk);
        auto iat = (IMAGE_THUNK_DATA64*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, iat++) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            if (!strcmp((const char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, name))
                return (void**)&iat->u1.Function;
        }
    }
    return nullptr;
}

bool Swap(void** where, void* expect, void* value)
{
    DWORD old = 0;
    if (!VirtualProtect(where, sizeof(void*), PAGE_READWRITE, &old)) return false;
    // one pointer-sized aligned write: a thread calling through the slot sees the old or the new one
    const bool ok = InterlockedCompareExchangePointer(where, value, expect) == expect;
    VirtualProtect(where, sizeof(void*), old, &old);
    return ok;
}

bool Install(Slot& s, void** where, void* ours)
{
    if (!where || !*where) return false;
    s.where = where, s.original = *where, s.ours = ours;
    if (Swap(where, s.original, ours)) return true;
    s = {};
    return false;
}

void Remove(Slot& s)
{
    if (s.where && !Swap(s.where, s.ours, s.original))
        Log("text probe: a slot holds someone else's hook now: left as it is");
    // s.original stays: a call already inside our hook still goes on to it
    s.where = nullptr;
}

}  // namespace

void InstallTextProbe()
{
    char v[4] = {};
    if (GetEnvironmentVariableA("DUPLIX2_TEXT_PROBE", v, sizeof(v)) != 1 || (v[0] != '1' && v[0] != '2') || g_on) return;
    g_seen = new std::set<std::wstring>();
    if (v[0] == '2') g_count = true, g_counts = new std::map<std::pair<std::string, std::wstring>, int>();
    g_on = true;
    const HMODULE fx = GetModuleHandleA("AfterFXLib.dll");
    const bool ds = fx && Install(g_drawString, FindImport(fx, "dvaui.dll", kDrawStringName), (void*)&HookDrawString);
    IDWriteFactory* f = nullptr;
    bool lay = false, gdi = false;
    if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&f)) && f) {
        void** vt = *(void***)f;  // the class's vtable: every factory object of the class shares it
        lay = Install(g_layout, &vt[18], (void*)&HookLayout);
        gdi = Install(g_gdiLayout, &vt[19], (void*)&HookGdiLayout);
        f->Release();
    }
    Log("text probe: on (dvaui DrawString %d, CreateTextLayout %d, CreateGdiCompatibleTextLayout %d)", ds, lay, gdi);
}

bool TextProbeOn() { return g_on.load(std::memory_order_relaxed); }

void TextProbeFlush(const char* label)
{
    if (!g_count || !g_on) return;
    std::map<std::pair<std::string, std::wstring>, int> c;
    {
        std::lock_guard<std::mutex> lk(g_seenLock);
        if (g_counts) c.swap(*g_counts);
    }
    Log("text count: == %s (%zu texts)", label, c.size());
    for (const auto& e : c) {
        char u8[800];
        const int m = WideCharToMultiByte(CP_UTF8, 0, e.first.second.c_str(), (int)e.first.second.size(), u8, sizeof(u8) - 1,
                                          nullptr, nullptr);
        u8[m > 0 ? m : 0] = 0;
        Log("text count: %s [%s] x%d", e.first.first.c_str(), u8, e.second);
    }
}

void RemoveTextProbe()
{
    if (!g_on) return;
    g_on = false;
    Remove(g_drawString), Remove(g_layout), Remove(g_gdiLayout);
    Log("text probe: off");
}

}  // namespace dx2
