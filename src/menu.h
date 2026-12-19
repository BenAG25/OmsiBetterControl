// Schnellmenue: welche Punkte es gibt, welcher Zustand gerade gilt, was beim Umschalten passiert.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

enum Icon {
    I_GEAR_D, I_GEAR_N, I_GEAR_R, I_PARK, I_HALT, I_WIPER, I_WIPER_INT, I_WIPER_OFF, I_ENGINE, I_ENGINE_OFF,
    I_BLINK_L, I_BLINK, I_BLINK_R, I_LOWBEAM, I_PARKLIGHT, I_LIGHT_OFF, I_HIGHBEAM, I_FOG, I_HAZARD, I_SPOT,
    I_BATTERY, I_TC, I_TC_OFF, I_KNEEL, I_LAMP1, I_LAMP2, I_DOOR1_OPEN, I_DOOR1_SHUT, I_DOOR2_OPEN, I_DOOR2_SHUT,
    I_STROLLER, I_COUNT
};

struct Req {                    // Bedingung "Variable liegt in [lo, hi]" und das Ereignis, das dorthin fuehrt
    const char* var;
    float lo, hi;
    const char* trigger;
    float hold = 0;             // so lange (hoechstens) gedrueckt halten, 0 = kurzer Druck
    const char* altTrigger = nullptr;  // stattdessen, wenn der aktuelle Wert unter altBelow liegt
    float altBelow = 0;
    const char* untilVar = nullptr;    // Halten erst beenden, wenn diese Variable unter untilBelow liegt
    float untilBelow = 0;
};
struct Option { const wchar_t* label; Icon icon; bool dim; std::vector<Req> reqs; };
struct Item { const wchar_t* name; std::vector<Option> options; };
struct Menu { std::vector<Item> items; int start; };

inline Item onOff(const wchar_t* name, Icon on, Icon off, const char* var, const char* trigger, bool inverted = false,
                  const wchar_t* onText = L"An", const wchar_t* offText = L"Aus") {
    Req hi{var, 0.5f, 1e9f, trigger}, lo{var, -1e9f, 0.5f, trigger};
    return {name, {{onText, on, false, {inverted ? lo : hi}}, {offText, off, true, {inverted ? hi : lo}}}};
}

inline const Menu& driverMenu() {       // Taste X
    static const Menu m = {{
        onOff(L"Batterie", I_BATTERY, I_BATTERY, "elec_busbar_main_sw", "cp_batterietrennschalter_toggle"),
        onOff(L"Fahrerlicht", I_SPOT, I_SPOT, "cp_fahrerlicht_sw", "cp_fahrerlicht_toggle"),
        {L"Scheibenwischer", {
            {L"An", I_WIPER, false, {{"cp_wischer_einaus_sw", 0.5f, 9, "kw_wipermode_up"}}},
            {L"Intervall", I_WIPER_INT, false, {{"cp_wischer_einaus_sw", -9, 0.5f, "kw_wipermode_up"}, {"cp_wischer_intervall_sw", 0.5f, 9, "cp_wischer_intervall_toggle"}}},
            {L"Aus", I_WIPER_OFF, true, {{"cp_wischer_einaus_sw", -9, 0.5f, "kw_wipermode_up"}, {"cp_wischer_intervall_sw", -9, 0.5f, "cp_wischer_intervall_toggle"}}}}},
        onOff(L"Feststellbremse", I_PARK, I_PARK, "bremse_feststell", "parking_brake_toggle", false, L"Angezogen", L"Gel\u00F6st"),
        {L"Gangwahlschalter", {
            {L"D", I_GEAR_D, false, {{"antrieb_getr_gangvorwahl", 1.5f, 99, "automatic_D"}}},
            {L"N", I_GEAR_N, false, {{"antrieb_getr_gangvorwahl", 0.5f, 1.5f, "automatic_N"}}},
            {L"R", I_GEAR_R, false, {{"antrieb_getr_gangvorwahl", -99, 0.5f, "automatic_R"}}}}},
        {L"Motor", {
            {L"An", I_ENGINE, false, {{"engine_on", 0.5f, 9, "kw_m_enginestart", 15.0f}}},
            {L"Aus", I_ENGINE_OFF, true, {{"engine_on", -9, 0.5f, "kw_m_engineshutdown", 8.0f, nullptr, 0, "engine_n", 20}}}}},
        {L"Blinker", {
            {L"Links", I_BLINK_L, false, {{"lights_sw_blinker", 0.5f, 1.5f, "blinker_left_set"}}},
            {L"Aus", I_BLINK, true, {{"lights_sw_blinker", -9, 0.5f, "blinker_off"}}},
            {L"Rechts", I_BLINK_R, false, {{"lights_sw_blinker", 1.5f, 9, "blinker_right_set"}}}}},
        {L"Licht", {
            {L"Abblendlicht", I_LOWBEAM, false, {{"cp_schluessel_rot", 0.8f, 9, "kw_scheinwerfer_toggle"}}},
            {L"Standlicht", I_PARKLIGHT, false, {{"cp_schluessel_rot", 0.2f, 0.7999f, "kw_standlicht_toggle"}}},
            {L"Aus", I_LIGHT_OFF, true, {{"cp_schluessel_rot", -9, 0.1999f, "kw_scheinwerfer_toggle", 0, "kw_standlicht_toggle", 0.8f}}}}},
        onOff(L"Fernlicht", I_HIGHBEAM, I_HIGHBEAM, "lights_sw_fern", "kw_fernlicht_toggle"),
        onOff(L"Warnblinker", I_HAZARD, I_HAZARD, "lights_sw_warnblinker", "blinker_warn_toggle"),
        onOff(L"Nebelschlussleuchte", I_FOG, I_FOG, "cp_taster_nebelschluss_target", "taster_nebelschluss"),
        onOff(L"Traktionskontrolle", I_TC, I_TC_OFF, "cp_ASR_off", "cp_schalter_ASR_off_toggle", true),
    }, 4};
    return m;
}

