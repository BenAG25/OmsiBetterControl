// Fahrplaene: liest OMSIs fertig geladene Daten aus dem Speicher und setzt einen Plan
// genauso wie OMSIs eigenes Fahrplanfenster (OK-Knopf: 0x68003C, Entfernen: 0x687059).
// Wird von plugin.cpp eingebunden, nachdem mem(), field() und callDelphi() bekannt sind.
#pragma once

enum : uintptr_t {
    G_TTMAN = 0x8614E8, G_MAP = 0x861588, G_PLAYER_INDEX = 0x861740,
    G_HOUR = 0x86176C, G_MINUTE = 0x86176D, G_SECOND = 0x861770, G_NOW = 0x8617BC, G_DAY = 0x8617C0,
    F_IS_USER = 0x6FEDDC,        // sitzt der Spieler in einem eigenen Bus?
    F_TOUR_VALID = 0x73BD04,     // gilt die Tour heute? 0 = heute, 1 = seit gestern, sonst nein
    F_SET_TRACK = 0x612DC0, F_CALC_TIMES = 0x616BAC, F_CHECK_PLAN = 0x6154D4,
    F_REFRESH = 0x617800, F_TT_RESET = 0x738048, F_TT_REASSIGN = 0x737EC4, F_TRIP_DONE = 0x745DE4,
    G_MONTHDAY = 0x861778, G_MONTH = 0x86178C, G_YEAR = 0x861790,
    G_SEASON_HOLIDAY = 0x861784, G_HOLIDAY = 0x861788, G_DIALOG = 0x861718, G_MAP_TIME_FLAG = 0x861735, G_TIME_CHANGED = 0x86152C,
    F_TIME_UPDATE = 0x707B94, F_TIME_JUMP = 0x70D160,   // wie der OK-Knopf im Zeitfenster (0x7575xx)
    F_PLACE = 0x7099F4, P_ENTRY_INDEX = 0x858A50, P_ENTRY_LIST = 0x858F34,   // Bus an Einsetzpunkt stellen
};
enum : size_t {
    V_PLAN_OK = 0x65C, V_LINE = 0x660, V_TOUR = 0x664, V_ENTRY = 0x668, V_TRIP = 0x66C, V_EXTRA = 0x670,
    V_START_DAY = 0x678, V_PROFILE = 0x67C, V_NEXT_STOP = 0x680, V_PREV_STOP = 0x684, V_NEXT_DIST = 0x688,
    V_HOF = 0x7C8, T_HOFS = 0x5E4, V_NEXT_DEP = 0x698, V_NEXT_ARR = 0x69C, V_LEAVE_BEFORE = 0x6B4, V_DELAY = 0x6BC, V_TILE = 0x74, V_STOP_STATE = 0x6C1,
};

