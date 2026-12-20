// Zwei normale Windows-Fenster im Stil der OMSI-Dialoge: "Fahrplan auswaehlen" und "Aktuelle Fahrt".
// Wird von plugin.cpp nach timetable.h eingebunden. Die Fenster merken sich nur Wuensche;
// ausgefuehrt wird alles in step(), also an derselben Stelle wie der Rest des Plugins.
#pragma once
#include <commctrl.h>
#include "ibis.h"

namespace ui {

struct Run { int line, tour, entry, start, end; std::wstring lineName, tourName, from, to; };
struct Wish { bool start = false, remove = false; int line = -1, tour = -1, entry = -1; bool time = false, place = false, ibis = false; };

enum : int { C_DAY = 100, C_LINE, C_FROM, C_RUNS, C_STOPS, C_TIME, C_PLACE, C_IBIS, C_INFO, C_TITLE, C_SUB, C_BAR, C_DELAY, C_NEXT, C_HELP, C_REMOVE, C_OTHER, C_LABEL, C_SEARCH };

static HWND g_select = nullptr, g_trip = nullptr;
static HHOOK g_keyHook = nullptr;
static std::vector<Run> g_all, g_shown;
static std::vector<std::wstring> g_lineNames;
static int g_day = -1, g_from = 1;              // -1 heute, 0..6 Montag..Sonntag, 7 Feiertag, 8 alle; Uhrzeit: 0 ganzer Tag, 1 ab jetzt, 2.. ab Stunde
static std::wstring g_line;                     // leer = alle
static std::wstring g_search;                   // Suchfeld: "732 101" = Linie und Kurs, "101" = Linie oder Kurs
static bool g_otherDay = false;                 // gesuchter Kurs faehrt am gewaehlten Tag nicht
static bool g_optTime = true, g_optPlace = true, g_optIbis = true;
static Wish g_wish;
static bool g_wantSelect = false, g_wantTrip = false, g_fillStops = false;
static COLORREF g_delayColor = 0;

static const wchar_t* const DAYS[] = {L"Montag", L"Dienstag", L"Mittwoch", L"Donnerstag", L"Freitag", L"Samstag", L"Sonntag", L"Feiertag"};

static std::wstring clock(int sec) {
    wchar_t b[16];
    sec = ((sec % 86400) + 86400) % 86400;
    swprintf_s(b, L"%02d:%02d", sec / 3600, sec / 60 % 60);
    return b;
}
static std::wstring minutes(int sec) {
    wchar_t b[32];
    sec = std::abs(sec);
    if (sec >= 3600) swprintf_s(b, L"%d:%02d Std.", sec / 3600, sec / 60 % 60); else swprintf_s(b, L"%d:%02d min", sec / 60, sec % 60);
    return b;
}

static HINSTANCE self() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&self, &m);
    return m;
}
static HWND active() {
    HWND h = GetActiveWindow();
    return h && (h == g_select || h == g_trip) ? h : nullptr;
}
static void setText(HWND d, int id, const std::wstring& s) {    // nur bei Aenderung, sonst flackert es
    wchar_t b[300] = L"";
    GetDlgItemTextW(d, id, b, 300);
    if (s != b) SetDlgItemTextW(d, id, s.c_str());
}

// ---------------------------------------------------------------- Daten
static void collect() {
    g_all.clear();
    g_lineNames.clear();
    for (int l = 0; l < tt::count(tt::lines()); l++) {
        const tt::Line& line = tt::lines()[l];
        if (!line.userAllowed) continue;
        std::wstring name = tt::text(line.name);
        bool any = false;
        for (int t = 0; t < tt::count(line.tours); t++) {
            const tt::Tour& tour = line.tours[t];
            if (tour.invalid) continue;
            for (int e = 0; e < tt::count(tour.entries); e++) {
                const tt::Entry& en = tour.entries[e];
                tt::Trip* trip = tt::tripOf(&en);
                int n = trip ? tt::count(trip->stops) : 0;
                tt::Profile* p = trip ? tt::at(trip->profiles, en.profile) : nullptr;
                if (n < 2 || !p) continue;
                tt::StopTime* last = tt::at(p->times, n - 1);
                std::wstring shown = tt::text(trip->line);
                g_all.push_back({l, t, e, (int)en.start, (int)(en.start + (last ? last->arr : p->total)), shown.empty() ? name : shown,
                                 tt::text(tour.name), tt::text(trip->stops[0].name), tt::text(trip->target)});
                if (g_all.back().to.empty()) g_all.back().to = tt::text(trip->stops[n - 1].name);
                any = true;
            }
        }
        if (any) for (size_t i = g_all.size(); i-- > 0 && g_all[i].line == l;)
            if (std::find(g_lineNames.begin(), g_lineNames.end(), g_all[i].lineName) == g_lineNames.end()) g_lineNames.push_back(g_all[i].lineName);
    }
    std::stable_sort(g_all.begin(), g_all.end(), [](const Run& a, const Run& b) { return a.start < b.start; });
    std::sort(g_lineNames.begin(), g_lineNames.end(), [](const std::wstring& a, const std::wstring& b) {
        int x = _wtoi(a.c_str()), y = _wtoi(b.c_str());         // 5, 13, 92E statt 13, 5, 92E
        return (x ? x : 1 << 30) != (y ? y : 1 << 30) ? (x ? x : 1 << 30) < (y ? y : 1 << 30) : a < b;
    });
}
static std::vector<std::wstring> words(const std::wstring& s) {       // "101 - 725501" -> 101, 725501
    std::vector<std::wstring> w(1);
    for (wchar_t c : s) if (iswalnum(c)) w.back() += (wchar_t)towlower(c); else if (!w.back().empty()) w.emplace_back();
    if (w.back().empty()) w.pop_back();
    for (auto& x : w) while (x.size() > 1 && x[0] == L'0' && iswdigit(x[1])) x.erase(0, 1);      // Kurs 01 = 1
    return w;
}
static int hit(const std::wstring& text, const std::wstring& q) {      // 2 = ganzes Wort, 1 = faengt so an, 0 = nein
    int best = 0;
    for (auto& w : words(text)) if (!w.compare(0, q.size(), q)) best = std::max(best, w.size() == q.size() ? 2 : 1);
    return best;
}
static int score(const Run& r, const std::vector<std::wstring>& q) {    // 0 = passt nicht, sonst je genauer desto hoeher
    if (q.size() == 1) return std::max(hit(r.lineName, q[0]), hit(r.tourName, q[0]));
    auto both = [&](size_t line) {                                      // Linie zuerst, der Rest ist der Kurs
        int n = hit(r.lineName, q[line]);
        if (!n) return 0;
        n *= 10;
        for (size_t i = 0; i < q.size(); i++) if (i != line) { int h = hit(r.tourName, q[i]); if (!h) return 0; n += h; }
        return n;
    };
    return std::max(both(0), both(q.size() - 1));
}
static int fromTime() { return g_from == 0 ? 0 : g_from == 1 ? (int)tt::now() : (g_from - 2) * 3600; }
static bool onDay(const Run& r, int day) { tt::Tour* t = tt::tour(r.line, r.tour); return t && (day == 8 || tt::runsOn(*t, day < 0 ? tt::dayToday() : day)); }
static std::vector<std::wstring> query() {
    auto q = words(g_search);
    q.erase(std::remove_if(q.begin(), q.end(), [](const std::wstring& w) { return w == L"linie" || w == L"kurs" || w == L"umlauf"; }), q.end());
    return q;
}
static void filter() {
    g_shown.clear();
    g_otherDay = false;
    auto q = query();
    if (q.empty()) {
        for (const Run& r : g_all) if ((g_line.empty() || r.lineName == g_line) && r.start >= fromTime() && onDay(r, g_day)) g_shown.push_back(r);
        return;
    }
    // Suche: ganzer Tag; erst in der gewaehlten Linie, dann in allen, zuletzt an allen Tagen. Nur die genauesten Treffer
    for (int pass = 0; pass < 3 && g_shown.empty(); pass++) {
        int best = 1;
        for (const Run& r : g_all) {
            int n = (pass || g_line.empty() || r.lineName == g_line) && onDay(r, pass == 2 ? 8 : g_day) ? score(r, q) : 0;
            if (n > best) { best = n; g_shown.clear(); }
            if (n == best) g_shown.push_back(r);
        }
        g_otherDay = pass == 2 && !g_shown.empty();
    }
}

