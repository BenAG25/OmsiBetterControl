// Zeichnet das Menue mit einem echten Direct3D-9-Geraet und speichert Bilder: preview.exe <Ordner>
#include "../src/overlay.h"
#include <cstdio>
#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
static std::map<std::string, float> vars;
struct H : MenuHost {
    bool var(const char* n, float& v) override { auto i = vars.find(n); if (i == vars.end()) return false; v = i->second; return true; }
    void trigger(const char*) override {} void hold(const char*) override {}
} host;
static int save(IDirect3DDevice9* d, const std::wstring& file) {
    IDirect3DSurface9 *rt, *sys; D3DSURFACE_DESC sd; d->GetRenderTarget(0, &rt); rt->GetDesc(&sd);
    d->CreateOffscreenPlainSurface(sd.Width, sd.Height, sd.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr); d->GetRenderTargetData(rt, sys);
    D3DLOCKED_RECT lr; sys->LockRect(&lr, nullptr, D3DLOCK_READONLY);
    CLSID png; CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
    Gdiplus::Status s; { Gdiplus::Bitmap b(sd.Width, sd.Height, lr.Pitch, PixelFormat32bppRGB, (BYTE*)lr.pBits); s = b.Save(file.c_str(), &png); }
    sys->UnlockRect(); sys->Release(); rt->Release(); return s;
}
int wmain(int, wchar_t** a) {
    HWND w = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION); D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = 1; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferWidth = 1600; pp.BackBufferHeight = 900; pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.hDeviceWindow = w;
    IDirect3DDevice9* d = nullptr;
    HRESULT hr = d3d->CreateDevice(0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &pp, &d);
    if (FAILED(hr)) { printf("FEHLER CreateDevice %08lX\n", hr); return 1; }
    for (const Menu* m : {&driverMenu(), &passengerMenu()}) for (auto& it : m->items) for (auto& o : it.options) for (auto& r : o.reqs) vars[r.var] = 0; vars.erase("schaden");
    vars["antrieb_getr_gangvorwahl"] = 1; vars["bremse_feststell"] = 1; vars["elec_busbar_main_sw"] = 1; vars["cp_licht_unterdeck_sw"] = 1; vars["engine_on"] = 1; vars["bremse_halte_sw"] = 1;
    int bad = 0;
    struct { const Menu* m; int move; float extra; const wchar_t* f; } shots[] = {{&driverMenu(), 0, 1, L"fahrer.png"}, {&driverMenu(), 1, 1, L"motor.png"}, {&driverMenu(), 7, 1, L"fahrer_ende.png"}, {&driverMenu(), 1, 0.04f, L"animation.png"}, {&passengerMenu(), 1, 1, L"fahrgast.png"}};
    for (auto& s : shots) {
        MenuState st; MenuView v; menuOpen(host, st, *s.m);
        for (int i = 0; i < 40; i++) menuStep(host, st, 0, 0, 0, 0.01f, v);
        for (int i = 0; i < s.move; i++) menuStep(host, st, 1, 0, 0, 0.001f, v);
        for (float t = 0; t < s.extra; t += 0.01f) menuStep(host, st, 0, 0, 0, 0.01f, v);
        d->BeginScene(); d->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF6C7480, 1, 0);
        d->SetRenderState(D3DRS_LIGHTING, 1); d->SetRenderState(D3DRS_FOGENABLE, 1); d->SetRenderState(D3DRS_ALPHABLENDENABLE, 0); d->SetFVF(D3DFVF_XYZ);
        overlay::render(d, v);
        DWORD l, f, ab, fvf; d->GetRenderState(D3DRS_LIGHTING, &l); d->GetRenderState(D3DRS_FOGENABLE, &f); d->GetRenderState(D3DRS_ALPHABLENDENABLE, &ab); d->GetFVF(&fvf);
        bool same = l == 1 && f == 1 && ab == 0 && fvf == D3DFVF_XYZ; d->EndScene();
        bad += !same || save(d, std::wstring(a[1]) + L"\\" + s.f);
    }
    {
        vars["schaden"] = 1; MenuState st; MenuView v; menuOpen(host, st, driverMenu()); for (int i = 0; i < 40; i++) menuStep(host, st, 0, 0, 0, 0.01f, v);
        menuStep(host, st, 1, 0, 0, 0.001f, v); for (int i = 0; i < 100; i++) menuStep(host, st, 0, 0, 0, 0.01f, v);
        v.hint = L"Unfallschaden: Strom ausgefallen. Taste J repariert ihn"; vars.erase("schaden");
        d->BeginScene(); d->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF6C7480, 1, 0); overlay::render(d, v); d->EndScene(); bad += save(d, std::wstring(a[1]) + L"\\schaden.png");
    }
    {
        MenuView v; v.row = 1; v.hint = L"T\u00FCr \u00F6ffnet, sobald der Bus steht";
        v.rows = {{L"Optimale Xbox-Belegung", L"", true}, {L"Schnellmen\u00FC", L"Y halten: Fahrer, X halten: Fahrg\u00E4ste", true}, {L"Lenkung", L"", true}, {L"Gas und Bremse", L"", true}, {L"Kamera", L"", true},
                  {L"Kamera hoch/runter tauschen", L"", false}, {L"Tasten", L"", true}, {L"OMSI-Controllersteuerung abschalten", L"", true}};
        d->BeginScene(); d->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF6C7480, 1, 0); overlay::render(d, v); d->EndScene();
        bad += save(d, std::wstring(a[1]) + L"\\einstellungen.png");
    }
    // Groessenwechsel (Reset) und neues Geraet ueberstehen
    pp.BackBufferWidth = 1280; pp.BackBufferHeight = 720; hr = d->Reset(&pp);
    MenuState st; MenuView v; menuOpen(host, st, driverMenu()); for (int i = 0; i < 60; i++) menuStep(host, st, 0, 0, 0, 0.01f, v);
    LARGE_INTEGER q, b, e; QueryPerformanceFrequency(&q); overlay::render(d, v); QueryPerformanceCounter(&b);
    for (int i = 0; i < 200; i++) { d->BeginScene(); overlay::render(d, v); d->EndScene(); } QueryPerformanceCounter(&e);
    printf("%s  Anzeige: Spielzustand wiederhergestellt, Aufloesungswechsel %s, %.2f ms pro Bild\n", bad || FAILED(hr) ? "FEHLER" : "ok    ", FAILED(hr) ? "FEHLER" : "ok", (e.QuadPart - b.QuadPart) * 1000.0 / q.QuadPart / 200);
    return bad || FAILED(hr);
}
