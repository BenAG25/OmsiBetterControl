// Testet das Plugin gegen ein nachgebautes OMSI-Speicherabbild.
#include "../src/plugin.cpp"
static int fails = 0;
#define CHECK(c, ...) do { bool ok_ = (c); printf("%s  ", ok_ ? "ok    " : "FEHLER"); printf(__VA_ARGS__); puts(""); fails += !ok_; } while (0)
static u8 veh[0x900], type_[0x600], camA[0x400], camT[0x400], pm[16], list_[64];
static u8* g_playerPtr = veh;
static int g_cmdCount = 0; static const char* g_cmdName = "";
static void __cdecl onCommand(const char* n) { g_cmdCount++; g_cmdName = n; }
static __declspec(naked) void fakeCommand() { __asm { push edx
 call onCommand
 add esp, 4
 ret } }
static void run(float sec, float dt = 0.01f) { for (float t = 0; t < sec - dt / 2; t += dt) step(dt); }
static float curv() { return field<float>(veh, V_CURVATURE) / 0.1f; }
static void reset(float kmh) { field<float>(veh, V_CURVATURE) = 0; field<float>(veh, V_SPEED) = kmh / 3.6f; g_steer = SteerState(); g_pad = Pad(); g_pad.connected = true; }
static void jmp(uintptr_t a, void* to) { u8* p = &mem<u8>(a); p[0] = 0xE9; *(int*)(p + 1) = (int)((u8*)to - (p + 5)); }

