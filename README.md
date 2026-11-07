# LEGO Betlém

Migrace osmi DC motorů z Arduino Mega na **ESP32-S3 DevKit bez PSRAM**,
webové nastavení a spouštění scény podle příchozích darů.

- [Zapojení ESP a čtyř konektorů podle krabičky](docs/02-hardware-a-zapojeni-esp32s3.md)
- [Interaktivní rozložení konektorů](docs/esp32s3-zapojeni.html)
- [Návrh nového systému a další kroky](docs/06-plan-esp-idf-a-web.md)
- [ESP-IDF firmware: sestavení a konfigurace](firmware/README.md)
- [Python mock banky: terminálové dary a testy](tools/fio_mock/README.md)
- [Wokwi: sestavení, simulátor a skutečný web přes localhost](firmware/wokwi/README.md)
- [Záloha původní Mega](legacy/backups/2026-11-05-mega2560/README.md)
- [Nastavení motorů získané z EEPROM](legacy/backups/2026-11-05-mega2560/nastaveni-motoru.md)

První firmware je vývojová verze s výchozí simulací výstupů. Správa Wi-Fi, přihlášení a bankovního tokenu funguje přes web. Produkční
Fio používá ověřené HTTPS, ale dosud nebylo otestované skutečným tokenem.
Časový rozvrh a další provozní funkce jsou následující etapy; omezení jsou
v README firmware. Dokumentace obsahuje i původní studii, kterou nový návrh
postupně nahrazuje.