namespace tt {

#pragma pack(push, 1)
struct Entry { const char* trip; int tripIndex, profile; float start, end; int smooth; };                                   // 0x18
struct Tour { const char* name; const char* group; int a[4]; int b, c; u8 valid[10]; u8 invalid, pad; Entry* entries; };     // 0x30
struct Line { const char* name; u8 userAllowed, priority; short pad; Tour* tours; int origin; };                            // 0x10
struct StopTime { float arr, dep; u8 manArr, manDep, stopping, pad; };                                                      // 0x0C, stopping 2 = faehrt durch
struct Profile { const char* name; float total; StopTime* times; float* track; int service; };                              // 0x14
struct Stop { const char* name; const char* extra; int tile; unsigned idFormal, idReal; int index, ownIndex; void* alt; float out; int path[2]; int trackEntry; int invalid; float x, rel, dist; };  // 0x40
struct Trip { const char* file; int origin; const char* target; const char* line; u8 rev, invalid; short pad; Profile* profiles; Stop* stops; const char* track; int trackIndex, links; };          // 0x28
#pragma pack(pop)
static_assert(sizeof(Entry) == 0x18 && sizeof(Tour) == 0x30 && sizeof(Line) == 0x10 && sizeof(StopTime) == 0xC && sizeof(Profile) == 0x14 && sizeof(Stop) == 0x40 && sizeof(Trip) == 0x28, "Fahrplan-Struktur");

// Dynamische Delphi-Felder: Laenge steht vor dem ersten Element
template <class T> int count(T* a) { return a ? ((int*)a)[-1] : 0; }
template <class T> T* at(T* a, int i) { return i >= 0 && i < count(a) ? a + i : nullptr; }

// Delphi-Text: vor den Zeichen stehen Codepage, Zeichenbreite, Zaehler und Laenge
inline std::wstring text(const void* s) {
    if (!s) return L"";
    const u8* p = (const u8*)s;
    int n = *(const int*)(p - 4), width = *(const unsigned short*)(p - 10);
    if (n <= 0 || n > 4096) return L"";
    if (width == 2) return std::wstring((const wchar_t*)s, n);
    std::wstring r(n, L'\0');
    UINT cp = *(const unsigned short*)(p - 12);
    int m = MultiByteToWideChar(cp ? cp : 1252, 0, (const char*)s, n, &r[0], n);
    if (!m) m = MultiByteToWideChar(1252, 0, (const char*)s, n, &r[0], n);
    r.resize(m);
    return r;
}

inline std::string narrow(const std::wstring& w) {
    std::string s(w.size() * 2, 0);
    if (!w.empty()) s.resize(WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), &s[0], (int)s.size(), nullptr, nullptr));
    return s;
}

inline u8* man() { return mem<u8*>(G_TTMAN); }
inline Line* lines() { return man() ? field<Line*>(man(), 0x18) : nullptr; }
inline Trip* trips() { return man() ? field<Trip*>(man(), 0xC) : nullptr; }
inline Tour* tour(int line, int t) { Line* l = at(lines(), line); return l ? at(l->tours, t) : nullptr; }
inline Entry* entry(int line, int t, int e) { Tour* x = tour(line, t); return x ? at(x->entries, e) : nullptr; }
inline Trip* tripOf(const Entry* e) { return e ? at(trips(), e->tripIndex) : nullptr; }

// Sekunden seit Mitternacht
inline float now() { return mem<float>(G_NOW); }
inline int today() { return mem<int>(G_DAY); }

struct Halt { std::wstring name; float arr, dep; bool through; };
inline std::vector<Halt> halts(const Entry* e) {
    std::vector<Halt> r;
    Trip* t = tripOf(e);
    Profile* p = t ? at(t->profiles, e->profile) : nullptr;
    if (!p) return r;
    for (int i = 0; i < count(t->stops); i++) {
        StopTime* s = at(p->times, i);
        Halt h = {text(t->stops[i].name), e->start, e->start, false};
        if (s) { h.arr += s->arr; h.dep += s->dep; h.through = s->stopping == 2; }
        r.push_back(h);
    }
    return r;
}

// Delphi-Aufruf mit zusaetzlichen Werten auf dem Stapel (erster zuerst, der Aufgerufene raeumt auf)
inline int callDelphi2(uintptr_t fn, void* a, int d, int c, unsigned s1, unsigned s2) {
    void* target = reinterpret_cast<void*>(fn + g_delta);
    int result;
    __asm {
        push s1
        push s2
        mov eax, a
        mov edx, d
        mov ecx, c
        call target
        mov result, eax
    }
    return result;
}

// 0 = heute, 1 = laeuft seit gestern, sonst gilt die Tour gerade nicht
inline int validCode(int line, int t) {
    Tour* x = tour(line, t);
    if (!x || !count(x->entries)) return 9;
    return callDelphi2(F_TOUR_VALID, man(), line, t, 0x45674000, 0) & 0xFF;     // 3700 s Vorlauf wie in OMSI
}

inline bool planned(u8* v) { return v && field<u8>(v, V_PLAN_OK); }

