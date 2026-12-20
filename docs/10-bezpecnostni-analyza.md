# Bezpečnostní analýza a zveřejnění projektu

Posuzovaný commit: `810325b89cc49ef14642b8b536a7e6c60894d9f0`.
Analýza zdrojového kódu, sestavovacího postupu, dosažitelné Git historie a
lokálních testů. Nejde o certifikaci ani kompletní penetrační test.
Aplikace, konfigurace desky a eFuse se při analýze neměnily. Nebyla volána
skutečná banka a na fyzickém zařízení se nevyvolával pád.

## Stav oprav po auditu

Následující analýza popisuje původní commit uvedený výše. Aktuální změny:

| Nález | Stav nápravy |
| --- | --- |
| S1 JSON zásobník | Všechny vstupní JSON dokumenty procházejí kontrolou délky, úplnosti, duplicit a maximálně 8 úrovní před rekurzivním parsováním. Stejný limit má i cJSON. |
| S2 HTTP správa | Přidán HTTPS profil s lokální CA; fyzické defaults jej zapínají, veřejný Wokwi používá HTTP. Ochrana vyžaduje důvěru správné CA a správné SAN adresy. Dosud nahraný firmware se tím neaktualizuje. |
| S3 fyzický dump | Zůstává omezením. Žádné eFuse ani flash encryption se nemění. |
| S4 setup otisk | Odstraněna tvorba otisku a přepis hesel po změně buildového `.env`; starý klíč se logicky odstraní. PBKDF2 6 000 zůstává popsaným kompromisem. |
| S5 relace | Absolutní serverový limit 30 minut, polling jej neprodlužuje. |
| S6 globální limiter | Limit před parsováním, podle skutečné IP protistrany, bounded tabulka 16 IP; distribuované zahlcení zůstává omezením. |
| S7 publikování | Rozšířený ignore, kontrola celého Git indexu, testy kontroly a CI. Nejde o úplný secret scanner historie. |