// ---- nachgebauter Bus: Skriptverhalten der OMSI-Busse (siehe cockpit.osc, lights.osc, door.osc)
static std::map<std::string, float> bus;
static std::map<std::string, bool> busPrev;
static bool noPower = false, coldEngine = false, deadStarter = false;
static void rearDoor(bool request, const char* target, int i, float dt) {   // wie DoorMid_Open / DoorAftCalc
    static float open[2];
    if (g_doors.bus.combined) return;              // Setra kennt keinen Tuerwunsch
    if (request && bus["bremse_halte"] > 0.5f && bus["bremse_halte_sw"] > 0.5f) { bus[target] = 1; open[i] = 0; }
    if ((open[i] += dt) > 3) bus[target] = 0;
}
static void setraKey(const std::string& n, bool press, bool on, float dt) {     // wie cockpit_S315.osc
    static float crank = 0; static bool start = false;
    float &mode = bus["cp_schluessel_rot_mode"], &run = bus["engine_on"], &rpm = bus["engine_n"], &pow = bus["elec_busbar_main_sw"];
    if (n == "cp_batterietrennschalter_toggle" && press) { pow = mode = mode == 0 ? 1.f : 0.f; }
    if (n != "kw_m_enginestart") return;
    if (press) { if (mode < 2) mode = 2, pow = 1; else if (run > 0) mode = 1; else { mode = 3; start = rpm < 100 && bus["antrieb_getr_gangvorwahl"] == 1; } }
    if (!on && mode == 3) { mode = 2; start = false; }
    crank = start && mode == 3 ? crank + dt : 0;
    if (crank > 0 && run == 0) rpm = std::min(130.f, rpm + 300 * dt);                 // Anlasser dreht den Motor langsam
    if (coldEngine && run > 0 && mode >= 2) {          // zuendet bei 160, braucht den Anlasser bis 400
        if (on) rpm = std::min(600.f, rpm + 200 * dt); else if (rpm < 400) run = 0; else rpm = 600;
        return;
    }
    if (crank > 1.5f && !deadStarter) run = 1, rpm = coldEngine ? 160.f : 600.f;
    if (mode < 2) run = 0; else if (rpm > 150 && !deadStarter) run = 1;                          // Zuendung zu frueh wieder an: laeuft weiter
    if (run == 0 && crank == 0) rpm = std::max(0.f, rpm - 300 * dt);
}
static void busFrame(float dt = 0.01f) {
    bool rearOpen = !g_doors.bus.combined && (bus["doorTarget_23"] > 0 || bus["doorTarget_45"] > 0);
    if (bus["bremse_halte_sw"] > 0.5f) { if (std::fabs(field<float>(veh, V_SPEED)) * 3.6f < 2 && !noPower) bus["bremse_halte"] = 1; }
    else if (!rearOpen) bus["bremse_halte"] = 0;
    step(dt);
    for (size_t i = 0; i < g_varNames.size(); i++) { auto it = bus.find(g_varNames[i]); u8 w; if (it != bus.end()) AccessVariable((unsigned short)i, &it->second, &w); }
    static float starter = 0;
    for (size_t i = 0; i < g_triggers.size(); i++) {
        u8 on; AccessTrigger((unsigned short)i, &on);
        const std::string& n = g_triggers[i];
        bool press = on && !busPrev[n]; busPrev[n] = on != 0;
        auto tog = [&](const char* t, const char* v) { if (press && n == t) bus[v] = bus[v] > 0.5f ? 0.f : 1.f; };
        if (press && n == "malfunction_reset") bus["elec_failure_general"] = bus["engine_failure_general"] = bus["antrieb_failure_general"] = 0;
        tog("parking_brake_toggle", "bremse_feststell"); tog("bus_dooraft", "bremse_halte_sw");
        if (g_doors.bus.combined) { tog("bus_doorfront0", "doorTarget_0"); tog("bus_doorfront0", "doorTarget_1"); tog("bus_doorfront1", "doorTarget_23"); }
        else if (bus["bremse_halte"] > 0.5f) { tog("bus_doorfront0", "doorTarget_0"); tog("bus_doorfront1", "doorTarget_1"); }
        if (n == "door_haltewunsch") rearDoor(on != 0, "doorTarget_23", 0, dt);
        if (n == "door_haltewunsch_2") rearDoor(press, "doorTarget_45", 1, dt);
        tog("kw_wipermode_up", "cp_wischer_einaus_sw"); tog("cp_wischer_intervall_toggle", "cp_wischer_intervall_sw"); tog("cp_schalter_ASR_off_toggle", "cp_ASR_off");
        float& key = bus["cp_schluessel_rot"];
        if (press && n == "automatic_D") bus["antrieb_getr_gangvorwahl"] = 4;
        if (press && n == "automatic_N") bus["antrieb_getr_gangvorwahl"] = 1;
        if (press && n == "automatic_R") bus["antrieb_getr_gangvorwahl"] = 0;
        if (press && n == "kw_scheinwerfer_toggle") key = key < 0.8f ? 1.f : 0.f;
        if (press && n == "kw_standlicht_toggle") key = key > 0.8f || key < 0.2f ? 0.5f : 0.f;
        if (g_doors.bus.keyStart) { setraKey(n, press, on != 0, dt); continue; }
        tog("cp_batterietrennschalter_toggle", "elec_busbar_main_sw");
        if (n == "kw_m_enginestart" && bus["elec_busbar_main_sw"] > 0.5f && bus["antrieb_getr_gangvorwahl"] == 1) { starter = on ? starter + dt : 0; if (starter > 1) bus["engine_on"] = 1, bus["engine_n"] = 600; }
        if (n == "kw_m_engineshutdown") {       // zu frueh losgelassen: Motor springt wieder an
            if (on) { bus["engine_on"] = 0; bus["engine_n"] = std::max(0.f, bus["engine_n"] - 300 * dt); }
            else if (bus["engine_n"] > 50) bus["engine_on"] = 1;
        }
    }
}
static void wait(float s) { for (float t = 0; t < s; t += 0.01f) busFrame(); }
static void tap(Button b) { g_pad.buttons |= BUTTON_MASK[b]; wait(0.05f); g_pad.buttons &= ~BUTTON_MASK[b]; wait(0.05f); }
static void tapKeep(Button b, Button keep) { g_pad.buttons = (WORD)(BUTTON_MASK[keep] | BUTTON_MASK[b]); wait(0.05f); g_pad.buttons = BUTTON_MASK[keep]; wait(0.1f); }
static void hold(Button b) { g_pad.buttons = BUTTON_MASK[b]; wait(0.3f); }
static void letGo() { g_pad.buttons = 0; wait(0.4f); }
static std::wstring shown() { return std::wstring(g_view.name) + L"=" + g_view.value; }
static POINT fakeMouse = {100, 100};
static BOOL WINAPI fakeCursorPos(LPPOINT p) { *p = fakeMouse; return TRUE; }
static int cursorCount() { ShowCursor(TRUE); return ShowCursor(FALSE); }     // >= 0: sichtbar
static void put(const std::string& f, const char* s) { FILE* h; fopen_s(&h, f.c_str(), "wb"); fputs(s, h); fclose(h); }
static void busInfoTests() {
    std::string d = g_dir + "t_";
    put(d + "c1", "x\r\n[const]\r\ndoor_ManBackDoorFrontDoorCombined\r\n1\r\n"); put(d + "c0", "[const]\r\ndoor_ManBackDoorFrontDoorCombined\r\n0\r\n");
    put(d + "s", "{trigger:kw_m_enginestart}\r\n{end}\r\n"); put(d + "s2", "{trigger:kw_m_enginestart}\r\n{trigger:kw_m_engineshutdown}\r\n");
    put(d + "m2", "[animation]\r\ndoor_2\r\n"); put(d + "m3", "\tdoor_4 \r\n");
    put(d + "setra.bus", "[model]\r\nt_m2\r\n[script]\r\n1\r\nt_s\r\n[constfile]\r\n2\r\nt_weg\r\nt_c1\r\n");
    put(d + "gelenk.bus", "[model]\r\nt_m2\r\n[script]\r\n1\r\nt_s2\r\n[constfile]\r\n1\r\nt_c0\r\n[couple_back]\r\nt_hinten.bus\r\nfalse\r\n"); put(d + "hinten.bus", "[model]\r\nt_m3\r\n");
    BusInfo a = readBus(d + "setra.bus"), b = readBus(d + "gelenk.bus"), c = readBus(d + "gibtsnicht.bus");
    CHECK(a.combined && !a.third && a.keyStart && a.has("kw_m_enginestart") && !a.has("cp_kneeling_toggle"), "Busdatei: Setra erkannt"); CHECK(!b.combined && b.third && !b.keyStart, "Busdatei: Gelenkbus erkannt"); CHECK(!c.combined && c.third && !c.keyStart && c.has("egal"), "fehlende Datei: Standard");
    for (const char* f : {"c1", "c0", "s", "s2", "m2", "m3", "setra.bus", "gelenk.bus", "hinten.bus"}) remove((d + f).c_str());
    const std::string omsi = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\OMSI 2\\vehicles\\";      // nur wenn OMSI da ist
    for (const char* f : {"TH_Ueberlandbus\\S315UL_94_Automatik.bus", "TH_Ueberlandbus\\S317UL_Euro3.bus", "MAN_NL_NG\\MAN_EN92_main.bus", "MAN_NL_NG\\MAN_GN92_main.bus"}) if (!readLines(omsi + f).empty()) {
        BusInfo i = readBus(omsi + f); bool th = f[0] == 'T'; CHECK(i.combined == th && i.third == !!strstr(f, "GN92") && i.keyStart == th, "echter Bus %s (je Tuer %d, 3. Tuer %d, Zuendschluessel %d)", f, i.combined, i.third, i.keyStart); }
}
static void damageTests() {
    BusInfo old = g_doors.bus; g_doors.bus.triggers.clear(); bus["elec_failure_general"] = bus["engine_failure_general"] = bus["antrieb_failure_general"] = 0; reset(0); wait(0.2f);
    auto shownItem = [] { for (int i : availableItems(g_host, driverMenu())) if (driverMenu().items[i].name == std::wstring(L"Unfallschaden")) return true; return false; };
    CHECK(!shownItem() && !g_damage, "heiler Bus: kein Reparieren im Menue"); ui::g_wantRepair = true; wait(0.1f); CHECK(!wcsncmp(ui::g_hint, L"Kein", 4), "J ohne Schaden: nur ein Hinweis");
    bus["elec_failure_general"] = 1; wait(0.1f); CHECK(shownItem() && g_damage == DAMAGE_ELEC && wcsstr(ui::g_hint, L"Strom ausgefallen. Taste J"), "Strom weg: Meldung und Menuepunkt");
    hold(B_Y); for (int i = 0; i < 12 && shown().find(L"Unfallschaden") == std::wstring::npos; i++) { tapKeep(B_RIGHT, B_Y); }
    CHECK(shown().find(L"Unfallschaden") == 0, "im Schnellmenue erreichbar"); tapKeep(B_UP, B_Y); letGo(); CHECK(bus["elec_failure_general"] == 0 && !g_damage && !shownItem(), "Reparieren: Strom wieder da, Menuepunkt weg");
    bus["engine_failure_general"] = bus["antrieb_failure_general"] = 1; wait(0.1f); CHECK(g_damage == DAMAGE_ENGINE, "Motorschaden erkannt"); ui::g_wantRepair = true; wait(0.2f); CHECK(!g_damage && bus["engine_failure_general"] == 0, "J repariert");
    bus["elec_failure_general"] = 1; g_doors.bus.triggers = {"x"}; wait(0.1f); CHECK(!g_damage && !shownItem(), "Bus ohne Reparatur: nichts angeboten"); bus["elec_failure_general"] = 0; g_doors.bus = old; wait(0.1f);
}
static void cursorTests() {
    g_getCursorPos = fakeCursorPos; g_cfg.hideCursor = true; reset(0); g_pad.buttons = 0; wait(2.5f); int normal = cursorCount();
    CHECK(!g_cursorHidden, "Controller liegt nur da: Zeiger bleibt");
    g_pad.rx = 1; wait(3); CHECK(g_cursorHidden && cursorCount() == normal - 1, "RS bewegt Kamera: Zeiger weg und bleibt weg");
    g_pad.rx = 0; wait(5); CHECK(g_cursorHidden, "bleibt auch danach weg");
    fakeMouse.x += 2; wait(0.1f); CHECK(g_cursorHidden, "Zittern der Maus zaehlt nicht");
    fakeMouse.x += 20; wait(0.02f); CHECK(!g_cursorHidden && cursorCount() == normal, "Maus bewegt: Zeiger sofort da");
    g_pad.rt = 1; wait(1); CHECK(!g_cursorHidden, "kein Flackern bei Maus und Gas zugleich"); wait(1.5f); CHECK(g_cursorHidden, "nach 2 s ohne Maus wieder weg");
    mouseHook(HC_ACTION, WM_LBUTTONDOWN, 0); CHECK(!g_cursorHidden, "Mausklick holt ihn zurueck"); wait(2.5f);
    g_cfg.hideCursor = false; wait(0.1f); CHECK(!g_cursorHidden && cursorCount() == normal, "abgeschaltet: Zeiger immer da"); g_cfg.hideCursor = true;
    wait(0.1f); CHECK(g_cursorHidden, "wieder an"); g_pad = Pad(); wait(0.1f); CHECK(!g_cursorHidden && cursorCount() == normal, "Controller getrennt: Zeiger da"); reset(0);
}
static bool front(float v) { return bus["doorTarget_0"] == v && bus["doorTarget_1"] == v; }
static void newLayoutTests() {
    for (auto& n : g_varNames) bus[n] = 0;
    g_cfg = Config(); loadConfig(); CHECK(g_cfg.optimal, "Optimale Belegung ist von Haus aus an");
    reset(0); letGo(); g_doors = DoorState();
    tap(B_UP); wait(1.5f); CHECK(front(1) && bus["bremse_halte_sw"] == 1 && bus["doorTarget_23"] == 0, "hoch: 1. Tuer auf (beide Fluegel), Haltestellenbremse von selbst");
    tap(B_UP); wait(1.5f); CHECK(front(0) && bus["bremse_halte_sw"] == 0, "hoch: 1. Tuer zu, Haltestellenbremse wieder los");
    tap(B_RIGHT); wait(8); CHECK(bus["doorTarget_23"] == 1 && bus["doorTarget_45"] == 0 && front(0), "rechts: nur 2. Tuer auf und bleibt offen");
    tap(B_UP); wait(1.5f); CHECK(front(1) && bus["doorTarget_23"] == 1, "dazu 1. Tuer auf");
    tap(B_RIGHT); wait(4); CHECK(bus["doorTarget_23"] == 0 && front(1) && bus["bremse_halte_sw"] == 1, "rechts: 2. Tuer zu, 1. bleibt offen, Bremse bleibt");
    tap(B_LEFT); wait(4); CHECK(front(0) && bus["bremse_halte"] == 0, "links: alle zu, Bremse los");
    tap(B_LEFT); wait(8); CHECK(front(1) && bus["doorTarget_23"] == 1 && bus["doorTarget_45"] == 1, "links: alle Tueren auf und bleiben offen");
    tap(B_LEFT); wait(5); CHECK(front(0) && bus["doorTarget_23"] == 0 && bus["doorTarget_45"] == 0 && bus["bremse_halte"] == 0, "links: alle Tueren zu");
    tap(B_DOWN); wait(1); wait(5); CHECK(bus["doorTarget_23"] == 0 && bus["doorTarget_45"] == 1 && front(0), "runter: nur 3. Tuer auf und bleibt offen");
    tap(B_DOWN); wait(5); CHECK(bus["doorTarget_45"] == 0 && bus["bremse_halte"] == 0, "runter: 3. Tuer zu, Bremse los"); tap(B_RIGHT); wait(1); CHECK(bus["doorTarget_23"] == 1, "2. Tuer wieder auf");
    bus["bremse_halte_sw"] = 0; wait(5); CHECK(bus["doorTarget_23"] == 0 && !g_doors.rear[0], "Bremse von Hand geloest: hintere Tueren gehen zu");
    bus["bremse_halte_sw"] = 1; wait(0.5f); tap(B_UP); wait(1.5f); tap(B_UP); wait(1.5f); CHECK(front(0) && bus["bremse_halte_sw"] == 0, "auch eine von Hand angezogene Haltestellenbremse loest sich beim Schliessen");
    bus["bremse_halte_sw"] = 0; wait(1);
    auto speed = [](float kmh) { field<float>(veh, V_SPEED) = kmh / 3.6f; };
    speed(30); tap(B_LEFT); wait(1); CHECK(front(0) && bus["bremse_halte_sw"] == 0 && !wcscmp(g_view.hint, L"T\u00FCr: erst anhalten"), "waehrend der Fahrt bleiben die Tueren zu, mit Hinweis"); speed(0); wait(3); CHECK(front(0) && !*g_view.hint, "auch danach");
    speed(10); tap(B_UP); wait(3); CHECK(front(0) && bus["bremse_halte_sw"] == 0 && *g_view.hint, "beim Ausrollen vorgemerkt"); speed(0); wait(1.5f); CHECK(front(1) && bus["bremse_halte"] == 1 && !*g_view.hint, "im Stand geht sie auf"); tap(B_UP); wait(1.5f); CHECK(front(0) && bus["bremse_halte"] == 0, "und wieder zu");
    speed(10); tap(B_LEFT); wait(1); tap(B_LEFT); speed(0); wait(3); CHECK(front(0) && bus["doorTarget_23"] == 0 && bus["bremse_halte_sw"] == 0, "nochmal gedrueckt nimmt die Vormerkung zurueck");
    speed(10); tap(B_LEFT); wait(11); speed(0); wait(3); CHECK(front(0) && bus["doorTarget_23"] == 0, "Vormerkung verfaellt nach 10 s");
    bus["bremse_halte_sw"] = 1; wait(0.1f); bus["doorTarget_0"] = bus["doorTarget_1"] = 1; bus["bremse_halte_sw"] = 0; wait(0.5f); CHECK(bus["bremse_halte"] == 0, "Tuer offen, Bremse los"); tap(B_UP); wait(2); CHECK(front(0) && bus["bremse_halte_sw"] == 0, "schliessen geht trotzdem");
    tap(B_LEFT); wait(1.5f); tap(B_RIGHT); tap(B_DOWN); tap(B_UP); wait(5); CHECK(front(0) && bus["doorTarget_23"] == 0 && bus["doorTarget_45"] == 0 && bus["bremse_halte"] == 0, "alle auf, dann schnell einzeln zu: Bremse los");
    noPower = true; tap(B_UP); wait(3); CHECK(!wcscmp(g_view.hint, L"T\u00FCr geht nicht: Bus hat keinen Strom") && front(0) && bus["bremse_halte_sw"] == 0, "ohne Strom: Hinweis, Bremse zurueck"); noPower = false; wait(6); CHECK(front(0) && !*g_view.hint, "Hinweis verschwindet");
    {   // --- Drucklufttuer ohne Luft (z. B. O550 nach dem Laden)
        float eng = bus["engine_on"], rpm = bus["engine_n"]; auto hint = [](const wchar_t* t) { return wcsstr(g_view.hint, t) != nullptr; };
        bus["engine_on"] = bus["engine_n"] = 0; bus["bremse_p_Tank04"] = 182596; bus["door_0"] = bus["door_2"] = 0; wait(3); CHECK(!*g_view.hint, "wenig Luft, Tuer soll zu sein: kein Hinweis");
        tap(B_UP); wait(1); CHECK(front(1) && !*g_view.hint, "erst kurz abwarten"); wait(2); CHECK(hint(L"zu wenig Druckluft. Motor starten"), "Motor aus, keine Luft: Hinweis"); CHECK(front(1), "der Tuerbefehl bleibt stehen");
        wait(9); CHECK(!*g_view.hint, "Hinweis geht weg und kommt nicht dauernd"); bus["engine_on"] = 1; bus["engine_n"] = 600; wait(0.3f); CHECK(hint(L"noch zu wenig Druckluft. Im Leerlauf"), "Motor laeuft: neuer Hinweis"); wait(9);
        bus["bremse_p_Tank04"] = 450000; bus["door_0"] = 1; wait(3); CHECK(!*g_view.hint && front(1), "Druck da, Tuer offen: Ruhe");
        bus["bremse_p_Tank04"] = 182596; tap(B_UP); wait(3); CHECK(hint(L"Druckluft"), "offene Tuer schliesst ohne Luft nicht: auch Hinweis"); bus["door_0"] = 0; wait(9);
        bus["bremse_p_Tank04"] = 700000; tap(B_UP); wait(4); CHECK(!*g_view.hint, "genug Luft: kein Luft-Hinweis"); tap(B_UP); wait(3); CHECK(front(0), "Tuer wieder zu");
        bus["bremse_p_Tank04"] = 182596; bus["engine_on"] = 0; tap(B_UP); bus["door_0"] = 0.5f; wait(4); CHECK(!*g_view.hint, "Tuer bewegt sich: kein Hinweis"); tap(B_UP); wait(3);
        for (const char* n : {"bremse_p_Tank04", "door_0", "door_2"}) bus.erase(n); bus["engine_on"] = eng; bus["engine_n"] = rpm; wait(1);
    }
    // --- kurzer MAN: dritte Tuer nur im Skript
    g_doors.bus.third = false; tap(B_DOWN); wait(2); CHECK(bus["doorTarget_45"] == 0 && bus["bremse_halte_sw"] == 0, "ohne echte 3. Tuer macht runter nichts");
    tap(B_LEFT); wait(2); CHECK(front(1) && bus["doorTarget_23"] == 1 && bus["doorTarget_45"] == 0, "alle = 1 und 2"); tap(B_RIGHT); wait(4); tap(B_UP); wait(2); CHECK(front(0) && bus["bremse_halte"] == 0, "einzeln zu: Bremse los"); g_doors.bus.third = true;
    // --- Setra (Thueringer Wald): je Tuer eine Taste
    g_doors.bus.combined = true;
    tap(B_RIGHT); wait(6); CHECK(bus["doorTarget_23"] == 1 && front(0) && bus["bremse_halte_sw"] == 1, "Setra rechts: 2. Tuer auf und bleibt offen");
    tap(B_UP); wait(1.5f); CHECK(front(1) && bus["doorTarget_23"] == 1, "Setra hoch: 1. Tuer dazu");
    tap(B_RIGHT); wait(1.5f); CHECK(front(1) && bus["doorTarget_23"] == 0 && bus["bremse_halte_sw"] == 1, "Setra rechts: 2. zu, Bremse bleibt");
    tap(B_UP); wait(1.5f); CHECK(front(0) && bus["bremse_halte_sw"] == 0, "Setra hoch: 1. zu, Bremse los");
    tap(B_LEFT); wait(2); CHECK(front(1) && bus["doorTarget_23"] == 1, "Setra links: alle auf"); tap(B_LEFT); wait(2); CHECK(front(0) && bus["doorTarget_23"] == 0 && bus["bremse_halte_sw"] == 0, "Setra links: alle zu");
    g_doors.bus.combined = false;
    g_pad.buttons = BUTTON_MASK[B_B]; busFrame(); CHECK(busPrev["parking_brake_toggle"], "B: Feststellbremse"); letGo(); bus["bremse_feststell"] = 0;

    bus["lights_sw_blinker"] = 1; wait(0.1f); g_pad.buttons = BUTTON_MASK[B_LB]; busFrame(); CHECK(busPrev["blinker_off"] && !busPrev["blinker_left_set"], "LB bei linkem Blinker: aus"); letGo();
    g_pad.buttons = BUTTON_MASK[B_RB]; busFrame(); CHECK(busPrev["blinker_right_set"], "RB bei linkem Blinker: rechts"); letGo(); bus["lights_sw_blinker"] = 0;
    int mode = 0; mem<int*>(G_VIEW_MODE) = &mode; tap(B_R3); CHECK(std::string(g_cmdName) == "view_set_outside", "R3: von innen nach aussen"); mode = 2; tap(B_R3); CHECK(std::string(g_cmdName) == "view_set_driver", "R3: von aussen nach innen");
    g_pad.buttons = BUTTON_MASK[B_L3]; busFrame(); CHECK(busPrev["horn"], "L3: Hupe"); letGo();
    g_cmdCount = 0; for (Button b : {B_A}) { g_pad.buttons = BUTTON_MASK[b]; wait(0.1f); bool any = false; for (auto& p : busPrev) any |= p.second; CHECK(!any && !g_cmdCount, "%s ist frei", BUTTON_NAMES[b]); letGo(); }
    hold(B_Y); tap(B_UP); CHECK(bus["antrieb_getr_gangvorwahl"] == 1 || bus["antrieb_getr_gangvorwahl"] == 4, "Steuerkreuz im Schnellmenue schaltet den Gang"); CHECK(front(0), "und keine Tuer"); letGo();
    // --- Blinker: LB, LB, LB = an, aus, an
    for (int k = 0; k < 3; k++) { g_pad.buttons = BUTTON_MASK[B_LB]; busFrame(); bool on = k != 1; CHECK(busPrev["blinker_left_set"] == on && busPrev["blinker_off"] == !on, "LB zum %d. Mal: %s", k + 1, on ? "an" : "aus"); letGo(); bus["lights_sw_blinker"] = on; wait(0.1f); }
    bus["lights_sw_blinker"] = 0; wait(0.1f);
    // --- Bus mit fremden Skripten: kennt keine der Variablen
    auto keys = [](Button b) { std::string r; reset(0); g_pad.buttons = 0; for (int k = 0; k < 9; k++) step(0.01f); g_pad.buttons = BUTTON_MASK[b]; step(0.01f);
        for (size_t i = 0; i < g_triggers.size(); i++) { u8 x; AccessTrigger((unsigned short)i, &x); if (x) r += g_triggers[i] + " "; } g_pad.buttons = 0; for (int k = 0; k < 9; k++) step(0.01f); return r; };
    CHECK(keys(B_UP) == "bus_doorfront0 " && keys(B_RIGHT) == "bus_doorfront1 " && keys(B_DOWN) == "bus_dooraft ", "fremder Bus: Steuerkreuz drueckt die OMSI-Tuertasten");
    std::string l = keys(B_LEFT); CHECK(l.size() == 30 && l.find("front0") != l.npos && l.find("front1") != l.npos, "fremder Bus: links drueckt beide");
    g_lastVehicle = nullptr; step(0.01f);      // Buswechsel vergisst den gemerkten Blinker
    CHECK(keys(B_LB) == "blinker_left_set " && keys(B_LB) == "blinker_off " && keys(B_LB) == "blinker_left_set ", "fremder Bus: LB an, aus, an");
    wait(0.2f);
    // --- Einstellungsmenue
    g_pad.buttons = BUTTON_MASK[B_BACK]; wait(0.1f); g_pad.buttons |= BUTTON_MASK[B_START]; wait(0.1f); letGo();
    CHECK(g_settingsOpen && (int)g_view.rows.size() == SETTING_COUNT, "Ansicht + Menue oeffnet die Einstellungen");
    tap(B_A); CHECK(!g_cfg.optimal && !g_view.rows[0].on, "A schaltet um"); loadConfig(); CHECK(!g_cfg.optimal, "steht auch in der INI"); tap(B_A); loadConfig(); CHECK(g_cfg.optimal, "und wieder an");
    for (int i = 0; i < SETTING_COUNT; i++) { bool was = g_cfg.*SETTINGS[i].value; CHECK(g_settingsRow == i, "Zeile %d", i); tap(B_RIGHT); loadConfig(); CHECK(g_cfg.*SETTINGS[i].value != was, "%s gespeichert", SETTINGS[i].key); tap(B_LEFT); loadConfig(); CHECK(g_cfg.*SETTINGS[i].value == was, "%s zurueck", SETTINGS[i].key); tap(B_DOWN); }
    CHECK(front(0) && bus["bremse_halte_sw"] == 0, "Steuerkreuz schaltet dabei keine Tuer");
    g_pad.rt = 1; wait(0.1f); CHECK(field<float>(veh, V_THROTTLE) > 0.99f, "Gas geht bei offenen Einstellungen"); g_pad.rt = 0;
    tap(B_B); CHECK(!g_settingsOpen && g_view.rows.empty(), "B schliesst");
    g_cfg.buttons = false; g_pad.buttons = BUTTON_MASK[B_BACK] | BUTTON_MASK[B_START]; wait(0.1f); letGo(); CHECK(g_settingsOpen, "geht auch, wenn die Tasten abgeschaltet sind");
    g_pad.buttons = BUTTON_MASK[B_BACK] | BUTTON_MASK[B_START]; wait(0.1f); letGo(); CHECK(!g_settingsOpen, "nochmal gedrueckt schliesst"); g_cfg.buttons = true;
    g_cfg.steer.maxRate = -1; loadConfig(); CHECK(g_cfg.steer.maxRate == 0.5f && g_cfg.action[0][B_A] == "bus_doorfront0", "restliche INI ist unbeschaedigt");
    g_cfg.optimal = false;
}
static void menuTests() {
    for (auto& n : g_varNames) bus[n] = 0;
    bus.erase("cp_kneeling_sw");
    for (const Menu* m : {&driverMenu(), &passengerMenu()}) for (auto& it : m->items) for (auto& o : it.options) for (auto& r : o.reqs) {
        bool v = std::find(g_varNames.begin(), g_varNames.end(), r.var) != g_varNames.end();
        if (!strcmp(r.var, "schaden")) continue;
        DoorState ds; EngineState es; bool own = !strcmp(r.var, "motor") || !strcmp(r.var, "licht"); if ((!v && !own) || (triggerIndex(r.trigger) < 0 && !doorAction(g_host, ds, r.trigger, 0) && !engineAction(es, r.trigger)) || (r.altTrigger && triggerIndex(r.altTrigger) < 0)) CHECK(false, "fehlt in der .opl: %s / %s", r.var, r.trigger);
    }
    bus["antrieb_getr_gangvorwahl"] = 1;
    reset(0); g_pad.buttons = 0; wait(0.1f); g_cmdCount = 0;
    tap(B_X); CHECK(bus["bremse_halte_sw"] == 1 && g_view.alpha == 0, "X kurz = Haltestellenbremse, kein Menue");
    hold(B_Y); CHECK(g_view.alpha == 1 && shown() == L"Gangwahlschalter=N", "Y halten oeffnet das Menue beim Gang, zeigt N");
    tap(B_UP); wait(0.1f); CHECK(bus["antrieb_getr_gangvorwahl"] == 4 && shown() == L"Gangwahlschalter=D", "hoch = D");
    tap(B_UP); CHECK(bus["antrieb_getr_gangvorwahl"] == 4, "oben ist Schluss");
    tap(B_DOWN); tap(B_DOWN); CHECK(bus["antrieb_getr_gangvorwahl"] == 0, "zweimal runter = R");
    tap(B_LEFT); CHECK(shown() == L"Feststellbremse=Gel\u00F6st", "links = Feststellbremse"); tap(B_UP); CHECK(bus["bremse_feststell"] == 1, "hoch = angezogen");
    tap(B_LEFT); tap(B_UP); CHECK(bus["cp_wischer_intervall_sw"] == 1 && bus["cp_wischer_einaus_sw"] == 0, "Wischer Intervall");
    tap(B_UP); CHECK(bus["cp_wischer_einaus_sw"] == 1, "Wischer an");
    tap(B_DOWN); tap(B_DOWN); CHECK(bus["cp_wischer_einaus_sw"] == 0 && bus["cp_wischer_intervall_sw"] == 0, "Wischer aus");
    letGo(); CHECK(g_view.alpha == 0 && bus["bremse_halte_sw"] == 1, "Loslassen schliesst, Haltestellenbremse unveraendert");
    hold(B_Y); CHECK(shown().find(L"Gangwahlschalter") == 0, "startet wieder beim Gang");
    letGo(); bus["elec_busbar_main_sw"] = 0; bus["engine_on"] = bus["engine_n"] = 0; bus["antrieb_getr_gangvorwahl"] = 4; wait(0.1f);
    auto motor = [](Button b) { hold(B_Y); tap(B_RIGHT); if (b != B_COUNT) tap(b); std::wstring s = shown(); letGo(); return s; };
    for (bool key : {false, true}) {
        g_doors.bus.keyStart = key; const char* w = key ? "Setra" : "MAN"; auto power = [] { return bus["elec_busbar_main_sw"] > 0; };
        auto quiet = [] { return !busPrev["kw_m_enginestart"] && !busPrev["kw_m_engineshutdown"]; };
        bus["antrieb_getr_gangvorwahl"] = 4;
        CHECK(motor(B_COUNT) == L"Motor=Aus", "%s: Motor aus", w);
        CHECK(motor(B_UP) == L"Motor=Z\u00FCndung", "%s: ein Schritt = Zuendung", w); wait(3); CHECK(power() && bus["engine_on"] == 0 && quiet() && motor(B_COUNT) == L"Motor=Z\u00FCndung", "%s: Zuendung an, Motor steht", w);
        CHECK(motor(B_UP) == L"Motor=An", "%s: zweiter Schritt = An", w); wait(2.5f); CHECK(bus["engine_on"] == 1 && bus["antrieb_getr_gangvorwahl"] == 1 && quiet() && motor(B_COUNT) == L"Motor=An", "%s: Motor laeuft (von D automatisch auf N), Anlasser aus", w);
        motor(B_DOWN); wait(6); CHECK(bus["engine_on"] == 0 && bus["engine_n"] < 20 && power() && quiet() && motor(B_COUNT) == L"Motor=Z\u00FCndung", "%s: zurueck auf Zuendung, Motor bleibt aus", w);
        motor(B_DOWN); wait(2); CHECK(!power() && bus["engine_on"] == 0 && motor(B_COUNT) == L"Motor=Aus", "%s: ganz aus", w);
        hold(B_Y); tap(B_RIGHT); tap(B_UP); tap(B_UP); letGo(); wait(5); CHECK(bus["engine_on"] == 1, "%s: zweimal schnell hoch startet", w);
        hold(B_Y); tap(B_RIGHT); tap(B_DOWN); tap(B_DOWN); letGo(); wait(8); CHECK(bus["engine_on"] == 0 && !power(), "%s: zweimal schnell runter stellt alles ab", w);
        wait(21); CHECK(quiet() && g_engine.goal < 0, "%s: nichts bleibt haengen", w);
    }
    coldEngine = true; bus["antrieb_getr_gangvorwahl"] = 1; hold(B_Y); tap(B_RIGHT); tap(B_UP); tap(B_UP); letGo(); wait(6); CHECK(bus["engine_on"] == 1 && bus["engine_n"] == 600 && !busPrev["kw_m_enginestart"] && g_engine.goal < 0, "kalter Motor: Anlasser haelt, bis er rund laeuft");
    g_engine.goal = 2; g_engine.left = 20; g_engine.cranking = true; g_engine.steady = 0; wait(0.1f); bus["engine_on"] = 0; bus["engine_n"] = 60; wait(6); CHECK(bus["engine_on"] == 0 && g_engine.goal < 0 && !busPrev["kw_m_enginestart"], "doch abgestorben: kein heimlicher zweiter Versuch");
    g_host.trigger("motor_an"); wait(6); CHECK(bus["engine_on"] == 1 && g_engine.goal < 0, "naechster Versuch des Fahrers klappt");
    g_host.trigger("motor_aus"); wait(8); deadStarter = true; g_host.trigger("motor_an"); wait(15); CHECK(busPrev["kw_m_enginestart"], "Motor zuendet nicht: Anlasser dreht weiter"); wait(6); CHECK(!busPrev["kw_m_enginestart"] && g_engine.goal < 0 && bus["engine_on"] == 0, "nach 20 s hoert er auf"); deadStarter = false;
    coldEngine = false; g_host.trigger("motor_aus"); wait(8); CHECK(bus["engine_on"] == 0, "danach normal aus");
    bus["cp_licht_standlicht_sw"] = 1; wait(0.1f); float li; CHECK(g_host.var("licht", li) && li == 1, "Setra: Licht kommt vom Lichtschalter, nicht vom Zuendschluessel");
    bus.erase("cp_licht_standlicht_sw"); wait(0.1f); CHECK(!g_host.var("licht", li), "ohne Lichtschalter kein Licht-Eintrag");
    g_doors.bus.keyStart = false; bus["elec_busbar_main_sw"] = 1; bus["antrieb_getr_gangvorwahl"] = 1; wait(0.1f);
    g_doors.bus.triggers = {"cp_fahrerlicht_toggle"}; float kv = 1; CHECK(!g_host.has("cp_kneeling_toggle") && g_host.has("cp_fahrerlicht_toggle") && g_host.has("motor_an"), "nicht schaltbare Punkte fallen weg"); g_doors.bus.triggers.clear(); (void)kv;
    hold(B_Y); for (int i = 0; i < 3; i++) tap(B_RIGHT); CHECK(shown() == L"Licht=Aus", "Licht erreicht");
    tap(B_UP); CHECK(bus["cp_schluessel_rot"] == 0.5f, "Standlicht"); tap(B_UP); CHECK(bus["cp_schluessel_rot"] == 1, "Abblendlicht");
    tap(B_DOWN); CHECK(bus["cp_schluessel_rot"] == 0.5f, "zurueck auf Standlicht"); tap(B_DOWN); CHECK(bus["cp_schluessel_rot"] == 0, "Licht aus");
    g_pad.buttons |= BUTTON_MASK[B_RIGHT]; wait(1.5f); CHECK(shown() == L"Traktionskontrolle=An", "gedrueckt halten laeuft bis ans Ende"); letGo();
    for (Button b : {B_X, B_Y}) {
        hold(b); float before = field<float>(veh, V_CURVATURE);
        g_pad.rt = 1; g_pad.lx = 1; wait(0.3f);
        CHECK(g_view.alpha == 1 && field<float>(veh, V_THROTTLE) > 0.99f && field<float>(veh, V_CURVATURE) != before, "Gas und Lenkung gehen bei offenem Menue");
        g_pad.rt = 0; g_pad.lx = 0; g_pad.lt = 1; wait(0.1f);
        CHECK(g_view.alpha == 1 && field<float>(veh, V_BRAKE) > 0.99f && field<float>(veh, V_THROTTLE) == 0, "Bremse geht bei offenem Menue");
        g_pad.lt = 0; letGo();
    }
    hold(B_X); CHECK(shown() == L"Haltestellenbremse=An", "X halten = Fahrgast-Menue");
    tap(B_RIGHT); tap(B_UP); wait(0.8f); CHECK(front(1) && shown() == L"T\u00FCr 1=Auf", "Tuer 1 auf");
    for (int i = 0; i < 6; i++) tap(B_LEFT); CHECK(shown().find(L"Innenlicht oben") == 0, "Kneeling ausgeblendet, weil der Bus es nicht hat");
    letGo(); CHECK(g_cmdCount == 0, "Steuerkreuz loest im Menue nichts anderes aus");
    g_pad.buttons = 0; for (int i = 0; i < 5; i++) step(0.01f); g_pad.buttons = BUTTON_MASK[B_X]; for (int i = 0; i < 40; i++) step(0.01f); CHECK(g_view.alpha == 0, "Bus ohne bekannte Schalter: kein leeres Menue"); letGo();
}

