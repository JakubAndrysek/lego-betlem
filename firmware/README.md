# ESP-IDF: síťové spínání napájení Betlému

ESP32-S3 DevKit bez PSRAM, ESP-IDF 6.0.2, C++. Původní Mega zůstává beze změny.
GPIO14 ovládá relé napájení, GPIO13 je rezervní a trvale neaktivní.
[Zapojení a provozní chování](../docs/07-esp32-rele-pred-mega.md).

Kompletní postup pro skutečnou desku: [první připojení, RGB LED, změna Wi-Fi přes BOOT a mock platby](../docs/08-prvni-spusteni-wifi-a-test-plateb.md).

## Sestavení

Nejdřív vyplň lokální `.env` podle `.env.example` (12–63 ASCII znaků).
Hodnota se neukládá do Gitu ani do `sdkconfig`; soukromé build artefakty
obsahují vestavěné heslo a do Gitu také nepatří.

```sh
source /Users/kuba/.espressif/tools/activate_idf_v6.0.2.sh
cd firmware
export IDF_COMPONENT_MANAGER=0
idf.py menuconfig
idf.py build
```

Aktivační skript může kvůli pomocnému `eim select` vrátit chybu i po aktivaci;
příkazy spouštěj po řádcích. Nahrávání do fyzické desky je samostatný krok.
V menu Betlem jsou fyzické GPIO ve výchozím stavu vypnuté (dry-run).
`RELAY_ACTIVE_LEVEL` v `main/board_pins.h` nastavuje polaritu: 1 HIGH / 0 LOW.
Veřejný Wokwi profil má GPIO povolené a používá LED. Nepoužívej jej na hardwaru.

## Časování a paměť

Web nastavuje ruční dobu, dobu za platbu, pravidelnou ukázku a limit zbývajícího
běhu. Všechny délky jsou celé sekundy 1 až `max_run_s`; maximum může být
1–3600 s. Interval ukázek je 1–86400 s. Výchozí ukázky jsou vypnuté,
interval 900 s, ukázka 20 s, ruční běh a odměna 120 s, maximum 900 s.

Časování je monotónní, nezávislé na synchronizaci hodin. Neobsahuje otevírací
hodiny ani noční klid. Ukázky během jiného běhu se přeskočí. Stop blokuje
automatiku do ručního Run nebo Resume. Po restartu je výstup vypnutý a blokace
Stop není zachována. Software nenahrazuje fyzické odpojení napájení.

Konfigurace je v nové NVS oblasti názvů `relay`; stará motorová konfigurace
`betlem` se neinterpretuje ani nepřevádí. Bankovní identity a síťová nastavení
zůstávají zachované. Změna časů je povolena jen při vypnutém relé.

## První spuštění a Wi-Fi

1. Před sestavením se nastaví pevné heslo `BETLEM_SETUP_PASSWORD` v lokálním
   ignorovaném `.env` podle [návodu](../docs/08-prvni-spusteni-wifi-a-test-plateb.md).
   Toto heslo předáš uživateli s deskou. Při prvním spuštění platí pro správce
   i servisní AP. Negeneruje se náhodně a nikdy se nevypisuje na sériový port.
2. Připoj se k `Betlem-AP` tímto heslem a otevři `http://192.168.4.1`.
3. Přihlas se stejným heslem. V bloku Wi-Fi nastav SSID a heslo místní sítě
   a potvrď Uložit Wi-Fi. Heslo AP je v rozbalovací části tohoto bloku,
   vlastní heslo správce má samostatný blok a uložení. Fio banka se ukládá zvlášť.
4. Změna Wi-Fi může přerušit spojení. Novou IP firmware vypíše do monitoru.
   AP po 30 s stabilního připojení zmizí; po 25 s výpadku sítě se vrátí.
   Při startu je AP přechodně dostupné i během připojování uložené sítě.
5. Otevřenou Wi-Fi musíš výslovně označit; prázdné pole hesla jinak znamená
   **ponechat uložené heslo**. Totéž platí pro token a heslo AP.

Hesla správce a AP jsou po první změně nezávislá. Stejný build respektuje
změny provedené přes web. Změna výchozího hesla v `.env` a nové nahrání
vědomě nastaví AP i správce na nové heslo a zachová ostatní nastavení. Zapomenuté heslo nelze
vyčíst z webu. BOOT za běhu při podržení 3 s zapne servisní AP na 10 minut bez smazání hesel.
Reset zapomenutého hesla správce tlačítkem není implementovaný;
**nemaž celou NVS bez zálohy nastavení**. Captive portal s DNS přesměrováním
není implementovaný; adresa AP je výslovně 192.168.4.1.

