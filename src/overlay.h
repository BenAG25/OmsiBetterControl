// Zeichnet das Schnellmenue mit Direct3D 9 ueber das Spielbild. Symbole entstehen zur Laufzeit als Vektorgrafik.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <d3d9.h>
#include <algorithm>
#include <map>
#include <string>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include "menu.h"

namespace overlay {
using namespace Gdiplus;

struct Tex { IDirect3DTexture9* t = nullptr; float w = 0, h = 0, u = 0, v = 0; };
static IDirect3DDevice9* s_dev = nullptr;
static int s_size = 0;                              // Kantenlaenge der ausgewaehlten Kachel
static std::map<int, Tex> s_icons;
static std::map<std::pair<std::wstring, int>, Tex> s_texts;
static Tex s_tile;
static ULONG_PTR s_gdip = 0;

// ---------------------------------------------------------------- Symbole (Koordinaten 0..100)
struct Pic {
    Graphics& g;
    SolidBrush white{Color(255, 255, 255, 255)};
    explicit Pic(Graphics& g_) : g(g_) {}
    void line(float w, std::initializer_list<PointF> p, bool close = false) {
        Pen pen(Color(255, 255, 255, 255), w);
        pen.SetLineJoin(LineJoinRound); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
        if (close) g.DrawPolygon(&pen, p.begin(), (INT)p.size()); else g.DrawLines(&pen, p.begin(), (INT)p.size());
    }
    void poly(std::initializer_list<PointF> p) { g.FillPolygon(&white, p.begin(), (INT)p.size()); }
    void arc(float w, float cx, float cy, float rx, float ry, float a, float sweep) {
        Pen pen(Color(255, 255, 255, 255), w); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
        g.DrawArc(&pen, cx - rx, cy - ry, 2 * rx, 2 * ry, a, sweep);
    }
    void disc(float cx, float cy, float r) { g.FillEllipse(&white, cx - r, cy - r, 2 * r, 2 * r); }
    void rect(float w, float x, float y, float cx, float cy) { line(w, {{x, y}, {x + cx, y}, {x + cx, y + cy}, {x, y + cy}}, true); }
    void cutBegin() { g.SetCompositingMode(CompositingModeSourceCopy); }
    void cutEnd() { g.SetCompositingMode(CompositingModeSourceOver); }
    void cutLine(float w, float x0, float y0, float x1, float y1) { cutBegin(); Pen p(Color(0, 255, 255, 255), w); g.DrawLine(&p, x0, y0, x1, y1); cutEnd(); }
    void cutDisc(float cx, float cy, float r) { cutBegin(); SolidBrush b(Color(0, 255, 255, 255)); g.FillEllipse(&b, cx - r, cy - r, 2 * r, 2 * r); cutEnd(); }
    void text(const wchar_t* s, float cx, float cy, float h) {     // als Umriss, dadurch exakt mittig
        FontFamily fam(L"Arial"); GraphicsPath p; RectF b;
        p.AddString(s, -1, &fam, FontStyleBold, h, PointF(0, 0), StringFormat::GenericTypographic());
        p.GetBounds(&b);
        Matrix m; m.Translate(cx - b.X - b.Width / 2, cy - b.Y - b.Height / 2); p.Transform(&m);
        g.FillPath(&white, &p);
    }
    void slash() { cutLine(13, 20, 84, 80, 16); line(6, {{20, 84}, {80, 16}}); }
};

static void gear(Pic& p, const wchar_t* letter) {
    SolidBrush& b = p.white;
    p.g.FillRectangle(&b, 19.f, 8.f, 16.f, 84.f);
    p.cutDisc(27, 50, 24); p.arc(5, 27, 50, 19, 19, 0, 360); p.text(L"A", 27, 49, 27);
    p.text(letter, 74, 50, 50);
}
static void brake(Pic& p, const wchar_t* letter) {
    p.arc(5.5f, 50, 50, 25, 25, 0, 360); p.text(letter, 50, 50, 34);
    p.arc(5.5f, 50, 50, 38, 38, 130, 100); p.arc(5.5f, 50, 50, 38, 38, -50, 100);
}
static void windshield(Pic& p, float y) {
    p.arc(5, 50, 78 + y, 62, 54, 228, 84); p.arc(5, 50, 84 + y, 27, 24, 222, 96);
    p.line(5, {{8.5f, 38 + y}, {30, 68 + y}}); p.line(5, {{91.5f, 38 + y}, {70, 68 + y}});
    p.line(5, {{52, 78 + y}, {35, 34 + y}}); p.disc(52, 78 + y, 5);
}
static void lampHead(Pic& p) { p.arc(5.5f, 58, 50, 32, 26, -90, 180); p.arc(5.5f, 58, 50, 13, 26, 90, 180); }
static void arrow(Pic& p, bool left, bool filled) {
    float s = left ? -1.f : 1.f, c = 50;
    auto P = [&](float x, float y) { return PointF(c + s * x, y); };
    if (filled) p.poly({P(44, 50), P(22, 28), P(22, 40), P(6, 40), P(6, 60), P(22, 60), P(22, 72)});
    else p.line(4.5f, {P(44, 50), P(22, 28), P(22, 40), P(6, 40), P(6, 60), P(22, 60), P(22, 72)}, true);
}
static void door(Pic& p, const wchar_t* n, bool open) {
    p.text(n, 50, 17, 25);
    float d = open ? 1.f : -1.f;
    for (float s : {-1.f, 1.f}) {
        float x0 = open ? 18.f : 40.f, x1 = open ? 40.f : 18.f;
        p.line(5, {{50 + s * x0, 17}, {50 + s * x1, 17}});
        p.line(5, {{50 + s * (x1 - d * 8), 9}, {50 + s * x1, 17}, {50 + s * (x1 - d * 8), 25}});
        float a = open ? 24.f : 2.f;
        float x = s < 0 ? 50 - a - 19 : 50 + a;
        p.rect(5, x, 37, 19, 54);
        p.line(4, {{x + 6, 80}, {x + 13, 46}});
    }
    if (open) p.line(4, {{24, 37}, {76, 37}});
}
static void lamp(Pic& p, int rays) {
    p.line(6, {{10, 34}, {10, 14}, {90, 14}, {90, 34}});
    p.g.FillPie(&p.white, 33.f, -3.f, 34.f, 34.f, 0.f, 180.f);
    for (int i = 0; i < rays; i++) {
        float a = 3.14159f * (0.16f + 0.68f * i / (rays - 1)), c = std::cos(a), s = std::sin(a);
        p.line(5, {{50 + 28 * c, 14 + 28 * s}, {50 + 52 * c, 14 + 52 * s}});
    }
}
static void traction(Pic& p, const wchar_t* text, float size) {
    p.line(6, {{29, 10}, {29, 20}}); p.line(6, {{71, 10}, {71, 20}});
    p.arc(6, 50, 48, 36, 35, 126, 108); p.arc(6, 50, 48, 36, 35, -54, 108);
    p.line(6, {{29, 78}, {29, 84}, {71, 84}, {71, 78}});
    for (float x : {34.f, 44.7f, 55.3f, 66.f}) p.line(5, {{x, 85}, {x, 91}});
    p.text(text, 50, 49, size);
}
static void engine(Pic& p) {
    p.poly({{24, 34}, {36, 34}, {42, 27}, {66, 27}, {70, 34}, {76, 40}, {83, 40}, {83, 34}, {92, 34}, {92, 74}, {83, 74}, {83, 67}, {77, 67}, {70, 78}, {38, 78}, {28, 68}, {24, 68}});
    p.line(6, {{42, 17}, {66, 17}}); p.line(6, {{54, 17}, {54, 30}});
    p.line(6, {{11, 38}, {11, 68}}); p.line(6, {{11, 53}, {26, 53}});
}

static void drawIcon(Pic& p, Icon i) {
    switch (i) {
    case I_GEAR_D: gear(p, L"D"); break;
    case I_GEAR_N: gear(p, L"N"); break;
    case I_GEAR_R: gear(p, L"R"); break;
    case I_PARK: brake(p, L"P"); break;
    case I_HALT: brake(p, L"H"); break;
    case I_WIPER: windshield(p, -6); break;
    case I_WIPER_INT: windshield(p, 4); p.text(L"INT", 50, 14, 20); break;
    case I_WIPER_OFF: windshield(p, 8); p.line(6, {{43, 8}, {57, 22}}); p.line(6, {{57, 8}, {43, 22}}); break;
    case I_ENGINE: engine(p); p.cutBegin(); { SolidBrush b(Color(0, 255, 255, 255)); PointF q[] = {{60, 36}, {45, 56}, {54, 56}, {49, 71}, {65, 50}, {56, 50}}; p.g.FillPolygon(&b, q, 6); } p.cutEnd(); break;
    case I_ENGINE_OFF: engine(p); p.slash(); break;
    case I_KEY: p.arc(9, 30, 50, 17, 17, 0, 360); p.line(9, {{47, 50}, {90, 50}}); p.line(8, {{72, 50}, {72, 66}}); p.line(8, {{86, 50}, {86, 70}}); break;
    case I_BLINK_L: arrow(p, true, true); arrow(p, false, false); break;
    case I_BLINK: arrow(p, true, false); arrow(p, false, false); break;
    case I_BLINK_R: arrow(p, true, false); arrow(p, false, true); break;
    case I_LOWBEAM: lampHead(p); for (float y : {28.f, 42.f, 56.f, 70.f}) p.line(5, {{36, y}, {10, y + 9}}); break;
    case I_HIGHBEAM: lampHead(p); for (float y : {30.f, 43.f, 57.f, 70.f}) p.line(5, {{36, y}, {9, y}}); break;
    case I_FOG: lampHead(p); for (float y : {32.f, 50.f, 68.f}) p.line(5, {{36, y}, {9, y}}); p.cutLine(13, 22, 18, 22, 82);
        p.line(5, {{22, 20}, {18, 30}, {26, 42}, {18, 54}, {26, 66}, {22, 78}}); break;
    case I_LIGHT_OFF: lampHead(p); for (float y : {28.f, 42.f, 56.f, 70.f}) p.line(5, {{36, y}, {10, y + 9}}); p.slash(); break;
    case I_PARKLIGHT: for (float s : {-1.f, 1.f}) { p.arc(5.5f, 50 + s * 22, 50, 14, 17, s > 0 ? -90.f : 90.f, 180); p.line(5.5f, {{50 + s * 22, 33}, {50 + s * 10, 33}, {50 + s * 10, 67}, {50 + s * 22, 67}});
            for (float a : {-0.55f, 0.f, 0.55f}) p.line(5, {{50 + s * (22 + 21 * std::cos(a)), 50 + 24 * std::sin(a)}, {50 + s * (22 + 27 * std::cos(a)), 50 + 34 * std::sin(a)}}); } break;
    case I_HAZARD: p.line(6, {{50, 14}, {90, 83}, {10, 83}}, true); p.line(5, {{50, 38}, {69, 71}, {31, 71}}, true); break;
    case I_SPOT: p.line(5.5f, {{52, 34}, {66, 13}, {88, 30}, {72, 50}}); p.arc(5.5f, 61, 43, 14, 11, 36, 180);
        for (int k = 0; k < 4; k++) p.line(5, {{50.f - 2 + k * 5, 60.f + k * 2}, {14.f + k * 17, 90.f}}); break;
    case I_BATTERY: p.rect(6, 12, 32, 76, 48); p.line(8, {{25, 22}, {35, 22}}); p.line(8, {{65, 22}, {75, 22}});
        p.line(6, {{23, 56}, {39, 56}}); p.line(6, {{61, 56}, {77, 56}}); p.line(6, {{69, 48}, {69, 64}}); break;
    case I_TC: traction(p, L"TC", 34); break;
    case I_TC_OFF: traction(p, L"OFF", 25); break;
    case I_KNEEL: p.line(5.5f, {{38, 22}, {88, 16}, {92, 70}, {38, 78}}, true); p.line(5, {{45, 31}, {82, 27}, {84, 48}, {45, 53}}, true); p.disc(50, 66, 5); p.disc(80, 62, 5);
        p.line(7, {{46, 82}, {46, 88}}); p.line(7, {{84, 77}, {84, 84}}); p.line(5.5f, {{18, 18}, {18, 80}}); p.line(5.5f, {{9, 70}, {18, 81}, {27, 70}}); break;
    case I_LAMP1: lamp(p, 5); p.line(5, {{16, 88}, {84, 88}}); break;
    case I_LAMP2: lamp(p, 5); p.line(5, {{16, 78}, {84, 78}}); p.line(5, {{16, 92}, {84, 92}}); break;
    case I_DOOR1_OPEN: door(p, L"1", true); break;
    case I_DOOR1_SHUT: door(p, L"1", false); break;
    case I_DOOR2_OPEN: door(p, L"2", true); break;
    case I_DOOR2_SHUT: door(p, L"2", false); break;
    case I_REPAIR: p.arc(12, 30, 30, 17, 17, 80, 290); p.line(15, {{43, 43}, {84, 84}}); break;
    case I_STROLLER: p.arc(5.5f, 50, 46, 32, 30, 0, 180); p.line(5.5f, {{18, 46}, {82, 46}, {90, 24}, {98, 24}}); p.g.FillPie(&p.white, 18.f, 14.f, 64.f, 64.f, 180.f, 90.f);
        p.arc(5, 34, 85, 7, 7, 0, 360); p.arc(5, 66, 85, 7, 7, 0, 360); break;
    default: break;
    }
}

// ---------------------------------------------------------------- Texturen (weiss + Deckkraft, Farbe kommt beim Zeichnen)
template <class F> static Tex makeTex(int w, int h, F draw) {
    int tw = 1, th = 1;
    while (tw < w) tw *= 2;
    while (th < h) th *= 2;
    Bitmap bmp(tw, th, PixelFormat32bppARGB);
    {
        Graphics g(&bmp);
        g.Clear(Color(0, 255, 255, 255));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        draw(g);
    }
    Tex r;
    r.w = (float)w; r.h = (float)h; r.u = (float)w / tw; r.v = (float)h / th;
    BitmapData bd; Rect all(0, 0, tw, th); D3DLOCKED_RECT lr;
    if (FAILED(s_dev->CreateTexture(tw, th, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &r.t, nullptr))) { r.t = nullptr; return r; }
    if (bmp.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &bd) == Ok) {
        if (SUCCEEDED(r.t->LockRect(0, &lr, nullptr, 0))) {
            for (int y = 0; y < th; y++) {
                const DWORD* s = (const DWORD*)((BYTE*)bd.Scan0 + y * bd.Stride);
                DWORD* d = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch);
                for (int x = 0; x < tw; x++) d[x] = s[x] | 0x00FFFFFF;
            }
            r.t->UnlockRect(0);
        }
        bmp.UnlockBits(&bd);
    }
    return r;
}
static const Tex& iconTex(Icon i) {
    auto it = s_icons.find(i);
    if (it != s_icons.end()) return it->second;
    return s_icons[i] = makeTex(s_size, s_size, [&](Graphics& g) {
        g.ScaleTransform(s_size / 100.f * 0.88f, s_size / 100.f * 0.88f); g.TranslateTransform(6.8f, 6.8f);
        Pic p(g); drawIcon(p, i);
    });
}
static const Tex& textTex(const std::wstring& s, float px) {
    auto key = std::make_pair(s, (int)(px * 8));
    auto it = s_texts.find(key);
    if (it != s_texts.end()) return it->second;
    FontFamily fam(L"Segoe UI"); Font font(&fam, px, FontStyleBold, UnitPixel);
    RectF b; { Bitmap tmp(1, 1); Graphics g(&tmp); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.MeasureString(s.c_str(), -1, &font, PointF(0, 0), StringFormat::GenericTypographic(), &b); }
    return s_texts[key] = makeTex((int)b.Width + 4, (int)b.Height + 2, [&](Graphics& g) {
        SolidBrush w(Color(255, 255, 255, 255)); g.DrawString(s.c_str(), -1, &font, PointF(1, 0), StringFormat::GenericTypographic(), &w);
    });
}
static void release() {
    for (auto& i : s_icons) if (i.second.t) i.second.t->Release();
    for (auto& i : s_texts) if (i.second.t) i.second.t->Release();
    if (s_tile.t) s_tile.t->Release();
    s_icons.clear(); s_texts.clear(); s_tile = Tex();
}

