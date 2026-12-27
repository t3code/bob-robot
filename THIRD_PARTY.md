# Fremde Bestandteile / Third-party parts

BOB steht unter [CC0 1.0](LICENSE): Nachbauen, Verändern und Verkaufen ist für alle Zwecke erlaubt, ohne Namensnennung. Das gilt für Code, 3D-Modell, Druckdaten und Doku.

*BOB is released under [CC0 1.0](LICENSE): build, modify and sell it for any purpose, no attribution required. This covers code, 3D model, print files and documentation.*

**Ausnahme / Exception:** Die Schrift Share Tech Mono und die daraus erzeugten Dateien bleiben unter der [SIL Open Font License 1.1](web/fonts/OFL.txt). *The Share Tech Mono font and files generated from it remain under the SIL OFL 1.1:*

- `web/fonts/ShareTechMono-Regular.ttf`
- `web/fonts/bob-mono.woff2`
- `firmware/lib/ui/bob_mono_16.c`, `bob_mono_20.c`, `bob_mono_28.c`

Bibliotheken wie LVGL oder ESPAsyncWebServer liegen nicht im Repo. Sie werden beim Bauen geladen und haben eigene Lizenzen, die auch für die fertige Firmware gelten. *Libraries are downloaded at build time and keep their own licenses, which also apply to compiled firmware.*