inline void refresh(u8* v) {
    callDelphi(F_CHECK_PLAN, v, 0, 0);
}
inline void redraw(u8* v) {
    void* vmt = field<void*>(v, 0);
    callDelphi(*(uintptr_t*)((u8*)vmt + 0x2C) - g_delta, v, 0, 0);
    u8* pm = mem<u8*>(G_PROGMAN);
    callDelphi(F_REFRESH, field<void*>(pm, 0x174), (uintptr_t)mem<void*>(G_MAP), 0);
}

// Faehrt schon ein KI-Bus diese Tour, setzt er wie im Original vor unserer Fahrt aus
inline int releaseAi(u8* own, int line, int t, int e) {
    int n = 0;
    u8* vehicles = mem<u8*>(G_VEHICLES);
    u8* list = vehicles ? field<u8*>(vehicles, 0x28) : nullptr;      // TList: +4 Eintraege, +8 Anzahl
    u8** items = list ? field<u8**>(list, 4) : nullptr;
    if (!items) return 0;
    for (int i = 0; i < field<int>(list, 8); i++) {
        u8* v = items[i];
        if (!v || v == own || !field<u8>(v, V_PLAN_OK) || !field<u8>(v, V_AI)) continue;
        if (field<int>(v, V_LINE) == line && field<int>(v, V_TOUR) == t) { field<int>(v, V_LEAVE_BEFORE) = e; n++; }
    }
    return n;
}

inline bool activate(u8* v, int line, int t, int e, int stop) {
    Entry* en = entry(line, t, e);
    Trip* tr = tripOf(en);
    if (!v || !tr || field<u8>(v, V_AI) || !at(tr->stops, stop)) return false;
    field<u8>(v, V_EXTRA) = 0;
    releaseAi(v, line, t, e);
    field<int>(v, V_LINE) = line;
    field<int>(v, V_TOUR) = t;
    field<int>(v, V_ENTRY) = e;
    field<int>(v, V_TRIP) = en->tripIndex;
    field<int>(v, V_PROFILE) = en->profile;
    callDelphi(F_SET_TRACK, v, tr->trackIndex, 0);
    field<int>(v, V_NEXT_STOP) = stop;
    int code = validCode(line, t);
    field<int>(v, V_START_DAY) = today() - (code == 1 || code == 3 ? 1 : 0);
    field<int>(v, V_DELAY) = (int)now() - (int)en->start % 86400;      // bis OMSI selbst rechnet
    callDelphi(F_CALC_TIMES, v, 0, 0);
    refresh(v);
    redraw(v);
    callDelphi(F_TT_RESET, man(), 0, 0);
    callDelphi(F_TT_REASSIGN, man(), 0, 0);
    return planned(v);
}

struct EntryPoint { int a[3]; float pos[3], rot[4]; int tile; const char* name; };   // 0x30
static_assert(sizeof(EntryPoint) == 0x30, "Einsetzpunkt");

