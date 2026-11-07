#!/usr/bin/env python3
"""Development-only Fio-shaped bank, implemented with the Python standard library."""

import argparse
import copy
from datetime import datetime, timezone
from decimal import Decimal, InvalidOperation
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
import os
from pathlib import Path
import re
import tempfile
import threading
import time
from urllib.parse import urlsplit

MAX_BODY = 8192
MAX_TRANSACTIONS = 10000
TOKEN = r"[A-Za-z0-9_-]{1,64}"


class ApiError(Exception):
    def __init__(self, status, message):
        self.status, self.message = status, message


def integer(value, minimum, maximum, label):
    if type(value) is not int or not minimum <= value <= maximum:
        raise ApiError(400, "%s must be integer %d..%d" % (label, minimum, maximum))
    return value


def text(value, maximum, label):
    if not isinstance(value, str) or len(value) > maximum or any(ord(c) < 32 for c in value):
        raise ApiError(400, "%s must be text up to %d characters without control characters" % (label, maximum))
    return value


class State:
    def __init__(self, path, min_poll_seconds=30):
        self.path = Path(path)
        self.min_poll_seconds = min_poll_seconds
        self.lock = threading.RLock()
        self.last_poll = {}
        self.data = {"version": 1, "next_id": 10000000001, "transactions": [], "cursors": {}, "failure": None}
        if self.path.exists():
            loaded = json.loads(self.path.read_text(encoding="utf-8"))
            if loaded.get("version") != 1 or not isinstance(loaded.get("transactions"), list):
                raise ValueError("Unsupported/corrupt state file")
            self.data = loaded

    def _persist(self):
        self.path.parent.mkdir(parents=True, exist_ok=True)
        name = None
        try:
            with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=self.path.parent,
                                             prefix=self.path.name + ".", delete=False) as stream:
                name = stream.name
                json.dump(self.data, stream, ensure_ascii=False, allow_nan=False, indent=2)
                stream.write("\n")
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(name, self.path)
        finally:
            if name and os.path.exists(name):
                os.unlink(name)

    def _commit(self, mutation):
        with self.lock:
            before = copy.deepcopy(self.data)
            try:
                result = mutation()
                self._persist()
            except Exception:
                self.data = before
                raise
            return result

    def snapshot(self):
        with self.lock:
            result = copy.deepcopy(self.data)
            result["min_poll_seconds"] = self.min_poll_seconds
            return result

    def donate(self, payload):
        try:
            amount = Decimal(str(payload.get("amount")))
        except InvalidOperation:
            raise ApiError(400, "amount must be a decimal number") from None
        if (not amount.is_finite() or amount.copy_abs() > 1000000
                or amount != amount.quantize(Decimal("0.01"))):
            raise ApiError(400, "amount must be finite, at most 1000000 and use at most two decimal places")
        donor = text(payload.get("name", "Testovací dárce"), 120, "name")
        message = text(payload.get("message", "Dar pro betlém"), 500, "message")
        currency = payload.get("currency", "CZK")
        if not isinstance(currency, str) or not re.fullmatch(r"[A-Z]{3}", currency):
            raise ApiError(400, "currency must have three uppercase letters")
        def mutation():
            if len(self.data["transactions"]) >= MAX_TRANSACTIONS:
                raise ApiError(409, "Mock capacity reached; reset the test state")
            transaction = {"id": self.data["next_id"], "amount_cents": int(amount * 100),
                           "currency": currency, "name": donor, "message": message,
                           "date": datetime.now(timezone.utc).strftime("%Y-%m-%d+0000")}
            self.data["next_id"] += 1
            self.data["transactions"].append(transaction)
            return dict(transaction)
        return self._commit(mutation)

    def poll(self, token):
        with self.lock:
            if self.data["failure"]:
                failure = dict(self.data["failure"])
                def consume():
                    self.data["failure"]["count"] -= 1
                    if self.data["failure"]["count"] == 0:
                        self.data["failure"] = None
                self._commit(consume)
                raise ApiError(failure["status"], "Injected mock failure")
            now = time.monotonic()
            last = self.last_poll.get(token)
            if last is not None and now - last < self.min_poll_seconds:
                raise ApiError(409, "Wait at least %g seconds between successful polls" % self.min_poll_seconds)
            # Bounded responses also keep the firmware's JSON buffer predictable.
            cursor = self.data["cursors"].get(token, 0)
            transactions = self.data["transactions"][cursor:cursor + 8]
            def advance():
                self.data["cursors"][token] = cursor + len(transactions)
            self._commit(advance)
            self.last_poll[token] = now
            return {"accountStatement": {"info": {"accountId": "0000000000", "bankId": "2010", "currency": "CZK"},
                    "transactionList": {"transaction": [self._fio(t) for t in transactions]}}}

    @staticmethod
    def _fio(t):
        return {"column22": {"value": t["id"], "name": "ID pohybu"},
                "column0": {"value": t["date"], "name": "Datum"},
                "column1": {"value": t["amount_cents"] / 100, "name": "Objem"},
                "column14": {"value": t["currency"], "name": "Měna"},
                "column10": {"value": t["name"], "name": "Název protiúčtu"},
                "column16": {"value": t["message"], "name": "Zpráva pro příjemce"}}

    def replay(self, payload):
        token = payload.get("token", "mock-token")
        if not isinstance(token, str) or not re.fullmatch(TOKEN, token):
            raise ApiError(400, "Invalid mock token")
        with self.lock:
            self._commit(lambda: self.data["cursors"].update({token: 0}))
            self.last_poll.pop(token, None)
        return {"ok": True, "token": token}

    def reset(self, payload):
        if payload.get("confirm") is not True:
            raise ApiError(400, "Reset requires confirm:true")
        with self.lock:
            # Keep IDs monotonic so a running firmware can accept new donations after reset.
            def mutation():
                self.data.update({"transactions": [], "cursors": {}, "failure": None})
            self._commit(mutation)
            self.last_poll.clear()
        return {"ok": True}

    def fail(self, payload):
        status = payload.get("status")
        if type(status) is not int or status not in (409, 429, 500, 503):
            raise ApiError(400, "Supported failures: 409, 429, 500, 503")
        count = integer(payload.get("count", 1), 1, 100, "count")
        self._commit(lambda: self.data.update({"failure": {"status": status, "count": count}}))
        return {"ok": True, "status": status, "count": count}


