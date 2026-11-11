# Osvětlení Betlému: 18 světelných okruhů

Osvětlení běží samostatně vedle motorového relé a banky. Motorový Stop
pozastavuje jen motory; světla se řídí vlastním rozvrhem a povolením.
Stavová RGB LED na GPIO48 zůstává oddělená.

## Dostupné výstupy

Každý z 18 kanálů může použít jeden pin z nabídky:

```text
4, 5, 6, 7, 8, 9, 10, 11, 1, 2, 12, 15, 16, 17, 18, 21, 38, 47
```

Výchozí přiřazení odpovídá tomuto pořadí. GPIO13/14 pro relé, GPIO48 pro
RGB a GPIO0 pro BOOT nejsou v nabídce. Každý pin smí být použit jednou,
i u vypnutého kanálu. Výběr obsazeného GPIO na webu prohodí piny obou kanálů.
Tím lze využít všech 18 výstupů nebo jen povolit potřebnou část.

**Po prvním spuštění jsou všechny světelné kanály vypnuté.** Nejprve
zapoj světlo, nastav jeho kartu, povol ho a potvrď Uložit osvětlení.
Jeden kanál označuje společně ovládaný světelný okruh, ne nutně jedinou LED.

## Zapojení

Pro jednotlivou slaboproudou LED použij sériový rezistor, například 1 kΩ:

```text
GPIO → rezistor → anoda LED → katoda LED → GND
```

Výstupy osvětlení jsou aktivní HIGH a mají řídicí úroveň 3,3 V. Jejich
polarita se nemění společně s `RELAY_ACTIVE_LEVEL`. Všech 18 povolených GPIO
je po inicializaci nakonfigurováno jako výstup, neaktivní LOW.
Nepoužívej tyto piny současně pro jinou periferii.

LED pásky a silnější skupiny světel nenapájej z GPIO. Použij odpovídající
3,3V kompatibilní MOSFETový budič, samostatný správně dimenzovaný zdroj a
společnou zem řídicí strany. Na GPIO nepřiváděj 5/12 V. Konkrétní výkonové
zapojení závisí na použitých světlech. Vstupy budičů drž při resetu neaktivní
hardwarovým pull-down rezistorem.

Pokud má osvětlení fungovat i při vypnutých motorech, zdroj osvětlení
musí být na trvale napájené větvi **před motorovým relé**.

## Denní rozvrh

V bloku Osvětlení nastav:

- Zapnout automatické osvětlení.
- Rozsvítit v: výchozí **16:00**.
- Zhasnout v: výchozí **00:00**.

Časy platí každý den v pásmu Praha s automatickým letním/zimním časem.
Konec může být po půlnoci, například 16:00–02:00. Stejný začátek a konec
je chyba; nejde o označení celodenního režimu.

ESP po připojení Wi-Fi synchronizuje čas přes SNTP. Do první úspěšné
synchronizace jsou automatická světla zhasnutá. Po výpadku Wi-Fi hodiny
běží dál; po ztrátě napájení znovu čekají na synchronizaci. Po restartu či
úpravě konfigurace se použije aktuální místo v rozvrhu, zmeškané efekty
se nedohánějí. Při podzimním návratu hodin se odpovídající úsek rozvrhu
zopakuje; při jarním skoku se přeskočený úsek neprovede.

## Karta jednoho světla

Každá karta obsahuje název, GPIO, povolení, efekt a maximální jas 0–100 %.
Rozbalí se kliknutím na její záhlaví; výstupní jas se průběžně ukazuje
v souhrnu karty podle skutečného stavu firmware.

| Efekt | Parametry |
| --- | --- |
| Stálé světlo | Jas |
| Blikání | Jas a samostatné doby svícení/zhasnutí 100–60000 ms |
| Plynulé dýchání | Nejnižší/nejvyšší jas a cyklus 200–60000 ms |
| Svíčka | Nejnižší/nejvyšší jas a rychlost nepravidelného mihotání |

Pro svíčku znamená nižší hodnota rychlosti v ms rychlejší změny. Jde o
plynule interpolované nepravidelné změny, ne pevně opakované blikání.
Každý kanál má vlastní průběh.

V rozšířeném časování lze nastavit:

- Zpoždění rozsvícení po začátku společného rozvrhu (0–86399 s).
- Předčasné zhasnutí před koncem společného rozvrhu (0–86399 s).
- Plynulé rozsvícení a zhasnutí (každé 0–3600 s).

