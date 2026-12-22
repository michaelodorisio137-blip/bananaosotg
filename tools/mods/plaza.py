#!/usr/bin/env python3
"""Staging client, not enabled in the shipping launcher without live API verification."""
import hashlib
import http.client
import json
import os
import re
import stat
from urllib.parse import urlencode, urlsplit

HOST = "romhackplaza.org"
JSON_LIMIT = 512 * 1024
PATCH_LIMIT = 32 * 1024 * 1024
ROM_LIMIT = 128 * 1024 * 1024

def read_key(path):
    try:
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        with os.fdopen(fd, "rb") as f:
            st = os.fstat(f.fileno())
            if not stat.S_ISREG(st.st_mode) or st.st_uid != os.geteuid() or st.st_mode & 0o077:
                raise ValueError("API key must be private (file permissions 0600)")
            raw = f.read(1025).rstrip(b"\n")
    except FileNotFoundError:
        raise ValueError("Add a Romhack Plaza API key with entries:read and entries:download scopes") from None
    if not re.fullmatch(rb"[\x21-\x7e]{1,1024}", raw):
        raise ValueError("Invalid Romhack Plaza API key")
    return raw.decode("ascii")

def identity(path):
    digest = hashlib.sha1(usedforsecurity=False)
    size = 0
    with open(path, "rb") as f:
        while block := f.read(65536):
            size += len(block)
            if size > ROM_LIMIT:
                raise ValueError("ROM too large for temporary patching")
            digest.update(block)
    if not size:
        raise ValueError("Empty ROM")
    return digest.hexdigest()

def request(key, target, cap):
    url = urlsplit(target)
    if (url.scheme, url.netloc) != ("https", HOST) or url.fragment:
        raise ValueError("Invalid Romhack Plaza URL")
    connection = http.client.HTTPSConnection(HOST, timeout=10)
    try:
        connection.request("GET", url.path + ("?" + url.query if url.query else ""),
                           headers={"Authorization": "Bearer " + key})
        response = connection.getresponse()
        if response.status in (401, 403):
            raise ValueError("Romhack Plaza rejected the API key or its scopes")
        if response.status != 200:
            raise ValueError(f"Romhack Plaza returned HTTP {response.status}")
        data = response.read(cap + 1)
        if len(data) > cap:
            raise ValueError("Romhack Plaza response exceeds size limit")
        return data
    finally:
        connection.close()

def api(key, route, request_fn=request):
    result = json.loads(request_fn(key, "https://" + HOST + "/api/v1/" + route, JSON_LIMIT))
    if not isinstance(result, dict) or result.get("ok") is not True or "data" not in result:
        raise ValueError("Unexpected Romhack Plaza response")
    return result["data"]

def exact_hash(details, digest):
    if not isinstance(details, dict) or not isinstance(details.get("hashes"), list):
        return False
    # Without file-specific source metadata, never assume which file goes
    # with which revision in a multi-revision entry.
    rows = details["hashes"]
    if not rows:
        return False
    for entry in rows:
        value = entry.get("sha1") if isinstance(entry, dict) else None
        if not isinstance(value, str) or not re.fullmatch(r"[0-9a-fA-F]{40}", value) or value.lower() != digest:
            return False
    return True

def matches(key, title, digest, request_fn=request):
    if not title.strip() or not re.fullmatch(r"[0-9a-f]{40}", digest):
        raise ValueError("Missing ROM identity")
    query = urlencode({"search": title.strip()[:120], "types[]": ["romhacks", "translations"],
                       "per_page": 16}, doseq=True)
    rows = api(key, "entries/search?" + query, request_fn)
    if not isinstance(rows, list):
        raise ValueError("Unexpected Romhack Plaza search results")
    matches_out = []
    seen = set()
    for row in rows[:16]:
        entry = row.get("id") if isinstance(row, dict) else None
        if type(entry) is not int or entry <= 0 or entry in seen:
            continue
        seen.add(entry)
        details = api(key, f"entries/{entry}", request_fn)
        if exact_hash(details, digest) and details.get("id") == entry:
            matches_out.append((entry, str(details.get("title", ""))[:120]))
    return matches_out