// Stellt den Bus auf eine beliebige Stelle: OMSIs eigene Funktion fuer Einsetzpunkte,
// Steht an dieser Stelle (Laenge eines Busses, eigene Spur) schon ein anderes Fahrzeug?
inline bool occupied(u8* own, int tile, float x, float y, float heading) {
    u8* vehicles = mem<u8*>(G_VEHICLES);
    u8* list = vehicles ? field<u8*>(vehicles, 0x28) : nullptr;
    u8** items = list ? field<u8**>(list, 4) : nullptr;
    float s = std::sin(heading * 3.14159265f / 180), c = std::cos(heading * 3.14159265f / 180);
    for (int i = 0; items && i < field<int>(list, 8); i++) {
        u8* v = items[i];
        if (!v || v == own || field<int>(v, V_TILE) != tile) continue;
        float dx = field<float>(v, 4) - x, dy = field<float>(v, 12) - y;
        if (std::fabs(dx * s + dy * c) < 14 && std::fabs(dx * c - dy * s) < 2.2f) return true;
    }
    return false;
}
// der fuer diesen einen Aufruf unsere Position untergeschoben wird.
inline bool place(u8* v, int tile, float x, float height, float y, float heading) {
    int* index = mem<int*>(P_ENTRY_INDEX);
    EntryPoint** list = mem<EntryPoint**>(P_ENTRY_LIST);
    u8* map = mem<u8*>(G_MAP);
    if (!v || !index || !list || !count(*list) || !map || !at(field<void**>(map, 0x118), tile)) return false;
    int oldIndex = *index;
    EntryPoint* e = *list;
    EntryPoint old = *e;
    float half = heading * 3.14159265f / 360;
    e->pos[0] = x; e->pos[1] = height; e->pos[2] = y;
    e->rot[0] = 0; e->rot[1] = std::sin(half); e->rot[2] = 0; e->rot[3] = std::cos(half);
    e->tile = tile;
    *index = 0;
    callDelphi(F_PLACE, mem<void*>(G_PROGMAN), (uintptr_t)v, 0);
    *e = old;
    *index = oldIndex;
    field<float>(v, V_THROTTLE) = 0;
    field<float>(v, V_BRAKE) = 0.5f;
    return true;
}

inline std::string mapFile() {
    u8* map = mem<u8*>(G_MAP);
    std::string s = narrow(map ? text(field<void*>(map, 0x154)) : L"");
    return s.find(':') == std::string::npos ? g_dir + "..\\" + s : s;
}
inline bool stopPlace(const Stop* s, Place& p) { return s && findObject(mapFile(), s->tile, s->idReal, p, true); }

// 0 = Montag ... 6 = Sonntag
inline int weekday(int day) { return (day + 0xAAE65 + 6) % 7; }
// Faehrt die Tour an diesem Wochentag? day 7 = Feiertag. Ferien gelten wie gerade im Spiel eingestellt.
inline bool runsOn(const Tour& t, int day) { return t.valid[day] && t.valid[mem<int>(G_SEASON_HOLIDAY) ? 8 : 9]; }
inline int dayToday() { return mem<int>(G_HOLIDAY) ? 7 : weekday(today()); }

// Name des Betriebshofs, mit dem der Bus eingesetzt wurde
inline std::wstring hofName(u8* v) {
    u8* type = field<u8*>(v, V_TYPE);
    u8** h = type ? at(field<u8**>(type, T_HOFS), field<int>(v, V_HOF)) : nullptr;
    return h && *h ? text(field<void*>(*h, 4)) : L"";
}

// Nur die Uhrzeit: das Datum sperrt OMSI selbst waehrend eines Spiels
inline void setTime(int sec) {
    u8* map = mem<u8*>(G_MAP);
    if (!map || sec < 0 || sec >= 86400) return;
    mem<u8>(G_HOUR) = (u8)(sec / 3600);
    mem<u8>(G_MINUTE) = (u8)(sec / 60 % 60);
    mem<float>(G_SECOND) = (float)(sec % 60);
    callDelphi(F_TIME_UPDATE, mem<void*>(G_PROGMAN), 1, 0);
    if (mem<u8>(G_MAP_TIME_FLAG) && field<u8*>(map, 0x28)) field<u8>(field<u8*>(map, 0x28), 0xC) = 0;
    callDelphi(F_TIME_JUMP, mem<void*>(G_PROGMAN), 0, 0);
    mem<u8>(G_TIME_CHANGED) = 1;
}

inline void remove(u8* v) {
    if (!planned(v)) return;
    callDelphi(F_TRIP_DONE, nullptr, 0, 0);
    field<int>(v, V_NEXT_STOP) = -1;
    field<int>(v, V_PREV_STOP) = -1;
    refresh(v);
    field<u8>(v, V_PLAN_OK) = 0;
    redraw(v);
}
}  // namespace tt
