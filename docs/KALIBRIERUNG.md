# Erster Start und Kalibrierung

Ohne gültige Kalibrierung sperrt BOB Laufen und Gesten. Die Firmware muss schon auf dem Board sein ([Einrichtung](SETUP.md)).

## Mit dem Handy verbinden

1. Auf BOBs Display **MEHR** antippen. Dort stehen WLAN-Name (`BOB-XXXX`) und Passwort.
2. Handy mit diesem WLAN verbinden. Öffnet sich ein Anmeldefenster, dort **WEITER** antippen.
3. Im Browser `http://192.168.4.1` öffnen. Unter MENÜ → EINSTELLUNGEN steht, wie BOB als Symbol auf den Startbildschirm kommt.

**Steht dort dauerhaft VERBINDE,** obwohl das WLAN verbunden ist? Android schickt die Seite dann oft über die mobilen Daten, weil BOB kein Internet hat. Mobile Daten ausschalten oder „ohne Internet verbunden bleiben“ wählen.

## Servos einstellen

Die Servos brauchen den Akku, USB allein versorgt sie nicht. Alles Weitere steht am Handy unter **MENÜ → KALIBRIERUNG**. Dort heißen die Beine VL, VR, HL und HR, immer aus Sicht des Roboters.

1. **Aufbocken,** die Füße müssen frei sein. Die Servohebel sind noch nicht festgeschraubt, am besten noch gar nicht aufgesteckt.
2. **STARTEN,** dann **MITTE.** Die Servos fahren auf ihre Mittelstellung.
3. **Hebel aufstecken,** so gerade es die Verzahnung zulässt: lange Kante der Hüftbügel rechtwinklig zum Rumpf, Unterseite und Füße (ohne TPU-Sohlen) auf einer Ebene.
4. **Jedes Gelenk einzeln** auswählen:
   - **ZUCKEN:** Bewegt sich das richtige Gelenk? Sonst den **PIN** ändern.
   - **Richtung:** Bei größeren Werten geht die Hüfte vom Körper weg, der Heber drückt den Fuß nach unten. Sonst **RICHTUNG UMKEHREN**.
   - **NULLPUNKT:** in 1°-Schritten, bis das Gelenk bei 0° gerade steht. Das gleicht die Verzahnung aus.
   - **Grenzen anfahren:** mit den Gradtasten. Nichts darf klemmen, sonst sofort **ANHALTEN**.
   - **GELENK PASST** antippen.
5. **Hebel festschrauben** und **SPEICHERN.**
6. **Heber automatisch nachstellen:** BOB ohne TPU-Sohlen flach auf einen ebenen Tisch legen und **HEBER AUTOMATISCH** antippen. Er drückt ein Bein nach dem anderen nach unten, bis der Lagesensor ein Kippen merkt. Dabei den Tisch nicht anstoßen.
7. **Nulllage speichern:** BOB steht ruhig auf ebenem Boden, dann EINSTELLUNGEN → **NULLLAGE SPEICHERN**.
8. Mit **EXPORT** die Werte als Datei sichern.

Erst danach die TPU-Sohlen aufkleben.

## Zum ersten Mal einschalten

1. BOB noch einmal aufbocken, Finger weg von den Beinen, NOT-HALT im Blick.
2. **AN:** Er steht auf und macht einen Hula-Kreis. Beim Einschalten können die Servos kurz zucken, denn sie kennen ihre Lage nicht.
3. Klappt das, dasselbe auf dem Tisch, mit einer Hand in der Nähe und Abstand zur Tischkante.
4. Beim Laufen langsam anfangen: Gangart ELEGANT, kleines Tempo. SPRINT und FLOTT verlangen mehr, als die Servos im Moment dürfen.

## Wenn etwas nicht stimmt

| Problem | Ursache und Abhilfe |
|---|---|
| Kein Servo bewegt sich | Akku eingelegt? Liegen 5 V am Mini560 an, ist die Masse gemeinsam? |
| An P+ und P− kommt nichts heraus | Viele Schutzplatinen schalten erst frei, wenn kurz ein Ladegerät (8,4 V) an P+/P− hängt |
| Ein Bein zuckt beim Tippen auf das Display | Der Servo hängt an IO18. Das ist die Meldeleitung des Touchs, also umstecken |
| Falsches Bein bewegt sich | PIN in der Kalibrierung ändern oder umstecken, Belegung in der [Montageanleitung](MONTAGE.md#servos-anschließen) |
| BOB steht schief | Heber automatisch nachstellen, Nulllage neu speichern |
| Augen bleiben dunkel | SDA und SCL vertauscht? Die Pins heißen auf dem Board **SDA** und **SCL**, nicht 47 und 48 |
| Augen sitzen nicht mittig im Fenster | USB-Konsole: mit den aktuellen Druckteilen `eyeraise 0` einstellen (ab Werk 5, passend zum ersten Rumpf), dann nach Augenmaß bis `eyeraise 10` |
| NOT-HALT ausgelöst | FREIGEBEN antippen, danach bewusst wieder einschalten |

Mehr Diagnose geht über die USB-Konsole (115200 Baud): `status`, `servos`, `scan` (I2C-Bus) und `webtest`.
