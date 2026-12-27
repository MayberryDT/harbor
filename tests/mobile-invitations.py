"""Optional network check. Never print peer events, exception data or links."""
import importlib.util
import os
from pathlib import Path
import sys
import tempfile

spec = importlib.util.spec_from_file_location("peers", Path(__file__).with_name("group-admin-e2e.py"))
peers = importlib.util.module_from_spec(spec)
spec.loader.exec_module(peers)


def check(root):
    clients = []
    try:
        for name in ("one", "two", "three"):
            runtime = root / name
            runtime.mkdir(mode=0o700)
            os.environ["XDG_RUNTIME_DIR"] = str(runtime)
            clients.append(peers.Peer(Path(sys.argv[1]).resolve(), root, name))
        keys = [peers.start_identity(client) for client in clients]
        a, b, c = clients
        for index, (issuer, receiver, bearer, accept) in enumerate(
            ((a, b, True, True), (b, c, False, True), (c, a, False, False))
        ):
            print("Starting exchange", index + 1, flush=True)
            issue = dict(op="invite.create", kind="direct", replace=False, ttlSec=86400,
                         request="issue", accept=bearer)
            start = issuer.mark()
            issuer.send(issue)
            link = issuer.wait(peers.event_is("invite", request="issue"), 10, start)["url"]
            issuer.send(dict(issue, request="overwrite"))
            issuer.wait(peers.event_is("error", request="overwrite", code="busy"), 10, start)
            issuer.send(dict(op="invite.revoke", kind="direct", payload="stale", request="stale"))
            issuer.wait(peers.event_is("error", request="stale", code="invite_changed"), 10, start)
            other = receiver.mark()
            receiver.send(dict(op="invite.redeem", kind="direct", id="add", payload=link))
            added = receiver.wait(peers.event_is("invite.redeemed", request="add"), 10, other)
            assert added["key"] == keys[index]
            print("Local addition confirmed, waiting for relay", flush=True)
            key = keys[(index + 1) % 3]
            if not bearer:
                claim = issuer.wait(peers.event_is("request", kind="direct", key=key), 180, start)
                assert claim["safety"] == added["safety"]
                decision = dict(op="contact.decide", payload=link, key=key, accept=accept, id="decide")
                issuer.send(dict(decision, payload="stale", id="wrong"))
                issuer.wait(peers.event_is("contact.decided", request="wrong", ok=False), 10, start)
                issuer.send(decision)
                issuer.wait(peers.event_is("contact.decided", request="decide", ok=True), 10, start)
            issuer.wait(peers.event_is("invite", url="", op="clear"), 180, start)
            if not accept:
                assert not any(e.get("key") == key and e["event"] == "friend.info"
                               for e in issuer.events[start:])
                continue
            for sender, recipient, target, mark in ((issuer, receiver, key, start),
                                                     (receiver, issuer, keys[index], other)):
                friend = sender.wait(peers.event_is("friend.info", key=target, online=True), 180, mark)
                before = recipient.mark()
                sender.send(dict(op="msg.send", conversation=friend["id"], key=target,
                                 id=f"check-{index}-{sender.name}", text="fixture"))
                recipient.wait(peers.event_is("message", dir="in", text="fixture"), 180, before)
    finally:
        for client in clients:
            client.stop()


if __name__ == "__main__":
    try:
        with tempfile.TemporaryDirectory() as directory:
            check(Path(directory))
    except Exception as error:
        trace = error.__traceback__
        while trace.tb_next and trace.tb_next.tb_frame.f_code.co_filename == __file__:
            trace = trace.tb_next
        sys.exit(f"Exchange unconfirmed at line {trace.tb_lineno} ({type(error).__name__})")
    print("Mobile invitation exchanges passed")
