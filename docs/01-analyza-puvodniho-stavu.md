> **Historická studie přímého řízení motorů.** Aktuální varianta zachovává Mega
> a spíná jeho napájení přes relé. Použij [aktuální zapojení 07](07-esp32-rele-pred-mega.md).
> Původní měnič Mega neseřizuj podle této studie na 5 V.

# Analýza původního stavu řízení LEGO Betlému

Tento dokument detailně analyzuje původní technické řešení ovládání 8 stejnosměrných motorů pro LEGO betlém na základě [článku na blogu Tyfoza](https://tyfoza.github.io/posts/2022/12/ovladani-osmi-dc-motoru-zaroven/) a původního zdrojového kódu [`rizeni8xmotor.ino`](file:///Users/kuba/Documents/git/kuba/lego-betlem/legacy/rizeni8xmotor.ino).

---

## 1. Účel a funkční zadání původního projektu

Cílem původní instalace bylo oživit mechanický LEGO betlém pomocí **8 nezávislých stejnosměrných motorů** pohánějících různé pohyblivé scény (postavy, mlýn, kováře, pastýře, zvířata apod.).

Každý motor musel mít možnost individuálního nastavení nezávislé dvoufázové sekvence:
1. **Pauza 1:** čekání po nastavenou dobu ($0–99\text{ s}$).
2. **Pohyb 1:** běh nastaveným směrem ($<$, $>$, $-$) s nastavenou rychlostí ($0–99\text{ \%}$) po definovaný čas ($0–99\text{ s}$).
3. **Pauza 2:** čekání po nastavenou dobu ($0–99\text{ s}$).
4. **Pohyb 2:** běh nastaveným směrem s nastavenou rychlostí po definovaný čas ($0–99\text{ s}$).
5. **Cyklické opakování sekvence.**

Pokud byly u daného motoru obě doby běhu nastaveny na $0\text{ s}$, motor byl vyhodnocen jako odpojený a nebyl aktivován.

![Přehled nastavení parametrů na LCD](images/03_nastaveni_lcd.jpg)

---

## 2. Rozbor původního zdrojového kódu (`rizeni8xmotor.ino`)

Původní firmware byl napsán jako monolitický kód pro Arduino IDE běžící na mikrokontroléru **ATmega2560 (Arduino Mega)**.

### 2.1 Datové struktury a paměť EEPROM
* **Konfigurace v paměti RAM:**
  ```cpp
  byte motor[8][8];   // Konfigurace: [motor 0..7][parametr 0..7]
  byte beh[8][8];     // Aktuální stav odpočtů za běhu
  byte stavreg[8];    // Stavový registr (fáze 0..3) pro každý motor
  ```
  Každý motor má 8 parametrů:
  * `[0]` = Pauza 1 (s)
  * `[1]` = Rychlost 1 (%)
  * `[2]` = Směr 1 (0 = stop, 1 = vpravo `>`, 2 = vlevo `<`)
  * `[3]` = Doba běhu 1 (s)
  * `[4]` = Pauza 2 (s)
  * `[5]` = Rychlost 2 (%)
  * `[6]` = Směr 2 (0 = stop, 1 = vpravo `>`, 2 = vlevo `<`)
  * `[7]` = Doba běhu 2 (s)

* **Trvalé uložení v EEPROM:**
  Hodnoty jsou uloženy v interní paměti EEPROM od adresy `10` výše. Celkem zabírají $8 \times 8 = 64\text{ B}$.
  Při zapnutí se načtou do pole `motor` a zkopírují do odpočtového pole `beh`.

### 2.2 Časovače a nízkofrekvenční PWM
Standardní PWM na Arduinu běží na frekvencích kolem $490\text{ Hz}$ nebo $980\text{ Hz}$. Při těchto frekvencích mají malé DC motorky při nízkých otáčkách slabý točivý moment a nepříjemně pískají.

Autor proto ve funkci `nastavRychlostPWM()` přímo přenastavil děličky hardwarových čítačů ATmega2560 (Timer 0, 1, 2, 3, 4, 5) na děličku `1024`:
* Timer 0 (piny 4, 13) $\rightarrow 61{,}04\text{ Hz}$
* Timer 1 (piny 11, 12) $\rightarrow 30{,}64\text{ Hz}$
* Timer 2 (piny 9, 10) $\rightarrow 30{,}64\text{ Hz}$
* Timer 3 (piny 2, 3, 5) $\rightarrow 30{,}64\text{ Hz}$
* Timer 4 (piny 6, 7, 8) $\rightarrow 30{,}64\text{ Hz}$
* Timer 5 (piny 44, 45, 46) $\rightarrow 30{,}64\text{ Hz}$

PWM střída se mapuje v rozsahu:
```cpp
analogWrite(pwmPin[mot], map(motor[mot][rychlost], 0, 99, MIN_PWM, 255));
```
kde `MIN_PWM = 80` (cca 31 % střída), aby se motor při minimální nastavené rychlosti 1 % vůbec roztočil.

### 2.3 Uživatelské rozhraní (1602 LCD Shield)
Pro zobrazení a ovládání byl použit standardní **1602 LCD Keypad Shield**:
* **Displej:** 16 sloupců $\times$ 2 řádky, paralelní 4-bitové rozhraní (piny 8, 9, 4, 5, 6, 7).
* **Podsvícení:** pin 10 (spíná tranzistorem, vypíná se po 60 sekundách nečinnosti).
* **Tlačítka:** 5 tlačítek zapojených přes rezistorový dělič na analogový vstup `A0` (`RIGHT`, `UP`, `DOWN`, `LEFT`, `SELECT`).
* **Režim zobrazení:**
  Na displeji se v reálném čase zobrazuje 8 sloupců (pro každý motor 2 znaky pod sebou): stavová tečka (fáze 1 / fáze 2), směr pohybu a zbývající čas v sekundách.
  
![Reálný stav displeje se všemi motory](images/09_prubeh_vsechny_motory.jpg)

---

## 3. Původní hardwarové komponenty a elektroinstalace

### 3.1 Přehled komponent
1. **Řídicí deska:** Klon **Arduino MEGA 2560** (napájený sníženým napětím $7{,}3–7{,}5\text{ V}$ do konektoru Vin).
2. **Displejový modul:** **1602 LCD Keypad Shield** nasazený přímo na desce Mega.
3. **Výkonové budiče:** **4× modul L298N Dual H-Bridge** (červené desky). Každá deska řídí 2 DC motory.
4. **Pohonné jednotky:** Převodové DC motory **JGB37** (jmenovité napětí $12\text{ V}$, $320\text{ ot./min}$), uchycené ve speciálních 3D tištěných redukcích kompatibilních s LEGO Technic.
5. **Napájecí zdroj a regulátory:**
   * Hlavní napájecí adaptér: **$12\text{ V DC}$**.
   * Spínaný step-down měnič **LM2596 (1)**: snížení z $12\text{ V}$ na **$7{,}3\text{ V}$** pro Arduino Mega (aby interní lineární stabilizátor Arduina netopil).
   * Spínaný step-down měnič **LM2596 (2)**: snížení z $12\text{ V}$ na **$5{,}0\text{ V}$** pro přídavné LED osvětlení scény.

![3D držák motoru JGB37 pro LEGO](images/12_lego_drzak_motoru.jpg)
![Step-down měnič LM2596 v bedně](images/16_step_down_menic.jpg)

---

## 4. Analýza zapojení pinů a zadrátování bedny

### 4.1 Původní rozpis pinů Arduino Mega

Původní zapojení vyžadovalo celkem **31 pinů** Arduina Mega:
* **8× PWM výstup (rychlost ENA / ENB):**
  Piny `2, 3, 11, 12, 13, 44, 45, 46`
* **16× digitální výstup (směr IN1 až IN4):**
  Piny `22, 24, 26, 28, 23, 25, 27, 29, 30, 32, 34, 36, 31, 33, 37, 39`
* **7× pin pro LCD shield s klávesnicí:**
  Piny `4, 5, 6, 7, 8, 9` (LCD sběrnice), `10` (podsvícení), `A0` (analogová klávesnice).

Kvůli tomu, že LCD shield zakryl horní lištu Arduina Mega, musela být na piny `2, 3, 11, 12, 13` shieldu dodatečně napájena pomocná dutinková lišta.

![Rozpis pinů na Arduino Mega a shieldu](images/18_zapojeni_pinu_rozpis.jpg)

### 4.2 Tabulka zapojení motorů a modulů L298N

| Motor | Deska L298N | Výstup můstku | PWM pin (rychlost) | IN1 pin (směr A) | IN2 pin (směr B) |
| :---: | :---: | :---: | :---: | :---: | :---: |
| **m#0** | Řízení 0 | OUT1, OUT2 | **Pin 2** (Timer 3) | **Pin 22** | **Pin 24** |
| **m#1** | Řízení 0 | OUT3, OUT4 | **Pin 3** (Timer 3) | **Pin 26** | **Pin 28** |
| **m#2** | Řízení 1 | OUT1, OUT2 | **Pin 11** (Timer 1) | **Pin 23** | **Pin 25** |
| **m#3** | Řízení 1 | OUT3, OUT4 | **Pin 12** (Timer 1) | **Pin 27** | **Pin 29** |
| **m#4** | Řízení 2 | OUT1, OUT2 | **Pin 13** (Timer 0) | **Pin 30** | **Pin 32** |
| **m#5** | Řízení 2 | OUT3, OUT4 | **Pin 44** (Timer 5) | **Pin 34** | **Pin 36** |
| **m#6** | Řízení 3 | OUT1, OUT2 | **Pin 45** (Timer 5) | **Pin 31** | **Pin 33** |
| **m#7** | Řízení 3 | OUT3, OUT4 | **Pin 46** (Timer 5) | **Pin 37** | **Pin 39** |

### 4.3 Fyzické uspořádání v rozvodné skříni
Rozvodná skříň má modulární a přehledné uspořádání:
1. **Spodní patro:**
   * 4 desky L298N umístěné v rozích.
   * Uprostřed 2 step-down měniče (LM2596 pro MCU a pro LED).
   * Vpravo centrální napájecí svorkovnice ($+12\text{ V}$ a $\text{GND}$).
   * Po obvodu pérové reproduktorové svorky a šroubové svorkovnice pro připojení externích motorů m#0 až m#7 a LED pásku.
2. **Horní patro:**
   * Montážní deska nesoucí Arduino Mega s nasazeným LCD shieldem.
   * Propojení se spodním patrem pomocí svazků barevných plochých vodičů zakončených Dupont konektory.

![Schéma rozmístění komponent v bedně](images/20_zadratovani_bedny1.jpg)
![Reálné zadrátování bedny](images/21_zadratovani_bedny2.jpg)
![Kompletní sestava s Arduinem Mega na horním patře](images/23_zadratovani_bedny4_kabely.jpg)

---

## 5. Shrnutí limitů a nedostatků původního řešení

Původní stav má několik zásadních slabin, které brání modernímu provozu:

1. **Absence jakékoli síťové konektivity:**
   Systém je zcela offline. Nelze jej ovládat na dálku, sledovat stav ani propojit s externími službami (bankovní účet, rezervační systém, web).
2. **Krajně nepohodlné nastavování parametrů:**
   Pro 8 motorů je nutné nakonfigurovat $8 \times 8 = 64$ číselných hodnot. Nastavovat 64 parametrů pomocí 5 mikrospínačů na miniaturním LCD 1602 je zdlouhavé a náchylné k chybám.
3. **Nepřetržitý běh bez vazby na publikum:**
   Betlém běžel buď neustále, nebo byl vypnutý ze zásuvky. Chybí možnost automatického krátkého „předváděcího běhu“ v pravidelných intervalech (např. každých 15 minut) a delšího běhu za odměnu (např. po vhození mince či zaslání příspěvku na transparentní účet).
4. **Zbytečná mechanická složitost víka:**
   LCD displej a tlačítka vyžadovaly výřez ve víku skříně nebo otevírání bedny při každé změně času/rychlosti.
