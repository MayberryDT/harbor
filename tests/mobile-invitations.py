"""Optional network check. Never print peer events, exception data or links."""
import importlib.util
import os
from pathlib import Path
import sys
import tempfile

spec = importlib.util.spec_from_file_location("peers", Path(__file__).with_name("group-admin-e2e.py"))
peers = importlib.util.module_from_spec(spec)
spec.loader.exec_module(peers)


def single_friend(client, key):
    start = client.mark()
    client.send(dict(op="status", id="projection"))
    snapshot = client.wait(peers.event_is("snapshot", request="projection"), 10, start)
    start = client.events.index(snapshot, start) + 1
    end = client.wait(peers.event_is("friend.list.end"), 10, start)
    rows = [e for e in client.events[start:] if e.get("event") == "friend.info"
            and e.get("generation") == end["generation"]]
    assert len(rows) == 1 and rows[0]["key"] == key
    return rows[0]


def retry_after_decline(root):
    clients = []

    def launch(name):
        runtime = root / name
        runtime.mkdir(mode=0o700, exist_ok=True)
        os.environ["XDG_RUNTIME_DIR"] = str(runtime)
        client = peers.Peer(Path(sys.argv[1]).resolve(), root, name)
        clients.append(client)
        return client, peers.start_identity(client)

    try:
        a, ka = launch("issuer")
        b, kb = launch("receiver")
        issue = dict(op="invite.create", kind="direct", replace=False, ttlSec=86400,
                     request="approval", accept=False)
        for attempt in ("decline", "retry"):
            start = a.mark()
            a.send(issue)
            link = a.wait(peers.event_is("invite", request="approval"), 10, start)["url"]
            add = dict(op="invite.redeem", kind="direct", id=attempt, payload=link)
            if attempt == "retry":
                assert link != old
                before = b.mark()
                address, query = link.split("?", 1)
                damaged = address[:-1] + ("a" if address[-1] != "a" else "b") + "?" + query
                b.send(dict(add, id="damaged", payload=damaged))
                b.wait(peers.event_is("error", request="damaged", code="invite_rejected"), 10, before)
                b.send(dict(add, id="same", payload=old))
                b.wait(peers.event_is("invite.existing", request="same", key=ka), 10, before)
                changed = link[:-1] + ("a" if link[-1] != "a" else "b")
                b.send(dict(add, id="changed", payload=changed))
                b.wait(peers.event_is("error", request="changed", code="safety_key_changed"), 10, before)
            before = b.mark()
            b.send(add)
            result = b.wait(lambda e: e.get("request") == attempt, 10, before)
            if result["event"] == "invite.existing":
                print("Duplicate returned, checking for a new claim", flush=True)
            claim = a.wait(peers.event_is("request", kind="direct", key=kb), 180, start)
            assert result["event"] == "invite.redeemed" and result["key"] == ka
            assert result["safety"] == claim["safety"]
            decision = dict(op="contact.decide", key=kb, payload=link, id=attempt,
                            accept=attempt == "retry")
            if attempt == "retry":
                a.send(dict(decision, payload=old, id="stale"))
                a.wait(peers.event_is("contact.decided", request="stale", ok=False), 10, start)
            a.send(decision)
            a.wait(peers.event_is("contact.decided", request=attempt, ok=True), 10, start)
            if attempt == "decline":
                assert not any(e.get("event") == "friend.info" for e in a.events[start:])
                old = link
                b.stop()
                b, restored = launch("receiver")
                assert restored == kb and not single_friend(b, ka)["online"]
                print("Declined, restarted with one offline contact", flush=True)
            else:
                print("Fresh claim matched, stale decision rejected, approved", flush=True)

        for sender, receiver, key, mark in ((a, b, kb, start), (b, a, ka, before)):
            sender.wait(peers.event_is("friend.info", key=key, online=True), 180, mark)
            print("Confirmed online, checking delivery", flush=True)
            friend = single_friend(sender, key)
            cursor = receiver.mark()
            sender.send(dict(op="msg.send", conversation=friend["id"], key=key,
                             id="after-retry", text="fixture"))
            receiver.wait(peers.event_is("message", dir="in", text="fixture"), 180, cursor)
        # An established offline contact must ignore even a different live token.
        start = a.mark()
        a.send(issue)
        duplicate = a.wait(peers.event_is("invite", request="approval"), 10, start)["url"]
        a.stop()
        b.stop()
        b, restored = launch("receiver")
        assert restored == kb and not single_friend(b, ka)["online"]
        before = b.mark()
        b.send(dict(add, id="offline", payload=duplicate))
        b.wait(peers.event_is("invite.existing", request="offline", key=ka), 10, before)
        single_friend(b, ka)
        print("Two-way messages and established offline duplicate passed", flush=True)
    finally:
        for client in clients:
            client.stop()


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
            retry_after_decline(Path(directory))
            check(Path(directory))
    except Exception as error:
        trace = error.__traceback__
        while trace.tb_next and trace.tb_next.tb_frame.f_code.co_filename == __file__:
            trace = trace.tb_next
        sys.exit(f"Exchange unconfirmed at line {trace.tb_lineno} ({type(error).__name__})")
    print("Mobile invitation exchanges passed")
