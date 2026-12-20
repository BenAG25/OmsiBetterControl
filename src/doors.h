// Tueren als Ganzes schalten. Es gibt zwei Arten von Bussen:
// - normal: Tuertaste 1 und 2 sind die zwei Fluegel der Vordertuer. Hintere Tueren oeffnen bei angezogener
//   Haltestellenbremse auf Tuerwunsch und schliessen ohne Wunsch nach etwa 3 s.
// - "combined" (z. B. Setra im Thueringer Wald): Taste 1 = ganze Vordertuer, Taste 2 = hintere Tuer.
// Die Haltestellenbremse zieht die Mod vorher an und loest sie, sobald alles zu ist.
#pragma once
#include <cmath>
#include <cstring>
#include "menu.h"
#include "businfo.h"

struct DoorState {
    BusInfo bus;
    int front = -1, mid = -1;               // gewuenschter Zustand, -1 = nichts zu tun (mid nur bei "combined")
    bool rear[2] = {false, false};          // normale Busse: 2. und 3. Tuer offen halten
    bool release = false;                   // Haltestellenbremse loesen, sobald alles zu ist
    bool brakeSeen = false;
    float wait = 0, left = 0, again = 0;
    float rolling = 0;                      // so lange noch auf den Stillstand warten
    float dead = 0, hintTime = 0;
    float stuck = 0;                        // so lange bewegt sich eine Tuer trotz Befehl nicht
    int airTold = 0;                        // Luft-Hinweis schon gezeigt: 1 = Motor war aus, 2 = Motor lief
    const wchar_t* hint = L"";
    void stopAll() { front = mid = -1; rear[0] = rear[1] = false; rolling = 0; }
};

inline bool isOn(MenuHost& h, const char* var) { float v; return h.var(var, v) && v > 0.5f; }

// name: tuer1, tuer2, tuer3 oder tueren_alle, wahlweise mit _auf / _zu. false: kein Tuerbefehl
inline bool doorAction(MenuHost& h, DoorState& s, const std::string& name, float kmh) {
    std::string n = name;
    int want = -1;
    auto cut = [&](const char* end, int w) { size_t l = strlen(end); if (n.size() > l && !n.compare(n.size() - l, l, end)) { n.resize(n.size() - l); want = w; } };
    cut("_auf", 1); cut("_zu", 0);
    bool d1 = n == "tuer1", d2 = n == "tuer2", d3 = n == "tuer3", all = n == "tueren_alle";
    if (!d1 && !d2 && !d3 && !all) return false;

    float v;
    if (!h.var("doorTarget_0", v)) {                    // Bus mit eigenen Skripten: einfach die OMSI-Tuertasten druecken
        if (kmh > 3) return true;
        if (d1 || all) h.trigger("bus_doorfront0");
        if (d2 || all) h.trigger("bus_doorfront1");
        if (d3) h.trigger("bus_dooraft");
        return true;
    }
    bool has2 = h.var("doorTarget_23", v), has3 = s.bus.third && h.var("doorTarget_45", v);
    if ((d2 && !has2) || (d3 && !has3)) return true;    // diese Tuer hat der Bus nicht

    bool w0 = isOn(h, "doorTarget_0"), w1 = s.bus.combined ? w0 : isOn(h, "doorTarget_1"), t2 = isOn(h, "doorTarget_23");
    bool open1 = s.front >= 0 ? s.front == 1 : w0 || w1;
    bool open2 = s.mid >= 0 ? s.mid == 1 : s.rear[0] || t2;
    bool open3 = s.rear[1] || (has3 && isOn(h, "doorTarget_45"));
    if (want < 0) want = !(d1 ? open1 : d2 ? open2 : d3 ? open3 : open1 || open2 || open3);
    bool on = want == 1;
    if (on && kmh > 15) { s.hint = L"T\u00FCr: erst anhalten"; s.hintTime = 2; return true; }

    if (d1 || all) { s.front = w0 != on || w1 != on ? want : -1; open1 = on; }
    if (d2 || all) {
        if (s.bus.combined) s.mid = has2 && t2 != on ? want : -1; else s.rear[0] = on && has2;
        open2 = on;
    } else if (!s.bus.combined) open2 = s.rear[0];      // schliesst ohne Wunsch von selbst
    if (d3 || all) s.rear[1] = on && has3;
    s.left = 6; s.wait = s.dead = 0; s.rolling = on ? 10.f : 0;
    s.brakeSeen = false;
    s.release = !open1 && !open2 && !s.rear[1];
    return true;
}

