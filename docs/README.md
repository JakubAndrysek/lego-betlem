> **Historická studie přímého řízení motorů.** Aktuální varianta zachovává Mega
> a spíná jeho napájení přes relé. Použij [aktuální zapojení 07](07-esp32-rele-pred-mega.md).
> Původní měnič Mega neseřizuj podle této studie na 5 V.

# Modernizace řízení LEGO Betlému (ESP32-S3 & Fio API)

> **Aktuální stav 2026-11-05:** vzniká první projekt čistého ESP-IDF pro
> DevKitC-1 bez PSRAM. Začni [plánem a webem](06-plan-esp-idf-a-web.md),
> [novým zapojením](02-hardware-a-zapojeni-esp32s3.md),
> [firmware](../firmware/README.md) a [mock bankou](../tools/fio_mock/README.md).
> Přibyla [Wokwi simulace a testy](../firmware/wokwi/README.md), přihlášení a
> webová správa Wi-Fi/tokenu. Níže je původní studie; její Arduino ukázky a sliby nejsou hotové funkce.

Vítejte v kompletní technické dokumentaci modernizace elektronického řízení mechanického **LEGO Betlému**. Tento projekt převádí původní offline instalaci s mikrokontrolérem Arduino MEGA 2560 na moderní síťové řešení s **ESP32-S3 DevKit**, webovým konfiguračním rozhraním a automatickým spouštěním po zaslání daru na transparentní účet **Fio banky**.

---

## 1. Manažerské a technické shrnutí (Executive Summary)

