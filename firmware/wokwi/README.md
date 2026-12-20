# Wokwi: CLI testy a web přes privátní síť

Konfigurace je v `firmware/wokwi.toml`, zapojení v `firmware/diagram.json`.
Virtuální ESP32-S3-DevKitC-1 má 8 MB flash, žádnou PSRAM, kontrolku
motorového relé GPIO14 aktivní při LOW a 18 žlutých kontrolek osvětlení
se sériovými 1kΩ rezistory, aktivních při HIGH. Reléový GPIO13 je rezervní.
Logické analyzátory sledují relé i všechny světelné kanály.
[Konfigurace světel](../../docs/09-osvetleni-led.md).

## Nejdřív přelož firmware pro simulátor

Z kořene repozitáře, v terminálu s aktivovaným ESP-IDF 6.0.2:

```sh
source /Users/kuba/.espressif/tools/activate_idf_v6.0.2.sh
./tools/wokwi.sh build
```

Na jiném počítači použij jeho aktivační skript ESP-IDF. Build používá
`firmware/build-wokwi/` a `firmware/sdkconfig.wokwi`; nepozmění běžný
`firmware/sdkconfig` ani sestavení pro fyzickou desku. Tím vznikne
`firmware/build-wokwi/flasher_args.json` a ELF/BIN.

Chyba **firmware binary build-wokwi/flasher_args.json not found** znamená,
že tento build ještě nevznikl. Soubor ručně nekopíruj ze starého sestavení.
Pokud chyba přetrvá po úspěšném buildu, ve VS Code otevři přímo složku
`firmware/` nebo příkazem **Wokwi: Select Config File** vyber její `wokwi.toml`.

Profil `wokwi/sdkconfig.defaults` obsahuje pouze **veřejné testovací údaje**:
Wi-Fi `Wokwi-GUEST` bez hesla a přihlašovací heslo `wokwi-test-only`.
Používá skutečné GPIO ovladače, ale pouze ve virtuální desce. Tento profil
nenahrávej do fyzického zařízení a nevkládej do něj reálný bankovní token.
Wokwi simulace/CLI odesílá firmware do služby Wokwi.

## Automatické testy CLI

Wokwi CLI musí být na PATH a mít token v proměnné `WOKWI_CLI_TOKEN`.
Token neukládej do Gitu ani do `wokwi.toml`. Na tomto počítači již CLI i token
existují; hodnotu tokenu nástroje nevypisují.

```sh
./tools/wokwi.sh lint --offline
./tools/wokwi.sh test
```

Scénář `boot.test.yaml` čeká na start HTTP serveru a ověřuje, že GPIO14 i GPIO13
jsou při bootu neaktivní (HIGH pro aktuální polaritu) a všech 18 světel LOW. `Guru Meditation` je chyba; samotný timeout není
úspěch. Sériový záznam je v ignorované složce `firmware/wokwi-artifacts/`.

Samostatný interaktivní CLI běh:

```sh
./tools/wokwi.sh run
```

CLI je vhodné pro headless start, YAML scénáře a analýzu signálů. U ověřované
verze CLI 0.28.1 není obsluha lokální privátní brány/`net.forward` součástí
simulačního příkazu. Tuto část proto spouštěj níže uvedeným způsobem ve VS Code;
netvrdíme, že samotné CLI otevře lokální port 8180.

## Skutečný web ESP a lokální Python mock

### Diagnostika odpovědi Fio

Z kořene repozitáře spusť `python3 tools/fio_diagnose.py check`. Token zadej
do skryté výzvy v terminálu. Skript provede jeden HTTPS dotaz na stejné období
jako firmware (dnešek až sedm dní zpět podle UTC). Vypíše HTTP stav, čas,
velikost těla, základní strukturu JSON a počet pohybů. Výpis můžeš sdílet,
protože neobsahuje token, platební údaje ani URL. Pokud ESP průběžně dotazuje
stejný účet, souběh dotazů může narazit na limit Fio.

Pro simulaci spusť:

```sh
python3 tools/fio_diagnose.py mock --scenario reported
```

Ve VS Code spusť Wokwi s privátní bránou. V administraci simulátoru zvol
**Testování · Python mock**, zadej
`http://host.wokwi.internal:8082/v1/rest/last/mock-token/transactions.json`
a ulož. Počkej na synchronizaci času a další kontrolu banky. Varianta
`reported` simuluje HTTP 200 s 40 pohyby a tělem přesně 38 036 B.
Varianta `large` vrátí HTTP 200 s tělem větším než 128 KiB. Restartem skriptu
s `--scenario ok` dostaneš malý platný výpis. Varianta `truncated` vrátí
HTTP 200 a ukončí přenos před deklarovanou délkou. Skutečný token zadávej
pouze do lokálního příkazu `check`.

### Test toku platby

1. Spusť mock z kořene repozitáře:

   ```sh
   python3 tools/fio_mock/server.py --host 127.0.0.1 --port 8081
   ```

2. Ve VS Code otevři `firmware/wokwi.toml`, spusť **Wokwi: Start Simulator**
   a v případě potřeby tlačítko Start. Rozšíření Wokwi pro VS Code poskytuje
   privátní IoT bránu. Příslušná licence musí být aktivní.
3. Web virtuálního ESP otevři na **http://localhost:8180**.
   Přihlášení pro tento veřejný simulační profil: **wokwi-test-only**.
