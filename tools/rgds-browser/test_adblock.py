#!/usr/bin/env python3
"""Actual WebKit smoke: allow one image and prevent a second request."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
from tempfile import TemporaryDirectory
from pathlib import Path
import base64, json, os, subprocess, sys
hits=[]
pixel=base64.b64decode('R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7')
class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        hits.append(self.path)
        if self.path=='/':
            data=b"""<!DOCTYPE html><html><head><title>Waiting</title></head>
            <body><h1>WebKit rendered content</h1><p>Actual browser ad request fixture</p>
            <script>
            let allowed=false,blocked=false;
            function done(){if(allowed&&blocked)document.title="Verified WebKit AdBlock";}
            let a=new Image(),b=new Image();
            a.onload=()=>{allowed=true;done();};
            b.onerror=()=>{blocked=true;done();};
            a.src="/allowed.gif";b.src="/ads-fixture.gif";
            document.body.appendChild(a);document.body.appendChild(b);
            </script></body></html>"""
            content='text/html'
        else: data=pixel;content='image/gif'
        self.send_response(200)
        self.send_header('Content-Type',content)
        self.send_header('Content-Length',str(len(data)))
        self.end_headers();self.wfile.write(data)
    def log_message(self,*a): pass

with TemporaryDirectory() as tmp:
    server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
    Thread(target=server.serve_forever,daemon=True).start()
    url=f"http://127.0.0.1:{server.server_port}/"
    filt=Path(tmp)/'filter.json'
    filt.write_text(json.dumps([{"trigger":{"url-filter":"^http://127\\.0\\.0\\.1:[0-9]+/ads-fixture\\.gif$"},"action":{"type":"block"}}]))
    proc=subprocess.run([sys.argv[1],"--smoke",url],env={**os.environ,"HOME":tmp,"RGDS_TEST_HOME":tmp,"RGDS_BROWSER_FILTER_FIXTURE":str(filt),"RGDS_BROWSER_EXPECT_TITLE":"Verified WebKit AdBlock"},timeout=110)
    server.shutdown()
    saved=list((Path(tmp)/"Downloads").glob("*"))
    assert len(saved)==1 and saved[0].read_bytes()==pixel and "/download" in hits,(saved,hits)
    assert not (Path(tmp)/"bookmarks.txt").read_text().strip()
    assert proc.returncode==0 and '/allowed.gif' in hits and '/ads-fixture.gif' not in hits,(proc.returncode,hits)
    print("PASS: WebKit itself blocked the ad image before any request; the allowed image loaded.")
