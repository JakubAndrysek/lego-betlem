# Bezpečnost a publikování

Projekt je řadič pro kontrolovanou místní síť. Nejde o certifikovaný bezpečnostní
produkt. Agentní vývoj ani úspěšné testy nezaručují nepřítomnost chyb.
Zařízení se nesmí přímo vystavovat na internet. Software nenahrazuje fyzické
odpojení napájení motorů.

## Hesla a token

- `BETLEM_SETUP_PASSWORD` v lokálním `.env` nastavuje **stejné počáteční heslo
  servisního AP i administrace**, pouze při prvním vytvoření nastavení.
  Doporučujeme unikátní náhodné heslo alespoň 20 ASCII znaků pro každou desku.
  Pozdější webové změny hesel jsou samostatné a aktualizace je zachová.
  Úprava `.env` není reset uložených přihlašovacích údajů.
- Správce má solený PBKDF2-HMAC-SHA256 hash (6 000 iterací na MCU, veřejná
  simulace 1 000). Je to vědomý výkonnostní kompromis; používej silné heslo.
  Starý rychlý `setup_stamp` se logicky odstraní při načtení nastavení.
  Odstranění klíče NVS nezaručuje fyzické přepsání starých flash stránek.
- Token Fio, Wi-Fi a AP jsou v NVS obalu AES-256-GCM s náhodným nonce.
  Klíč je ve stejné flash; **úplný dump umožňuje obnovit token a AP heslo**.
  Počáteční heslo a soukromý TLS klíč jsou také součástí fyzického firmwaru.
  Flash encryption, Secure Boot a ochrana eFuse nejsou aktivovány.
- Web token ani hesla nevrací. Použij pouze Fio token s právem čtení.
  Takový token stále zpřístupňuje citlivé bankovní údaje.

## Přístup k webu

Fyzický profil nově zapíná `CONFIG_BETLEM_WEB_HTTPS=y`, správa běží na portu 443.
Port 80 pouze přesměruje GET/HEAD na HTTPS na skutečné IP zařízení se zachováním
cesty a query. Nepoužívá nedůvěryhodnou hlavičku Host a neposkytuje HTTP přihlášení/API.
Používá certifikát podepsaný lokální CA. Je nutné bezpečně předat a na klientovi
ověřit/důvěřovat veřejnému `ca-cert.pem`; návod je v
[prvním spuštění](docs/08-prvni-spusteni-wifi-a-test-plateb.md#https-a-certifikát).
Bez ověření certifikátu není zajištěna ochrana před síťovým prostředníkem.
HTTP profil ve Wokwi používá výhradně veřejná testovací data.

U existujícího `sdkconfig` zkontroluj volbu HTTPS, protože ESP-IDF již uložené
volby nepřepisuje hodnotami z defaults. Pro dva servery nastav
`CONFIG_LWIP_MAX_SOCKETS=16`. HTTP přesměrování neposkytuje ochranu prvního
nešifrovaného požadavku před síťovým prostředníkem; citlivé údaje zadávej až
na ověřeném HTTPS spojení. Certifikáty a klíče se při normálním rebuildu zachovají.
Nový certifikát vznikne po změně seznamu hostů nebo před vypršením platnosti.
Obnova certifikátu vyžaduje nový build a nahrání; není implementována OTA obnova.

Relace má absolutní limit 30 minut i při průběžném pollingu. Nové přihlášení
zneplatní předchozí relaci. Cookie je HttpOnly/SameSite=Strict a v HTTPS Secure.
Zápisy vyžadují CSRF token a kontrolu původu. Pět pokusů/min se omezuje podle
skutečné IP protistrany před parsováním těla; konečná tabulka má 16 míst.
Klienti za stejným NAT sdílejí limit. Střídání mnoha IP může vytlačit starší
záznamy; není to ochrana proti distribuovanému zahlcení. Web/TLS stále sdílí
omezené prostředky MCU. CSP povoluje pouze konkrétní hash zabudovaného skriptu;
vložené styly zůstávají povolené pro stávající UI.

## Před veřejným commitem

Nepublikuj `.env`, `.device-local/`, produkční BIN/ELF/UF2, `sdkconfig`, soukromé
hlavičky ani klíče. Lokální CA signing key se do firmwaru nikdy nevkládá.
Kamarádovi předávej jen desku, heslo a **veřejný** `ca-cert.pem`; nikdy `ca-key.pem`
nebo `server-key.pem`. `.gitignore` i kontrola publikace pokrývají i vlastní
build adresáře. Dvě přesně pojmenované historické AVR BIN zálohy mají výjimku.

Po výběru souborů do commitu spusť z kořene:

```sh
python3 tools/security_check.py --staged --check-local-secret
```

Kontrola prohledává celý index a nepublikuje hodnoty. Ověření lokálního hesla
je dobrovolná volba; CI bez `.env` provádí jen kontroly cest a privátních klíčů.
Nejde o obecný scanner všech druhů tokenů ani o kontrolu celé historie.
Při skutečném úniku token zruš a nahraď; smazání aktuálního souboru historii
neodstraní. Nezveřejňuj soukromá data do veřejného issue ani do CI logů.

## Ověření a hlášení

CI spouští host testy s ASan/UBSan, kryptografické známé vektory na macOS,
testy mock banky, provisioning/certifikáty, browser regrese a veřejný IDF build.
Nejde o náhradu testů na fyzické desce ani penetračního testování.

Bezpečnostní nález oznam soukromě vlastníkovi repozitáře; pokud je zapnuté
GitHub private vulnerability reporting, použij jej. Do veřejného issue patří
pouze popis bez hesel, tokenů a privátních dumpů. Rozbor původního stavu a
stav oprav uvádí [analýza](docs/10-bezpecnostni-analyza.md).
