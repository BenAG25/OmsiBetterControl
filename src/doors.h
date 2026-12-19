// Tueren als Ganzes schalten. Die Busse kennen nur die zwei Fluegel der Vordertuer als Tasten; die hinteren
// Tueren oeffnen bei angezogener Haltestellenbremse auf Tuerwunsch und schliessen ohne Wunsch nach etwa 3 s.
#pragma once
#include <cstring>
#include "menu.h"

struct DoorState {
    int front = -1;                         // gewuenschter Zustand der Vordertuer, -1 = nichts zu tun
    bool rear[2] = {false, false};          // hintere Tueren offen halten (2. und 3. Tuer)
    bool release = false;                   // Haltestellenbremse loesen, sobald alles zu ist
    bool ownBrake = false, brakeSeen = false;
    float wait = 0, left = 0, again = 0;
};

inline bool isOn(MenuHost& h, const char* var) { float v; return h.var(var, v) && v > 0.5f; }
inline bool frontOpen(MenuHost& h) { return isOn(h, "doorTarget_0") || isOn(h, "doorTarget_1"); }

// name: tuer1, tuer2, tuer3 oder tueren_alle, wahlweise mit _auf / _zu. false: kein Tuerbefehl
inline bool doorAction(MenuHost& h, DoorState& s, const std::string& name, float kmh) {
    std::string n = name;
    int want = -1;
    auto cut = [&](const char* end, int w) { size_t l = strlen(end); if (n.size() > l && !n.compare(n.size() - l, l, end)) { n.resize(n.size() - l); want = w; } };
    cut("_auf", 1); cut("_zu", 0);
    bool f = n == "tuer1", r1 = n == "tuer2", r2 = n == "tuer3", all = n == "tueren_alle";
    if (!f && !r1 && !r2 && !all) return false;

    float v;
    bool has2 = h.var("doorTarget_23", v), has3 = h.var("doorTarget_45", v);
    if (!h.var("doorTarget_0", v)) {                    // Bus mit eigenen Skripten: einfach die OMSI-Tuertasten druecken
        if (kmh > 3) return true;
        if (f || all) h.trigger("bus_doorfront0");
        if (r1 || all) h.trigger("bus_doorfront1");
        if (r2) h.trigger("bus_dooraft");
        return true;
    }
    if ((r1 && !has2) || (r2 && !has3)) return true;    // diese Tuer hat der Bus nicht

    bool fOpen = s.front >= 0 ? s.front == 1 : frontOpen(h);
    bool rOpen = s.rear[0] || isOn(h, "doorTarget_23"), aOpen = s.rear[1] || isOn(h, "doorTarget_45");
    if (want < 0) want = !(f ? fOpen : r1 ? rOpen : r2 ? aOpen : fOpen || rOpen || aOpen);
    if (want && kmh > 3) return true;                   // waehrend der Fahrt bleibt alles zu
    if (f || all) s.front = want;
    if (r1 || all) s.rear[0] = want == 1 && has2;
    if (r2 || all) s.rear[1] = want == 1 && has3;
    s.left = 6; s.wait = 0;
    s.brakeSeen = false;
    // Sind danach alle Tueren zu, auch die Bremse loesen (nur eine selbst angezogene, bei "alle zu" immer)
    bool fAfter = (f || all) ? want == 1 : fOpen;
    s.release = !want && !fAfter && !s.rear[0] && !s.rear[1] && (all || s.ownBrake);
    return true;
}

inline void doorStep(MenuHost& h, DoorState& s, float dt) {
    float v;
    s.wait -= dt; s.left -= dt; s.again -= dt;
    bool hasBrake = h.var("bremse_halte_sw", v), brake = hasBrake && v > 0.5f;
    bool holdRear = s.rear[0] || s.rear[1];
    if (brake && (holdRear || s.front == 1)) s.brakeSeen = true;
    if (s.brakeSeen && !brake) {                        // Fahrer hat die Bremse selbst geloest: Tueren schliessen lassen
        s.rear[0] = s.rear[1] = holdRear = false; s.brakeSeen = false; s.ownBrake = false;
        if (s.front == 1) s.front = -1;
    }
    if (!brake && s.wait < -1) s.ownBrake = false;
    if (s.left <= 0) { s.front = -1; s.release = false; if (!brake) s.rear[0] = s.rear[1] = false; }
    if (s.wait <= 0 && s.left > 0) {
        bool ready = !h.var("bremse_halte", v) || v > 0.5f;     // Bremse greift erst im Stand
        if ((s.front == 1 || holdRear) && hasBrake && !brake) { h.trigger("bus_dooraft"); s.ownBrake = true; s.wait = 0.3f; }
        else if (s.front >= 0 && (ready || !hasBrake)) {
            const char* vars[] = {"doorTarget_0", "doorTarget_1"}; const char* keys[] = {"bus_doorfront0", "bus_doorfront1"};
            int i = 0;
            while (i < 2 && !(h.var(vars[i], v) && (v > 0.5f) != (s.front == 1))) i++;
            if (i < 2) { h.trigger(keys[i]); s.wait = 0.3f; } else s.front = -1;
        } else if (s.release && s.front < 0) {
            if (brake) h.trigger("bus_dooraft");
            s.release = s.ownBrake = false;
        }
    }
    if (s.rear[0]) h.hold("door_haltewunsch");
    if (s.rear[1] && brake && s.again <= 0) { h.trigger("door_haltewunsch_2"); s.again = 1; }
}
