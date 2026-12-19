// Motor in drei Stufen: 0 Aus, 1 Zuendung, 2 An. Die Mod arbeitet die Schritte dazwischen selbst ab.
// - eigene Abstelltaste (Standardbusse): Zuendung = Hauptschalter an
// - keyStart (z. B. Setra): alles ueber den Zuendschluessel, dieselbe Taste schaltet Zuendung, Anlasser und Motor aus
#pragma once
#include "menu.h"
#include "businfo.h"

struct EngineState { int goal = -1; float left = 0, wait = 0, steady = 0; bool stopping = false, cranking = false; };

inline int engineNow(MenuHost& h, const BusInfo& bus) {         // -1: Bus hat keinen bekannten Motorschalter
    float on, key;
    if (!h.var("engine_on", on) || !h.var(bus.keyStart ? "cp_schluessel_rot_mode" : "elec_busbar_main_sw", key)) return -1;
    return on > 0.5f ? 2 : key > (bus.keyStart ? 1.5f : 0.5f) ? 1 : 0;
}
inline bool engineAction(EngineState& s, const std::string& name) {
    int goal = name == "motor_an" ? 2 : name == "motor_zuendung" ? 1 : name == "motor_aus" ? 0 : -1;
    if (goal < 0) return false;
    s.goal = goal; s.left = 20; s.steady = 0;
    return true;
}
inline void engineStep(MenuHost& h, EngineState& s, const BusInfo& bus, float dt) {
    const char* battery = "cp_batterietrennschalter_toggle";
    s.wait -= dt;
    if (s.goal < 0) return;
    float n = 0, gear, key = 0;
    int now = engineNow(h, bus);
    if (now < 0 || (s.left -= dt) <= 0) { s.goal = -1; s.stopping = s.cranking = false; return; }
    h.var("engine_n", n);
    if (s.goal != 2 || now == 0) s.cranking = false;
    auto tap = [&](const char* key) { h.trigger(key); s.wait = 0.4f; };

    if (s.goal == 2) {
        s.stopping = false;
        if (now == 2) {                         // gezuendet. Ein kalter Motor stirbt ab, wenn der Anlasser jetzt schon loslaesst
            float rpm;
            bool slow = h.var("engine_n", rpm) && rpm < 450;
            if (slow && s.cranking) { h.hold("kw_m_enginestart"); return; }
            bool own = s.cranking || s.steady > 0;
            s.cranking = false;
            if (!own || (s.steady += dt) > 1.5f) s.goal = -1;                               // kurz zusehen, ob er weiterlaeuft
            return;
        }
        if (s.steady > 0) { s.goal = -1; s.steady = 0; return; }       // wieder ausgegangen: wie in echt muss der Fahrer es nochmal versuchen
        if (s.wait > 0) return;
        if (now == 0) tap(bus.keyStart ? "kw_m_enginestart" : battery);
        else if (h.var("antrieb_getr_gangvorwahl", gear) && std::fabs(gear - 1) > 0.5f && h.has("automatic_N")) tap("automatic_N");     // startet nur in N
        else if (s.cranking || n < 100 || !bus.keyStart) { s.cranking = true; h.hold("kw_m_enginestart"); }     // dann halten, bis er laeuft
        return;
    }
    if (bus.keyStart) {
        if (s.wait > 0) return;
        h.var("cp_schluessel_rot_mode", key);
        if (s.goal == 0) { if (key > 0.5f) tap(battery); else s.goal = -1; }                // Schluessel ganz zurueck
        else if (now == 2) tap("kw_m_enginestart");
        else if (now == 1) s.goal = -1;
        else if (n < 20) tap("kw_m_enginestart");                                           // erst wenn er steht, sonst laeuft er weiter
        return;
    }
    // Abstelltaste halten, bis der Motor steht: laesst man vorher los, springt er wieder an
    if (now == 2) s.stopping = true;
    if (s.stopping) {
        if (now == 2 || n >= 20) { h.hold("kw_m_engineshutdown"); return; }
        s.stopping = false; s.wait = 0.4f;
    }
    if (s.wait > 0) return;
    if (now == s.goal) s.goal = -1; else tap(battery);
}