// ---------------------------------------------------------------- Bausteine
static HWND add(HWND d, const wchar_t* cls, const wchar_t* text, DWORD style, int id, int x, int y, int w, int h, DWORD ex = 0) {
    RECT r = {x, y, x + w, y + h};
    MapDialogRect(d, &r);
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, r.left, r.top, r.right - r.left, r.bottom - r.top, d, (HMENU)(INT_PTR)id, self(), nullptr);
    if (c) SendMessageW(c, WM_SETFONT, SendMessageW(d, WM_GETFONT, 0, 0), 0);
    return c;
}
static void column(HWND list, int i, const wchar_t* name, int du, int fmt = LVCFMT_LEFT) {
    RECT r = {0, 0, du, 0};
    MapDialogRect(GetParent(list), &r);
    LVCOLUMNW c = {LVCF_TEXT | LVCF_WIDTH | LVCF_FMT, fmt, (int)r.right, (LPWSTR)name};
    SendMessageW(list, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
}
static void put(HWND list, int row, int col, const std::wstring& s) {
    LVITEMW it = {};
    it.iSubItem = col; it.pszText = (LPWSTR)s.c_str();
    SendMessageW(list, LVM_SETITEMTEXTW, row, (LPARAM)&it);
}
static void cell(HWND list, int row, int col, const std::wstring& s) {
    LVITEMW it = {};
    it.mask = LVIF_TEXT; it.iItem = row; it.pszText = (LPWSTR)s.c_str();
    if (!col) SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&it); else put(list, row, col, s);
}
static int selected(HWND list) { return (int)SendMessageW(list, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED); }
static void selectRow(HWND list, int row) {
    LVITEMW it = {};
    it.stateMask = it.state = LVIS_SELECTED | LVIS_FOCUSED;
    SendMessageW(list, LVM_SETITEMSTATE, row, (LPARAM)&it);
    SendMessageW(list, LVM_ENSUREVISIBLE, row, FALSE);
}
static const DWORD LIST = WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS;

