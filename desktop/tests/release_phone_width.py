"""Exercise the phone-width toggle in a real Vela window on isolated Wayland."""
import queue
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from display_guard import require_isolated_display

require_isolated_display()
samples = queue.Queue()


class Page(BaseHTTPRequestHandler):
    def log_message(self, format, *args):
        pass

    def do_GET(self):
        if self.path.startswith('/sample/'):
            samples.put(self.path.split('/')[2:])
            self.send_response(204)
            self.end_headers()
            return
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.end_headers()
        self.wfile.write(b'''<!doctype html><title>Preview</title><input>
        <script>
        document.onkeydown = e => {
          if (e.key === 'f') document.documentElement.requestFullscreen();
        };
        const token = Math.random();
        const input = document.querySelector('input');
        input.value = 'draft';
        setInterval(() => {
          if (!document.hidden) fetch('/sample/' + [token, innerWidth,
            matchMedia('(max-width: 400px)').matches, input.value, devicePixelRatio].join('/'));
        }, 120);
        </script>''')


def wait_for(check):
    deadline = time.monotonic() + 8
    sample = None
    while time.monotonic() < deadline:
        try:
            sample = samples.get(timeout=.5)
        except queue.Empty:
            continue
        if check(sample):
            return sample
    raise AssertionError(f'Unexpected last sample: {sample}')


def key(*args):
    subprocess.run(['wtype', '-s', '180', '-M', 'ctrl', *args, '-m', 'ctrl'], check=True)
    time.sleep(.2)  # Allow the compositor to transfer keyboard focus.


with ThreadingHTTPServer(('127.0.0.1', 0), Page) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f'http://127.0.0.1:{server.server_port}/'
    proc = subprocess.Popen([sys.argv[1], url])
    try:
        original = wait_for(lambda s: int(s[1]) > 600)
        narrow = [original[0], '390', 'true', 'draft', original[4]]
        key('-M', 'alt', '-k', 'm', '-m', 'alt')
        wait_for(lambda s: s == narrow)
        subprocess.run(['wtype', '-s', '150', '-k', 'f'], check=True)
        wait_for(lambda s: s == original)
        subprocess.run(['wtype', '-s', '150', '-k', 'Escape'], check=True)
        wait_for(lambda s: s == narrow)
        key('-M', 'shift', '-k', 'k', '-m', 'shift')
        wait_for(lambda s: s[0] != original[0] and int(s[1]) > 600)
        subprocess.run(['swaymsg', 'output HEADLESS-1 mode 360x800'], check=True)
        wait_for(lambda s: s[0] != original[0] and int(s[1]) <= 360)
        key('-k', 'w')
        wait_for(lambda s: s[0] == original[0] and int(s[1]) <= 360)
        subprocess.run(['swaymsg', 'output HEADLESS-1 mode 1280x800'], check=True)
        wait_for(lambda s: s == narrow)
        key('-M', 'alt', '-k', 'm', '-m', 'alt')
        wait_for(lambda s: s == original)
        print('PASS phone width, media query, tab isolation, zoom and live document')
    finally:
        proc.terminate()
        proc.wait(timeout=6)
        server.shutdown()
