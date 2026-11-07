# Lokální simulátor Fio banky

Python 3.9+ a standardní knihovna; nic se neinstaluje. Simulátor slouží pro
vývoj, neposílá skutečné platby a nepotřebuje bankovní token. ESP32 se ptá
serveru na nové transakce, terminál přidává testovací platby do serveru.

## Spuštění a poslání daru

Z kořene projektu spusť v prvním terminálu:

```sh
python3 tools/fio_mock/server.py --host 127.0.0.1 --port 8081
```

Ve druhém terminálu přidej dar:

```sh
python3 tools/fio_mock/cli.py donate --amount 50 --name 'Jan Novák' --message 'Ať se betlém točí'
python3 tools/fio_mock/cli.py state
```

Částka podporuje nejvýše dvě desetinná místa, např. `50.25`. Můžeš poslat
zápornou částku nebo `--currency EUR` a ověřit, že firmware tyto transakce
nepovažuje za příchozí dar v CZK. Simulátor nepřevádí peníze na čas běhu;
to dělá firmware.

## Pro fyzickou ESP32 na Wi-Fi

[Kompletní postup připojení desky, nastavení mock URL a testu relé](../../docs/08-prvni-spusteni-wifi-a-test-plateb.md).

Deska musí dosáhnout na počítač ve stejné místní síti. Server spusť takto:

```sh
python3 tools/fio_mock/server.py --host 0.0.0.0 --port 8081
```

Ve firmware nastav URL s **LAN IP počítače**, například:

```text
http://192.168.1.42:8081/v1/rest/last/mock-token/transactions.json
```

`localhost` a `127.0.0.1` by na ESP32 ukazovaly na samotnou ESP32.
Počítač ani firewall nesmí blokovat spojení z desky. ESP32 připojená jen
ke své vlastní servisní AP síti na počítač v jiné Wi-Fi běžně nedosáhne;
nastav jí připojení STA do místní sítě, nebo připoj počítač do její AP a
použij IP počítače v této síti.

Při vazbě `0.0.0.0` jsou bez přihlášení přístupné i administrační endpointy.
Používej pouze důvěryhodnou vývojovou síť, nikoli veřejný server či port
přesměrovaný z internetu. Nevkládej skutečný bankovní token.

## Polling a opakované transakce

- Preferovaný endpoint: `GET /v1/rest/last/{token}/transactions.json`.
- Starší alias: `GET /ib_api/rest/last/{token}/transactions.json`.
- Oba aliasy sdílejí kurzor i limit téhož tokenu. Pro testy používej `mock-token`.
- Výchozí limit je **30 s mezi úspěšnými dotazy**; firmware má čekat **35 s**.
- Dřívější dotaz vrátí HTTP 409 a nezmění kurzor.
- Jeden úspěšný dotaz vrátí nejvýše osm nových transakcí a posune kurzor.
  Pokud čeká více plateb, zbývající dorazí v dalších dotazech.
- Bez nových plateb vrátí `transaction: []`.
- ID začínají na `10000000001`, jsou numerická, vzestupná a přežijí restart serveru.
- Stav i kurzory jsou v `tools/fio_mock/.state.json`; pro jiné umístění použij
  `--state-file /cesta/stav.json`. Soubor se nahrazuje atomicky. Časový limit
  používá monotónní hodiny a po restartu serveru začíná znovu.
- Pro rychlé automatické testy lze zadat `--min-poll-seconds 0`. Neměň kvůli
  tomu interval skutečného bankovního polleru.

První ruční `curl` na bankovní endpoint platby spotřebuje stejně jako ESP32.
Pro kontrolu bez spotřebování používej `cli.py state`.

## Chyby, opakování a reset

```sh
# Znovu doruč stejné transakce a jejich ID; firmware je nesmí odměnit podruhé.
python3 tools/fio_mock/cli.py replay

# Následující dva bankovní dotazy vrátí HTTP 500, kurzor se neposune.
python3 tools/fio_mock/cli.py fail --status 500 --count 2

# Stejně lze simulovat 409, 429 nebo 503.
python3 tools/fio_mock/cli.py fail --status 409

# Vymaž testovací transakce a kurzory. Další ID stále roste.
python3 tools/fio_mock/cli.py reset --yes
```

Pro vzdálený server přidej `--url http://192.168.1.42:8081` **před příkaz**,
např. `python3 tools/fio_mock/cli.py --url http://192.168.1.42:8081 donate --amount 50`.

Vývojové HTTP rozhraní:

| Metoda | Cesta | JSON tělo |
| --- | --- | --- |
| POST | `/admin/transactions` | `{"amount":"50.25","name":"Jan","message":"Dar","currency":"CZK"}` |
| GET | `/admin/state` | žádné; vrací úplný vývojový stav |
| POST | `/admin/replay` | `{"token":"mock-token"}` |
| POST | `/admin/reset` | `{"confirm":true}` |
| POST | `/admin/failure` | `{"status":500,"count":2}` |

Tělo požadavku má limit 8192 bajtů, jméno 120 znaků a zpráva 500 znaků.
Částka musí být konečná, absolutně nejvýše 1 000 000. Stav může obsahovat
nejvýše 10 000 transakcí; poté jej resetuj. Nulové a záporné částky jsou
záměrně povolené pro test filtrování ve firmware.

## Formát bankovní odpovědi

```json
{
  "accountStatement": {
    "info": {"accountId":"0000000000","bankId":"2010","currency":"CZK"},
    "transactionList": {
      "transaction": [{
        "column22": {"value":10000000001,"name":"ID pohybu"},
        "column0": {"value":"2026-11-05+0000","name":"Datum"},
        "column1": {"value":50.25,"name":"Objem"},
        "column14": {"value":"CZK","name":"Měna"},
        "column10": {"value":"Jan","name":"Název protiúčtu"},
        "column16": {"value":"Dar","name":"Zpráva pro příjemce"}
      }]
    }
  }
}
```

Simulátor napodobuje jen vybranou část Fio API. Neposkytuje TLS, autentizaci,
zůstatky ani úplný bankovní výpis. Posun bankovního kurzoru se děje už při
GET: při ztrátě odpovědi nebo pádu zařízení může aplikace platbu minout.
Samotná deduplikace proto nezajišťuje spolehlivé doručení právě jednou.
Před skutečným provozem je nutné navrhnout obnovu podle trvalých ID a
opakovaně čitelného bankovního výpisu. Fio token nesdílej s dalším spotřebitelem,
který by posouval stejnou zarážku.

## Ověření

```sh
python3 -m unittest discover -s tools/fio_mock -v
```

Testy otevírají dočasný localhost port a ověřují skutečné HTTP požadavky,
CLI, kurzory, restart stavu, rate limit, chyby, validaci i souběžné transakce.
