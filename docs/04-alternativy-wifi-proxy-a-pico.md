> **Historická studie přímého řízení motorů.** Aktuální varianta zachovává Mega
> a spíná jeho napájení přes relé. Použij [aktuální zapojení 07](07-esp32-rele-pred-mega.md).
> Původní měnič Mega neseřizuj podle této studie na 5 V.

# Technické zhodnocení alternativních řešení

Tento dokument analyzuje alternativní přístupy zadané uživatelem:
1. Ponechání **Arduino Mega** a využití **ESP jako Wi-Fi modemu / proxy**.
2. Použití platformy **Raspberry Pi Pico / Pico W**.
3. Porovnání s doporučeným řešením **ESP32-S3 Standalone**.

---

## 1. Alternativa 1: Arduino Mega + ESP jako Wi-Fi modem / proxy

Tento přístup vychází z myšlenky zachovat původní zadrátování na Arduino Mega a přidat ESP pouze jako síťovou bránu.

```mermaid
flowchart LR
    ESP[ESP32 / ESP8266<br/>Wi-Fi Brána / Proxy] <-->|UART Sériová linka<br/>TX/RX 115200 bd| Mega[Arduino MEGA 2560<br/>Původní firmware]
    Mega --> L298N[4x L298N budiče motorů]
    ESP -.->|HTTPS GET| Fio[Fio API Bankovnictví]
    ESP -.->|HTTP / WebSockets| User[Uživatel s telefonem / Web UI]
```

### 1.1 Hotová řešení firmware pro ESP jako proxy

Pokud byste chtěli ESP využít jako hotový Wi-Fi modul, existují tři hlavní přístupy:

#### A. Espressif ESP-AT Firmware (Oficiální cesta)
* **Princip:** Do ESP se nahraje oficiální binární firmware **ESP-AT** od výrobce Espressif. ESP se chová jako modem řízený standardními textovými AT příkazy (`AT+CWJAP`, `AT+CIPSTART`, `AT+HTTPCLIENT`...).
* **Propojení s Mega:**
  * Arduino Mega má 4 hardwarové sériové porty. ESP se připojí např. na `Serial1` (piny `18 TX1` a `19 RX1`).
  * **Pozor na napětí:** Výstup Arduina Mega má $5\text{ V}$, vstup RX na ESP snese maximálně $3{,}3\text{ V}$. Na lince z Mega TX1 do ESP RX je **nutný odporový dělič napětí** ($1\text{ k}\Omega / 2\text{ k}\Omega$).
  * Na straně Arduina se použije knihovna `WiFiEspAT`.
* **Zásadní technické úskalí:**
  Při použití ESP-AT musí veškerou aplikační logiku (TLS handshake, HTTP hlavičky, parsování JSON odpovědi z Fio banky a generování HTML stránek) odbavovat Arduino Mega. 
  **ATmega2560 má však pouhých $8\text{ KB}$ operační paměti RAM.** Parsování rozsáhlé JSON odpovědi z banky v $8\text{ KB}$ RAM spolehlivě vede k vyčerpání paměti a zamrzání řízení!

#### B. ESP-LINK (Transparentní TCP / UART Bridge)
* **Princip:** Otevřený firmware pro ESP8266/ESP32, který vytváří Wi-Fi přístupový bod a překládá veškerý síťový provoz na sériovou linku.
* **Nevýhoda:** Stále neřeší nutnost obsluhy webového rozhraní a JSON parsování na slabém procesoru Mega.

#### C. Dělba rolí: ESP jako Master, Arduino Mega jako Slave (Nejlepší z této varianty)
Pokud by bylo nutné zachovat obě desky, správné rozdělení úloh by bylo:
* **ESP (Master brain):**
  * Připojuje se k Wi-Fi a synchronizuje čas přes NTP.
  * Dotazuje se Fio banky na platby přes HTTPS a parsuje JSON.
  * Hostuje moderní webový server s ovládacím rozhraním.
  * Do Arduina Mega posílá pouze jednoduché jednořádkové textové příkazy po sériové lince:
    * `START 120\n` (spusť betlém na 120 sekund)
    * `STOP\n` (okamžitě vše zastav)
    * `SET 0 10 99 1 15 ...\n` (aktualizuj parametry motoru 0 v EEPROM)
