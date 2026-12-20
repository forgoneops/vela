from display_guard import require_isolated_display
require_isolated_display()
import gi,os,sys,subprocess,json,time
from pathlib import Path
gi.require_version('Atspi','2.0')
from gi.repository import Atspi as A

def walk(node):
    yield node
    for i in range(node.get_child_count()):
        yield from walk(node.get_child_at_index(i))

def wait(name,click=False):
    for _ in range(45):
        nodes=[]
        desktop=A.get_desktop(0)
        for i in range(desktop.get_child_count()):
            app=desktop.get_child_at_index(i)
            if app.get_process_id()!=proc.pid:continue
            for node in walk(app):
                label=(node.get_name() or '').replace('&','')
                role=node.get_role_name()
                if not node.get_state_set().contains(A.StateType.SHOWING):continue
                if label:nodes.append((role,label[:65]))
                if label!=name:continue
                if click:
                    if role not in ('button','push button','menu item','check menu item','check box') or not node.get_state_set().contains(A.StateType.ENABLED):continue
                    assert node.do_action(0);time.sleep(.35)
                print('PASS',name,flush=True);return
        time.sleep(.12)
    raise AssertionError((name,nodes[-20:]))

from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import threading
hits=[]
class Page(BaseHTTPRequestHandler):
    def do_GET(self):
        names={'/start':'Daily planner','/alpha':'First report','/beta':'Budget overview','/other':'Other'}
        if self.path in names:hits.append(self.path)
        self.send_response(200);self.send_header('Content-Type','text/html');self.end_headers()
        self.wfile.write(('<title>'+names.get(self.path,'')+'</title>').encode())
def keys(*args):subprocess.run(['wtype','-s','180',*args],check=True);time.sleep(.18)
def search():
    keys('-M','ctrl','-M','shift','-k','a','-m','shift','-m','ctrl');wait('Search tabs')
def type_text(s):keys('-M','ctrl','-k','a','-m','ctrl','-s','80',s)
def groups(alpha, beta, other='Personal'):
    expected = {'start':'', 'alpha':alpha, 'beta':beta, 'other':other}
    for _ in range(50):
        data = json.loads(session.read_text())
        actual = {p['url'].rsplit('/',1)[1]:p['group'] for p in data['pages']}
        if actual == expected and len(data['pages']) == len(expected):
            active('/start')
            assert hits == ['/start'], hits
            print('PASS saved groups without loading background tabs', actual)
            return
        time.sleep(.1)
    raise AssertionError((expected, actual))


def active(path):
    for _ in range(50):
        data=json.loads(session.read_text());pages=data['pages']
        if pages[data['active']]['url'].endswith(path):print('PASS selected',path);return
        time.sleep(.1)
    raise AssertionError(data)
with ThreadingHTTPServer(('127.0.0.1',0),Page) as srv:
    threading.Thread(target=srv.serve_forever,daemon=True).start()
    root=Path(os.environ['XDG_DATA_HOME'])/'Vela';root.mkdir(parents=True,exist_ok=True);session=root/'last-session.json'
    base=f'http://127.0.0.1:{srv.server_port}/'
    session.write_text(json.dumps(dict(clean=False,active=0,pages=[dict(url=base+p,group=g,pinned=p=='start') for p,g in [('start',''),('alpha','Research'),('beta','Research'),('other','Personal')]])))
    if len(sys.argv)>3:subprocess.run(['swaymsg','output HEADLESS-1 mode 420x800'],check=True)
    proc=subprocess.Popen([sys.argv[1]],env=dict(os.environ,QT_LINUX_ACCESSIBILITY_ALWAYS_ON='1'))
    try:
        wait('Restore tabs',True);wait('Pinned: Daily planner');search();type_text('rEsEaRch');wait('2 matching tabs')
        if len(sys.argv)>2:subprocess.run(['grim',sys.argv[2]],check=True)
        # Manage an unloaded result without switching to it or fetching it.
        keys('-k','Tab','-s','120','-k','Tab','-s','120','-k','Space','-s','260','-k','Down','-s','100','-k','Return')
        wait('No matching tabs')  # No Research tabs are pinned yet.
        type_text('research');wait('2 matching tabs');keys('-k','Down')
        wait('Pin', True);wait('Unpin');active('/start')
        type_text('is:pinned');wait('2 matching tabs')
        type_text('is:pinned is:unloaded Research beta');wait('1 matching tab')
        wait('Unpin', True);wait('No matching tabs')
        type_text('is:unloaded');wait('3 matching tabs')
        type_text('is:grouped personal');wait('1 matching tab')
        type_text('is:unloaded Research');wait('2 matching tabs')
        wait('Group all…', True);wait('Group 2 tabs');keys('-k','Escape')
        wait('2 matching tabs');groups('Research', 'Research')
        wait('Group all…', True);wait('Group 2 tabs');type_text('x'*65);keys('-k','Return')
        wait('Group name too long (limit: 64)');groups('Research', 'Research')
        type_text('Planning');keys('-k','Return')
        wait('No matching tabs');groups('Planning', 'Planning')
        type_text('alpha');wait('Group…', True);wait('Group tab');type_text('Personal');keys('-k','Return')
        groups('Personal', 'Planning')
        type_text('is:unloaded');wait('Group all…', True);wait('Group 3 tabs')
        keys('-k','Return');wait('Group 3 tabs')  # Blank must never ungroup implicitly.
        wait('Ungroup', True)
        groups('', '', '')
        type_text('is:ungrouped is:unloaded');wait('3 matching tabs')
        type_text('notpresent');wait('No matching tabs')
        wait('Undo', True);groups('Personal', 'Planning')
        type_text('is:unloaded');wait('Group all…', True);wait('Group 3 tabs')
        type_text('Research');keys('-k','Return');groups('Research', 'Research', 'Research')
        type_text('is:muted');wait('No matching tabs')
        type_text('notpresent');wait('No matching tabs');keys('-k','Return');wait('No matching tabs');keys('-k','Escape');active('/start')
        assert hits==['/start'],hits;print('PASS no speculative page loads')
        search();type_text('beta research');keys('-k','Return');wait('Budget overview');active('/beta')
        search();type_text('planner daily');wait('Mute', True)
        type_text('is:muted');wait('1 matching tab');active('/beta')
        wait('Unmute', True);wait('No matching tabs')
        type_text('is:audio');wait('No matching tabs')
        type_text('planner daily');wait('1 matching tab');keys('-k','Return');active('/start')
        search();type_text('beta research');wait('1 matching tab');keys('-k','Return');active('/beta')
        assert hits==['/start','/beta'],hits;print('PASS only the selected sleeping page loaded')
    finally:
        proc.terminate();proc.wait(timeout=6);srv.shutdown()
