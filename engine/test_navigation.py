"""Linux integration tests. Run python3 engine/test_navigation.py /path/to/vela-tab."""

import base64
import io
import json
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from PIL import Image


TIMEOUT = 15
RESIZED = (640, 400)
RED = (255, 0, 0)
BLUE = (0, 0, 255)
GREEN = (0, 255, 0)
PAGES = {
    "/geometry": b'<!doctype html><style>body{background:red}'
                 b'@media(max-width:600px){body{background:blue}}</style>',
    "/branch": b'''<!doctype html><style>
body{margin:0}section{height:100vh}a,button{position:fixed;inset:0 auto 0 0;width:180px}
button{inset:0 auto 0 180px;background:transparent;border:0}
</style><section style="background:red"></section><section style="background:lime"></section>
<section id="blue" style="background:blue"></section><a href="#blue"></a>
<button onclick="history.pushState(1, '', '/pushed');window.scrollTo(0, innerHeight)"></button>''',
    "/nested": b'''<!doctype html><style>
body{margin:0}section{height:100vh}button{position:fixed;inset:0;background:transparent;border:0}
</style><section style="background:red"></section><section style="background:lime"></section>
<section style="background:blue"></section><button onclick="advance()"></button>
<script>
window.onload = () => scrollTo(0, innerHeight);
function advance(){
  history.pushState(1, '', '/second');
  scrollTo(0, innerHeight*2);
  addEventListener('popstate', () => {
    if(location.search === '?manual') history.scrollRestoration = 'manual';
    if(location.search) history.replaceState(2, '', '/third');
    else history.pushState(2, '', '/third');
    scrollTo(0, 0);
  }, {once:true});
}
</script>''',
    "/mode": b'''<!doctype html><style>
body{margin:0}section{height:100vh}button{position:fixed;inset:0;background:transparent;border:0}
</style><section style="background:red"></section><section style="background:lime"></section>
<section style="background:blue"></section><button onclick="advance()"></button>
<script>
function advance(){
  if(history.scrollRestoration !== 'auto') return;
  history.scrollRestoration = 'manual';
  history.pushState(1, '', '/next');
  if(history.scrollRestoration !== 'manual') return;
  history.replaceState(2, '', '/next');
  if(history.scrollRestoration !== 'manual') return;
  history.scrollRestoration = 'auto';
  scrollTo(0, innerHeight*2);
}
onpopstate = () => {
  if(history.scrollRestoration === 'manual') scrollTo(0, innerHeight);
};
</script>''',
    "/rebuild": b'''<!doctype html><style>
body{margin:0;background:red}section{height:100vh;background:lime;margin-top:100vh}
button{position:fixed;inset:0;background:transparent;border:0}
</style><section></section><button onclick="collapsePage()"></button>
<script>
const section = document.querySelector('section');
window.onload = () => scrollTo(0, innerHeight);
function collapsePage(){
  history.pushState({short:true}, '', '/short');
  section.hidden = true;
  document.body.style.background = 'blue';
}
onpopstate = e => {
  section.hidden = !!e.state;
  document.body.style.background = e.state ? 'blue' : 'red';
};
</script>''',
    "/anchors": b'<!doctype html><style>body{margin:0}section{height:100vh}'
                b'a{position:fixed;inset:0}</style><section style="background:red">'
                b'<a href="#blue">Jump</a></section><section id="blue" style="background:blue"></section>',
    "/offset": b'<!doctype html><style>body{margin:0}section{height:100vh}'
               b'a{position:fixed;inset:0}</style><section style="background:red">'
               b'<a href="#blue">Jump</a></section><section style="background:lime"></section>'
               b'<section id="blue" style="background:blue"></section>'
               b'<script>window.onload=()=>window.scrollTo(0, window.innerHeight)</script>',
    "/repeat": b'''<!doctype html><style>
body{margin:0}section{height:100vh}button{position:fixed;inset:0;background:transparent;border:0}
</style><section style="background:red"></section><section style="background:lime"></section>
<section style="background:blue"></section><button onclick="advance()"></button>
<script>
let index=0;
function advance(){
  history.pushState({index: ++index}, '', location.href);
  window.scrollTo(0, innerHeight*index);
}
</script>''',
    "/a": b'<!doctype html><body style="background:red">'
          b'<a href="/b" style="position:fixed;inset:0">Open B</a>',
    "/b": b'<!doctype html><body style="background:blue">',
    "/stop": b'<!doctype html><body style="background:blue"><script>window.stop()</script>',
    "/via": b'<!doctype html><body style="background:red">'
            b'<a href="/redirect" style="position:fixed;inset:0">Redirect</a>',
    "/spa": b'<!doctype html><body style="background:red">'
            b'<a href="/204" style="position:fixed;inset:0">Empty</a>'
            b'<button style="position:fixed;left:200px;top:50px;width:120px;height:100px" '
            b'onclick="history.pushState(null, null, `/route`);document.body.style.background=`blue`">Go</button>',
    "/link204": b'<!doctype html><body style="background:red">'
                b'<a href="/204" style="position:fixed;inset:0">No Content</a>',
    "/link205": b'<!doctype html><body style="background:red">'
                b'<a href="/205" style="position:fixed;inset:0">Reset Content</a>',
    "/parent": b"""<!doctype html><body onload="document.body.style.background='red'">"""
               b'<iframe src="/child" width="200" height="200"></iframe>',
    "/child": b'<!doctype html><a href="/next" style="position:fixed;inset:0">Next</a>',
    "/next": b'<!doctype html><script>parent.document.body.style.background="blue"</script>',
    "/reload": b'<!doctype html><body style="background:red">'
               b'<button style="width:180px;height:180px" onclick="location.reload()">Reload</button>',
}