* **Arduino Mega (Actuator slave):**
  * Pouze čte sériový port a spíná piny pro L298N.

### 1.2 Proč tato alternativa nedává smysl:
1. **Dva mikrokontroléry v bedně:** Zbytečné zdvojení hardwaru, napájení a programování.
2. **Nutnost sériového protokolu:** Musíte navrhnout, naprogramovat a otestovat komunikaci mezi dvěma procesory, řešit kontrolní součty (CRC), timeouty a stavy při restartu jednoho z nich.
3. **Pomalost a složitost:** Přidáváte do systému potenciální bod selhání na sériové lince.

---

## 2. Alternativa 2: Raspberry Pi Pico / Pico W

### 2.1 Standardní Raspberry Pi Pico (RP2040)
* **Základní verze Pico nemá žádný bezdrátový modul (ani Wi-Fi, ani Bluetooth).**
* Pro připojení k internetu by vyžadovala externí modul (např. SPI Ethernet W5500 nebo ESP-01), což představuje ještě složitější zapojení než u Arduina Mega.

### 2.2 Raspberry Pi Pico W
Pico W disponuje Wi-Fi čipem Infineon CYW43439 ($2{,}4\text{ GHz}$).
* **Počet pinů:** Na standardní liště má vyvedeno **26 použitelných GPIO pinů**.
  * Pro řízení 8 motorů potřebujeme 24 pinů. Na Pico W by po zapojení motorů zbyly pouze 2 volné piny.
* **Softwarový ekosystém:**
  * Pro mikrokontroléry RP2040 existují webové servery v C++ i MicroPythonu, avšak knihovny pro asynchronní webový server s WebSockets (jako je `ESPAsyncWebServer` na ESP32) jsou na Pico výrazně méně vyspělé a hůře optimalizované.
  * ESP32 má hardwarový kryptografický akcelerátor přímo integrovaný do SDK, což zajišťuje bleskové navazování HTTPS spojení s bankou bez zasekávání ostatních úloh.

---

## 3. Souhrnné srovnání architektur

| Kritérium | Arduino Mega + ESP Proxy | RPi Pico W | ESP32-S3 Standalone (Doporučeno) |
| :--- | :---: | :---: | :---: |
| **Počet procesorů v bedně** | 2 desky (Mega + ESP) | 1 deska | **1 deska (ESP32-S3 DevKit)** |
| **Složitost kabeláže** | Stávající + propojovací UART a dělič napětí | Kompletní přepojení na Pico | **Přímé přepojení stávajících Dupont svazků** |
| **Převod logických úrovní** | Nutný dělič na lince Mega TX $\rightarrow$ ESP RX | $3{,}3\text{ V}$ logika (přímo) | **$3{,}3\text{ V}$ logika (přímo kompatibilní)** |
| **Hardwarové PWM kanály** | 8 kanálů na Mega (nízké frekvence) | Až 16 PWM kanálů | **8 hardwarových LEDC kanálů (přesně pro 8 motorů)** |
| **Výkon a paměť** | Mega: 16 MHz, 8 KB RAM<br/>ESP: 160 MHz, 320 KB RAM | Dual Cortex-M0+ 133 MHz, 264 KB RAM | **Dual Xtensa LX7 240 MHz, 512 KB RAM + 8 MB Flash** |
| **Softwarová architektura** | Složitá komunikace Master-Slave | Jednoprocesorová | **Jednoprocesorová (FreeRTOS, 2 jádra)** |
| **Web UI a HTTPS API** | Obtížné / rozdělené | Průměrné | **Vynikající (bohatý ekosystém hotových knihoven)** |
| **Spolehlivost provozu** | Nízká (více bodů selhání) | Střední | **Maximální (čisté a robustní řešení)** |

> [!TIP]
> **Jednoznačné doporučení:**
> Využití **ESP32-S3 DevKitu jako jediného centrálního řídicího prvku** je po všech stránkách nejvýhodnější. Eliminuje zbytečnou komplexitu, šetří místo i energii v rozvodné skříni a poskytuje maximální výpočetní výkon pro moderní webové rozhraní i zabezpečenou bankovní komunikaci.
