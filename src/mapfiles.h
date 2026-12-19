// Haltestellen-Positionen aus den Kartendateien (nur lesend)
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>

struct Place { int tile; float x, height, y, heading; float moved = 0; };     // moved: so weit vom Bordstein weggerueckt

// Kartendateien sind UTF-16 oder ANSI; fuer Zahlen und Dateinamen genuegt das niederwertige Byte
inline bool readMapLines(const std::string& path, std::vector<std::string>& out) {
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "rb") || !f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::string d(n > 0 ? n : 0, '\0');
    d.resize(fread(&d[0], 1, d.size(), f));
    fclose(f);
    size_t i = 0, step = 1;
    if (d.size() > 2 && (unsigned char)d[0] == 0xFF && (unsigned char)d[1] == 0xFE) { i = 2; step = 2; }
    std::string line;
    for (; i < d.size(); i += step) {
        if (d[i] == '\n') { out.push_back(line); line.clear(); }
        else if (d[i] != '\r') line += d[i];
    }
    out.push_back(line);
    return true;
}

// Die Nummer einer Kachel ist ihre Reihenfolge in der global.cfg
inline std::string tileFile(const std::string& globalCfg, int tile) {
    std::vector<std::string> l;
    if (tile < 0 || !readMapLines(globalCfg, l)) return "";
    int n = 0;
    for (size_t i = 0; i + 3 < l.size(); i++)
        if (l[i] == "[map]" && n++ == tile) return globalCfg.substr(0, globalCfg.find_last_of("\\/") + 1) + l[i + 3];
    return "";
}

// Gelaendehoehe: 61 x 61 Punkte im Abstand von 5 m
inline float terrainHeight(const std::string& file, float x, float y) {
    FILE* f = nullptr;
    if (fopen_s(&f, (file + ".terrain").c_str(), "rb") || !f) return 0;
    static float g[61][61];
    int size = 0;
    bool ok = fread(&size, 4, 1, f) == 1 && size == 60 && fread(g, sizeof g, 1, f) == 1;
    fclose(f);
    if (!ok) return 0;
    float a = x / 5, b = y / 5;
    a = a < 0 ? 0 : a > 59.999f ? 59.999f : a;
    b = b < 0 ? 0 : b > 59.999f ? 59.999f : b;
    int i = (int)a, j = (int)b;
    float u = a - i, v = b - j;
    return (1 - v) * ((1 - u) * g[j][i] + u * g[j][i + 1]) + v * ((1 - u) * g[j + 1][i] + u * g[j + 1][i + 1]);
}

// Ein Strassenstueck: Anfangspunkt, Richtung, Laenge, Radius (rechts positiv), Steigung am Anfang und Ende in Prozent
struct Spline { float x, h, y, rot, len, radius, g0, g1; std::string next, id, file; bool mirror; };
inline Place onSpline(const Spline& s, float along, float side) {
    const float D = 3.14159265f / 180;
    float a = s.rot * D, b = a;
    Place p = {0, s.x, s.h, s.y, 0, 0};
    if (std::fabs(s.radius) < 1e-4f) { p.x += std::sin(a) * along; p.y += std::cos(a) * along; }
    else {
        b = a + along / s.radius;
        p.x += (std::cos(a) - std::cos(b)) * s.radius;
        p.y += (std::sin(b) - std::sin(a)) * s.radius;
    }
    p.x += std::cos(b) * side;
    p.y -= std::sin(b) * side;
    if (s.len > 0) p.height += along * (s.g0 + (s.g1 - s.g0) * along / (2 * s.len)) / 100;
    p.heading = b / D;
    return p;
}