static bool realKey(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static bool (*g_keyDown)(int) = realKey;
// Mit Esc oder Enter geschlossen: erst zu, wenn die Taste losgelassen ist. Sonst sieht OMSI sie noch und oeffnet sein eigenes Menue.
static HWND g_closing = nullptr;
static bool closeKeyHeld() { return g_keyDown(VK_ESCAPE) || g_keyDown(VK_RETURN) || g_keyDown(VK_SPACE); }
static void closeSoon(HWND d) { if (closeKeyHeld()) g_closing = d; else DestroyWindow(d); }

// ---------------------------------------------------------------- Fenster 1: Fahrplan auswaehlen
static void fillRuns(HWND d) {
    filter();
    HWND l = GetDlgItem(d, C_RUNS);
    SendMessageW(l, LVM_SETITEMCOUNT, g_shown.size(), 0);
    int row = 0;                                    // bei der Suche steht der ganze Tag da: die naechste Abfahrt waehlen
    if (!query().empty()) while (row < (int)g_shown.size() && g_shown[row].start < fromTime()) row++;
    if (!g_shown.empty()) selectRow(l, row < (int)g_shown.size() ? row : 0);
    InvalidateRect(l, nullptr, TRUE);
    g_fillStops = true;
    wchar_t b[200];
    if (g_shown.empty() && !query().empty()) swprintf_s(b, L"Nichts gefunden. Tipp erst die Linie, dann ein Leerzeichen und den Kurs, z. B. 732 101.");
    else if (g_otherDay) swprintf_s(b, L"%d Fahrten. Achtung: am gew\u00E4hlten Tag f\u00E4hrt dieser Kurs nicht, er steht hier f\u00FCr andere Tage.", (int)g_shown.size());
    else if (g_shown.empty()) swprintf_s(b, L"Keine Fahrten gefunden. Stell oben einen anderen Tag, eine andere Linie oder Uhrzeit ein.");
    else swprintf_s(b, L"%d Fahrten", (int)g_shown.size());
    setText(d, C_INFO, b);
    EnableWindow(GetDlgItem(d, IDOK), !g_shown.empty());
}
static void fillStops(HWND d) {
    HWND l = GetDlgItem(d, C_STOPS);
    int row = selected(GetDlgItem(d, C_RUNS));
    SendMessageW(l, WM_SETREDRAW, FALSE, 0);
    SendMessageW(l, LVM_DELETEALLITEMS, 0, 0);
    if (row >= 0 && row < (int)g_shown.size()) {
        const Run& r = g_shown[row];
        int i = 0;
        for (auto& h : tt::halts(tt::entry(r.line, r.tour, r.entry))) {
            cell(l, i, 0, h.through ? L"\u2013" : clock((int)h.dep));
            cell(l, i++, 1, h.name);
        }
    }
    SendMessageW(l, WM_SETREDRAW, TRUE, 0);
}
static void initSelect(HWND d) {
    collect();
    add(d, L"STATIC", L"Tag:", 0, C_LABEL, 7, 9, 16, 9);
    HWND day = add(d, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, C_DAY, 24, 7, 110, 160);
    add(d, L"STATIC", L"Linie:", 0, C_LABEL, 144, 9, 20, 9);
    HWND line = add(d, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, C_LINE, 166, 7, 70, 200);
    add(d, L"STATIC", L"Abfahrt:", 0, C_LABEL, 246, 9, 28, 9);
    HWND from = add(d, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, C_FROM, 276, 7, 78, 200);
    add(d, L"STATIC", L"Suche (Linie Kurs):", 0, C_LABEL, 364, 9, 64, 9);
    g_search.clear();
    SendMessageW(add(d, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, C_SEARCH, 430, 7, 73, 12, WS_EX_CLIENTEDGE), EM_SETLIMITTEXT, 40, 0);
    HWND runs = add(d, WC_LISTVIEWW, L"", LIST | LVS_OWNERDATA, C_RUNS, 7, 24, 347, 178, WS_EX_CLIENTEDGE);
    HWND stops = add(d, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_NOSORTHEADER, C_STOPS, 360, 24, 143, 178, WS_EX_CLIENTEDGE);
    add(d, L"STATIC", L"", SS_NOPREFIX, C_INFO, 7, 206, 347, 9);
    add(d, L"BUTTON", L"Uhrzeit auf kurz vor der Abfahrt stellen", WS_TABSTOP | BS_AUTOCHECKBOX, C_TIME, 7, 219, 170, 10);
    add(d, L"BUTTON", L"Bus an die erste Haltestelle stellen", WS_TABSTOP | BS_AUTOCHECKBOX, C_PLACE, 7, 231, 170, 10);
    add(d, L"BUTTON", L"IBIS automatisch einstellen", WS_TABSTOP | BS_AUTOCHECKBOX, C_IBIS, 7, 243, 170, 10);
    add(d, L"BUTTON", L"Fahrplan \u00FCbernehmen", WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, 360, 239, 84, 14);
    add(d, L"BUTTON", L"Abbrechen", WS_TABSTOP, IDCANCEL, 449, 239, 54, 14);
    add(d, L"STATIC", L"Controller: Steuerkreuz = ausw\u00E4hlen, LB/RB = n\u00E4chstes Feld, A = \u00FCbernehmen oder ankreuzen, B = schlie\u00DFen\nTastatur: Pfeiltasten = ausw\u00E4hlen, Tab = n\u00E4chstes Feld, Leertaste = ankreuzen, Enter = \u00FCbernehmen, Esc = schlie\u00DFen\nSuche: einfach Linie und Kurs tippen, z. B. 732 101, dann Enter. Nur eine Zahl findet Linie oder Kurs.", SS_NOPREFIX, C_HELP, 7, 259, 496, 27);

    auto item = [](HWND c, const std::wstring& s) { SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)s.c_str()); };
    wchar_t b[100];
    swprintf_s(b, L"Heute (%s, %02d.%02d.%d)", DAYS[tt::dayToday()], mem<int>(G_MONTHDAY), mem<u8>(G_MONTH), mem<int>(G_YEAR));
    item(day, b);
    for (const wchar_t* n : DAYS) item(day, n);
    item(day, L"Alle Tage");
    SendMessageW(day, CB_SETCURSEL, g_day + 1, 0);
    item(line, L"Alle Linien");
    int sel = 0;
    for (size_t i = 0; i < g_lineNames.size(); i++) { item(line, g_lineNames[i]); if (g_lineNames[i] == g_line) sel = (int)i + 1; }
    if (!sel) g_line.clear();
    SendMessageW(line, CB_SETCURSEL, sel, 0);
    item(from, L"Ganzer Tag");
    item(from, L"Ab jetzt (" + clock((int)tt::now()) + L")");
    for (int i = 0; i < 24; i++) item(from, L"Ab " + clock(i * 3600));
    SendMessageW(from, CB_SETCURSEL, g_from, 0);

    for (HWND l : {runs, stops}) SendMessageW(l, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    column(runs, 0, L"Abfahrt", 36); column(runs, 1, L"Linie", 26); column(runs, 2, L"Von", 91); column(runs, 3, L"Nach", 92);
    column(runs, 4, L"Ankunft", 37); column(runs, 5, L"Kurs", 44);
    column(stops, 0, L"Zeit", 26); column(stops, 1, L"Haltestelle", 98);
    CheckDlgButton(d, C_TIME, g_optTime); CheckDlgButton(d, C_PLACE, g_optPlace); CheckDlgButton(d, C_IBIS, g_optIbis);
    fillRuns(d);
    SetFocus(runs);
}
static void accept(HWND d) {
    int row = selected(GetDlgItem(d, C_RUNS));
    if (row < 0 || row >= (int)g_shown.size()) return;
    const Run& r = g_shown[row];
    g_wish = Wish();
    g_wish.start = true;
    g_wish.line = r.line; g_wish.tour = r.tour; g_wish.entry = r.entry;
    g_wish.time = g_optTime; g_wish.place = g_optPlace; g_wish.ibis = g_optIbis;
    closeSoon(d);
}
static INT_PTR CALLBACK selectProc(HWND d, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_INITDIALOG: g_select = d; initSelect(d); return FALSE;
        case WM_DESTROY: g_select = nullptr; return TRUE;
        case WM_CLOSE: DestroyWindow(d); return TRUE;
        case WM_COMMAND: {
            int id = LOWORD(w), sel = HIWORD(w) == CBN_SELCHANGE ? (int)SendMessageW((HWND)l, CB_GETCURSEL, 0, 0) : 0;
            if (HIWORD(w) == CBN_SELCHANGE && sel >= 0) {
                if (id == C_DAY) g_day = sel - 1;
                if (id == C_LINE) {
                    g_line = sel && sel <= (int)g_lineNames.size() ? g_lineNames[sel - 1] : L"";
                    if (!g_search.empty()) SetDlgItemTextW(d, C_SEARCH, L"");      // neue Linie gewaehlt: Suche ist erledigt
                }
                if (id == C_FROM) g_from = sel;
                fillRuns(d);
            }
            if (id == C_SEARCH && HIWORD(w) == EN_CHANGE) {
                wchar_t b[64] = L"";
                GetDlgItemTextW(d, C_SEARCH, b, 64);
                g_search = b;
                fillRuns(d);
            }
            if (id == C_TIME) g_optTime = IsDlgButtonChecked(d, id) != 0;
            if (id == C_PLACE) g_optPlace = IsDlgButtonChecked(d, id) != 0;
            if (id == C_IBIS) g_optIbis = IsDlgButtonChecked(d, id) != 0;
            if (id == IDOK) accept(d);
            if (id == IDCANCEL) closeSoon(d);
            return TRUE;
        }
        case WM_NOTIFY: {
            NMHDR* n = (NMHDR*)l;
            if (n->idFrom != C_RUNS) return FALSE;
            if (n->code == LVN_GETDISPINFOW) {
                LVITEMW& it = ((NMLVDISPINFOW*)l)->item;
                if (!(it.mask & LVIF_TEXT) || !it.pszText || it.cchTextMax < 1) return TRUE;
                *it.pszText = 0;
                if (it.iItem < 0 || it.iItem >= (int)g_shown.size()) return TRUE;
                const Run& r = g_shown[it.iItem];
                std::wstring s = it.iSubItem == 0 ? clock(r.start) : it.iSubItem == 1 ? r.lineName : it.iSubItem == 2 ? r.from : it.iSubItem == 3 ? r.to : it.iSubItem == 4 ? clock(r.end) : r.tourName;
                wcsncpy_s(it.pszText, it.cchTextMax, s.c_str(), _TRUNCATE);
                return TRUE;
            }
            if (n->code == LVN_ODFINDITEMW || n->code == LVN_ODFINDITEMA) { SetWindowLongPtrW(d, DWLP_MSGRESULT, -1); return TRUE; }     // Buchstaben springen nicht zur ersten Fahrt
            if (n->code == LVN_ITEMCHANGED) g_fillStops = true;
            if (n->code == NM_DBLCLK) accept(d);
            return TRUE;
        }
    }
    return FALSE;
}

