// DupliX 2: a macro's row in the Effect Controls shows the name the graph gives it ("Macro 2 · Spacing"; the user,
// 11/30 night). The parameter keeps its name "Macro 2": expressions, saved projects and the Timeline are as before;
// only the text the Effect Controls draws for that row changes.
//
// How (AfterFXLib.dll of AE 2025, read with dumpbin /disasm; dev-log 9):
//   - 0x180AB2A50 draws a row's name in the Effect Controls (slot 129 of the row classes' vtables). At +0xAB2B16 it
//     asks the row for its name through the vtable's +0xE8: 0x180ADFA30, which copies the name of the row's node
//     (row+0x78; its name is the std::wstring at node+0x38, 0x180AE8B60) into the caller's string with 0x18030B930
//     (std::wstring's copy constructor: AE's own allocator).
//   - The node: +0x20 the tag 'nlto', +0x30 its row, +0x38 its name, +0x70 its parent. A macro's parent is the topic
//     "Macros" / "Int Macros", whose parent is the effect's node; the effect's row (effect node+0x30) has its node at
//     +0x78 and AE's effect at +0x100, which is the pointer at +0x30 of the PF_InData::effect_ref AE hands that
//     effect's commands (the same in UPDATE_PARAMS_UI and in the custom UI's events).
// The +0xE8 slot of those vtables is replaced. The replacement changes nothing unless every one of these holds: the
// call comes from that one place (its return address), the row's node and its parents read as above, the row is
// "Macro N" / "Int Macro N" in a topic of that name, its effect is a DupliX 2 instance that registered itself (by its
// AE effect pointer), and the graph gives that macro a name. Then the caller's string is made with AE's own copy
// constructor from "Macro N · <name>"; otherwise AE's own getter runs. Every read of AE's objects is guarded (a
// fault means "not ours"). If any code byte this relies on differs (another AE build), nothing is installed.
// Installed at GLOBAL_SETUP, taken out at GLOBAL_SETDOWN (only slots that still hold ours).
#include "v2/dx2.h"

#include <intrin.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace dx2 {
namespace {

constexpr uintptr_t kDrawNameFn = 0xAB2A50;  // the row's name drawing (vtable slot 129)
constexpr uintptr_t kGetter = 0xADFA30;      // vtable +0xE8: the row's name
constexpr uintptr_t kCallSite = 0xAB2B16;    // mov rcx,rbx is 3 bytes before; returns to +6
constexpr uintptr_t kNodeName = 0xAE8B60;    // lea rax,[rcx+38h]; ret
constexpr uintptr_t kCopy = 0x30B930;        // std::wstring copy constructor (dst, src)
constexpr uint64_t kTag = 0x6f746c6e;        // 'nlto'

struct Code {
    uintptr_t at;
    std::vector<unsigned char> bytes;
};
const Code kCode[] = {
    {kCallSite - 3, {0x48, 0x8B, 0xCB, 0xFF, 0x90, 0xE8, 0x00, 0x00, 0x00}},
    {kGetter, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x49, 0x78, 0x48, 0x8B, 0xDA, 0xE8}},
    {kGetter + 0x12, {0x48, 0x8B, 0xD0, 0x48, 0x8B, 0xCB, 0xE8}},
    {kNodeName, {0x48, 0x8D, 0x41, 0x38, 0xC3}},
    {kCopy, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56, 0x48,
             0x83, 0xEC, 0x20, 0x4C, 0x8B, 0xF2, 0x48, 0x8B, 0xD9}},
};

using GetterFn = void* (*)(void* row, void* out);
using CopyFn = void* (*)(void* dst, const void* src);
GetterFn g_getter = nullptr;
CopyFn g_copy = nullptr;
uintptr_t g_return = 0;
std::vector<void**> g_slots;

// the names of each registered instance, by AE's effect pointer
struct Names {
    std::wstring macro[kMacros], intMacro[kIntMacros];
    A_u_longlong instance = 0;  // who registered it: only its own SEQUENCE_SETDOWN forgets it (not a render copy's)
    bool operator==(const Names& o) const
    {
        for (int k = 0; k < kMacros; k++)
            if (macro[k] != o.macro[k]) return false;
        for (int k = 0; k < kIntMacros; k++)
            if (intMacro[k] != o.intMacro[k]) return false;
        return true;
    }
};
std::mutex g_lock;
std::map<const void*, Names>* g_names = nullptr;  // never freed: a call may be inside the hook at GLOBAL_SETDOWN

