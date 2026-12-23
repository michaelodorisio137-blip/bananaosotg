# Localhost-only test relay. Never installed in the firmware.
from twisted.application.service import MultiService
from twisted.internet.task import react
from twisted.internet.defer import Deferred
from wormhole_mailbox_server.server_tap import Options as MailboxOptions,makeService as mailbox
from wormhole_transit_relay.server_tap import Options as TransitOptions,makeService as transit
import sys

def run(reactor):
    m=MailboxOptions();m.parseOptions(["--port",f"tcp:{sys.argv[1]}:interface=127.0.0.1","--channel-db",sys.argv[3]])
    t=TransitOptions();t.parseOptions(["--port",f"tcp:{sys.argv[2]}:interface=127.0.0.1"])
    parent=MultiService();mailbox(m,reactor=reactor).setServiceParent(parent);transit(t,reactor=reactor).setServiceParent(parent)
    parent.startService()
    reactor.addSystemEventTrigger("before","shutdown",parent.stopService)
    return Deferred()
react(run)