inline const Menu& passengerMenu() {    // Taste Y
    static const Menu m = {{
        onOff(L"Kneeling", I_KNEEL, I_KNEEL, "cp_kneeling_sw", "cp_kneeling_toggle", false, L"Abgesenkt", L"Normal"),
        onOff(L"Innenlicht oben", I_LAMP2, I_LAMP2, "cp_licht_oberdeck_sw", "cp_licht_oberdeck_toggle"),
        onOff(L"Innenlicht", I_LAMP1, I_LAMP1, "cp_licht_unterdeck_sw", "cp_licht_unterdeck_toggle"),
        onOff(L"Haltestellenbremse", I_HALT, I_HALT, "bremse_halte_sw", "bus_dooraft"),
        {L"T\u00FCr 1", {{L"Auf", I_DOOR1_OPEN, false, {{"doorTarget_0", 0.5f, 9, "tuer1_auf"}}}, {L"Zu", I_DOOR1_SHUT, true, {{"doorTarget_0", -9, 0.5f, "tuer1_zu"}}}}},
        {L"T\u00FCr 2", {{L"Auf", I_DOOR2_OPEN, false, {{"doorTarget_23", 0.5f, 9, "tuer2_auf"}}}, {L"Zu", I_DOOR2_SHUT, true, {{"doorTarget_23", -9, 0.5f, "tuer2_zu"}}}}},
        onOff(L"Kinderwagen", I_STROLLER, I_STROLLER, "door_handsteuerung", "cp_schalter_kinderwagen"),
    }, 3};
    return m;
}

// Was gezeichnet werden soll (wird an den Zeichencode uebergeben)
struct MenuTile { Icon icon; bool dim; float dx, dy, grow, alpha; };   // dx/dy in Kachelschritten
struct SettingRow { const wchar_t* name; const wchar_t* info; bool on; };
struct MenuView {
    float alpha = 0; std::vector<MenuTile> tiles; const wchar_t* name = L""; const wchar_t* value = L"";
    std::vector<SettingRow> rows; int row = 0;      // Einstellungsmenue, leer = zu
    const wchar_t* hint = L"";                      // kurzer Hinweis oben im Bild
};

struct MenuHost {                                   // Verbindung zum Spiel
    virtual bool var(const char* name, float& v) = 0;     // false: dieser Bus hat die Variable nicht
    virtual void trigger(const char* name) = 0;           // kurzer Tastendruck
    virtual void hold(const char* name) = 0;              // in diesem Bild gedrueckt
};

struct MenuState {
    const Menu* menu = nullptr;         // zuletzt gezeigtes Menue
    bool open = false;
    int sel = 0;
    float alpha = 0, scroll = 0, column = 0, openTime = 0, repeat = 0;
    int repeatDir = 0;
    struct Hold { Req req; float left; };
    std::vector<Hold> holds;
};

inline bool reqMet(MenuHost& h, const Req& r, float* out = nullptr) {
    float v;
    if (!h.var(r.var, v)) return false;
    if (out) *out = v;
    return v >= r.lo && v <= r.hi;
}
inline bool itemAvailable(MenuHost& h, const Item& it) {
    float v;
    for (const Option& o : it.options) for (const Req& r : o.reqs) if (!h.var(r.var, v)) return false;
    return true;
}
inline int currentOption(MenuHost& h, const Item& it) {
    for (size_t i = 0; i < it.options.size(); i++) {
        bool ok = true;
        for (const Req& r : it.options[i].reqs) ok = ok && reqMet(h, r);
        if (ok) return (int)i;
    }
    return (int)it.options.size() - 1;
}
inline void applyOption(MenuHost& h, MenuState& s, const Option& o) {
    for (const Req& r : o.reqs) {
        float v = 0;
        if (reqMet(h, r, &v)) continue;
        if (r.hold > 0) {
            s.holds.clear();
            s.holds.push_back({r, r.hold});
        } else h.trigger(r.altTrigger && v < r.altBelow ? r.altTrigger : r.trigger);
    }
}