// ---------------------------------------------------------------- Fenster 2: Aktuelle Fahrt
static int g_tripKey[4];
static HFONT g_bigFont = nullptr;
static void initTrip(HWND d) {
    std::fill(g_tripKey, g_tripKey + 4, -2);
    HWND title = add(d, L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS, C_TITLE, 7, 7, 206, 12);
    add(d, L"STATIC", L"", SS_NOPREFIX, C_SUB, 7, 21, 206, 9);
    HWND delay = add(d, L"STATIC", L"", SS_NOPREFIX, C_DELAY, 7, 34, 206, 12);
    add(d, L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS, C_NEXT, 7, 48, 206, 9);
    add(d, PROGRESS_CLASSW, L"", PBS_SMOOTH, C_BAR, 7, 60, 206, 8);
    HWND stops = add(d, WC_LISTVIEWW, L"", LIST | LVS_NOSORTHEADER, C_STOPS, 7, 73, 206, 140, WS_EX_CLIENTEDGE);
    add(d, L"BUTTON", L"Fahrplan entfernen", WS_TABSTOP, C_REMOVE, 7, 219, 70, 14);
    add(d, L"BUTTON", L"Anderer Fahrplan...", WS_TABSTOP, C_OTHER, 81, 219, 72, 14);
    add(d, L"BUTTON", L"Schlie\u00DFen", WS_TABSTOP, IDCANCEL, 159, 219, 54, 14);
    add(d, L"STATIC", L"Controller: LB/RB = Knopf w\u00E4hlen, A = dr\u00FCcken, B = schlie\u00DFen\nMen\u00FC = weiterfahren, das Fenster bleibt offen\nTastatur: Tab, Enter, Esc, I = weiterfahren", SS_NOPREFIX, C_HELP, 7, 237, 206, 27);
    LOGFONTW f = {};
    GetObjectW((HFONT)SendMessageW(d, WM_GETFONT, 0, 0), sizeof f, &f);
    f.lfHeight = f.lfHeight * 5 / 4;
    f.lfWeight = FW_BOLD;
    if (!g_bigFont) g_bigFont = CreateFontIndirectW(&f);
    for (HWND h : {title, delay}) SendMessageW(h, WM_SETFONT, (WPARAM)g_bigFont, 0);
    SendMessageW(stops, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    column(stops, 0, L"", 12); column(stops, 1, L"Haltestelle", 104); column(stops, 2, L"Plan", 30); column(stops, 3, L"Erwartet", 36);
    SetFocus(GetDlgItem(d, IDCANCEL));
}
// Was im Fenster steht, als reine Daten (so ist es ohne Fenster pruefbar)
struct Progress { bool planned = false, waiting = false; std::wstring title, sub, delay, next; int done = 0, total = 0; COLORREF color = 0; };
static Progress progress(u8* v) {
    Progress p;
    if (!v || !tt::planned(v)) {
        p.title = L"Kein Fahrplan";
        p.sub = L"Mit \"Anderer Fahrplan...\" eine Fahrt ausw\u00E4hlen.";
        return p;
    }
    p.planned = true;
    int line = field<int>(v, V_LINE), tour = field<int>(v, V_TOUR), e = field<int>(v, V_ENTRY), next = field<int>(v, V_NEXT_STOP);
    tt::Tour* t = tt::tour(line, tour);
    tt::Trip* trip = tt::at(tt::trips(), field<int>(v, V_TRIP));
    auto halts = tt::halts(tt::entry(line, tour, e));
    p.title = L"Linie " + (trip ? tt::text(trip->line) : L"?") + L" nach " + (trip ? tt::text(trip->target) : L"?");
    if (t) p.sub = L"Umlauf " + tt::text(t->name) + L", Fahrt " + std::to_wstring(e + 1) + L" von " + std::to_wstring(tt::count(t->entries));
    p.total = (int)halts.size();
    p.done = next < 0 ? p.total : std::min(next, p.total);
    if (p.total) p.sub += L", Haltestelle " + std::to_wstring(std::min(p.done + 1, p.total)) + L" von " + std::to_wstring(p.total);
    int late = field<int>(v, V_DELAY);               // Sekunden, negativ = zu frueh
    if (p.done >= p.total) { p.delay = L"Fahrt beendet"; p.color = RGB(0, 110, 0); return p; }
    const tt::Halt& h = halts[p.done];
    int s = std::abs(late) < 86400 ? late : 0;
    p.waiting = p.done == 0 && s <= 0;
    if (p.waiting) { p.delay = L"Abfahrt in " + minutes(s); p.color = RGB(0, 110, 0); }
    else if (s >= 60) { p.delay = L"Versp\u00E4tung: " + minutes(s); p.color = s >= 180 ? RGB(190, 0, 0) : RGB(180, 90, 0); }
    else if (s <= -60) { p.delay = L"Zu fr\u00FCh: " + minutes(s); p.color = RGB(0, 70, 180); }
    else { p.delay = L"P\u00FCnktlich"; p.color = RGB(0, 110, 0); }
    p.next = L"N\u00E4chster Halt: " + h.name + L" um " + clock((int)h.dep);
    float dist = field<float>(v, V_NEXT_DIST);
    if (dist > 20 && dist < 100000) {
        wchar_t b[40];
        if (dist < 950) swprintf_s(b, L", noch %d m", (int)(dist / 50 + 0.5f) * 50); else swprintf_s(b, L", noch %.1f km", dist / 1000);
        for (wchar_t* c = b + 1; *c; c++) if (*c == L'.') *c = L',';
        p.next += b;
    }
    return p;
}
static void updateTrip(HWND d, u8* v) {
    Progress p = progress(v);
    setText(d, C_TITLE, p.title); setText(d, C_SUB, p.sub); setText(d, C_NEXT, p.next);
    if (p.color != g_delayColor) { g_delayColor = p.color; InvalidateRect(GetDlgItem(d, C_DELAY), nullptr, TRUE); }
    setText(d, C_DELAY, p.delay);
    SendDlgItemMessageW(d, C_BAR, PBM_SETRANGE32, 0, std::max(1, p.total));
    if (SendDlgItemMessageW(d, C_BAR, PBM_GETPOS, 0, 0) != p.done) {     // Windows laesst den Balken nur vorwaerts langsam laufen, zurueck springt er
        SendDlgItemMessageW(d, C_BAR, PBM_SETRANGE32, 0, std::max(1, p.total) + 1);
        SendDlgItemMessageW(d, C_BAR, PBM_SETPOS, p.done + 1, 0);
        SendDlgItemMessageW(d, C_BAR, PBM_SETPOS, p.done, 0);
        SendDlgItemMessageW(d, C_BAR, PBM_SETRANGE32, 0, std::max(1, p.total));
    }
    EnableWindow(GetDlgItem(d, C_REMOVE), p.planned);

    HWND l = GetDlgItem(d, C_STOPS);
    int late = p.planned ? field<int>(v, V_DELAY) : 0;
    int key[4] = {p.planned ? field<int>(v, V_LINE) : -1, p.planned ? field<int>(v, V_TOUR) : -1, p.planned ? field<int>(v, V_ENTRY) : -1, p.done * 10000 + std::max(0, late) / 60};
    if (!memcmp(key, g_tripKey, sizeof key)) return;
    bool other = memcmp(key, g_tripKey, 3 * sizeof(int)) != 0, moved = other || key[3] / 10000 != g_tripKey[3] / 10000;
    memcpy(g_tripKey, key, sizeof key);
    SendMessageW(l, WM_SETREDRAW, FALSE, 0);
    if (other) SendMessageW(l, LVM_DELETEALLITEMS, 0, 0);
    if (p.planned) {
        auto halts = tt::halts(tt::entry(key[0], key[1], key[2]));
        for (int i = 0; i < (int)halts.size(); i++) {
            const tt::Halt& h = halts[i];
            if (other) { cell(l, i, 0, L""); cell(l, i, 1, h.name); cell(l, i, 2, h.through ? L"\u2013" : clock((int)h.dep)); }
            put(l, i, 0, i < p.done ? L"\u2713" : i == p.done ? L"\u25BA" : L"");
            put(l, i, 3, i < p.done || h.through ? L"" : clock((int)h.dep + std::max(0, late)));
        }
    }
    SendMessageW(l, WM_SETREDRAW, TRUE, 0);
    if (moved && p.done < p.total) selectRow(l, p.done);
}
static INT_PTR CALLBACK tripProc(HWND d, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_INITDIALOG: g_trip = d; initTrip(d); return FALSE;
        case WM_DESTROY: g_trip = nullptr; return TRUE;
        case WM_CLOSE: DestroyWindow(d); return TRUE;
        case WM_COMMAND:
            if (LOWORD(w) == C_REMOVE) g_wish.remove = true;
            if (LOWORD(w) == C_OTHER) g_wantSelect = true;
            if (LOWORD(w) == IDCANCEL) closeSoon(d);
            return TRUE;
        case WM_CTLCOLORSTATIC:
            if ((HWND)l != GetDlgItem(d, C_DELAY)) return FALSE;
            SetTextColor((HDC)w, g_delayColor);
            SetBkColor((HDC)w, GetSysColor(COLOR_BTNFACE));
            return (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
    }
    return FALSE;
}

// ---------------------------------------------------------------- Oeffnen und Bedienen
// Tabulator, Eingabe und Escape in Fenstern ohne eigene Nachrichtenschleife
// Ziffer in der Liste: ab ins Suchfeld. Pfeiltasten im Suchfeld: Liste bewegen (true: so weiterleiten)
static bool searchKey(HWND d, MSG* m) {
    HWND edit = d == g_select ? GetDlgItem(d, C_SEARCH) : nullptr;
    if (!edit) return false;
    if (m->message == WM_CHAR && m->wParam >= L'0' && m->wParam <= L'9' && m->hwnd != edit) {
        wchar_t cls[32] = L"";
        GetClassNameW(m->hwnd, cls, 32);
        if (!lstrcmpiW(cls, L"ComboBox")) return false;        // dort waehlt die Ziffer einen Eintrag
        SetFocus(edit);
        SendMessageW(edit, EM_SETSEL, 0, -1);
        m->hwnd = edit;
    }
    WPARAM k = m->wParam;
    if ((m->message != WM_KEYDOWN && m->message != WM_KEYUP) || m->hwnd != edit || (k != VK_UP && k != VK_DOWN && k != VK_PRIOR && k != VK_NEXT)) return false;
    m->hwnd = GetDlgItem(d, C_RUNS);
    return true;
}
static LRESULT CALLBACK keyHook(int code, WPARAM w, LPARAM l) {
    MSG* m = (MSG*)l;
    if (code == HC_ACTION && w == PM_REMOVE && m->message >= WM_KEYFIRST && m->message <= WM_KEYLAST) {
        HWND h = active();
        if (h && (m->hwnd == h || IsChild(h, m->hwnd)) && !searchKey(h, m) && IsDialogMessageW(h, m)) m->message = WM_NULL;
    }
    return CallNextHookEx(nullptr, code, w, l);
}
static HWND open(const wchar_t* title, int du, int dv, DLGPROC proc, bool right) {
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&ic);
    if (!g_keyHook) g_keyHook = SetWindowsHookExW(WH_GETMESSAGE, keyHook, nullptr, GetCurrentThreadId());
    // Leere Dialogvorlage: Stil, Groesse und Schrift; die Bedienelemente kommen in init...() dazu
    alignas(4) WORD t[128] = {};
    DLGTEMPLATE* dt = (DLGTEMPLATE*)t;
    dt->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_SETFONT | DS_MODALFRAME;
    dt->cx = (short)du; dt->cy = (short)dv;
    WORD* p = (WORD*)(dt + 1) + 2;
    for (const wchar_t* s = title; (*p++ = *s); s++) {}
    *p++ = 8;
    for (const wchar_t* s = L"Tahoma"; (*p++ = *s); s++) {}
    HWND owner = GetForegroundWindow();
    DWORD pid = 0;
    if (owner) GetWindowThreadProcessId(owner, &pid);
    if (pid != GetCurrentProcessId()) owner = nullptr;
    if (owner) if (HWND o = GetWindow(owner, GW_OWNER)) if (owner == g_select || owner == g_trip) owner = o;
    HWND h = CreateDialogIndirectParamW(self(), dt, owner, proc, 0);
    if (!h) return nullptr;
    RECT r, o = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    GetWindowRect(h, &r);
    if (owner) GetWindowRect(owner, &o);
    int w = r.right - r.left, ht = r.bottom - r.top;
    SetWindowPos(h, HWND_TOP, right ? o.right - w - 24 : (o.left + o.right - w) / 2, right ? o.top + 48 : (o.top + o.bottom - ht) / 2, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
    SetActiveWindow(h);
    return h;
}
static void openSelect() { if (g_select) SetActiveWindow(g_select); else open(L"Fahrplan ausw\u00E4hlen", 510, 291, selectProc, false); }
static void openTrip() { if (g_trip) SetActiveWindow(g_trip); else open(L"Aktuelle Fahrt", 220, 270, tripProc, true); }
static void closeAll() { if (g_select) DestroyWindow(g_select); if (g_trip) DestroyWindow(g_trip); }
static void shutdown() {
    closeAll();
    if (g_keyHook) { UnhookWindowsHookEx(g_keyHook); g_keyHook = nullptr; }
}

// Tastatur: Fenster oeffnen. Gleiche Taste nochmal: Auswahl zu; aktuelle Fahrt erst zurueck ins Spiel (Fenster bleibt), dann zu
struct Hotkey { int vk = 0; bool ctrl = false, shift = false, alt = false; };
static Hotkey parseKey(std::string s) {            // "U", "F10", "Strg+F"
    Hotkey k;
    for (char& c : s) c = (char)toupper((unsigned char)c);
    for (size_t p; (p = s.find('+')) != std::string::npos && p + 1 < s.size(); s.erase(0, p + 1)) {
        std::string m = s.substr(0, p);
        if (m == "STRG" || m == "CTRL") k.ctrl = true;
        else if (m == "ALT") k.alt = true;
        else if (m == "SHIFT" || m == "UMSCHALT") k.shift = true;
        else return Hotkey();
    }
    if (s.size() == 1 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= '0' && s[0] <= '9'))) k.vk = s[0];
    else if (s.size() > 1 && s[0] == 'F' && atoi(s.c_str() + 1) >= 1 && atoi(s.c_str() + 1) <= 12) k.vk = VK_F1 + atoi(s.c_str() + 1) - 1;
    return k;
}
static Hotkey g_keySelect, g_keyTrip, g_keyRepair;
static bool g_wantRepair = false;
static void keyboard(bool inBus) {
    if (g_closing && !closeKeyHeld()) { HWND d = g_closing; g_closing = nullptr; if (d == g_select || d == g_trip) DestroyWindow(d); }
    static bool was[3] = {};
    DWORD pid = 0;
    HWND front = GetForegroundWindow();
    if (front) GetWindowThreadProcessId(front, &pid);
    bool ours = pid == GetCurrentProcessId() || g_keyDown != realKey;
    for (int i = 0; i < 3; i++) {
        const Hotkey& k = i == 2 ? g_keyRepair : i ? g_keyTrip : g_keySelect;
        bool down = k.vk && ours && g_keyDown(k.vk) && g_keyDown(VK_CONTROL) == k.ctrl && g_keyDown(VK_SHIFT) == k.shift && g_keyDown(VK_MENU) == k.alt;
        bool hit = down && !was[i];
        was[i] = down;
        if (!hit || !inBus) continue;
        wchar_t cls[64] = L"";
        if (HWND f = GetFocus()) GetClassNameW(f, cls, 64);
        if (wcsstr(cls, L"Edit") || wcsstr(cls, L"Memo")) continue;     // in OMSI wird gerade Text eingegeben
        if (i == 2) { g_wantRepair = true; continue; }
        if (i == 0) { if (g_select) DestroyWindow(g_select); else g_wantSelect = true; }
        else if (!g_trip) g_wantTrip = true;
        else if (active() == g_trip) { if (HWND o = GetWindow(g_trip, GW_OWNER)) SetForegroundWindow(o); }
        else DestroyWindow(g_trip);
    }
}