// MSVC's std::wstring (AE's allocator has no state): 8 characters inline (7 and the end) or a pointer; size; capacity
struct WStr {
    union {
        wchar_t inl[8];
        const wchar_t* ptr;
    };
    size_t size, cap;
};

// copies a std::wstring of AE's (at most cap - 1 characters, ended); false if it is longer or cannot be read
bool ReadWStr(const void* s, wchar_t* out, size_t cap)
{
    const WStr* w = (const WStr*)s;
    if (w->size >= cap || w->cap < w->size) return false;
    const wchar_t* p = w->cap > 7 ? w->ptr : w->inl;
    for (size_t i = 0; i < w->size; i++) out[i] = p[i];
    out[w->size] = 0;
    return true;
}

struct RowInfo {
    wchar_t name[16], topic[16];
    const void* effect;
};

// Reads what the row is from AE's objects; false if anything is not as read in AE 2025 (or cannot be read)
bool ReadRow(void* row, RowInfo* r)
{
    __try {
        const char* node = *(const char* const*)((const char*)row + 0x78);
        if (!node || *(const uint64_t*)(node + 0x20) != kTag || *(void* const*)(node + 0x30) != row) return false;
        if (!ReadWStr(node + 0x38, r->name, 16)) return false;
        const char* topic = *(const char* const*)(node + 0x70);
        if (!topic || *(const uint64_t*)(topic + 0x20) != kTag || !ReadWStr(topic + 0x38, r->topic, 16)) return false;
        const char* effect = *(const char* const*)(topic + 0x70);
        if (!effect || *(const uint64_t*)(effect + 0x20) != kTag) return false;
        const char* effectRow = *(const char* const*)(effect + 0x30);
        if (!effectRow || *(const char* const*)(effectRow + 0x78) != effect) return false;
        r->effect = *(const void* const*)(effectRow + 0x100);
        return r->effect != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// "Macro N" (topic "Macros") or "Int Macro N" (topic "Int Macros"), N in 1..32: its index (0-based), or -1
int MacroOf(const RowInfo& r, bool* isInt)
{
    const wchar_t* digits = nullptr;
    if (!wcsncmp(r.name, L"Macro ", 6) && !wcscmp(r.topic, L"Macros")) digits = r.name + 6, *isInt = false;
    else if (!wcsncmp(r.name, L"Int Macro ", 10) && !wcscmp(r.topic, L"Int Macros")) digits = r.name + 10, *isInt = true;
    if (!digits || !*digits || (digits[0] == L'0') || wcslen(digits) > 2) return -1;
    int n = 0;
    for (const wchar_t* p = digits; *p; p++) {
        if (*p < L'0' || *p > L'9') return -1;
        n = n * 10 + (*p - L'0');
    }
    return n >= 1 && n <= 32 ? n - 1 : -1;
}

void* HookGetter(void* row, void* out)
{
    if ((uintptr_t)_ReturnAddress() != g_return) return g_getter(row, out);  // any other caller: AE's own
    RowInfo r = {};
    bool isInt = false;
    int k = -1;
    if (ReadRow(row, &r)) k = MacroOf(r, &isInt);
    if (k >= 0) {
        std::wstring text;
        {
            std::lock_guard<std::mutex> lk(g_lock);
            if (g_names) {
                const auto it = g_names->find(r.effect);
                if (it != g_names->end()) {
                    const std::wstring& name = isInt ? it->second.intMacro[k] : it->second.macro[k];
                    if (!name.empty()) text = std::wstring(r.name) + L" \x00B7 " + name;
                }
            }
        }
        if (!text.empty()) {
            if (TextProbeOn()) {  // tests: what each instance's row became (once per effect, row and text)
                static std::map<std::pair<const void*, std::wstring>, std::wstring> logged;
                std::lock_guard<std::mutex> lk(g_lock);
                std::wstring& was = logged[{r.effect, r.name}];
                if (was != text) {
                    was = text;
                    char u8[300];
                    const int m = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), u8, sizeof(u8) - 1, nullptr, nullptr);
                    u8[m > 0 ? m : 0] = 0;
                    Log("row names: effect %p [%s]", r.effect, u8);
                }
            }
            WStr src = {};
            src.size = text.size();
            if (text.size() <= 7) {
                std::memcpy(src.inl, text.c_str(), (text.size() + 1) * sizeof(wchar_t));
                src.cap = 7;
            } else {
                src.ptr = text.c_str();
                src.cap = text.size();
            }
            return g_copy(out, &src);  // AE's copy constructor: the string is AE's, freed by AE
        }
    }
    return g_getter(row, out);
}

