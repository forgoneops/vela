"""Prove the opt-in live engine tab end to end, using loopback only.

Run from desktop/ as:

    /usr/bin/python3 tests/headless.py /usr/bin/python3 \
        tests/release_engine.py "$PWD/target/release/vela" /abs/path/to/vela-tab /abs/path/to/bar_pointer

The second argument is the absolute path of the engine helper executable
(VELA_ENGINE_BIN). Harness note: headless.py spawns the isolated AT-SPI bus
only for test files in its allowlist, so 'release_engine.py' must be added to
the suffix list near the top of tests/headless.py; this file refuses to run
without AT_SPI_BUS_ADDRESS.

Feature contract under test (desktop host side):

- VELA_ENGINE_TAB=http://127.0.0.2:PORT/a at startup opens one additional,
  ephemeral tab backed by the helper. Without the variable there is no tab.
- VELA_ENGINE_BIN names the helper. The host talks to it over private
  stdin/stdout NDJSON lines (diagnostics on stderr): the host sends
  {"cmd":"load","url":...} first, then back/forward/reload/close/resize/
  click(x,y); the helper answers with {"event":"state","url","title"},
  {"event":"frame","png":"base64"} and {"event":"error","message"}.
  Initial viewport is 800x500. No WebDriver port and no static snapshot
  substitution are allowed; frames must be live renders.

Selectors (contract with the evolving UI — update here when it changes):

- TAB_ROLE 'page tab': the engine tab's accessible name is the live document
  title from the latest state event ('Engine alpha' / 'Engine beta' here).
- VIEW_NAME 'Vela Engine viewport': the live frame canvas. It must expose Component
  screen extents. Pointer positions inside it map proportionally onto the
  helper viewport, so a click at 10%/5% of the widget lands at 80,25 of the
  initial 800x500 viewport.
- ERROR_HINTS: a helper that cannot start must produce a SHOWING node whose
  accessible name mentions 'engine' plus one of ERROR_HINTS, and the host
  must not silently fall back to a Qt view (checked via the server log).
- CLOSE: Ctrl+W on the focused engine tab (qt.cpp:702) must send
  {"cmd":"close"} and the helper process must exit.
"""
from display_guard import require_isolated_display
require_isolated_display()

import os
import signal
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import gi
gi.require_version('Atspi', '2.0')
from gi.repository import Atspi as A
from PIL import Image

if 'AT_SPI_BUS_ADDRESS' not in os.environ:
    raise SystemExit("Add 'release_engine.py' to the AT-SPI bus allowlist in tests/headless.py")

TAB_ROLE = 'page tab'
VIEW_NAME = 'Vela Engine viewport'
ERROR_HINTS = ('fail', 'error', 'missing', 'unable', 'not found')

binary, helper = sys.argv[1], sys.argv[2]
assert os.path.isabs(helper) and os.path.isfile(helper) and os.access(helper, os.X_OK), \
    'Pass the absolute path of an executable engine helper'
missing = helper + '.missing'
assert not os.path.exists(missing)

proc = None
shots = ''


def nodes(root):
    if root is None:
        return  # The tab may disappear during an AT-SPI traversal.
    yield root
    for i in range(root.get_child_count()):
        yield from nodes(root.get_child_at_index(i))


def own_app_nodes():
    desktop = A.get_desktop(0)
    for i in range(desktop.get_child_count()):
        app = desktop.get_child_at_index(i)
        if app.get_process_id() == proc.pid:
            yield from nodes(app)


def find(name, role=None, timeout=60):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        for node in own_app_nodes():
            if (node.get_name() or '').replace('&', '') == ('Vela Engine · ' + name if role == TAB_ROLE else name) \
                    and node.get_state_set().contains(A.StateType.SHOWING):
                if role is None or node.get_role_name() == role:
                    print('PASS node:', name, flush=True)
                    return node
        time.sleep(.15)
    raise AssertionError(('node not found', name, role))