struct Lane { float side; int dir; };                  // Abstand von der Mitte, 0 = vorwaerts, 1 = rueckwaerts, 2 = beides
inline std::vector<Lane> readLanes(const std::string& file) {
    std::vector<std::string> l;
    std::vector<Lane> r;
    readMapLines(file, l);
    for (size_t i = 0; i + 5 < l.size(); i++)
        if (l[i] == "[path]" && atoi(l[i + 1].c_str()) == 0) r.push_back({(float)atof(l[i + 2].c_str()), atoi(l[i + 5].c_str())});
    return r;
}
// Die Haltestellenmarke liegt oft nur knapp neben dem Bordstein. Den Bus wie die KI etwa 1 m nach links ruecken,
// aber hoechstens bis zur Mitte der Fahrspur
inline void toLane(const std::string& root, const std::vector<Spline>& sp, Place& p) {
    const float D = 3.14159265f / 180;
    float best = 4.5f, shift = 1;
    for (const Spline& s : sp) {
        if (std::hypot(s.x - p.x, s.y - p.y) > s.len + 10) continue;
        float along = 0, closest = 1e9f;
        for (float a = 0; a <= s.len + 1; a += 2) {
            Place q = onSpline(s, a < s.len ? a : s.len, 0);
            float d = std::hypot(q.x - p.x, q.y - p.y);
            if (d < closest) { closest = d; along = a < s.len ? a : s.len; }
        }
        if (closest > 15) continue;
        Place q = onSpline(s, along, 0);
        along += (p.x - q.x) * std::sin(q.heading * D) + (p.y - q.y) * std::cos(q.heading * D);
        if (along < -0.5f || along > s.len + 0.5f) continue;
        for (const Lane& n : readLanes(root + s.file)) {
            q = onSpline(s, along, s.mirror ? -n.side : n.side);
            float turn = std::fabs(std::remainder(q.heading - p.heading, 360.f));
            bool back = turn > 90;
            if ((back ? 180 - turn : turn) > 25 || n.dir == (back ? 0 : 1)) continue;
            float left = (p.x - q.x) * std::cos(p.heading * D) - (p.y - q.y) * std::sin(p.heading * D);     // so weit links liegt die Spur
            if (std::fabs(left) < best) { best = std::fabs(left); shift = left > 1 ? 1 : left < -1 ? -1 : left; }
        }
    }
    p.x -= std::cos(p.heading * D) * shift;
    p.y += std::sin(p.heading * D) * shift;
    p.moved = shift;
}

// Haltestellen stehen frei in der Kachel oder haengen an einer Strasse
inline bool findObject(const std::string& globalCfg, int tile, unsigned id, Place& p, bool lane = false) {
    std::string file = tileFile(globalCfg, tile), want = std::to_string(id);
    std::vector<std::string> l;
    if (file.empty() || !readMapLines(file, l)) return false;
    auto num = [&](size_t i) { return i < l.size() ? (float)atof(l[i].c_str()) : 0.f; };
    std::vector<Spline> sp;
    for (size_t i = 0; i + 13 < l.size(); i++)
        if (l[i] == "[spline]" || l[i] == "[spline_h]")
        {
            size_t e = i + 14;
            while (e < l.size() && l[e] != "mirror" && (l[e].empty() || l[e][0] != '[')) e++;
            sp.push_back({num(i + 6), num(i + 7), num(i + 8), num(i + 9), num(i + 10), num(i + 11), num(i + 12), num(i + 13), l[i + 5], l[i + 3], l[i + 2], e < l.size() && l[e] == "mirror"});
        }
    const std::string root = globalCfg.substr(0, globalCfg.rfind("maps\\") == std::string::npos ? 0 : globalCfg.rfind("maps\\"));
    for (size_t i = 0; i + 8 < l.size(); i++) {
        if (l[i + 3] != want) continue;
        if (l[i] == "[object]") {
            p = {tile, num(i + 4), 0, num(i + 5), num(i + 7), 0};
            p.height = terrainHeight(file, p.x, p.y) + num(i + 6);
            if (lane) toLane(root, sp, p);
            return true;
        }
        if (l[i] != "[splineAttachement]") continue;
        size_t n = (size_t)atoi(l[i + 4].c_str());
        float side = num(i + 5), along = num(i + 7);
        if (n >= sp.size() || std::fabs(side) > 30) return false;
        for (int hops = 0; along > sp[n].len; hops++) {     // Entfernung reicht ueber mehrere Stuecke
            size_t k = 0;
            while (k < sp.size() && sp[k].id != sp[n].next) k++;
            if (k == sp.size() || hops > 200) return false;
            along -= sp[n].len;
            n = k;
        }
        p = onSpline(sp[n], along, side);
        p.tile = tile;
        p.height += num(i + 6);
        p.heading += num(i + 8);
        if (lane) toLane(root, sp, p);
        return true;
    }
    return false;
}
