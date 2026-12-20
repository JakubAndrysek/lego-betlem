# ESP32 před původním Arduino Mega: relé

Aktuální návrh od 2026-11-07. Původní Mega s LCD a osmi motory zůstává v původním
zapojení a se stejným firmwarem. ESP s Mega nekomunikuje po sériové lince;
jen na nastavenou dobu sepne napájení celé jednotky.

## Signály

| ESP32-S3 | Zapojení |
| --- | --- |
| GPIO14 | IN1 modulu relé, spíná napájení původní jednotky |
| GPIO13 | IN2, rezervní kanál, firmware drží vypnutý |
| GND | Zem řídicí strany kompatibilního reléového modulu |
| 5V / USB | Samostatné trvalé napájení ESP před spínacím kontaktem |

V `firmware/main/board_pins.h` nastav `#define RELAY_ACTIVE_LEVEL 1` pro HIGH,
nebo `0` pro LOW. Změna vyžaduje nové sestavení ESP firmwaru. Oba kanály nyní
používají stejnou polaritu; při startu i Stop se nastaví opačná, neaktivní úroveň.
Běžný build má fyzické výstupy vypnuté: zapni `Betlem → Enable physical relay
outputs` v menuconfig až pro odpovídající zapojení.

## Napájení

```text
Vstupní napájení původní jednotky
  ├── samostatný zdroj / měnič pro ESP + řídicí stranu relé (stále zapnuto)
  └── COM relé 1 → NO relé 1 → původní vstup celé jednotky s Mega a motory
                              (zbytek původního zapojení beze změny)
GPIO14 → IN1 reléového modulu
GPIO13 → rezervní IN2, případně zatím nezapojovat
```

Pro spínání celé původní jednotky přeruš kladnou větev jejího nízkonapěťového
vstupu před původními měniči. Kontakt NO je za klidu rozpojený. Konkrétní
napětí, odběr, rozběhový proud a DC zatížitelnost kontaktů ověř podle skutečné
jednotky a vybraného relé; samotný údaj o AC proudu na relé nestačí.

**Neměň původní měnič Mega na 5 V podle starého návrhu.** Mega dál potřebuje
původní napájení. Pro ESP přidej oddělenou správnou napájecí větev před relé,
aby po vypnutí Mega zůstaly Wi-Fi a API dostupné. Do ESP neveď původních 7,3 V
na pin 5V. Při testech zohledni i USB Mega, které může jednotku dále napájet.

GPIO neřídí cívku přímo: použij reléový modul s řídicím vstupem kompatibilním
s 3,3 V. Přesný způsob propojení VCC/JD-VCC/GND závisí na jeho schématu.
Vstup modulu musí mít také hardwarově zajištěnou neaktivní úroveň při resetu
ESP, kdy GPIO ještě není výstup; samotný define resetové chování neřeší.

## Chování

- Po zapnutí ESP je relé vypnuté. Hodinová automatika čeká na další nastavený slot v provozní době.
- Ruční spuštění zapne relé na uložený čas, případně delší právě probíhající
  běh ponechá. Zároveň zruší blokaci automatiky.
- Každá nová kladná platba CZK přidá nastavený čas. Zbývající doba nepřekročí
  maximum. Relé se při prodlužování nerozepne.
- Pravidelná ukázka začíná ve zvolené minutě každé provozní hodiny. Pokud v daný okamžik již běží
  ruční nebo placený běh, ukázka se přeskočí. Zmeškané sloty se nedohánějí.
- Stop ihned vypne relé a pozastaví ukázky i bankovní spuštění. Obnovení
  automatiky čeká na další hodinový slot bez okamžitého zapnutí.
- Platby během pozastavení se zaevidují, po odblokování se nedohrají.
- Časy zahrnují boot a inicializaci původního Mega. Výpadek napájení ESP zruší
  rozpracovaný běh i blokaci Stop; konfigurace a bankovní checkpoint zůstávají.

## Archiv

Plná varianta s přímým řízením motorů je zachovaná lokálně ve větvi
`archive/full-motor-controller-2026-11-07` na `a61d18a`.
Prohlédnutí bez přepnutí rozpracovaného checkoutu:

```sh
git show archive/full-motor-controller-2026-11-07:firmware/main/motor_core.cpp
```

Do fyzického Mega se při této změně nic nenahrává. Jeho EEPROM, program,
zálohy a původní motorové konektory zůstávají beze změny.
