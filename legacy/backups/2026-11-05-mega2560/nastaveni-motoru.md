# Nastavení motorů ze zálohy EEPROM

Zdroj: `original-eeprom.bin`, záloha z 2026-11-05. Dekódováno podle
`legacy/rizeni8xmotor.ino`: osm motorů, každý osm jednobajtových hodnot,
od adresy 10. Motor m začíná na adrese `10 + 8*m`.
SHA-256 zdrojové EEPROM: `8e427e8acbf8f47d83e306acff4c5f0dc59795e36fd0280198a4e1e49a3301fb`.

Jde o uložené nastavení v okamžiku zálohy. Výklad předpokládá, že firmware
původně v desce používá stejné rozložení EEPROM jako uvedený zdrojový kód.

## Přesné hodnoty

| Motor (index) | Pauza 1 [s] | Rychlost 1 [0–99] | Směr 1 | Čas 1 [s] | Pauza 2 [s] | Rychlost 2 [0–99] | Směr 2 | Čas 2 [s] |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 5 | 70 | 1 | 3 | 0 | 10 | 1 | 20 |
| 1 | 7 | 99 | 1 | 3 | 0 | 94 | 1 | 20 |
| 2 | 2 | 75 | 1 | 5 | 0 | 47 | 1 | 0 |
| 3 | 1 | 50 | 1 | 2 | 0 | 30 | 255 | 255 |
| 4 | 255 | 255 | 255 | 255 | 255 | 255 | 255 | 255 |
| 5 | 255 | 255 | 255 | 255 | 255 | 255 | 255 | 255 |
| 6 | 255 | 255 | 255 | 255 | 255 | 255 | 255 | 255 |
| 7 | 255 | 255 | 255 | 255 | 255 | 255 | 255 | 255 |

## Význam a platnost

- Indexy jsou stejné jako na původním LCD: m0 až m7.
- Směr 0 = stop, 1 = > (IN1 HIGH, IN2 LOW), 2 = < (IN1 LOW, IN2 HIGH).
- Pauzy, rychlosti a časy mají v ovládání rozsah 0–99. Směry mají rozsah 0–2.
- m0–m2: všechny parametry jsou v platném rozsahu.
- m3: první fáze je platná; druhá má směr 255 (adresa 40) a čas 255 (adresa 41), obojí mimo povolený rozsah.
- m4–m7: adresy 42–73 obsahují samé 255 (0xFF). To odpovídá vymazané/neinicializované EEPROM; nejde o platnou konfiguraci. Příčinu z bajtů samotných nelze určit.
- Neplatné hodnoty nebyly nahrazeny nulami. CSV je přesná kopie uložených parametrů.
- Původní kód považuje motor za vypnutý jen tehdy, když jsou oba časy běhu 0. Samé 255 tedy neznamenají vypnutý motor.

## Přenos do nového systému

Pro m0–m2 lze převzít obě fáze. Pro m3 lze převzít první fázi a pauzu i
rychlost druhé fáze, ale směr a čas druhé fáze je nutné zjistit či nově určit.
Pro m4–m7 je nutné konfiguraci určit; do té doby je v novém systému ponechat vypnuté.

Rychlost není přímo procento střídy PWM. Původní kód používá
`map(rychlost, 0, 99, 80, 255)` s celočíselným dělením:

| Motor | PWM fáze 1 [0–255] | PWM fáze 2 [0–255] |
| --- | --- | --- |
| 0 | 203 | 97 |
| 1 | 255 | 246 |
| 2 | 212 | 163 |
| 3 | 168 | 133 |

U m3 je uvedena jen konverze uložené rychlosti, nikoli potvrzení platnosti celé druhé fáze.
I rychlost 0 se ve starém kódu mapuje na PWM 80; zastavení řídí směr a stav motoru.
Pro stejný pohyb zachovej orientaci vodičů i význam směrů.

Pro přesné časování je při migraci potřeba zohlednit i starou stavovou smyčku:
přechod do další fáze nastává až při ticku, který už načte nulový odpočet.
Nulová pauza při přechodu navíc nevolá zastavení motoru.

Tento export vznikl čtením souboru na počítači. Do desky nebyl nahrán firmware
a EEPROM nebyla změněna. Nahrání exportního sketch nepomůže doplnit chybějící
hodnoty; podle stejného rozložení by četl stejné bajty.
