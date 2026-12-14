#!/usr/bin/env python3
"""daphne-helper's command queue and generations (#100), on daphne-helper-test (a fake output whose open takes
DAPHNE_HELPER_TEST_OPEN_S; any path plays 3 s of a sine).

- a load, then another load at once: the first answers cancelled, the second plays
- a load, a load queued behind it, then a stop: both answer cancelled and nothing plays
- state is answered at once while a load waits in its slow open
- quit ends the helper

Usage: helper_queue.py <daphne-helper-test>
"""
import json
import os
import queue
import subprocess
import sys
import threading
import time

DC_OK, DC_ERR_CANCELLED = 0, -7


class Helper:
    def __init__(self, exe, open_s):
        env = dict(os.environ, DAPHNE_HELPER_TEST_OPEN_S=str(open_s))
        self.p = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=env, text=True, encoding="utf-8")
        self.lines = queue.Queue()
        self.replies = {}
        self.id = 0
        threading.Thread(target=self._read, daemon=True).start()
        hello = self.lines.get(timeout=10)
        assert hello.get("e") == "hello", hello

    def _read(self):
        for line in self.p.stdout:
            self.lines.put(json.loads(line))

    def send(self, cmd, **kw):
        self.id += 1
        kw.update(id=self.id, cmd=cmd)
        self.p.stdin.write(json.dumps(kw) + "\n")
        self.p.stdin.flush()
        return self.id

    def reply(self, rid, timeout=15):
        end = time.monotonic() + timeout
        while rid not in self.replies:
            m = self.lines.get(timeout=max(0.01, end - time.monotonic()))
            if "id" in m:
                self.replies[m["id"]] = m
        return self.replies[rid]

    def state(self):
        t0 = time.monotonic()
        r = self.reply(self.send("state"))
        return r["state"]["state"], time.monotonic() - t0

    def quit(self):
        self.reply(self.send("quit"))
        assert self.p.wait(timeout=10) == 0


def check(cond, what):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        check.failed = True


check.failed = False


def main(exe):
    # a later load replaces the one in its slow open
    h = Helper(exe, 1.0)
    a = h.send("load", path="a.test", settings={}, play=True)
    time.sleep(0.2)   # a is in its slow open
    st, took = h.state()
    check(st == "loading", "state while a load waits: " + st)
    check(took < 0.5, "state answered at once (%.3f s)" % took)
    b = h.send("load", path="b.test", settings={}, play=True)
    ra, rb = h.reply(a), h.reply(b)
    check(ra["code"] == DC_ERR_CANCELLED, "the first load is cancelled: %r" % ra)
    check(rb["code"] == DC_OK, "the later load plays: %r" % rb)
    check(h.state()[0] == "playing", "playing the later load")
    h.reply(h.send("stop"))
    check(h.state()[0] == "idle", "idle after the stop")

    # a stop cancels the load that runs and the one queued behind it
    a = h.send("load", path="a.test", settings={}, play=True)
    time.sleep(0.2)
    b = h.send("next", path="x.test")   # a command queued behind the load: runs after it
    c = h.send("load", path="c.test", settings={}, play=True)
    s = h.send("stop")
    ra, rc, rs = h.reply(a), h.reply(c), h.reply(s)
    check(ra["code"] == DC_ERR_CANCELLED, "the running load is cancelled by the stop: %r" % ra)
    check(rc["code"] == DC_ERR_CANCELLED, "the load queued behind it is cancelled by the stop: %r" % rc)
    check(rs["ok"], "the stop answers")
    check(h.reply(b)["ok"], "the other command still runs")
    check(h.state()[0] == "idle", "nothing plays after the stop")
    h.quit()
    return 1 if check.failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
