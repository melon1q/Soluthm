"""Run against a disposable Wrangler dev instance seeded with the fixture chart."""
import argparse
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import runpy
import secrets
import sqlite3
import threading
import time
import unittest
from urllib.error import HTTPError
from urllib.parse import parse_qs, urlparse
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


class ChartSource(BaseHTTPRequestHandler):
    """Stands in for BMS-IR (by MD5) and BMS Search (by SHA-256, under /search/): answers what a test programmed
    and remembers every lookup. A chart nobody programmed is unknown to both."""
    answers = {}
    search_answers = {}
    calls = []
    search_calls = []

    def do_GET(self):
        if self.path.startswith("/search/"):
            return self.search(self.path.rsplit("/", 1)[1])
        md5 = parse_qs(urlparse(self.path).query).get("md5", [""])[0]
        ChartSource.calls.append(md5)
        answer = ChartSource.answers.get(md5, ("missing",))
        if answer[0] == "slow":
            time.sleep(4)
        if answer[0] in ("status", "slow"):
            self.send_response(answer[1] if answer[0] == "status" else 200)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        body = b"not json" if answer[0] == "garbage" else json.dumps({
            "schema_version": 1, "ok": True,
            "charts": [{"md5": md5, "found": answer[0] == "found", **({"notes": answer[1]} if answer[0] == "found" else {})}],
        }).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def search(self, sha):
        ChartSource.search_calls.append(sha)
        kind, *rest = ChartSource.search_answers.get(sha, ("missing",))
        if kind == "status":
            self.send_response(rest[0])
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if kind == "missing":
            body, status = b'{"message":"Not Found"}', 404
        else:  # ("found", notes, md5) or ("wrong_file", notes, md5): the answer names another file
            file_sha = "0" * 64 if kind == "wrong_file" else sha
            body = json.dumps({"format": "CONVENTIONAL", "totalNotes": rest[0],
                               "file": {"hashSha256": file_sha, "hashMd5": rest[1]}}).encode()
            status = 200
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