// ---------------------------------------------------------------- Zeichnen
struct Vtx { float x, y, z, rhw; DWORD c; float u, v; };
static DWORD argb(float a, int rgb) { return ((DWORD)(std::min(1.f, std::max(0.f, a)) * 255 + 0.5f) << 24) | rgb; }

static void quad(const Tex* t, float x, float y, float w, float h, DWORD l, DWORD r) {
    float u = t ? t->u : 0, v = t ? t->v : 0;
    x -= 0.5f; y -= 0.5f;                           // Direct3D 9: Pixelmitte
    Vtx q[4] = {{x, y, 0, 1, l, 0, 0}, {x + w, y, 0, 1, r, u, 0}, {x, y + h, 0, 1, l, 0, v}, {x + w, y + h, 0, 1, r, u, v}};
    s_dev->SetTexture(0, t ? t->t : nullptr);
    s_dev->SetTextureStageState(0, D3DTSS_ALPHAOP, t ? D3DTOP_MODULATE : D3DTOP_SELECTARG2);
    s_dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
}
static void slant(float x0, float y0, float x1, float y1, float w, DWORD c) {
    float dx = x1 - x0, dy = y1 - y0, l = std::sqrt(dx * dx + dy * dy), nx = -dy / l * w / 2, ny = dx / l * w / 2;
    Vtx q[4] = {{x0 + nx, y0 + ny, 0, 1, c}, {x0 - nx, y0 - ny, 0, 1, c}, {x1 + nx, y1 + ny, 0, 1, c}, {x1 - nx, y1 - ny, 0, 1, c}};
    s_dev->SetTexture(0, nullptr);
    s_dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    s_dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
}
static void label(const wchar_t* text, float anchorX, float tileTop, float unit, bool left, float alpha) {
    const Tex& t = textTex(text, unit * 0.185f);
    float s = left ? -1.f : 1.f, pad = unit * 0.07f, lw = std::max(2.f, unit * 0.045f), diag = unit * 0.13f;
    float ly = tileTop - unit * 0.17f, x0 = anchorX, w = t.w + 2 * pad;
    float x = left ? x0 - w : x0;
    DWORD dark = argb(0.55f * alpha, 0x11161C), clear = argb(0, 0x11161C), white = argb(0.9f * alpha, 0xE8E8E8), whiteClear = argb(0, 0xE8E8E8);
    quad(nullptr, x, ly - t.h, w, t.h, left ? clear : dark, left ? dark : clear);
    quad(nullptr, left ? x - pad : x, ly, w + pad, lw, left ? whiteClear : white, left ? white : whiteClear);
    slant(x0, ly + lw / 2, x0 - s * diag, ly + lw / 2 + diag, lw, white);
    float tx = std::floor(x + pad);
    quad(&t, tx + 1, std::floor(ly - t.h) + 1, t.w, t.h, argb(0.7f * alpha, 0), argb(0.7f * alpha, 0));
    quad(&t, tx, std::floor(ly - t.h), t.w, t.h, argb(alpha, 0xFFFFFF), argb(alpha, 0xFFFFFF));
}