class FixtureServer(ThreadingHTTPServer):
    reload_status: int | None = None
    reload_checkpoint: threading.Event
    hold_reload = False
    send_headers_early = False
    requested: threading.Event
    release: threading.Event


class Pages(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        assert isinstance(self.server, FixtureServer)
        if self.path == "/redirect":
            self.send_response(302)
            self.send_header("Location", "/b")
            self.end_headers()
            return
        if self.path == "/reload" and self.server.requested.is_set() and self.server.reload_status:
            self.send_response(self.server.reload_status)
            self.send_header("Content-Length", "0")
            self.end_headers()
            self.server.reload_checkpoint.set()
            return
        if self.path in ("/204", "/205"):
            self.send_response(int(self.path[1:]))
            self.send_header("Content-Length", "0")
            self.end_headers()
            self.server.requested.set()
            return
        path = self.path.partition('?')[0]
        if path not in PAGES:
            self.send_error(404)
            return
        body = PAGES[path]
        if self.path == "/reload":
            if self.server.requested.is_set():
                body = PAGES["/b"]
            self.server.requested.set()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        hold = self.path == "/b" or (self.path == "/reload" and self.server.hold_reload)
        early = hold and self.server.send_headers_early
        if early:
            self.end_headers()
        if hold:
            if self.path == "/b":
                self.server.requested.set()
            else:
                self.server.reload_checkpoint.set()
            if not self.server.release.wait(2 * TIMEOUT):
                return
        if not early:
            self.end_headers()
        self.wfile.write(body)


class Navigation(unittest.TestCase):
    def setUp(self):
        self.server = FixtureServer(("127.0.0.1", 0), Pages)
        self.server.requested = threading.Event()
        self.server.release = threading.Event()
        self.origin = f"http://127.0.0.1:{self.server.server_port}"
        thread = threading.Thread(target=self.server.serve_forever, args=(0.05,), daemon=True)
        thread.start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(thread.join, 2)
        self.addCleanup(self.server.shutdown)

        profile = tempfile.TemporaryDirectory(prefix="vela-navigation-")
        self.addCleanup(profile.cleanup)
        env = dict(PATH="/usr/bin:/bin", HOME=profile.name, TMPDIR=profile.name,
                   XDG_RUNTIME_DIR=profile.name, LIBGL_ALWAYS_SOFTWARE="1")
        for key in ("CONFIG_HOME", "CACHE_HOME", "DATA_HOME", "STATE_HOME"):
            env["XDG_" + key] = os.path.join(profile.name, key)
        self.tab = subprocess.Popen(
            [self.binary], cwd=profile.name, env=env,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0,
        )
        self.addCleanup(self.stop_tab)
        self.addCleanup(self.server.release.set)
        self.buffer = bytearray()
        self.send("load", nav_id=1, url=self.origin + "/a")
        self.expect_navigation(1, "/a", RED)

    def stop_tab(self):
        try:
            if self.tab.poll() is None:
                self.send("close")
            self.tab.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.tab.kill()
            self.tab.wait(timeout=3)
            self.fail("vela-tab did not stop after close")
        finally:
            self.tab.stdin.close()
            self.tab.stdout.close()
        self.assertEqual(self.tab.returncode, 0)

    def send(self, cmd, **fields):
        self.tab.stdin.write((json.dumps(dict(cmd=cmd, **fields)) + "\n").encode())

    def events_until(self, deadline):
        # Read raw chunks so neither a partial line nor Python's read-ahead
        # can defeat the deadline or hide a frame already in the pipe.
        while time.monotonic() < deadline:
            end = self.buffer.find(b"\n")
            if end < 0:
                remaining = max(0, deadline - time.monotonic())
                if not select.select([self.tab.stdout], [], [], remaining)[0]:
                    return
                chunk = os.read(self.tab.stdout.fileno(), 65536)
                if not chunk:
                    self.fail(f"unexpected EOF from vela-tab (exit {self.tab.poll()})")
                self.buffer.extend(chunk)
                continue
            event = json.loads(self.buffer[:end])
            del self.buffer[:end + 1]
            if event["event"] == "error":
                self.fail(event["message"])
            yield event

    def frame_center(self, event):
        raw = base64.b64decode(event["png"], validate=True)
        with Image.open(io.BytesIO(raw), formats=["PNG"]) as image:
            pixel = image.convert("RGBA").getpixel((image.width // 2, image.height // 2))
            return image.size, pixel

    def check_pixels(self, event, color, context, size=None):
        actual_size, pixel = self.frame_center(event)
        if size:
            self.assertEqual(actual_size, size, context)
        if color == BLUE and pixel[:3] == RED:
            self.fail(f"{context}: stale red A pixels on B, nav_id={event['nav_id']}")
        self.assertEqual(pixel, (*color, 255), context)

    def expect_navigation(self, nav_id, path, color, *, history=None, size=None):
        url = None
        flags = None
        for event in self.events_until(time.monotonic() + TIMEOUT):
            if event["nav_id"] != nav_id:
                continue  # Repaints from the previous command can still be queued.
            if event["event"] == "history":
                flags = (event["can_go_back"], event["can_go_forward"])
            elif event["event"] == "state":
                url = event["url"]
            elif event["event"] == "frame":
                self.assertEqual(url, self.origin + path)
                self.assertEqual(flags, history)
                self.check_pixels(event, color, f"nav_id={nav_id} {path}", size)
                return
        self.fail(f"no fresh frame for nav_id={nav_id} {path}, url={url}, history={flags}")

    def resize_during_request(self):
        self.assertTrue(self.server.requested.wait(TIMEOUT), "B was never requested")
        self.send("resize", width=RESIZED[0], height=RESIZED[1])

    def check_no_content_link(self, status):
        path = f"/link{status}"
        self.send("load", nav_id=2, url=self.origin + path)
        self.expect_navigation(2, path, RED)
        self.send("click", x=100, y=100)
        self.assertTrue(self.server.requested.wait(TIMEOUT), f"no HTTP {status} response")
        self.send("resize", width=RESIZED[0], height=RESIZED[1])
        for event in self.events_until(time.monotonic() + TIMEOUT):
            if event["event"] == "frame" and event["nav_id"] == 2:
                size, pixel = self.frame_center(event)
                if size == RESIZED:
                    self.assertEqual(pixel, (*RED, 255))
                    return
        self.fail(f"previous page did not repaint after HTTP {status}")

    def test_link_204(self):
        self.check_no_content_link(204)

    def test_link_205(self):
        self.check_no_content_link(205)

    def expect_parent_color(self, color, context, *, nav_id=2):
        for event in self.events_until(time.monotonic() + TIMEOUT):
            if event["event"] == "frame" and event["nav_id"] == nav_id:
                if self.frame_center(event)[1] == (*color, 255):
                    return
        self.fail(context)

    def test_iframe_link_after_parent_load(self):
        self.send("load", nav_id=2, url=self.origin + "/parent")
        # Only the parent's load handler paints red. The child occupies the
        # upper left corner, so the center always samples the parent.
        self.expect_parent_color(RED, "parent load handler did not paint red")
        self.send("click", x=100, y=100)
        self.expect_parent_color(BLUE, "parent did not repaint blue after iframe link navigation")

    def check_no_content_reload(self, status):
        self.server.reload_status = status
        self.server.reload_checkpoint = threading.Event()
        self.send("load", nav_id=2, url=self.origin + "/reload")
        self.expect_navigation(2, "/reload", RED)
        self.send("reload", nav_id=3)
        self.assertTrue(self.server.reload_checkpoint.wait(TIMEOUT))
        self.expect_navigation(3, "/reload", RED)
        self.server.reload_status = None
        self.send("reload", nav_id=4)
        self.expect_navigation(4, "/reload", BLUE)

    def check_slow_reload(self, *, headers_sent):
        self.send("load", nav_id=2, url=self.origin + "/reload")
        self.expect_navigation(2, "/reload", RED)
        self.server.hold_reload = True
        self.server.reload_checkpoint = threading.Event()
        self.server.send_headers_early = headers_sent
        self.send("reload", nav_id=3)
        self.assertTrue(self.server.reload_checkpoint.wait(TIMEOUT), "reload did not reach server")
        self.send("resize", width=RESIZED[0], height=RESIZED[1])
        # This is a bounded server-side hold, not a client acknowledgement.
        # Only queued red repaints from the previously displayed page are valid.
        for event in self.events_until(time.monotonic() + 1):
            if event["event"] == "frame":
                self.assertEqual(event["nav_id"], 2, "premature reload frame")
                self.check_pixels(event, RED, "unexpected pixels during reload")
        self.server.release.set()
        self.expect_navigation(3, "/reload", BLUE, size=RESIZED)

    def test_resize_first_pixels(self):
        self.send("load", nav_id=2, url=self.origin + "/geometry")
        self.expect_navigation(2, "/geometry", RED)
        for width, color in ((480, BLUE), (800, RED), (500, BLUE), (740, RED)):
            self.send("resize", width=width, height=440)
            for event in self.events_until(time.monotonic() + TIMEOUT):
                if event["event"] == "frame" and self.frame_center(event)[0] == (width, 440):
                    self.check_pixels(event, color, f"first frame at {width}px")
                    break
            else:
                self.fail(f"no frame at {width}px")

    def test_reload_during_resize_stream(self):
        self.send("load", nav_id=2, url=self.origin + "/reload")
        self.expect_navigation(2, "/reload", RED)
        self.server.hold_reload = True
        self.server.reload_checkpoint = threading.Event()
        self.send("reload", nav_id=3)
        self.assertTrue(self.server.reload_checkpoint.wait(TIMEOUT))
        self.send("resize", width=700, height=440)
        self.server.release.set()
        # Do not stop resizing to let the navigation finish. The helper must
        # publish the new document even if the latest size keeps changing.
        deadline = time.monotonic() + 4
        width = 700
        while time.monotonic() < deadline:
            width = 1401 - width
            self.send("resize", width=width, height=440)
            for event in self.events_until(time.monotonic() + 0.005):
                if event["event"] == "frame" and event["nav_id"] == 3:
                    self.check_pixels(event, BLUE, "reload during continuous resize")
                    self.send("resize", width=720, height=440)
                    for final in self.events_until(time.monotonic() + TIMEOUT):
                        if final["event"] == "frame" and self.frame_center(final)[0] == (720, 440):
                            self.assertEqual(final["nav_id"], 3)
                            self.check_pixels(final, BLUE, "final resize after reload")
                            return
                    self.fail("lost final resize after reload")
        self.fail("resize stream starved the reload frame")

    def test_resize_burst(self):
        self.send("load", nav_id=2, url=self.origin + "/geometry")
        self.expect_navigation(2, "/geometry", RED)
        # Span multiple command batches. Intermediate sizes may be skipped.
        for i in range(130):
            self.send("resize", width=(450 if i % 2 else 700) + i, height=440)
        for event in self.events_until(time.monotonic() + TIMEOUT):
            if event["event"] != "frame":
                continue
            (width, height), pixel = self.frame_center(event)
            self.assertEqual(event["nav_id"], 2)
            self.assertEqual(pixel, (*(BLUE if width <= 600 else RED), 255), width)
            if (width, height) == (579, 440):
                break
        else:
            self.fail("resize burst did not reach its last size")
        self.send("reload", nav_id=3)
        self.expect_navigation(3, "/geometry", BLUE, size=(579, 440))

    def test_slow_reload_headers(self):
        self.check_slow_reload(headers_sent=False)

    def test_slow_reload_body(self):
        self.check_slow_reload(headers_sent=True)

    def test_reload_204(self):
        self.check_no_content_reload(204)

    def test_reload_205(self):
        self.check_no_content_reload(205)

    def test_same_url_script_reload(self):
        self.send("load", nav_id=2, url=self.origin + "/reload")
        self.expect_navigation(2, "/reload", RED)
        self.send("click", x=100, y=100)
        notified = False
        for event in self.events_until(time.monotonic() + TIMEOUT):
            if event["event"] == "navigation":
                self.assertEqual(event["nav_id"], 2)
                notified = True
            elif event["event"] == "frame":
                # Queued red repaints still belong to the displayed page.
                _, pixel = self.frame_center(event)
                if pixel == (*RED, 255):
                    continue
                self.assertTrue(notified, "replacement frame preceded navigation event")
                self.assertEqual(event["nav_id"], 2)
                self.assertEqual(pixel, (*BLUE, 255), "first replacement frame after JS reload")
                return
        self.fail("no replacement frame after JS reload")

    def test_history_api_after_no_content(self):
        self.send("load", nav_id=2, url=self.origin + "/spa")
        self.expect_navigation(2, "/spa", RED)
        self.send("click", x=100, y=100)
        self.assertTrue(self.server.requested.wait(TIMEOUT))
        self.send("click", x=250, y=100)
        self.expect_parent_color(BLUE, "pushState after 204 did not repaint")

    def test_stopped_document(self):
        self.send("load", nav_id=2, url=self.origin + "/stop")
        self.expect_navigation(2, "/stop", BLUE)
        self.send("back", nav_id=3)
        self.expect_navigation(3, "/a", RED)

    def test_link_redirect(self):
        self.send("load", nav_id=2, url=self.origin + "/via")
        self.expect_navigation(2, "/via", RED)
        self.check_link_first_frame()

    def test_delayed_redirect(self):
        self.send("load", nav_id=2, url=self.origin + "/redirect")
        self.resize_during_request()
        for event in self.events_until(time.monotonic() + 0.5):
            if event["event"] == "frame" and event["nav_id"] == 2:
                self.fail("redirect returned the old document before B responded")
        self.server.release.set()
        self.expect_navigation(2, "/b", BLUE, size=RESIZED)

    def test_popstate_rebuild_before_scroll(self):
        self.send('load', nav_id=2, url=self.origin + '/rebuild')
        self.expect_parent_color(GREEN, 'initial document did not scroll')
        self.send('click', x=100, y=100)
        self.expect_parent_color(BLUE, 'short document did not appear')
        self.send('back', nav_id=3)
        self.expect_navigation(3, '/rebuild', GREEN)
        self.send('forward', nav_id=4)
        self.expect_navigation(4, '/short', BLUE)

    def test_anchor_link(self):
        self.send("load", nav_id=2, url=self.origin + "/anchors")
        self.expect_navigation(2, "/anchors", RED)
        self.send("click", x=100, y=100)
        self.expect_parent_color(BLUE, "fragment did not scroll into view")
        self.send("back", nav_id=3)
        self.expect_navigation(3, "/anchors", RED)
        self.send("forward", nav_id=4)
        self.expect_navigation(4, "/anchors#blue", BLUE)

    def test_offset_before_anchor(self):
        self.send("load", nav_id=2, url=self.origin + "/offset")
        self.expect_parent_color(GREEN, "scrollTo did not reach nonzero start")
        self.send("click", x=100, y=100)
        self.expect_parent_color(BLUE, "fragment jump did not reach blue")
        self.send("back", nav_id=3)
        self.expect_navigation(3, "/offset", GREEN)
        self.send("forward", nav_id=4)
        self.expect_navigation(4, "/offset#blue", BLUE)

    def test_scroll_restoration_mode_per_entry(self):
        self.send('load', nav_id=2, url=self.origin + '/mode')
        self.expect_navigation(2, '/mode', RED)
        self.send('click', x=100, y=100)
        self.expect_parent_color(BLUE, 'missing default or inherited restoration mode')
        self.send('back', nav_id=3)
        self.expect_navigation(3, '/mode', GREEN)
        self.send('forward', nav_id=4)
        self.expect_navigation(4, '/next', BLUE)

    def test_fragment_branch_after_back(self):
        self.send('load', nav_id=2, url=self.origin + '/branch')
        self.expect_navigation(2, '/branch', RED)
        self.send('click', x=100, y=100)
        self.expect_parent_color(BLUE, 'anchor did not scroll')
        self.send('back', nav_id=3)
        self.expect_navigation(3, '/branch', RED)
        self.send('click', x=250, y=100)
        self.expect_parent_color(GREEN, 'new branch did not scroll', nav_id=3)
        self.send('back', nav_id=4)
        self.expect_navigation(4, '/branch', RED)
        self.send('forward', nav_id=5)
        self.expect_navigation(5, '/pushed', GREEN)

    def check_popstate_edit(self, query, expected):
        self.send('load', nav_id=2, url=self.origin + '/nested' + query)
        self.expect_parent_color(GREEN, 'initial offset missing')
        self.send('click', x=100, y=100)
        self.expect_parent_color(BLUE, 'second entry missing')
        self.send('back', nav_id=3)
        self.expect_navigation(3, '/third', expected)

    def test_push_during_popstate(self):
        self.check_popstate_edit('', RED)

    def test_replace_during_popstate(self):
        self.check_popstate_edit('?replace', GREEN)

    def test_manual_during_popstate(self):
        self.check_popstate_edit('?manual', RED)

    def test_identical_urls(self):
        self.send('load', nav_id=2, url=self.origin + '/repeat')
        self.expect_navigation(2, '/repeat', RED)
        for color in (GREEN, BLUE):
            self.send('click', x=100, y=100)
            self.expect_parent_color(color, 'pushState did not reach expected offset')
        for i, (direction, color) in enumerate((('back', GREEN), ('back', RED),
                                                ('forward', GREEN), ('forward', BLUE)), 3):
            self.send(direction, nav_id=i)
            self.expect_navigation(i, '/repeat', color)

    def test_host_fragment(self):
        self.send("load", nav_id=2, url=self.origin + "/a#section")
        self.expect_navigation(2, "/a#section", RED)
        self.send("back", nav_id=3)
        self.expect_navigation(3, "/a", RED)
        self.send("forward", nav_id=4)
        self.expect_navigation(4, "/a#section", RED)

    def test_host_no_content(self):
        for nav_id, status in enumerate((204, 205), 2):
            self.server.requested.clear()
            self.send("load", nav_id=nav_id, url=f"{self.origin}/{status}")
            self.expect_navigation(nav_id, "/a", RED)
            self.assertTrue(self.server.requested.is_set())

    def test_host_navigation(self):
        self.send("load", nav_id=2, url=self.origin + "/b")
        self.resize_during_request()
        for event in self.events_until(time.monotonic() + 1):
            if event["event"] == "frame" and event["nav_id"] == 2:
                self.fail("premature nav_id=2 frame while B was blocked")
        self.server.release.set()
        self.expect_navigation(2, "/b", BLUE, size=RESIZED)

        self.send("back", nav_id=3)
        self.expect_navigation(3, "/a", RED)
        self.send("back", nav_id=4)
        self.expect_navigation(4, "/a", RED, history=(False, True))
        self.send("forward", nav_id=5)
        self.expect_navigation(5, "/b", BLUE)
        self.send("forward", nav_id=6)
        self.expect_navigation(6, "/b", BLUE, history=(True, False))

        self.server.requested.clear()
        self.send("reload", nav_id=7)
        self.expect_navigation(7, "/b", BLUE)
        self.assertTrue(self.server.requested.is_set(), "reload did not request B")

    def test_back_during_link(self):
        self.server.send_headers_early = True
        self.send("click", x=100, y=100)
        self.resize_during_request()
        self.send("back", nav_id=2)
        for event in self.events_until(time.monotonic() + 0.5):
            if event.get("nav_id") == 2:
                self.fail("Back ran before the link finished loading")
        self.server.release.set()
        self.expect_navigation(2, "/a", RED, size=RESIZED)

    def test_link_first_frame(self):
        self.check_link_first_frame()

    def check_link_first_frame(self):
        self.server.send_headers_early = True
        self.send("click", x=100, y=100)
        self.resize_during_request()
        # A page-initiated navigation can retain A's nav_id. Keep every
        # event in wire order across the release, including queued states.
        changed = False
        for phase in ("blocked", "released"):
            if phase == "released":
                self.server.release.set()
            deadline = time.monotonic() + (1 if phase == "blocked" else TIMEOUT)
            for event in self.events_until(deadline):
                if event["event"] == "state" and event["url"] == self.origin + "/b":
                    changed = True
                elif changed and event["event"] == "frame":
                    self.check_pixels(event, BLUE, f"first frame after link URL changed ({phase})")
                    return
        self.fail("no frame after link URL changed" if changed else "link URL never changed to B")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    Navigation.binary = Path(sys.argv[1]).resolve(strict=True)
    unittest.main(argv=sys.argv[:1], verbosity=2)