class ChartRegistrationTest(unittest.TestCase):
    """Needs Wrangler dev started with CHART_SOURCE_URL and SEARCH_SOURCE_URL pointing at the stub (/chart.json and
    /search), MAX_CHART_BYTES=2048 and QUOTA_USER=4."""
    base = "http://127.0.0.1:8787"
    stub_port = 8788
    tokens = {n: str(n) * 64 for n in range(1, 7)}  # fixture players; see test_fixture.sql
    operator_chart = b"operator fixture chart\n"

    @classmethod
    def setUpClass(cls):
        cls.stub = ThreadingHTTPServer(("127.0.0.1", cls.stub_port), ChartSource)
        threading.Thread(target=cls.stub.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls):
        cls.stub.shutdown()
        cls.stub.server_close()

    def chart(self, size=300):
        data = b"#TITLE registration test\n" + secrets.token_bytes(size)
        return data, hashlib.sha256(data).hexdigest(), hashlib.md5(data).hexdigest()

    def put(self, player, sha, notes, data, expected, content_type="application/octet-stream"):
        headers = {"Content-Type": content_type}
        if player:
            headers["Authorization"] = f"Bearer {self.tokens[player]}"
        request = Request(f"{self.base}/v2/charts/{sha}/{notes}", data=data, headers=headers, method="PUT")
        try:
            response = urlopen(request, timeout=15)
        except HTTPError as exc:
            response = exc
        with response:
            payload = json.load(response)
            self.assertEqual(response.status, expected, payload)
            return payload

    def lookups(self, md5):
        return ChartSource.calls.count(md5)

    def test_registers_a_chart_that_bms_ir_confirms_and_accepts_its_scores(self):
        data, sha, md5 = self.chart()
        ChartSource.answers[md5] = ("found", 10)
        self.put(None, sha, 10, data, 401)
        self.assertEqual(self.put(1, sha, 10, data, 200), {"registered": True, "source": "bms-ir", "notes": 10})
        self.assertEqual(self.lookups(md5), 1)
        self.assertEqual(self.put(1, sha, 10, data, 200)["source"], "bms-ir")
        self.assertEqual(self.lookups(md5), 1)  # a registered chart is not looked up again
        other, _, _ = self.chart()
        self.put(1, sha, 10, other, 400)        # the file is not the one the hash names
        self.put(1, sha, 11, data, 409)         # a registered chart keeps its note count
        play = {"attempt": secrets.token_hex(16), "ex_score": 20, "accuracy_score": 1000000,
                "lamp": 8, "combo": 10, "units": [20, 0, 0, 0, 0]}
        request = Request(f"{self.base}/v2/leaderboard/{sha}/10", data=json.dumps(play).encode(), method="POST",
                          headers={"Content-Type": "application/json", "Authorization": f"Bearer {self.tokens[1]}"})
        with urlopen(request, timeout=10) as response:
            self.assertEqual(json.load(response)["own"]["ex_score"], 20)

    def test_refuses_what_bms_ir_does_not_confirm_and_remembers_it(self):
        missing, missing_sha, missing_md5 = self.chart()
        wrong, wrong_sha, wrong_md5 = self.chart()
        ChartSource.answers[wrong_md5] = ("found", 9)
        self.put(2, missing_sha, 10, missing, 404)
        self.put(2, missing_sha, 10, missing, 404)
        self.assertEqual(self.lookups(missing_md5), 1)
        self.put(2, wrong_sha, 10, wrong, 409)
        self.put(2, wrong_sha, 10, wrong, 409)
        self.assertEqual(self.lookups(wrong_md5), 1)
        big, big_sha, _ = self.chart(3000)
        self.put(2, big_sha, 10, big, 413)
        self.put(2, missing_sha, 10, missing, 400, content_type="application/json")

    def test_falls_back_to_bms_search_when_bms_ir_does_not_know_the_chart(self):
        data, sha, md5 = self.chart()
        ChartSource.search_answers[sha] = ("found", 10, md5)
        self.assertEqual(self.put(5, sha, 10, data, 200), {"registered": True, "source": "bms-search", "notes": 10})
        self.assertEqual((self.lookups(md5), ChartSource.search_calls.count(sha)), (1, 1))
        # BMS-IR down: BMS Search alone is enough
        data, sha, md5 = self.chart()
        ChartSource.answers[md5] = ("status", 503)
        ChartSource.search_answers[sha] = ("found", 10, md5)
        self.assertEqual(self.put(5, sha, 10, data, 200)["source"], "bms-search")
        # BMS-IR knows it: BMS Search is not asked
        data, sha, md5 = self.chart()
        ChartSource.answers[md5] = ("found", 10)
        ChartSource.search_answers[sha] = ("found", 99, md5)
        self.assertEqual(self.put(5, sha, 10, data, 200)["source"], "bms-ir")
        self.assertEqual(ChartSource.search_calls.count(sha), 0)

    def test_bms_search_answers_are_checked(self):
        data, sha, md5 = self.chart()
        ChartSource.search_answers[sha] = ("found", 9, md5)           # another note count
        self.put(6, sha, 10, data, 409)
        data, sha, md5 = self.chart()
        ChartSource.search_answers[sha] = ("wrong_file", 10, md5)     # an answer about another file
        self.put(6, sha, 10, data, 503)
        data, sha, md5 = self.chart()
        ChartSource.search_answers[sha] = ("status", 503)             # BMS-IR does not know it, BMS Search is down
        self.put(6, sha, 10, data, 503)
        ChartSource.search_answers[sha] = ("found", 10, md5)          # nothing was remembered
        self.put(6, sha, 10, data, 200)

    def test_a_source_that_cannot_answer_is_not_remembered_or_charged(self):
        data, sha, md5 = self.chart()
        ChartSource.answers[md5] = ("status", 503)
        self.put(3, sha, 10, data, 503)
        ChartSource.answers[md5] = ("found", 10)
        self.put(3, sha, 10, data, 200)
        for kind in (("garbage",), ("status", 429), ("slow", 0)):
            data, sha, md5 = self.chart()
            ChartSource.answers[md5] = kind
            self.put(3, sha, 10, data, 503)
        # the four failed lookups were given back, so one more of the account's four lookups is still left
        data, sha, md5 = self.chart()
        ChartSource.answers[md5] = ("found", 10)
        self.put(3, sha, 10, data, 200)

    def test_operator_charts_and_the_daily_quota(self):
        sha = hashlib.sha256(self.operator_chart).hexdigest()
        self.assertEqual(self.put(4, sha, 10, self.operator_chart, 200)["source"], "operator")
        self.put(4, sha, 12, self.operator_chart, 409)
        self.assertEqual(self.lookups(hashlib.md5(self.operator_chart).hexdigest()), 0)
        for _ in range(4):
            data, sha, _ = self.chart()
            self.put(4, sha, 10, data, 404)
        data, sha, md5 = self.chart()
        self.put(4, sha, 10, data, 429)
        self.assertEqual(self.lookups(md5), 0)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8787)
    parser.add_argument("--stub-port", type=int, default=8788)
    args = parser.parse_args()
    InternetRankingTest.base = ChartRegistrationTest.base = f"http://127.0.0.1:{args.port}"
    ChartRegistrationTest.stub_port = args.stub_port
    unittest.main(argv=[__file__])
