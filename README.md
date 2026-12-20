# LEGO Betlém

![Panoramatický pohled na celý LEGO betlém](docs/images/betlem.jpg)

Pro veřejný web v GitHub Pages zvol **Settings → Pages → Deploy from a branch → main → /docs**.
Web má [anglický úvod](docs/index.html) a [český úvod](docs/uvod.html). Pro obsluhu je připravena
[česká příručka správce](docs/spravce.html).

Původní **Arduino Mega, LCD, motory i jeho firmware zůstávají beze změny**.
ESP32-S3 DevKit bez PSRAM přidává Wi-Fi/web, bankovní API a časované zapínání
napájení celé původní jednotky přes relé na **GPIO14**. **GPIO13** je rezervní.
ESP přidává také spouštění za dary přes QR platbu a nové osvětlení s vlastním
rozvrhem.

LEGO betlém vytvořil **Petr Sedlář**. **Jakub Andrysek** rozšiřuje jeho technické zajištění a navazuje na [původní řízení osmi motorů od Tyfozy](https://tyfoza.github.io/posts/2022/12/ovladani-osmi-dc-motoru-zaroven/).

- [Osvětlení: 18 GPIO kanálů, efekty a denní rozvrh](docs/09-osvetleni-led.md)
- [První připojení, RGB LED, BOOT a testovací platby](docs/08-prvni-spusteni-wifi-a-test-plateb.md)
- [Aktuální zapojení ESP + relé před Mega](docs/07-esp32-rele-pred-mega.md)
- [ESP-IDF firmware a API](firmware/README.md)
- [Wokwi: LED místo relé a integrační testy](firmware/wokwi/README.md)
- [Python mock banky a dary z terminálu](tools/fio_mock/README.md)
- [Záloha původního Mega](legacy/backups/2026-11-05-mega2560/README.md)
- [Nastavení získané z EEPROM](legacy/backups/2026-11-05-mega2560/nastaveni-motoru.md)

Web obsahuje ruční spuštění, pravidelné ukázky, nastavitelný čas za platbu,
Stop s pozastavením automatiky, Wi-Fi/AP a změnu read-only bankovního tokenu.
Polarita relé je v `firmware/main/board_pins.h`: `RELAY_ACTIVE_LEVEL` 1 pro HIGH,
0 pro LOW. Běžný build má GPIO vypnuté, Wokwi profil je zapíná pro LED.

Plná předchozí verze s přímým řízením osmi motorů je lokálně zachovaná ve větvi
`archive/full-motor-controller-2026-11-07`, commit `a61d18a`. Starší studie v
`docs/01` až `06` a původní HTML návrhy jsou historické; pro aktuální zapojení
použij dokument 07. ESP napájej trvale před relé, původní napájení Mega neupravuj.

Pevné výchozí heslo AP a správce se při sestavení čte z lokálního `.env`
(`.env.example` je šablona). `.env` ani build artefakty nepatří do Gitu;
heslo se nevypisuje na sériovou linku. Použije se pouze při prvotním nastavení;
aktualizace zachová uložená hesla. Fyzický profil nyní používá HTTPS s
[lokálním certifikátem](docs/08-prvni-spusteni-wifi-a-test-plateb.md#https-a-certifikát).
Bezpečnostní model a pravidla publikování jsou v [SECURITY.md](SECURITY.md).

Osvětlení má vlastní denní rozvrh a 18 samostatně nastavitelných světelných
kanálů. Jeho nastavení ani náhled neovládají motorové relé.

## Detaily betlému

| Jesličky a postavy | Domy a postavy ve vesnici |
| :---: | :---: |
| <img src="docs/images/hlavni.jpg" width="320" alt="Stáj s jesličkami a postavami"> | <img src="docs/images/blok.jpg" width="320" alt="Domy a postavy ve vesnici"> |
