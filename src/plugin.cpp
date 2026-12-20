// OmsiBetterControl - Xbox-Controller-Plugin fuer OMSI 2 (Version 2.3.004, 32 Bit)
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include "steering.h"
#include "menu.h"
#include "doors.h"
#include "engine.h"
#include "overlay.h"
#include "mapfiles.h"

typedef unsigned char u8;

// ---------------------------------------------------------------- Adressen
// OMSI hat eine feste Ladeadresse (kein ASLR). g_delta ist nur im Test ungleich 0.
static intptr_t g_delta = 0;
template <class T> static T& mem(uintptr_t a) { return *reinterpret_cast<T*>(a + g_delta); }
template <class T> static T& field(u8* o, size_t off) { return *reinterpret_cast<T*>(o + off); }

enum : uintptr_t {
    G_VEHICLES = 0x861508,       // Liste aller Fahrzeuge
    G_CTRL_ENABLED = 0x861696,   // OMSI-eigene Gamecontroller aktiv
    G_MOUSE_STEER = 0x861697,    // Maussteuerung aktiv
    G_CAM_TARGET = 0x8616D4,     // gezeichnete (geglaettete) Kamera
    G_CAM_ACTIVE = 0x8616E0,     // ausgewaehlte Kamera
    G_AUTOCENTER = 0x86280D,     // Option "Lenkradzentrierung"
    G_PROGMAN = 0x862F28,
    G_VIEW_MODE = 0x8590CC,      // Zeiger auf die Ansicht: 0 Fahrer, 1 Fahrgast, 2 aussen, 3 Karte
    F_PLAYER_VEHICLE = 0x74A43C, // liefert das Spielerfahrzeug
    F_GAME_COMMAND = 0x706354,   // fuehrt Ansichts-Befehle aus
    G_DECIMAL = 0x85CDC6,        // Dezimaltrenner, mit dem OMSI Zahlen liest (muss ein Punkt sein)
    F_LOCALE_CALL = 0x5554EC,    // laedt bei WM_SETTINGCHANGE das Zahlenformat von Windows neu
    F_END_SCENE_CALL = 0x6FA82B, // "call device->EndScene" am Ende des fertigen 3D-Bildes
};
enum : size_t {
    V_SPEED = 0x1D4, V_AMPLIFY = 0x5D4, V_GAS_HELD = 0x5D5, V_CENTERING = 0x5D6,
    V_THROTTLE = 0x5DC, V_BRAKE = 0x5E0, V_AI = 0x624, V_TYPE = 0x710,
    V_CURVATURE = 0x73C, V_PARENT = 0x8C0, T_MAXCURVATURE = 0x50C, T_PATH = 0x4,
    C_HDG = 0x1C, C_HGT = 0x20, C_HDG_NORM = 0x304,
};

struct Sig { uintptr_t addr; u8 bytes[12]; };
static const Sig SIGS[] = {
    {0x74A43C, {0x55, 0x8B, 0xEC, 0x8B, 0x15, 0xF4, 0x95, 0x85, 0x00, 0x83, 0x3A, 0x00}},
    {0x706354, {0x55, 0x8B, 0xEC, 0x83, 0xC4, 0xF0, 0x53, 0x56, 0x57, 0x33, 0xDB, 0x89}},
    {0x693100, {0x55, 0x8B, 0xEC, 0x83, 0xC4, 0xE8, 0x53, 0x56, 0x57, 0x33, 0xC0, 0x89}},
    {0x7E6438, {0x55, 0x8B, 0xEC, 0x81, 0xC4, 0xF4, 0xFE, 0xFF, 0xFF, 0x53, 0x56, 0x57}},
};

// Befehlsnamen liegen als Delphi-Strings fertig in der Omsi.exe
struct GameCommand { const char* name; uintptr_t addr; };
static const GameCommand COMMANDS[] = {
    {"view_toggle_viewpoint", 0x707054},
    {"view_set_driver", 0x707170},
    {"view_set_outside", 0x7071AC},
    {"view_reset_direction", 0x707294},
    {"view_interiorcam_minus", 0x7072E0},
    {"view_interiorcam_plus", 0x707304},
};

// ---------------------------------------------------------------- Zustand
enum Button { B_A, B_B, B_X, B_Y, B_LB, B_RB, B_BACK, B_START, B_L3, B_R3, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_COUNT };
static const char* const BUTTON_NAMES[B_COUNT] = {"A", "B", "X", "Y", "LB", "RB", "Ansicht", "Menue", "L3", "R3", "Hoch", "Runter", "Links", "Rechts"};
static const WORD BUTTON_MASK[B_COUNT] = {0x1000, 0x2000, 0x4000, 0x8000, 0x100, 0x200, 0x20, 0x10, 0x40, 0x80, 1, 2, 4, 8};
static const char* const DEFAULT_ACTIONS[2][B_COUNT] = {
    {"bus_doorfront0", "bus_doorfront1", "bus_dooraft", "parking_brake_toggle", "blinker_links", "blinker_rechts",
     "view_toggle_viewpoint", "kw_m_enginestart", "horn", "view_reset_direction",
     "automatic_D", "automatic_R", "automatic_N", "kw_scheinwerfer_toggle"},
    {"cp_batterietrennschalter_toggle", "blinker_warn_toggle", "cp_licht_unterdeck_toggle", "cp_fahrerlicht_toggle",
     "kw_fernlicht_toggle", "kw_standlicht_toggle", "", "", "", "",
     "kw_wipermode_up", "cp_wischer_intervall_toggle", "view_interiorcam_minus", "view_interiorcam_plus"}};

// Feste Belegung fuer "Optimale Xbox-Belegung"; A ist noch frei
static const char* const OPTIMAL_ACTIONS[B_COUNT] = {
    "", "parking_brake_toggle", "bus_dooraft", "parking_brake_toggle", "blinker_links", "blinker_rechts", "fahrplan_auswahl", "fahrt_uebersicht", "horn", "kamera_innen_aussen",
    "tuer1", "tuer3", "tueren_alle", "tuer2"};

