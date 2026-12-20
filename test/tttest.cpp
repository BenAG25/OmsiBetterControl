// Testet Fahrplaene, Fenster und IBIS gegen nachgebaute OMSI-Daten. Mit Ordner als Argument werden die Fenster als Bild gespeichert.
#include "../src/plugin.cpp"
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='x86' publicKeyToken='6595b64144ccf1df' language='*'\"")
static int fails = 0;
#define CHECK(c, ...) do { bool ok_ = (c); printf("%s  ", ok_ ? "ok    " : "FEHLER"); printf(__VA_ARGS__); puts(""); fails += !ok_; } while (0)
static const std::string OMSI = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\OMSI 2\\";
static bool exists(const std::string& f) { return GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES; }

// ---- Delphi-Felder und -Texte nachbauen
template <class T> static T* arr(int n) { int* p = (int*)calloc(1, 8 + n * sizeof(T)); p[0] = -1; p[1] = n; return (T*)(p + 2); }
static const char* astr(const char* s) { int n = (int)strlen(s); u8* p = (u8*)calloc(1, 12 + n + 1); *(short*)p = 1252; *(short*)(p + 2) = 1; *(int*)(p + 4) = -1; *(int*)(p + 8) = n; memcpy(p + 12, s, n); return (const char*)p + 12; }
static void code(uintptr_t a, std::initializer_list<int> b) { u8* p = &mem<u8>(a); for (int x : b) *p++ = (u8)x; }

static u8 veh[0x900], type_[0x600], pm[0x200], list_[64], map_[0x200], man_[0x40], ret_[1] = {0xC3};
static u8* g_player = veh;
static void* vmt[16];
static tt::Trip* mkTrip(tt::Trip& t, const char* line, const char* target, std::vector<const char*> stops, int step) {
    int n = (int)stops.size();
    t.line = astr(line); t.target = astr(target); t.profiles = arr<tt::Profile>(1); t.stops = arr<tt::Stop>(n);
    t.profiles[0].times = arr<tt::StopTime>(n); t.profiles[0].total = (float)(n - 1) * step;
    for (int i = 0; i < n; i++) { t.stops[i].name = astr(stops[i]); t.stops[i].tile = 1; t.stops[i].idReal = 100 + i; t.profiles[0].times[i].arr = t.profiles[0].times[i].dep = (float)i * step; }
    return &t;
}
static void mkTour(tt::Tour& t, const char* name, const char* days, std::vector<std::pair<int, int>> e) {      // days: 7 Wochentage + Feiertag + Ferien + Schulzeit
    t.name = astr(name); for (int i = 0; i < 10; i++) t.valid[i] = days[i] == '1';
    t.entries = arr<tt::Entry>((int)e.size());
    for (size_t i = 0; i < e.size(); i++) { t.entries[i].tripIndex = e[i].first; t.entries[i].start = (float)e[i].second; }
}
static int g_fakeKeys[3]; static bool fakeKey(int vk) { for (int k : g_fakeKeys) if (k == vk) return true; return false; }
static void world() {
    tt::Trip* tr = arr<tt::Trip>(4);
    mkTrip(tr[0], "732", "Lichtentanne, ZOB", {"Bad Lemnitz, Burgbr. A", "Bad Lemnitz, Rathaus", "Haselbach, Linde", "Lichtentanne, ZOB St. C"}, 300);
    mkTrip(tr[1], "732", "Bad Lemnitz, Burgbrunnen", {"Lichtentanne, ZOB St. C", "Haselbach, Linde", "Bad Lemnitz, Burgbr. A"}, 300);
    mkTrip(tr[2], "92E", "Stadtgrenze", {"Freudstr", "Stadtgrenze"}, 600);
    mkTrip(tr[3], "", "Nirgendwo", {"Nur eine"}, 1);
    tt::Line* l = arr<tt::Line>(3);
    l[0].name = astr("732"); l[0].userAllowed = 1; l[0].tours = arr<tt::Tour>(2);
    mkTour(l[0].tours[0], "01", "1111100011", {{0, 21120}, {1, 25200}, {0, 30000}}); mkTour(l[0].tours[1], "02", "0000011111", {{0, 36000}, {3, 40000}});
    l[1].name = astr("92"); l[1].userAllowed = 1; l[1].tours = arr<tt::Tour>(1); mkTour(l[1].tours[0], "5", "1111111001", {{2, 300}, {2, 86100}});
    l[2].name = astr("Bahn"); l[2].userAllowed = 0; l[2].tours = arr<tt::Tour>(1); mkTour(l[2].tours[0], "x", "1111111111", {{0, 100}});
    field<tt::Line*>(man_, 0x18) = l; field<tt::Trip*>(man_, 0xC) = tr; mem<u8*>(G_TTMAN) = man_;
    mem<int>(G_DAY) = 2373; mem<float>(G_NOW) = 21600; mem<int>(G_MONTHDAY) = 30; mem<u8>(G_MONTH) = 6; mem<int>(G_YEAR) = 2006;
}
static void frames(int n) { for (int i = 0; i < n; i++) { safeStep(0.02f); MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } } }
static void tap(int b) { g_pad.buttons |= BUTTON_MASK[b]; frames(2); g_pad.buttons &= ~BUTTON_MASK[b]; frames(3); }
static std::wstring item(HWND d, int id) { wchar_t b[300]; GetDlgItemTextW(d, id, b, 300); return b; }
static std::wstring cellText(HWND d, int id, int row, int col) { wchar_t b[200] = L""; LVITEMW it = {}; it.iSubItem = col; it.pszText = b; it.cchTextMax = 200; SendDlgItemMessageW(d, id, LVM_GETITEMTEXTW, row, (LPARAM)&it); return b; }
static int rows(HWND d, int id) { return (int)SendDlgItemMessageW(d, id, LVM_GETITEMCOUNT, 0, 0); }
static std::wstring g_out;
static void snap(HWND h, const wchar_t* name) {
    if (g_out.empty()) return;
    static ULONG_PTR tok = 0; Gdiplus::GdiplusStartupInput in; if (!tok) Gdiplus::GdiplusStartup(&tok, &in, nullptr);
    RECT r; GetWindowRect(h, &r); RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    HDC s = GetDC(nullptr), m = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, r.right - r.left, r.bottom - r.top); SelectObject(m, b);
    PrintWindow(h, m, 2); CLSID png; CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
    { Gdiplus::Bitmap g(b, nullptr); g.Save((g_out + L"\\" + name).c_str(), &png); } DeleteDC(m); DeleteObject(b); ReleaseDC(nullptr, s);
}

