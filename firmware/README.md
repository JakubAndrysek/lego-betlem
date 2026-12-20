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

Web má samostatnou provozní dobu Betlému v pražském čase (výchozí
16:00–00:00), nezávislou na osvětlení. Stejný začátek a konec znamená
24hodinový provoz; konec před začátkem znamená přechod přes půlnoc.
Hodinová automatika se zapíná zvlášť a spustí se v nastavené minutě 0–59
každé provozní hodiny. Například minuta 15 a délka 120 s znamená 16:15,
17:15 atd., pokaždé dvě minuty. Všechny délky jsou celé sekundy 1 až
`max_run_s`; maximální limit je 1–3600 s. Výchozí automatika je vypnutá,
minuta 0, automatický běh 20 s, ruční a placený běh 120 s, maximum 900 s.

Bez synchronizovaného času se automatika ani placený běh nespouštějí.
Zmeškané/busy sloty se nedohánějí; opakovaná podzimní hodina běží nejvýše
jednou. Samotné délky běhu používají monotónní hodiny. Na konci provozní
doby se ukončí automatická/placená část běhu; probíhající ruční zkouška
nebo ruční doba se nezkrátí ani při souběhu s platbou. Platby zpracované
mimo provozní dobu se evidují, ale odměna se neodkládá na později.

Tlačítka „Vyzkoušet“ spouštějí rozepsanou délku hned, i mimo provozní dobu,
bez uložení a bez změny pozastavení automatiky. Používají uložené maximum
a odmítnou se, pokud relé právě běží. Zkouška banky ověřuje pouze délku
běhu za platbu, nikoliv spojení s Fio; skutečný tok plateb ověřuje Python mock.
LED mají nadále vlastní uložené náhledy pro jednotlivý kanál i všechna světla.
Stop vypne relé a pozastaví automatiku; Resume čeká na další hodinový slot.
Ruční spuštění automatiku odblokuje. Po restartu je relé vypnuté.
Software nenahrazuje fyzické odpojení napájení.

Při načtení původního formátu v1 se zachovají délky a bezpečnostní maximum.
Starý interval nemá jednoznačný hodinový ekvivalent, proto je nová automatika
po migraci vypnutá: nastav minutu/provozní dobu a výslovně ji zapni.
Wi-Fi, hesla, token, platební checkpointy ani konfigurace světel se nemění.

Konfigurace je v nové NVS oblasti názvů `relay`; stará motorová konfigurace
`betlem` se neinterpretuje ani nepřevádí. Bankovní identity a síťová nastavení
zůstávají zachované. Změna časů je povolena jen při vypnutém relé.

## První spuštění a Wi-Fi

1. Před sestavením se nastaví pevné heslo `BETLEM_SETUP_PASSWORD` v lokálním
   ignorovaném `.env` podle [návodu](../docs/08-prvni-spusteni-wifi-a-test-plateb.md).
   Toto heslo předáš uživateli s deskou. Při prvním spuštění platí pro správce
   i servisní AP. Negeneruje se náhodně a nikdy se nevypisuje na sériový port.