// Drucklufttueren: Befehl ist da, aber ohne Druck bewegt sich nichts. Nur ein Hinweis, der Bus bleibt wie er ist
inline void airStep(MenuHost& h, DoorState& s, float dt) {
    auto still = [&](const char* target, const char* door) { float t, d; return h.var(target, t) && h.var(door, d) && std::fabs((t > 0.5f) - d) > 0.98f; };
    float p;
    bool low = h.var("bremse_p_Tank04", p) && p < 400000 && (still("doorTarget_0", "door_0") || still("doorTarget_23", "door_2"));
    if (!low) { s.stuck = 0; s.airTold = 0; return; }
    int engine = isOn(h, "engine_on") ? 2 : 1;
    if ((s.stuck += dt) < 1.5f || s.hintTime > 0 || s.airTold == engine) return;
    s.hint = engine == 2 ? L"T\u00FCr: noch zu wenig Druckluft. Im Leerlauf etwas Gas geben" : L"T\u00FCr geht nicht: zu wenig Druckluft. Motor starten und laufen lassen";
    s.hintTime = 8; s.airTold = engine;
}

inline void doorStep(MenuHost& h, DoorState& s, float dt, float kmh) {
    float v;
    bool hasBrake = h.var("bremse_halte_sw", v), brake = hasBrake && v > 0.5f, moving = kmh > 2;
    bool ready = !hasBrake || !h.var("bremse_halte", v) || v > 0.5f;        // greift erst im Stand und nur mit Bordstrom
    auto opening = [&] { return s.front == 1 || s.mid == 1 || s.rear[0] || s.rear[1]; };
    s.hintTime -= dt;
    airStep(h, s, dt);

    if (s.rolling > 0) {                                // schon gedrueckt, aber der Bus rollt noch aus
        if (moving && opening()) {
            if ((s.rolling -= dt) <= 0) s.stopAll();
            else { s.hint = L"T\u00FCr \u00F6ffnet, sobald der Bus steht"; s.hintTime = 0.1f; }
            return;
        }
        s.rolling = 0;
    }
    s.wait -= dt; s.left -= dt; s.again -= dt;
    if (brake && opening()) s.brakeSeen = true;
    if (s.brakeSeen && !brake) { s.stopAll(); s.brakeSeen = false; }        // Fahrer hat die Bremse selbst geloest
    if (brake && !ready && !moving && opening()) {
        if ((s.dead += dt) > 1.5f) {
            s.hint = L"T\u00FCr geht nicht: Bus hat keinen Strom"; s.hintTime = 5;
            s.stopAll(); s.brakeSeen = false; s.release = true; s.left = 2;
        }
    } else s.dead = 0;
    if (s.left <= 0) { s.front = s.mid = -1; s.release = false; if (!brake) s.rear[0] = s.rear[1] = false; }

    if (s.wait <= 0 && s.left > 0) {
        bool keys = s.front >= 0 || s.mid >= 0;
        if ((keys || opening()) && hasBrake && !brake && !moving) { h.trigger("bus_dooraft"); s.wait = 0.3f; }
        else if (keys && (ready || moving)) {
            auto differs = [&](const char* var, int want) { return h.var(var, v) && (v > 0.5f) != (want == 1); };
            const char* key = nullptr;
            if (s.front >= 0) key = differs("doorTarget_0", s.front) ? "bus_doorfront0" : !s.bus.combined && differs("doorTarget_1", s.front) ? "bus_doorfront1" : nullptr;
            if (!key) { s.front = -1; if (s.mid >= 0 && differs("doorTarget_23", s.mid)) key = "bus_doorfront1"; else s.mid = -1; }
            if (key) { h.trigger(key); s.wait = 0.3f; }
        } else if (s.release && !keys) {
            if (brake) h.trigger("bus_dooraft");
            s.release = false;
        }
    }
    if (s.rear[0]) h.hold("door_haltewunsch");
    if (s.rear[1] && brake && s.again <= 0) { h.trigger("door_haltewunsch_2"); s.again = 1; }
}
