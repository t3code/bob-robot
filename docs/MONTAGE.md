# Montage BOB

Vorher: Teile [gedruckt](KONSTRUKTION.md#druck) und Firmware [aufgespielt](SETUP.md). Links und rechts gelten immer aus Sicht des Roboters.

## Schrauben und Lager

| Anzahl | Teil | Wofür |
|---|---|---|
| 8 | Kugellager F693ZZ, 3 × 8 × 4 mm mit Flansch | Hüfte oben, Knie hinten |
| 8 | M3 × 8 Linsenkopf (ISO 7380) | Kugellager |
| 8 | Passscheibe 3 × 5 × 0,5 mm (außen nicht größer) | unter jedem Kugellager, an Hüfte und Knie |
| 4 | M3 × 20 (oder × 25) | Strebe am Hüftbügel, ohne Mutter |
| 8 | M3 × 16 | Füße, ohne Mutter |
| 2 | M2 × 8 Zylinderkopf | Deckel vorn |
| 2 | M2 × 6 Zylinderkopf | Deckel hinten |
| 4 | Einschmelzmutter M2, 4 mm lang, 3,2 mm außen | Deckel, im Rumpf |
| 2 | M3 × 10 Senkkopf | Akkudeckel |
| 10 | Mutter M3 | 4 Hüfte, 4 Knie, 2 Akkudeckel |
| 8 | M2 × 8 | Hüftservos im Rumpf |
| 8 | M2 × 12 bis 16 | Knieservos mit Kappe |
| 4 | M2 × 5 | Controller im Deckel (nicht länger) |

Dazu die Servohebel (einarmig, 21,7 mm) und Hebelschrauben, die den Servos beiliegen.

## Reihenfolge

1. **Rumpf vorbereiten.** Vier Einschmelzmuttern M2 mit dem Lötkolben gerade in die Zapfen vorn und hinten drücken, bis sie bündig sind. Vier M3-Muttern von innen in die Sechskanttaschen über den Hüften drücken, zwei weitere von oben in die Böcke in der Taille (für den Akkudeckel). Das geht nur, solange die Servos noch draußen sind.
2. **Hüftservos.** Die Achse zeigt nach unten und liegt zu Bug oder Heck hin, auf derselben Seite kommt das Kabel heraus. Kabel zuerst von unten durch die Nut im äußeren Steg fädeln, dann den Servo nachschieben, bis die Laschen anliegen. Mit je zwei M2 × 8 von unten verschrauben. Hebel noch nicht aufstecken.
3. **Kontaktbleche** aus 0,3 mm Blech. Vorn zwei Streifen, je 10 mm breit und rund 29 mm lang. Hinten ein U: Steg 29 mm breit und 9 mm hoch, daran zwei Fahnen, je 10 mm breit und rund 20 mm lang, Mitte zu Mitte 19,2 mm. Biegen: 9 mm stecken im Schlitz, dann zweimal scharf um die 1,2 mm dicke Innenwand. Die Fahne ist noch rund 18 mm lang und bekommt auf halber Höhe einen Knick zur Zelle, entspannt etwa 3,5 mm vor der Wand. Die Kabel oben am Knick anlöten, bevor das Blech im Rumpf steckt, sonst schmilzt der Kunststoff. Dann von oben in die Schlitze schieben und mit einem Tropfen Kleber sichern. **Schutzplatine** HX-2S-A10 (40,8 × 8 × 2,1 mm): Kabel anlöten, Lötstellen flach halten, Rückseite mit Isolierband abkleben. Dann schräg von oben einfädeln, Bauteile nach hinten: das BM-Ende voran in das Fenster der Längswand (von hinten gesehen rechts) stecken, bis zum Anschlag durchschieben, die Platine flach schwenken und in das andere Fenster zurückschieben. Mittig ausrichten und an beiden Enden mit einem Tropfen Heißkleber sichern. BM geht an das U-Blech, B+ über die Sicherung an Plus, B− an Minus, P+ und P− an die Verbraucher.
4. **Hüftbügel vormontieren.** M3-Mutter von der Servoseite in die Knietasche drücken, Knieservo einsetzen, Kappe mit zwei M2 anschrauben. Der Hebel bleibt noch ab.
5. **Hüftbügel aufschieben.** Von außen gerade auf den Rumpf schieben, dabei nach unten drücken. Der Bügel muss sich dabei rund 0,7 mm aufbiegen, dann gleitet die Servowelle durch die Nut im unteren Arm. Nicht mit Gewalt. Dann eine Passscheibe 3 × 5 × 0,5 mm in die Mulde am Rumpf legen, das Kugellager von oben in den Bügel drücken und mit M3 × 8 festschrauben.
6. **Beingabel aufschieben.** Genauso: gerade aufschieben und zur Servoseite hin drücken, die Welle gleitet durch die Nut. Kugellager hinten eindrücken, Passscheibe 3 × 5 × 0,5 mm zwischen Lager und Hüftbügel legen, M3 × 8 anziehen. Keine normale M3-Scheibe nehmen, sie streift am Lager.
7. **Strebe und Fuß.** Strebe mit M3 × 20 am Hüftbügel, dann Fuß mit zwei M3 × 16. Schrauben nur so fest, dass sich die Gelenke leicht drehen.
8. **Servos [anschließen](#servos-anschließen), auf Mitte stellen (1500 µs), erst dann die Hebel** von außen in ihre Taschen drücken und verschrauben. Dabei steht die lange Kante der Hüftbügel rechtwinklig zum Rumpf, und der Roboter liegt mit der Unterseite und den Füßen (noch ohne TPU-Sohlen) flach auf dem Tisch. Die Servos brauchen dafür Strom aus dem Akku (Schritt 10 und 11 vorziehen, den Deckel noch offen lassen). Ablauf in der [Kalibrierung](KALIBRIERUNG.md).
9. **Augen-Display** von oben in die Führung schieben, Pins nach unten. Die Oberkante der Platine steht etwas über und passt in die Tasche im Deckel. Danach auf der USB-Konsole `eyeraise 0` einstellen und nach Augenmaß anpassen (0 bis 10). Vorn erst den schwarzen Kragenring in das Fenster im Rumpf legen, dann die Blende davor einsetzen und mit kleinen Tropfen Kleber sichern. Hinten erst die Heckplatte, dann die zweite Blende (beide Blenden sind gleich).
10. **Deckel.** Controller mit vier M2 × 5 von unten, dann den Displayrahmen erst trocken auf die vier konischen Zapfen stecken, danach mit je einem kleinen Tropfen Kleber in den vier Taschen aufkleben. Kein Kleber ans Display. **Wandler einklipsen:** Beide sitzen längs hintereinander auf der Decke über den Zellen, Bauteile nach oben: hinten der große für die Servos (Mini560, 5 V fest, rund 29 × 18 × 5,4 mm, die hohe Spule zur Mitte), vorn der kleine für den Controller (Mini-360, 17 × 11 mm). Erst die Kabel anlöten, dann die Platine schräg unter die zwei festen Haken schieben und auf der anderen Seite herunterdrücken, bis der Klips in der Mitte greift. Er hält bewusst nur knapp, deshalb jede Platine zusätzlich mit einem Tropfen Heißkleber sichern. Zum Lösen den Klips nur ganz leicht nach außen drücken, er kann sonst brechen. Die Servokabel kommen links und rechts daneben aus der Taille und gehen dort durch die Öffnung im Deckel zum Controller hoch. Kabel anschließen, Deckel gerade von oben einsetzen und mit vier M2 von oben verschrauben: vorn M2 × 8, hinten M2 × 6. Nur leicht anziehen.
11. **Zellen** einzeln von unten einlegen, eine mit Plus nach vorn, eine mit Plus nach hinten (Zeichen außen am Boden beachten: Sie gelten für das hintere Ende). Akkudeckel mit der ebenen Seite flach unter den Boden legen und mit zwei M3 × 10 Senkkopf verschrauben. Zum Ausbau der Hüftservos muss der Akkudeckel ab.
12. **TPU-Sohlen** erst nach der Kalibrierung unter die Füße kleben.

## Servos anschließen

| Bein | Hüfte | Heben |
|---|---|---|
| vorn links | IO1 | IO2 |
| vorn rechts | IO5 | IO6 |
| hinten links | IO7 | IO8 |
| hinten rechts | IO15 | IO16 |

- An den Controller kommen nur die Signalleitungen. Plus und Minus der Servos gehen an den Mini560, die Masse ist überall gemeinsam. Alles zusammen zeigt der [Schaltplan](schaltplan.svg).
- **IO18 nie für einen Servo nehmen.** Daran hängt der Touch, das Bein zuckt dann bei jedem Tippen.
- Augen-OLED: 3V3, GND und die Pins mit dem Aufdruck SDA und SCL.
- Die Belegung lässt sich in der Kalibrierung ändern.

## Kontaktbleche anzeichnen

`model/cad/Schablone Kontaktbruecke.stl` ist eine flache Schablone für das U-Blech. Sie liegt auch auf Platte 5.

## Prüfen, bevor Strom anliegt

- Alle Gelenke mit der Hand durch den ganzen Bereich bewegen. Nichts darf klemmen.
- Dreht ein Kugellager schwer, streift der Schraubenkopf an der Deckscheibe: Passscheibe 3 × 5 × 0,5 mm unterlegen.
- Schutzplatine, Sicherung und Polung sollte jemand mit Akku-Erfahrung prüfen. Den kleinen Wandler vor dem Anschließen auf 5,0 V einstellen, beim Mini560 nur nachmessen.
- Mini560 nach einigen Minuten Laufen prüfen: Er sitzt über den Zellen und darf nicht heiß werden.