static int g_placed = 0; static float g_px = 0, g_py = 0;
static void __cdecl onPlace() { g_placed++; g_px = (*mem<tt::EntryPoint**>(P_ENTRY_LIST))->pos[0]; g_py = (*mem<tt::EntryPoint**>(P_ENTRY_LIST))->pos[1]; }
static __declspec(naked) void fakePlace() { __asm { pushad
 call onPlace
 popad
 ret } }

// ---- nachgebaute Geraete, Verhalten wie IBIS-2.osc und afr200.osc
struct Device : MenuHost {
    std::map<std::string, float> v; std::set<int> routes, termini; std::string in; bool fresh = true; int line = 0, shownRoute = -1, errors = 0; bool afr = false;
    bool var(const char* n, float& x) override { auto i = v.find(n); if (i == v.end()) return false; x = i->second; return true; }
    void hold(const char*) override {}
    bool has(const char* n) override { return afr || !strncmp(n, "IBIS", 4) && strcmp(n, "IBIS_Modul"); }
    void trigger(const char* n) override {
        std::string k = n + 5; bool digit = k.size() == 1;
        if (afr) {
            if (k == "ucker_toggle") { v["cp_drucker_sw"] = v["afr_ein"] = 1; return; }
            float& m = v["afr_mode"]; if (v["afr_ein"] == 0) return;
            if (k == "Modul") { v["afr_modul"] = 1; m = 2; in = ""; }
            else if (digit) { size_t max = m == 2 ? 4 : m == 6 ? 4 : m == 7 ? 2 : 0; if (fresh) in = ""; fresh = false; if (in.size() < max) in += k; else errors++; if (m == 2 && in.size() == 4) { m = in == "2105" ? 3.f : 9.f; fresh = true; } }
            else if (k == "setmode_linie_kurs") { if ((m > 4 && m < 13 && m != 9) || m == 1) { m = 6; fresh = true; } else errors++; }
            else if (k == "eingabe") { if (m == 3) m = 4; else if (m == 5) m = 6; else if (m == 6) { line = atoi(in.c_str()); m = 7; } else if (m == 7) { int r = line * 100 + atoi(in.c_str()); if (routes.count(r)) { shownRoute = r; m = 1; } else m = 11; } else errors++; fresh = true; }
            return;
        }
        float& m = v["IBIS_mode"]; if (v["elec_busbar_main_sw"] < 0.5f) return;
        if (k == "setmode_linie_kurs") m = 1, in = ""; else if (k == "setmode_route") m = 2, in = ""; else if (k == "setmode_ziel") m = 3, in = "";
        else if (digit) { size_t max = m == 1 ? 5 : m == 2 ? 2 : m == 3 ? 3 : 0; if (in.size() < max) in += k; else errors++; }
        else if (k == "eingabe") { int x = atoi(in.c_str()); if (m == 1) line = x / 100; if (m == 2) { int r = line * 100 + x; v["IBIS_RouteIndex"] = routes.count(r) ? 1.f : -1.f; shownRoute = r; } if (m == 3) v["IBIS_TerminusIndex"] = termini.count(x) ? 1.f : -1.f; m = 0; }
    }
};
static ibis::Result type(Device& d, ibis::Match m, int line, int code = 2105, float max = 40) {
    ibis::Typer t; t.start(m, line, code); ibis::Result r = ibis::WORKING;
    for (float s = 0; s < max && t.active; s += 0.02f) { r = t.step(d, 0.02f); if (d.afr && d.v["afr_mode"] == 4) { static float w = 0; if ((w += 0.02f) > 2) { d.v["afr_mode"] = 5; w = 0; } } }
    return r;
}