Zpoždění a předčasné zhasnutí musí ponechat kladnou dobu svícení. Oba
plynulé přechody se do ní musejí vejít. Náběh začíná po zpoždění a doběh
končí při předčasném konci. Stejné meze se kontrolují i u vypnutých kanálů,
aby je šlo později bezpečně povolit. Minimální jas nesmí přesáhnout maximální. U stálého světla a blikání se
skryté minimum při snížení jasu automaticky sníží s ním.

Příklad: 16:00–00:00, zpoždění 30 s, předčasný konec 60 s, náběh 5 s,
doběh 10 s → světlo se rozsvěcí od 16:00:30 do 16:00:35 a zhasíná od
23:58:50 do 23:59:00. Mimo tento interval je vypnuté.

## Uložení a zkouška

Uložit osvětlení ukládá pouze tento blok. Rozepsaná Wi-Fi nebo banka se
nemění. Konfigurace přežije vypnutí a běžné přehrání aplikace v NVS namespace
`lighting`, odděleně od motorů a síťových údajů.

Náhled vždy používá uložené hodnoty, proto je při neuložených změnách
zablokovaný. Vyzkoušet toto světlo spustí jeden kanál i tehdy, když je
zakázaný nebo mimo rozvrh. Vyzkoušet zapnutá světla spustí jen povolené
kanály a dočasně obejde společný vypínač i hodiny. Během samostatného náhledu
ostatní světla dál běží podle své automatiky.

Náhled trvá na webu 10 sekund a automaticky vrátí automatiku i při zavření
prohlížeče. Ukončit zkoušku ho ukončí ihned. Pro krátký náhled se náběh a
doběh každého světla omezí nejvýše na polovinu délky náhledu. Zpoždění a
předčasný konec se při náhledu nepoužijí. Uložení nových hodnot náhled ukončí.
Náhled neovládá motorové relé.

## Technické provedení a testy

18 nezávislých okruhů převyšuje osm hardwarových LEDC kanálů ESP32-S3.
Firmware používá GPTimer a společné softwarové PWM: **100 Hz, 100 kroků
jasu**, časovač po 100 µs. Efekty se vyhodnocují v samostatné úloze po
20 ms. V přerušení se pouze porovnávají úrovně a zapisují GPIO; žádné
plovoucí výpočty, alokace ani webová obsluha v něm neběží. Změny střídy se
přebírají na začátku PWM periody. `CONFIG_GPTIMER_ISR_CACHE_SAFE` a ISR data
v interní RAM umožňují pokračovat i během zápisu NVS. Na kamerách může
být PWM viditelné; nejde o kamerově synchronizované osvětlení.
Běžný dry-run build nechává fyzické výstupy vypnuté, profil hardware a
Wokwi je povoluje pomocí `CONFIG_BETLEM_DRIVE_OUTPUTS`.

API vyžaduje přihlášení; zápisy navíc CSRF:

- `GET /api/lights`: celá konfigurace 18 kanálů a `allowed_pins`.
- `PUT /api/lights`: celý objekt (version, enabled, start_minute,
  end_minute, channels). Časy jsou minuty od půlnoci.
- `POST /api/lights/preview`: `{channel_id:0,duration_s:10}`;
  `channel_id:-1` pro všechna povolená světla. API dovoluje 1–60 s.
- `POST /api/lights/preview/stop`: ukončení náhledu.
- `GET /api/status`: navíc `lighting` se stavem rozvrhu, hodin, náhledu
  a skutečnými vypočtenými úrovněmi kanálů.

Testy z kořene projektu:

```sh
./firmware/tests/run.sh
NODE_PATH="$(npm root -g)/@playwright/cli/node_modules" node tools/web_lighting_test.cjs
NODE_PATH="$(npm root -g)/@playwright/cli/node_modules" node tools/web_settings_test.cjs
./tools/wokwi.sh build
./tools/wokwi.sh test
# Ve VS Code s běžícím Wokwi a privátní bránou localhost:8180:
python3 tools/wokwi_lighting_test.py
```

Wokwi má 18 samostatných LED se sériovými rezistory a logické analyzátory.
Simulace nepotvrzuje elektrickou zatížitelnost konkrétního fyzického zapojení.