static void sendKey(HWND h, int vk) { SendMessageW(h, WM_KEYDOWN, vk, 1); SendMessageW(h, WM_KEYUP, vk, 1 | 3u << 30); }

// Controller im Fenster. true: die Tasten gehoeren gerade dem Fenster, nicht dem Bus.
static bool pad(WORD now, WORD down, float dt) {
    static float repeat = 0;
    HWND d = active();
    if (!d) return false;
    const WORD dir = 0x0F;
    WORD step = down & dir;
    if (!(now & dir) || step) repeat = 0.4f;
    else if ((repeat -= dt) <= 0) { repeat = 0.06f; step = now & dir; }
    HWND f = GetFocus();
    wchar_t cls[32] = L"";
    if (f && IsChild(d, f)) GetClassNameW(f, cls, 32); else f = nullptr;
    bool button = !lstrcmpiW(cls, L"Button"), list = !lstrcmpiW(cls, WC_LISTVIEWW);
    HWND search = GetDlgItem(d, C_SEARCH);
    auto go = [&](bool back) {                      // das Suchfeld braucht eine Tastatur, der Controller ueberspringt es
        SendMessageW(d, WM_NEXTDLGCTL, back, FALSE);
        if (search && GetFocus() == search) SendMessageW(d, WM_NEXTDLGCTL, back, FALSE);
    };
    if (f && f == search) { f = GetDlgItem(d, C_RUNS); list = true; }
    if (down & BUTTON_MASK[B_B]) {
        if (f && SendMessageW(f, CB_GETDROPPEDSTATE, 0, 0) == TRUE && !button && !list) SendMessageW(f, CB_SHOWDROPDOWN, FALSE, 0);
        else DestroyWindow(d);
        return true;
    }
    if (down & BUTTON_MASK[B_START]) {
        if (d == g_trip) { if (HWND o = GetWindow(d, GW_OWNER)) SetForegroundWindow(o); }   // Fenster bleibt stehen, Controller faehrt wieder
        return true;
    }
    if (down & BUTTON_MASK[B_LB]) go(true);
    else if (down & BUTTON_MASK[B_RB]) go(false);
    else if (down & BUTTON_MASK[B_A]) { if (button) SendMessageW(f, BM_CLICK, 0, 0); else if (d == g_select) SendMessageW(d, WM_COMMAND, IDOK, 0); }
    else if (step && !f) go(false);
    else if (step & (BUTTON_MASK[B_UP] | BUTTON_MASK[B_LEFT])) { if (button) { if (down & dir) go(true); } else sendKey(f, list && (step & BUTTON_MASK[B_LEFT]) ? VK_PRIOR : VK_UP); }
    else if (step) { if (button) { if (down & dir) go(false); } else sendKey(f, list && (step & BUTTON_MASK[B_RIGHT]) ? VK_NEXT : VK_DOWN); }
    return true;
}

