#!/usr/bin/env python3
import base64, json, pathlib, urllib.request, re, uuid, os, stat
ROOT = pathlib.Path("/data/banana/observe")
def upload():
    config = ROOT / "credentials.json"
    if config.stat().st_mode & 0o077:
        raise PermissionError("Credentials must be private (0600)")
    cfg = json.loads(config.read_text())
    repo = cfg["repository"]
    if not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo):
        raise ValueError("Invalid repository")
    headers = {"Authorization": "Bearer " + cfg["token"], "Accept": "application/vnd.github+json", "User-Agent": "AzeezOS-Observe"}
    endpoint = "https://api.github.com/repos/" + repo
    with urllib.request.urlopen(urllib.request.Request(endpoint, headers=headers), timeout=15) as response:
        if json.load(response).get("private") is not True:
            raise PermissionError("Diagnostic destination must be private")
    data = (ROOT / "latest.json").read_bytes()
    if len(data) > 1048576:
        raise ValueError("Snapshot too large")
    capture = uuid.uuid4().hex
    body = json.dumps({"message": "Observe snapshot " + capture, "content": base64.b64encode(data).decode("ascii")}).encode()
    req = urllib.request.Request(endpoint + "/contents/snapshots/" + capture + ".json", data=body, headers={**headers, "Content-Type": "application/json"}, method="PUT")
    with urllib.request.urlopen(req, timeout=30) as response:
        if response.status != 201:
            raise RuntimeError("Upload not confirmed")
    print("Uploaded " + capture)
if __name__ == "__main__":
    upload()
