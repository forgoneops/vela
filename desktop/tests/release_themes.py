"""Exercise the stock desktop and touch menus with a Wayland virtual pointer."""
from display_guard import require_isolated_display
require_isolated_display()

import io
import os
import subprocess as sp
import sys
import time
from PIL import Image


def screen():
    return Image.open(io.BytesIO(sp.check_output(['grim', '-t', 'ppm', '-']))).convert('RGB')


def chrome(expected):
    for _ in range(40):
        actual = screen().getpixel((45, 24))
        if actual == expected:
            return
        time.sleep(.15)
    raise AssertionError((expected, actual))


def keys(*names):
    # Keep one virtual keyboard attached while the Wayland popup owns focus.
    args = ['wtype', '-s', '180']
    for name in names:
        args.extend(['-M', 'alt', '-k', 'm', '-m', 'alt'] if name == 'Alt+M' else ['-k', name])
        args.extend(['-s', '180'])
    sp.run(args, check=True)


def click(x, y):
    w, h = screen().size
    print(round(x * 1280 / w), round(y * 800 / h), file=seat.stdin, flush=True)
    assert seat.stdout and seat.stdout.readline().strip() == 'clicked'
    time.sleep(.45)


miami, neon, orchid, signal = (16, 24, 34), (8, 16, 30), (20, 13, 30), (7, 7, 8)
with sp.Popen([sys.argv[2], '--click'], stdin=sp.PIPE, stdout=sp.PIPE, text=True) as seat:
    assert seat.stdout and seat.stdout.readline().strip() == 'ready'
    for touch in (False, True):
        if touch:
            sp.run(['swaymsg', 'output HEADLESS-1 mode 390x844'], check=True)
        app = sp.Popen([sys.argv[1]], env=dict(os.environ, VELA_OMARCHY_A=str(int(touch))))
        try:
            chrome(neon if touch else miami)
            if touch:
                click(323, 815)
                click(200, 760)
                click(180, 395)  # Return to the root, then reopen Themes.
                click(200, 760)
                click(180, 532)
                chrome(orchid)
                print('PASS persisted theme and compact menu navigation')
                # Themes is the penultimate root entry. Back must restore its
                # selection so Right reopens it without another search.
                keys('Alt+M', 'End', 'Up', 'Right', 'Down', 'Escape',
                     'Right', 'Left', 'Return', 'End', 'Return')
                chrome(signal)
                keys('F10', 'Escape', 'F10', 'End', 'Up', 'Right', 'Down', 'Return')
                chrome(miami)
                print('PASS keyboard menu, category return and selection')
            else:
                for index, color in [(3, signal), (2, orchid), (0, miami), (1, neon)]:
                    click(1258, 25)
                    click(1100, 320)
                    click(910, 327 + index * 31)
                    chrome(color)
                print('PASS four live desktop themes')
        finally:
            app.terminate()
            app.wait(timeout=6)
