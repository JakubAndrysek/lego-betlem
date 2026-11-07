> **Historická studie přímého řízení motorů.** Aktuální varianta zachovává Mega
> a spíná jeho napájení přes relé. Použij [aktuální zapojení 07](07-esp32-rele-pred-mega.md).
> Původní měnič Mega neseřizuj podle této studie na 5 V.

# ESP32-S3: zapojení podle rozmístění krabičky

Aktualizováno 2026-11-05. Uživatel zvolil základní desku **bez PSRAM**.
Návrh předpokládá **ESP32-S3-DevKitC-1, WROOM-1, Quad SPI flash, bez PSRAM**,
dvě lišty po 22 pinech. U klonu porovnej GPIO popisky s tabulkou; samotné
„ESP32-S3 DevKit“ nezaručuje stejné lišty ani napájecí obvod. Pro modul s Octal
pamětí návrh neplatí, protože používá GPIO35–37.

Původní stav: [legacy program](../legacy/rizeni8xmotor.ino) a
[skica spodního patra](images/20_zadratovani_bedny1.jpg).
Tato mapa nahrazuje předchozí návrh pinů v dokumentaci.

## Rozmístění

Čtyři L298N a silové vodiče zůstanou na místě. Nahoru místo Mega s LCD dej
pasivní propojovací destičku s ESP uprostřed a čtyřmi označenými konektory.
Dva vlevo a dva vpravo odpovídají skutečným rohům krabičky. Anténa nahoru
k nekovovému okraji, USB dolů do přístupného prostoru. Pod anténou nenechávej
měnič, svazek ani měděnou plochu.

```text
           POHLED SHORA JAKO NA PŮVODNÍ SKICE

 L298N č.2 / m4,m5                  L298N č.3 / m6,m7
         │                                 │
  [ K2: 7 pinů ]     ANTÉNA        [ K3: 7 pinů ]
         │          ┌────────┐             │
         └──────────┤        ├─────────────┘
                    │ DevKit │
         ┌──────────┤        ├─────────────┐
         │          └─USB─USB┘             │
  [ K1: 7 pinů ]                  [ K0: 7 pinů ]
         │                                 │
 L298N č.1 / m2,m3                  L298N č.0 / m0,m1

                [ PWR: +5 V | GND ]
```

K0–K3 jsou **nové konektory adaptéru**, nikoli J1/J3 DevKitu. Každý má šest
signálů a zem. Vyber polarizovaný konektor se západkou nebo označenou
svorkovnici; číslování 1–7 vyznač na adaptéru i kabelu. Protikusem se při
pohledu do konektoru pořadí zrcadlí. Výkonové OUT1–OUT4 na adaptéru nejsou.
Pro první zkoušku lze použít jednotlivé Dupont vodiče; finálně adaptér
odstraní křížení svazků nad deskou.

## Čtyři stejné konektory

Pořadí: **1 GND, 2 ENA, 3 IN1, 4 IN2, 5 IN3, 6 IN4, 7 ENB**.
Signály ENA až ENB zachovávají obvyklé pořadí šestipinové lišty L298N.
Konkrétní modul vždy připojuj podle jeho popisků.

| Konektor / místo | Motory A/B | 1 | 2 ENA | 3 IN1 | 4 IN2 | 5 IN3 | 6 IN4 | 7 ENB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| K2 vlevo nahoře | m4 / m5 | GND | GPIO4 | GPIO5 | GPIO6 | GPIO15 | GPIO16 | GPIO7 |
| K1 vlevo dole | m2 / m3 | GND | GPIO17 | GPIO18 | GPIO8 | GPIO10 | GPIO11 | GPIO9 |
| K3 vpravo nahoře | m6 / m7 | GND | GPIO1 | GPIO2 | GPIO42 | GPIO40 | GPIO39 | GPIO41 |
| K0 vpravo dole | m0 / m1 | GND | GPIO37 | GPIO36 | GPIO35 | GPIO21 | GPIO12 | GPIO47 |

**Jediný převod mezi stranami:** K0 pin 6 (IN4 pro m1) jde na GPIO12 na levé
liště. Udělej jej spojem přímo na adaptéru. Ostatních 11 pravých signálů jde
z pravé lišty, 12 signálů levých konektorů z levé. Díky tomu zůstanou oba USB,
UART a vestavěná LED volné.

## Převod motor po motoru

Trojice znamenají **PWM / směr A / směr B**. Pro druhý motor L298N jde o
ENB / IN3 / IN4. Firmware má stejnou mapu v
[board_pins.h](../firmware/main/board_pins.h).

| Motor | L298N / výstup | Mega PWM/A/B | ESP GPIO PWM/A/B | LEDC |
| --- | --- | --- | --- | --- |
| m0 | č.0 / OUT1,2 | 2 / 22 / 24 | 37 / 36 / 35 | 0 |
| m1 | č.0 / OUT3,4 | 3 / 26 / 28 | 47 / 21 / 12 | 1 |
| m2 | č.1 / OUT1,2 | 11 / 23 / 25 | 17 / 18 / 8 | 2 |
| m3 | č.1 / OUT3,4 | 12 / 27 / 29 | 9 / 10 / 11 | 3 |
| m4 | č.2 / OUT1,2 | 13 / 30 / 32 | 4 / 5 / 6 | 4 |
| m5 | č.2 / OUT3,4 | 44 / 34 / 36 | 7 / 15 / 16 | 5 |
| m6 | č.3 / OUT1,2 | 45 / 31 / 33 | 1 / 2 / 42 | 6 |
| m7 | č.3 / OUT3,4 | 46 / 37 / 39 | 41 / 40 / 39 | 7 |

## Lišty DevKitC-1

