"""Exercise the local PDF picker, renderer and copy flow on isolated Wayland."""
from display_guard import require_isolated_display
require_isolated_display()

import io
import json
import os
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import gi
gi.require_version("Atspi", "2.0")
from gi.repository import Atspi
from pathlib import Path
import subprocess as sp
import sys
import time
from PIL import Image


def keys(*args):
    sp.run(['wtype', '-s', '180', *args], check=True)
    time.sleep(.25)


def ctrl(k):
    keys('-M', 'ctrl', '-k', k, '-m', 'ctrl')


def capture():
    data = sp.check_output(['grim', '-t', 'ppm', '-'])
    return Image.open(io.BytesIO(data)).convert('RGB')


def windows(node):
    if node.get('name') == 'PDF reader' and node.get('pid') != app.pid:
        yield node
    for child in node.get('nodes', []) + node.get('floating_nodes', []):
        yield from windows(child)


def check(color):
    for _ in range(35):
        tree = json.loads(sp.check_output(['swaymsg','-t','get_tree','-r']))
        reader = next(windows(tree), None)
        if not reader:
            time.sleep(.12)
            continue
        rect = reader['rect']
        x,y = rect['x'],rect['y']
        image = capture().crop((x,y,x+rect['width'],y+rect['height']))
        center = image.getpixel((image.width//2, image.height//2))
        if all(abs(a-b)<10 for a,b in zip(center, color)):
            return image
        time.sleep(.12)
    raise AssertionError(('reader pixel', color, reader and reader['rect']))


root = Path.home()
source = root / 'article.pdf'
copy = root / 'duplicate.pdf'
sp.run(['gs','-q','-dSAFER','-dBATCH','-dNOPAUSE','-sDEVICE=pdfwrite',
        '-sOutputFile='+str(source), '-'], check=True, input=b"""%!PS
/Helvetica findfont 26 scalefont setfont
1 0 0 setrgbcolor clippath fill 0 setgray 80 500 moveto (First page) show showpage
/Helvetica findfont 26 scalefont setfont
0 0 1 setrgbcolor clippath fill 0 setgray 80 500 moveto (Needle) show showpage
""")
data = source.read_bytes()
assert sp.run([sys.argv[1], '--pdf-snapshot'], input=bytes(4) + (len(data)+1).to_bytes(8, 'big') + data,
              timeout=6).returncode == 1
print('PASS rejected short transfer even with a complete PDF payload')
source.write_bytes(data + b'\n% /Encrypt is plain text in a comment\n')
red, blue = (255,0,0), (0,0,255)
class Fixture(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        if self.path == '/article.pdf':
            self.send_header('Content-Type', 'application/pdf')
            self.send_header('Content-Disposition', 'attachment; filename=linked.pdf')
            data = source.read_bytes()
        else:
            self.send_header('Content-Type', 'text/html')
            data = b'<a autofocus href="/article.pdf" download>Download</a>'
        self.end_headers()
        self.wfile.write(data)


def labels(node):
    return (node.get_name() or '') + ' '.join(labels(node.get_child_at_index(i))
                                              for i in range(node.get_child_count()))


def preview_button(node):
    if node.get_name() == 'Preview PDF' and node.get_state_set().contains(Atspi.StateType.ENABLED):
        return node.do_action(0)
    return any(preview_button(node.get_child_at_index(i)) for i in range(node.get_child_count()))


server = ThreadingHTTPServer(('127.0.0.1', 0), Fixture)
threading.Thread(target=server.serve_forever, daemon=True).start()
app = sp.Popen([sys.argv[1]] + sys.argv[2:] + [f'http://127.0.0.1:{server.server_port}/'],
               env=dict(os.environ, QT_LINUX_ACCESSIBILITY_ALWAYS_ON='1'))
try:
    time.sleep(1.7)
    ctrl('o');keys('-k','Escape')
    ctrl('o');keys('article.pdf','-s','200','-k','Return')
    check(red)
    keys('-k','Page_Down');check(blue)
    keys('-k','Page_Up');check(red)
    ctrl('f');keys('needle','-s','200','-k','Return')
    found = check(blue)
    def blue_area(image):
        return sum(n for n, rgb in image.getcolors(1 << 24) if rgb == blue)
    assert any(115 < r < 150 and 80 < g < 115 and 105 < b < 145
               for n, (r,g,b) in found.getcolors(1 << 24) if n > 50)
    ctrl('equal');time.sleep(.4)
    assert blue_area(check(blue)) > blue_area(found)
    keys('-M','ctrl','-M','shift','-k','s','-m','shift','-m','ctrl')
    ctrl('a');keys('duplicate.pdf','-s','200','-k','Return')
    for _ in range(30):
        if copy.exists():break
        time.sleep(.1)
    assert copy.read_bytes()==source.read_bytes()
    assert copy.stat().st_mode & 0o077 == 0
    keys('-k','Escape')
    time.sleep(.4)
    for path in root.rglob('*'):
        if path.name in ('last-session.json', 'history') or path.suffix == '.conf':
            assert b'article.pdf' not in path.read_bytes(), path
    print('PASS picker cancellation, page colors, highlight, zoom, byte-exact copy and history')
    keys('-k','Return');time.sleep(.6)
    ctrl('a');keys(str(root/'linked.pdf'),'-s','200','-k','Return')
    for _ in range(40):
        if (root/'linked.pdf').exists() and preview_button(Atspi.get_desktop(0)):
            break
        time.sleep(.15)
    else:
        raise AssertionError('No completed PDF download to preview')
    check(red)
    keys('-k','Escape');time.sleep(.4)
    changed = root/'replacement.pdf'
    changed.write_bytes(source.read_bytes())
    changed.replace(root/'linked.pdf')
    assert preview_button(Atspi.get_desktop(0))
    time.sleep(.5)
    tree = json.loads(sp.check_output(['swaymsg','-t','get_tree','-r']))
    assert not list(windows(tree))
    assert 'The file changed.' in labels(Atspi.get_desktop(0))
    keys('-k','Escape')
    print('PASS linked download, explicit preview, replacement rejected')
    if '--private' in sys.argv:
        keys('-k','Escape');ctrl('o');keys('article.pdf','-s','200','-k','Return')
        check(red)
        app.terminate();app.wait(timeout=6)
        for _ in range(25):
            tree = json.loads(sp.check_output(['swaymsg','-t','get_tree','-r']))
            if not list(windows(tree)):break
            time.sleep(.15)
        assert not list(windows(tree))
        print('PASS private reader closed with browser')
finally:
    app.terminate();app.wait(timeout=8)
    server.shutdown();server.server_close()
