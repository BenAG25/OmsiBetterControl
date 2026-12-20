# OmsiBetterControl

Xbox-Controller-Mod für das originale OMSI 2 (Version 2.3.004). Funktioniert mit jedem Controller im XInput-Modus.

## Installation

Auf GitHub **Code → Download ZIP** wählen, entpacken und `mod\Installieren.bat` doppelklicken, zum Entfernen `mod\Deinstallieren.bat`. OMSI muss dabei geschlossen sein.
Im Spiel ist nichts einzustellen. Solange der Controller verbunden ist, schaltet die Mod OMSIs eigene Controllersteuerung ab.

## Steuerung (optimale Xbox-Belegung)

| Eingabe | Funktion |
|---|---|
| Linker Stick | Dreht das Lenkrad. Der Ausschlag bestimmt das Tempo, nicht die Position. Loslassen: Lenkrad bleibt stehen |
| RT / LT | Gas / Bremse, stufenlos |
| Rechter Stick | Kamera |
| R3 (rechten Stick drücken) | Kamera innen / außen |
| L3 (linken Stick drücken) | Hupe |
| LB / RB | Blinker links / rechts, nochmal drücken = aus |
| Steuerkreuz hoch | 1. Tür auf / zu |
| Steuerkreuz rechts | 2. Tür auf / zu |
| Steuerkreuz runter | 3. Tür auf / zu |
| Steuerkreuz links | alle Türen auf / zu |
| **X halten** | Schnellmenü Fahrgäste, kurz antippen: Haltestellenbremse |
| **Y halten** | Schnellmenü Fahrer, kurz antippen: Feststellbremse |
| **Ansicht + Menü zusammen** | Einstellungen |
| B | Feststellbremse an / aus |
| **Ansicht antippen** | Fahrplanauswahl |
| **Menü antippen** | Aktuelle Fahrt |
| A | frei |

Die Türen laufen automatisch: Die Mod zieht zum Öffnen die Haltestellenbremse an und löst sie, wenn alle Türen zu sind.
Drückst du beim Ausrollen (unter 15 km/h), öffnet die Tür, sobald der Bus steht. Hintere Türen schließen bei manchen Bussen
mit etwa 3 Sekunden Verzögerung, wie im Bus vorgesehen. Hat der Bus keinen Strom, erscheint ein Hinweis.
Wie die Türen geschaltet werden, liest die Mod aus den Dateien des Busses. Geprüft mit dem MAN NL/NG und dem Setra aus dem Add-on Thüringer Wald.

Solange du den Controller benutzt, ist der Mauszeiger ausgeblendet. Sobald du die Maus bewegst, ist er wieder da.

## Fahrplan

**Ansicht antippen** öffnet die Fahrplanauswahl: alle Fahrten der Karte mit Uhrzeit, Linie und Ziel, filterbar nach Tag, Linie und Uhrzeit. Kennst du Linie und Kurs, tipp sie einfach ein (z. B. `732 101`) und drück Enter.
Auf Wunsch stellt die Mod dabei die Uhr auf kurz vor Abfahrt, setzt den Bus an die erste Haltestelle und stellt das IBIS ein.

![Fahrplanauswahl](docs/fahrplan.png)

![Suche nach Linie und Kurs](docs/suche.png)

**Menü antippen** öffnet die aktuelle Fahrt: nächster Halt, Fortschritt, Verspätung oder Verfrühung, alle Haltestellen und „Fahrplan entfernen“.
Das Fenster kann beim Fahren offen bleiben.

Auf der **Tastatur** (auch ohne Controller): **U** = Fahrplanauswahl, **I** = aktuelle Fahrt. Die Tasten änderst du in der INI unter `[Tastatur]`.

| Im Fenster | Tastatur | Controller |
|---|---|---|
| auswählen | Pfeiltasten | Steuerkreuz |
| voriges / nächstes Feld | Shift+Tab / Tab | LB / RB |
| übernehmen / ankreuzen | Enter / Leertaste | A |
| schließen | Esc | B |
| zurück ins Spiel, Fenster „Aktuelle Fahrt“ bleibt offen | I | Menü |

