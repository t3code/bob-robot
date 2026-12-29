# Projektstand BOB

Aus dem Übergabepaket vom 27.12.2026, abends. Danach nur noch hier gepflegt.

**Modell:** Artefakt „Vierbeiniger Laufroboter“, https://claude.ai/artifact/NK1aX8fTg9H4kYTocgDSzK (privat, nur mit dem Konto des Nutzers erreichbar)

## Wunsch: einfache Bearbeitung im Browser behalten

Der Nutzer möchte das 3D-Modell weiter so bequem bearbeiten wie bisher: im Browserfenster ein Teil anklicken und dazu sagen, was sich ändern soll, dazu drehen, Teile ausblenden, Gelenke bewegen, schneiden, messen. Ein eigenes Fenster neben VS Code ist in Ordnung.

- Das Modell bleibt deshalb das Artefakt vom Typ 3D Builds unter dem Link oben. Dasselbe Artefakt aktualisieren, kein neues anlegen, nicht in ein anderes CAD-Format umziehen.
- Er ändert auch direkt auf der Seite. Vor jeder eigenen Änderung den aktuellen Stand lesen und seine Änderungen übernehmen.
- Nie an zwei Stellen gleichzeitig am Modell arbeiten.
- Claude Code muss mit demselben claude.ai-Konto angemeldet sein (`/login`), nicht mit einem API-Schlüssel.
- Der Ordner `model/bauplan` ist eine Sicherung. Maßgeblich ist immer das Artefakt.

## So arbeiten wir

- Antworten auf Deutsch, locker und kurz.
- Bei einer Frage nur antworten und nichts am Modell ändern. Ändern erst, wenn es gewünscht ist.
- Genau das umsetzen, was gesagt wurde. Weitere Ideen nur kurz nennen, nicht ungefragt einbauen.
- Die Nahaufnahmen zählen: keine schmalen Restkanten, Stufen oder Spalte, Linien laufen parallel zur Nachbarkante.
- Stil: klare Kanten, leicht entschärft. Vertiefte Felder mit schrägen Flanken, überall dieselbe Formensprache. Kompakt.
- Nichts darf wackeln. Möglichst ohne Stützen drucken, die schöne Seite soll nicht unter unsauberen Überhängen leiden.
- Nach jeder Formänderung: auf Überschneidungen prüfen, Belastungstests neu rechnen, geänderte Druckdateien liefern und sagen, welche Platten neu sind.
- Vor jeder Änderung den aktuellen Stand der Artefakt-Seite lesen, dort wird auch direkt bearbeitet.

## Hardware

| Teil | Angabe |
|---|---|
| Controller | Waveshare ESP32-S3-Touch-AMOLED-1.64, Display oben, bündig, 4 Schrauben |
| Servos | 8 × Miuzei MF90, selbst nachgemessen |
| Servomaße | 18 mm vom Gehäuseboden bis unter die Laschen, Laschen 2,7 mm dick, Lochabstand rund 28 mm (gemessen 28,3, im Modell 27,6), 32,6 mm über die Laschen |
| Servokabel | 1,2 mm dick, kommt auf der Seite der **Achse** heraus (am echten MF90 bestätigt, 29.12.2026). Dort sitzt die Nut, im Rumpf also zu Bug und Heck hin |
| Servohebel | einarmig, 21,7 mm, Tasche 0,2 mm größer |
| Kugellager | F693ZZ, 3 × 8 × 4 mm mit Flansch |
| Augen | OLED 0,96 Zoll, 128 × 64 |
| Akku | 2 × 18650 nebeneinander, in Reihe (7,4 V), Schutzplatine und Sicherung nötig |
| Schutzplatine | HX-2S-A10, 40,8 × 8 × 2,1 mm, steht hinter dem Akkufach, wird schräg von oben eingefädelt |
| Spannung Servos | 1 × Mini560, 5 V fest, 4 A dauerhaft, rund 29 × 18 × 5,4 mm, nur für die acht Servos |
| Spannung Controller | 1 × Mini-360 auf 5 V, 17 × 11 mm, nur für den Controller. Für langen Schlaf wäre ein Wandler mit wenig Ruhestrom besser |
| Laden | 2S-Ladegerät für Li-Ion (8,4 V, 1 A) an P+/P−, Buchse noch nicht im Modell |
| Kontakte | 0,3 mm Blech, in 0,8-mm-Schlitze gesteckt (erster gedruckter Rumpf: 0,5 mm) |
| Schrauben | Liste in `docs/MONTAGE.md`, vier Einschmelzmuttern M2 für den Deckel (angenommen 4 mm lang, 3,2 mm außen, noch nachmessen), keine Stoppmuttern |

## Druck

Bambu P1S, fünf Platten nach Farben. **Material: PETG**, nur die Sohlen sind TPU. In den Druckdateien ist kein Filament hinterlegt, also in Bambu Studio PETG auswählen.

| Platte | Teile |
|---|---|
| 1 Weiß | Rumpf, Deckel, 4 Hüftbügel, 4 Füße |
| 2 Dunkelgrau | Akkudeckel, Heckplatte |
| 3 Orange | 4 Streben |
| 4 TPU | 4 Sohlen |
| 5 Schwarz | 2 gleiche Blenden, Kragenring, 4 Servokappen, Displayrahmen, 4 Beingabeln |