def find_error(timeout=30):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        for node in own_app_nodes():
            label = (node.get_name() or '').replace('&', '').lower()
            if (node.get_state_set().contains(A.StateType.SHOWING)
                    and 'engine' in label and any(h in label for h in ERROR_HINTS)):
                print('PASS visible error:', node.get_name(), flush=True)
                return node
        time.sleep(.15)
    raise AssertionError('no visible engine helper error')


def gone(name, role=None, timeout=15):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        for node in own_app_nodes():
            if (node.get_name() or '').replace('&', '') == ('Vela Engine · ' + name if role == TAB_ROLE else name) \
                    and node.get_state_set().contains(A.StateType.SHOWING):
                if role is None or node.get_role_name() == role:
                    break
        else:
            return
        time.sleep(.15)
    raise AssertionError(('node still present', name))


def extents(node):
    box = node.get_component_iface().get_extents(A.CoordType.SCREEN)
    return box.x, box.y, box.width, box.height


def helper_pids():
    real = os.path.realpath(helper)
    pids = []
    for pid in os.listdir('/proc'):
        if not pid.isdigit() or int(pid) == os.getpid():
            continue
        try:
            if os.path.realpath(f'/proc/{pid}/exe') == real:
                pids.append(int(pid))
                continue
            with open(f'/proc/{pid}/cmdline', 'rb') as f:
                if f.read().split(b'\0')[0].decode('utf-8', 'replace') == helper:
                    pids.append(int(pid))
        except OSError:
            continue
    return pids


def run(args):
    subprocess.run(args, check=True)


def click(x, y):
    assert pointer.stdin and pointer.stdout
    print(x, y, file=pointer.stdin, flush=True)
    assert pointer.stdout.readline().strip() == 'clicked'
    time.sleep(.3)


def pixel(x, y):
    path = os.path.join(shots, 'frame.png')
    run(['grim', path])
    with Image.open(path) as im:
        return im.convert('RGB').getpixel((x, y))


def wait_pixel(x, y, match, timeout=20):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        rgb = pixel(x, y)
        if match(rgb):
            return rgb
        time.sleep(.5)
    raise AssertionError(('pixel did not change', x, y, rgb))


hits = []


