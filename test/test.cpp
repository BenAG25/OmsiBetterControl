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
    loadConfig(); loadTriggers(); g_active = true;
    CHECK(g_triggers.size() == 42 && g_triggers.back() == "kw_s_R", ".opl gelesen: %d Ereignisse", (int)g_triggers.size());
    for (auto& l : g_cfg.action) for (auto& a : l) {
        bool known = a.empty() || a == "blinker_links" || a == "blinker_rechts" || triggerIndex(a) >= 0;
        for (auto& c : COMMANDS) known |= a == c.name;
        if (!known) CHECK(false, "INI-Taste unbekannt: %s", a.c_str());
    }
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
    // --- Tasten
    auto trig = [](const char* n) { u8 x; AccessTrigger((unsigned short)triggerIndex(n), &x); return x != 0; };
    reset(0); run(0.1f); g_pad.buttons = BUTTON_MASK[B_A]; step(0.01f); CHECK(trig("bus_doorfront0"), "A = Tuer 1");
    g_pad.buttons = 0; step(0.01f); CHECK(!trig("bus_doorfront0"), "A losgelassen");
    g_pad.buttons = BUTTON_MASK[B_LB]; step(0.01f); CHECK(trig("blinker_left_set"), "LB = Blinker links"); g_pad.buttons = 0; run(0.1f);
    g_pad.buttons = BUTTON_MASK[B_LB]; step(0.01f); CHECK(trig("blinker_off") && !trig("blinker_left_set"), "LB nochmal = Blinker aus"); g_pad.buttons = 0; run(0.1f);
    g_cmdCount = 0; g_pad.buttons = BUTTON_MASK[B_BACK]; step(0.01f); g_pad.buttons = 0; step(0.01f);
    CHECK(g_cmdCount == 1 && !strcmp(g_cmdName, "view_toggle_viewpoint"), "Ansicht kurz = Kamerawechsel");
    g_pad.buttons = BUTTON_MASK[B_BACK]; step(0.01f); g_pad.buttons |= BUTTON_MASK[B_B]; step(0.01f); CHECK(trig("blinker_warn_toggle") && !trig("bus_doorfront1"), "Ansicht + B = Warnblinker");
    g_pad.buttons = 0; step(0.01f); CHECK(g_cmdCount == 1 && !trig("blinker_warn_toggle"), "danach kein ungewollter Kamerawechsel");
    // --- Robustheit
    g_playerPtr = nullptr; g_pad.lx = 1; step(0.01f); CHECK(g_active, "kein Fahrzeug: laeuft weiter");
    g_playerPtr = (u8*)0x10; g_lastVehicle = nullptr; safeStep(0.01f); CHECK(!g_active, "ungueltiger Zeiger: schaltet sich ab statt Absturz");
    printf("\n%s (%d Fehler)\n", fails ? "FEHLGESCHLAGEN" : "ALLE TESTS BESTANDEN", fails);
    return fails != 0;
}
