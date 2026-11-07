> **Historická studie přímého řízení motorů.** Aktuální varianta zachovává Mega
> a spíná jeho napájení přes relé. Použij [aktuální zapojení 07](07-esp32-rele-pred-mega.md).
> Původní měnič Mega neseřizuj podle této studie na 5 V.

# Integrace s transparentním účtem Fio banky

> Aktualizace 2026-11-05: nový projekt používá ESP-IDF, první integrace je
> [Python mock](../tools/fio_mock/README.md) s intervalem **35 s**. Následující
> části jsou návrh skutečné bankovní integrace, nikoli popis hotového firmware.
> Aktuální [manuál Fio](https://www.fio.cz/docs/cz/API_Bankovnictvi.pdf), verze
> 16. 10. 2025, uvádí cestu `/v1/rest/` a minimum 30 s na token.

Tento dokument vysvětluje princip fungování transparentních účtů u Fio banky, uvádí na pravou míru technické možnosti (vyvrácení mýtu o push webhoocích), specifikuje oficiální REST API Fio banky a detailně porovnává architektury propojení s ESP32-S3.

---

## 1. Jak fungují transparentní účty u Fio banky

Fio banka nabízí bezplatné zřízení **transparentního účtu**. Všechny příchozí i odchozí platby jsou veřejně dostupné na webové adrese ve tvaru:
`https://ib.fio.cz/ib/transparent?a=CISLO_UCET`

### Rozdíl mezi veřejným webem a API
* **Veřejný web transparentního účtu:** Slouží pro zobrazení v běžném internetovém prohlížeči. Fio banka na této adrese **neposkytuje žádné veřejné REST API bez přihlášení**. Parsování HTML stránky (tzv. web scraping) je nestabilní, náchylné ke změnám layoutu a blokování IP adres.
* **Oficiální Fio API Bankovnictví:** Bezplatná strojová služba přímo v bankovním systému. Pro její využití vygeneruje majitel účtu v Internetbankingu tajný autorizační token.

---

## 2. Vyvrácení mýtu: Má Fio banka webhooky?

V technické komunitě často koluje představa, že Fio banka umí zasílat tzv. **push webhooky** (okamžité odeslání HTTP POST požadavku na vámi zadanou URL adresu při připsání platby).

> [!WARNING]
> **Skutečnost:**
> **Fio banka nativně PUSH WEBHOOKY NEPODPORUJE!**
> Její rozhraní funguje striktně na principu **dotazování (polling / pull)**, kdy se váš systém (klient) musí v pravidelných intervalech sám dotazovat bankovního serveru na nové pohyby.
>
> Fio však nabízí bezplatné **e-mailové notifikace (služba Hlásiče)**, které lze případně využít pro simulaci webhooků (viz varianta B níže).

---

## 3. Specifikace oficiálního Fio REST API

Fio API je plně zdokumentované, bezplatné a velmi stabilní rozhraní.

### 3.1 Zabezpečení a vygenerování tokenu
1. Přihlaste se do Fio Internetbankingu.
2. Přejděte do: **Nastavení $\rightarrow$ API**.
3. Zvolte **Přidat nový token**.
4. **Klíčové bezpečnostní nastavení:**
   * Vyberte příslušný transparentní účet.
   * Typ oprávnění nastavte na: **Pouze sledovat pohyby (Read-Only)**.
   * *Díky tomu nemůže případně uniklý token nikdy způsobit odliv financí ani odeslat platbu!*
   * Nastavte platnost tokenu (např. 1 rok s možností prodloužení).
5. Výsledkem je 64místný alfanumerický řetězec (např. `a1b2c3d4e5f6...`).

### 3.2 Omezení frekvence volání (Rate Limit)
* Mezi dvěma po sobě jdoucími požadavky se stejným tokenem musí být **prodleva minimálně 30 sekund**!
* Pokud pošlete dotaz dříve, API okamžitě vrátí chybový kód **`HTTP 409 Conflict`**.
* Optimální perioda dotazování pro ESP32 je **45 až 60 sekund**.

### 3.3 Klíčový endpoint: Pohyby od posledního stažení
Fio banka udržuje na serveru tzv. **zarážku (kurzor)**. Klient přesto musí trvale evidovat ID zpracovaných pohybů: při opakování odpovědi, obnově zarážky nebo pádu zařízení samotná serverová zarážka nestačí. Endpoint `last` navíc může při ztrátě odpovědi platbu minout; pro produkci je nutná obnova přes opakovaně čitelné období.

```http
GET https://fioapi.fio.cz/v1/rest/last/{TOKEN}/transactions.json
```

Tento dotaz vrátí pouze nové pohyby, které přibyly od minulého volání, a automaticky posune zarážku na nejnovější transakci.

#### Posun zarážky (pro inicializaci či testování):
Pokud potřebujete nastavit, od kterého data či ID se má začít:
* Nastavení zarážky na datum: `https://fioapi.fio.cz/v1/rest/set-last-date/{TOKEN}/{YYYY-MM-DD}/`
* Nastavení zarážky na ID pohybu: `https://fioapi.fio.cz/v1/rest/set-last-id/{TOKEN}/{ID}/`

### 3.4 Formát dat (JSON Response)
Ukázka struktury odpovědi endpointu `transactions.json`:

```json
{
  "accountStatement": {
    "info": {
      "accountId": "2000123456",
      "bankId": "2010",
      "currency": "CZK",
      "iban": "CZ1220100000002000123456"
    },
    "transactionList": {
      "transaction": [
        {
          "column22": { "value": 12345678901, "name": "ID pohybu" },
          "column0":  { "value": "2026-11-01+0100", "name": "Datum" },
          "column1":  { "value": 100.0, "name": "Objem" },
          "column14": { "value": "CZK", "name": "Měna" },
          "column10": { "value": "Jan Novák", "name": "Název protiúčtu" },
          "column16": { "value": "Ať se betlém pěkně točí!", "name": "Zpráva pro příjemce" },
          "column25": { "value": "Dar pro betlém", "name": "Komentář" }
        }
      ]
    }
  }
}
```

Klíčové položky pro firmware betlému:
* `column1` (Objem): Ověříme, že hodnota je kladná ($> 0$, tj. příchozí platba, nikoli bankovní poplatek).
* `column10` (Název protiúčtu): Jméno odesílatele pro poděkování na webovém rozhraní.
* `column16` (Zpráva pro příjemce): Vzkaz dárce zobrazený na displeji nebo webu.

---

## 4. Porovnání architektur: Je potřeba externí server?

Při integraci máme na výběr ze dvou hlavních architektur:

```mermaid
flowchart TD
    subgraph Architektura A: Přímé propojení BEZ serveru (DOPORUČENO)
        D1[Dárce odešle platbu] --> FioBank1[Fio banka]
        FioBank1 -.->|Dotaz každých 45-60 s přes HTTPS| ESPDirect[ESP32-S3 Betlém]
        ESPDirect --> Motors1[Roztočení betlému na 2-5 min]
    end

    subgraph Architektura B: Webhook Relay přes E-mail a Cloud
        D2[Dárce odešle platbu] --> FioBank2[Fio banka]
        FioBank2 -->|Okamžitý e-mail hlásič| EmailParser[Mailgun / n8n / Make]
        EmailParser -->|Webhook HTTP POST| CloudServer[Cloud Relay / Broker]
        CloudServer -->|MQTT / WebSocket push| ESPProxy[ESP32-S3 Betlém]
        ESPProxy --> Motors2[Roztočení betlému]
    end
```

### Varianta A: Přímé dotazování z ESP32-S3 (Doporučené řešení bez serveru)
ESP32-S3 obsahuje plnohodnotný Wi-Fi subsystém a kryptografický akcelerátor pro TLS 1.2 / TLS 1.3. 

* **Jak to funguje:**
  ESP32-S3 se připojí na místní Wi-Fi síť a ve vedlejším FreeRTOS vlákně se každých $45–60\text{ sekund}$ zeptá zabezpečeným HTTPS dotazem na endpoint `/last/{TOKEN}/transactions.json`. Odpověď rozparsuje pomocí knihovny `ArduinoJson`.
* **Proč je to nejlepší řešení:**
  1. **Nulové provozní náklady:** Není potřeba žádný placený hosting, virtuální server (VPS) ani cloudová funkce.
  2. **Nezávislost na veřejné IP adrese:** Betlém může být připojen na libovolnou domácí nebo farní Wi-Fi síť za běžným NATem bez nutnosti přesměrování portů (port forwarding) nebo veřejné IP adresy.
  3. **Robustnost a samoopravitelnost:** Neexistuje žádný mezičlánek, který by mohl selhat. Pokud vypadne internet, ESP32 se po obnovení spojení automaticky dotáže a dopracuje všechny zmeškané dary.
* **Doba odezvy:**
  Mezi odesláním platby z bankovnictví dárce (při okamžité platbě připsáno do 5 sekund) a roztočením betlému uplyne **průměrně 20 až 45 sekund**. Pro bankovní dar je toto zpoždění zcela přirozené a lidé u betlému jej vnímají jako velmi rychlou reakci.

### Varianta B: E-mailový webhook relay (Pro reakci do 2 sekund)
Pokud by bylo vyžadováno okamžité spuštění (do 2–3 sekund):
1. V Internetbankingu se v sekci *Hlásiče* nastaví okamžitý e-mail při každém připsání platby na speciální adresu (např. od *Mailgun Inbound*, *Cloudflare Email Worker* nebo *Make.com*).
2. Cloudový worker rozparsuje tělo e-mailu, vytáhne částku a jméno a pošle zprávu do bezplatného MQTT brokera (např. *HiveMQ Cloud*).
3. ESP32-S3 udržuje trvalé spojení s MQTT brokerem a po přijetí zprávy okamžitě aktivuje motory.
* **Nevýhody:** Vyžaduje registraci domény pro e-maily, správu cloudových služeb a trvalé připojení k MQTT brokeru.

---

## 5. Logika odměňování a frontování darů

Firmware na ESP32-S3 implementuje chytrou logiku zpracování plateb:

### 5.1 Převod částky na dobu běhu
Dobu běhu lze konfigurovat ve webovém rozhraní:
* **Fixní délka:** Každý platný dar ($> 0\text{ Kč}$) spustí betlém na pevnou dobu (např. $120\text{ sekund}$).
* **Dynamická délka:** Doba běhu se škáluje podle výše příspěvku:
  $$\text{Doba běhu [s]} = \min\left(300, \max\left(60, \text{Dar [Kč]} \times 2\right)\right)$$
  * Příklad: 
    * $20\text{ Kč} \rightarrow 60\text{ s}$ (1 minuta)
    * $50\text{ Kč} \rightarrow 100\text{ s}$
    * $100\text{ Kč} \rightarrow 200\text{ s}$
    * $\ge 150\text{ Kč} \rightarrow 300\text{ s}$ (maximum 5 minut pro ochranu převodovek a motorů)

### 5.2 Fronta darů (Donation Queue)
Pokud přijde více plateb v krátkém sledu za sebou (např. u betlému stojí skupinka lidí):
* Časy se sčítají do fronty nebo se prodlouží aktuálně běžící časovač.
* Jména dárců se ukládají do rotujícího seznamu:
  *"Děkujeme: Jan N. (50 Kč), Marie K. (100 Kč)..."*
* Na lokálním webovém rozhraní běží živý odpočet s poděkováním.
