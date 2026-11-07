> **Historická studie přímého řízení motorů.** Aktuální varianta zachovává Mega
> a spíná jeho napájení přes relé. Použij [aktuální zapojení 07](07-esp32-rele-pred-mega.md).
> Původní měnič Mega neseřizuj podle této studie na 5 V.

# Nové řízení Betlému: ESP-IDF a web

Rozhodnutí z 2026-11-05. Základní ESP32-S3 DevKit **bez PSRAM**, původní čtyři
L298N a osm DC motorů, LCD nahrazené webem. První implementace je vývojový
základ v [firmware/](../firmware/README.md), nikoli hotová produkční bankovní aplikace.

> Aktualizace: Wi-Fi provisioning, přihlášení správce, write-only bankovní token
> a přepínání mock/produkce už jsou implementované. Ověřený Wokwi start a
> webové API popisuje [návod simulace](../firmware/wokwi/README.md).
> Aktuální bezpečnost a skutečné limity popisuje [README firmware](../firmware/README.md).

## Co zachováme a co měníme

- Identitu m0–m7, oba směry a stupnici rychlosti 0–99 zachováme.
- První verze má **dvě fáze na motor** jako Mega. Každá fáze obsahuje
  pauzu, rychlost, směr a dobu pohybu; cyklus se opakuje po dobu povoleného běhu.
- Import m0–m2 odpovídá [EEPROM](../legacy/backups/2026-11-05-mega2560/nastaveni-motoru.md).
  m3 zachovává známé hodnoty, ale má neplatnou druhou fázi, proto je zakázaný
  a vyžaduje potvrzení. m4–m7 jsou zakázané a vyžadují kompletní konfiguraci.
  Náhradní nuly v novém modelu nejsou tvrzení o obsahu staré EEPROM.
- Nový časovač používá skutečné časové termíny. Staré přechody o tick později
  a nenulové chování nulových fází nejsou automaticky přeneseny. Při oživení
  porovnáme m0–m2 fyzicky a rozhodneme, zda upravit časy nebo přidat kompatibilitu.
- Nová [mapa pinů](02-hardware-a-zapojeni-esp32s3.md) sleduje rohy krabičky.
  Jeden konektor pro každý L298N, dva vlevo, dva vpravo; samostatné napájení.

## První použitelný celek

Čisté **ESP-IDF 6.0.2**, C++, vestavěné `esp_http_server`, `esp_http_client`,
NVS a LEDC. Osm hardwarových PWM kanálů. Žádné Arduino jádro ani cloudové
webové knihovny. Webové soubory jsou součástí firmware a fungují bez CDN.
PSRAM není potřeba.

Motorový sekvencer běží nezávisle na bankovním požadavku, aktualizuje výstupy
v krátké periodě. Síťový timeout nesmí prodloužit čas běhu motorů. Webové
čtení pořizuje kopii stavu; odesílání odpovědi nesmí držet zámek řízení.
Konfigurace se mění a zapisuje do NVS až při zastavené scéně.

Výchozí sestavení **neovládá fyzické GPIO**; dovolí vyzkoušet logiku a web.
Výstupy se povolí až nastavením projektu po kontrole zapojení. V této etapě
se do připojené Mega ani do ESP nic automaticky nenahrává.

## Web místo LCD

### Přehled a servis

Nahoře je stav scény, zbývající čas, poslední dotaz banky a poslední dárce.
Tlačítko spustí celou scénu na omezenou dobu. Výrazný Stop zastaví všechny
motory a zároveň zablokuje další automatická spuštění; nové ruční spuštění
blokaci uvolní. Jde o softwarové zastavení, nikoli o hardwarové odpojení napájení.

Web zřetelně ukazuje, zda běží simulace nebo skutečné výstupy. Pro změny
nastavení se nejprve zastaví scéna. Chyba sítě nebo uložení nesmí být vydávána
za úspěšné uložení.

### Editor motoru

Každý motor má vlastní kartu:

1. Index m0–m7 a upravitelný název podle skutečné figurky; názvy nevymýšlíme.
2. Přepínač Povolen. Neúplně importovaný motor se dá povolit až po potvrzení konfigurace.
3. Dvě stejně uspořádané fáze: `pauza [s]`, `rychlost [0–99]`,
   `Stop / vpřed / vzad`, `pohyb [s]`.
4. Časová lišta `pauza1 → pohyb1 → pauza2 → pohyb2` a délka cyklu.
5. Samostatný časově omezený test motoru a živý stav.

Číselné vstupy jsou přesnější než samotné posuvníky a fungují na mobilu.
Ukládá se explicitně jedním tlačítkem, změny se neposílají při každém dotyku.
Test používá uloženou konfiguraci. Přidávání libovolného počtu fází má smysl
jako další verze modelu až po ověření skutečné potřeby; dvě fáze nyní přesně
pokrývají strukturu původního ovladače.

