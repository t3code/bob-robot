# Konstruktion: Maße, Druck, Entscheidungen

Alle Maße maschinenlesbar: [model/kinematics.json](../model/kinematics.json). Der Bauplan des 3D-Modells liegt als Text in [model/bauplan/](../model/bauplan/). Er stammt aus dem Baukasten „3D Builds“ von claude.ai. Wer nur nachbauen oder in einem anderen CAD-Programm weiterarbeiten will, nimmt die STL- und STEP-Dateien.

## Hardware

| Teil | Angabe |
|---|---|
| Controller | Waveshare ESP32-S3-Touch-AMOLED-1.64, Display oben, bündig, 4 Schrauben |
| Servos | 8 × Miuzei MF90, selbst nachgemessen |
| Servomaße | 18 mm vom Gehäuseboden bis unter die Laschen, Laschen 2,7 mm dick, Lochabstand rund 28 mm (gemessen 28,3, im Modell 27,6), 32,6 mm über die Laschen |
| Servokabel | 1,2 mm dick, kommt auf der Seite der **Achse** heraus (am echten MF90 bestätigt). Dort sitzt die Nut, im Rumpf also zu Bug und Heck hin |
| Servohebel | einarmig, 21,7 mm, Tasche mit 0,30 mm Luft gesamt |
| Kugellager | F693ZZ, 3 × 8 × 4 mm mit Flansch |
| Augen | OLED 0,96 Zoll, 128 × 64 |
| Akku | 2 × 18650 nebeneinander, in Reihe (7,4 V), Schutzplatine und Sicherung nötig |
| Schutzplatine | HX-2S-A10, 40,8 × 8 × 2,1 mm, steht hinter dem Akkufach, wird schräg von oben eingefädelt |
| Spannung Servos | 1 × Mini560, 5 V fest, 4 A dauerhaft, rund 29 × 18 × 5,4 mm, nur für die acht Servos |
| Spannung Controller | 1 × Mini-360 auf 5 V, 17 × 11 mm, nur für den Controller. Für langen Schlaf wäre ein Wandler mit wenig Ruhestrom besser |
| Laden | 2S-Ladegerät für Li-Ion (8,4 V, 1 A) an P+/P−, Buchse noch nicht im Modell |
| Kontakte | 0,3 mm Blech, in 0,8-mm-Schlitze gesteckt |
| Schrauben | Liste in der [Montageanleitung](MONTAGE.md#schrauben-und-lager), vier Einschmelzmuttern M2 für den Deckel (angenommen 4 mm lang, 3,2 mm außen, noch nachmessen), keine Stoppmuttern |

## Druck

Bambu P1S, fünf Platten nach Farben. **Material: PETG**, nur die Sohlen sind TPU. In den Druckdateien ist kein Filament hinterlegt, also in Bambu Studio PETG auswählen.

| Platte | Teile |
|---|---|
| 1 Weiß | Rumpf, Deckel, 4 Hüftbügel, 4 Füße |
| 2 Dunkelgrau | Akkudeckel, Heckplatte |
| 3 Orange | 4 Streben |
| 4 TPU | 4 Sohlen |
| 5 Schwarz | 2 gleiche Blenden, Kragenring, 4 Servokappen, Displayrahmen, 4 Beingabeln, Schablone für die Kontaktbleche, Akkudeckel (wahlweise statt Platte 2) |

- Rumpf auf dem Bauch, mit Baumstützen, Brücken ausgenommen. Nötig sind sie vor allem an den Decken der Aussparungen vorn und hinten. Stützen sind auch bei den Hüftbügeln an. Die Blenden brauchen keine, der Kragen vorn ist ein eigener flacher Ring.
- Deckel mit der Sichtseite nach oben, ohne Stützen. Akkudeckel mit der ebenen Innenseite aufs Druckbett.
- Displayrahmen mit Wandgenerator Arachne.
- Teile aus verschiedenen Ständen dieses Projekts nicht mischen: Rumpf und Deckel, Hüftbügel und Beingabel, Deckel und Displayrahmen müssen jeweils aus derselben Fassung sein.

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
| Hüftbügel | 5,23-fach |
| Beingabel | 3,29-fach |
| Strebe | 11,9-fach |
| Rumpf, 4 Wände, 40 % Füllung (Druckdatei) | rund 3,2-fach, je nach Rechennetz 3,0 bis 3,55 |
| Rumpf, 4 Wände, 100 % Füllung | 3,5-fach (vor der Verstärkung gerechnet) |

Ziel ist jeweils mindestens das 3-Fache der angenommenen Last. Der Rumpf hat mit am wenigsten Reserve, also bei Änderungen dort immer neu rechnen. Schwächste Stelle ist der Steg, an dem die innere Lasche der Hüftservos anliegt, dort wo er in der Taille auf die Außenwand trifft. Deshalb sind die Querwände darunter 3,8 mm dick, und die Innenwand der Taille geht bis zum Boden.

## Noch nicht am gedruckten Teil geprüft

Der erste BOB ist gebaut. Diese Verbesserungen kamen danach oder währenddessen in die Druckdateien, und für sie fehlt noch eine bestätigte Rückmeldung vom gedruckten Teil:

- **Hebeltaschen** in Hüftbügeln und Beingabeln: 0,30 statt 0,55 mm Luft um den Servohebel
- **Einführnut im Hüftbügel:** 1,9 statt 2,9 mm tief, der Bügel muss sich beim Aufschieben rund 0,7 mm aufbiegen
- **Nut in den Beingabeln:** beide Flanken 45° schräg, damit sie ohne Stützen druckt
- **Rumpf und Deckel:** Passscheiben unter den Hüftlagern, breitere Schlitze für die Kontaktbleche, Augen 1,5 mm höher, hinteres Feld neben dem USB-Kanal steiler
- **Displayrahmen:** auf vier Zapfen geklebt statt geschraubt

Wer sichergehen will, druckt zuerst einen Hüftbügel und probiert Servo, Hebel und Lager daran aus.

## Offen

- **Ein/Aus-Taster hinten:** Bis zur Wand am Akkufach sind nur rund 8 mm frei, Edelstahltaster mit Leuchtring sind zu groß. Idee: 6 × 6 mm Taster hinter einer gedruckten Druckkappe. Er kann den Akku nicht selbst schalten, dazu braucht es eine Schaltplatine.
- **Ladebuchse** oder USB-C-Lademodul: noch nicht im Modell.
- **Sicherung:** Wert noch nicht festgelegt.
- **Akkuanzeige und Abschaltung** bei rund 3,5 V je Zelle: braucht einen eigenen Spannungsteiler am Akku. Bis dahin zeigt BOB „EXT“ und warnt nicht bei leerem Akku.
- **Servos per Firmware stromlos schalten:** ginge über den Enable-Pin des Mini560. Vorher am Modul messen, es kann Akkuspannung anliegen, der ESP verträgt nur 3,3 V.
- **Aufwachen per Doppeltipp:** geht mit dem Touch-Interrupt nur auf V1.1 (IO18).
- **Vor dem Druck nachmessen,** falls deine Teile von anderen Händlern kommen: Servos, Mini560 (höchstens 18,2 mm breit, 30 mm lang, Lage der Spule), Mini-360, Einschmelzmuttern, Dicke der Schutzplatine (ausgelegt für 0,8 bis 1 mm), Zellen.
