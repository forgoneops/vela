from display_guard import require_isolated_display
require_isolated_display()
import gi,os,sys,subprocess,json,time
from pathlib import Path
gi.require_version('Atspi','2.0')
from gi.repository import Atspi as A, GLib

def walk(node):
    yield node
    for i in range(node.get_child_count()):
        yield from walk(node.get_child_at_index(i))

def wait(name,click=False):
    for _ in range(45):
        nodes=[]
        try:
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
        except GLib.Error:
            # The restore prompt can vanish mid-traversal. Re-read the tree.
            pass
        time.sleep(.12)
    raise AssertionError((name,nodes[-20:]))

from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import threading
hits=[]
resumed=[]
class Page(BaseHTTPRequestHandler):
    def do_GET(self):
        names={'/start':'Daily planner','/alpha':'First report','/beta':'Budget overview','/other':'Other'}
        if self.path in names:hits.append(self.path)
        self.send_response(200);self.send_header('Content-Type','text/html');self.end_headers()
        page = '<title>'+names.get(self.path,'')+'</title>'
        if self.path=='/start':
            page += """<input id=field><script>
              field.value='unsaved draft';
              document.addEventListener('resume',()=>{
                requestAnimationFrame(()=>fetch('/resume?'+encodeURIComponent(field.value)));
              });
            </script>"""
        if self.path.startswith('/resume?'):
            resumed.append((self.path,time.monotonic()))
        self.wfile.write(page.encode())
def keys(*args):subprocess.run(['wtype','-s','180',*args],check=True);time.sleep(.18)
with ThreadingHTTPServer(('127.0.0.1',0),Page) as srv:
    threading.Thread(target=srv.serve_forever,daemon=True).start()
    root=Path(os.environ['XDG_DATA_HOME'])/'Vela';root.mkdir(parents=True,exist_ok=True);session=root/'last-session.json'
    base=f'http://127.0.0.1:{srv.server_port}/'
    session.write_text(json.dumps(dict(clean=False,active=0,pages=[dict(url=base+p,group=g,pinned=p=='start') for p,g in [('start',''),('alpha','Research'),('beta','Research'),('other','Personal')]])))
    if '--narrow' in sys.argv:subprocess.run(['swaymsg','output HEADLESS-1 mode 420x800'],check=True)
    if '--no-auto' in sys.argv:
        config=Path(os.environ['XDG_CONFIG_HOME'])/'Vela'
        config.mkdir(parents=True,exist_ok=True)
        subprocess.run([sys.argv[sys.argv.index('--no-auto')+1],str(config/'appearance.ini')],check=True)
    proc=subprocess.Popen([sys.argv[1]],env=dict(os.environ,QT_LINUX_ACCESSIBILITY_ALWAYS_ON='1'))
    try:
        wait('Restore tabs',True);wait('Pinned: Daily planner')
        keys('-M','shift','-k','Escape','-m','shift');wait('Tab resources')
        wait('Unloaded');wait('RSS (MiB)');wait('CPU (%)')
        time.sleep(1.5)
        def cells():
            desktop=A.get_desktop(0)
            return [n.get_name() for i in range(desktop.get_child_count())
                    if (app:=desktop.get_child_at_index(i)).get_process_id()==proc.pid
                    for n in walk(app) if n.get_role_name()=='table cell']
        data=cells();print('Renderer samples',data,flush=True)
        assert data[1].isdigit() and float(data[2])>0 and float(data[3])>=0, data
        assert Path('/proc',data[1],'stat').exists()
        assert hits==['/start'],hits
        keys(*(['-k','Down'] * (data.index('Unloaded')//4)));time.sleep(1.2);wait('Switch to tab',True)
        wait('First report');assert hits==['/start','/alpha'],hits
        print('PASS stable selection across sampling and no speculative loads')
        keys('-M','shift','-k','Escape','-m','shift');wait('Tab resources')
        keys('-M','ctrl','-k','Home','-m','ctrl');wait('Freeze tab',True)
        for _ in range(35):
            if '(frozen)' in cells()[1]:break
            time.sleep(.12)
        assert '(frozen)' in cells()[1],cells()
        keys('-k','Escape');keys('-M','ctrl','-k','t','-m','ctrl')
        keys('-M','shift','-k','Escape','-m','shift');wait('Tab resources')
        keys('-M','ctrl','-k','Home','-m','ctrl')
        assert '(frozen)' in cells()[1] and not resumed,(cells(),resumed)
        start=time.monotonic()
        wait('Switch to tab',True);wait('Pinned: Daily planner')
        for _ in range(35):
            if resumed:break
            time.sleep(.1)
        assert resumed and resumed[0][0]=='/resume?unsaved%20draft',resumed
        print('PASS draft survived; activation request to resumed frame beacon (ms)',
              round((resumed[0][1]-start)*1000))
        keys('-M','shift','-k','Escape','-m','shift');wait('Tab resources')
        assert '(frozen)' not in cells()[1] and hits==['/start','/alpha'],(cells(),hits)
        print('PASS freeze and return with no network reload')
    finally:
        proc.terminate();proc.wait(timeout=6);srv.shutdown()