bool Swap(void** where, void* expect, void* value)
{
    DWORD old = 0;
    if (!VirtualProtect(where, sizeof(void*), PAGE_READWRITE, &old)) return false;
    const bool ok = InterlockedCompareExchangePointer(where, value, expect) == expect;
    VirtualProtect(where, sizeof(void*), old, &old);
    return ok;
}

std::wstring WideOf(const std::string& u8)
{
    if (u8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), (int)u8.size(), nullptr, 0);
    std::wstring w((size_t)std::max(n, 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), (int)u8.size(), &w[0], n);
    return w;
}

// AE's effect pointer behind an effect_ref (guarded: nullptr if it cannot be read)
const void* EffectOf(PF_ProgPtr ref)
{
    __try {
        return ref ? *(const void* const*)((const char*)ref + 0x30) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

}  // namespace

void InstallRowNames()
{
    if (!g_slots.empty()) return;
    char off[4] = {};
    if (GetEnvironmentVariableA("DUPLIX2_NO_ROW_NAMES", off, sizeof(off)) == 1 && off[0] == '1')
        return Log("row names: off (DUPLIX2_NO_ROW_NAMES=1)");
    const HMODULE fx = GetModuleHandleA("AfterFXLib.dll");
    if (!fx) return Log("row names: no AfterFXLib.dll: not installed");
    const uintptr_t base = (uintptr_t)fx;
    for (const Code& c : kCode)
        if (memcmp((const void*)(base + c.at), c.bytes.data(), c.bytes.size()))
            return Log("row names: AfterFXLib.dll differs at +%llx (another AE build): not installed", (unsigned long long)c.at);
    g_getter = (GetterFn)(base + kGetter);
    g_copy = (CopyFn)(base + kCopy);
    g_return = base + kCallSite + 6;
    {
        std::lock_guard<std::mutex> lk(g_lock);
        if (!g_names) g_names = new std::map<const void*, Names>();
    }
    // the row classes: vtables with the name drawing at slot 129 and the getter at +0xE8
    auto img = (unsigned char*)fx;
    auto nt = (IMAGE_NT_HEADERS64*)(img + ((IMAGE_DOS_HEADER*)img)->e_lfanew);
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    std::vector<void**> found;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        if (memcmp(sec->Name, ".rdata", 6)) continue;
        auto p = (uintptr_t*)(img + sec->VirtualAddress);
        const size_t count = sec->Misc.VirtualSize / sizeof(uintptr_t);
        for (size_t k = 129; k < count; k++)
            if (p[k] == base + kDrawNameFn && p[k - 129 + 0xE8 / 8] == base + kGetter)
                found.push_back((void**)&p[k - 129 + 0xE8 / 8]);
    }
    for (void** s : found)
        if (Swap(s, (void*)g_getter, (void*)&HookGetter)) g_slots.push_back(s);
    Log("row names: installed in %zu of %zu row classes", g_slots.size(), found.size());
}

void RemoveRowNames()
{
    for (void** s : g_slots) Swap(s, (void*)&HookGetter, (void*)g_getter);  // only where it is still ours
    g_slots.clear();
}

bool RegisterRowNames(PF_InData* in_data, const dx5::Graph& g)
{
    if (g_slots.empty() || !in_data) return false;
    const void* effect = EffectOf(in_data->effect_ref);
    if (!effect) return false;
    Names n;
    static_assert(dx5::kNumMacros == kMacros && dx5::kNumIntMacros == kIntMacros, "one name per macro row");
    for (int k = 0; k < kMacros; k++) n.macro[k] = WideOf(g.macros[k].name);
    for (int k = 0; k < kIntMacros; k++) n.intMacro[k] = WideOf(g.intMacros[k].name);
    n.instance = InstanceId(in_data);
    std::lock_guard<std::mutex> lk(g_lock);
    if (!g_names) return false;
    const auto it = g_names->find(effect);
    const bool changed = it == g_names->end() || !(it->second == n);
    (*g_names)[effect] = std::move(n);
    return changed;
}

void ForgetRowNames(PF_InData* in_data)
{
    if (!in_data) return;
    const void* effect = EffectOf(in_data->effect_ref);
    const A_u_longlong instance = InstanceId(in_data);
    std::lock_guard<std::mutex> lk(g_lock);
    if (!g_names || !effect) return;
    const auto it = g_names->find(effect);
    if (it != g_names->end() && it->second.instance == instance) g_names->erase(it);
}

}  // namespace dx2