- Rumpf auf dem Bauch, mit Baumstützen, Brücken ausgenommen. Nötig sind sie vor allem an den Decken der Aussparungen vorn und hinten. Stützen sind auch bei den Hüftbügeln an. Die Blenden brauchen keine, der Kragen vorn ist ein eigener flacher Ring.
- Deckel mit der Sichtseite nach oben, ohne Stützen. Akkudeckel mit der ebenen Innenseite aufs Druckbett.
- Displayrahmen mit Wandgenerator Arachne.
- Nötig ist ein kompletter Neudruck, alte und neue Teile passen nicht zusammen.

## Wichtige Konstruktionsentscheidungen

- Rumpf ist ein Teil, der Deckel sitzt in der Mitte. Er geht auf, ohne die Beine abzunehmen.
- Hüftservos kommen von unten in den Rumpf, ihre Laschen liegen auf Stegen auf.
- Hüftbügel und Beingabeln lassen sich bei eingebauten Servos gerade aufschieben, die Welle gleitet durch eine Nut.
- Hüftachsen im Quadrat bei ±31 mm. Hüfte oben und Knie hinten laufen in Kugellagern.
- Strebe und Beingabel bilden ein Parallelogramm, der Fuß bleibt immer senkrecht.
- Vorn und hinten gleich gestaltet: vorn die Augen, hinten Lochmuster in der Heckplatte.
- Displayrahmen: 0,1 mm Spalt, rundum gleich breiter Rand ums Display, auf vier konische Zapfen am Deckel geklebt, links und rechts Vertiefungen mit schrägem Boden.
- Akkudeckel: Gegenstück zum Displayrahmen auf der Unterseite, 2 × M3 × 10 Senkkopf in Muttern.
- Geschlossene Decke über den Zellen mit 45-Grad-Schrägen, außen eine große 45-Grad-Fase als Platz für Kabel aus der Taille. Im Akkufach 7 mm Radius, zu den Zellen rechnerisch nur rund 0,2 mm Luft.
- Beide Wandler liegen längs hintereinander auf dieser Decke, hinten der Mini560, vorn der Mini-360. Je zwei feste Haken auf der einen Seite, ein Klips in der Mitte auf der anderen. Der Klips greift bewusst nur knapp, dazu ein Tropfen Heißkleber.
- Links und rechts neben den Wandlern gehen die Kabel aus der Taille durch die Deckelöffnung zum Controller.
- Deckel: 4 × M2 Zylinderkopf von oben, versenkt (vorn M2 × 8, hinten M2 × 6). Deckel, Displayrahmen und Controller gehen als Einheit ab. Unterseite ist eine Ebene.

## Belastungstests mit PETG (gerechnet, nicht am echten Teil geprüft)

| Teil | Reserve |
|---|---|
| Fuß | 18,2-fach |
| Hüftbügel | 5,19-fach |
| Beingabel | 3,27-fach |
| Strebe | 11,9-fach |
| Rumpf, 4 Wände, 40 % Füllung (Druckdatei) | rund 3,2-fach, je nach Rechennetz 3,0 bis 3,35 (der erste gedruckte Rumpf: 2,75-fach) |
| Rumpf, 4 Wände, 100 % Füllung | 3,5-fach (vor der Verstärkung gerechnet) |

Ziel ist jeweils mindestens das 3-Fache der angenommenen Last. Der Rumpf hat mit am wenigsten Reserve, also bei Änderungen dort immer neu rechnen. Schwächste Stelle ist der Steg, an dem die innere Lasche der Hüftservos anliegt, dort wo er in der Taille auf die Außenwand trifft. Deshalb sind die Querwände darunter 3,8 mm dick, und die Innenwand der Taille geht bis zum Boden.

## Offen

- **Ein/Aus-Taster hinten:** Gewünscht ist einer zum Drücken, kein Schieber. Edelstahltaster mit Leuchtring sind zu groß, bis zur Wand am Akkufach sind nur rund 8 mm frei. Vorschlag: 6 × 6 mm Taster hinter einer gedruckten Druckkappe mit eigenem Leuchtring. Noch nicht entschieden. Ein solcher Taster kann den Akku nicht selbst schalten, er braucht eine Schaltplatine dazwischen.
- Beingabel mit Vertiefung um den Servohebel und kleinem Schlitz vor dem Fuß: angeboten, nicht entschieden.
- Board-Version: erledigt, es ist V1.1.
- Firmware: Phasen 0 bis 7 laufen, siehe `CLAUDE.md`.
- Augen: Der Nutzer hat ein OLED ohne gelben Streifen, Maße mit dem Modell vergleichen.
- Vor dem Druck nachmessen: Mini560 (höchstens 18,2 mm breit, 30 mm lang, Lage der Spule), Mini-360, Einschmelzmuttern, Dicke der Schutzplatine (ausgelegt für 0,8 bis 1 mm), Zellen.
- Enable-Pin des Mini560 am echten Modul messen, bevor er an den ESP kommt. Es kann Akkuspannung anliegen, der ESP verträgt nur 3,3 V. Eventuell Transistor dazwischen.
- Schlafkonzept: Der ESP soll per Doppeltipp aufwachen. Das geht mit Touch-Interrupt nur auf V1.1 (IO18).
- Abschaltung bei rund 3,5 V je Zelle braucht einen eigenen Spannungsteiler am Akku.
- Ladebuchse oder USB-C-Lademodul ist noch nicht im Modell.
- Sicherung und Verdrahtung des Akkus von jemandem mit Akku-Erfahrung prüfen lassen.
