// The preview window of DupliX2Editor.exe (preview_win.h). GDI+ draws each copy's shape through a pinhole camera as
// After Effects' default one (zoom 2666.7 px, the comp 1920 x 1080, its centre the origin, y down, z away).
#include "editor_app/preview_win.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
// GDI+'s headers use min and max unqualified
using std::max;
using std::min;
#include <gdiplus.h>

namespace dx2 {
void Log(const char* fmt, ...);  // editor_app.cpp
}

namespace dx2::preview {
namespace {

constexpr double kZoom = 2666.7, kCompW = 1920, kCompH = 1080, kHalf = 50;  // a copy's shape: 100 x 100 px
constexpr int kShotW = 960, kShotH = 540;
const wchar_t* kTitle = L"DupliX 2 Preview";

enum Shape { Circle, Square, Triangle, Star, Image };
struct Look {
    int shape = Circle;
    std::unique_ptr<Gdiplus::Bitmap> image;
    std::wstring file;
    uint32_t average = 0xFFFFFF;  // the image's average colour (many copies: a square of it)
};
// [0] This Layer (white), [1..8] Layer 1..8 (the macros' colours)
const uint32_t kColour[9] = {0xFFFFFF, 0xE0745A, 0xE3B341, 0x8DC255, 0x45BFB0, 0x5B9BE8, 0xA98BE8, 0xE57FB8, 0xB0B0B0};
Look g_look[9];
std::vector<dxg::Element> g_elements;
HWND g_wnd = nullptr;
ULONG_PTR g_gdiplus = 0;
std::wstring g_note;  // shown in the title ("cannot read ...")

void StartGdiplus()
{
    if (g_gdiplus) return;
    Gdiplus::GdiplusStartupInput in;
    Gdiplus::GdiplusStartup(&g_gdiplus, &in, nullptr);
}

int SlotOf(const dxg::Element& e) { return e.source >= 0 && e.source < 8 ? e.source + 1 : 0; }

// the shape's outline in its own px (centre 0, 100 x 100)
std::vector<Gdiplus::PointF> Outline(int shape)
{
    std::vector<Gdiplus::PointF> p;
    const double pi = 3.14159265358979323846;
    if (shape == Square || shape == Image) {
        p = {{-50, -50}, {50, -50}, {50, 50}, {-50, 50}};
    } else if (shape == Triangle) {
        p = {{0, -50}, {50, 50}, {-50, 50}};
    } else if (shape == Star) {
        for (int k = 0; k < 10; k++) {
            const double a = -pi / 2 + k * pi / 5, r = k % 2 ? 20 : 50;
            p.push_back({(float)(r * std::cos(a)), (float)(r * std::sin(a))});
        }
    } else {
        for (int k = 0; k < 32; k++) p.push_back({(float)(kHalf * std::cos(2 * pi * k / 32)), (float)(kHalf * std::sin(2 * pi * k / 32))});
    }
    return p;
}

// a point of the copy's shape (u, v) in the comp, then on a picture w x h (false: at or behind the camera)
bool Project(const dxg::Element& e, double u, double v, double w, double h, Gdiplus::PointF* out)
{
    double p[3];
    for (int r = 0; r < 3; r++) p[r] = e.pos[r] + e.basis[r * 3 + 0] * e.scale[0] * u + e.basis[r * 3 + 1] * e.scale[1] * v;
    const double d = p[2] + kZoom;
    if (d < 1) return false;
    const double k = std::min(w / kCompW, h / kCompH);
    const double ox = (w - kCompW * k) / 2, oy = (h - kCompH * k) / 2;
    out->X = (float)(ox + (kCompW / 2 + p[0] * kZoom / d) * k);
    out->Y = (float)(oy + (kCompH / 2 + p[1] * kZoom / d) * k);
    return true;
}

void Draw(Gdiplus::Graphics& gr, double w, double h)
{
    // many copies: no anti-aliasing (90000 large copies took 5 s with it)
    gr.SetSmoothingMode(g_elements.size() > 5000 ? Gdiplus::SmoothingModeNone : Gdiplus::SmoothingModeAntiAlias);
    gr.SetInterpolationMode(g_elements.size() > 5000 ? Gdiplus::InterpolationModeNearestNeighbor : Gdiplus::InterpolationModeBilinear);
    const bool many = g_elements.size() > 5000;  // fewer points and no edges either
    gr.Clear(Gdiplus::Color(255, 0x20, 0x20, 0x20));
    const double k = std::min(w / kCompW, h / kCompH);
    Gdiplus::Pen frame(Gdiplus::Color(255, 0x60, 0x60, 0x60), 1);
    gr.DrawRectangle(&frame, (float)((w - kCompW * k) / 2), (float)((h - kCompH * k) / 2), (float)(kCompW * k), (float)(kCompH * k));
    // far to near
    std::vector<const dxg::Element*> order;
    for (const dxg::Element& e : g_elements)
        if (e.visible && e.opacity > 0) order.push_back(&e);
    std::stable_sort(order.begin(), order.end(), [](const dxg::Element* a, const dxg::Element* b) { return a->pos[2] > b->pos[2]; });
    std::vector<std::vector<Gdiplus::PointF>> outlines(5);
    for (int s = 0; s < 5; s++) outlines[s] = Outline(s);
    std::vector<Gdiplus::PointF> fewPts;  // a circle of 12 points
    for (int k = 0; k < 12; k++) fewPts.push_back({(float)(kHalf * std::cos(k * 3.14159265358979 / 6)), (float)(kHalf * std::sin(k * 3.14159265358979 / 6))});
    for (const dxg::Element* e : order) {
        const int slot = SlotOf(*e);
        const Look& look = g_look[slot];
        const BYTE alpha = (BYTE)std::clamp(std::lround(e->opacity * 255), 0L, 255L);
        // how big it shows: a copy of a few px is a fewPts square, a fewPts circle has fewer points (90000 copies
        // drawn whole took 5 s)
        Gdiplus::PointF box[4];
        bool ok = true;
        const float corner[4][2] = {{-50, -50}, {50, -50}, {50, 50}, {-50, 50}};
        for (int i = 0; i < 4 && ok; i++) ok = Project(*e, corner[i][0], corner[i][1], w, h, &box[i]);
        if (!ok) continue;
        float x0 = box[0].X, x1 = x0, y0 = box[0].Y, y1 = y0;
        for (const auto& p : box) x0 = std::min(x0, p.X), x1 = std::max(x1, p.X), y0 = std::min(y0, p.Y), y1 = std::max(y1, p.Y);
        const float size = std::max(x1 - x0, y1 - y0);
        if (!(size > 1e-4f)) continue;  // scale 0: nothing to see
        const uint32_t c = look.shape == Image && look.image ? look.average : kColour[slot];  // an image as a dot or a square: its average
        Gdiplus::SolidBrush b(Gdiplus::Color(alpha, (BYTE)(c >> 16), (BYTE)(c >> 8), (BYTE)c));
        if (size < 3) {
            gr.FillRectangle(&b, (x0 + x1) / 2 - 1, (y0 + y1) / 2 - 1, 2.0f, 2.0f);
            continue;
        }
        if (look.shape == Image && look.image && !many) {
            // the (small) image on the copy's projected parallelogram; the opacity's colour matrix only when needed
            // (90000 image copies took 29 s with the full image and a matrix each)
            const Gdiplus::PointF par[3] = {box[0], box[1], box[3]};
            Gdiplus::Bitmap* im = look.image.get();
            if (e->opacity < 1) {
                Gdiplus::ColorMatrix cm = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, (float)e->opacity, 0}, {0, 0, 0, 0, 1}}};
                Gdiplus::ImageAttributes ia;
                ia.SetColorMatrix(&cm);
                gr.DrawImage(im, par, 3, 0, 0, (float)im->GetWidth(), (float)im->GetHeight(), Gdiplus::UnitPixel, &ia);
            } else {
                gr.DrawImage(im, par, 3);
            }
            continue;
        }
        const int shape = look.shape == Image ? Square : look.shape;
        const std::vector<Gdiplus::PointF>& o = shape == Circle && (size < 16 || many) ? fewPts : outlines[shape];
        std::vector<Gdiplus::PointF> pts(o.size());
        for (size_t i = 0; i < o.size() && ok; i++) ok = Project(*e, o[i].X, o[i].Y, w, h, &pts[i]);
        if (!ok) continue;
        gr.FillPolygon(&b, pts.data(), (INT)pts.size());
        // a faint edge: copies of one colour that overlap stay apart (only for checking; AE draws none)
        if (size >= 8 && !many) {
            Gdiplus::Pen edge(Gdiplus::Color((BYTE)(alpha * 0.45), 0, 0, 0), 1);
            gr.DrawPolygon(&edge, pts.data(), (INT)pts.size());
        }
    }
}

