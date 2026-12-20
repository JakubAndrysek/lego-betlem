#!/usr/bin/env python3
"""Check the real Fio response locally or serve synthetic Wokwi fixtures."""

import argparse
from datetime import datetime, timedelta, timezone
import getpass
import http.client
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import re
import ssl
import sys
import time
import warnings

FIO_HOST = 'fioapi.fio.cz'
FIRMWARE_LIMIT = 128 * 1024
PREVIOUS_FIRMWARE_LIMIT = 32 * 1024
DIAGNOSTIC_LIMIT = 2 * 1024 * 1024
FIXTURE_PATH = '/v1/rest/last/mock-token/transactions.json'


def production_path(token, today):
    start = today - timedelta(days=7)
    return f'/v1/rest/periods/{token}/{start.isoformat()}/{today.isoformat()}/transactions.json'


def describe_json(body):
    try:
        statement = json.loads(body)['accountStatement']
        rows = statement['transactionList']
        transactions = [] if rows is None else rows['transaction']
        if transactions is None:
            transactions = []
        if not isinstance(transactions, list):
            raise TypeError
    except (ValueError, KeyError, TypeError, RecursionError):
        print('JSON: odpověď nemá očekávanou strukturu výpisu Fio.')
        return False

    count = len(transactions)
    print(f'JSON: očekávaná struktura výpisu Fio, počet pohybů: {count}.')
    if count > 128:
        print('Počet pohybů překračuje i samostatný limit parseru ESP (128).')
    return count <= 128


def check_fio():
    if not sys.stdin.isatty():
        print('Spusť skript v interaktivním terminálu.', file=sys.stderr)
        return 2
    try:
        with warnings.catch_warnings():
            warnings.simplefilter('error', getpass.GetPassWarning)
            token = getpass.getpass('Fio token (zadání se nezobrazuje): ').strip()
    except (EOFError, KeyboardInterrupt, getpass.GetPassWarning):
        print('Skryté zadání bylo přerušeno.', file=sys.stderr)
        return 2
    if not re.fullmatch(r'[A-Za-z0-9]{64}', token):
        print('Firmware očekává token o 64 písmenech nebo číslicích.', file=sys.stderr)
        return 2

    today = datetime.now(timezone.utc).date()
    print(f'Období podle firmwaru (UTC): {today - timedelta(days=7)} až {today}.')
    connection = http.client.HTTPSConnection(FIO_HOST, timeout=8, context=ssl.create_default_context())
    started = time.monotonic()
    try:
        connection.request('GET', production_path(token, today), headers={'Accept-Encoding': 'identity'})
        with connection.getresponse() as response:
            print(f'HTTP {response.status}, hlavičky po {time.monotonic() - started:.2f} s.')
            encoding = (response.getheader('Content-Encoding') or 'identity').lower()
            expected_length = response.length
            body = response.read(DIAGNOSTIC_LIMIT + 1)
            if len(body) > DIAGNOSTIC_LIMIT:
                print(f'Odpověď přesahuje {DIAGNOSTIC_LIMIT:,} B a tím i limit ESP {FIRMWARE_LIMIT:,} B.')
                return 1
            print(f'Tělo: {len(body):,} B, celkem {time.monotonic() - started:.2f} s.')
            if expected_length is not None and len(body) != expected_length:
                print(f'Přenos těla je neúplný. Content-Length uvádí {expected_length:,} B.')
                return 1
            if response.status != 200:
                print('Fio nevrátilo HTTP 200. Přesměrování se nenásleduje.')
                return 1
            fits = len(body) <= FIRMWARE_LIMIT
            if PREVIOUS_FIRMWARE_LIMIT < len(body) <= FIRMWARE_LIMIT:
                print('Odpověď se vejde do nové verze, ale přesahuje limit staršího firmwaru (32 KiB).')
            if not fits:
                print(f'Odpověď překračuje limit ESP {FIRMWARE_LIMIT:,} B.')
            if encoding != 'identity':
                print('Tělo má neočekávané Content-Encoding. JSON v této podobě nelze posoudit.')
                return 1
            return 0 if describe_json(body) and fits else 1
    except ssl.SSLError:
        print('Chyba TLS při spojení s Fio.')
    except TimeoutError:
        print('Během komunikace s Fio vypršel časový limit.')
    except http.client.IncompleteRead:
        print('Fio odpovědělo, ale přenos těla skončil předčasně.')
    except (OSError, http.client.HTTPException):
        print('Nepodařilo se dokončit komunikaci s Fio.')
    finally:
        connection.close()
    return 1


def fixture(scenario):
    count = 40 if scenario == 'reported' else 1
    data = {'accountStatement': {'transactionList': {'transaction': [{
        'column22': {'value': str(index)},
        'column1': {'value': 50},
        'column14': {'value': 'CZK'},
        'column10': {'value': 'Wokwi diagnostic fixture'},
    } for index in range(1, count + 1)]}}}
    if scenario == 'large':
        # Padding isolates the byte limit without hitting the transaction-count limit.
        data['padding'] = 'x' * FIRMWARE_LIMIT
    elif scenario == 'reported':
        data['padding'] = ''
        data['padding'] = 'x' * (38036 - len(json.dumps(data).encode()))
    return json.dumps(data).encode()


class FixtureHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != FIXTURE_PATH:
            return self.send_error(404)
        scenario = self.server.scenario
        body = fixture(scenario)
        expected_length = len(body) + 128 if scenario == 'truncated' else len(body)
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(expected_length))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, *_):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('check', help='one read-only HTTPS request to Fio')
    mock = commands.add_parser('mock', help='serve synthetic responses for the Wokwi gateway')
    mock.add_argument('--port', type=int, default=8082)
    mock.add_argument('--scenario', choices=('ok', 'reported', 'large', 'truncated'), default='reported')
    args = parser.parse_args()
    if args.command == 'check':
        return check_fio()
    try:
        with ThreadingHTTPServer(('127.0.0.1', args.port), FixtureHandler) as server:
            server.scenario = args.scenario
            print(f'Fixture: {args.scenario}, HTTP 200', flush=True)
            print(f'Wokwi URL: http://host.wokwi.internal:{args.port}{FIXTURE_PATH}', flush=True)
            server.serve_forever()
    except KeyboardInterrupt:
        return 0
    except (OSError, OverflowError):
        print('Mock server se nepodařilo spustit. Zkontroluj port.', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())