struct Config {
    SteerConfig steer;
    float gasDz = 0.03f, gasExp = 1.3f, brakeDz = 0.03f, brakeExp = 1.5f;
    float camYaw = 120, camPitch = 75, camDz = 0.15f, camExp = 2.0f;
    bool camInvertY = false, steering = true, pedals = true, camera = true, buttons = true, menu = true, disableOmsiCtrl = true, optimal = true, hideCursor = true;
    std::string action[2][B_COUNT];
    std::string keySelect = "U", keyTrip = "I", keyRepair = "J";
};

struct Pad { bool connected = false; float lx = 0, rx = 0, ry = 0, lt = 0, rt = 0; WORD buttons = 0; };

struct Setting { const wchar_t* name; const wchar_t* info; const char* section; const char* key; bool Config::*value; };
static const Setting SETTINGS[] = {
    {L"Optimale Xbox-Belegung", L"Steuerkreuz: T\u00FCren, B: Feststellbremse, LB/RB: Blinker, R3: Kamera, L3: Hupe", "Allgemein", "OptimaleBelegung", &Config::optimal},
    {L"Schnellmen\u00FC", L"Y halten: Fahrer, X halten: Fahrg\u00E4ste", "Allgemein", "Schnellmenue", &Config::menu},
    {L"Lenkung", L"Linker Stick dreht das Lenkrad", "Allgemein", "Lenkung", &Config::steering},
    {L"Gas und Bremse", L"RT und LT", "Allgemein", "Pedale", &Config::pedals},
    {L"Kamera", L"Rechter Stick bewegt die Kamera", "Allgemein", "Kamera", &Config::camera},
    {L"Kamera hoch/runter tauschen", L"Rechter Stick nach oben schaut nach unten", "Kamera", "HochRunterTauschen", &Config::camInvertY},
    {L"Mauszeiger ausblenden", L"Solange der Controller benutzt wird. Maus bewegen holt ihn zur\u00FCck", "Allgemein", "MauszeigerAusblenden", &Config::hideCursor},
    {L"Tasten", L"Alle Controller-Tasten (dieses Men\u00FC geht immer)", "Allgemein", "Tasten", &Config::buttons},
    {L"OMSI-Controllersteuerung abschalten", L"Aus nur, wenn du zus\u00E4tzlich ein Lenkrad in OMSI benutzt", "Allgemein", "OmsiControllerAbschalten", &Config::disableOmsiCtrl},
};
static const int SETTING_COUNT = sizeof SETTINGS / sizeof SETTINGS[0];

static Config g_cfg;
static bool g_settingsOpen = false, g_omsiCtrlOff = false;
static int g_settingsRow = 0;
static DoorState g_doors;
static EngineState g_engine;
static Pad g_pad;
static SteerState g_steer;
static float g_camVX = 0, g_camVY = 0;
static bool g_gasHeld = false, g_brakeHeld = false;
static u8* g_lastVehicle = nullptr;
static int g_damage = 0;
static bool g_paused = false, g_active = false;
static int g_blinkerGuess = 0;      // Ersatz, falls die Variable fehlt

static std::vector<std::string> g_triggers;   // Reihenfolge wie in der .opl
static std::vector<int> g_pulse;              // Restframes eines kurzen Tastendrucks
static std::vector<u8> g_held;
static std::vector<u8> g_menuHeld;            // vom Menue gehalten (z. B. Anlasser)
static std::vector<std::string> g_varNames;   // Reihenfolge wie in der .opl
static std::vector<float> g_varNew, g_varValue;   // NAN = der aktuelle Bus hat die Variable nicht
static WORD g_prevButtons = 0;
static int g_latched[B_COUNT];                // gehaltenes Ereignis pro Taste, -1 = keins
static bool g_backUsed = false, g_startUsed = false;
static MenuState g_menu;
static int g_menuButton = -1;                 // X oder Y, solange gehalten
static float g_menuTime = 0;
static bool g_menuUsed = false;
static CRITICAL_SECTION g_viewLock;           // Zeichnen kann in einem anderen Thread laufen
static MenuView g_view;
static bool g_overlayOk = true, g_overlayLogged = false;

static std::string g_dir;
static FILETIME g_iniTime = {};
static LARGE_INTEGER g_freq = {}, g_last = {};
static double g_iniTimer = 0, g_padTimer = 0;
static int g_padIndex = -1;

typedef DWORD(WINAPI* XInputGetState_t)(DWORD, XINPUT_STATE*);
static XInputGetState_t g_xinput = nullptr;

