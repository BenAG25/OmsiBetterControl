// IBIS: sucht zur Fahrt die passende Route in der Hof-Datei des Busses und tippt sie wie ein Fahrer ein.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>
#include "businfo.h"
#include "menu.h"

namespace ibis {

struct Route { int code = 0, terminus = 0; std::wstring line; std::vector<std::wstring> stops; };   // code = Linie * 100 + Route
struct Hof { std::wstring name; std::vector<Route> routes; std::map<int, std::wstring> termini; };

inline std::wstring wide(const std::string& s) {
    std::wstring w(s.size(), L'\0');
    if (!s.empty()) w.resize(MultiByteToWideChar(1252, 0, s.c_str(), (int)s.size(), &w[0], (int)w.size()));
    return w;
}

inline Hof readHof(const std::string& path) {
    Hof h;
    std::vector<std::string> l = readLines(path);
    for (size_t i = 0; i + 4 < l.size(); i++) {
        if (l[i] == "[name]" && h.name.empty()) h.name = wide(l[i + 1]);
        else if (l[i] == "[addterminus_list]") {            // Tabelle: Kennung, Code, Name, ... (durch Tabulator getrennt)
            // Die fuehrende leere Spalte hat readLines schon entfernt
            for (size_t k = i + 1; k < l.size() && l[k] != "[end]" && l[k].compare(0, 1, "["); k++) {
                std::string s = l[k];
                if (!s.compare(0, 1, "{")) s.erase(0, std::min(s.size(), s.find('\t') == s.npos ? s.size() : s.find('\t') + 1));
                size_t a = s.find('\t');
                if (a == s.npos || a == 0 || s.find_first_not_of("0123456789 ") < a) continue;
                h.termini[atoi(s.c_str())] = wide(s.substr(a + 1, s.find('\t', a + 1) - a - 1));
            }
        } else if (!l[i].compare(0, 12, "[addterminus") ) h.termini[atoi(l[i + 1].c_str())] = wide(l[i + 2]);
        else if (l[i] == "[infosystem_trip]") {
            Route r;
            r.code = atoi(l[i + 1].c_str());
            r.terminus = atoi(l[i + 3].c_str());
            r.line = wide(l[i + 4]);
            h.routes.push_back(r);
        } else if (l[i] == "[infosystem_busstop_list]" && !h.routes.empty()) {
            int n = atoi(l[i + 1].c_str());
            for (int k = 0; k < n && i + 2 + k < l.size(); k++) h.routes.back().stops.push_back(wide(l[i + 2 + k]));
        }
    }
    return h;
}

// Hof-Datei im Busordner, deren [name] zum eingesetzten Betriebshof passt
inline Hof findHof(const std::string& busDir, const std::wstring& name) {
    WIN32_FIND_DATAA d;
    HANDLE f = FindFirstFileA((busDir + "*.hof").c_str(), &d);
    if (f == INVALID_HANDLE_VALUE) return Hof();
    Hof r;
    do {
        Hof h = readHof(busDir + d.cFileName);
        if (!name.empty() && h.name == name) { r = h; break; }
    } while (FindNextFileA(f, &d));
    FindClose(f);
    return r;
}

// Schreibweisen angleichen: "Breite Straße" = "BREITE STR."
inline std::wstring plain(const std::wstring& s) {
    std::wstring r;
    for (wchar_t c : s) {
        if (c < 0x80) { if (iswalnum(c)) r += (wchar_t)towlower(c); else if (!r.empty() && r.back() != L' ') r += L' '; continue; }
        switch (c) {
            case 0xE4: case 0xC4: r += L"ae"; break;
            case 0xF6: case 0xD6: r += L"oe"; break;
            case 0xFC: case 0xDC: r += L"ue"; break;
            case 0xDF: r += L"ss"; break;
            default: r += (wchar_t)towlower(c);
        }
    }
    for (const wchar_t* w : {L"strasse", L"platz"})
        for (size_t p; (p = r.find(w)) != r.npos;) r.erase(p + (*w == L's' ? 3 : 2), wcslen(w) - (*w == L's' ? 3 : 2));
    r.erase(std::remove(r.begin(), r.end(), L' '), r.end());
    return r;
}

struct Match { int code = -1, terminus = -1; float score = 0; };

// Gemeinsame Haltestellen in gleicher Reihenfolge, dazu Linie und Ziel
inline Match findRoute(const Hof& h, const std::wstring& line, const std::wstring& target, const std::vector<std::wstring>& stops) {
    Match m;
    std::wstring goal = plain(target), ln = plain(line);
    for (auto& t : h.termini) if (m.terminus < 0 && !goal.empty() && plain(t.second) == goal) m.terminus = t.first;
    std::vector<std::wstring> a;
    for (auto& s : stops) a.push_back(plain(s));
    if (a.size() < 2) return m;
    for (const Route& r : h.routes) {
        if (r.stops.size() < 2) continue;
        std::vector<int> prev(a.size() + 1), cur(a.size() + 1);
        std::wstring last;
        for (auto& s : r.stops) {
            last = plain(s);
            for (size_t j = 1; j <= a.size(); j++) cur[j] = last == a[j - 1] ? prev[j - 1] + 1 : std::max(prev[j], cur[j - 1]);
            prev = cur;
        }
        float same = 2.f * prev.back() / (r.stops.size() + a.size());
        auto t = h.termini.find(r.terminus);
        bool sameGoal = last == a.back() || (t != h.termini.end() && plain(t->second) == goal);
        bool sameLine = !ln.empty() && (plain(r.line) == ln || std::to_wstring(r.code / 100) == ln);
        float score = same + (sameLine ? 0.3f : 0) + (sameGoal ? 0.3f : 0);
        // Ein falsches Ziel am Bus waere schlimmer als gar keins
        if (same >= 0.6f && sameGoal && score > m.score) { m.score = score; m.code = r.code; }
    }
    return m;
}

enum Result { WORKING, WAIT_POWER, DONE, GAVE_UP };

// Tippt Schritt fuer Schritt und schaut zwischendurch nach, was das Geraet anzeigt
struct Typer {
    bool active = false;
    int line = 0, route = -1, terminus = -1, driverCode = -1;
    std::vector<std::string> keys;
    int stage = 0, tries = 0;
    float wait = 0;

