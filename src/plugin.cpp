// OmsiBetterControl - Xbox-Controller-Plugin fuer OMSI 2 (Version 2.3.004, 32 Bit)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>
#include "steering.h"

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
    F_PLAYER_VEHICLE = 0x74A43C, // liefert das Spielerfahrzeug
    F_GAME_COMMAND = 0x706354,   // fuehrt Ansichts-Befehle aus
};
enum : size_t {
    V_SPEED = 0x1D4, V_AMPLIFY = 0x5D4, V_GAS_HELD = 0x5D5, V_CENTERING = 0x5D6,
    V_THROTTLE = 0x5DC, V_BRAKE = 0x5E0, V_AI = 0x624, V_TYPE = 0x710,
    V_CURVATURE = 0x73C, V_PARENT = 0x8C0, T_MAXCURVATURE = 0x50C,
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

struct Config {
    SteerConfig steer;
    float gasDz = 0.03f, gasExp = 1.3f, brakeDz = 0.03f, brakeExp = 1.5f;
    float camYaw = 120, camPitch = 75, camDz = 0.15f, camExp = 2.0f;
    bool camInvertY = false, steering = true, pedals = true, camera = true, buttons = true, disableOmsiCtrl = true;
    std::string action[2][B_COUNT];
};

struct Pad { bool connected = false; float lx = 0, rx = 0, ry = 0, lt = 0, rt = 0; WORD buttons = 0; };

static Config g_cfg;
static Pad g_pad;
static SteerState g_steer;
static float g_camVX = 0, g_camVY = 0;
static bool g_gasHeld = false, g_brakeHeld = false;
static u8* g_lastVehicle = nullptr;
static bool g_paused = false, g_active = false;
static float g_blinker = -1;        // lights_sw_blinker, -1 = Bus kennt die Variable nicht
static int g_blinkerGuess = 0;      // Ersatz, falls die Variable fehlt

static std::vector<std::string> g_triggers;   // Reihenfolge wie in der .opl
static std::vector<int> g_pulse;              // Restframes eines kurzen Tastendrucks
static std::vector<u8> g_held;
static WORD g_prevButtons = 0;
static int g_latched[B_COUNT];                // gehaltenes Ereignis pro Taste, -1 = keins
static bool g_backUsed = false;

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
    c.disableOmsiCtrl = iniBool("Allgemein", "OmsiControllerAbschalten", true);
    for (int l = 0; l < 2; l++)
        for (int b = 0; b < B_COUNT; b++)
            c.action[l][b] = iniStr(l ? "TastenMitAnsicht" : "Tasten", BUTTON_NAMES[b], DEFAULT_ACTIONS[l][b]);
    g_cfg = c;
}

static FILETIME iniTime() {
    WIN32_FILE_ATTRIBUTE_DATA d = {};
    GetFileAttributesExA(iniPath().c_str(), GetFileExInfoStandard, &d);
    return d.ftLastWriteTime;
}