inline std::vector<int> availableItems(MenuHost& h, const Menu& m) {
    std::vector<int> a;
    for (size_t i = 0; i < m.items.size(); i++) if (itemAvailable(h, m.items[i])) a.push_back((int)i);
    return a;
}
inline int slotOf(const std::vector<int>& a, int sel) {   // Platz des Punktes, sonst der naechstgelegene
    int best = 0;
    for (size_t i = 0; i < a.size(); i++) if (std::abs(a[i] - sel) < std::abs(a[best] - sel)) best = (int)i;
    return best;
}

inline void menuOpen(MenuHost& h, MenuState& s, const Menu& m) {
    std::vector<int> a = availableItems(h, m);
    if (a.empty()) return;
    s.menu = &m; s.open = true; s.openTime = 0; s.alpha = 0; s.repeatDir = 0;
    int slot = slotOf(a, m.start);
    s.sel = a[slot];
    s.scroll = (float)slot;
    s.column = (float)currentOption(h, m.items[s.sel]);
}

// dx/dy: gerade gedrueckte Steuerkreuzrichtung, heldX: gehaltene waagerechte Richtung
inline void menuStep(MenuHost& h, MenuState& s, int dx, int dy, int heldX, float dt, MenuView& view) {
    for (size_t i = 0; i < s.holds.size();) {       // Anlasser u. ae. laeuft auch nach dem Schliessen weiter
        MenuState::Hold& q = s.holds[i];
        float v;
        bool done = reqMet(h, q.req);
        // Motor aus: laesst man los, bevor er steht, springt er wieder an
        if (done && q.req.untilVar) done = h.var(q.req.untilVar, v) && v < q.req.untilBelow;
        if ((q.left -= dt) <= 0 || !h.var(q.req.var, v) || done) s.holds.erase(s.holds.begin() + i);
        else { h.hold(q.req.trigger); i++; }
    }
    view.tiles.clear();
    view.alpha = 0;
    if (!s.menu) return;
    std::vector<int> a = availableItems(h, *s.menu);
    if (a.empty()) { s.menu = nullptr; s.open = false; return; }

    s.openTime += dt;
    bool visible = s.open && s.openTime > 0.12f;    // kurzer Tipp auf X/Y zeigt nichts an
    s.alpha = std::min(1.0f, std::max(0.0f, s.alpha + (visible ? dt / 0.10f : -dt / 0.15f)));

    int slot = slotOf(a, s.sel);
    if (s.open) {
        if (heldX != s.repeatDir) { s.repeatDir = heldX; s.repeat = 0.38f; }
        else if (heldX && (s.repeat -= dt) <= 0) { s.repeat = 0.11f; dx = heldX; }
        int old = slot;
        slot = std::min((int)a.size() - 1, std::max(0, slot + dx));
        if (slot != old) { s.sel = a[slot]; s.column = (float)currentOption(h, s.menu->items[s.sel]); }
        if (dx || dy) s.openTime = std::max(s.openTime, 0.13f);
    }
    const Item& item = s.menu->items[s.sel];
    int cur = currentOption(h, item);
    if (s.open && dy) {
        int want = cur + dy;
        if (want >= 0 && want < (int)item.options.size()) applyOption(h, s, item.options[want]);
    }
    if (!s.open && s.alpha <= 0) { s.menu = nullptr; return; }

    float k = 1 - std::exp(-dt / 0.055f);
    s.scroll += (slot - s.scroll) * k;
    s.column += (cur - s.column) * k;

    view.alpha = s.alpha;
    view.name = item.name;
    view.value = item.options[cur].label;
    for (size_t i = 0; i < a.size(); i++) {
        float d = (float)i - s.scroll, ad = std::fabs(d);
        float al = std::min(1.0f, std::max(0.0f, (5.6f - ad) / 2.4f));
        if (al <= 0) continue;
        float near_ = std::max(0.0f, 1 - ad);
        const Item& it = s.menu->items[a[i]];
        if ((int)i != slot) {
            const Option& o = it.options[currentOption(h, it)];
            view.tiles.push_back({o.icon, o.dim, d, 0, near_, al});
            continue;
        }
        for (size_t j = 0; j < it.options.size(); j++) {
            float y = (float)j - s.column, ay = std::fabs(y);
            float ca = (int)j == cur ? 1.0f : std::max(0.0f, 1 - 2.5f * ad) * std::min(1.0f, std::max(0.0f, 2.6f - ay));
            if (ca > 0) view.tiles.push_back({it.options[j].icon, it.options[j].dim, d, y, near_ * std::max(0.0f, 1 - ay), al * ca});
        }
    }
}