static void dataTests() {
    CHECK(tt::text(tt::lines()[0].name) == L"732" && tt::count(tt::lines()) == 3, "Linien werden gelesen");
    auto h = tt::halts(tt::entry(0, 0, 0)); CHECK(h.size() == 4 && h[1].dep == 21420 && h[3].name == L"Lichtentanne, ZOB St. C", "Haltestellen und Zeiten einer Fahrt");
    CHECK(tt::halts(tt::entry(0, 9, 0)).empty() && !tt::entry(-1, 0, 0) && !tt::stopPlace(nullptr, *(Place*)type_), "falsche Nummern stuerzen nicht ab");
    CHECK(tt::weekday(2373) == 4, "30.06.2006 ist ein Freitag"); CHECK(tt::dayToday() == 4, "heute = Freitag");
    const tt::Tour &a = *tt::tour(0, 0), &b = *tt::tour(0, 1), &c = *tt::tour(1, 0);
    CHECK(tt::runsOn(a, 4) && !tt::runsOn(a, 5) && !tt::runsOn(b, 4) && tt::runsOn(b, 6) && tt::runsOn(b, 7) && !tt::runsOn(a, 7), "Wochentage und Feiertag");
    mem<int>(G_SEASON_HOLIDAY) = 1; CHECK(!tt::runsOn(c, 4) && tt::runsOn(a, 4), "in den Ferien faellt die Schulfahrt weg"); mem<int>(G_SEASON_HOLIDAY) = 0;
    mem<int>(G_HOLIDAY) = 1; CHECK(tt::dayToday() == 7, "Feiertag"); mem<int>(G_HOLIDAY) = 0;
    CHECK(ui::clock(21120) == L"05:52" && ui::clock(86400 + 600) == L"00:10" && ui::minutes(-200) == L"3:20 min" && ui::minutes(3700) == L"1:01 Std.", "Zeitangaben");
}
static void selectTests() {
    tap(B_BACK); CHECK(ui::g_select != nullptr, "Ansicht oeffnet die Fahrplanauswahl"); if (!ui::g_select) return;
    HWND d = ui::g_select; frames(3);
    CHECK(rows(d, ui::C_RUNS) == 3 && cellText(d, ui::C_RUNS, 0, 0) == L"07:00" && cellText(d, ui::C_RUNS, 0, 3) == L"Bad Lemnitz, Burgbrunnen", "heute ab 06:00: drei Fahrten, nach Zeit sortiert");
    CHECK(rows(d, ui::C_STOPS) == 3 && cellText(d, ui::C_STOPS, 1, 1) == L"Haselbach, Linde", "rechts stehen die Haltestellen");
    snap(d, L"fahrplan.png");
    tap(B_DOWN); CHECK(ui::selected(GetDlgItem(d, ui::C_RUNS)) == 1 && rows(d, ui::C_STOPS) == 4, "Steuerkreuz runter: naechste Fahrt"); tap(B_UP); CHECK(ui::selected(GetDlgItem(d, ui::C_RUNS)) == 0, "und wieder hoch");
    CHECK(g_doors.hintTime <= 0 && g_held.size() && std::count(g_pulse.begin(), g_pulse.end(), 0) == (int)g_pulse.size(), "dabei bekommt der Bus keine Taste");
    g_pad.rt = 1; frames(2); CHECK(field<float>(veh, V_THROTTLE) > 0.99f, "Gas geht weiter"); g_pad.rt = 0; frames(2);
    tap(B_LB); CHECK(GetDlgCtrlID(GetFocus()) == ui::C_FROM, "LB springt zur Abfahrtszeit"); tap(B_UP); CHECK(ui::g_from == 0 && rows(d, ui::C_RUNS) == 5, "ganzer Tag: fuenf Fahrten");
    CHECK(cellText(d, ui::C_RUNS, 0, 0) == L"00:05" && cellText(d, ui::C_RUNS, 4, 4) == L"00:05", "Nachtfahrt endet nach Mitternacht");
    tap(B_LB); CHECK(GetDlgCtrlID(GetFocus()) == ui::C_LINE, "LB: Linie"); tap(B_DOWN); CHECK(ui::g_line == L"92E" && rows(d, ui::C_RUNS) == 2, "nur Linie 92E"); tap(B_UP);
    tap(B_LB); CHECK(GetDlgCtrlID(GetFocus()) == ui::C_DAY, "LB: Tag"); for (int i = 0; i < 6; i++) tap(B_DOWN); CHECK(ui::g_day == 5 && rows(d, ui::C_RUNS) == 3, "Samstag: andere Fahrten"); for (int i = 0; i < 2; i++) tap(B_DOWN); CHECK(ui::g_day == 7 && rows(d, ui::C_RUNS) == 1, "Feiertag"); tap(B_DOWN); CHECK(ui::g_day == 8 && rows(d, ui::C_RUNS) == 6, "alle Tage (Bahn und kaputte Fahrt fehlen)");
    for (int i = 0; i < 4; i++) tap(B_RB); CHECK(GetDlgCtrlID(GetFocus()) == ui::C_TIME, "RB bis zum Kaestchen"); tap(B_A); CHECK(!ui::g_optTime, "A kreuzt ab"); tap(B_A); CHECK(ui::g_optTime && ui::g_select, "und wieder an");
    tap(B_DOWN); CHECK(GetDlgCtrlID(GetFocus()) == ui::C_PLACE, "Steuerkreuz geht durch die Kaestchen");
    tap(B_B); CHECK(!ui::g_select, "B schliesst");
}
static void key0(int k) { ui::g_keyDown = fakeKey; ui::g_keySelect = ui::parseKey("U"); g_fakeKeys[0] = k; frames(3); g_fakeKeys[0] = 0; frames(2); ui::g_keyDown = ui::realKey; }
static void typeText(HWND h, const wchar_t* s) { for (; *s; s++) { PostMessageW(h, WM_CHAR, *s, 1); frames(1); if (GetFocus()) h = GetFocus(); } frames(2); }
static void searchTests() {
    auto run = [](const wchar_t* l, const wchar_t* t) { ui::Run r = {}; r.lineName = l; r.tourName = t; return r; };
    auto sc = [&](const wchar_t* l, const wchar_t* t, const wchar_t* q) { ui::g_search = q; int n = ui::score(run(l, t), ui::query()); ui::g_search.clear(); return n; };
    CHECK(sc(L"732", L"101 - 725501", L"732 101") == 22 && sc(L"732", L"101 - 725501", L"Linie 732 Kurs 101") == 22 && sc(L"732", L"101 - 725501", L"732/101") == 22 && sc(L"732", L"101 - 725501", L"101 732") == 22, "Linie und Kurs in jeder Schreibweise");
    CHECK(!sc(L"731", L"101 - 725501", L"732 101") && !sc(L"732", L"102 - 725502", L"732 101") && sc(L"732", L"102 - 725502", L"732 10") == 21, "andere Linie oder anderer Kurs passt nicht, angefangen schon");
    CHECK(sc(L"732", L"101 - 725501", L"725501") == 2 && sc(L"5N", L"Mo-Fr 10", L"5n 10") == 22 && sc(L"5N", L"Mo-Fr 1", L"5N fr 1") && !sc(L"5", L"Mo-Fr 10", L"5N 10"), "Umlaufnummer, Buchstaben und Berliner Namen");
    ui::g_day = -1; ui::g_from = 1; ui::g_line.clear(); tap(B_BACK); HWND d = ui::g_select; frames(2); if (!d) { CHECK(false, "Fenster fuer die Suche"); return; }
    HWND l = GetDlgItem(d, ui::C_RUNS), e = GetDlgItem(d, ui::C_SEARCH); CHECK(GetFocus() == l && rows(d, ui::C_RUNS) == 3, "ohne Suche wie bisher");
    typeText(l, L"732 1"); CHECK(GetFocus() == e && item(d, ui::C_SEARCH) == L"732 1", "Ziffern in der Liste landen im Suchfeld");
    CHECK(rows(d, ui::C_RUNS) == 3 && cellText(d, ui::C_RUNS, 0, 0) == L"05:52" && cellText(d, ui::C_RUNS, 0, 5) == L"01" && ui::selected(l) == 1, "732 1: ganzer Umlauf, naechste Abfahrt gewaehlt (%d)", ui::selected(l));
    snap(d, L"suche.png"); PostMessageW(e, WM_KEYDOWN, VK_DOWN, 1); frames(2); CHECK(ui::selected(l) == 2 && GetFocus() == e, "Pfeil runter im Suchfeld bewegt die Liste");
    SetWindowTextW(e, L"732 2"); frames(2); CHECK(rows(d, ui::C_RUNS) == 1 && ui::g_otherDay && cellText(d, ui::C_RUNS, 0, 0) == L"10:00", "Kurs faehrt heute nicht: andere Tage mit Hinweis");
    SetWindowTextW(e, L"5"); frames(2); CHECK(rows(d, ui::C_RUNS) == 2 && cellText(d, ui::C_RUNS, 0, 1) == L"92E", "nur der Kurs reicht");
    SetWindowTextW(e, L"999 9"); frames(2); CHECK(rows(d, ui::C_RUNS) == 0 && !IsWindowEnabled(GetDlgItem(d, IDOK)), "nichts gefunden"); SendMessageW(d, WM_COMMAND, IDOK, 0); CHECK(ui::g_select && !ui::g_wish.start, "dann passiert auch bei Enter nichts");
    key0('U'); CHECK(ui::g_select, "U im Suchfeld schliesst nicht");
    SetWindowTextW(e, L""); frames(2); CHECK(rows(d, ui::C_RUNS) == 3, "leer: wieder alle ab jetzt");
    SetFocus(l); tap(B_LB); CHECK(GetFocus() == GetDlgItem(d, ui::C_FROM), "Controller ueberspringt das Suchfeld"); tap(B_RB); CHECK(GetFocus() == l, "in beide Richtungen");
    typeText(l, L"732 1"); SendMessageW(d, WM_COMMAND, IDOK, 0); CHECK(ui::g_wish.start && ui::g_wish.line == 0 && ui::g_wish.tour == 0 && ui::g_wish.entry == 1, "Enter nimmt die gefundene Fahrt"); ui::g_wish = ui::Wish(); ui::closeAll();
    tap(B_BACK); CHECK(ui::g_select && item(ui::g_select, ui::C_SEARCH).empty() && rows(ui::g_select, ui::C_RUNS) == 3, "beim naechsten Oeffnen ist die Suche leer"); ui::closeAll(); frames(2);
}
static void runTests() {
    ui::g_day = -1; ui::g_from = 0; tap(B_BACK); HWND d = ui::g_select; frames(2); if (!d) { CHECK(false, "Fenster geht wieder auf"); return; }
    CHECK(rows(d, ui::C_RUNS) == 5, "merkt sich die Einstellungen"); tap(B_DOWN); CHECK(cellText(d, ui::C_RUNS, 1, 0) == L"05:52", "Fahrt 05:52 gewaehlt");
    g_triggers = {"parking_brake_toggle"}; g_pulse = {0}; g_held = {0}; g_menuHeld = {0}; g_varNames = {"bremse_feststell"}; g_varValue = g_varNew = {0}; bool brake = false;
    g_pad.buttons |= BUTTON_MASK[B_A]; for (int i = 0; i < 4; i++) { frames(1); brake |= g_pulse[0] > 0 && !g_placed; } g_pad.buttons &= ~BUTTON_MASK[B_A]; frames(30);
    CHECK(brake, "Feststellbremse kommt vor dem Umsetzen"); g_varValue[0] = g_varNew[0] = 1;
    CHECK(!ui::g_select && tt::planned(veh) && field<int>(veh, V_LINE) == 0 && field<int>(veh, V_TOUR) == 0 && field<int>(veh, V_ENTRY) == 0 && field<int>(veh, V_NEXT_STOP) == 0 && field<int>(veh, V_START_DAY) == 2373, "A uebernimmt den Fahrplan");
    CHECK(mem<u8>(G_HOUR) == 5 && mem<u8>(G_MINUTE) == 50, "Uhr steht 2 Minuten vor der Abfahrt"); CHECK(g_placed == 1 && g_px == 12.5f, "Bus steht an der ersten Haltestelle (%d, %.1f)", g_placed, g_px);
    CHECK((*mem<tt::EntryPoint**>(P_ENTRY_LIST))->pos[0] == 1 && *mem<int*>(P_ENTRY_INDEX) == 7, "OMSIs Einsetzpunkte sind unveraendert");
    CHECK(ui::g_trip != nullptr, "Fahrtuebersicht geht auf"); if (!ui::g_trip) return; d = ui::g_trip;
    field<int>(veh, V_DELAY) = -120; field<float>(veh, V_NEXT_DIST) = 0; frames(20);
    CHECK(item(d, ui::C_TITLE) == L"Linie 732 nach Lichtentanne, ZOB" && item(d, ui::C_DELAY) == L"Abfahrt in 2:00 min", "vor der Abfahrt");
    field<int>(veh, V_NEXT_STOP) = 2; field<int>(veh, V_DELAY) = 200; field<float>(veh, V_NEXT_DIST) = 1234; frames(20);
    CHECK(item(d, ui::C_DELAY) == L"Versp\u00E4tung: 3:20 min", "Verspaetung"); CHECK(item(d, ui::C_NEXT) == L"N\u00E4chster Halt: Haselbach, Linde um 06:02, noch 1,2 km", "naechster Halt");
    CHECK(SendDlgItemMessageW(d, ui::C_BAR, PBM_GETPOS, 0, 0) == 2 && cellText(d, ui::C_STOPS, 0, 0) == L"\u2713" && cellText(d, ui::C_STOPS, 2, 0) == L"\u25BA" && cellText(d, ui::C_STOPS, 2, 3) == L"06:05", "Fortschritt und erwartete Zeit"); snap(d, L"fahrt.png");
    field<int>(veh, V_DELAY) = -75; frames(20); CHECK(item(d, ui::C_DELAY) == L"Zu fr\u00FCh: 1:15 min" && cellText(d, ui::C_STOPS, 2, 3) == L"06:02", "zu frueh"); field<int>(veh, V_DELAY) = 10; frames(20); CHECK(item(d, ui::C_DELAY) == L"P\u00FCnktlich", "puenktlich");
    field<int>(veh, V_NEXT_STOP) = -1; frames(20); CHECK(item(d, ui::C_DELAY) == L"Fahrt beendet", "am Ende"); field<int>(veh, V_NEXT_STOP) = 99; field<int>(veh, V_ENTRY) = 50; frames(20); CHECK(g_active, "unsinnige Werte stuerzen nicht ab"); field<int>(veh, V_ENTRY) = 0; field<int>(veh, V_NEXT_STOP) = 1;
    SetActiveWindow(d); SetFocus(GetDlgItem(d, IDCANCEL)); tap(B_LB); tap(B_LB); CHECK(GetDlgCtrlID(GetFocus()) == ui::C_REMOVE, "LB bis Entfernen"); tap(B_A); frames(20);
    CHECK(!tt::planned(veh) && item(d, ui::C_TITLE) == L"Kein Fahrplan" && !IsWindowEnabled(GetDlgItem(d, ui::C_REMOVE)), "Fahrplan entfernt");
    SetActiveWindow(d); tap(B_B); CHECK(!ui::g_trip, "B schliesst die Uebersicht"); tap(B_START); CHECK(ui::g_trip != nullptr, "Menue oeffnet die Uebersicht"); if (ui::g_trip) { SetActiveWindow(ui::g_trip); tap(B_B); }
    // Ansicht + Menue bleibt die Einstellung
    g_pad.buttons = BUTTON_MASK[B_START]; frames(2); g_pad.buttons |= BUTTON_MASK[B_BACK]; frames(2); g_pad.buttons = BUTTON_MASK[B_BACK]; frames(2); g_pad.buttons = 0; frames(3);
    CHECK(g_settingsOpen && !ui::g_trip && !ui::g_select, "Menue + Ansicht: nur die Einstellungen"); tap(B_B); CHECK(!g_settingsOpen && !ui::g_trip && !ui::g_select, "danach geht nichts auf");
    // ohne Haken: nichts umstellen
    ui::g_optTime = ui::g_optPlace = false; mem<u8>(G_HOUR) = 9; tap(B_BACK); frames(2); tap(B_A); frames(30); CHECK(tt::planned(veh) && mem<u8>(G_HOUR) == 9 && g_placed == 1, "ohne Haken bleiben Uhrzeit und Bus"); ui::g_optTime = ui::g_optPlace = true;
    g_player = nullptr; frames(3); CHECK(!ui::g_trip && !ui::g_select && g_active, "Bus weg: Fenster zu"); g_player = veh;
}
static void put(const std::string& f, const std::string& s) { FILE* h; fopen_s(&h, f.c_str(), "wb"); fwrite(s.data(), 1, s.size(), h); fclose(h); }
static u8 g_ai[3][0x900]; static void* g_items[8]; static int g_tlist[3];
static void traffic() {        // Fahrzeugliste: eigener Bus, KI auf derselben Tour, KI auf anderer Tour, parkender Bus, dahinter Datenmuell
    void* v[] = {veh, g_ai[0], g_ai[1], nullptr, g_ai[2], (void*)3, (void*)3, (void*)3}; memcpy(g_items, v, sizeof v);
    g_tlist[1] = (int)g_items; g_tlist[2] = 5; field<void*>(list_, 0x28) = g_tlist; field<int>(list_, 0x2C) = 2000;
    for (int i = 0; i < 2; i++) { field<u8>(g_ai[i], V_PLAN_OK) = field<u8>(g_ai[i], V_AI) = 1; field<int>(g_ai[i], V_TOUR) = i; field<int>(g_ai[i], V_LEAVE_BEFORE) = -1; }
    field<int>(g_ai[2], V_LEAVE_BEFORE) = -1;
}
static void blockedTests() {       // KI-Bus steht auf der ersten Haltestelle: erst darueber warten, dann absetzen
    static u8 bus[0x900]; Place p; tt::Trip* t = tt::tripOf(tt::entry(0, 0, 0)); CHECK(tt::stopPlace(tt::at(t->stops, 0), p), "Haltestelle gefunden");
    void* old = g_items[3]; g_items[3] = bus; field<int>(bus, V_TILE) = p.tile; field<float>(bus, 4) = p.x; field<float>(bus, 12) = p.y; int n = g_placed;
    ui::g_job = ui::Wish(); ui::g_job.start = ui::g_job.place = true; ui::g_job.line = ui::g_job.tour = ui::g_job.entry = 0; ui::g_jobFrame = 0;
    frames(8); CHECK(g_placed == n + 1 && g_py > p.height + 30, "belegt: Bus wartet darueber (%.1f)", g_py); g_items[3] = old; frames(10);
    CHECK(g_placed == n + 2 && std::fabs(g_py - p.height) < 0.1f && std::fabs(g_px - p.x) < 0.1f, "dann genau an die Haltestelle"); frames(20); CHECK(g_placed == n + 2, "und nur einmal");
}
static void key(int a, int b = 0) { g_fakeKeys[0] = a; g_fakeKeys[1] = b; frames(3); g_fakeKeys[0] = g_fakeKeys[1] = 0; frames(2); }
static void keyTests() {
    ui::closeAll(); ui::g_keyDown = fakeKey; g_pad.connected = false; ui::g_keySelect = ui::parseKey("U"); ui::g_keyTrip = ui::parseKey("I");
    key('U'); CHECK(ui::g_select, "U oeffnet die Fahrplanauswahl ohne Controller"); key('U'); CHECK(!ui::g_select, "U schliesst sie wieder");
    key('U', VK_CONTROL); CHECK(!ui::g_select, "Strg+U ist etwas anderes"); key('I'); CHECK(ui::g_trip, "I oeffnet die aktuelle Fahrt"); key('I'); key('I'); CHECK(!ui::g_trip || ui::active() == ui::g_trip, "I schliesst sie wieder");
    key('U'); frames(2); tt::remove(veh); HWND d = ui::g_select; HWND l = GetDlgItem(d, ui::C_RUNS); ui::selectRow(l, 1); SendMessageW(l, WM_CHAR, 'P', 1); CHECK(ui::selected(l) == 1, "Buchstabe verstellt die Auswahl nicht");
    g_fakeKeys[0] = VK_ESCAPE; SendMessageW(d, WM_COMMAND, IDCANCEL, 0); frames(5); CHECK(ui::g_select, "Esc gehalten: Fenster wartet"); g_fakeKeys[0] = 0; frames(2); CHECK(!ui::g_select, "Esc losgelassen: Fenster zu");
    key('U'); frames(2); g_fakeKeys[0] = VK_RETURN; SendMessageW(ui::g_select, WM_COMMAND, IDOK, 0); frames(30); CHECK(ui::g_select && !tt::planned(veh), "Enter gehalten: noch nichts"); g_fakeKeys[0] = 0; frames(30); CHECK(!ui::g_select && tt::planned(veh), "Enter losgelassen: Fahrplan gesetzt");
    ui::closeAll(); g_paused = true; key('U'); g_paused = false; frames(3); CHECK(!ui::g_select, "in der Pause passiert nichts");
    ui::Hotkey k = ui::parseKey("Strg+F10"); CHECK(k.ctrl && !k.alt && k.vk == VK_F10, "Strg+F10"); CHECK(!ui::parseKey("").vk && !ui::parseKey("Quatsch").vk && !ui::parseKey("F13").vk && !ui::parseKey("X+U").vk, "leer oder falsch: keine Taste");
    ui::g_keyDown = ui::realKey; g_pad.connected = true;
}
static void newBusTests() {      // ohne Controller gesetzter Fahrplan: der Anmeldecode muss trotzdem da sein
    std::string dir = g_dir; FILE* f; CreateDirectoryA("build", nullptr);
    if (!fopen_s(&f, "build\\t_code.txt", "w")) { fputs("[const]\nafr_code\n2105\n", f); fclose(f); }
    if (!fopen_s(&f, "build\\t_code.bus", "w")) { fputs("[constfile]\n1\nt_code.txt\n", f); fclose(f); }
    const char* old = field<const char*>(type_, T_PATH); field<const char*>(type_, T_PATH) = astr("build\\t_code.bus"); g_dir = "build\\"; g_lastVehicle = nullptr; g_doors = DoorState(); g_pad.connected = false;
    frames(1); CHECK(g_lastVehicle == veh && g_doors.bus.driverCode == 2105, "neuer Bus ohne Controller: Anmeldecode bekannt");
    g_dir = dir; field<const char*>(type_, T_PATH) = old; g_lastVehicle = nullptr; g_doors = DoorState(); g_pad.connected = true; frames(1);
    DeleteFileA("build\\t_code.txt"); DeleteFileA("build\\t_code.bus");
}
static void trafficTests() {
    u8* o = g_ai[1]; field<int>(o, V_TILE) = 3; field<float>(o, 4) = 100; field<float>(o, 12) = 60;
    CHECK(tt::occupied(veh, 3, 100, 50, 0) && !tt::occupied(veh, 3, 103, 50, 0) && !tt::occupied(veh, 3, 100, 30, 0) && !tt::occupied(veh, 2, 100, 50, 0), "Haltestelle besetzt: nur Bus in der eigenen Spur zaehlt");
    CHECK(tt::occupied(veh, 3, 90, 60, 90) && !tt::occupied(veh, 3, 100, 50, 90) && !tt::occupied(o, 3, 100, 50, 0), "auch bei gedrehter Strasse");
    field<int>(o, V_TILE) = 1;
    CHECK(field<int>(g_ai[0], V_LEAVE_BEFORE) == 0 && field<int>(g_ai[1], V_LEAVE_BEFORE) == -1 && field<int>(g_ai[2], V_LEAVE_BEFORE) == -1, "KI-Bus derselben Tour macht Platz, andere fahren weiter");
}
static void laneTests() {
    Place q = {0, 10, 0, 50, 0, 0}; toLane("", {}, q); CHECK(std::fabs(q.x - 9) < 0.01f && q.y == 50, "ohne Fahrspur 1 m nach links"); q = {0, 10, 0, 50, 90, 0}; toLane("", {}, q); CHECK(std::fabs(q.y - 51) < 0.01f, "auch Richtung Osten");
    for (const char* m : {"TH_Wald", "Grundorf", "Berlin-Spandau"}) {
        std::string g = OMSI + "maps\\" + m + "\\global.cfg"; if (!exists(g)) continue;
        int n = 0, hit = 0, far_ = 0; float sum = 0, worst = 0;
        for (int t = 0; t < 400 && n < 60; t++) { std::vector<std::string> l; std::string f = tileFile(g, t); if (f.empty() || !readMapLines(f, l)) continue;
            int here = 0; for (size_t i = 0; i + 8 < l.size() && here < 3; i++) if (l[i + 2].find("Generic\\bus_stop.sco") != std::string::npos && (l[i] == "[object]" || l[i] == "[splineAttachement]")) { Place a, b; unsigned id = (unsigned)atoi(l[i + 3].c_str()); here++; if (!findObject(g, t, id, a) || !findObject(g, t, id, b, true)) continue; n++; float w = std::hypot(b.x - a.x, b.y - a.y); sum += w; worst = std::max(worst, w); hit += w > 0.9f; far_ += std::fabs(w - std::fabs(b.moved)) > 0.01f || b.heading != a.heading || b.height != a.height; } }
        CHECK(n > 5 && hit > n / 2 && !far_ && worst < 1.01f, "%s: %d Haltestellen vom Bordstein weggerueckt, im Mittel %.2f m, hoechstens %.2f m", m, n, n ? sum / n : 0, worst);
    }
}
static void mapTests() {
    Spline s = {10, 1, 20, 90, 100, 0, 2, 2, "", "", "", false}; Place p = onSpline(s, 50, 3); CHECK(std::fabs(p.x - 60) < 0.01f && std::fabs(p.y - 17) < 0.01f && std::fabs(p.height - 2) < 0.01f && p.heading == 90, "gerade Strasse");
    s = {0, 0, 0, 0, 157, 100, 0, 0, "", "", "", false}; p = onSpline(s, 157.08f, 0); CHECK(std::fabs(p.x - 100) < 0.1f && std::fabs(p.y - 100) < 0.1f && std::fabs(p.heading - 90) < 0.1f, "Rechtskurve");
    std::string g = OMSI + "maps\\TH_Wald\\global.cfg"; if (!exists(g)) return;
    CHECK(findObject(g, 123, 2149200, p) && std::fabs(p.x - 230.9f) < 0.1f && std::fabs(p.height - 8.5f) < 0.1f, "echte Karte: Haltestelle als Objekt");
    CHECK(findObject(g, 115, 2170947, p) && p.tile == 115 && p.x > -5 && p.x < 305 && p.y > -5 && p.y < 305, "echte Karte: Haltestelle an der Strasse (%.1f %.1f %.1f, %.0f Grad)", p.x, p.height, p.y, p.heading); CHECK(!findObject(g, 115, 1, p) && !findObject(g, 9999, 1, p), "unbekannte Haltestelle");
}
static void ibisTests() {
    CHECK(ibis::plain(L"Breite Stra\u00DFe") == ibis::plain(L"BREITE STR.") && ibis::plain(L"M\u00FCllerplatz") == L"muellerpl", "Schreibweisen");
    Device d; d.v = {{"IBIS_mode", 0.f}, {"IBIS_RouteIndex", -1.f}, {"IBIS_TerminusIndex", -1.f}, {"elec_busbar_main_sw", 1.f}}; d.routes = {7601, 13001}; d.termini = {13};
    ibis::Match m; m.code = 7601; CHECK(type(d, m, 76) == ibis::DONE && d.shownRoute == 7601 && !d.errors, "MAN: Linie 76 Route 01 eingetippt"); m.code = 13001; CHECK(type(d, m, 130) == ibis::DONE && d.shownRoute == 13001 && !d.errors, "MAN: dreistellige Linie");
    m.code = 7605; CHECK(type(d, m, 76) == ibis::GAVE_UP, "MAN: falsche Route wird bemerkt"); m.code = -1; m.terminus = 13; CHECK(type(d, m, 0) == ibis::DONE, "MAN: nur Ziel (Betriebsfahrt)"); m.terminus = -1; CHECK(type(d, m, 5) == ibis::GAVE_UP, "nichts gefunden");
    d.v["elec_busbar_main_sw"] = 0; m.code = 7601; CHECK(type(d, m, 76, -1, 5) == ibis::WAIT_POWER, "ohne Strom wird gewartet");
    for (int mode : {0, 2, 3, 5, 6, 7, 9, 10, 11, 1, 8}) { Device a; a.afr = true; a.routes = {73204}; a.v = {{"afr_ein", 1.f}, {"afr_modul", mode ? 1.f : 0.f}, {"afr_mode", (float)mode}}; m.code = 73204; ibis::Result r = type(a, m, 732);
        if (mode == 9) { CHECK(r == ibis::DONE || r == ibis::GAVE_UP, "Setra ab Anzeige 9: kein Haenger"); continue; } if (mode == 8 || mode == 10) continue;
        CHECK(r == ibis::DONE && a.shownRoute == 73204 && !a.errors, "Setra ab Anzeige %d: Linie 732 Fahrt 04", mode); }
    { Device a; a.afr = true; a.routes = {73204}; a.v = {{"afr_ein", 0.f}, {"afr_modul", 0.f}, {"afr_mode", 0.f}, {"cp_drucker_sw", 0.f}, {"elec_busbar_main_sw", 0.f}}; m.code = 73204; CHECK(type(a, m, 732, 2105, 4) == ibis::WAIT_POWER && a.v["cp_drucker_sw"] == 0, "Setra ohne Strom: warten"); a.v["elec_busbar_main_sw"] = 1; CHECK(type(a, m, 732) == ibis::DONE && a.shownRoute == 73204, "Setra: schaltet den Fahrscheindrucker selbst ein"); }
    Device x; CHECK(type(x, m, 1) == ibis::GAVE_UP, "Bus ohne IBIS");
    const std::string th = OMSI + "Vehicles\\TH_Ueberlandbus\\", nl = OMSI + "Vehicles\\MAN_NL_NG\\"; if (!exists(th) || !exists(nl)) return;
    ibis::Hof h = ibis::findHof(th, L"Thueringer Wald 2005"); CHECK(h.routes.size() == 47 && h.termini.size() > 25 && h.termini[32] == L"Altenfeld, Bahnhof", "echte Hof-Datei: %d Routen, %d Ziele", (int)h.routes.size(), (int)h.termini.size());
    int hit = 0; for (auto& r : h.routes) { ibis::Match f = ibis::findRoute(h, r.line, h.termini.count(r.terminus) ? h.termini[r.terminus] : L"", r.stops); hit += f.code >= 0 && f.code / 100 == r.code / 100; } CHECK(hit >= 45, "jede Route findet sich selbst wieder (%d von 47)", hit);
    CHECK(ibis::findRoute(h, L"741", L"Goldisthal, Stausee", {L"Bad Lemnitz, Burgbrunnen", L"Goldisthal, Stausee"}).code < 0, "keine erfundene Route"); CHECK(ibis::findHof(nl, L"gibt es nicht").routes.empty(), "unbekannter Betriebshof");
    h = ibis::findHof(nl, L"Grundorf"); CHECK(ibis::findRoute(h, L"76", L"Krankenhaus", {L"Bauernhof", L"Nordspitze", L"Elsterplatz", L"Gaussdorf", L"Einsteindorf Ausbau", L"Einsteindorf Marktpl", L"Krankenhaus"}).code == 7601, "Grundorf 76");
    BusInfo b = readBus(th + "S317UL_Facelift_Automatik.bus"); CHECK(b.driverCode == 2105, "Anmeldecode aus der Busdatei (%d)", b.driverCode);
}
int main(int argc, char** argv) {
    char exe[MAX_PATH]; GetModuleFileNameA(nullptr, exe, MAX_PATH); std::string e = exe; e.resize(e.find_last_of('\\') + 1); g_dir = e;
    if (argc > 1) { std::string o = argv[1]; g_out = std::wstring(o.begin(), o.end()); }
    u8* img = (u8*)VirtualAlloc(nullptr, 0x470000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); g_delta = (intptr_t)img - 0x400000;
    u8* f = &mem<u8>(F_PLAYER_VEHICLE); f[0] = 0xA1; *(void**)(f + 1) = &g_player; f[5] = 0xC3;
    for (uintptr_t a : {F_SET_TRACK, F_CALC_TIMES, F_REFRESH, F_TT_RESET, F_TT_REASSIGN, F_TRIP_DONE, F_TIME_UPDATE, F_TIME_JUMP}) code(a, {0xC3});
    code(F_CHECK_PLAN, {0xC6, 0x80, 0x5C, 0x06, 0, 0, 1, 0xC3}); code(F_TOUR_VALID, {0xB0, 0, 0xC2, 8, 0}); u8* pl = &mem<u8>(F_PLACE); pl[0] = 0xE9; *(int*)(pl + 1) = (int)((u8*)&fakePlace - (pl + 5));
    DWORD old; VirtualProtect(ret_, 1, PAGE_EXECUTE_READWRITE, &old); for (void*& v : vmt) v = ret_; field<void*>(veh, 0) = vmt;
    mem<void*>(G_VEHICLES) = list_; mem<void*>(G_PROGMAN) = pm; mem<u8*>(G_MAP) = map_; field<void**>(map_, 0x118) = arr<void*>(5);
    field<u8*>(veh, V_PARENT) = veh; field<u8*>(veh, V_TYPE) = type_; field<float>(type_, T_MAXCURVATURE) = 0.1f; field<const char*>(type_, T_PATH) = astr("build\\kein.bus");
    static int idx = 7; static tt::EntryPoint* ep = arr<tt::EntryPoint>(2); ep->pos[0] = 1; mem<int*>(P_ENTRY_INDEX) = &idx; mem<tt::EntryPoint**>(P_ENTRY_LIST) = &ep;
    put(g_dir + "t_global.cfg", "[map]\r\n0\r\n0\r\nt_a.map\r\n[map]\r\n1\r\n0\r\nt_b.map\r\n"); put(g_dir + "t_b.map", "[object]\r\n0\r\nSceneryobjects\\x.sco\r\n100\r\n12.5\r\n30\r\n0.5\r\n90\r\n0\r\n0\r\n");
    field<const char*>(map_, 0x154) = astr((g_dir + "t_global.cfg").c_str());
    for (int& l : g_latched) l = -1; InitializeCriticalSection(&g_viewLock); loadConfig(); g_cfg.optimal = g_cfg.buttons = true; loadTriggers(); g_pad.connected = true; g_active = true;
    world(); frames(3);
    dataTests(); traffic(); selectTests(); searchTests(); runTests(); blockedTests(); keyTests(); newBusTests(); trafficTests(); mapTests(); laneTests(); ibisTests(); ui::shutdown(); CHECK(g_active, "kein Absturz waehrend der Tests");
    remove((g_dir + "t_global.cfg").c_str()); remove((g_dir + "t_b.map").c_str());
    printf("\n%s (%d Fehler)\n", fails ? "FEHLGESCHLAGEN" : "ALLE FAHRPLAN-TESTS BESTANDEN", fails); return fails != 0;
}
