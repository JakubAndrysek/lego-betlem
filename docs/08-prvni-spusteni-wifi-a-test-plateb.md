# První spuštění ESP32, změna Wi-Fi a testovací platby

Aktuální varianta s původním Mega a relé GPIO14. ESP32-S3 má trvalé napájení
před relé. GPIO13 zůstává vypnuté. RGB LED je na GPIO48, BOOT na GPIO0.
Do Mega se nic nenahrává.

Fyzický profil nyní používá HTTPS. Před předáním zařízení připrav na klientovi
[důvěru certifikátu](#https-a-certifikát). Starší HTTP firmware se tímto návodem
sám neaktualizuje; veřejný Wokwi profil používá HTTP.

## Připojení k právě nahrané desce

1. Po připojení napájení počkej na start. Nová deska bez uložené Wi-Fi žlutě
   bliká a nabízí síť **Betlem-AP**.
2. Na mobilu nebo počítači vyber Betlem-AP. Použij pevné výchozí heslo,
   které majitel zadal do lokálního `.env` před sestavením firmwaru a předal
   spolu se zařízením. Stejné výchozí heslo platí i pro správce webu.
   Žádný sériový port ani Arduino IDE nejsou potřeba. Pokud později změníš
   heslo AP nebo správce na webu, použij příslušné nové heslo.
3. Systém může upozornit, že tato Wi-Fi nemá internet. Zůstaň připojený.
   V prohlížeči otevři přesně **https://192.168.4.1** a přihlas se.
   Není implementované automatické přesměrování captive portálu.
4. V bloku **Wi-Fi** zadej název místní **2,4GHz Wi-Fi**, heslo a ulož.
   ESP32-S3 se nepřipojuje do sítě dostupné pouze v pásmu 5 GHz.
   Potvrď tlačítkem **Uložit Wi-Fi**. Heslo AP je v rozbalovací části tohoto
   bloku; heslo správce se mění samostatně v bloku **Heslo správce**.
5. Po připojení svítí LED zeleně. Vrať mobil/počítač do místní Wi-Fi.
   IP desky najdeš v DHCP seznamu routeru nebo na sériovém portu v řádku
   `Web: https://...`. Na této IP je tentýž web. Pokud jsi ještě na AP, blok
   Wi-Fi ukazuje IP připojené desky. AP zůstává nejméně 15 minut po stabilním připojení.
   Uložení Wi-Fi/AP nebo příchod/odchod AP klienta obnoví ochrannou lhůtu.
   Dokud je zjištěný připojený AP klient, automatické vypnutí se odkládá.
   Web ukazuje zbývající čas a IP odkaz se otevírá do nové karty.
   Pokud telefon sám přepne do obvyklé Wi-Fi, můžeš se vrátit na Betlem-AP
   a IP přečíst. Při dotazu telefonu zvol zůstat v síti bez internetu.

Při chybném hesle nebo nedostupné síti zůstane/znovu vznikne Betlem-AP.
Prázdné pole hesla znamená ponechat uložené heslo. Pro novou síť s jiným
heslem je nutné vyplnit nové. Otevřenou síť označ checkboxem.

## Barvy RGB LED

| Signalizace | Význam |
| --- | --- |
| Bliká modře | Připojuje se k uložené Wi-Fi / síť není dostupná |
| Bliká žlutě | První nastavení bez Wi-Fi nebo dočasný servisní režim BOOT |
| Svítí zeleně | Připojeno k Wi-Fi, relé vypnuté |
| Svítí fialově | Relé GPIO14 zapnuté (má přednost před síťovou signalizací) |
| Svítí bíle | BOOT je právě stisknutý |

Při blikání modře může být současně dostupné fallback AP. Barva nerozlišuje
stav bankovního serveru; ten je na webu. Signál GPIO14 je ve fyzickém profilu
povolen. Skutečné sepnutí kontaktu závisí také na správném
`RELAY_ACTIVE_LEVEL` v `firmware/main/board_pins.h`: 1 = HIGH, 0 = LOW.

## Přestěhování do jiné sítě

- Pokud původní Wi-Fi není dostupná, ESP při startu otevře Betlem-AP; po
  pozdějším výpadku jej obnoví přibližně po 25 s. Připoj se k AP a na
  https://192.168.4.1 změň SSID a heslo. Heslo AP a správce zůstává původní.
- AP můžeš otevřít také ručně: **na již běžící desce podrž BOOT alespoň 3 s
  a pusť**. Servisní režim ponechá AP dostupné 15 minut i při připojené Wi-Fi.
  Další samostatné podržení dobu obnoví. Nepřeruší právě běžící relé.
- BOOT nemaže Wi-Fi, bankovní token ani hesla a neobchází přihlášení.
  Pro změnu sítě stále potřebuješ heslo AP a správce.
- BOOT při zapínání/resetu slouží pro ROM nahrávací režim. Pro servisní AP
  nejdřív nech desku normálně naběhnout, teprve potom drž BOOT.
- Zapomenuté heslo správce nemá v této verzi tlačítkový reset. Zachovej si
  přihlašovací údaje. Stejný firmware zachová webem změněná hesla.
  Změna `.env` a nový build uložené heslo neresetují. Počáteční heslo se
  používá jen při prvním vytvoření nastavení; nemaž NVS kvůli změně hesla.

## Hodinový plán Betlému a zkoušky

V „Časy spínání“ nastav vlastní provozní dobu Betlému, například 16:00–23:00.
Tato doba nijak nemění denní rozvrh osvětlení. Provozní doba platí pro
hodinovou automatiku i běhy za platbu; ruční běh a zkouška fungují i mimo ni.
Stejný čas od/do znamená celý den, např. 22:00–02:00 funguje přes půlnoc.
Čas je Praha s automatickým letním/zimním časem.

Zaškrtni „Hodinová automatika“, nastav minutu hodiny 0–59 a délku v sekundách.
Příklad: minuta 15, délka 120 s → v 16:15, 17:15, … běh dvě minuty.
Zameškané a obsazené sloty se nepřehrají později; po restartu se nespouští
okamžitá náhradní ukázka. Na konci provozní doby se automatický/placený běh
ukončí. Platba zpracovaná mimo tuto dobu se zaznamená bez odloženého běhu.

„Vyzkoušet ruční/hodinovou dobu/dobu za platbu“ použije právě rozepsanou délku
bez uložení. Bezpečnostní maximum bere z uložené konfigurace. Zkouška nemění
pozastavení automatiky a sama po nastaveném čase skončí; ihned ji ukončí
„Vypnout a pozastavit“. Tlačítko zkoušky u Fio je jen test délky relé, nikoliv
simulace odpovědi banky. Celý tok plateb ověř pomocí Python mock serveru níže.
U osvětlení zůstávají zkoušky každého kanálu i všech uložených světel na 10 s.
„Ověřit připojení“ u Wi-Fi pouze znovu přečte aktuální stav, rozepsané heslo
neukládá. Heslo správce se zkouší normálním přihlášením.

Po migraci ze starého sekundového intervalu jsou zachovány délky, ale hodinová
automatika je vypnutá, dokud nový plán výslovně nenastavíš a nezapneš.

## Samostatné ukládání nastavení

Wi-Fi, Fio banka, časy a heslo správce mají vlastní blok a vlastní tlačítko.
Uložení Wi-Fi neposílá žádné bankovní údaje a naopak. Rozepsané údaje v jiném
bloku zůstanou zachované. Žlutý text označuje neuložené změny; tlačítko je
aktivní až po změně. Při chybě ukládání formulář zůstává vyplněný pro opakování.

Režim banky zobrazí pouze potřebná pole: Testování adresu mocku, Skutečný účet
token a potvrzení produkce. Skrytá rozepsaná pole se při změně režimu neodesílají.
Prázdné tajné pole ponechá uloženou hodnotu. Nové heslo správce je nutné vyplnit
dvakrát a uložit samostatně; pak se přihlásíš znovu.

Aktuální připojení a IP v bloku Wi-Fi se obnovují automaticky, aniž by přepisovaly
rozepsaný formulář. V bloku banky je průběžný stav poslední kontroly.

## Python mock Fio na skutečné desce

ESP i počítač připoj do stejné místní Wi-Fi; počítač už nemá být jen v Betlem-AP.
Z kořene projektu v prvním terminálu:

```sh
python3 tools/fio_mock/server.py --host 0.0.0.0 --port 8081
```

Pokud už port používá starý testovací server, ukonči jej v jeho terminálu
Ctrl+C. Přístup Pythonu z místní sítě případně povol ve firewallu macOS.
Host/guest izolace Wi-Fi nesmí blokovat spojení mezi ESP a počítačem.

Zjisti LAN IP počítače. Na macOS nejdřív zjisti rozhraní Wi-Fi:

```sh
networksetup -listallhardwareports
# Použij Device pro Wi-Fi, typicky en0:
ipconfig getifaddr en0
```

Na webu ESP v bloku **Fio banka** vyber **Testovací Python server**, vlož adresu
s IP počítače, například:

```text
http://192.168.1.42:8081/v1/rest/last/mock-token/transactions.json
```

Potvrď tlačítkem **Uložit banku**. `localhost`, `127.0.0.1` a `host.wokwi.internal` zde nepoužívej:
první dvě adresy by znamenaly samotné ESP, třetí patří jen do Wokwi.
Skutečný bankovní token pro mock nepotřebuješ. Produkci nezapínej.
V přehledu se po nejbližším dotazu zobrazí `ok_mock`, HTTP 200.

Nejdřív vyzkoušej ruční spuštění: nastav krátký ruční čas, ulož při vypnutém
relé a stiskni **Zapnout Betlém**. LED zfialoví a po doběhu se vrátí na zelenou.
Pokud používáš Stop, automatika se pozastaví. Před testovací platbou stiskni
**Obnovit automatiku**, jinak se platba pouze zaeviduje bez zapnutí.

Ve druhém terminálu posílej testovací platby:

```sh
python3 tools/fio_mock/cli.py donate --amount 50 --name 'Test 1' --message 'Prvni spusteni'
python3 tools/fio_mock/cli.py state
# Dalsi platba za behu prida nastaveny cas:
python3 tools/fio_mock/cli.py donate --amount 100 --name 'Test 2' --message 'Prodlouzeni'
```

Do 35 s od nejbližšího volného dotazu se na webu objeví dárce a ESP sepne
relé na nastavený **Čas za jednu příchozí platbu**. Během již zapnutého relé
se doba prodlouží, nejvýše do nastaveného maxima. Vypni pro tento test
pravidelné ukázky, pokud chceš jasně rozeznat důvod spuštění.
Čas dotazu je 35 s **po dokončení** předchozího požadavku, při výpadku může
čekání zahrnovat i jeho timeout. Mock zachovává transakce a kurzor přes restart.

`state` platby nespotřebuje. Ruční čtení bankovního endpointu přes curl by
posunulo mock kurzor před ESP. Replay stejného ID nesmí relé zapnout znovu:

```sh
python3 tools/fio_mock/cli.py replay
python3 tools/fio_mock/cli.py fail --status 500 --count 2
```

Mock je lokální test bez skutečného převodu peněz. Při `0.0.0.0` jsou jeho
administrační endpointy dostupné místní síti; používej důvěryhodnou síť.
Úplný popis příkazů je v [README mocku](../tools/fio_mock/README.md).

## Pevné heslo mimo Git

Před prvním sestavením skutečného firmwaru:

```sh
cp .env.example .env
chmod 600 .env
```

V lokálním `.env` vyplň `BETLEM_SETUP_PASSWORD` vlastním heslem 12–63
znaků ASCII; pro mezeru nebo speciální znaky použij uvozovky jako v JSON.
Soubor se neprovádí jako shell a nepodporuje dosazování proměnných.
Skutečnou hodnotu neposílej do issue/commitu. Kamarádovi předáš pouze zařízení,
heslo, veřejný certifikát CA a kroky 1–5 tohoto návodu.

`.env` je ignorovaný Gitem, `.env.example` obsahuje jen prázdnou šablonu.
Build vytvoří soukromou hlavičku jen v ignorovaném build adresáři. Heslo
není v `sdkconfig`, CMake argumentech ani sériovém výpisu. Bez platného `.env`
sestavení fyzického profilu skončí chybou, žádné náhodné heslo se negeneruje.
Wokwi `.env` nečte a obsahuje pouze veřejné simulační heslo.

Pevné heslo je podle zadání součástí výsledného firmware BIN/ELF, proto ani
soukromé build artefakty neposílej do Gitu. Na nové desce inicializuje AP a
správce. Aktualizace respektuje uložená hesla i po změně `.env`; toto již
není způsob jejich resetu. Uložené heslo změň v administraci. Wi-Fi, token
a platby se běžným nahráním nemažou. Při pouhé změně Wi-Fi se `.env` ani firmware nemění.

## HTTPS a certifikát

Fyzický profil zapíná `CONFIG_BETLEM_WEB_HTTPS=y`. Zkontroluj tuto volbu
v `idf.py menuconfig` (menu Betlem) i u dříve vytvořeného `sdkconfig.hardware`.
Veřejná simulace zůstává na HTTP; běžný obecný dry-run také, pokud HTTPS nezapneš.
Na fyzickém HTTPS profilu port 80 přesměruje GET/HEAD na HTTPS (302),
se stejnou cestou a query; prohlížeč zachová i `#power-settings`. Přihlášení
a API jsou dostupné pouze přes HTTPS. V existujícím sdkconfig nastav také
`CONFIG_LWIP_MAX_SOCKETS=16`, aby zbyly sockety pro oba servery a bankovní klient.

Do `.env` lze vedle hesla doplnit například:

```dotenv
BETLEM_TLS_HOSTS=192.168.4.1,192.168.0.191,betlem.local
```

Použij skutečnou IP a ideálně pro ESP nastav v routeru DHCP rezervaci. Seznam
je bez uvozovek, pouze IP/DNS jména oddělená čárkou. `betlem.local` se do
certifikátu přidá, ale firmware zatím nemá mDNS responder; samotné jméno nemusí
být v síti přeložitelné. Bez této proměnné se přidá IP AP a `betlem.local`.
Změna LAN IP mimo seznam vyžaduje doplnit seznam, znovu sestavit a nahrát firmware.

Build s OpenSSL vytvoří `.device-local/tls/`: lokální CA, její signing key
a serverový certifikát/klíč. CA se při běžném sestavení zachová. Certifikát
serveru má platnost 825 dnů; build jej obnoví, pokud zbývá méně než 30 dnů
nebo se změní seznam adres. Obnovení v zařízení vyžaduje nový flash.

Před přihlášením předej kamarádovi bezpečným kanálem jen **`ca-cert.pem`**
a nainstaluj ho jako důvěryhodnou CA. Na macOS jej otevři v Klíčence,
ověř otisk s předávajícím a nastav důvěru pro SSL; na jiných systémech použij
správu důvěryhodných certifikátů systému/prohlížeče. Instaluj jen vlastní
ověřenou CA. Soukromé `ca-key.pem` a `server-key.pem` se nepředávají.
Otisk veřejného certifikátu lze zobrazit:

```sh
openssl x509 -in .device-local/tls/ca-cert.pem -noout -fingerprint -sha256
```

Otevři `https://192.168.4.1` na AP nebo `https://<rezervovaná-IP>` v LAN.
Prohlížeč musí zobrazovat platné zabezpečené spojení. Varování neobcházej;
zkontroluj důvěru CA, správné datum klienta a zda je adresa v certifikátu.
Čisté HTTP neumí ochránit heslo/token před prostředníkem v síti.
Klíče i produkční BIN obsahující serverový klíč zůstávají soukromé.

## Sestavení fyzického profilu a sériový monitor

Z kořene repozitáře, jednotlivé řádky:

```sh
source /Users/kuba/.espressif/tools/activate_idf_v6.0.2.sh
export IDF_COMPONENT_MANAGER=0
idf.py -C firmware -B "$PWD/build-hardware" \
  -D SDKCONFIG="$PWD/firmware/sdkconfig.hardware" \
  -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;hardware/sdkconfig.defaults' build
idf.py -C firmware -B "$PWD/build-hardware" -p /dev/cu.usbserial-120 -b 230400 flash
idf.py -C firmware -B "$PWD/build-hardware" -p /dev/cu.usbserial-120 monitor
```

Monitor ukončíš Ctrl+]. Pokud se deska hlásí pod jiným portem, nahraď jej.
Nahrává se pouze ESP; NVS nastavení se běžným flash nemaže.
Fyzický profil má 8MB flash, PSRAM vypnutou, GPIO relé povolené, prázdné
Wi-Fi a bankovní počáteční údaje, pevné soukromé heslo z `.env` a žádné
veřejné simulační heslo.
Výchozí obecný build je nadále dry-run. Wokwi profil nenahrávej do skutečné desky.

Ověření této desky přes esptool 2026-11-07: ESP32-S3 QFN56 rev0.1,
8MB Quad SPI flash, eFuse `get_psram_cap() == 0` (bez in-package PSRAM).
Samotný tento příznak by neodhalil dodatečný samostatný čip externí PSRAM
na nestandardní desce; odpovídá běžné základní variantě N8.

Zdroje implementace GPIO/RMT:
[oficiální DevKitC-1 návod](https://docs.espressif.com/projects/esp-idf/en/v4.4.3/esp32s3/hw-reference/esp32s3/user-guide-devkitc-1.html),
[Espressif flash a PSRAM](https://documentation.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html).
RMT používá lokální ESP-IDF 6.0.2 ovladač a copy encoder; žádná knihovna se nestahuje.
