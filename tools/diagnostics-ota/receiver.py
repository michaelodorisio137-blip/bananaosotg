#!/usr/bin/env python3
"""Private diagnostics receiver; serve behind an HTTPS reverse proxy."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import hmac
import json
import os
from pathlib import Path
import sqlite3
import time
from diagnostics import MAX_BODY, sane_report, encoded, TOKEN

def make_handler(database, writer, reader):
    if not TOKEN.fullmatch(writer) or not TOKEN.fullmatch(reader) or writer == reader:
        raise ValueError("Require separate, securely generated upload and read credentials.")
    db = sqlite3.connect(database)
    db.execute("PRAGMA journal_mode=WAL")
    db.execute("CREATE TABLE IF NOT EXISTS reports(id TEXT PRIMARY KEY, received INTEGER, body BLOB)")
    db.commit()

    class API(BaseHTTPRequestHandler):
        def log_message(self, *_):
            # Don't include request paths, cookies, credentials or data.
            return
        def permitted(self, token):
            auth = self.headers.get("Authorization","").encode("utf-8")
            return hmac.compare_digest(auth, ("Bearer "+token).encode())
        def answer(self, code, payload=b""):
            self.send_response(code)
            self.send_header("Cache-Control", "no-store")
            if payload:
                self.send_header("Content-Type","application/json")
            self.send_header("Content-Length",str(len(payload)))
            self.end_headers()
            if payload:
                self.wfile.write(payload)
        def do_POST(self):
            if self.path != "/v1/report":
                return self.answer(404)
            if not self.permitted(writer):
                return self.answer(401)
            if self.headers.get("Content-Type") != "application/json" or self.headers.get("Transfer-Encoding"):
                return self.answer(415)
            try:
                n = int(self.headers.get("Content-Length","0"))
                if not 0 < n <= MAX_BODY:
                    return self.answer(413)
                self.connection.settimeout(5)
                doc = json.loads(self.rfile.read(n))
                if not sane_report(doc):
                    return self.answer(422)
            except (ValueError, TimeoutError, OverflowError):
                return self.answer(422)
            now = int(time.time())
            with db:
                db.execute("DELETE FROM reports WHERE received < ?", (now-7*86400,))
                changed = db.execute("INSERT OR IGNORE INTO reports VALUES(?,?,?)",
                                     (doc["id"], now, encoded(doc))).rowcount
                db.execute("""DELETE FROM reports WHERE id IN
                            (SELECT id FROM reports ORDER BY received DESC,rowid DESC LIMIT -1 OFFSET 2000)""")
            return self.answer(201 if changed else 204)
        def do_GET(self):
            if self.path == "/healthz":
                return self.answer(204)
            if self.path != "/v1/reports":
                return self.answer(404)
            if not self.permitted(reader):
                return self.answer(401)
            after = int(time.time())-7*86400
            docs = db.execute("SELECT body FROM reports WHERE received >= ? ORDER BY received DESC,rowid DESC LIMIT 40",
                              (after,))
            return self.answer(200,encoded([json.loads(row[0]) for row in docs]))
    return API

if __name__ == "__main__":
    os.umask(0o077)
    base = Path(os.environ.get("DATA_DIR","/data"))
    if not base.is_dir():
        raise SystemExit("A persistent data volume is required.")
    api = make_handler(base/"reports.db", os.environ["UPLOAD_TOKEN"], os.environ["READ_TOKEN"])
    HTTPServer(("0.0.0.0", int(os.environ.get("PORT","8080"))),api).serve_forever()
