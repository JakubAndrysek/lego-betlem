# LEGO Betlém — ESP-IDF firmware

ESP32-S3 DevKitC-1 / ESP32-S3-WROOM-1 **bez PSRAM / Octal paměti**, ESP-IDF
**v6.0.2**, C++, bez Arduino vrstvy. Fyzické motorové výstupy jsou ve výchozím
sestavení vypnuté (dry-run). Nahrávání do skutečné desky je samostatný krok.

## Funkce

- Osm pojmenovaných motorů, každý dvě fáze: pauza, rychlost 0–99, směr 0–2,
  čas pohybu 0–99 s. Nezávislá motorová úloha s periodou 20 ms.
- Český mobilní web ve firmware: konfigurace motorů, NVS, okamžitý samostatný
  test jednoho motoru nejvýše 5 s, společná scéna 20 s a blokující Stop.
- Přihlášení správce a nastavení Wi-Fi, servisního AP, bankovního režimu a
  tokenu přes web. Změna sezónního tokenu nevyžaduje nový firmware.
- Wi-Fi klient se opakovaně připojuje; při nedostupnosti zůstane/znovu vznikne
  WPA2 servisní síť `Betlem-AP`, web `http://192.168.4.1`.
- Mock banky přes HTTP; volitelná skutečná Fio banka přes ověřené HTTPS,
  SNTP a opakovaně čitelné sedmidenní období. Interval nejméně 35 s po
  dokončení požadavku platí i při změně režimu nebo tokenu.

## Sestavení

```sh
cd firmware
source /Users/kuba/.espressif/tools/activate_idf_v6.0.2.sh
export IDF_COMPONENT_MANAGER=0
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
```

Aktivační skript může kvůli poslednímu pomocnému `eim select` vrátit chybu i
po úspěšné aktivaci; příkazy spouštěj po řádcích, nikoli přes `&&`.
Projekt má lokální závislosti a nepotřebuje při sestavení stahovat knihovny.
`SDKCONFIG` a build nepatří do Gitu; mohou obsahovat místní vývojové údaje.

V menu **Betlem** ponech výstupy vypnuté, dokud neověříš zapojení. Výchozí
PWM je 490 Hz, interval banky 35 s. Volby SSID/heslo/mock URL jsou pouze
počáteční hodnoty při první inicializaci; později rozhodují uložená webová
nastavení. Pro skutečnou instalaci je lze nechat prázdné.

`BETLEM_SIMULATION_BOOTSTRAP_PASSWORD` je jen **veřejné testovací heslo pro
simulátor**, ne produkční přihlašovací údaj. Na skutečné desce musí zůstat
prázdné. Wokwi konfiguraci a příkazy popisuje samostatný návod simulace.

## První spuštění a Wi-Fi

1. Na nové desce se jednou vygeneruje jedinečné heslo pro přihlášení správce
   i servisní AP. Sériový port jej **pouze při první inicializaci** vypíše
   v řádku `FIRST SETUP`. Zaznamenej jej; při běžném restartu se nevypisuje.
2. Připoj se k `Betlem-AP` tímto heslem a otevři `http://192.168.4.1`.
3. Přihlas se stejným heslem. V sekci Wi-Fi a banka nastav SSID a heslo místní
   sítě, vlastní heslo správce a případně nové heslo servisního AP.
4. Změna Wi-Fi může přerušit spojení. Novou IP firmware vypíše do monitoru.
   AP po 30 s stabilního připojení zmizí; po 25 s výpadku sítě se vrátí.
   Při startu je AP přechodně dostupné i během připojování uložené sítě.
5. Otevřenou Wi-Fi musíš výslovně označit; prázdné pole hesla jinak znamená
   **ponechat uložené heslo**. Totéž platí pro token a heslo AP.

Hesla správce a AP jsou po první změně nezávislá. Zapomenuté heslo nelze
vyčíst z webu. Zatím není hardwarové tlačítko pro reset pouze správy;
**nemaž celou NVS bez zálohy motorů**. Captive portal s DNS přesměrováním
není implementovaný; adresa AP je výslovně 192.168.4.1.

## Uložení tokenu a ochrana správy