// ---------------------------------------------------------------- Ausfuehren
static Wish g_job;                              // laufender Auftrag
static int g_jobFrame = 0;
static bool g_braked = false; static int g_placeTry = 0; static Place g_place;
static ibis::Typer g_typer;
static const wchar_t* g_hint = L"";
static float g_hintTime = 0;
static void hint(const wchar_t* s, float t = 5) { g_hint = s; g_hintTime = t; }

static void startIbis(u8* v, const Run& r, const std::vector<std::wstring>& stops) {
    u8* type = field<u8*>(v, V_TYPE);
    const char* path = type ? field<const char*>(type, T_PATH) : nullptr;
    if (!path) return;
    std::string dir = g_dir + "..\\" + path;
    dir.resize(dir.find_last_of('\\') + 1);
    std::wstring name = tt::hofName(v);
    ibis::Hof h = ibis::findHof(dir, name);
    ibis::Match m = ibis::findRoute(h, r.lineName, r.to, stops);
    logf("IBIS: Hof %s, %d Routen, Route %d, Ziel %d (%.2f)", tt::narrow(name).c_str(), (int)h.routes.size(), m.code, m.terminus, m.score);
    g_typer.start(m, _wtoi(r.lineName.c_str()), g_doors.bus.driverCode);
}

static void step(u8* v, MenuHost& host, float dt) {
    g_hintTime -= dt;
    if (!v) { closeAll(); g_wish = g_job = Wish(); g_typer.active = g_wantSelect = g_wantTrip = false; return; }
    if (g_wantSelect) { g_wantSelect = false; openSelect(); }
    if (g_wantTrip) { g_wantTrip = false; openTrip(); }
    if (g_select && g_fillStops) { g_fillStops = false; fillStops(g_select); }

    if (g_wish.remove) {
        g_wish.remove = false;
        tt::remove(v);
        g_typer.active = false;
        g_placeTry = 0;
        hint(L"Fahrplan entfernt");
    }
    if (!g_closing && g_wish.start) {
        g_job = g_wish;
        g_wish = Wish();
        g_jobFrame = 0;
        g_typer.active = false;
    }
    if (g_job.start && ++g_jobFrame == 1) {
        if (g_job.time || g_job.place) hint(L"Einen Moment, OMSI l\u00E4dt die neue Uhrzeit und Umgebung ...");
        float brake;                                // sonst schiebt der eingelegte Gang den Bus beim Nachladen von der Haltestelle
        if (g_job.place && host.var("bremse_feststell", brake) && brake < 0.5f) { host.trigger("parking_brake_toggle"); g_braked = true; }
        else g_braked = false;
    }
    else if (g_job.start && g_jobFrame == 4) {      // erst muss der Hinweis im Bild sein, danach steht das Spiel kurz
        tt::Entry* e = tt::entry(g_job.line, g_job.tour, g_job.entry);
        if (e && g_job.time) tt::setTime(std::max(0, (int)e->start % 86400 - 120));
    } else if (g_job.start && g_jobFrame == 8) {    // die neue Uhrzeit braucht ein paar Bilder
        Wish j = g_job;
        g_job = Wish();
        bool found = false, ok2 = false;
        g_placeTry = 0;
        if (j.place) {
            tt::Trip* t = tt::tripOf(tt::entry(j.line, j.tour, j.entry));
            found = t && tt::stopPlace(tt::at(t->stops, 0), g_place);
            bool full = found && tt::occupied(v, g_place.tile, g_place.x, g_place.y, g_place.heading);
            // Meist der KI-Bus dieses Umlaufs. Er verschwindet beim Nachladen, so lange darf unser Bus ihn nicht beruehren
            ok2 = found && tt::place(v, g_place.tile, g_place.x, g_place.height + (full ? 40 : 0), g_place.y, g_place.heading);
            if (ok2 && full) g_placeTry = 1;
            logf("Bus umgestellt %d (gefunden %d, belegt %d)", ok2, found, full);
        }
        tt::remove(v);
        bool ok = tt::activate(v, j.line, j.tour, j.entry, 0);
        logf("Fahrplan: Linie %d Umlauf %d Fahrt %d, gesetzt %d", j.line, j.tour, j.entry, ok);
        hint(!ok ? L"Fahrplan konnte nicht gesetzt werden" : j.place && !ok2 ? L"Fahrplan gesetzt. Die erste Haltestelle wurde nicht gefunden, der Bus bleibt hier" : j.place && g_braked ? L"Fahrplan gesetzt, Feststellbremse ist angezogen" : L"Fahrplan gesetzt");
        if (ok && j.ibis)
            for (const Run& r : g_all)
                if (r.line == j.line && r.tour == j.tour && r.entry == j.entry) {
                    std::vector<std::wstring> stops;
                    for (auto& h : tt::halts(tt::entry(j.line, j.tour, j.entry))) stops.push_back(h.name);
                    startIbis(v, r, stops);
                    break;
                }
        if (ok && !g_trip) openTrip();
        if (g_trip) if (HWND o = GetWindow(g_trip, GW_OWNER)) SetForegroundWindow(o);      // gleich losfahren koennen
    }

    else if (g_placeTry && ++g_placeTry > 4) {      // Platz ist jetzt frei: absetzen
        g_placeTry = 0;
        float back = 0, a = g_place.heading * 3.14159265f / 180;
        while (back < 40 && tt::occupied(v, g_place.tile, g_place.x - std::sin(a) * back, g_place.y - std::cos(a) * back, g_place.heading)) back += 4;      // steht dort ein fremder Bus: dahinter
        bool ok = tt::place(v, g_place.tile, g_place.x - std::sin(a) * back, g_place.height, g_place.y - std::cos(a) * back, g_place.heading);
        logf("Bus abgesetzt %d, %.0f m hinter der Haltestelle", ok, back);
        if (back > 0) hint(L"An der Haltestelle steht noch ein anderer Bus, du stehst dahinter", 8);
    }

    if (g_typer.active) {
        static bool told = false;
        ibis::Result r = g_typer.step(host, dt);
        if (r == ibis::WAIT_POWER && !told) { told = true; hint(L"IBIS wird eingestellt, sobald der Bus Strom hat", 8); }
        if (r == ibis::DONE) { hint(L"IBIS ist eingestellt"); logf("IBIS eingestellt"); }
        if (r == ibis::GAVE_UP) { hint(L"IBIS: f\u00FCr diese Fahrt keine Route gefunden, bitte von Hand einstellen", 8); logf("IBIS: nicht eingestellt"); }
        if (r != ibis::WAIT_POWER) told = false;
    }
    static float timer = 0;
    if (g_trip && (timer -= dt) <= 0) { timer = 0.25f; updateTrip(g_trip, v); }
    else if (!g_trip) timer = 0;
}
}  // namespace ui