def fetch_verified(key, entry, uuid, digest, request_fn=request):
    if type(entry) is not int or entry <= 0 or not re.fullmatch(r"[0-9a-fA-F-]{36}", uuid):
        raise ValueError("Invalid patch selection")
    if not exact_hash(api(key, f"entries/{entry}", request_fn), digest):
        raise ValueError("Current ROM revision is not verified by the patch catalog")
    file = api(key, f"entries/{entry}/download/{uuid}", request_fn)
    if not isinstance(file, dict) or file.get("file_uuid") != uuid:
        raise ValueError("Unexpected Romhack Plaza download response")
    suffix = os.path.splitext(file.get("filename", ""))[1].lower()
    if suffix not in {".ips", ".bps", ".ups", ".xdelta", ".vcdiff"}:
        raise ValueError("Unsupported patch file")
    size = file.get("filesize")
    if type(size) is not int or not 0 < size <= PATCH_LIMIT:
        raise ValueError("Invalid patch file size")
    url = file.get("download")
    if not isinstance(url, str) or (urlsplit(url).scheme, urlsplit(url).netloc) != ("https", HOST):
        raise ValueError("Unexpected signed download host")
    data = request_fn(key, url, PATCH_LIMIT)
    signature = {".ips":b"PATCH", ".bps":b"BPS1", ".ups":b"UPS1",
                 ".xdelta":b"\xd6\xc3\xc4\x00", ".vcdiff":b"\xd6\xc3\xc4\x00"}[suffix]
    if len(data) != size or not data.startswith(signature):
        raise ValueError("Patch format or size mismatch")
    return suffix, data

def write_private(path, data):
    """Atomic replacement, private from creation. Caller supplies local path."""
    import tempfile
    dst = os.path.abspath(path)
    folder = os.path.dirname(dst)
    fd, stage = tempfile.mkstemp(prefix=".mikeos-", dir=folder)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.replace(stage, dst)
    finally:
        if os.path.exists(stage):
            os.unlink(stage)

def set_key(path, key):
    if not re.fullmatch(rb"[\x21-\x7e]{1,1024}", key):
        raise ValueError("Invalid Romhack Plaza API key")
    write_private(path, key)

def files(key, entry, digest, request_fn=request):
    if type(entry) is not int or entry<=0:
        raise ValueError("Invalid entry selection")
    if not exact_hash(api(key, f"entries/{entry}", request_fn), digest):
        raise ValueError("Current ROM revision is not verified by the patch catalog")
    rows=api(key, f"entries/{entry}/download", request_fn)
    if not isinstance(rows,list):
        raise ValueError("Unexpected Romhack Plaza file list")
    return [
        {"uuid": r["file_uuid"], "name": r["filename"][:120]}
        for r in rows[:16]
        if isinstance(r,dict) and isinstance(r.get("file_uuid"),str)
        and re.fullmatch(r"[0-9a-fA-F-]{36}", r["file_uuid"])
        and isinstance(r.get("filename"),str)
        and os.path.splitext(r["filename"])[1].lower() in {".ips",".bps",".ups",".xdelta",".vcdiff"}
    ]

def cached_verified(cache, key_fn, entry, uuid, digest, request_fn=request):
    if not re.fullmatch(r"[0-9a-f]{40}",digest) or type(entry) is not int or entry<=0 or not re.fullmatch(r"[0-9a-fA-F-]{36}",uuid):
        raise ValueError("Invalid patch identity")
    path=os.path.join(cache,f"{digest}-{entry}-{uuid}")
    try:
        fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
    except FileNotFoundError:
        ext,data=fetch_verified(key_fn(),entry,uuid,digest,request_fn)
        write_private(path, ext.encode("ascii")+b"\n"+data)
        return ext,data
    with os.fdopen(fd,"rb") as f:
        st=os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode) or st.st_uid!=os.geteuid() or st.st_mode&0o077 or st.st_size>PATCH_LIMIT+8:
            raise ValueError("Patch cache entry invalid")
        head=f.readline(8)
        data=f.read(PATCH_LIMIT+1)
        if not 0<len(data)<=PATCH_LIMIT or head not in {b".ips\n",b".bps\n",b".ups\n",b".xdelta\n",b".vcdiff\n"}:
            raise ValueError("Patch cache entry damaged")
        return head.strip().decode("ascii"),data