ESP32 používá **NVS v interní flash**, nikoli EEPROM. Hesla a token přežijí
vypnutí i běžné aktualizace aplikace, pokud se nemaže NVS a nemění její oddíl.
Zápis probíhá až po validaci a potvrzeném `nvs_commit`. Chyba inicializace
NVS ji automaticky nesmaže a nepřijdeš tím potichu o konfiguraci motorů.

- Celý záznam Wi-Fi, tokenu a správy je uložený jako **AES-256-GCM** s náhodným
  nonce a ověřením integrity. Samostatný náhodný klíč se ukládá do jiné
  položky NVS na daném zařízení. Token není ve flash jako prostý text.
- **Klíč je ve stejné fyzické flash. Úplný dump umožní dešifrování.** Toto
  chrání proti zběžnému čtení řetězců, nikoli proti útočníkovi s fyzickým
  přístupem. Sdílený hardcoded klíč by byl ještě slabší a nepoužíváme jej.
- Heslo správce má náhodnou sůl a PBKDF2-HMAC-SHA256 s 60 000 iteracemi na hardwaru. Výslovně veřejný simulační profil používá 1 000 iterací kvůli rychlosti instrukční simulace; počet je součástí uloženého záznamu. Smyčka pravidelně uvolňuje CPU, aby neblokovala watchdog.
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

## Bankovní režimy

### Vypnuto

Neprovádí bankovní požadavky. Motory lze dál testovat ručně.

### Testovací Python server

Zadej plnou HTTP adresu podle [návodu mocku](../tools/fio_mock/README.md),
například `http://IP_PC:8081/v1/rest/last/mock-token/transactions.json`.
Na skutečné ESP nepoužívej `localhost`; odkazoval by na samotnou ESP.
Mock používá vlastní transakční identitu oddělenou od produkčního tokenu.

### Produkce Fio

Na webu vlož platný 64znakový read-only token, vyber Produkce a výslovně
zaškrtni potvrzení. Skutečná URL je pevná a nejde uživatelsky přepsat na
jiný host:

```text
https://fioapi.fio.cz/v1/rest/periods/{TOKEN}/{UTC_DNES_MINUS_7}/{UTC_DNES}/transactions.json
```

Firmware čeká na platný čas ze SNTP, kontroluje TLS certifikát vůči bundle
CA a nepřesměrovává požadavky. Zápisová API Fio neimplementuje. HTTP klient
nevypisuje URL s tokenem; status ukazuje pouze obecný stav a HTTP kód.

První úspěšná odpověď **nové produkční identity** pouze nastaví výchozí ID:
staré platby z období nespouští motory. Teprve novější ID spouštějí odměnu.
Režim/token identifikují samostatný SHA256 namespace. Jsou uloženy nejvýše
čtyři identity; při vytlačení staré identity proběhne nová bezpečná baseline.
Změna nastavení zneplatní rozpracovanou odpověď před použitím na motory.

Přijímají se jen kladné částky CZK; každá přidá 120 s, celkový zbytek běhu je
nejvýše 900 s. Dar během individuálního testu přepne na běžnou scénu, nikoli
na prodloužený test jediného motoru. Stop blokuje automatické spuštění do
ručního Run. Platby přijaté během blokace se evidují, ale neodmění.

**Zbývající omezení:** nejvyšší ID předpokládá vzrůstající ID; pozdější nižší
ID se ignoruje. Opakovatelný výpis pomůže obnovit ztracenou odpověď během
sedmi dnů, ne delší výpadek. Checkpoint se zapisuje před roztočením, takže
pád mezi zápisem a startem může odměnu ztratit. Nejde o transakční frontu
s garantovaným doručením. Odpověď má limit 32 KiB / 128 transakcí a větší
výpis selže bez odměn. Skutečná banka nebyla ověřena reálným tokenem.

## Motory a převzatá konfigurace

m0–m2 odpovídají [EEPROM exportu](../legacy/backups/2026-11-05-mega2560/motory.csv).
m3 má zachovanou první fázi a známou pauzu/rychlost druhé; je zakázaný a
vyžaduje doplnění. Chybějící směr/čas jsou pouze v novém modelu bezpečně
nulové. m4–m7 jsou zakázané a vyžadují konfiguraci. Originální záloha se nemění.