Na základě hloubkové analýzy původní konstrukce na [blogu Tyfoza](https://tyfoza.github.io/posts/2022/12/ovladani-osmi-dc-motoru-zaroven/), zdrojového kódu [`rizeni8xmotor.ino`](file:///Users/kuba/Documents/git/kuba/lego-betlem/legacy/rizeni8xmotor.ino) a specifikací rozhraní Fio banky byly stanoveny následující klíčové závěry:

1. **Jednoznačně doporučený hardware:**
   * **ESP32-S3 DevKit** nahradí Arduino Mega 2560 i LCD shield s tlačítky jako **jediný samostatný řídicí prvek (Standalone)**.
   * Alternativa s ponecháním Mega a použitím ESP jako Wi-Fi modemu (přes AT příkazy nebo sériovou linku) je zbytečně složitá, vyžaduje 2 procesory a naráží na limit paměti RAM na straně Arduina ($8\text{ KB}$).
2. **Prověření napěťových úrovní (Logika $3{,}3\text{ V}$ vs. $5\text{ V}$):**
   * Vstupní prahové napětí budičů **L298N** pro logickou jedničku je dle datasheetu $V_{iH} \ge 2{,}3\text{ V}$.
   * Výstupní napětí logické 1 na ESP32-S3 je $3{,}3\text{ V}$, logická 0 je $0\text{ V}$ ($V_{iL} \le 1{,}5\text{ V}$).
   * **Výsledek:** ESP32-S3 je **100% přímo kompatibilní se vstupy L298N bez nutnosti převodníků logických úrovní (level shifterů)**.
3. **Úprava napájecí větve v rozvodné skříni:**
   * Původní dolní měnič LM2596 dodával $7{,}3\text{ V}$ do konektoru Vin Arduina Mega.
   * Před připojením ESP32-S3 stačí **otočit trimrem na měniči LM2596 a snížit výstup na přesně $5{,}0\text{ V}$**, kterým se pak napájí pin `5V` (VBUS) desky ESP32-S3.
4. **Zrušení LCD displeje a tlačítek:**
   * Odstraněním 1602 LCD shieldu ušetříme 7 pinů.
   * Pro 8 motorů potřebujeme **přesně 24 GPIO pinů** (8× PWM + 16× směr IN1–IN4).
   * ESP32-S3 má **přesně 8 hardwarových LEDC PWM kanálů**, což perfektně odpovídá 8 motorům. Všechny stávající propojovací kabely v rozvodné skříni lze 1:1 přepojit.
5. **Propojení s Fio bankou (Vyvrácení mýtu o webhoocích):**
   * **Fio banka nativně PUSH webhooky nepodporuje.** Její API funguje výhradně na principu **dotazování (polling / GET)** s minimální pauzou 30 sekund.
   * **NENÍ potřeba žádný externí server ani veřejná IP adresa!**
   * ESP32-S3 se přímo z místní Wi-Fi každých $45–60\text{ sekund}$ zeptá zabezpečeným HTTPS dotazem na oficiální endpoint:
     `GET https://fioapi.fio.cz/v1/rest/last/{TOKEN}/transactions.json`
   * Při zjištění nového daru ($> 0\text{ Kč}$) ESP32 automaticky roztočí betlém na nastavenou dobu a zobrazí jméno dárce na webu.
6. **Nové provozní režimy:**
   * **Pravidelná ukázka (Demo):** Betlém se v otevíracích hodinách (synchronizovaných přes NTP) každých 15 minut na 20 sekund krátce předvede kolemjdoucím.
   * **Běh za dar (Donation Run):** Po připsání platby na účet se betlém roztočí na delší čas (např. 2 až 5 minut podle výše daru).
   * **Webové rozhraní:** Všechny parametry motorů, rychlosti, časy i Fio token se nastavují pohodlně přes webový prohlížeč v mobilu.

---

## 2. Přehled dokumentace v této složce

| Dokument | Popis a obsah |
| :--- | :--- |
| **[01. Analýza původního stavu](01-analyza-puvodniho-stavu.md)** | Podrobný rozbor původního Arduina Mega, kódu `rizeni8xmotor.ino`, L298N budičů, fotodokumentace bedny a limitů starého řešení. |
| **[02. Hardware a zapojení ESP32-S3](02-hardware-a-zapojeni-esp32s3.md)** | Výpočet logických úrovní, seřízení měniče na $5\text{ V}$, bezpečnostní rozbor pinů (strapping piny) a **kompletní převodní tabulka zapojení kabelů**. |
| **[03. Integrace Fio banky a API](03-fio-banka-transparentni-ucet.md)** | Specifikace Fio API Bankovnictví, generování read-only tokenu, architektura bez serveru, rate limity, parsování JSON a frontování darů. |
| **[04. Alternativy: Wi-Fi proxy a RPi Pico](04-alternativy-wifi-proxy-a-pico.md)** | Srovnávací analýza: proč je ESP32-S3 Standalone lepší než tandem Mega+ESP-AT nebo Raspberry Pi Pico W. |
| **[05. Návrh software a Web UI](05-navrh-software-a-webove-rozhrani.md)** | Dvoujádrová architektura FreeRTOS, konfigurace LEDC PWM @ 50 Hz, ukládání do NVS (Preferences), návrh ovládacího webového rozhraní. |

---

## 3. Fotogalerie a schéma původní instalace

Všechny původní fotografie z konstrukce byly uloženy do adresáře [`docs/images/`](images/):

| Původní zadrátování bedny | Schéma rozmístění komponent | Rozpis pinů Mega a LCD |
| :---: | :---: | :---: |
| ![Zadrátování](images/21_zadratovani_bedny2.jpg) | ![Schéma](images/20_zadratovani_bedny1.jpg) | ![Piny](images/18_zapojeni_pinu_rozpis.jpg) |

---

## 4. Rychlý kontrolní seznam pro realizaci (Checklist)

- [ ] **Krok 1: Úprava napětí**
  - [ ] Multimetrem změřit výstup dolního měniče LM2596 (původně $7{,}3\text{ V}$).
  - [ ] Trimrem nastavit výstup na přesně $5{,}00\text{ V}$.
- [ ] **Krok 2: Příprava ESP32-S3 DevKitu**
  - [ ] Odpojit staré Arduino Mega 2560 s LCD shieldem.
  - [ ] Zapojit $5\text{ V}$ a $\text{GND}$ z měniče do ESP32-S3.
  - [ ] Přepojit 24 signálových vodičů dle [převodní tabulky v dokumentu 02](02-hardware-a-zapojeni-esp32s3.md#4-kompletní-převodní-tabulka-zapojení-arduino-mega--esp32-s3).
- [ ] **Krok 3: Vygenerování tokenu Fio banky**
  - [ ] Přihlásit se do Fio Internetbankingu $\rightarrow$ Nastavení $\rightarrow$ API.
  - [ ] Vytvořit token s právy **"Pouze sledovat pohyby"** k transparentnímu účtu.
- [ ] **Krok 4: Nahrání firmware a oživení**
  - [ ] Nahrát firmware do ESP32-S3 přes USB.
  - [ ] Připojit se k počáteční Wi-Fi síti `Betlem-AP` a zadat heslo místní Wi-Fi.
  - [ ] Ve webovém rozhraní vložit Fio API token a otestovat spojení.
  - [ ] Zkontrolovat funkčnost jednotlivých motorů přes testovací tlačítka ve webovém rozhraní.