2. Připrav [důvěru certifikátu](../docs/08-prvni-spusteni-wifi-a-test-plateb.md#https-a-certifikát) pro fyzický HTTPS profil. Připoj se k `Betlem-AP` tímto heslem a otevři `https://192.168.4.1`.
3. Přihlas se stejným heslem. V bloku Wi-Fi nastav SSID a heslo místní sítě
   a potvrď Uložit Wi-Fi. Heslo AP je v rozbalovací části tohoto bloku,
   vlastní heslo správce má samostatný blok a uložení. Fio banka se ukládá zvlášť.
4. Změna Wi-Fi může přerušit spojení. Novou IP firmware vypíše do monitoru.
   AP má nejméně 15 minut po stabilním připojení; při zjištěném klientovi zůstává dostupné. Uložení Wi-Fi/AP a příchod/odchod AP klienta lhůtu obnoví; po 25 s výpadku sítě se vrátí.
   Při startu je AP přechodně dostupné i během připojování uložené sítě.
5. Otevřenou Wi-Fi musíš výslovně označit; prázdné pole hesla jinak znamená
   **ponechat uložené heslo**. Totéž platí pro token a heslo AP.

Hesla správce a AP jsou po první změně nezávislá. Firmware respektuje
uložená hesla i po změně `.env`. Výchozí heslo se použije pouze na dosud
neprovisionované desce; rebuild není reset přihlášení. Zapomenuté heslo nelze
vyčíst z webu. BOOT za běhu při podržení 3 s zapne servisní AP na 15 minut bez smazání hesel.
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
- Heslo správce má náhodnou sůl a PBKDF2-HMAC-SHA256 s 6 000 iteracemi na hardwaru (záměrně sníženo pro řízené místní prostředí). Výslovně veřejný simulační profil používá 1 000 iterací kvůli rychlosti instrukční simulace; počet je součástí uloženého záznamu. HMAC znovu používá připravené SHA-256 stavy a smyčka uvolňuje CPU podle uplynulého času. Ověření probíhá mimo zámek nastavení, takže neblokuje RGB LED, BOOT ani Wi-Fi události. Dřívější počet iterací se převede až po úspěšném přihlášení. Nesolený setup otisk se již nevytváří a starý klíč se odstraní.
  Přihlášení má limit pěti pokusů za minutu pro každou IP. Jedna relace správce má
  serverem vynucený absolutní limit 30 minut; novým přihlášením se stará relace zneplatní.
- Relační cookie je `HttpOnly`, `SameSite=Strict`; zápisové požadavky navíc
  vyžadují `X-CSRF-Token` a kontrolu původu. Web nevrací hesla ani token,
  jen příznak, že jsou uložené. Prázdné hodnoty tajných polí znamenají
  ponechat původní; smazání vyžaduje zvláštní příznak.
- Fyzický profil používá HTTPS na portu 443 a cookie Secure. Veřejná simulace používá HTTP.
  Port 80 na fyzickém profilu pouze přesměruje GET/HEAD na HTTPS, se zachováním cesty,
  query a fragmentu v prohlížeči. Pro oba servery nastav `CONFIG_LWIP_MAX_SOCKETS=16`.
  Před přihlášením nastav [důvěru lokální CA](../docs/08-prvni-spusteni-wifi-a-test-plateb.md#https-a-certifikát)
  a zkontroluj HTTPS v existujícím sdkconfig. Nevystavuj zařízení přímo na internet.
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
Limit odpovědi je 128 KiB / 128 transakcí. Výpadek delší než sedm dní nemusí
být dohledán. Jsou uloženy nejvýše čtyři bankovní identity; vytlačená identita
při návratu dostane novou baseline. Nejde o garantovanou frontu odměn.
Skutečná Fio banka nebyla testovaná reálným tokenem.

## HTTP API

Veřejné jsou `GET /`, `GET /api/auth`, `POST /api/login` s `{password}`.
Login vrací CSRF a cookie. Ostatní API vyžadují přihlášení; POST/PUT i
`X-CSRF-Token` a kontrolu původu. Hlavičky mají limit 8 KiB kvůli Chrome
cookies sdíleným mezi localhost porty.

- `GET /api/config`: `version: 2`, `demo_enabled`, `demo_minute`,
  `operating_start_minute`, `operating_end_minute`,
  `demo_duration_s`, `manual_duration_s`, `donation_duration_s`, `max_run_s`.
- `PUT /api/config`: celý tento objekt, pouze při vypnutém relé.
- `POST /api/run`: `{}` použije uloženou ruční dobu; `{duration_s:20}` ji pro
  tento běh přepíše (1 až maximum). Starý `motor_id` je odmítnut.
- `POST /api/stop`: vypnutí a pozastavení automatických spuštění.
- `POST /api/preview`: `{duration_s:10}` spustí zkoušku bez změny pozastavení a konfigurace.
- `POST /api/resume`: odblokování, čekání na další hodinový slot, bez zapnutí relé.
- `GET /api/status`: `running`, `remaining_s`, `automation_paused`,
  `source` (`idle/manual/donation/schedule/preview`), `next_demo_s` (-1 pokud vypnuto),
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

## Aktualizace existujícího řadiče v prohlížeči

Stránka instalátoru je v `docs/install.html`. GitHub Pages ji publikuje ze složky
`/docs` spolu s příručkou. Použij desktopový Chrome nebo Edge a USB datový kabel.

Po sestavení fyzického profilu ulož samotnou aplikaci do soukromé složky:

```sh
mkdir -p .device-local/updates
chmod 700 .device-local/updates
install -m 600 build-hardware/lego_betlem.bin .device-local/updates/lego-betlem-esp32s3-update.bin
```

Soubor předej správci přímo. Obsahuje výchozí heslo a serverový TLS klíč.
Můžeš jej také zpřístupnit přes časově omezený HTTPS odkaz na
`dev.kubaandrysek.cz` a použít parametr `binary` na stránce instalátoru.
Pro jednoduchou adresu funguje například
`install.html?binary=dev.kubaandrysek.cz/betlem.bin`.
U časově omezené adresy s parametry zakóduj celý odkaz jako hodnotu `binary`.
Hosting musí vrátit soubor přímo s hlavičkou
`Access-Control-Allow-Origin: https://jakubandrysek.github.io`.
Pokud CORS není k dispozici, lze soubor stáhnout a vybrat ručně.

Na Windows 10 a 11 připoj nejprve nativní konektor **USB**. Ten používá
USB Serial/JTAG přímo na ESP32-S3. Konektor **UART** vede přes samostatný
převodník a může vyžadovat jeho ovladač. Na čistých Windows nech doběhnout
automatickou instalaci ovladače a zkontroluj nový COM port.
Instalátor kontroluje ESP32-S3, 8MB flash a stávající tabulku oddílů.
Zapisuje jen aplikaci na `0x10000` a ověřuje kontrolní součet zápisu.
Tento postup je určen pro už nainstalovaný Betlém. První instalace na
prázdný ESP potřebuje plný postup nahrávání přes ESP-IDF z této příručky.
Po aktualizaci lze na stejné stránce otevřít sériovou konzoli na 115 200 baud.

Limit odpovědi Fio je 128 KiB a parser přijímá nejvýše 128 pohybů v jednom
výpisu. Velikost výpisu závisí na pohybech v dotazovaném období. Délka
provozu sama o sobě velikost nezvyšuje, protože se dotazuje klouzavé období.