class Pages(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/favicon.ico':
            self.send_response(204)
            self.end_headers()
            return
        hits.append(self.path)
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.end_headers()
        if self.path == '/form':
            self.wfile.write(b'''<!doctype html><title>Form</title>
                <style>body{margin:0}section,form{height:100vh;background:#f00}
                form{display:grid;place-items:center;background:#00f}
                input{width:60vw;height:60px}</style>
                <section>Scroll down</section><form action="/sent"><input name="q"></form>''')
        elif self.path.startswith('/sent?'):
            self.wfile.write(b'<title>Submitted</title><body style="background:green">Done')
        elif self.path == '/a':
            # Whole page is red; any click turns it blue. The fixed 160x50
            # link at the top-left corner navigates to /b.
            self.wfile.write(b'<title>Engine alpha</title>'
                             b'<style>html,body{margin:0;height:100%;background:rgb(255,0,0)}</style>'
                             b'<a href="/b" style="position:fixed;left:0;top:0;width:160px;height:50px;display:block">go beta</a>'
                             b"<script>addEventListener('click',function(){document.body.style.background='rgb(0,100,255)'})</script>")
        else:
            self.wfile.write(b'<title>Engine beta</title>'
                             b'<style>html,body{margin:0;height:100%;background:rgb(0,160,0)}</style>'
                             b'<a href="/form" style="position:fixed;inset:0">Open form</a>')


def launch(env_extra):
    global proc
    env = dict(os.environ, QT_LINUX_ACCESSIBILITY_ALWAYS_ON='1', **env_extra)
    proc = subprocess.Popen([binary], env=env)
    return proc


def stop():
    if proc.poll() is None:
        proc.terminate()
        proc.wait(timeout=10)


with ThreadingHTTPServer(('127.0.0.2', 0), Pages) as server, tempfile.TemporaryDirectory() as shots:
    # Keep workstation probes of localhost out of this isolated HTTP fixture.
    pointer = subprocess.Popen([sys.argv[3], '--click'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    assert pointer.stdout and pointer.stdin and pointer.stdout.readline().strip() == 'ready'
    base = f'http://127.0.0.2:{server.server_port}'
    threading.Thread(target=server.serve_forever, daemon=True).start()

    try:
        # Phase 1: live tab loads, renders, reacts to clicks, navigates, closes.
        launch({'VELA_ENGINE_BIN': helper, 'VELA_ENGINE_TAB': base + '/a'})
        try:
            find('Engine alpha', TAB_ROLE)
            assert hits == ['/a'], hits
            for _ in range(100):
                if helper_pids():
                    break
                time.sleep(.1)
            assert helper_pids(), 'engine helper is not running; host must not fall back to Qt'
            vx, vy, vw, vh = extents(find(VIEW_NAME))
            assert vw > 0 and vh > 0
            cx, cy = vx + vw // 2, vy + vh // 2
            rgb = wait_pixel(cx, cy, lambda c: c[0] > 180 and c[1] < 90 and c[2] < 90)
            print('PASS initial frame rendered red', rgb, flush=True)
            pid, = helper_pids()
            link = (vx + vw // 10, vy + vh // 20)
            # Drag from the link into the body. The next click must still
            # change /a in this renderer before a real tap can request /b.
            print('drag', *link, cx, cy, file=pointer.stdin, flush=True)
            assert pointer.stdout.readline().strip() == 'dragged'
            time.sleep(.5)
            assert hits == ['/a'], ('drag activated the link', hits)
            wait_pixel(cx, cy, lambda c: c[0] > 180 and c[1] < 90 and c[2] < 90)
            click(cx, cy)
            rgb = wait_pixel(cx, cy, lambda c: c[2] > 150 and c[0] < 90)
            print('PASS click turned the live frame blue', rgb, flush=True)
            assert hits == ['/a'] and helper_pids() == [pid], hits
            click(*link)
            find('Engine beta', TAB_ROLE)
            assert hits == ['/a', '/b'], hits
            wait_pixel(cx, cy, lambda c: c[1] > 120 and max(c[0], c[2]) < 90)
            renderer = helper_pids()
            assert renderer == [pid], renderer
            print('PASS drag ignored, link tap navigated once in the same renderer', flush=True)
            for action, title in [('Back', 'Engine alpha'), ('Forward', 'Engine beta'), ('Reload', 'Engine beta')]:
                before_reload = hits.count('/b')
                x, y, w, h = extents(find('Vela Engine ' + action))
                click(x + w // 2, y + h // 2)
                if action == 'Reload':
                    deadline = time.monotonic() + 15
                    while hits.count('/b') == before_reload and time.monotonic() < deadline:
                        time.sleep(.1)
                    assert hits.count('/b') > before_reload, hits
                find(title, TAB_ROLE)
                assert helper_pids() == renderer, 'renderer restarted during ' + action
            print('PASS navigation, live title, history and reload', flush=True)
            before = list(hits)
            wait_pixel(cx, cy, lambda c: c[1] > 120 and max(c[0], c[2]) < 90)
            click(cx, cy)
            find('Form', TAB_ROLE)
            assert helper_pids() == [pid]
            x, y, w, h = extents(find(VIEW_NAME))
            cx, cy = x + w // 2, y + h // 2
            sample = (cx, y + h // 4)
            wait_pixel(*sample, lambda c: c[0] > 200 and c[2] < 60)
            # The first drag must scroll on its own, before any wheel input.
            print('drag', cx, y + h - 15, cx, y + 15, file=pointer.stdin, flush=True)
            assert pointer.stdout.readline().strip() == 'dragged'
            wait_pixel(*sample, lambda c: c[2] > 200 and c[0] < 60, timeout=6)
            assert hits[len(before):] == ['/form'] and helper_pids() == [pid]
            print('PASS pointer drag scrolled the page without navigation', flush=True)
            for steps, channel in [(-24, 0), (24, 2), (-24, 0), (24, 2)]:
                for _ in range(3):
                    print(cx, cy, steps, file=pointer.stdin, flush=True)
                    assert pointer.stdout.readline().strip() == 'scrolled'
                    time.sleep(.15)
                wait_pixel(*sample, lambda c: c[channel] > 200 and c[2-channel] < 60, timeout=6)
            print('PASS wheel down, up and down', flush=True)
            click(cx, cy)
            run(['wtype', '-s', '300', 'velx', '-k', 'BackSpace', 'a café', '-s', '100', '-k', 'Return', '-s', '150'])
            find('Submitted', TAB_ROLE, timeout=8)
            assert hits[len(before):] == ['/form', '/sent?q=vela+caf%C3%A9'], hits
            assert helper_pids() == [pid]
            print('PASS form text, Backspace and Enter in the same renderer', flush=True)
            for title in ('Form', 'Engine beta'):
                x, y, w, h = extents(find('Vela Engine Back'))
                click(x + w // 2, y + h // 2)
                find(title, TAB_ROLE)
                assert helper_pids() == [pid]
            print('PASS drag through form submission and return, helper PID', pid, flush=True)
            # Only stop the direct helper child of this test instance.
            pid, = renderer
            assert proc is not None
            before = list(hits)
            with os.fdopen(os.pidfd_open(pid), 'rb', buffering=0) as child:
                children = Path(f'/proc/{proc.pid}/task/{proc.pid}/children').read_text().split()
                if str(pid) not in children or not os.path.samefile(f'/proc/{pid}/exe', helper):
                    raise RuntimeError('Refusing to stop a process outside the test browser')
                signal.pidfd_send_signal(child.fileno(), signal.SIGKILL)
            find_error()
            time.sleep(.8)
            assert hits == before and not helper_pids() and proc.poll() is None
            x, y, w, h = extents(find('Restart Vela Engine', timeout=5))
            click(x + w // 2, y + h // 2)
            find('Engine beta', TAB_ROLE)
            gone('Vela Engine error')
            wait_pixel(cx, cy, lambda c: c[1] > 120 and max(c[0], c[2]) < 90)
            assert hits == before + ['/b'], hits
            assert len(helper_pids()) == 1 and pid not in helper_pids()
            print('PASS explicit restart at the last URL without automatic fallback', flush=True)
            run(['wtype', '-s', '300', '-M', 'ctrl', '-s', '80', '-k', 'w', '-m', 'ctrl', '-s', '100'])
            gone('Engine beta', TAB_ROLE)
            deadline = time.monotonic() + 15
            while helper_pids() and time.monotonic() < deadline:
                time.sleep(.2)
            assert not helper_pids(), 'helper did not exit after close'
            print('PASS Ctrl+W closed the tab and the helper exited', flush=True)
        finally:
            stop()

        # Phase 2: missing helper shows a visible error and never loads the URL.
        before = list(hits)
        launch({'VELA_ENGINE_BIN': missing, 'VELA_ENGINE_TAB': base + '/a'})
        try:
            find_error()
            time.sleep(2.5)
            assert hits == before, ('missing helper must not load the page (Qt fallback?)', hits)
            print('PASS no request without the helper (no Qt fallback)', flush=True)
        finally:
            stop()

        # Phase 3: without VELA_ENGINE_TAB there is no engine tab at all.
        launch({})
        try:
            time.sleep(4)
            gone('Engine alpha', TAB_ROLE, timeout=1)
            assert hits == before, hits
            assert not helper_pids()
            print('PASS engine tab is opt-in only', flush=True)
        finally:
            stop()

        # Keep coverage for a direct start on a scrollable document as well.
        launch({'VELA_ENGINE_BIN': helper, 'VELA_ENGINE_TAB': base + '/form'})
        try:
            find('Form', TAB_ROLE)
            pid, = helper_pids()
            x, y, w, h = extents(find(VIEW_NAME))
            wait_pixel(x + w // 2, y + h // 4, lambda c: c[0] > 200 and c[2] < 60)
            assert hits[len(before):] == ['/form'] and helper_pids() == [pid]
            print('PASS direct form startup', flush=True)
        finally:
            stop()
        print('PASS live engine tab: render, click, navigation, close, error, opt-in', flush=True)
    finally:
        pointer.stdin.close()
        pointer.wait(timeout=5)
        server.shutdown()