4. Z virtuálního ESP je PC dostupný jako `host.wokwi.internal`, nikoli
   `localhost`. Mock URL je v profilu přednastavená na:

   ```text
   http://host.wokwi.internal:8081/v1/rest/last/mock-token/transactions.json
   ```

5. Přidej testovací dar a sleduj web / LED napájení:

   ```sh
   python3 tools/fio_mock/cli.py donate --amount 50 --name 'Test' --message 'Wokwi'
   ```

   Dotaz banky běží po 35 s od konce předchozího dotazu. V simulátoru může
   virtuální čas ubíhat jinak než čas na počítači. Mock používá skutečný
   čas; HTTP409 při příliš rychlé simulaci je správné chování rate limitu.

6. API integraci lze ověřit proti skutečně běžícímu virtuálnímu ESP:

   ```sh
   python3 tools/wokwi_web_test.py
   # Včetně skutečné cesty lokální mock → firmware (čeká až80 s):
   python3 tools/wokwi_web_test.py --check-donation
   ```

   Test vyžaduje `simulation_build=true`, takže odmítne mutace na běžné
   fyzické instalaci. Ověří přihlášení, CSRF, konfiguraci relé,
   ruční spuštění, doběh, pravidelnou ukázku, pozastavení/Resume a zápis/zachování/smazání testovacího tokenu.
   Produkční režim při tom nikdy neaktivuje.

Přesměrování `localhost:8180` → `target:80` je již v `wokwi.toml`. Po skončení
interaktivní práce simulaci zastav; lokální mock ukonči Ctrl+C.

## Zdroje

- [Wokwi CLI usage](https://docs.wokwi.com/wokwi-ci/cli-usage)
- [ESP-IDF firmware a privátní síť ve VS Code](https://docs.wokwi.com/vscode/project-config)
- [Wi-Fi a host.wokwi.internal](https://docs.wokwi.com/guides/esp32-wifi)
- [Automatické scénáře](https://docs.wokwi.com/wokwi-ci/automation-scenarios)
- [Zdroj CLI simulateCommand](https://github.com/wokwi/wokwi-cli/blob/main/packages/cli/src/commands/simulate.ts)

## Ověřený stav předchozí plné verze 2026-11-05

- CLI0.28.1: skutečný ESP-IDF6.0.2 boot a YAML kontrola osmi PWM prošly.
- VS Code4.1.0: privátní brána zpřístupnila skutečný web virtuálního ESP
  na localhost:8180 a ESP četlo mock na host.wokwi.internal:8081.
- E2E test prošel včetně přihlášení, CSRF, write-only tokenu a testovacího
  daru, který z mock serveru skutečně spustil virtuální scénu. Na konci Stop.
- Host testy sekvenceru/parseru/nastavení a PBKDF2 známých vektorů prošly.
- Produkční Fio je sestavené, ale nebyl použit reálný token ani účet.
- Veřejný simulační profil používá1000 KDFiterací; hardware60000.
  Oprava PBKDF2 průběžně uvolňuje RTOS, watchdog se nevypíná.

## Testování varianty s relé

`tools/wokwi_web_test.py --check-donation` testuje aktuální reléovou verzi.
Mění pouze veřejnou simulaci: ruční běh 2 s, ukázka 2 s po intervalu 5 s,
Stop a Resume, pak dar z místního mocku. Obnoví původní časy a nechá relé
vypnuté s pozastavenou automatikou. Bez skutečného Fio tokenu.

## Historické ověření reléové verze 2026-11-07 (tehdejší GPIO4/5, HIGH)

- ESP-IDF 6.0.2: běžný dry-run build i Wokwi build úspěšné.
- Host ASan/UBSan: relay_core, bank_protocol, settings_core a PBKDF2 úspěšné.
- Wokwi CLI 0.28.1: scénář dokončen, GPIO4 i GPIO5 po bootu LOW.
- Skutečné HTTP API přes VS Code gateway: přihlášení, velká cookie,
  CSRF, skrytí/zápis/zachování/smazání tokenu, ruční spuštění, doběh,
  blokace Stop, pravidelná ukázka, Resume a příchozí mock platba prošly.
- Export logického analyzátoru `firmware/wokwi.vcd` (lokální, ignorovaný):
  GPIO4 ruční běh přibližně 19,292–21,308 s; ukázka 33,432–35,432 s;
  příprava bankovního testu 37,011–38,012 s; dar 41,704–43,393 s
  (test jej následně vypnul). GPIO5 po inicializaci zůstalo LOW.
- Před inicializací jsou oba virtuální vstupy HIGH; odpovídající neaktivní
  úroveň při resetu musí na skutečném modulu zajistit hardware.
- Přepnutí `RELAY_ACTIVE_LEVEL` 0 i 1 ověřeno kompilátorem; aktivní LOW
  modul fyzicky testován nebyl. Wokwi LED scénář používá HIGH.
- JavaScript webu prošel `node --check`, změny prošly `git diff --check`.
- Do fyzických desek se nenahrávalo, reálné bankovní API se nepoužilo.

## Test osvětlení

```sh
python3 tools/wokwi_lighting_test.py
```

Pouze proti veřejné simulaci přes privátní bránu VS Code na localhost:8180.
Test ověří autentizaci/CSRF, rozsahy, duplicitní/rezervované piny, zápis
18 kanálů, náhled všech světel, doběh, jednotlivý zakázaný kanál a Stop
náhledu. Nakonec obnoví původní světelnou konfiguraci. Banku ani motorové
relé nezapíná.