## Uložení tokenu a ochrana správy

ESP32 používá **NVS v interní flash**, nikoli EEPROM. Hesla a token přežijí
vypnutí i běžné aktualizace aplikace, pokud se nemaže NVS a nemění její oddíl.
Zápis probíhá až po validaci a potvrzeném `nvs_commit`. Chyba inicializace
NVS ji automaticky nesmaže a nepřijdeš tím potichu o konfiguraci relé.

- Celý záznam Wi-Fi, tokenu a správy je uložený jako **AES-256-GCM** s náhodným
  nonce a ověřením integrity. Samostatný náhodný klíč se ukládá do jiné
  položky NVS na daném zařízení. Token není ve flash jako prostý text.
- **Klíč je ve stejné fyzické flash. Úplný dump umožní dešifrování.** Toto
  chrání proti zběžnému čtení řetězců, nikoli proti útočníkovi s fyzickým
  přístupem. Sdílený hardcoded klíč by byl ještě slabší a nepoužíváme jej.
- Heslo správce má náhodnou sůl a PBKDF2-HMAC-SHA256 s 6 000 iteracemi na hardwaru (záměrně sníženo pro řízené místní prostředí). Výslovně veřejný simulační profil používá 1 000 iterací kvůli rychlosti instrukční simulace; počet je součástí uloženého záznamu. HMAC znovu používá připravené SHA-256 stavy a smyčka uvolňuje CPU podle uplynulého času. Ověření probíhá mimo zámek nastavení, takže neblokuje RGB LED, BOOT ani Wi-Fi události. Dřívější 60 000iterový záznam se převede při startu, pokud stále odpovídá výchozímu heslu; vlastní změněné heslo až po úspěšném přihlášení.
  Přihlášení má limit pěti pokusů za minutu. Jedna relace správce trvá
  maximálně podle 30min cookie; novým přihlášením se stará relace zneplatní.
- Relační cookie je `HttpOnly`, `SameSite=Strict`; zápisové požadavky navíc
  vyžadují `X-CSRF-Token` a kontrolu původu. Web nevrací hesla ani token,
  jen příznak, že jsou uložené. Prázdné hodnoty tajných polí znamenají
  ponechat původní; smazání vyžaduje zvláštní příznak.
- Web používá HTTP, proto spravuj zařízení jen přes důvěryhodnou LAN nebo
  chráněné servisní AP. Nevystavuj jej přímo na internet.
- Pro ochranu proti fyzickému dumpu je další etapa hardwarové NVS/flash
  šifrování (např. ochrana klíče přes HMAC eFuse) a Secure Boot. Nic z toho
  se v tomto projektu automaticky nepálí do eFuse ani neaktivuje na desce.

Read-only Fio token nesmí umožnit odesílání peněz, ale zpřístupní osobní
údaje o pohybech a účtu. Patří mezi tajné údaje. Zvol pouze právo čtení,
průběžně kontroluj platnost a obnov jej přes web před další sezónou.

## Bankovní režimy a omezení

Režimy `disabled`, `mock`, `production` lze měnit na webu, stejně jako token.
Mock je místní [Python server](../tools/fio_mock/README.md). Produkce používá
ověřené HTTPS, CA bundle, čas SNTP a pevný host Fio. Polling má pauzu alespoň
35 s po dokončení předchozího dotazu, také po změně režimu/tokenu.
Produkční URL obsahuje opakovaně čitelné sedmidenní období. Klient nenásleduje
redirecty ani nevypisuje URL s tokenem.

První odpověď nové produkční identity pouze nastaví výchozí ID bez odměn
za historii. Další nové kladné platby CZK přidávají `donation_duration_s`,
nejvýše do `max_run_s`. Mock a produkční tokeny mají oddělené checkpointy.
Checkpoint se zapisuje před zapnutím: pád mezi zápisem a zapnutím může
odměnu ztratit. Platby při Stop se evidují bez odměny.

Nejvyšší ID předpokládá vzrůstající ID; pozdější nižší ID se ignoruje.
Limit odpovědi je 32 KiB / 128 transakcí. Výpadek delší než sedm dní nemusí
být dohledán. Jsou uloženy nejvýše čtyři bankovní identity; vytlačená identita
při návratu dostane novou baseline. Nejde o garantovanou frontu odměn.
Skutečná Fio banka nebyla testovaná reálným tokenem.