int main() {
    char exe[MAX_PATH]; GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string d = exe; d.resize(d.find_last_of('\\') + 1); g_dir = d;
    u8* img = (u8*)VirtualAlloc(nullptr, 0x470000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    g_delta = (intptr_t)img - 0x400000;
    CHECK(!versionOk(), "falsche OMSI-Version wird abgelehnt");
    for (const Sig& s : SIGS) memcpy(&mem<u8>(s.addr), s.bytes, 12);
    CHECK(versionOk(), "passende Version wird erkannt");
    u8* f = &mem<u8>(F_PLAYER_VEHICLE); f[0] = 0xA1; *(void**)(f + 1) = &g_playerPtr; f[5] = 0xC3;
    jmp(F_GAME_COMMAND, fakeCommand);
    for (const GameCommand& c : COMMANDS) strcpy_s(&mem<char>(c.addr), 40, c.name);
    mem<void*>(G_VEHICLES) = list_; mem<void*>(G_PROGMAN) = pm;
    mem<u8*>(G_CAM_ACTIVE) = camA; mem<u8*>(G_CAM_TARGET) = camT;
    field<u8*>(veh, V_PARENT) = veh; field<u8*>(veh, V_TYPE) = type_; field<float>(type_, T_MAXCURVATURE) = 0.1f;
    for (int& l : g_latched) l = -1;
    InitializeCriticalSection(&g_viewLock);
    loadConfig(); loadTriggers(); g_active = true;
    CHECK(g_triggers.size() == 62, ".opl gelesen: %d Ereignisse", (int)g_triggers.size());
    for (auto& l : g_cfg.action) for (auto& a : l) {
        bool known = a.empty() || a == "blinker_links" || a == "blinker_rechts" || triggerIndex(a) >= 0;
        for (auto& c : COMMANDS) known |= a == c.name;
        if (!known) CHECK(false, "INI-Taste unbekannt: %s", a.c_str());
    }
    // --- Dezimaltrenner (OMSI uebernimmt sonst das deutsche Komma und lehnt Busse ab)
    mem<wchar_t>(G_DECIMAL) = L','; mem<u8>(F_LOCALE_CALL) = 0x12; installDecimalGuard();
    CHECK(mem<wchar_t>(G_DECIMAL) == L'.', "Komma beim Start wird zum Punkt");
    CHECK(!g_localePatched && mem<u8>(F_LOCALE_CALL) == 0x12, "fremde Programmstelle bleibt unberuehrt");
    memcpy(&mem<u8>(F_LOCALE_CALL), LOCALE_BYTES, 5); mem<u8>(F_LOCALE_CALL - 1) = 0x77; mem<u8>(F_LOCALE_CALL + 5) = 0x88; installDecimalGuard();
    CHECK(g_localePatched && !memcmp(&mem<u8>(F_LOCALE_CALL), LOCALE_OFF, 5) && mem<u8>(F_LOCALE_CALL - 1) == 0x77 && mem<u8>(F_LOCALE_CALL + 5) == 0x88, "Umstellung abgeschaltet, Nachbarn unveraendert");
    mem<wchar_t>(G_DECIMAL) = L','; decimalCheck(); CHECK(mem<wchar_t>(G_DECIMAL) == L'.', "Komma im Spiel wird zum Punkt");
    // --- Lenkung
    mem<u8>(G_AUTOCENTER) = 1; mem<u8>(G_CTRL_ENABLED) = 1; field<u8>(veh, V_CENTERING) = 1;
    reset(0); g_pad.lx = 1; step(0.01f);
    CHECK(curv() < 0.01f, "kein Sprung beim Einlenken (%.4f)", curv());
    run(0.5f); float a = curv(); CHECK(a > 0.15f && a < 0.26f, "nach 0,5 s erst %.0f %% Einschlag", a * 100);
    CHECK(!field<u8>(veh, V_CENTERING), "automatische Rueckstellung aus"); CHECK(!mem<u8>(G_CTRL_ENABLED), "OMSI-Controller aus");
    run(2); CHECK(curv() == 1.f, "voller Einschlag wird erreicht und begrenzt");
    reset(0); g_pad.lx = 0.5f; run(0.5f); CHECK(curv() > 0 && curv() < a * 0.5f, "halber Stick = langsamer (%.1f %%)", curv() * 100);
    reset(0); g_pad.lx = -1; run(1); g_pad.lx = 0; run(0.3f); float h = curv(); run(10);
    CHECK(h < -0.3f && curv() == h, "losgelassen im Stand: bleibt exakt stehen (%.3f)", curv());
    reset(50); field<float>(veh, V_CURVATURE) = 0.03f; run(1);
    CHECK(curv() < 0.3f && curv() > 0.27f, "losgelassen bei 50 km/h: nur leichte Bewegung in 1 s (30 -> %.1f %%)", curv() * 100);
    for (float kmh : {30.f, 50.f, 80.f}) { reset(kmh); g_pad.lx = 1; float t = 0, v = kmh / 3.6f;
        while (curv() * 0.1f * v * v < 2.5f && t < 9) { step(0.01f); t += 0.01f; }
        CHECK(t < 2.5f, "%.0f km/h: kraeftige Kurve (2,5 m/s2) nach %.2f s", kmh, t); }
    float r[2]; int i = 0; for (float dt : {1 / 20.f, 1 / 100.f}) { reset(20); g_pad.lx = 0.8f; run(1, dt); r[i++] = curv(); }
    CHECK(std::fabs(r[0] - r[1]) < 0.02f, "unabhaengig von der Bildrate (20 fps %.3f, 100 fps %.3f)", r[0], r[1]);
    reset(0); field<float>(veh, V_CURVATURE) = 0.01f; g_pad.lx = -1; run(0.1f); int stuck = 0; for (int k = 0; k < 60; k++) { float o = curv(); step(0.01f); stuck += curv() >= o; }
    CHECK(!stuck && curv() < 0, "Lenkrad laeuft ohne Halt durch die Mitte");
    reset(0); field<float>(veh, V_CURVATURE) = 0.05f; g_paused = true; g_pad.lx = 1; run(1); CHECK(curv() == 0.5f, "Pause: Lenkung steht"); g_paused = false;
    // --- Pedale
    auto thr = [] { return field<float>(veh, V_THROTTLE); }; auto brk = [] { return field<float>(veh, V_BRAKE); };
    reset(0); g_pad.rt = 0.25f; step(0.01f); CHECK(thr() > 0.05f && thr() < 0.25f, "leicht Gas = %.0f %%", thr() * 100);
    g_pad.rt = 1; g_pad.lt = 1; step(0.01f); CHECK(thr() == 1 && brk() == 1, "ganz gedrueckt = 100 %% Gas / Bremse");
    g_pad.rt = g_pad.lt = 0; step(0.01f); CHECK(thr() == 0 && brk() == 0 && !field<u8>(veh, V_GAS_HELD), "losgelassen = 0 %%");
    field<float>(veh, V_THROTTLE) = 0.4f; step(0.01f); CHECK(thr() == 0.4f, "Tastatur bleibt benutzbar");
    g_pad.rt = 1; step(0.01f); g_pad = Pad(); step(0.01f); CHECK(thr() == 0, "Controller getrennt: Gas geht auf 0");
    // --- Kamera
    reset(0); g_pad.rx = 1; run(1); CHECK(field<float>(camA, C_HDG) > 100 && field<float>(camA, C_HDG) == field<float>(camT, C_HDG), "Kamera dreht (%.0f Grad/s)", field<float>(camA, C_HDG));
    g_pad.rx = 0; run(0.5f); float hd = field<float>(camA, C_HDG); run(1); CHECK(field<float>(camA, C_HDG) == hd, "Kamera bleibt stehen");
    g_pad.ry = 1; run(5); CHECK(field<float>(camA, C_HGT) == 85, "Hochschauen begrenzt");
    // --- Tasten (alte Belegung aus der INI)
    g_cfg.optimal = false;
    auto trig = [](const char* n) { u8 x; AccessTrigger((unsigned short)triggerIndex(n), &x); return x != 0; };
    reset(0); run(0.1f); g_pad.buttons = BUTTON_MASK[B_A]; step(0.01f); CHECK(trig("bus_doorfront0"), "A = Tuer 1");
    g_pad.buttons = 0; step(0.01f); CHECK(!trig("bus_doorfront0"), "A losgelassen");
    g_pad.buttons = BUTTON_MASK[B_LB]; step(0.01f); CHECK(trig("blinker_left_set"), "LB = Blinker links"); g_pad.buttons = 0; run(0.1f);
    g_pad.buttons = BUTTON_MASK[B_LB]; step(0.01f); CHECK(trig("blinker_off") && !trig("blinker_left_set"), "LB nochmal = Blinker aus"); g_pad.buttons = 0; run(0.1f);
    g_cmdCount = 0; g_pad.buttons = BUTTON_MASK[B_BACK]; step(0.01f); g_pad.buttons = 0; step(0.01f);
    CHECK(g_cmdCount == 1 && !strcmp(g_cmdName, "view_toggle_viewpoint"), "Ansicht kurz = Kamerawechsel");
    g_pad.buttons = BUTTON_MASK[B_BACK]; step(0.01f); g_pad.buttons |= BUTTON_MASK[B_B]; step(0.01f); CHECK(trig("blinker_warn_toggle") && !trig("bus_doorfront1"), "Ansicht + B = Warnblinker");
    g_pad.buttons = 0; step(0.01f); CHECK(g_cmdCount == 1 && !trig("blinker_warn_toggle"), "danach kein ungewollter Kamerawechsel");
    menuTests();
    newLayoutTests();
    cursorTests(); damageTests();
    busInfoTests();
    // --- Robustheit
    g_playerPtr = nullptr; g_pad.lx = 1; step(0.01f); CHECK(g_active, "kein Fahrzeug: laeuft weiter");
    g_playerPtr = (u8*)0x10; g_lastVehicle = nullptr; safeStep(0.01f); CHECK(!g_active, "ungueltiger Zeiger: schaltet sich ab statt Absturz");
    printf("\n%s (%d Fehler)\n", fails ? "FEHLGESCHLAGEN" : "ALLE TESTS BESTANDEN", fails);
    return fails != 0;
}