Rychlost se převádí jako původní `map(speed,0,99,80,255)`: i rychlost 0 je
PWM 80. Zastavení určuje vypnutý motor, směr 0 nebo doba pohybu 0. Při změně
směru se enable ihned zastaví a po minimálně 1 ms se nastaví další směr.
Piny jsou v `main/board_pins.h` a v [návodu zapojení](../docs/02-hardware-a-zapojeni-esp32s3.md).

Časy mají nově skutečnou nastavenou délku; nulové úseky se přeskakují.
Staré sekundové přechody o tick později a chování nulových dob se nekopírují.
Výchozí 490 Hz je blízko Mega; původní m4 na pinu 13 používal asi 977 Hz,
takže pohyb bude potřeba fyzicky porovnat. Po startu se motory automaticky
neroztočí, dokud nepřijde Run nebo nová odměna. Blokace Stop není trvalá
přes restart a není hardwarovým nouzovým odpojením.

## HTTP API

Veřejné: `GET /` (statické UI), `GET /api/auth`, `POST /api/login`.

HTTP server přijímá nejvýše 8 KiB hlaviček. Rezerva je potřeba i pro Chrome:
cookies pro `localhost` se sdílejí mezi porty různých místních aplikací.
Regresní Wokwi webový test ověřuje načtení i přihlášení s další 3KiB cookie.

```json
POST /api/login
{"password":"heslo-spravce"}
```

Odpověď vrátí `{ "csrf": "..." }` a relační cookie. Všechny následující API
vyžadují cookie; POST/PUT navíc hlavičku `X-CSRF-Token`.

- `POST /api/logout`: zneplatní relaci.
- `GET /api/config`: `{version:1,motors:[...8 položek...]}`; motor má `id`,
  `name`, `enabled`, `needs_configuration`, `phases` (přesně dvě).
  Fáze je `{pause_s:5,speed:70,direction:1,duration_s:3}`.
- `PUT /api/config`: celý objekt; pouze při stojících motorech, rozsahy
  celé hodnoty 0–99, směr 0–2. Neúplný motor nelze povolit.
- `POST /api/run`: `{"duration_s":20}` (1–900 s) nebo
  `{"duration_s":5,"motor_id":0}` (1–5 s, ihned rychlost/směr první fáze).
- `POST /api/stop`: zastaví a blokuje další automatické spuštění.
- `GET /api/status`: motorové stavy, odpočet, režim dry-run, obecný stav
  banky, poslední dárce a ID jako string. Neobsahuje token ani URL banky.
- `GET /api/settings`: `wifi_ssid`, `wifi_open`, `wifi_password_set`,
  `ap_password_set`, `bank_mode`, `mock_url`, `bank_token_set`,
  `production_armed`, `wifi_connected`, `ap_active`, `ip`, `simulation_build`.
- `PUT /api/settings`: částečná změna veřejných nastavení a write-only
  `wifi_password`, `ap_password`, `bank_token`, `new_admin_password`.
  Explicitní smazání: `clear_wifi_password`, `clear_bank_token`.
  Režimy: `disabled`, `mock`, `production`. Vrací `{ok,relogin_required}`.
  Změna admin hesla zneplatní relaci. AP/admin heslo alespoň 12 znaků;
  WPA2 Wi-Fi heslo 8–63 znaků, SSID nejvýše 32 bajtů.

## Ověření a další etapy

```sh
./tests/run.sh
```

Host testy ASan/UBSan ověřují sekvencer, PWM, validaci importu, Fio parser,
rozsahy ID, síťové vstupy, token/URL validaci a UTC interval přes konec roku.
IDF build ověřuje integraci. Přihlášení, crypto/NVS a fallback AP potřebují
navíc simulaci nebo fyzickou desku; úspěšný překlad není důkaz funkčního rádia.

Nadále chybí pravidelné ukázky/noční klid, nastavitelná odměna, garantovaná
fronta odměn, OTA, víc než dvě fáze a import/export přes web. NTP nyní slouží
ověření TLS, nikoli plánování otevírací doby.

`components/json/` obsahuje cJSON 1.7.17 z místní distribuce ESP-IDF 5.2.2
s přiloženou MIT licencí. IDF6 již JSON nemá jako vestavěný komponent;
lokální kopie dovoluje sestavení bez stahování knihoven.