Gut zu wissen:
- Das Datum lässt OMSI im laufenden Spiel nicht ändern. Fahrten eines anderen Wochentags kannst du trotzdem fahren.
- Nach dem Wechsel von Uhrzeit oder Ort lädt OMSI die Umgebung neu. Das Spiel steht dabei je nach Karte bis zu etwa einer Minute.
- Beim Umsetzen zieht die Mod die Feststellbremse an. Steht an der Haltestelle schon ein Bus, kommst du dahinter.
- Das IBIS wird eingestellt, sobald der Bus Strom hat. Geprüft mit dem MAN NL/NG (IBIS) und dem Setra (AFR) aus dem Add-on Thüringer Wald. Fahrten, die in der Hof-Datei des Busses fehlen, musst du von Hand einstellen.

## Schnellmenü

![Schnellmenü](docs/schnellmenue.png)

X oder Y gedrückt halten und mit dem Steuerkreuz bedienen: links/rechts wählt die Funktion, hoch/runter schaltet sofort um. Loslassen schließt das Menü. Lenken, Gas und Bremse gehen dabei weiter.

- **Y:** Batterie, Fahrerlicht, Scheibenwischer, Feststellbremse, **Gangwahlschalter** (Start), Motor (Aus, Zündung, An), Blinker, Licht, Fernlicht, Warnblinker, Nebelschlussleuchte, Traktionskontrolle
- **X:** Kneeling, Innenlicht oben und unten, **Haltestellenbremse** (Start), Tür 1, Tür 2, Kinderwagen

Das Menü zeigt den echten Zustand des Busses. Was ein Bus nicht hat, wird ausgeblendet. Abschalten: `Schnellmenue=0` in der INI.

## Strom plötzlich weg?

OMSI zählt jeden Rempler zusammen. Irgendwann fallen Strom, Motor oder Getriebe aus, obwohl alle Schalter noch auf „An“ stehen. Blinker und Türen gehen dann nicht mehr.
Die Mod meldet das und repariert den Bus: Taste **J** drücken, oder **Y** halten und **Reparieren** wählen (der Punkt erscheint nur bei einem Schaden).

## Tür geht nicht auf?

Viele Bustüren laufen mit Druckluft. Ist zu wenig davon da, sagt die Mod das: Motor starten und kurz laufen lassen.

## Bus lässt sich nicht laden?

Ändert sich bei laufendem OMSI eine Windows-Einstellung, übernimmt OMSI das deutsche Komma als Dezimalzeichen und kann danach keine Busdateien mehr lesen (`it is invalid` in der logfile.txt). Die Mod verhindert das.

## Einstellungen im Spiel

Ansicht und Menü (die zwei kleinen Tasten in der Mitte) gleichzeitig drücken. Steuerkreuz wählt, A schaltet um, B schließt.
Dort lassen sich Belegung, Schnellmenü, Lenkung, Pedale, Kamera, Mauszeiger und Tasten an- und ausschalten. Alles wird gespeichert.

## Eigene Belegung

Ist „Optimale Xbox-Belegung“ aus, gelten die Abschnitte `[Tasten]` und `[TastenMitAnsicht]` der INI (zweite Ebene: Ansicht halten).
Voreingestellt sind dort Türflügel auf A/B, Gänge auf dem Steuerkreuz und Motorstart auf Menü.

Manche Busse verwenden andere Ereignisnamen. Dann passiert bei der Taste nichts.

## Feineinstellung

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

## Lizenz

© 2026 BenAG25, alle Rechte vorbehalten. Private Nutzung ist kostenlos erlaubt, Verändern und Weitergeben nicht.
In Videos und Streams muss die Mod genannt werden. Details: [LICENSE.txt](LICENSE.txt)