void UpdateTitle()
{
    if (!g_wnd) return;
    std::wstring t = std::wstring(kTitle) + L"  (" + std::to_wstring(g_elements.size()) + L" copies; right-click: what each layer shows)";
    if (!g_note.empty()) t += L"  " + g_note;
    SetWindowTextW(g_wnd, t.c_str());
}

// Right-click: This Layer and Layer 1..8, each with the shapes and Image File... (the one shown checked)
void LookMenu(HWND h, POINT screen)
{
    static const wchar_t* shapes[] = {L"Circle", L"Square", L"Triangle", L"Star", L"Image File..."};
    HMENU top = CreatePopupMenu();
    for (int slot = 0; slot < 9; slot++) {
        HMENU sub = CreatePopupMenu();
        for (int s = 0; s < 5; s++)
            AppendMenuW(sub, MF_STRING | (g_look[slot].shape == s ? MF_CHECKED : 0), 1 + slot * 10 + s, shapes[s]);
        const std::wstring name = slot ? L"Layer " + std::to_wstring(slot) : L"This Layer";
        AppendMenuW(top, MF_POPUP, (UINT_PTR)sub, name.c_str());
    }
    const int id = (int)TrackPopupMenu(top, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, h, nullptr);
    DestroyMenu(top);  // and its submenus
    if (id <= 0) return;
    const int slot = (id - 1) / 10, s = (id - 1) % 10;
    static const wchar_t* names[] = {L"circle", L"square", L"triangle", L"star"};
    g_note.clear();
    if (s < 4) {
        PreviewSetLook(slot, names[s]);
    } else {
        wchar_t file[MAX_PATH] = L"";
        OPENFILENAMEW of = {};
        of.lStructSize = sizeof(of);
        of.hwndOwner = h;
        of.lpstrFilter = L"Images (*.png;*.jpg;*.jpeg;*.bmp;*.gif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0All files\0*.*\0";
        of.lpstrFile = file;
        of.nMaxFile = MAX_PATH;
        of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&of)) return;
        if (!PreviewSetLook(slot, std::wstring(L"image:") + file)) {
            const wchar_t* base = wcsrchr(file, L'\\');
            g_note = std::wstring(L"cannot read ") + (base ? base + 1 : file);
        }
    }
    UpdateTitle();
    InvalidateRect(h, nullptr, FALSE);
}

LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CONTEXTMENU: {
        POINT p = {(short)LOWORD(l), (short)HIWORD(l)};
        if (p.x == -1 && p.y == -1) GetCursorPos(&p);  // from the keyboard
        LookMenu(h, p);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        const int cw = r.right - r.left, ch = r.bottom - r.top;
        if (cw > 0 && ch > 0) {
            Gdiplus::Bitmap back(cw, ch, PixelFormat32bppARGB);  // drawn off screen: no flicker
            {
                Gdiplus::Graphics g(&back);
                Draw(g, cw, ch);
            }
            Gdiplus::Graphics screen(dc);
            screen.DrawImage(&back, 0, 0);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: InvalidateRect(h, nullptr, FALSE); return 0;
    // closed: the window goes; the editor's next change opens it again (the editor closes the app)
    case WM_DESTROY: g_wnd = nullptr; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void MakeWindow()
{
    if (g_wnd) return;
    StartGdiplus();
    WNDCLASSW wc = {};
    wc.lpfnWndProc = Proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"DupliX2Preview";
    RegisterClassW(&wc);
    RECT r = {0, 0, kShotW, kShotH};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    g_wnd = CreateWindowExW(0, wc.lpszClassName, kTitle, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                            r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
    if (g_wnd) ShowWindow(g_wnd, SW_SHOWNOACTIVATE);
}

}  // namespace

void PreviewShow(const dxg::EvalResult& r)
{
    g_elements = r.elements;
    MakeWindow();
    UpdateTitle();
    if (g_wnd) InvalidateRect(g_wnd, nullptr, FALSE);
}

bool PreviewShot(const std::wstring& pngPath)
{
    StartGdiplus();
    Gdiplus::Bitmap bmp(kShotW, kShotH, PixelFormat32bppARGB);
    const ULONGLONG t0 = GetTickCount64();
    {
        Gdiplus::Graphics g(&bmp);
        Draw(g, kShotW, kShotH);
    }
    Log("preview: %zu copies drawn in %llu ms", g_elements.size(), GetTickCount64() - t0);
    // the PNG encoder
    UINT n = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&n, &size);
    std::vector<BYTE> buf(size);
    auto* codecs = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    Gdiplus::GetImageEncoders(n, size, codecs);
    for (UINT i = 0; i < n; i++)
        if (std::wstring(codecs[i].MimeType) == L"image/png") return bmp.Save(pngPath.c_str(), &codecs[i].Clsid) == Gdiplus::Ok;
    return false;
}

bool PreviewSetLook(int slot, const std::wstring& look)
{
    if (slot < 0 || slot > 8) return false;
    StartGdiplus();
    static const wchar_t* names[] = {L"circle", L"square", L"triangle", L"star"};
    for (int s = 0; s < 4; s++)
        if (look == names[s]) {
            g_look[slot].shape = s, g_look[slot].image.reset(), g_look[slot].file.clear();
            return true;
        }
    if (look.rfind(L"image:", 0) != 0) return false;
    // an image: read whole into memory (the file is not held open), the look unchanged when it does not read
    const std::wstring file = look.substr(6);
    Gdiplus::Bitmap disk(file.c_str());
    if (disk.GetLastStatus() != Gdiplus::Ok || !disk.GetWidth() || !disk.GetHeight()) return false;
    // at most 128 px a side: a copy shows it small, and a large image drawn for each copy is slow
    const double k = std::min(1.0, 128.0 / std::max(disk.GetWidth(), disk.GetHeight()));
    const INT iw = std::max(1, (INT)std::lround(disk.GetWidth() * k)), ih = std::max(1, (INT)std::lround(disk.GetHeight() * k));
    auto img = std::make_unique<Gdiplus::Bitmap>(iw, ih, PixelFormat32bppPARGB);
    if (img->GetLastStatus() != Gdiplus::Ok) return false;
    {
        Gdiplus::Graphics g(img.get());
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.DrawImage(&disk, 0, 0, iw, ih);
    }
    // its average colour, weighted by alpha
    double sum[3] = {0, 0, 0}, a = 0;
    for (INT y = 0; y < ih; y++)
        for (INT x = 0; x < iw; x++) {
            Gdiplus::Color px;
            img->GetPixel(x, y, &px);
            const double al = px.GetA() / 255.0;
            sum[0] += px.GetR() * al, sum[1] += px.GetG() * al, sum[2] += px.GetB() * al, a += al;
        }
    uint32_t avg = 0xFFFFFF;
    if (a > 0) avg = (uint32_t)std::lround(sum[0] / a) << 16 | (uint32_t)std::lround(sum[1] / a) << 8 | (uint32_t)std::lround(sum[2] / a);
    g_look[slot].shape = Image, g_look[slot].image = std::move(img), g_look[slot].file = file, g_look[slot].average = avg;
    return true;
}

}  // namespace dx2::preview