## HTTP API

Veřejné jsou `GET /`, `GET /api/auth`, `POST /api/login` s `{password}`.
Login vrací CSRF a cookie. Ostatní API vyžadují přihlášení; POST/PUT i
`X-CSRF-Token` a kontrolu původu. Hlavičky mají limit 8 KiB kvůli Chrome
cookies sdíleným mezi localhost porty.

- `GET /api/config`: `version`, `demo_enabled`, `demo_interval_s`,
  `demo_duration_s`, `manual_duration_s`, `donation_duration_s`, `max_run_s`.
- `PUT /api/config`: celý tento objekt, pouze při vypnutém relé.
- `POST /api/run`: `{}` použije uloženou ruční dobu; `{duration_s:20}` ji pro
  tento běh přepíše (1 až maximum). Starý `motor_id` je odmítnut.
- `POST /api/stop`: vypnutí a pozastavení automatických spuštění.
- `POST /api/resume`: odblokování, nový interval ukázky, bez zapnutí relé.
- `GET /api/status`: `running`, `remaining_s`, `automation_paused`,
  `source` (`idle/manual/donation/schedule`), `next_demo_s` (-1 pokud vypnuto),
  `relay_pin`, `relay_active_level`, `reserved_relay_on` (vždy false),
  `dry_run`, `wifi_connected`, `ap_active`, `ip`, stav banky a poslední dárce. Neobsahuje motorové fáze ani token.
- `GET /api/settings`: stav Wi-Fi/AP, režim banky, mock URL, příznaky uložených
  hesel/tokenu a `simulation_build`; tajné hodnoty se nevracejí.
- `PUT /api/settings`: částečné změny Wi-Fi/AP, banky, write-only tokenu a
  hesla správce. Prázdný secret ponechá původní, explicitní smazání používá
  `clear_bank_token` nebo `clear_wifi_password`.
- `POST /api/logout`: zneplatnění relace.

## Ověření

```sh
./tests/run.sh
```

ASan/UBSan host testy ověřují časování relé, prodlužování, limity, pozastavení,
přeskočené intervaly, bankovní parser a ID, nastavení i PBKDF2 známé vektory.
[Wokwi](wokwi/README.md) ověřuje boot GPIO14/13 a skutečné HTTP API včetně platby.
OTA, garantovaná fronta odměn a hardwarové nouzové vypnutí nejsou implementované.
Lokální `components/json/` obsahuje cJSON 1.7.17 s MIT licencí pro offline build.

Plná předchozí varianta: `archive/full-motor-controller-2026-11-07` (`a61d18a`).

## Regrese webového rozhraní

Oddělené formuláře ověřuje headless test s veřejnou fake API, bez skutečné
desky, banky a `.env`. Na vývojovém počítači s instalovaným Playwright CLI a Chrome:

```sh
# Z kořene repozitáře:
NODE_PATH="$(npm root -g)/@playwright/cli/node_modules" node tools/web_settings_test.cjs
```

Ověří izolované payloady Wi-Fi/banky/hesla, zachování jiných rozepsaných změn,
skrytá pole režimů, opakování po chybě, potvrzení hesla a mobilní rozložení.

## Čas zařízení

Po připojení Wi-Fi ESP synchronizuje systémové UTC hodiny pomocí SNTP
(`pool.ntp.org`). Místní čas používá `Europe/Prague`, pravidla CET/CEST
s automatickým přepnutím poslední neděli v březnu a říjnu. Bankovní URL
nadále používá UTC, časování relé monotónní hodiny.

V přehledu webu je datum a čas skutečně načtený z ESP (obnova po 2 s),
příznak letního/zimního času a stáří poslední úspěšné synchronizace.
Po výpadku Wi-Fi hodiny běží dál; po vypnutí napájení je opět potřebná
synchronizace. Do té doby web výslovně ukazuje čekání, nikoli neplatné datum.
API `/api/status` přidává `time_valid`, `local_time`, `timezone`,
`time_zone_abbreviation`, `daylight_saving`, `utc_offset_s` a
`last_time_sync_age_s` (-1 před první synchronizací).

## Osvětlení

Podporováno je 18 nezávislých GPIO světelných kanálů se společným pražským
rozvrhem, čtyřmi efekty, plynulými přechody a časově omezenými náhledy.
Výchozí kanály jsou vypnuté. Viz [konfigurace, zapojení a API osvětlení](../docs/09-osvetleni-led.md).
