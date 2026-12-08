"""Run against a disposable Wrangler dev instance seeded with the fixture chart."""
import argparse
import json
from pathlib import Path
import runpy
import secrets
import sqlite3
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen


class MigrationTest(unittest.TestCase):
    def test_legacy_tables_and_records_are_preserved(self):
        directory = Path(__file__).resolve().parent
        schema = runpy.run_path(directory.parent / "server.py")["SCHEMA"]
        db = sqlite3.connect(":memory:")
        self.addCleanup(db.close)
        db.execute("PRAGMA foreign_keys=ON")
        db.executescript(schema)
        db.execute("INSERT INTO players VALUES (1,'legacy','legacy','legacy-token')")
        db.execute("INSERT INTO scores VALUES (?,10,1,16,900000)", ("a" * 64,))
        before = list(db.iterdump())
        db.executescript((directory / "migrations" / "0001_ir_accounts.sql").read_text())
        after = list(db.iterdump())
        self.assertTrue(set(before).issubset(after))
        self.assertEqual(db.execute("SELECT count(*) FROM ir_users").fetchone(), (0,))


class InternetRankingTest(unittest.TestCase):
    base = "http://127.0.0.1:8787"
    chart = "a" * 64 + "/10"
    password = "IR disposable test passphrase!"

    def api(self, method, path, expected=200, data=None, token=None):
        headers = {"Content-Type": "application/json"} if data is not None else {}
        if token:
            headers["Authorization"] = f"Bearer {token}"
        request = Request(self.base + "/v2" + path, headers=headers, method=method,
                          data=json.dumps(data).encode() if data is not None else None)
        try:
            response = urlopen(request, timeout=10)
        except HTTPError as exc:
            response = exc
        with response:
            payload = json.load(response)
            self.assertEqual(response.status, expected, payload)
            return payload

    def test_0_expired_session_and_hcn_combo(self):
        rank = "/leaderboard/" + "c" * 64 + "/10"
        self.api("GET", rank, 401, token="e" * 64)
        token = "f" * 64
        play = {"attempt": secrets.token_hex(16), "ex_score": 20, "accuracy_score": 1000000,
                "lamp": 8, "combo": 15, "units": [20, 0, 0, 0, 0]}
        self.api("POST", rank, 400, token=token, data={**play, "combo": 16})
        self.assertEqual(self.api("POST", rank, token=token, data=play)["own"]["combo"], 15)

    def test_accounts_scores_history_and_rivals(self):
        alice = "alice_" + secrets.token_hex(4)
        bob = "bob_" + secrets.token_hex(4)
        credentials = {"alias": alice, "password": self.password}
        first = self.api("POST", "/register", data=credentials)
        self.assertRegex(first["token"], r"^[0-9a-f]{64}$")
        self.assertGreater(first["expires_at"], 0)
        self.api("POST", "/register", 409, data=credentials)
        self.api("POST", "/login", 401, data={**credentials, "password": "wrong password phrase"})
        token = self.api("POST", "/login", data=credentials)["token"]
        self.assertNotEqual(token, first["token"])
        rival = self.api("POST", "/register", data={"alias": bob, "password": self.password})["token"]
        self.api("POST", "/register", 400, data={**credentials, "alias": "a' OR 1=1"})
        self.api("POST", "/login", 429, data=credentials)

        rank = "/leaderboard/" + self.chart
        history = "/history/" + self.chart
        self.api("GET", rank, 401)
        self.api("GET", rank, 401, token="0" * 64)
        self.api("GET", rank[:-2] + "11", 400, token=token)

        high = {"attempt": secrets.token_hex(16), "ex_score": 18, "accuracy_score": 900000,
                "lamp": 4, "combo": 9, "units": [18, 0, 0, 2, 0]}
        clear = {"attempt": secrets.token_hex(16), "ex_score": 10, "accuracy_score": 800000,
                 "lamp": 7, "combo": 10, "units": [0, 20, 0, 0, 0]}
        half_units = {**high, "attempt": secrets.token_hex(16), "units": [17, 2, 0, 1, 0],
                      "accuracy_score": 930000}
        self.api("POST", rank, 400, token=token, data={**high, "ex_score": 19})
        self.api("POST", rank, 400, token=token, data={**high, "lamp": 8})
        self.api("POST", "/leaderboard/" + "b" * 64 + "/10", 422, token=token, data=high)
        self.api("POST", rank, token=token, data=high)
        self.api("POST", rank, token=token, data=high)
        self.api("POST", rank, 409, token=token, data={**high, "combo": 8})
        self.api("POST", rank, token=token, data=clear)
        self.api("POST", rank, token=token, data=half_units)
        self.api("POST", rank, token=rival, data=high)

        ranking = self.api("GET", rank, token=token)
        self.assertEqual([(r["alias"], r["rank"]) for r in ranking["top"][:2]], [(alice, 1), (bob, 1)])
        self.assertEqual({k: ranking["own"][k] for k in ("ex_score", "accuracy_score", "lamp", "combo")},
                         {"ex_score": 18, "accuracy_score": 930000, "lamp": 7, "combo": 10})
        plays = self.api("GET", history, token=token)["plays"]
        self.assertEqual([row["ex_score"] for row in plays], [18, 10, 18])
        self.assertEqual(len(self.api("GET", history, token=rival)["plays"]), 1)

        self.api("PUT", "/rivals/" + bob, token=token)
        compare = self.api("GET", "/rivals/" + self.chart, token=token)
        self.assertEqual(compare["rivals"][0]["alias"], bob)
        self.assertEqual(compare["rivals"][0]["lamp"], 4)
        self.api("DELETE", "/rivals/" + bob, token=token)
        self.assertEqual(self.api("GET", "/rivals/" + self.chart, token=token)["rivals"], [])
        self.api("POST", "/logout", token=token)
        self.api("GET", rank, 401, token=token)
        self.api("GET", rank, token=first["token"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8787)
    args = parser.parse_args()
    InternetRankingTest.base = f"http://127.0.0.1:{args.port}"
    unittest.main(argv=[__file__])