static void logf(const char* fmt, ...) {
    FILE* f = nullptr;
    if (fopen_s(&f, (g_dir + "OmsiBetterControl.log").c_str(), "a") || !f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d  ", t.wHour, t.wMinute, t.wSecond);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f);
    fclose(f);
}

// ---------------------------------------------------------------- Einstellungen
static std::string iniPath() { return g_dir + "OmsiBetterControl.ini"; }

static std::string iniStr(const char* sec, const char* key, const char* def) {
    char buf[256];
    GetPrivateProfileStringA(sec, key, def, buf, sizeof buf, iniPath().c_str());
    if (char* c = strchr(buf, ';')) *c = 0;
    std::string s = buf;
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    return s;
}
static float iniNum(const char* sec, const char* key, float def, float lo, float hi) {
    std::string s = iniStr(sec, key, "");
    for (char& c : s) if (c == ',') c = '.';
    char* end = nullptr;
    float v = strtof(s.c_str(), &end);
    if (end == s.c_str() || !(v == v)) return def;
    return clampf(v, lo, hi);
}
static bool iniBool(const char* sec, const char* key, bool def) { return iniNum(sec, key, def ? 1.f : 0.f, 0, 1) >= 0.5f; }

static void loadConfig() {
    Config c;
    SteerConfig& s = c.steer;
    s.deadzone = iniNum("Lenkung", "Totzone", s.deadzone, 0, 0.6f);
    s.maxRate = iniNum("Lenkung", "Geschwindigkeit", s.maxRate * 100, 5, 400) / 100;
    s.exponent = iniNum("Lenkung", "Kennlinie", s.exponent, 1, 5);
    s.halfSpeed = iniNum("Lenkung", "HalbesTempoBei", s.halfSpeed, 5, 500);
    s.minFactor = iniNum("Lenkung", "MindestAnteil", s.minFactor * 100, 2, 100) / 100;
    s.returnBoost = iniNum("Lenkung", "Zuruecklenken", s.returnBoost, 0.5f, 5);
    s.selfAlign = iniNum("Lenkung", "Ruecklauf", s.selfAlign * 100, 0, 200) / 100;
    c.gasDz = iniNum("Pedale", "GasTotzone", c.gasDz, 0, 0.6f);
    c.gasExp = iniNum("Pedale", "GasKennlinie", c.gasExp, 0.3f, 5);
    c.brakeDz = iniNum("Pedale", "BremseTotzone", c.brakeDz, 0, 0.6f);
    c.brakeExp = iniNum("Pedale", "BremseKennlinie", c.brakeExp, 0.3f, 5);
    c.camYaw = iniNum("Kamera", "TempoSeitlich", c.camYaw, 5, 720);
    c.camPitch = iniNum("Kamera", "TempoHochRunter", c.camPitch, 5, 720);
    c.camDz = iniNum("Kamera", "Totzone", c.camDz, 0, 0.6f);
    c.camExp = iniNum("Kamera", "Kennlinie", c.camExp, 1, 5);
    c.camInvertY = iniBool("Kamera", "HochRunterTauschen", c.camInvertY);
    c.steering = iniBool("Allgemein", "Lenkung", true);
    c.pedals = iniBool("Allgemein", "Pedale", true);
    c.camera = iniBool("Allgemein", "Kamera", true);
    c.buttons = iniBool("Allgemein", "Tasten", true);
    c.hideCursor = iniBool("Allgemein", "MauszeigerAusblenden", true);
    c.optimal = iniBool("Allgemein", "OptimaleBelegung", true);
    c.menu = iniBool("Allgemein", "Schnellmenue", true);
    c.disableOmsiCtrl = iniBool("Allgemein", "OmsiControllerAbschalten", true);
    for (int l = 0; l < 2; l++)
        for (int b = 0; b < B_COUNT; b++)
            c.action[l][b] = iniStr(l ? "TastenMitAnsicht" : "Tasten", BUTTON_NAMES[b], DEFAULT_ACTIONS[l][b]);
    c.keySelect = iniStr("Tastatur", "Fahrplanauswahl", "U");
    c.keyTrip = iniStr("Tastatur", "AktuelleFahrt", "I");
    c.keyRepair = iniStr("Tastatur", "Reparieren", "J");
    g_cfg = c;
}

static FILETIME iniTime() {
    WIN32_FILE_ATTRIBUTE_DATA d = {};
    GetFileAttributesExA(iniPath().c_str(), GetFileExInfoStandard, &d);
    return d.ftLastWriteTime;
}

static std::vector<std::string> oplSection(const char* section) {
    std::vector<std::string> r;
    FILE* f = nullptr;
    if (fopen_s(&f, (g_dir + "OmsiBetterControl.opl").c_str(), "r") || !f) return r;
    char line[256];
    int left = -2;                              // -2: suche Abschnitt, -1: Anzahl folgt
    while (left != 0 && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (left == -2) { if (!strcmp(line, section)) left = -1; }
        else if (left == -1) left = atoi(line);
        else { r.push_back(line); left--; }
    }
    fclose(f);
    return r;
}

static void loadTriggers() {
    g_triggers = oplSection("[triggers]");
    g_varNames = oplSection("[varlist]");
    g_pulse.assign(g_triggers.size(), 0);
    g_held.assign(g_triggers.size(), 0);
    g_menuHeld.assign(g_triggers.size(), 0);
    g_varNew.assign(g_varNames.size(), NAN);
    g_varValue = g_varNew;
}

static bool busVar(const char* name, float& v) {
    for (size_t i = 0; i < g_varNames.size(); i++)
        if (g_varNames[i] == name) { v = g_varValue[i]; return v == v; }
    return false;
}

static int triggerIndex(const std::string& n) {
    for (size_t i = 0; i < g_triggers.size(); i++) if (g_triggers[i] == n) return (int)i;
    return -1;
}

// ---------------------------------------------------------------- Aufrufe ins Spiel
// Delphi-"register"-Konvention: eax, edx, ecx; ebx/esi/edi/ebp bleiben erhalten.
static void* callDelphi(uintptr_t fn, void* a, uintptr_t d, uintptr_t c) {
    void* target = reinterpret_cast<void*>(fn + g_delta);
    void* result;
    __asm {
        mov eax, a
        mov edx, d
        mov ecx, c
        call target
        mov result, eax
    }
    return result;
}

static u8* playerVehicle() {
    void* list = mem<void*>(G_VEHICLES);
    if (!list) return nullptr;
    return (u8*)callDelphi(F_PLAYER_VEHICLE, list, 0, 0);
}

static bool gameCommand(const std::string& name) {
    if (name == "kamera_innen_aussen") {
        int* mode = mem<int*>(G_VIEW_MODE);
        return gameCommand(mode && *mode > 1 ? "view_set_driver" : "view_set_outside");
    }
    for (const GameCommand& c : COMMANDS) {
        if (name != c.name) continue;
        void* pm = mem<void*>(G_PROGMAN);
        if (pm && mem<void*>(G_VEHICLES) && !strcmp(&mem<char>(c.addr), c.name))
            callDelphi(F_GAME_COMMAND, pm, c.addr + g_delta, 1);
        return true;
    }
    return false;
}

static bool versionOk() {
    if (!g_delta) {
        u8* base = (u8*)GetModuleHandleA(nullptr);
        if (base != (u8*)0x400000) return false;
        auto* nt = (IMAGE_NT_HEADERS32*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        if (nt->OptionalHeader.SizeOfImage < 0x463000) return false;
    }
    for (const Sig& s : SIGS) if (memcmp(&mem<u8>(s.addr), s.bytes, sizeof s.bytes)) return false;
    return true;
}

// ---------------------------------------------------------------- Controller
static void readPad(double dt) {
    Pad p;
    XINPUT_STATE st = {};
    if (g_xinput) {
        if (g_padIndex >= 0) {
            if (g_xinput(g_padIndex, &st) == ERROR_SUCCESS) p.connected = true;
            else { logf("Controller getrennt"); g_padIndex = -1; g_padTimer = 0; }
        } else if ((g_padTimer -= dt) <= 0) {   // Suche ist langsam, daher nur alle 2 s
            g_padTimer = 2;
            for (DWORD i = 0; i < 4 && !p.connected; i++)
                if (g_xinput(i, &st) == ERROR_SUCCESS) {
                    g_padIndex = (int)i; p.connected = true;
                    logf("Controller gefunden (Nr. %lu)", i + 1);
                }
        }
    }
    if (p.connected) {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid == GetCurrentProcessId()) {     // im Hintergrund: alles losgelassen
            const XINPUT_GAMEPAD& g = st.Gamepad;
            p.lx = clampf(g.sThumbLX / 32767.f, -1, 1);
            p.rx = clampf(g.sThumbRX / 32767.f, -1, 1);
            p.ry = clampf(g.sThumbRY / 32767.f, -1, 1);
            p.lt = g.bLeftTrigger / 255.f;
            p.rt = g.bRightTrigger / 255.f;
            p.buttons = g.wButtons;
        }
    }
    g_pad = p;
}

// ---------------------------------------------------------------- Lenkung und Pedale
static void pedal(u8* v, size_t off, float value, bool& held) {
    if (value > 0) { field<float>(v, off) = value; held = true; }
    else if (held) { field<float>(v, off) = 0; held = false; }   // danach gilt wieder die Tastatur
}

// Neuer Bus: Tueren, Motor und Anmeldecode auslesen. Auch ohne Controller, die Fahrplanauswahl braucht es.
static u8* knowBus(u8* player) {
    u8* v = field<u8*>(player, V_PARENT);
    if (!v) v = player;
    if (v != g_lastVehicle) {
        g_lastVehicle = v; g_steer = SteerState(); g_gasHeld = g_brakeHeld = false; g_doors = DoorState(); g_engine = EngineState(); g_blinkerGuess = 0; g_damage = 0;
        logf("Spielerfahrzeug erkannt");
        u8* type = field<u8*>(v, V_TYPE);
        const char* path = type ? field<const char*>(type, T_PATH) : nullptr;      // "vehicles\...\x.bus", ab OMSI-Ordner
        if (path) {
            BusInfo b = g_doors.bus = readBus(g_dir + "..\\" + path);
            logf("%s: Tuertasten %s, 3. Tuer %s, Motor aus %s", path, b.combined ? "je Tuer" : "je Fluegel", b.third ? "ja" : "nein", b.keyStart ? "ueber Zuendschluessel" : "eigene Taste");
        }
    }
    return v;
}

static void drive(u8* player, float dt) {
    u8* v = knowBus(player);
    if (field<u8>(v, V_AI)) return;             // KI faehrt

    if (g_cfg.disableOmsiCtrl && mem<u8>(G_CTRL_ENABLED)) {
        mem<u8>(G_CTRL_ENABLED) = 0;
        g_omsiCtrlOff = true;
        logf("OMSI-eigene Controllersteuerung abgeschaltet (sonst doppelte Eingaben)");
    }

    if (!g_cfg.disableOmsiCtrl && g_omsiCtrlOff) { mem<u8>(G_CTRL_ENABLED) = 1; g_omsiCtrlOff = false; }

    if (g_cfg.pedals) {
        pedal(v, V_THROTTLE, pedalCurve(g_pad.rt, g_cfg.gasDz, g_cfg.gasExp), g_gasHeld);
        pedal(v, V_BRAKE, pedalCurve(g_pad.lt, g_cfg.brakeDz, g_cfg.brakeExp), g_brakeHeld);
        static bool flagged = false;
        if (g_gasHeld) { field<u8>(v, V_GAS_HELD) = 1; flagged = true; }   // verhindert das Abklingen
        else if (flagged) { field<u8>(v, V_GAS_HELD) = 0; flagged = false; }
    }

    u8* type = field<u8*>(v, V_TYPE);
    if (g_cfg.steering && type && !mem<u8>(G_MOUSE_STEER)) {
        float maxC = field<float>(type, T_MAXCURVATURE);
        if (maxC > 0.0005f && maxC < 10.f) {
            float stick = g_pad.lx;
            // Automatische Rueckstellung unterdruecken; die Taste "Lenkung neutral" bleibt nutzbar
            if (mem<u8>(G_AUTOCENTER) || applyDeadzone(stick, g_cfg.steer.deadzone) != 0)
                field<u8>(v, V_CENTERING) = 0;
            float pos = clampf(field<float>(v, V_CURVATURE) / maxC, -1, 1);
            float kmh = field<float>(v, V_SPEED) * 3.6f;
            if (pos == pos && kmh == kmh)
                field<float>(v, V_CURVATURE) = steerStep(g_cfg.steer, g_steer, stick, pos, kmh, dt) * maxC;
        }
    }
}

// ---------------------------------------------------------------- Kamera
static void camera(float dt) {
    float x = g_pad.rx, y = g_cfg.camInvertY ? -g_pad.ry : g_pad.ry;
    float len = std::sqrt(x * x + y * y), m = applyDeadzone(len, g_cfg.camDz);
    float scale = len > 0 ? std::pow(m, g_cfg.camExp) / len : 0;
    float k = 1 - std::exp(-dt / 0.06f);
    g_camVX += (x * scale * g_cfg.camYaw - g_camVX) * k;
    g_camVY += (y * scale * g_cfg.camPitch - g_camVY) * k;
    if (m == 0 && std::fabs(g_camVX) < 0.05f && std::fabs(g_camVY) < 0.05f) { g_camVX = g_camVY = 0; return; }

    u8* cam = mem<u8*>(G_CAM_ACTIVE);
    if (!cam) return;
    u8* shown = mem<u8*>(G_CAM_TARGET);
    if (shown == cam) shown = nullptr;

    float dh = g_camVX * dt;
    float rel = field<float>(cam, C_HDG) + dh - field<float>(cam, C_HDG_NORM);
    if (rel > 180) dh -= 360; else if (rel < -180) dh += 360;
    float hgt = field<float>(cam, C_HGT);
    float nh = hgt + g_camVY * dt;
    if (nh > 85 && g_camVY > 0) nh = hgt > 85 ? hgt : 85;
    if (nh < -85 && g_camVY < 0) nh = hgt < -85 ? hgt : -85;
    field<float>(cam, C_HDG) += dh;
    field<float>(cam, C_HGT) = nh;
    if (shown) { field<float>(shown, C_HDG) += dh; field<float>(shown, C_HGT) += nh - hgt; }
}

// ---------------------------------------------------------------- Tasten
static int press(const std::string& a);
static void pulse(const std::string& action) {
    int t = press(action);
    if (t >= 0) g_pulse[t] = 3;
}

static float speedKmh() { return g_lastVehicle ? std::fabs(field<float>(g_lastVehicle, V_SPEED)) * 3.6f : 0; }

// Unfallschaden: OMSI zaehlt jeden Rempler zusammen, ab einer zufaelligen Grenze faellt der Strom aus. Alle Schalter stehen dann weiter auf An.
enum { DAMAGE_ENGINE = 1, DAMAGE_ELEC = 2 };
static int damage() {
    float v; int d = 0;
    if (!g_doors.bus.has("malfunction_reset")) return 0;          // dieser Bus laesst sich nicht reparieren
    if (busVar("elec_failure_general", v) && v > 0.5f) d |= DAMAGE_ELEC;
    if (busVar("engine_failure_general", v) && v > 0.5f) d |= DAMAGE_ENGINE;
    if (busVar("antrieb_failure_general", v) && v > 0.5f) d |= DAMAGE_ENGINE;
    return d;
}
static void repair() {                      // dasselbe Ereignis wie bei der Reparatur in OMSI
    int t = triggerIndex("malfunction_reset");
    if (t >= 0) g_pulse[t] = 3;
}

struct Host : MenuHost {
    bool var(const char* n, float& v) override {
        if (!strcmp(n, "motor")) { v = (float)(g_engine.goal >= 0 ? g_engine.goal : engineNow(*this, g_doors.bus)); return v >= 0; }
        if (!strcmp(n, "licht")) return busVar("cp_licht_standlicht_sw", v) || (!g_doors.bus.keyStart && busVar("cp_schluessel_rot", v));
        if (!strcmp(n, "schaden")) return (v = (float)damage()) > 0;
        return busVar(n, v);
    }
    void trigger(const char* n) override {
        if (!strcmp(n, "reparieren")) { repair(); return; }
        if (doorAction(*this, g_doors, n, speedKmh()) || engineAction(g_engine, n)) return;
        int t = triggerIndex(n);
        if (t >= 0) g_pulse[t] = 3;
    }
    void hold(const char* n) override { int t = triggerIndex(n); if (t >= 0) g_menuHeld[t] = 1; }
    bool has(const char* n) override { return triggerIndex(n) < 0 || g_doors.bus.has(n); }      // eigene Befehle (tuer1, motor_an) gehen immer
};
static Host g_host;

#include "timetable.h"
#include "ttwindow.h"

static void damageStep() {
    static std::wstring text;                   // bleibt stehen, solange der Hinweis gezeigt wird
    int d = damage();
    if (d & ~g_damage) {
        text = d & DAMAGE_ELEC ? L"Unfallschaden: Strom ausgefallen." : L"Unfallschaden an Motor oder Getriebe.";
        if (ui::g_keyRepair.vk) text += L" Taste " + ibis::wide(g_cfg.keyRepair) + L" repariert ihn";
        else text += L" Y halten, dann Reparieren";
        ui::hint(text.c_str(), 12);
        logf("Unfallschaden:%s%s", d & DAMAGE_ELEC ? " Strom" : "", d & DAMAGE_ENGINE ? " Motor/Getriebe" : "");
    }
    if (g_damage && !d) { ui::hint(L"Bus repariert"); logf("Bus repariert"); }
    g_damage = d;
    if (ui::g_wantRepair) { ui::g_wantRepair = false; if (d) repair(); else ui::hint(L"Kein Unfallschaden am Bus", 3); }
}

static int press(const std::string& a) {        // Rueckgabe: zu haltendes Ereignis oder -1
    if (a == "fahrplan_auswahl") { ui::g_wantSelect = true; return -1; }
    if (a == "fahrt_uebersicht") { ui::g_wantTrip = true; return -1; }
    if (a.empty() || gameCommand(a) || doorAction(g_host, g_doors, a, speedKmh())) return -1;
    int side = a == "blinker_links" ? 1 : a == "blinker_rechts" ? 2 : 0;
    if (side) {                                 // gleiche Seite nochmal = Blinker aus
        float b;
        int cur = busVar("lights_sw_blinker", b) ? (int)(b + 0.5f) : g_blinkerGuess;
        bool off = cur == side;
        g_blinkerGuess = off ? 0 : side;
        int t = triggerIndex(off ? "blinker_off" : side == 1 ? "blinker_left_set" : "blinker_right_set");
        if (t >= 0) g_pulse[t] = 3;
        return -1;
    }
    int t = triggerIndex(a);
    if (t < 0) logf("Unbekanntes Ereignis in der INI: %s (in der .opl ergaenzen)", a.c_str());
    return t;
}

static const std::string& action(bool layer2, int b) {
    static const std::string none;
    static const std::vector<std::string> optimal(OPTIMAL_ACTIONS, OPTIMAL_ACTIONS + B_COUNT);
    if (g_cfg.optimal) return layer2 ? none : optimal[b];
    return g_cfg.action[layer2][b];
}

static void toggleSetting(const Setting& s) {
    bool on = g_cfg.*s.value = !(g_cfg.*s.value);
    if (!WritePrivateProfileStringA(s.section, s.key, on ? "1" : "0", iniPath().c_str()))
        logf("INI nicht beschreibbar (Fehler %lu) - %s gilt nur bis zum Beenden", GetLastError(), s.key);
}

// true: das Einstellungsmenue hat die Tasten in diesem Bild verbraucht
static bool settingsButtons(WORD now, WORD down) {
    const WORD both = BUTTON_MASK[B_BACK] | BUTTON_MASK[B_START];
    bool combo = (now & both) == both && (down & both);
    if (!g_settingsOpen) {
        if (!combo) return false;
        g_settingsOpen = true;
        g_menuButton = -1; g_menu = MenuState();
        for (int& l : g_latched) l = -1;
    } else if (combo || (down & BUTTON_MASK[B_B])) g_settingsOpen = false;
    else if (down & BUTTON_MASK[B_UP]) g_settingsRow = (g_settingsRow + SETTING_COUNT - 1) % SETTING_COUNT;
    else if (down & BUTTON_MASK[B_DOWN]) g_settingsRow = (g_settingsRow + 1) % SETTING_COUNT;
    else if (down & (BUTTON_MASK[B_A] | BUTTON_MASK[B_LEFT] | BUTTON_MASK[B_RIGHT])) toggleSetting(SETTINGS[g_settingsRow]);
    g_backUsed = g_startUsed = true;            // Loslassen von Ansicht und Menue soll nichts ausloesen
    return true;
}

static void buttons(bool inBus, float dt) {
    WORD now = g_cfg.buttons ? g_pad.buttons : 0, down = now & ~g_prevButtons, up = ~now & g_prevButtons;
    g_prevButtons = now;
    for (int& p : g_pulse) if (p > 0) p--;
    static WORD rawPrev = 0;                    // Einstellungen gehen auch bei abgeschalteten Tasten
    WORD raw = g_pad.buttons, rawDown = raw & ~rawPrev;
    rawPrev = raw;
    const WORD back = BUTTON_MASK[B_BACK], start = BUTTON_MASK[B_START];
    if (settingsButtons(raw, rawDown)) down = 0;
    else if (ui::pad(raw, rawDown, dt)) { down = 0; g_backUsed = g_startUsed = true; for (int& l : g_latched) l = -1; }
    if (down & back) g_backUsed = false;
    if (down & start) g_startUsed = false;

    // X/Y gehalten: Schnellmenue. Kurz angetippt: normale Tastenfunktion beim Loslassen.
    if (g_menuButton >= 0) {
        g_menuTime += dt;
        if (!(now & BUTTON_MASK[g_menuButton])) {
            if (!g_menuUsed && g_menuTime < 0.25f && g_pad.connected) pulse(action(false, g_menuButton));
            g_menuButton = -1;
            g_menu.open = false;
        }
    }
    if (g_cfg.menu && inBus && g_menuButton < 0 && !(now & back) && (down & (BUTTON_MASK[B_X] | BUTTON_MASK[B_Y]))) {
        g_menuButton = down & BUTTON_MASK[B_X] ? B_X : B_Y;
        g_menuTime = 0;
        g_menuUsed = false;
        menuOpen(g_host, g_menu, g_menuButton == B_Y ? driverMenu() : passengerMenu());
    }
    int dx = 0, dy = 0, heldX = 0;
    const WORD dpad = 0x0F;
    if (g_menuButton >= 0) {
        auto is = [](WORD w, Button b) { return (w & BUTTON_MASK[b]) ? 1 : 0; };
        dx = is(down, B_RIGHT) - is(down, B_LEFT);
        dy = is(down, B_DOWN) - is(down, B_UP);
        heldX = is(now, B_RIGHT) - is(now, B_LEFT);
        if (down & dpad) g_menuUsed = true;
    }

    for (int b = 0; b < B_COUNT; b++) {
        if (b == B_BACK || (b == B_START && g_cfg.optimal)) continue;
        bool forMenu = g_menuButton >= 0 && (b == g_menuButton || (BUTTON_MASK[b] & dpad));
        if ((down & BUTTON_MASK[b]) && !forMenu) {
            bool shift = (now & back) != 0;
            if (shift) g_backUsed = true;
            g_latched[b] = press(action(shift, b));
        }
        if (up & BUTTON_MASK[b]) g_latched[b] = -1;
    }
    // Ansicht-Taste: kurz gedrueckt = eigene Funktion, gehalten = zweite Ebene
    if ((up & back) && !g_backUsed && g_cfg.buttons && g_pad.connected) pulse(action(false, B_BACK));
    // Menue wirkt beim Loslassen, weil Ansicht und Menue zusammen die Einstellungen oeffnen
    if ((up & start) && !g_startUsed && g_cfg.optimal && g_pad.connected) { if (ui::g_trip) DestroyWindow(ui::g_trip); else pulse(action(false, B_START)); }

    for (u8& h : g_held) h = 0;
    for (int t : g_latched) if (t >= 0 && t < (int)g_held.size()) g_held[t] = 1;

    for (u8& h : g_menuHeld) h = 0;
    MenuView view;
    menuStep(g_host, g_menu, dx, dy, heldX, dt, view);
    if (inBus) { doorStep(g_host, g_doors, dt, speedKmh()); engineStep(g_host, g_engine, g_doors.bus, dt); }
    if (inBus && g_doors.hintTime > 0) view.hint = g_doors.hint;
    else if (inBus && ui::g_hintTime > 0) view.hint = ui::g_hint;
    if (g_settingsOpen) {
        for (const Setting& s : SETTINGS) view.rows.push_back({s.name, s.info, g_cfg.*s.value});
        view.row = g_settingsRow;
    }
    EnterCriticalSection(&g_viewLock);
    std::swap(g_view, view);
    LeaveCriticalSection(&g_viewLock);
}

// ---------------------------------------------------------------- Anzeige im Spielbild
static void drawView(IDirect3DDevice9* dev) {
    static MenuView view;
    EnterCriticalSection(&g_viewLock);
    view = g_view;
    LeaveCriticalSection(&g_viewLock);
    if (view.alpha <= 0 && view.rows.empty() && !*view.hint) return;
    overlay::render(dev, view);
    if (!g_overlayLogged) {
        g_overlayLogged = true;
        D3DVIEWPORT9 vp = {};
        dev->GetViewport(&vp);
        logf("Menue gezeichnet (%lu x %lu)", vp.Width, vp.Height);
    }
}
static int onDrawCrash(DWORD code) {
    g_overlayOk = false;
    logf("Fehler beim Zeichnen 0x%08lX - Anzeige abgeschaltet", code);
    return EXCEPTION_EXECUTE_HANDLER;
}
static void safeDraw(IDirect3DDevice9* dev) {
    __try { drawView(dev); } __except (onDrawCrash(GetExceptionCode())) {}
}
// Ersetzt den EndScene-Aufruf des fertigen Bildes
static HRESULT __stdcall endSceneHook(IDirect3DDevice9* dev) {
    if (g_active && g_overlayOk) {
        unsigned short old, quiet = 0x027F;     // Delphi laesst FPU-Ausnahmen zu, GDI+ vertraegt das nicht
        __asm { fnstcw old }
        __asm { fldcw quiet }
        safeDraw(dev);
        __asm { fnclex }
        __asm { fldcw old }
    }
    return dev->EndScene();
}

static const u8 END_SCENE_BYTES[6] = {0xFF, 0x90, 0xA8, 0x00, 0x00, 0x00};
static bool patchCode(uintptr_t addr, const u8* bytes, size_t n) {
    u8* p = &mem<u8>(addr);
    DWORD old;
    if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(p, bytes, n);
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return true;
}

// OMSI-Fehler: Aendert sich im laufenden Spiel eine Windows-Einstellung, uebernimmt OMSI das deutsche Komma
// und kann danach keine Busdatei mehr lesen ("there was an error in line ...", "it is invalid").
static const u8 LOCALE_BYTES[5] = {0xE8, 0x93, 0x44, 0xED, 0xFF}, LOCALE_OFF[5] = {0x90, 0x90, 0x90, 0x90, 0x90};
static bool g_localePatched = false;
static void decimalCheck() {
    wchar_t& c = mem<wchar_t>(G_DECIMAL);
    if (c == L'.') return;
    logf("Dezimaltrenner war '%c', wieder auf Punkt gestellt", c > 32 && c < 127 ? (char)c : '?');
    c = L'.';
}
static void installDecimalGuard() {
    decimalCheck();
    if (memcmp(&mem<u8>(F_LOCALE_CALL), LOCALE_BYTES, 5)) { logf("Zahlenformat-Schutz: Programmstelle ist veraendert, nur Pruefung je Bild"); return; }
    g_localePatched = patchCode(F_LOCALE_CALL, LOCALE_OFF, 5);
    logf(g_localePatched ? "Zahlenformat-Schutz bereit" : "Zahlenformat-Schutz: kein Zugriff, nur Pruefung je Bild");
}
static bool g_patched = false;
static void installOverlay() {
    u8* p = &mem<u8>(F_END_SCENE_CALL);
    if (memcmp(p, END_SCENE_BYTES, 6)) { logf("Anzeige nicht moeglich: Programmstelle ist veraendert"); return; }
    u8 call[6] = {0xE8, 0, 0, 0, 0, 0x90};
    *(int*)(call + 1) = (int)((u8*)&endSceneHook - (p + 5));
    g_patched = patchCode(F_END_SCENE_CALL, call, 6);
    logf(g_patched ? "Anzeige bereit" : "Anzeige nicht moeglich: kein Zugriff");
}

// ---------------------------------------------------------------- Mauszeiger
// OMSI selbst benutzt nur SetCursor. Der ShowCursor-Zaehler gehoert daher allein uns.
static BOOL(WINAPI* g_getCursorPos)(LPPOINT) = GetCursorPos;
static bool g_cursorHidden = false;
static POINT g_mousePos = {};
static float g_mouseIdle = 0;                   // Sekunden seit der letzten Mausbewegung
static HHOOK g_mouseHook = nullptr;

static void showMouse(bool show) {
    if (show != g_cursorHidden) return;
    ShowCursor(show);
    g_cursorHidden = !show;
}
static void mouseCheck(bool clicked) {
    POINT p;
    if (!g_getCursorPos(&p)) return;
    if (!clicked && std::abs(p.x - g_mousePos.x) + std::abs(p.y - g_mousePos.y) < 4) return;    // Zittern zaehlt nicht
    g_mousePos = p;
    g_mouseIdle = 0;
    showMouse(true);
}
// Laeuft auch in OMSI-Dialogen, waehrend das Spiel selbst steht
static LRESULT CALLBACK mouseHook(int code, WPARAM msg, LPARAM l) {
    if (code == HC_ACTION) mouseCheck(msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN || msg == WM_MOUSEWHEEL);
    return CallNextHookEx(nullptr, code, msg, l);
}
static void cursorStep(float dt) {
    if (!g_mouseHook) g_mouseHook = SetWindowsHookExA(WH_MOUSE, mouseHook, nullptr, GetCurrentThreadId());
    g_mouseIdle += dt;
    mouseCheck(false);
    bool used = g_pad.buttons || g_pad.lt > 0.05f || g_pad.rt > 0.05f || applyDeadzone(g_pad.lx, g_cfg.steer.deadzone) != 0
             || std::sqrt(g_pad.rx * g_pad.rx + g_pad.ry * g_pad.ry) > g_cfg.camDz;
    if (!g_cfg.hideCursor || !g_pad.connected) showMouse(true);
    else if (used && g_mouseIdle > 2) showMouse(false);
}

// ---------------------------------------------------------------- Ablauf pro Bild
#ifdef OBC_SELFTEST
static void selfTest(float dt);
#endif
static void step(float dt) {
    u8* v = playerVehicle();
#ifdef OBC_SELFTEST
    if (v && !g_paused) selfTest(dt);
#endif
    cursorStep(dt);
    g_varValue = g_varNew;                       // Werte des letzten Bildes uebernehmen
    std::fill(g_varNew.begin(), g_varNew.end(), NAN);
    buttons(v != nullptr && !g_paused, dt);
    if (v && !g_paused) knowBus(v);
    ui::g_keySelect = ui::parseKey(g_cfg.keySelect);
    ui::g_keyTrip = ui::parseKey(g_cfg.keyTrip);
    ui::g_keyRepair = ui::parseKey(g_cfg.keyRepair);
    ui::keyboard(v && !g_paused);
    if (v && !g_paused) damageStep();
    if (!g_paused || !v) ui::step(v, g_host, dt);
    if (!v) g_lastVehicle = nullptr;
    if (g_pad.connected) {
        if (v && !g_paused) drive(v, dt);
        if (g_cfg.camera) camera(dt);
    } else if (v && g_lastVehicle && (g_gasHeld || g_brakeHeld)) {
        drive(v, dt);                            // Verbindung verloren: Pedale loslassen
    }
}

static int onCrash(EXCEPTION_POINTERS* e) {
    g_active = false;
    showMouse(true);
    logf("Unerwarteter Fehler 0x%08lX an %p (Plugin ab %p) - Plugin schaltet sich ab", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress, (void*)ui::self());
#ifdef OBC_SELFTEST
    DWORD* sp = (DWORD*)e->ContextRecord->Esp;
    std::string st; char b[16]; for (int i = 0, n = 0; i < 400 && n < 24; i++) if (sp[i] > 0x401000 && sp[i] < 0x800000) { sprintf_s(b, " %lX", sp[i]); st += b; n++; }
    logf("eax %lX ebx %lX ecx %lX edx %lX esi %lX edi %lX Stapel%s", e->ContextRecord->Eax, e->ContextRecord->Ebx, e->ContextRecord->Ecx, e->ContextRecord->Edx, e->ContextRecord->Esi, e->ContextRecord->Edi, st.c_str());
#endif
    return EXCEPTION_EXECUTE_HANDLER;
}
static void safeStep(float dt) {
    __try { step(dt); } __except (onCrash(GetExceptionInformation())) {}
}

static void frame() {
    if (!g_active) return;
    LARGE_INTEGER n; QueryPerformanceCounter(&n);
    double dt = (double)(n.QuadPart - g_last.QuadPart) / g_freq.QuadPart;
    g_last = n;
    if ((g_iniTimer += dt) > 1) {                // INI-Aenderungen sofort uebernehmen
        g_iniTimer = 0;
        FILETIME t = iniTime();
        if (CompareFileTime(&t, &g_iniTime)) { g_iniTime = t; loadConfig(); logf("Einstellungen neu geladen"); }
    }
    decimalCheck();
    readPad(dt);
    safeStep(clampf((float)dt, 0.0001f, 0.1f));
}

// ---------------------------------------------------------------- OMSI-Schnittstelle (stdcall)
extern "C" {
void __stdcall PluginStart(void*) {
    DeleteFileA((g_dir + "OmsiBetterControl.log").c_str());
    InitializeCriticalSection(&g_viewLock);
    for (int& l : g_latched) l = -1;
    loadConfig(); g_iniTime = iniTime();
    loadTriggers();
    for (const char* n : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"}) {
        HMODULE m = LoadLibraryExA(n, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (m && (g_xinput = (XInputGetState_t)GetProcAddress(m, "XInputGetState"))) break;
    }
    QueryPerformanceFrequency(&g_freq); QueryPerformanceCounter(&g_last);
    g_active = versionOk();
    logf("OmsiBetterControl 2.1.2 gestartet, %d Ereignisse, XInput %s", (int)g_triggers.size(), g_xinput ? "ok" : "FEHLT");
    logf(g_active ? "OMSI-Version passt (2.3.004)" : "Diese OMSI-Version wird nicht unterstuetzt (noetig: 2.3.004) - Plugin bleibt inaktiv");
    if (g_active) { installOverlay(); installDecimalGuard(); }
}
void __stdcall PluginFinalize() {
    g_active = false;
    ui::shutdown();
    showMouse(true);
    if (g_mouseHook) { UnhookWindowsHookEx(g_mouseHook); g_mouseHook = nullptr; }
    if (g_patched) g_patched = !patchCode(F_END_SCENE_CALL, END_SCENE_BYTES, 6);
    if (g_localePatched) g_localePatched = !patchCode(F_LOCALE_CALL, LOCALE_BYTES, 5);
    logf("Beendet");
}

void __stdcall AccessSystemVariable(unsigned short i, float* value, u8* write) {
    *write = 0;
    if (i == 0) { g_paused = *value != 0; frame(); }   // "Pause": einmal pro Bild
}
void __stdcall AccessVariable(unsigned short i, float* value, u8* write) {
    *write = 0;
    if (i < g_varNew.size()) g_varNew[i] = *value;
}
void __stdcall AccessStringVariable(unsigned short, wchar_t*, u8* write) { *write = 0; }
void __stdcall AccessTrigger(unsigned short i, u8* active) {
    *active = g_active && i < g_held.size() && (g_held[i] || g_menuHeld[i] || g_pulse[i] > 0);
}
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        char p[MAX_PATH];
        GetModuleFileNameA(h, p, MAX_PATH);
        g_dir = p;
        g_dir.resize(g_dir.find_last_of('\\') + 1);
    }
    return TRUE;
}
