"""Self-hosted Soluthm Internet Ranking service (Python standard library only)."""

import argparse
from contextlib import closing
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
import re
import secrets
import sqlite3
import sys
from unicodedata import normalize


ROUTE = re.compile(r"/v1/leaderboard/([0-9a-f]{64})/([1-9][0-9]{0,6})")
BEARER = re.compile(r"Bearer ([0-9a-f]{64})")
SCHEMA = """
CREATE TABLE IF NOT EXISTS players (
    id INTEGER PRIMARY KEY,
    alias TEXT NOT NULL,
    alias_key TEXT NOT NULL UNIQUE,
    token_hash TEXT NOT NULL UNIQUE
);
CREATE TABLE IF NOT EXISTS scores (
    chart TEXT NOT NULL,
    notes INTEGER NOT NULL,
    player_id INTEGER NOT NULL REFERENCES players(id),
    ex_score INTEGER NOT NULL CHECK (ex_score BETWEEN 0 AND 2 * notes),
    accuracy_score INTEGER NOT NULL CHECK (accuracy_score BETWEEN 0 AND 1000000),
    PRIMARY KEY (chart, notes, player_id)
);
CREATE INDEX IF NOT EXISTS scores_rank ON scores(chart, notes, ex_score DESC, player_id);
"""


def connect(path):
    db = sqlite3.connect(path)
    db.row_factory = sqlite3.Row
    db.execute("PRAGMA foreign_keys = ON")
    return db


def digest(token):
    return sha256(token.encode("ascii")).hexdigest()


def issue_token(db, alias):
    alias = normalize("NFC", alias.strip())
    if not (1 <= len(alias) <= 24 and any(c.isalnum() for c in alias)
            and all(c.isalnum() or c in " _-" for c in alias)):
        raise ValueError("Use 1–24 characters: letters, digits, spaces, underscores or hyphens.")
    token = secrets.token_hex(32)
    db.execute("""
        INSERT INTO players (alias, alias_key, token_hash) VALUES (?, ?, ?)
        ON CONFLICT (alias_key) DO UPDATE SET token_hash = excluded.token_hash
    """, (alias, alias.casefold(), digest(token)))
    return token


def save_score(db, chart, notes, player_id, ex_score, accuracy_score):
    db.execute("""
        INSERT INTO scores (chart, notes, player_id, ex_score, accuracy_score)
        VALUES (?, ?, ?, ?, ?)
        ON CONFLICT (chart, notes, player_id) DO UPDATE SET
            ex_score = excluded.ex_score, accuracy_score = excluded.accuracy_score
        WHERE (excluded.ex_score, excluded.accuracy_score) > (scores.ex_score, scores.accuracy_score)
    """, (chart, notes, player_id, ex_score, accuracy_score))


def leaderboard(db, chart, notes, player_id):
    rows = db.execute("""
        WITH ranked AS (
            SELECT player_id, ex_score, accuracy_score,
                RANK() OVER (ORDER BY ex_score DESC) AS rank,
                ROW_NUMBER() OVER (ORDER BY ex_score DESC, player_id) AS position
            FROM scores WHERE chart = ? AND notes = ?
        )
        SELECT position, player_id, alias, rank, ex_score, accuracy_score
        FROM ranked JOIN players ON players.id = ranked.player_id
        WHERE position <= 20 OR player_id = ? ORDER BY position
    """, (chart, notes, player_id))
    top, own = [], None
    for row in rows:
        entry = {key: row[key] for key in ("alias", "rank", "ex_score", "accuracy_score")}
        if row["position"] <= 20:
            top.append(entry)
        if row["player_id"] == player_id:
            own = entry
    return {"top": top, "own": own}


class RankingHandler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def setup(self):
        self.request.settimeout(5)
        super().setup()

    def reply(self, status, payload):
        body = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def read_score(self, notes):
        if self.headers.get_content_type() != "application/json" or "Transfer-Encoding" in self.headers:
            raise ValueError
        lengths = self.headers.get_all("Content-Length", [])
        if len(lengths) != 1 or not re.fullmatch(r"[1-9][0-9]{0,2}", lengths[0]):
            raise ValueError
        data = json.loads(self.rfile.read(int(lengths[0])).decode("utf-8"))
        if not isinstance(data, dict):
            raise ValueError
        ex, accuracy = data.get("ex_score"), data.get("accuracy_score")
        if type(ex) is not int or type(accuracy) is not int or not (0 <= ex <= 2 * notes and 0 <= accuracy <= 1_000_000):
            raise ValueError
        return ex, accuracy

    def handle_ranking(self, submit):
        route = ROUTE.fullmatch(self.path)
        if route is None:
            self.reply(404, {"error": "unknown endpoint"})
            return
        chart, count = route.groups()
        notes = int(count)
        if notes > 1_000_000:
            self.reply(400, {"error": "invalid note count"})
            return
        auth = BEARER.fullmatch(self.headers.get("Authorization", ""))
        if auth is None:
            self.reply(401, {"error": "invalid participant token"})
            return
        try:
            score = self.read_score(notes) if submit else None
            with closing(connect(self.server.database)) as db, db:
                # Serialize writes with token rotation and keep the score and its rank in one snapshot.
                db.execute("BEGIN IMMEDIATE" if submit else "BEGIN")
                player = db.execute("SELECT id FROM players WHERE token_hash = ?", (digest(auth[1]),)).fetchone()
                if player is None:
                    self.reply(401, {"error": "invalid participant token"})
                    return
                player_id = player["id"]
                if score is not None:
                    save_score(db, chart, notes, player_id, *score)
                result = leaderboard(db, chart, notes, player_id)
        except (ValueError, RecursionError, TimeoutError):
            self.reply(400, {"error": "invalid score"})
            return
        except sqlite3.Error as error:
            print(f"IR database error: {error}", file=sys.stderr)
            self.reply(503, {"error": "ranking unavailable"})
            return
        self.reply(200, result)

    def do_GET(self):
        self.handle_ranking(False)

    def do_POST(self):
        self.handle_ranking(True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--database", default="soluthm-ir.sqlite3")
    commands = parser.add_subparsers(dest="command", required=True)
    serve = commands.add_parser("serve", help="Listen on 127.0.0.1 for a local HTTPS reverse proxy")
    serve.add_argument("--port", type=int, default=8765)
    player = commands.add_parser("issue-token", help="Create a participant or rotate an existing token")
    player.add_argument("alias")
    args = parser.parse_args()
    os.umask(0o077)
    try:
        with closing(connect(args.database)) as db, db:
            db.execute("PRAGMA journal_mode = WAL")
            db.executescript(SCHEMA)
            if args.command == "issue-token":
                token = issue_token(db, args.alias)
        if args.command == "issue-token":
            print(token)
            return
        with ThreadingHTTPServer(("127.0.0.1", args.port), RankingHandler) as server:
            server.database = args.database
            print(f"Soluthm IR listening on http://127.0.0.1:{server.server_port}", flush=True)
            server.serve_forever()
    except KeyboardInterrupt:
        pass
    except (ValueError, OSError, sqlite3.Error) as error:
        parser.exit(1, f"Soluthm IR: {error}\n")


if __name__ == "__main__":
    main()