Pohled na **součástky shora**, anténa nahoře, USB dole. J1 vlevo, J3 vpravo.
Pořadí podle Espressif; u jiného formátu desky rozhoduje GPIO popisek.
DevKitC-1 má USB–UART i nativní USB port.

```text
              ANTÉNA / MODUL ESP32-S3
      J1 (vlevo)                    J3 (vpravo)
   1  3V3                         GND   1
   2  3V3                     TX / 43   2  ponechat
   3  EN                      RX / 44   3  ponechat
   4   4                            1   4
   5   5                            2   5
   6   6                           42   6
   7   7                           41   7
   8  15                           40   8
   9  16                           39   9
  10  17                           38  10  LED dle revize
  11  18                           37  11
  12   8                           36  12
  13   3  rezervovat                35  13
  14  46  rezervovat                 0  14  BOOT
  15   9                           45  15  rezervovat
  16  10                           48  16  LED dle revize
  17  11                           47  17
  18  12                           21  18
  19  13  rezerva              USB+ 20  19  ponechat
  20  14  rezerva              USB- 19  20  ponechat
  21  5V                          GND  21
  22  GND                         GND  22
                      USB   USB
```

Strapping GPIO0,3,45,46 nejsou připojené k motorům. GPIO19/20 zůstávají pro
USB, GPIO43/44 pro UART. GPIO38 i GPIO48 zůstávají volné, protože RGB LED
používá jiný pin podle revize. GPIO35–37 jsou použitelné jen u zvolené
varianty bez PSRAM/Octal paměti.

## Napájení a ostatní součásti

- **12 V motorů** a výkonové vodiče k L298N ponech na svorkovnici. Motorový
  proud nesmí téct přes ESP nebo signálovou zem sedmipinového kabelu.
- **Dolní LM2596:** před připojením ESP seřiď multimetrem z 7,3 V na 5,0 V.
  Připoj přes samostatný PWR na J1.21 (5V) a J1.22 (GND). Směr otáčení trimru
  nelze určit bez ověření konkrétního modulu.
- **Horní LM2596 / LED:** ponech stávající osvětlení 5 V. Řízení světel zatím
  nepřidáváme; GPIO13/14 lze později použít přes výkonový obvod.
- **GND společná:** ESP, oba měniče a L298N propojit. Silová zem každého
  L298N zůstává samostatným vodičem na centrální liště; zem u signálů je reference.
- **Logika L298N zůstává 5 V.** Jeho IN/EN lze řídit 3,3 V z ESP: ST uvádí
  minimální logickou 1 jako 2,3 V. Na GPIO ESP nikdy neveď 5 V.
- **Odstraň propojky ENA/ENB na 5 V**, pokud jsou osazené; pak enable řídí
  PWM. Propojka vestavěného 5V regulátoru L298N je jiná věc a záleží na modulu.
- Ke každému ENA/ENB dej u L298N **10 kΩ na GND**, dohromady osm rezistorů.
  Motor zůstane zakázaný i při odpojeném či resetovaném ESP.
- **Napájení přes USB a externí 5V lištu** používá Espressif jako vzájemně
  výlučné možnosti. Před připojením USB odpoj externí 5V větev DevKitu,
  pokud nemáš ověřené oddělení zdrojů konkrétní desky. Zem může zůstat společná.
- **LCD shield a jeho tlačítka** se k ESP nepřipojují, nahrazuje je web.
  BOOT/RESET na DevKitu ponech přístupné.

## PWM, nastavení a první oživení

Osm motorů využije osm LEDC kanálů. Legacy mapuje rychlost 0–99 na
`80 + rychlost * 175 / 99` s celočíselným dělením. Nulová rychlost tedy
není sama o sobě zastavení; rozhoduje směr a stav motoru.

Předchozí dokumentace mylně uváděla 50 Hz jako přesnou shodu. Funkce
`nastavRychlostPWM()` se totiž v původním programu nevolá. Standardní AVR
core Mega používá přibližně 490 Hz, na původním pinu 13 (m4) přibližně
977 Hz. První ESP sestavení má nastavitelných výchozích 490 Hz; pohyb
porovnáme na skutečném motoru. Původní odpočty mají navíc přechod o tick
později a při nulové pauze motor nebrzdí. Přenos čísel není záruka časové shody.

Platné konfigurace m0–m2 jsou v [exportu EEPROM](../legacy/backups/2026-11-05-mega2560/nastaveni-motoru.md).
m3 má neplatnou druhou fázi; m4–m7 jsou neinicializované. V novém systému
zůstanou vypnuté, dokud je nedoplníme.

1. Nejdřív ověř popisky desky, 5 V, společnou zem a kontinuitu všech signálů.
2. Spusť první firmware bez řízení GPIO; otestuj web a mock banky.
3. Po kontrole adaptéru povol výstupy a připoj jediný známý motor m0.
4. Krátce ověř směr, rychlost a Stop; potom postupně přidej ostatní motory.

## Zdroje

- [Espressif: DevKitC-1 v1.1, lišty, napájení a paměť](https://documentation.espressif.com/api/resource/path/docs/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide.html).
- [Espressif: schéma DevKitC-1 v1.1](https://dl.espressif.com/dl/schematics/SCH_ESP32-S3-DevKitC-1_V1.1_20221130.pdf).
- [ST: datasheet L298, úrovně IN/EN](https://www.st.com/resource/en/datasheet/l298.pdf).
- [Arduino AVR core: timery](https://github.com/arduino/ArduinoCore-avr/blob/1.8.8/cores/arduino/wiring.c) a [Mega piny](https://github.com/arduino/ArduinoCore-avr/blob/1.8.8/variants/mega/pins_arduino.h).
