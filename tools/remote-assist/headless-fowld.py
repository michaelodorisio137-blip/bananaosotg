#!/usr/bin/env python3
"""Pinned Fowl 26.8.0 daemon entrypoint without the unavailable curses module."""
import argparse
import re
from importlib.metadata import version
import fowl._proto as p
from twisted.internet.task import react
from twisted.internet.defer import ensureDeferred

a=argparse.ArgumentParser()
a.add_argument("--test-mailbox")
a.add_argument("--test-transit")
args=a.parse_args()
if version("fowl")!="26.8.0" or version("magic-wormhole")!="0.25.0":
    raise SystemExit("Unvalidated Fowl runtime")
mailbox=p.PUBLIC_MAILBOX_URL
if args.test_mailbox or args.test_transit:
    if not (re.fullmatch(r"ws://127\.0\.0\.1:[0-9]{1,5}/v1",args.test_mailbox or "") and
            re.fullmatch(r"tcp:127\.0\.0\.1:[0-9]{1,5}",args.test_transit or "")):
        raise SystemExit("Test relay must be local loopback only")
    mailbox=args.test_mailbox
    p.TRANSIT_RELAY=args.test_transit
    # For the local regression force both peers not to listen for direct TCP.
    # This exercises the transit relay instead of merely the mailbox. The
    # production run never changes this setting and prefers direct traffic.
    from fowl.api import _FowlCoop
    original=_FowlCoop.dilate
    async def relay_only(self,**kwargs):
        kwargs["no_listen"]=True
        return await original(self,**kwargs)
    _FowlCoop.dilate=relay_only
config=p._Config(relay_url=mailbox,appid="mikeos-assist/private-v1",code_length=5)
react(lambda reactor:ensureDeferred(p.forward(reactor,config)))
