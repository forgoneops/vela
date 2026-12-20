"""Run Vela GUI checks on an isolated Wayland compositor and bus."""
import os,sys,subprocess,tempfile,time,json,signal
from pathlib import Path
if len(sys.argv)<2: raise SystemExit('Pass a command to headless.py')
with tempfile.TemporaryDirectory(prefix='vela-display-') as name:
    root=Path(name); config=root/'sway.conf'
    config.write_text('xwayland disable\noutput HEADLESS-1 mode 1280x800\ndefault_border none\n')
    env={k:os.environ[k] for k in ('LANG','PATH','USER','LOGNAME','TMPDIR','LC_ALL') if k in os.environ}
    env.update(XDG_RUNTIME_DIR=name,HOME=name,XDG_CONFIG_HOME=name+'/.config',XDG_CACHE_HOME=name+'/.cache',XDG_DATA_HOME=name+'/.local/share',XDG_STATE_HOME=name+'/.local/state',XDG_SESSION_TYPE='wayland',WLR_BACKENDS='headless',WLR_RENDERER='pixman',WLR_HEADLESS_OUTPUTS='1',WLR_LIBINPUT_NO_DEVICES='1',QT_QPA_PLATFORM='wayland',QT_FORCE_STDERR_LOGGING='1',VELA_ISOLATED_DISPLAY=name)
    compositor=subprocess.Popen(['sway','-c',str(config)],env=env,start_new_session=True)
    try:
        for _ in range(100):
            sock=[p for p in root.glob('wayland-*') if p.is_socket()];ipc=list(root.glob('sway-ipc.*.sock'))
            if sock and ipc:break
            if compositor.poll() is not None:raise SystemExit('Headless compositor failed')
            time.sleep(.05)
        else: raise SystemExit('No isolated display')
        env.update(WAYLAND_DISPLAY=sock[0].name,SWAYSOCK=str(ipc[0]))
        outputs=json.loads(subprocess.check_output(['swaymsg','-t','get_outputs','-r'],env=env))
        if [o['name'] for o in outputs]!=['HEADLESS-1']: raise SystemExit('Refusing non-headless display')
        print('Isolated display: HEADLESS-1',flush=True)
        if any(s.endswith(('settings.py','release_addons.py','restore_bench.py','release_tabsearch.py','release_network.py','release_markdown.py','release_night.py','release_insight.py','release_favicons.py','release_bar.py','release_quick.py','release_engine.py','release_pins.py','release_audio.py','release_find.py','release_history.py','release_clear.py','release_origin.py','release_cookies.py','release_touch.py','release_documents.py','release_resources.py')) for s in sys.argv):
            env['AT_SPI_BUS_ADDRESS']='unix:path='+str(root/'a11y')
            bus=subprocess.Popen(['dbus-daemon','--config-file=/usr/share/defaults/at-spi2/accessibility.conf','--address='+env['AT_SPI_BUS_ADDRESS'],'--nofork','--print-address=1'],stdout=subprocess.PIPE,env=env)
            if not bus.stdout or not bus.stdout.readline():raise SystemExit('No isolated accessibility bus')
        raise SystemExit(subprocess.run(['dbus-run-session','--',*sys.argv[1:]],env=env).returncode)
    finally:
        if 'bus' in locals() and bus.poll() is None:bus.terminate();bus.wait(timeout=5)
        if compositor.poll() is None:os.killpg(compositor.pid,signal.SIGTERM);compositor.wait(timeout=5)