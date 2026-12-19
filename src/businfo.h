// Liest aus den Dateien des Busses, wie seine Tueren und sein Motor geschaltet werden
#pragma once
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

struct BusInfo {
    bool combined = false;      // Tuertaste 1 schaltet beide Fluegel der Vordertuer, Tuertaste 2 die hintere Tuer
    bool third = true;          // das Modell hat wirklich eine dritte Tuer (der kurze MAN hat sie nur im Skript)
    bool keyStart = false;      // Zuendschluessel: die Starttaste schaltet auch Zuendung und Motor aus
    std::set<std::string> triggers;     // alle Ereignisse, die der Bus kennt (leer = unbekannt)
    int driverCode = -1;        // Anmeldecode des Fahrscheindruckers (AFR 200)
    bool has(const std::string& t) const { return triggers.empty() || triggers.count(t) > 0; }
};

inline std::vector<std::string> readLines(const std::string& path) {
    std::vector<std::string> r; std::string s; char b[65536]; FILE* f;
    if (fopen_s(&f, path.c_str(), "rb") || !f) return r;
    while (size_t n = fread(b, 1, sizeof b, f)) s.append(b, n);
    fclose(f);
    for (size_t p = 0; p < s.size();) {
        size_t e = s.find('\n', p); if (e == s.npos) e = s.size();
        size_t a = p, z = e; p = e + 1;
        while (a < z && (unsigned char)s[a] <= ' ') a++;
        while (z > a && (unsigned char)s[z - 1] <= ' ') z--;
        r.push_back(s.substr(a, z - a));
    }
    return r;
}

// bus: voller Pfad der .bus-Datei
inline BusInfo readBus(const std::string& bus, bool coupled = false) {
    BusInfo r;
    std::string dir = bus.substr(0, bus.find_last_of('\\') + 1), trailer;
    std::vector<std::string> consts, scripts, model, l = readLines(bus);
    for (size_t i = 0; i + 1 < l.size(); i++) {
        if (l[i] == "[model]") model = readLines(dir + l[i + 1]);
        if (l[i] == "[couple_back]") trailer = l[i + 1];
        if (l[i] == "[constfile]" || l[i] == "[script]")
            for (int n = atoi(l[i + 1].c_str()), k = 0; k < n && i + 2 + k < l.size(); k++) (l[i] == "[script]" ? scripts : consts).push_back(dir + l[i + 2 + k]);
    }
    if (!model.empty()) {
        r.third = false;
        for (auto& s : model) r.third |= s == "door_4";
        if (!r.third && !trailer.empty() && !coupled) r.third = readBus(dir + trailer, true).third;
    }
    if (coupled) return r;
    for (auto& f : consts) {
        auto c = readLines(f);
        for (size_t i = 0; i + 1 < c.size(); i++) if (c[i] == "door_ManBackDoorFrontDoorCombined") { r.combined = atof(c[i + 1].c_str()) > 0.5; }
            else if (c[i] == "afr_code") r.driverCode = atoi(c[i + 1].c_str());
    }
    for (auto& f : scripts) for (auto& s : readLines(f)) if (!s.compare(0, 9, "{trigger:")) r.triggers.insert(s.substr(9, s.find('}') - 9));
    r.keyStart = r.triggers.count("kw_m_enginestart") && !r.triggers.count("kw_m_engineshutdown");
    return r;
}