    void start(const Match& m, int lineNumber, int code) {
        *this = Typer();
        active = true;
        line = m.code >= 0 ? m.code / 100 : lineNumber;
        route = m.code >= 0 ? m.code % 100 : -1;
        terminus = m.terminus;
        driverCode = code;
    }
    void digits(const std::string& s) { for (char c : s) keys.push_back(std::string("IBIS_") + c); }
    void key(const char* k) { keys.push_back(k); }

    Result step(MenuHost& h, float dt) {
        if ((wait -= dt) > 0) return WORKING;
        if (!keys.empty()) {
            h.trigger(keys.front().c_str());
            keys.erase(keys.begin());
            wait = keys.empty() ? 0.5f : 0.15f;
            return WORKING;
        }
        float mode;
        Result r = h.var("afr_mode", mode) ? printer(h, (int)mode) : device(h);
        if (r == DONE || r == GAVE_UP) active = false;
        return r;
    }

    // IBIS und IBIS-2 (MAN): Linie mit Kurs 00, dann Route; ohne Route nur das Ziel
    Result device(MenuHost& h) {
        float v;
        if (!h.has("IBIS_setmode_linie_kurs") || !h.var("IBIS_mode", v)) return GAVE_UP;
        if (h.var("elec_busbar_main_sw", v) && v < 0.5f) return WAIT_POWER;
        switch (stage++) {
            case 0:
                key("IBIS_setmode_linie_kurs");
                digits(std::to_string(line * 100));
                key("IBIS_eingabe");
                return WORKING;
            case 1: {
                bool r = route >= 0;
                if (!r && terminus < 0) return GAVE_UP;
                char b[8];
                sprintf_s(b, r ? "%02d" : "%03d", (r ? route : terminus) % 1000);
                key(r ? "IBIS_setmode_route" : "IBIS_setmode_ziel");
                digits(b);
                key("IBIS_eingabe");
                return WORKING;
            }
            default:
                return h.var(route >= 0 ? "IBIS_RouteIndex" : "IBIS_TerminusIndex", v) && v >= 0 ? DONE : GAVE_UP;
        }
    }

    // Fahrscheindrucker AFR 200 (Setra): anmelden, Linie, Fahrt
    Result printer(MenuHost& h, int mode) {
        float on = 0, v;
        if (route < 0) return GAVE_UP;
        if (!h.var("afr_ein", on) || on < 0.5f) {                        // Geraet aus: kein Strom oder eigener Schalter aus
            if (h.var("elec_busbar_main_sw", v) && v > 0.5f && h.var("cp_drucker_sw", v) && v < 0.5f) { key("cp_drucker_toggle"); return WORKING; }
            return WAIT_POWER;
        }
        if (stage == 2) return mode == 1 ? DONE : GAVE_UP;
        if (++tries > 25) return GAVE_UP;
        wait = 0.5f;
        switch (mode) {
            case 0: if (h.var("afr_modul", v) && v < 0.5f) key("IBIS_Modul"); break;
            case 2: if (driverCode < 0) return GAVE_UP; { char b[8]; sprintf_s(b, "%04d", driverCode % 10000); digits(b); } break;
            case 4: break;                                              // meldet sich gerade an
            case 3: case 9: key("IBIS_eingabe"); break;
            case 7:
                if (stage == 1) {
                    char b[8];
                    sprintf_s(b, "%02d", route);
                    digits(b);
                    key("IBIS_eingabe");
                    stage = 2;
                    break;
                }                                                       // sonst erst die Linie
            case 1: case 5: case 8: case 10: case 11: case 12: key("IBIS_setmode_linie_kurs"); break;
            case 6:
                if (stage == 0) { key("IBIS_setmode_linie_kurs"); digits(std::to_string(line)); key("IBIS_eingabe"); stage = 1; }
                else { key("IBIS_eingabe"); }
                break;
            default: key("IBIS_eingabe");
        }
        return WORKING;
    }
};
}  // namespace ibis
