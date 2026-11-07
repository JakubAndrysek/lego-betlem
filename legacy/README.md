# Legacy code for LEGO Betlem

Created by: https://github.com/tyfoza

This project was based on this post: https://tyfoza.github.io/posts/2022/12/ovladani-osmi-dc-motoru-zaroven/

## Export nastavení pro nový systém

Původní `rizeni8xmotor.ino` vypisuje nastavení po startu pouze při zapnutém
`#define DEBUG`. Navíc vynechává motory, které mají oba časy běhu nulové.
Pro úplnou zálohu použij [export-konfigurace.ino](export-konfigurace/export-konfigurace.ino).

1. V původním programu dokonči úpravy nastavení a počkej na návrat z nastavení
   do přehledu (tím se aktuální motor uloží do EEPROM).
2. Otevři `export-konfigurace/export-konfigurace.ino` v Arduino IDE, vyber
   **Arduino Mega or Mega 2560** a nahraj jej do původní desky. Běžné nahrání
   sketch přes USB zachová EEPROM; nepoužívej mazání čipu přes programátor.
3. Otevři Serial Monitor na **115200 baud**. Po startu se vypíše CSV hlavička
   a osm řádků pro motory **0–7**, včetně vypnutých. Pokud jsi výpis nestihl,
   pošli znak **`d`** (zakončení řádku nevadí).
4. Zkopíruj hlavičku a osm řádků do souboru `motory.csv`. Každé další `d`
   vypíše znovu celou tabulku včetně hlavičky.
5. Pro obnovení původního provozu nahraj zpět `rizeni8xmotor.ino`.

Exportní sketch pouze čte adresy **10–73** v EEPROM, nic do ní nezapisuje
a drží PWM i směrové výstupy motorů v LOW. Po dobu jeho nahrání neběží řízení
motorů ani LCD rozhraní.

Pořadí sloupců odpovídá původnímu poli `motor[8][8]`:

```csv
motor,pauza1_s,rychlost1_0_99,smer1,cas1_s,pauza2_s,rychlost2_0_99,smer2,cas2_s
```

- Pauzy a časy jsou uložené hodnoty v sekundách, běžný rozsah je **0–99**.
- Rychlost je původní hodnota **0–99**. Původní firmware ji převádí na PWM
  pomocí `map(rychlost, 0, 99, 80, 255)`; i hodnota 0 se tak mapuje na PWM 80.
- Směr: **0 = stop**, **1 = >** (IN1 HIGH, IN2 LOW), **2 = <** (IN1 LOW, IN2 HIGH).
- Motor je v původním programu vypnutý, pokud jsou **oba časy běhu 0**.
- Export hodnoty neupravuje ani nefiltruje. Například **255** může značit
  neinicializovanou EEPROM; před přenosem takové hodnoty ověř.

Piny a minimální PWM nejsou uložené v EEPROM, původní firmware je má pevně v kódu:

| Motor | PWM | IN1 | IN2 |
| --- | --- | --- | --- |
| 0 | 2 | 22 | 24 |
| 1 | 3 | 26 | 28 |
| 2 | 11 | 23 | 25 |
| 3 | 12 | 27 | 29 |
| 4 | 13 | 30 | 32 |
| 5 | 44 | 34 | 36 |
| 6 | 45 | 31 | 33 |
| 7 | 46 | 37 | 39 |

`MIN_PWM = 80`. Nastavení frekvencí PWM v `nastavRychlostPWM()` se v původním
sketch nikde nevolá; při migraci proto nerozhoduj o frekvenci jen podle této funkce.


