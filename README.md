# OmsiBetterControl

Xbox-Controller-Mod für das originale OMSI 2 (Version 2.3.004). Funktioniert mit jedem Controller im XInput-Modus.

## Installation

Auf GitHub **Code → Download ZIP** wählen, entpacken und `mod\Installieren.bat` doppelklicken, zum Entfernen `mod\Deinstallieren.bat`. OMSI muss dabei geschlossen sein.
Im Spiel ist nichts einzustellen. Solange der Controller verbunden ist, schaltet die Mod OMSIs eigene Controllersteuerung ab.

## Steuerung

| Eingabe | Funktion |
|---|---|
| Linker Stick | Dreht das Lenkrad. Der Ausschlag bestimmt das Tempo, nicht die Position. Loslassen: Lenkrad bleibt stehen |
| RT / LT | Gas / Bremse, stufenlos |
| Rechter Stick | Kamera |
| R3 / L3 | Blick zurücksetzen / Hupe |
| A / B | Tür 1 / Tür 2 |
| **X halten** | Schnellmenü Fahrer (siehe unten), kurz antippen: Haltestellenbremse |
| **Y halten** | Schnellmenü Fahrgäste, kurz antippen: Feststellbremse |
| LB / RB | Blinker links / rechts, nochmal drücken = aus |
| Steuerkreuz hoch / links / runter / rechts | D / N / R / Scheinwerfer |
| Menü | Motor starten (halten) |
| Ansicht | Kameraansicht wechseln |

## Schnellmenü

![Schnellmenü](docs/schnellmenue.png)

X oder Y gedrückt halten und mit dem Steuerkreuz bedienen: links/rechts wählt die Funktion, hoch/runter schaltet sofort um. Loslassen schließt das Menü. Lenken, Gas und Bremse gehen dabei weiter.

- **X:** Batterie, Fahrerlicht, Scheibenwischer, Feststellbremse, **Gangwahlschalter** (Start), Motor, Blinker, Licht, Fernlicht, Warnblinker, Nebelschlussleuchte, Traktionskontrolle
- **Y:** Kneeling, Innenlicht oben und unten, **Haltestellenbremse** (Start), Tür 1, Tür 2, Kinderwagen

Das Menü zeigt den echten Zustand des Busses. Was ein Bus nicht hat, wird ausgeblendet. Abschalten: `Schnellmenue=0` in der INI.

## Zweite Tastenebene

**Ansicht halten** und dazu:

| Taste | Funktion |
|---|---|
| A / B | Batterie-Trennschalter / Warnblinker |
| X / Y | Innenlicht / Fahrerlicht |
| LB / RB | Fernlicht / Standlicht |
| Steuerkreuz hoch / runter | Wischer / Intervallwischer |
| Steuerkreuz links / rechts | Fahrerkamera wechseln |

Manche Busse verwenden andere Ereignisnamen. Dann passiert bei der Taste nichts.

## Einstellen

`plugins\OmsiBetterControl.ini` im OMSI-Ordner ändern und speichern. Das laufende Spiel übernimmt es nach etwa 1 Sekunde.

- Lenkung zu schnell oder zu langsam: `Geschwindigkeit`
- Bei hohem Tempo zu träge: `HalbesTempoBei` oder `MindestAnteil` erhöhen
- Lenkrad soll auch beim Fahren exakt stehen bleiben: `Ruecklauf=0`

## Bei Problemen

`plugins\OmsiBetterControl.log` zeigt, ob die OMSI-Version passt und der Controller gefunden wurde.
Ist in OMSI die Maussteuerung aktiv, lenkt die Maus statt des Controllers.

## Selbst bauen

`build.bat` (Visual Studio mit C++) baut die DLL nach `mod\plugins` und führt die Tests aus.
Die Spieladressen stammen aus der Analyse der `Omsi.exe` und der Dokumentation von
[OmsiHook](https://github.com/space928/Omsi-Extensions).