static void loadTriggers() {
    g_triggers.clear();
    FILE* f = nullptr;
    if (!fopen_s(&f, (g_dir + "OmsiBetterControl.opl").c_str(), "r") && f) {
        char line[256];
        int left = -2;                      // -2: suche Abschnitt, -1: Anzahl folgt
        while (left != 0 && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (left == -2) { if (!strcmp(line, "[triggers]")) left = -1; }
            else if (left == -1) left = atoi(line);
            else { g_triggers.push_back(line); left--; }
        }
        fclose(f);
    }
    g_pulse.assign(g_triggers.size(), 0);
    g_held.assign(g_triggers.size(), 0);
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

static void drive(u8* player, float dt) {
    u8* v = field<u8*>(player, V_PARENT);
    if (!v) v = player;
    if (v != g_lastVehicle) {
        g_lastVehicle = v; g_steer = SteerState(); g_gasHeld = g_brakeHeld = false;
        logf("Spielerfahrzeug erkannt");
    }
    if (field<u8>(v, V_AI)) return;             // KI faehrt

    if (g_cfg.disableOmsiCtrl && mem<u8>(G_CTRL_ENABLED)) {
        mem<u8>(G_CTRL_ENABLED) = 0;
        logf("OMSI-eigene Controllersteuerung abgeschaltet (sonst doppelte Eingaben)");
    }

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
static int press(const std::string& a) {        // Rueckgabe: zu haltendes Ereignis oder -1
    if (a.empty() || gameCommand(a)) return -1;
    int side = a == "blinker_links" ? 1 : a == "blinker_rechts" ? 2 : 0;
    if (side) {                                 // gleiche Seite nochmal = Blinker aus
        int cur = g_blinker >= 0 ? (int)(g_blinker + 0.5f) : g_blinkerGuess;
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

static void buttons() {
    WORD now = g_cfg.buttons ? g_pad.buttons : 0, down = now & ~g_prevButtons, up = ~now & g_prevButtons;
    g_prevButtons = now;
    for (int& p : g_pulse) if (p > 0) p--;
    const WORD back = BUTTON_MASK[B_BACK];
    if (down & back) g_backUsed = false;
    for (int b = 0; b < B_COUNT; b++) {
        if (b == B_BACK) continue;
        if (down & BUTTON_MASK[b]) {
            bool shift = (now & back) != 0;
            if (shift) g_backUsed = true;
            g_latched[b] = press(g_cfg.action[shift][b]);
        }
        if (up & BUTTON_MASK[b]) g_latched[b] = -1;
    }
    // Ansicht-Taste: kurz gedrueckt = eigene Funktion, gehalten = zweite Ebene
    if ((up & back) && !g_backUsed && g_cfg.buttons && g_pad.connected) {
        int t = press(g_cfg.action[0][B_BACK]);
        if (t >= 0) g_pulse[t] = 3;
    }
    for (u8& h : g_held) h = 0;
    for (int t : g_latched) if (t >= 0 && t < (int)g_held.size()) g_held[t] = 1;
}

// ---------------------------------------------------------------- Ablauf pro Bild
static void step(float dt) {
    u8* v = playerVehicle();
    buttons();
    if (!v) g_lastVehicle = nullptr;
    if (g_pad.connected) {
        if (v && !g_paused) drive(v, dt);
        if (g_cfg.camera) camera(dt);
    } else if (v && g_lastVehicle && (g_gasHeld || g_brakeHeld)) {
        drive(v, dt);                            // Verbindung verloren: Pedale loslassen
    }
    g_blinker = -1;                              // wird gleich von AccessVariable neu gesetzt
}

static int onCrash(DWORD code) {
    g_active = false;
    logf("Unerwarteter Fehler 0x%08lX - Plugin schaltet sich ab", code);
    return EXCEPTION_EXECUTE_HANDLER;
}
static void safeStep(float dt) {
    __try { step(dt); } __except (onCrash(GetExceptionCode())) {}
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
    readPad(dt);
    safeStep(clampf((float)dt, 0.0001f, 0.1f));
}

// ---------------------------------------------------------------- OMSI-Schnittstelle (stdcall)
extern "C" {
void __stdcall PluginStart(void*) {
    DeleteFileA((g_dir + "OmsiBetterControl.log").c_str());
    for (int& l : g_latched) l = -1;
    loadConfig(); g_iniTime = iniTime();
    loadTriggers();
    for (const char* n : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"}) {
        HMODULE m = LoadLibraryExA(n, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (m && (g_xinput = (XInputGetState_t)GetProcAddress(m, "XInputGetState"))) break;
    }
    QueryPerformanceFrequency(&g_freq); QueryPerformanceCounter(&g_last);
    g_active = versionOk();
    logf("OmsiBetterControl 1.1 gestartet, %d Ereignisse, XInput %s", (int)g_triggers.size(), g_xinput ? "ok" : "FEHLT");
    logf(g_active ? "OMSI-Version passt (2.3.004)" : "Diese OMSI-Version wird nicht unterstuetzt (noetig: 2.3.004) - Plugin bleibt inaktiv");
}
void __stdcall PluginFinalize() { g_active = false; logf("Beendet"); }

void __stdcall AccessSystemVariable(unsigned short i, float* value, u8* write) {
    *write = 0;
    if (i == 0) { g_paused = *value != 0; frame(); }   // "Pause": einmal pro Bild
}
void __stdcall AccessVariable(unsigned short i, float* value, u8* write) {
    *write = 0;
    if (i == 0) g_blinker = *value;
}
void __stdcall AccessStringVariable(unsigned short, wchar_t*, u8* write) { *write = 0; }
void __stdcall AccessTrigger(unsigned short i, u8* active) {
    *active = g_active && i < g_held.size() && (g_held[i] || g_pulse[i] > 0);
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