static void write(const std::wstring& s, float px, float x, float midY, float alpha, bool right = false) {
    const Tex& t = textTex(s, px);
    x = std::floor(right ? x - t.w : x);
    float y = std::floor(midY - t.h / 2);
    quad(&t, x + 1, y + 1, t.w, t.h, argb(0.6f * alpha, 0), argb(0.6f * alpha, 0));
    quad(&t, x, y, t.w, t.h, argb(alpha, 0xFFFFFF), argb(alpha, 0xFFFFFF));
}
static void settingsPanel(const MenuView& view, const D3DVIEWPORT9& vp, float unit) {
    float row = std::floor(unit * 0.5f), w = std::floor(unit * 7.2f), pad = std::floor(unit * 0.25f), n = (float)view.rows.size();
    float h = row * (n + 3) + pad, x = std::floor(vp.X + (vp.Width - w) / 2), y = std::floor(vp.Y + (vp.Height - h) / 2);
    DWORD bg = argb(0.86f, 0x11161C), sel = argb(0.16f, 0xFFFFFF), line = argb(0.5f, 0xFFFFFF);
    quad(nullptr, x, y, w, h, bg, bg);
    write(L"OmsiBetterControl \u2013 Einstellungen", unit * 0.25f, x + pad, y + row * 0.65f, 1);
    quad(nullptr, x + pad, y + row * 1.15f, w - 2 * pad, 2, line, line);
    float top = y + row * 1.3f;
    for (size_t i = 0; i < view.rows.size(); i++) {
        float ry = top + row * i, mid = ry + row / 2;
        const SettingRow& r = view.rows[i];
        if ((int)i == view.row) quad(nullptr, x, ry, w, row, sel, sel);
        write(r.name, unit * 0.2f, x + pad, mid, 1);
        float bw = std::floor(unit * 0.62f), bh = std::floor(row * 0.62f), bx = x + w - pad - bw, by = std::floor(mid - bh / 2);
        DWORD c = r.on ? argb(0.95f, 0x2E9E5B) : argb(0.9f, 0x5A626C);
        quad(nullptr, bx, by, bw, bh, c, c);
        const Tex& t = textTex(r.on ? L"An" : L"Aus", unit * 0.2f);
        write(r.on ? L"An" : L"Aus", unit * 0.2f, bx + (bw - t.w) / 2, mid, 1);
    }
    float foot = top + row * n;
    write(view.rows[view.row].info, unit * 0.16f, x + pad, foot + row * 0.5f, 0.85f);
    write(L"Steuerkreuz: w\u00E4hlen   A: umschalten   B: schlie\u00DFen", unit * 0.16f, x + pad, foot + row * 1.2f, 0.6f);
}

