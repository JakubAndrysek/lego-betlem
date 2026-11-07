#!/usr/bin/env python3
"""Terminal control of the local development bank."""

import argparse
import json
import sys
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default="http://127.0.0.1:8081")
    commands = parser.add_subparsers(dest="command", required=True)
    donate = commands.add_parser("donate", help="Inject a new transaction")
    donate.add_argument("--amount", required=True, help="CZK decimal, e.g. 50.25; negative allowed for tests")
    donate.add_argument("--name", default="Testovací dárce")
    donate.add_argument("--message", default="Dar pro betlém")
    donate.add_argument("--currency", default="CZK")
    commands.add_parser("state", help="Show transactions and bank cursors")
    replay = commands.add_parser("replay", help="Return already delivered transactions again")
    replay.add_argument("--token", default="mock-token")
    reset = commands.add_parser("reset", help="Delete test transactions, retain increasing IDs")
    reset.add_argument("--yes", required=True, action="store_true")
    fail = commands.add_parser("fail", help="Inject an HTTP failure on next bank polls")
    fail.add_argument("--status", type=int, choices=[409, 429, 500, 503], default=500)
    fail.add_argument("--count", type=int, default=1)
    args = parser.parse_args()
    if args.command == "donate":
        endpoint, body = "/admin/transactions", {key: getattr(args, key) for key in ("amount", "name", "message", "currency")}
    elif args.command == "state":
        endpoint, body = "/admin/state", None
    elif args.command == "replay":
        endpoint, body = "/admin/replay", {"token": args.token}
    elif args.command == "reset":
        endpoint, body = "/admin/reset", {"confirm": args.yes}
    else:
        endpoint, body = "/admin/failure", {"status": args.status, "count": args.count}
    request = Request(args.url.rstrip("/") + endpoint,
                      data=None if body is None else json.dumps(body).encode(),
                      headers={"Content-Type": "application/json"})
    try:
        with urlopen(request, timeout=10) as response:
            print(json.dumps(json.load(response), ensure_ascii=False, indent=2))
    except HTTPError as error:
        with error:
            print("HTTP %d: %s" % (error.code, error.read().decode("utf-8", errors="replace")), file=sys.stderr)
        return 1
    except (URLError, ValueError) as error:
        print("Mock server unavailable or invalid response: %s" % error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
