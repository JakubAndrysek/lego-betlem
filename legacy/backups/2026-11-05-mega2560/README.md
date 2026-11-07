# Záloha původní desky Mega 2560

Datum: 2026-11-05. Port: `/dev/cu.usbserial-2120`.
Nástroj: avrdude 8.0.0-arduino1 dodaný s Arduino CLI,
čip `atmega2560`, protokol `wiring`, rychlost 115200 baud.

## Obsah

- `original-flash.hex` — původní flash přečtená přes bootloader, Intel HEX,
  adresní rozsah 262 144 bajtů.
- `original-flash.bin` — stejná flash převedená z HEX do binární podoby.
- `original-eeprom.hex` — celá původní EEPROM, Intel HEX, 4096 bajtů.
- `original-eeprom.bin` — EEPROM přečtená také přímo v binární podobě.
- `SHA256SUMS` — kontrolní součty čtyř záložních souborů.
- `backup-read.log` — záznam čtení z desky.
- `backup-verify.log` — výsledek následného porovnání s deskou.

Kontrolní součty záznamů Intel HEX byly ověřeny; EEPROM v HEX a BIN je
bajt po bajtu shodná. Výsledek ověření proti desce je v `backup-verify.log`.

Při zálohování byly použity pouze operace `-U flash:r:...` a
`-U eeprom:r:...`; při porovnání pouze `-U flash:v:...` a
`-U eeprom:v:...`. Nebyl proveden zápis, mazání čipu ani nahrání firmware.
Spojení přes bootloader desku resetuje. Pojistky a lock bity touto zálohou
nebyly přečteny.

Podsložky `export-konfigurace/` a `rizeni8xmotor-debug/` obsahují pouze
připravené kopie zdrojových souborů pro následující kroky. Nejde o zdrojový
kód získaný z desky a v této fázi nebyly do desky nahrány.

Kontrola souborů ze složky zálohy:

```sh
shasum -a 256 -c SHA256SUMS
```