static void render(IDirect3DDevice9* dev, const MenuView& view) {
    bool quick = view.alpha > 0 && !view.tiles.empty();
    if (!quick && view.rows.empty() && !*view.hint) return;
    D3DVIEWPORT9 vp;
    if (FAILED(dev->GetViewport(&vp)) || vp.Height < 200) return;
    float unit = std::floor(vp.Height * 0.0816f), big = std::floor(unit * 1.31f);
    if (!s_gdip) { GdiplusStartupInput in; if (GdiplusStartup(&s_gdip, &in, nullptr) != Ok) { s_gdip = 0; return; } }
    if (dev != s_dev) { s_icons.clear(); s_texts.clear(); s_tile = Tex(); s_dev = dev; s_size = 0; }   // altes Geraet ist weg
    if ((int)big != s_size) { release(); s_size = (int)big; }

    IDirect3DStateBlock9* saved = nullptr;
    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &saved))) return;
    dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr);
    dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    const DWORD rs[][2] = {{D3DRS_ZENABLE, 0}, {D3DRS_ZWRITEENABLE, 0}, {D3DRS_STENCILENABLE, 0}, {D3DRS_ALPHATESTENABLE, 0}, {D3DRS_ALPHABLENDENABLE, 1},
        {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA}, {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA}, {D3DRS_BLENDOP, D3DBLENDOP_ADD}, {D3DRS_SEPARATEALPHABLENDENABLE, 0},
        {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_SHADEMODE, D3DSHADE_GOURAUD}, {D3DRS_LIGHTING, 0}, {D3DRS_FOGENABLE, 0},
        {D3DRS_SCISSORTESTENABLE, 0}, {D3DRS_CLIPPLANEENABLE, 0}, {D3DRS_COLORWRITEENABLE, 7}, {D3DRS_SRGBWRITEENABLE, 0}, {D3DRS_SPECULARENABLE, 0}, {D3DRS_WRAP0, 0}};
    for (auto& r : rs) dev->SetRenderState((D3DRENDERSTATETYPE)r[0], r[1]);
    const DWORD ts[][2] = {{D3DTSS_COLOROP, D3DTOP_SELECTARG2}, {D3DTSS_COLORARG1, D3DTA_TEXTURE}, {D3DTSS_COLORARG2, D3DTA_DIFFUSE},
        {D3DTSS_ALPHAARG1, D3DTA_TEXTURE}, {D3DTSS_ALPHAARG2, D3DTA_DIFFUSE}, {D3DTSS_TEXCOORDINDEX, 0}, {D3DTSS_TEXTURETRANSFORMFLAGS, 0}, {D3DTSS_RESULTARG, D3DTA_CURRENT}};
    for (auto& t : ts) dev->SetTextureStageState(0, (D3DTEXTURESTAGESTATETYPE)t[0], t[1]);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE); dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    const DWORD ss[][2] = {{D3DSAMP_MINFILTER, D3DTEXF_LINEAR}, {D3DSAMP_MAGFILTER, D3DTEXF_LINEAR}, {D3DSAMP_MIPFILTER, D3DTEXF_NONE},
        {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP}, {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP}, {D3DSAMP_SRGBTEXTURE, 0}};
    for (auto& s : ss) dev->SetSamplerState(0, (D3DSAMPLERSTATETYPE)s[0], s[1]);

    if (!s_tile.t) s_tile = makeTex(s_size, s_size, [&](Graphics& g) {
        float r = s_size * 0.08f, e = (float)s_size; GraphicsPath p;
        p.AddArc(0.f, 0.f, r, r, 180.f, 90.f); p.AddArc(e - r, 0.f, r, r, 270.f, 90.f); p.AddArc(e - r, e - r, r, r, 0.f, 90.f); p.AddArc(0.f, e - r, r, r, 90.f, 90.f); p.CloseFigure();
        SolidBrush b(Color(255, 255, 255, 255)); g.FillPath(&b, &p);
    });

    if (*view.hint) {
        const Tex& t = textTex(view.hint, unit * 0.24f);
        float w = t.w + unit * 0.6f, h = std::floor(unit * 0.55f), x = std::floor(vp.X + (vp.Width - w) / 2), y = std::floor(vp.Y + vp.Height * 0.12f);
        quad(nullptr, x, y, w, h, argb(0.8f, 0x11161C), argb(0.8f, 0x11161C));
        write(view.hint, unit * 0.24f, x + unit * 0.3f, y + h / 2, 1);
    }
    if (!view.rows.empty()) settingsPanel(view, vp, unit);
    if (quick) {
    float cx = vp.X + vp.Width / 2.f, cy = vp.Y + vp.Height * 0.484f, pitch = unit * 1.06f, extra = (big - unit) / 2;
    auto place = [&](float d) { return d * pitch + std::min(1.f, std::max(-1.f, d)) * extra; };
    for (const MenuTile& t : view.tiles) {
        float size = std::floor(unit + (big - unit) * t.grow + 0.5f), a = t.alpha * view.alpha;
        float x = std::floor(cx + place(t.dx) - size / 2), y = std::floor(cy + place(t.dy) - size / 2);
        DWORD bg = argb(a * (0.52f + 0.13f * t.grow), 0x11161C), fg = argb(a * (t.dim ? 0.42f + 0.2f * t.grow : 1.f), 0xFFFFFF);
        quad(&s_tile, x, y, size, size, bg, bg);
        quad(&iconTex(t.icon), x, y, size, size, fg, fg);
    }
    label(view.name, cx - big / 2 - unit * 0.13f, cy - big / 2, unit, true, view.alpha);
    label(view.value, cx + big / 2 + unit * 0.13f, cy - big / 2, unit, false, view.alpha);
    }

    saved->Apply();
    saved->Release();
}
}