### Nastavení systému

Web obsahuje Wi-Fi SSID/heslo, servisní AP, změnu hesla správce,
bankovní režim a write-only token. Hesla a token se uloží do AES-GCM záznamu
v NVS a běžné API je nevrací; klíč ve stejné flash ovšem nechrání proti
úplnému fyzickému dumpu. Fallback AP se zapne při nedostupné Wi-Fi.
Při první inicializaci dostane fyzická deska jedinečné heslo na UART;
Wokwi má oddělený veřejný testovací profil. Časový rozvrh/noční klid zůstává
následující etapou.

## Banka a terminálové testy

Výchozí interval je **35 sekund po dokončení předchozího dotazu**. Včetně
sítě tedy může být perioda delší; nikdy nevznikne série rychlých dotazů po chybě.
Fio aktuálně uvádí minimum 30 s na jeden token, bez ohledu na endpoint/formát.
Používáme jediné místo pro plánování všech budoucích bankovních dotazů.

Python mock běží na počítači. ESP se ptá na
`http://IP_POCITACE:8081/v1/rest/last/mock-token/transactions.json`.
Z terminálu přidáváš testovací transakce; server vrací Fio JSON.
Přijímáme jen kladné částky v CZK; ID pohybu brání opakovanému spuštění.
První odměna je pevně 120 s, další dary prodlužují běh do omezeného maxima.
Budoucí produkční varianta přidá nastavitelný přepočet částky na čas.

```sh
# Terminál 1: server pro desku ve stejné LAN
python3 tools/fio_mock/server.py --host 0.0.0.0 --port 8081

# Terminál 2: vytvoření daru
python3 tools/fio_mock/cli.py donate --amount 50 --name 'Jan' --message 'Roztočit betlém'

# Kontrola bez spotřebování bankovního kurzoru
python3 tools/fio_mock/cli.py state

# Ověření, že stejné ID neodměníme znovu
python3 tools/fio_mock/cli.py replay

# Příští dotaz vrátí chybu serveru
python3 tools/fio_mock/cli.py fail --status 500
```

Podrobný [návod mocku](../tools/fio_mock/README.md) popisuje i záporné částky,
cizí měnu, limit dotazování a reset. Na ESP nepiš `localhost` jako adresu PC.

## Skutečná banka a úroveň ochrany

Produkční režim už má pevný endpoint HTTPS Fio, ověření CA certifikátu,
SNTP a opakovatelný výpis za posledních sedm dní. Token se zadává na webu;
první úspěšná odpověď nové identity vytvoří výchozí stav bez odměňování
historických plateb. Testovací a produkční identity mají oddělené checkpointy.
Síťové odpovědi ze staré konfigurace se po změně režimu/tokenu nepoužijí.

Reálný účet zatím nebyl otestován. Nejvyšší zpracované ID předpokládá jeho
vzrůstání a nedokončená odměna při výpadku napájení zatím není trvalá fronta.
Výpis nad 32 KiB /128 transakcí selže bez odměn; výpadek delší než sedm dní
vyžaduje další obnovovací postup. Hardware NVS/flash encryption a Secure Boot
nejsou zapnuté. Podrobnosti a postup první instalace jsou v README firmware.

Podklad: [oficiální manuál Fio, verze 16. 10. 2025](https://www.fio.cz/docs/cz/API_Bankovnictvi.pdf),
části Pohyby od posledního stažení, Pohyby za období a HTTP409.

## Následující ověřitelné kroky

| Krok | Výsledek | Jak ho přijmeme |
| --- | --- | --- |
| Vývojový celek | Sestavitelný ESP-IDF, web, mock, import m0–m2 | Build pro S3; testy sekvenceru, HTTP mocku a validace |
| Oživení desky | Web v LAN, bez pohybu; pak jeden motor | Fyzický test směru, rychlosti, Stop a restartu |
| Doladění konfigurace | Všech osm motorů má známé fáze a názvy | Potvrdit m3 a určit m4–m7, porovnat pohyb s Mega |
| Ukázky a čas | Interval, otevírací doba, noční klid, NTP | Test přechodu přes půlnoc, změny času a výpadku sítě |
| Produkční banka | TLS a webová správa hotové; ověřit skutečný účet a doplnit trvalé odměny | Duplicitní ID, ztracená odpověď, restart mezi přijetím a během |
| Provozní web | Správa sítě/banky a autorizace hotové; doplnit zálohy | Ověřit uložení, obnovu konfigurace a nepřístupnost tajných údajů |

Přesné příkazy sestavení a aktuálně implementované endpointy jsou v
[README firmware](../firmware/README.md). Tato tabulka je plán následujících
etap, nikoli tvrzení, že je vše již odzkoušené na fyzické desce.
