"""Integration tests against a real, local HTTP listener."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen

from server import MockServer, State


class ServerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.path = Path(self.temp.name) / "state.json"
        self.state = State(self.path, min_poll_seconds=0)
        self.server = MockServer(("127.0.0.1", 0), self.state)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.url = "http://127.0.0.1:%d" % self.server.server_port

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        self.thread.join()
        self.temp.cleanup()

    def call(self, path, data=None):
        request = Request(self.url + path, data=None if data is None else json.dumps(data).encode(),
                          headers={"Content-Type": "application/json"})
        try:
            with urlopen(request, timeout=3) as response:
                return response.status, json.load(response)
        except HTTPError as error:
            with error:
                return error.code, json.load(error)

    def poll(self, token="mock-token"):
        status, body = self.call("/ib_api/rest/last/%s/transactions.json" % token)
        return status, body

    def test_donation_poll_consumes_cursor_and_replay_returns_same_id(self):
        status, donation = self.call("/admin/transactions", {"amount": "50.25", "name": "Jan", "message": "Dar"})
        self.assertEqual(status, 201)
        self.assertGreater(donation["id"], 2**32)
        status, body = self.poll()
        self.assertEqual(status, 200)
        tx = body["accountStatement"]["transactionList"]["transaction"]
        self.assertEqual(tx[0]["column1"]["value"], 50.25)
        self.assertEqual(tx[0]["column22"]["value"], donation["id"])
        self.assertEqual(tx[0]["column10"]["value"], "Jan")
        self.assertEqual(self.poll()[1]["accountStatement"]["transactionList"]["transaction"], [])
        self.assertEqual(self.call("/admin/replay", {"token": "mock-token"})[0], 200)
        self.assertEqual(self.poll()[1]["accountStatement"]["transactionList"]["transaction"], tx)

    def test_independent_token_cursor_and_persistence(self):
        self.call("/admin/transactions", {"amount": "-1.00", "currency": "EUR"})
        self.poll()
        self.assertEqual(len(self.poll("second-token")[1]["accountStatement"]["transactionList"]["transaction"]), 1)
        restored = State(self.path, min_poll_seconds=0)
        self.assertEqual(restored.poll("mock-token")["accountStatement"]["transactionList"]["transaction"], [])
        self.assertEqual(len(restored.snapshot()["transactions"]), 1)

    def test_current_and_legacy_endpoint_aliases_share_cursor(self):
        self.call("/admin/transactions", {"amount": 50})
        status, body = self.call("/v1/rest/last/mock-token/transactions.json")
        self.assertEqual(status, 200)
        self.assertEqual(len(body["accountStatement"]["transactionList"]["transaction"]), 1)
        self.assertEqual(self.poll()[1]["accountStatement"]["transactionList"]["transaction"], [])

    def test_invalid_inputs_do_not_create_transactions(self):
        for amount in ["nan", "Infinity", "0.001", True, "1000001", "abc", "1e999999999999999"]:
            self.assertEqual(self.call("/admin/transactions", {"amount": amount})[0], 400)
        self.assertEqual(self.call("/admin/transactions", {"amount": 1, "name": "x" * 121})[0], 400)
        self.assertEqual(self.call("/admin/transactions", {"amount": 1, "currency": "czk"})[0], 400)
        self.assertEqual(self.call("/admin/state")[1]["transactions"], [])

    def test_terminal_cli_donates_through_http(self):
        result = subprocess.run([sys.executable, str(Path(__file__).with_name("cli.py")),
                                 "--url", self.url, "donate", "--amount", "50.25",
                                 "--name", "Marie", "--message", "Test z terminálu"],
                                capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["amount_cents"], 5025)
        self.assertEqual(self.call("/admin/state")[1]["transactions"][0]["name"], "Marie")

    def test_rate_limit_and_injected_error_preserve_cursor(self):
        self.call("/admin/transactions", {"amount": 50})
        self.assertEqual(self.call("/admin/failure", {"status": 500, "count": 1})[0], 200)
        self.assertEqual(self.poll()[0], 500)
        self.state.min_poll_seconds = 30
        self.assertEqual(self.poll()[0], 200)
        self.assertEqual(self.poll()[0], 409)
        self.assertEqual(self.call("/admin/reset", {"confirm": True})[0], 200)
        self.assertEqual(self.call("/admin/state")[1]["transactions"], [])

    def test_concurrent_injections_have_unique_ids(self):
        ids = []
        def inject():
            status, body = self.call("/admin/transactions", {"amount": "10.00"})
            self.assertEqual(status, 201)
            ids.append(body["id"])
        threads = [threading.Thread(target=inject) for _ in range(8)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()
        self.assertEqual(len(ids), 8)
        self.assertEqual(len(set(ids)), 8)


if __name__ == "__main__":
    unittest.main()