class Handler(BaseHTTPRequestHandler):
    server_version = "BetlemFioMock/1"

    def _send(self, status, body):
        encoded = json.dumps(body, ensure_ascii=False, allow_nan=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(encoded)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(encoded)

    def _dispatch(self, post=False):
        try:
            path = urlsplit(self.path).path
            state = self.server.state
            if not post:
                if path == "/admin/state":
                    return self._send(200, state.snapshot())
                match = re.fullmatch(r"/(?:v1/rest|ib_api/rest)/last/(" + TOKEN + r")/transactions\.json", path)
                if match:
                    return self._send(200, state.poll(match[1]))
                raise ApiError(404, "Unknown endpoint")
            if self.headers.get("Transfer-Encoding"):
                raise ApiError(400, "Chunked requests are unsupported")
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                raise ApiError(400, "Invalid Content-Length") from None
            if not 0 < length <= MAX_BODY:
                raise ApiError(413, "Request body must have 1..8192 bytes")
            if self.headers.get_content_type() != "application/json":
                raise ApiError(415, "Use application/json")
            try:
                raw = self.rfile.read(length)
                if len(raw) != length:
                    raise ValueError("Incomplete body")
                payload = json.loads(raw, parse_constant=lambda _: (_ for _ in ()).throw(ValueError("Nonfinite JSON")))
            except (ValueError, UnicodeDecodeError):
                raise ApiError(400, "Invalid JSON") from None
            if not isinstance(payload, dict):
                raise ApiError(400, "JSON object required")
            routes = {"/admin/transactions": (201, state.donate), "/admin/replay": (200, state.replay),
                      "/admin/reset": (200, state.reset), "/admin/failure": (200, state.fail)}
            if path not in routes:
                raise ApiError(404, "Unknown endpoint")
            status, action = routes[path]
            self._send(status, action(payload))
        except ApiError as error:
            self._send(error.status, {"error": error.message})
        except (OSError, ValueError):
            self._send(500, {"error": "Mock state could not be read or saved"})

    def do_GET(self):
        self._dispatch()

    def do_POST(self):
        self._dispatch(post=True)

    def setup(self):
        super().setup()
        self.connection.settimeout(5)

    def log_message(self, format, *args):
        # Never log request URLs: the real Fio API embeds a secret in that path.
        pass


class MockServer(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, address, state):
        self.state = state
        super().__init__(address, Handler)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8081)
    parser.add_argument("--state-file", type=Path, default=Path("tools/fio_mock/.state.json"))
    parser.add_argument("--min-poll-seconds", type=float, default=30)
    args = parser.parse_args()
    if not math.isfinite(args.min_poll_seconds) or args.min_poll_seconds < 0:
        parser.error("--min-poll-seconds must be finite and nonnegative")
    server = MockServer((args.host, args.port), State(args.state_file, args.min_poll_seconds))
    print("Fio mock http://%s:%d — development only, unauthenticated admin" % (args.host, server.server_port), flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