Podrobnosti a postup předání certifikátu uvádí [SECURITY.md](../SECURITY.md)
a [provozní návod](08-prvni-spusteni-wifi-a-test-plateb.md#https-a-certifikát).

Lokálně ověřeno při opravě: host C++ testy s ASan/UBSan (včetně hlubokého
JSON, absolutní expirace a izolace limitu IP), 13 Python testů provisioningu,
certifikátů a publikovací kontroly, 7 integračních testů mock banky, oba
browser regresní scénáře (nastavení také s reálnou CSP hlavičkou), oba
ESP-IDF buildy a Wokwi CLI boot scénář s oběma relé a 18 světly vypnutými.
Nezávislá kontrola upozornila na obnovu certifikátu při inkrementálním buildu;
kontrola platnosti je nyní součástí každého fyzického buildu. Kontrola
publikovaných zdrojů nenašla aktuální lokální výchozí heslo ani privátní PEM.
Fyzický HTTPS handshake ani přenosy s reálnou bankou se při této opravě
netestovaly. Firmware se do desky nenahrával. Nový CI workflow zatím nebyl
spuštěn na GitHubu. Starší měření historie níže zůstává samostatným zjištěním.

### Dodatečné ověření na fyzické desce

Firmware s HTTP přesměrováním byl následně nahrán přes USB s ověřením flash.
Test na desce odhalil IPv4 adresy vracené dual-stack socketem jako IPv6-mapped;
přesměrování nyní používá původní IPv4 zápis a převod má host regresní test.
Striktní TLS kontrola také odhalila chybějící Authority Key Identifier v leaf
certifikátu. Generátor jej nyní doplňuje a existující certifikáty kontroluje
přes `openssl verify -x509_strict`; nevyhovující leaf obnoví se stejnou CA.

Na desce prošlo HTTP GET/HEAD přesměrování včetně ignorování cizí hlavičky Host,
ověření CA a IP SAN, přihlášení, Secure/HttpOnly cookie, redakce tajných údajů,
odmítnutí hlubokého/duplicitního JSON bez pádu a zneplatnění relace odhlášením.
Headless Chrome na skutečném webu ověřil zachování `#power-settings`, přihlášení
a zobrazení 18 světelných kanálů. Izolovaný browser důvěřoval jen SPKI konkrétního
leaf certifikátu; systémová důvěra se neměnila. Nezávislý Python klient provedl
striktní ověření řetězce a IP bez výjimky z kontroly TLS. Relé nebylo při testu
ručně aktivováno a eFuse ani uložená síťová/bankovní nastavení se neměnila.

## Závěr původního auditu

Projekt lze zveřejnit jako ESP32 IoT projekt vytvořený s pomocí agentů,
s testy a popsaným bezpečnostním modelem. Současný stav neopravňuje tvrzení
„bez chyb“, „bezpečnostně auditovaný produkt“ nebo „odolný proti fyzickému
vyčtení“. Obsahuje konkrétní problém parsování JSON a několik záměrných
kompromisů pro kontrolovanou místní síť.

Označení agentic popisuje způsob vývoje, nikoli záruku kvality či bezpečnosti.

## Jak se ukládají tajné údaje

### Bankovní token

`firmware/main/device_settings.cpp:30–40,84–102,147–160`:

- Token je součástí struktury `Stored` společně se síťovým nastavením a
  bankovními checkpointy.
- Struktura se při zápisu šifruje standardním **AES-256-GCM** přes PSA Crypto.
- Každý zápis dostane nový náhodný 12bajtový nonce; součástí uloženého
  záznamu je 16bajtový autentizační tag.
- Šifrovaný blob je NVS položka **`settings/protected`**.
- Náhodný 32bajtový klíč je samostatná položka **`settings/master_key`**,
  ovšem ve stejné fyzické flash. Není odvozený z hesla správce.
- GET nastavení token nevrací, jen `bank_token_set`. Heslo správce tedy
  chrání webovou správu, neznamená však kryptografické odemknutí tokenu.
- Za běhu musí být token dostupný aplikaci v RAM pro dotazy do banky.

To chrání před prostým hledáním tokenu jako textu a před neznalou změnou
šifrovaného záznamu. **Úplný dump flash obsahuje ciphertext i klíč a umožní
obnovit token, heslo Wi-Fi i heslo AP.** Toto není hardwarově chráněné NVS.

V aktuálně dostupném místním `sdkconfig.hardware` nejsou zapnuté
`CONFIG_SECURE_FLASH_ENC_ENABLED`, `CONFIG_NVS_ENCRYPTION` ani
`CONFIG_SECURE_BOOT`. Je to ověření konfigurace buildu, nikoli měření
skutečného stavu eFuse fyzické desky.

### Heslo správce a výchozí heslo

`firmware/main/device_settings.cpp:28–40,69–81,105–176`:

- Záznam správce obsahuje náhodnou **16bajtovou sůl** a **32bajtový
  PBKDF2-HMAC-SHA256 hash**. Na hardwaru je nyní **6 000 iterací**, ve
  veřejné simulaci 1 000. Snížení bylo vědomou volbou pro místní provoz.
- Hash je uvnitř stejného AES-GCM blobu. Vlastní nově nastavené heslo
  správce se jako samostatný otevřený řetězec do tohoto záznamu neukládá.
- Výchozí heslo se ovšem čte z lokálního **`.env`** a generovanou hlavičkou
  se zabuduje do aplikace. Je přítomné v soukromých firmware BIN/ELF.
  Ignorování `.env` v Gitu ho z hotové aplikace neodstraní.
- Při prvotním nastavení je stejné heslo zároveň heslem servisního AP.
  Heslo AP je uvnitř šifrovaného záznamu uložené vratně, protože ho Wi-Fi
  služba potřebuje použít. Při vyčtení flash lze původní společné heslo
  získat bez prolamování PBKDF2.
- Položka **`settings/setup_stamp`** navíc obsahuje prostý nesolený SHA-256
  výchozího hesla pro detekci změny buildového hesla. Je to další rychlý
  offline ověřovač výchozího hesla; není to hash aktuálního hesla změněného
  uživatelem přes web.
- Změna výchozího hesla a nový build úmyslně přenastaví AP i správce.
  Stejný build respektuje pozdější změnu hesla na webu.

Zvýšení PBKDF2 iterací samo o sobě nevyřeší obnovitelné AP heslo, pevné
heslo v aplikaci ani šifrovací klíč vedle dat. Nejdřív je potřeba stanovit,
proti komu zařízení chráníme: návštěvník webu, jiný klient LAN, síťový
prostředník, držitel firmware nebo člověk s fyzickým přístupem.

## Nálezy podle priority

### S1 — Vysoká: zásobník webového serveru versus hloubka JSON

Předpoklad: útočník dosáhne na port 80 zařízení (LAN nebo připojení k AP).
Nemusí znát administrátorské heslo.

`device_settings.cpp:197,203` parsuje přihlašovací tělo do 4096 bajtů ještě
před kontrolou hesla a před limitem pokusů na `:208`. Vendored cJSON má
`CJSON_NESTING_LIMIT=1000` (`components/json/cJSON.h:136–137`) a rekurzivní
parser. HTTP úloha má zásobník 8192 bajtů (`app_main.cpp:205`).

Lokální test s přesnou kopií parseru přijal 800 úrovní vnoření v těle
1601 bajtů. Překlad parseru pro Xtensa s `-Og -fstack-usage` uvádí 32 bajtů
pro `parse_array` a 32 pro `parse_value`: přibližně 51 kB rekurzivních rámců,
bez dalších nákladů obsluhy. To významně překračuje zásobník úlohy.

Zjištění podporuje závěr o dosažitelném vyčerpání zásobníku a resetu/DoS.
Vzdálené spuštění kódu nebylo prokázáno; na fyzické desce se pád netestoval.
Limit pěti přihlášení za minutu problém neřeší, protože je až za parsováním.

Doporučení: výrazně omezit hloubku parseru podle skutečně používaných schémat,
limity používat ve všech API a přidat negativní regresní test hlubokého JSON.
Pouhé zvětšení zásobníku není vhodné hlavní řešení.

### S2 — Vysoká při odposlechu sítě: správa používá HTTP

`app_main.cpp:208`, `device_settings.cpp:230–231`.

ESP → Fio používá HTTPS, ale **prohlížeč → ESP používá HTTP**. Přihlašovací
heslo, nově vkládaný bankovní token a session cookie nemají na této vrstvě
transportní šifrování. Útočník na síťové cestě je může zachytit či měnit web.
Samotná přítomnost ve stejné Wi-Fi automaticky neznamená možnost pasivního
čtení všech paketů; relevantní je schopnost být prostředníkem nebo ovládat
síťovou infrastrukturu. CSRF ani HttpOnly tomuto útoku nebrání.

Pro místní model je to výslovné omezení. Pro tvrzení o odolnosti vůči
nepřátelské LAN je potřeba TLS správa s důvěryhodným ověřením nebo jiný
chráněný správcovský kanál a odpovídající cookie politika.

### S3 — Vysoká při fyzickém čtení / úniku firmware: obnovitelné secrets

Výše popsaný klíč v NVS a pevné heslo v aplikaci umožní obnovu tajných údajů.
Není to nalezený anonymní síťový endpoint pro čtení tokenu.

Pro vyšší fyzickou ochranu zvážit NVS s klíčem chráněným HMAC eFuse nebo
jinou podporovanou hardwarovou variantou, flash encryption, Secure Boot a
promyšlené výrobní nastavování. Tyto funkce nejsou pouhé `.env` a některé
operace mění eFuse nevratně; při tomto auditu se neaktivovaly.

### S4 — Střední: slabší offline ochrana a rychlý setup fingerprint

6 000 PBKDF2 iterací je záměrný výkonnostní kompromis, ne moderní obecné
serverové doporučení. OWASP pro PBKDF2-HMAC-SHA256 uvádí 600 000 iterací.
Na MCU je nutné hodnotit možnosti procesoru a hrozby, nikoli slepě převzít
serverový parametr. Rychlý `setup_stamp` a obnovitelné výchozí heslo však
umožní PBKDF2 ochranu výchozího hesla obejít při offline analýze flash.

### S5 — Střední: serverová relace nemá pevnou maximální životnost

`device_settings.cpp:189–193` při každém platném požadavku prodlužuje relaci
o dalších 30 minut. Browser cookie má `Max-Age=1800`, ale serverový token
může jiný HTTP klient opakovanými požadavky udržovat platný dlouhodobě.
Zachycená cookie proto nemá serverem vynucený absolutní limit 30 minut.
Doporučení: oddělit absolutní a případný nečinnostní limit.

### S6 — Střední, dostupnost: sdílený limit přihlášení

Pět neúspěšných pokusů za minutu platí pro celé zařízení. Jiný klient, který
na něj dosáhne, může opakovaným vyčerpáním limitu blokovat nové přihlášení
majitele. Je to kompromis jednoduchého limiteru, ne autentizační bypass.

### S7 — Střední při publikování: vlastní build adresář není automaticky ignorovaný

`.gitignore` a `firmware/.gitignore` pokrývají známé build adresáře. Vlastní
`release/private/provisioning_secret.h` nebo `firmware/release/lego_betlem.bin`
ignorované nejsou. Přitom mohou obsahovat výchozí heslo.

Doporučení: kontrola secretů v historii a CI, explicitní povolený obsah
release balíčku a zákaz publikace soukromých hlaviček/produkčních binárek.
Není vhodné slepě zakázat všechny `.bin`: v repozitáři jsou i záměrné AVR
zálohy původního Mega, které je třeba odlišit a obsahově posoudit.

## Ochrany, které jsou implementované

- Produkční Fio URL má pevný HTTPS host a validaci syntaxe tokenu.
- TLS klient používá certifikační bundle a nenásleduje redirecty.
- Nastavení nevrací token, hesla Wi-Fi ani AP; pouze příznaky existence.
- Session token má 256 bitů náhodnosti, CSRF 128 bitů.
- Zápisy vyžadují přihlášení, CSRF a kontrolu původu; cookie má HttpOnly
  a SameSite=Strict.
- Změna hesla správce a logout relaci zneplatní.
- BOOT zapíná servisní AP, neobchází webové přihlášení.
- Data dárce se zobrazují přes `textContent`, ne jako dodané HTML.
- Bankovní odpovědi i vstupy mají velikostní limity, transakce se deduplikují.
- Vlastní kód potlačuje výpis URL s bankovním tokenem. To není důkaz, že
  žádná závislost nikdy nemůže tajný údaj zalogovat v neprozkoumané chybové cestě.

## Kontrola Git historie a testů

Ve všech dosažitelných lokálních větvích bylo prohledáno **237 unikátních
Git blobů** na přesnou hodnotu současného výchozího hesla z lokálního `.env`:
**0 výskytů**. Hodnota se nevypisovala. Historický seznam cest neukázal
commitovaný `.env` nebo privátní provisioning hlavičku pod kontrolovanými názvy.

To není všeobecná certifikace, že historie nemůže obsahovat jiné starší heslo,
bankovní token nebo citlivá data. Kompletní generický secret scan a obsahová
kontrola publikovaných dumpů zůstávají vhodnými kroky před zveřejněním.

Host ASan/UBSan testy na macOS prošly včetně PBKDF2 a připraveného HMAC.
Testy generování tajné hlavičky prošly (2 testy) a testy mock banky na
dočasném localhost portu také (7 testů). Výsledky tohoto auditu
se nemají zaměňovat s fuzzingem, dlouhodobou zátěží, elektrickým ověřením
nebo autentizovaným testem skutečného Fio účtu.

Důležitá mezera: PBKDF2/HMAC testy jsou v `tests/run.sh` podmíněné Darwinem,
protože používají CommonCrypto. Ubuntu CI je aktuálně přeskočí. Repozitář
nemá GitHub Actions workflow ani `SECURITY.md`. cJSON 1.7.17 je vendored;
chybí automatické sledování závislostí a v tomto auditu neproběhl kompletní
rozbor všech jejich bezpečnostních advisories.

Mock Fio má záměrně neautentizované administrační operace a patří jen do
vývojové sítě. Nesmí se zaměňovat s produkční bankovní službou.

## Doporučená prezentace na GitHubu

Vhodná formulace:

> ESP32-S3 ovladač Betlému vyvíjený s pomocí AI agentů. Obsahuje testovanou
> aplikační logiku, autentizovanou webovou správu, HTTPS integraci Fio,
> simulaci Wokwi a zdokumentované bezpečnostní kompromisy pro lokální provoz.

Před silnějším bezpečnostním tvrzením:

1. Opravit hluboký JSON a přidat regresi, potom doplnit fuzzing vstupů.
2. Stanovit threat model a vyřešit transport správy podle něj.
3. Oddělit výchozí AP/admin tajemství a odstranit slabé vedlejší ověřovače.
4. Stanovit, zda je cílem i odolnost vůči vyčtení flash; pak navrhnout
   hardwarově chráněné klíče a provisioning.
5. Doplnit absolutní expiraci relací, kontrolu publikovaných artefaktů,
   portable crypto testy nebo povinný macOS job, CI a postup hlášení chyb.
6. Uvést rozsah testů a známá omezení. Žádný počet agentů ani úspěšných
   testů sám o sobě nedokazuje nepřítomnost chyb.

## Primární zdroje

- [OWASP Password Storage Cheat Sheet](https://cheatsheetseries.owasp.org/cheatsheets/Password_Storage_Cheat_Sheet.html)
- [Espressif NVS Encryption](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/nvs_encryption.html)
- [Espressif Flash Encryption](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/security/flash-encryption.html)

Odkazy na soubory a čísla řádků výše odpovídají uvedenému auditu commitu;
po dalších změnách se mohou posunout. Tento dokument zaznamenává nálezy,
neprohlašuje je za opravené.
