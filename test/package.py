#!/usr/bin/env python3
"""package.py program work-folder [part...]

Uses the packed program, with its real engine, as other programs would: by the command line and its web interface.
Everything stays on 127.0.0.1 and in the work folder. Parts: transfer, broken, ending, many."""
import sys, os, json, time, hashlib, random, shutil, subprocess, urllib.request, urllib.parse, socket, pathlib, configparser, traceback
exe, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); parts = sys.argv[3:]
W = os.name == 'nt'; bad = []; T0 = time.time()
sys.stdout.reconfigure(encoding='utf8') # whatever the console thinks it can show
def say(ok, what, more=''):
    print(f"{'ok  ' if ok else 'FAIL'} {time.time()-T0:5.1f} {what} {more}", flush=True)
    if not ok: bad.append(what)
def port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); p = s.getsockname()[1]; s.close(); return p
def benc(x):
    if isinstance(x, int): return b'i%de' % x
    if isinstance(x, str): x = x.encode()
    if isinstance(x, bytes): return b'%d:%s' % (len(x), x)
    if isinstance(x, list): return b'l' + b''.join(map(benc, x)) + b'e'
    return b'd' + b''.join(benc(k) + benc(x[k]) for k in sorted(x, key=lambda k: k.encode())) + b'e'
def make(root, piece=65536):
    root = pathlib.Path(root); files = []; data = b''
    if root.is_dir():
        for f in sorted(p for p in root.rglob('*') if p.is_file()):
            b = f.read_bytes(); files.append({'length': len(b), 'path': list(f.relative_to(root).parts)}); data += b
        info = {'files': files}
    else: data = root.read_bytes(); info = {'length': len(data)}
    info |= {'name': root.name, 'piece length': piece, 'pieces': b''.join(hashlib.sha1(data[i:i+piece]).digest() for i in range(0, len(data), piece))}
    return benc({'info': info}), hashlib.sha1(benc(info)).hexdigest()
def same(a, b):
    """The last bytes may still be on their way to the disk when a torrent is complete."""
    end = time.time() + 10
    while not equal(a, b):
        if time.time() > end: return False
        time.sleep(.3)
    return True
def equal(a, b):
    a, b = pathlib.Path(a), pathlib.Path(b)
    if a.is_file(): return b.is_file() and a.read_bytes() == b.read_bytes()
    return all((b / f.relative_to(a)).is_file() and f.read_bytes() == (b / f.relative_to(a)).read_bytes() for f in a.rglob('*') if f.is_file())
import base64
_salt = os.urandom(16); KEY = (base64.b64encode(_salt) + b':' + base64.b64encode(hashlib.pbkdf2_hmac('sha512', os.urandom(20).hex().encode(), _salt, 100000))).decode() # thrown away
class App:
    def __init__(s, name, extra=''):
        s.dir = os.path.join(work, name); s.web, s.bt = port(), port()
        s.conf = os.path.join(s.dir, 'torrent-quick', 'config'); os.makedirs(s.conf)
        # Its own test profile, reached only from this computer
        ini = f'''[BitTorrent]
Session\\InterfaceAddress=127.0.0.1
Session\\Port={s.bt}
Session\\BTProtocol=TCP
Session\\DHTEnabled=false
Session\\LSDEnabled=false
Session\\PeXEnabled=false
Session\\AddTorrentStopped=false
Session\\DefaultSavePath={s.dir.replace(chr(92),'/')}/got
{extra}
[Network]
PortForwardingEnabled=false
[Preferences]
Connection\\ResolvePeerCountries=false
[WebUI]
Enabled=true
Address=127.0.0.1
Port={s.web}
LocalHostAuth=false
UseUPnP=false
Username=tester
Password_PBKDF2="@ByteArray({KEY})"
'''
        for f in ('qBittorrent.ini', 'qBittorrent.conf'): open(os.path.join(s.conf, f), 'w', encoding='utf8').write(ini)
        s.p = None
    def start(s, *args, wait=30):
        t = time.time(); s.err = open(os.path.join(s.dir, 'err.txt'), 'ab')
        s.p = subprocess.Popen([exe, '--profile', s.dir, '--hidden', *args], stderr=s.err, stdout=s.err)
        while time.time() - t < wait:
            if s.p.poll() is not None: raise RuntimeError(f'ended at start: {s.p.returncode}')
            try: s.get('app/version'); return time.time() - t
            except OSError: time.sleep(.1)
        raise RuntimeError('no answer after start')
    def give(s, *args):
        return subprocess.run([exe, '--profile', s.dir, *args], timeout=30, capture_output=True).returncode
    def get(s, what, **q):
        return urllib.request.urlopen(f'http://127.0.0.1:{s.web}/api/v2/{what}?' + urllib.parse.urlencode(q), timeout=20).read().decode()
    def post(s, what, **q):
        r = urllib.request.Request(f'http://127.0.0.1:{s.web}/api/v2/{what}', urllib.parse.urlencode(q).encode(), {'Referer': f'http://127.0.0.1:{s.web}'})
        return urllib.request.urlopen(r, timeout=60).read().decode()
    def add(s, files, **q):
        b = 'xXxBoundaryxXx'; body = b''
        for i, f in enumerate(files): body += f'--{b}\r\nContent-Disposition: form-data; name="torrents"; filename="{i}.torrent"\r\nContent-Type: application/x-bittorrent\r\n\r\n'.encode() + f + b'\r\n'
        for k, v in q.items(): body += f'--{b}\r\nContent-Disposition: form-data; name="{k}"\r\n\r\n{v}\r\n'.encode()
        r = urllib.request.Request(f'http://127.0.0.1:{s.web}/api/v2/torrents/add', body + f'--{b}--\r\n'.encode(), {'Content-Type': f'multipart/form-data; boundary={b}'})
        return urllib.request.urlopen(r, timeout=60).read().decode()
    def list(s): return {t['hash']: t for t in json.loads(s.get('torrents/info'))}
    def until(s, h, test, wait=30):
        t = time.time(); x = None
        while time.time() - t < wait:
            x = s.list().get(h)
            if x and test(x): return x
            time.sleep(.2)
        return None if not x else (print('   last:', x['state'], x['progress']), None)[1]
    def peer(s, h, other):
        try: s.post('torrents/addPeers', hashes=h, peers=f'127.0.0.1:{other.bt}')
        except urllib.error.HTTPError as e: print('   addPeers', e.code)
    def quit(s, wait=25):
        t = time.time(); s.post('app/shutdown')
        try: return s.p.wait(wait), time.time() - t
        except subprocess.TimeoutExpired: s.p.kill(); s.p.wait(); return 'did not end', wait
    def kill(s): s.p.kill(); s.p.wait()
    def stop(s):
        if s.p and s.p.poll() is None: s.kill()
apps = []
def app(name, extra=''): a = App(name, extra); apps.append(a); return a
R = random.Random(5)
work += time.strftime("-%H%M%S"); os.makedirs(work)
def seeds():
    d = os.path.join(work, 'seeds'); big = os.path.join(d, 'Великий файл – 測試 & 100% #1.bin'); os.makedirs(d, exist_ok=True)
    open(big, 'wb').write(R.randbytes(30_000_000))
    many = os.path.join(d, "Багато файлів 'і' теки"); 
    for i in range(300):
        f = os.path.join(many, f'тека {i%7}', f'{i} файл ({i}) émoji🎬.txt'); os.makedirs(os.path.dirname(f), exist_ok=True); open(f, 'wb').write(R.randbytes(i * 97))
    return d, big, many
def transfer():
    d, big, many = seeds(); (t1, h1), (t2, h2) = make(big), make(many, 16384)
    f1 = os.path.join(work, 'Великий торент & 1.torrent'); open(f1, 'wb').write(t1)
    a, b = app('дім A'), app('B with spaces')
    say(True, 'start', f"{a.start():.1f} s, {b.start():.1f} s, version {a.get('app/version')}")
    a.add([t1, t2], savepath=d); say(a.until(h1, lambda t: t['progress'] == 1) and a.until(h2, lambda t: t['progress'] == 1), 'the seeder finds its files complete')
    say(b.give('--skip-dialog', 'true', '--category', 'Кіно', f1) == 0, 'second start hands a file over')
    x = b.until(h1, lambda t: True); say(x and x['category'] == 'Кіно', 'added, with its category', x and x['category'])
    b.post('transfer/setDownloadLimit', limit=6_000_000); b.peer(h1, a)
    x = b.until(h1, lambda t: t['progress'] > .3); say(x, 'downloads'); b.kill(); say(True, 'killed in the middle')
    t = b.start(); x = b.until(h1, lambda t: t['state'] not in ('checkingResumeData', 'checkingDL')); say(x, 'comes back after being killed', f"{t:.1f} s, {x and x['state']} {x and x['progress']:.2f}")
    b.post('transfer/setDownloadLimit', limit=0); b.peer(h1, a); say(b.until(h1, lambda t: t['progress'] == 1), 'completes afterwards')
    say(same(big, os.path.join(b.dir, 'got', os.path.basename(big))), 'the file is the same')
    b.give('--skip-dialog', 'true', '--save-path', os.path.join(work, 'Інша тека'), f'magnet:?xt=urn:btih:{h2}&x.pe=127.0.0.1:{a.bt}')
    b.until(h2, lambda t: True); b.peer(h2, a); say(b.until(h2, lambda t: t['progress'] == 1), 'a magnet link with 300 files completes')
    say(same(many, os.path.join(work, 'Інша тека', os.path.basename(many))), 'all 300 are the same, names too')
    # a spoiled file is found and mended
    b.post('torrents/stop', hashes=h1); time.sleep(1); b.quit(); f = os.path.join(b.dir, 'got', os.path.basename(big))
    with open(f, 'r+b') as o: o.seek(9_000_000); o.write(b'\0' * 300_000)
    b.start(); b.post('torrents/recheck', hashes=h1); x = b.until(h1, lambda t: .5 < t['progress'] < 1 and 'checking' not in t['state']); say(x, 'a spoiled file is found by checking', x and f"{x['progress']:.3f}")
    b.post('torrents/start', hashes=h1); b.peer(h1, a); say(b.until(h1, lambda t: t['progress'] == 1) and same(big, f), 'and mended')
    r = b.quit(); say(r[0] == 0, 'ends when asked', r); r = a.quit(); say(r[0] == 0, 'the other too', r)
    os.remove(f); b.start(); x = b.until(h1, lambda t: t['state'] in ('missingFiles', 'error')); say(x, 'a missing file is told after a start', x and x['state']); r = b.quit(); say(r[0] == 0, 'ends', r)
def ending():
    """What is there after the system has ended the program, and when one start follows another at once."""
    d, big, many = seeds(); t1, h1 = make(big); a, b = app('A'), app('B'); a.start(); b.start()
    a.add([t1], savepath=d); a.until(h1, lambda t: t['progress'] == 1)
    b.post('transfer/setDownloadLimit', limit=5_000_000); b.add([t1]); b.until(h1, lambda t: True); b.peer(h1, a); x = b.until(h1, lambda t: t['progress'] > .3)
    t = time.time(); switch_off(b.p)
    try: code = b.p.wait(25)
    except subprocess.TimeoutExpired: code = 'still there'; b.kill()
    say(code == 0, 'ends with the system', f'{code}, {time.time()-t:.1f} s')
    b.start(); y = b.until(h1, lambda t: t['state'] != 'checkingResumeData'); say(y and y['progress'] >= x['progress'] * .8, 'and has kept its progress', y and f"{x['progress']:.2f} then {y['progress']:.2f}")
    b.post('transfer/setDownloadLimit', limit=0); b.peer(h1, a); say(b.until(h1, lambda t: t['progress'] == 1), 'and goes on')
    # A link is not lost when the program just ends.
    b.add([benc({'info': {'length': 655360, 'name': f'n{i}', 'piece length': 16384, 'pieces': R.randbytes(800)}}) for i in range(500)], stopped='true'); time.sleep(1)
    b.post('app/shutdown'); time.sleep(.15); old = b.p
    b.p = subprocess.Popen([exe, '--profile', b.dir, '--hidden', '--skip-dialog', 'true', 'magnet:?xt=urn:btih:' + 'c' * 40], stderr=b.err, stdout=b.err)
    old.wait(60); time.sleep(1); x = b.until('c' * 40, lambda t: True, 40) if wait_for(b) else None
    say(x, 'a link given while the one before ends is taken by the next')
    r = b.quit(); say(r[0] == 0, 'ends', r)
    if not W and os.getuid() != 0:
        c = app('no'); shutil.rmtree(c.conf); os.chmod(os.path.dirname(c.conf), 0o500)
        c.p = subprocess.Popen([exe, '--profile', c.dir], stderr=subprocess.PIPE); time.sleep(4); c.p.kill(); e = c.p.stderr.read().decode(); os.chmod(os.path.dirname(c.conf), 0o700)
        say('Cannot start' in e and 'already' not in e, 'a folder that cannot be written is told as that', e.strip()[:120])
def wait_for(s, wait=40):
    t = time.time()
    while time.time() - t < wait:
        try: s.get('app/version'); return True
        except OSError: time.sleep(.2)
def switch_off(p):
    if not W: p.terminate(); return
    import ctypes; from ctypes import wintypes as w; u = ctypes.windll.user32; found = []
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def each(h, l):
        n = w.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(n))
        if n.value == p.pid: found.append(h)
        return True
    u.EnumWindows(each, 0)
    for h in found: u.PostMessageW(h, 0x11, 0, 0) # WM_QUERYENDSESSION, as every window of a program gets it
def broken():
    d, big, many = seeds(); t1, h1 = make(big); t2, h2 = make(many, 16384)
    a = app('broken'); a.start(); a.add([t1, t2], savepath=d); a.until(h1, lambda t: t['progress'] == 1); a.until(h2, lambda t: t['progress'] == 1)
    for name, body in (('empty', b''), ('noise', R.randbytes(5000)), ('cut', t2[:len(t2)//2]), ('deep', b'l' * 200000), ('negative', b'd4:infod6:lengthi-5e4:name1:a12:piece lengthi16384e6:pieces0:ee')):
        f = os.path.join(work, name + '.torrent'); open(f, 'wb').write(body); a.give('--skip-dialog', 'true', f); time.sleep(.4)
        say(a.p.poll() is None and len(a.list()) == 2, f'a bad torrent file ({name}) does no harm')
    evil, he = make(big); evil = evil.replace('Великий'.encode(), b'../../../../ab'); a.add([evil]); time.sleep(1); x = [t for t in a.list().values() if t['hash'] not in (h1, h2)]
    say(all('..' not in t['content_path'].replace('\\', '/').split('/') for t in x), 'a name with ../ does not leave the folder', [t['content_path'][-60:] for t in x])
    for t in x: a.post('torrents/delete', hashes=t['hash'], deleteFiles='false')
    say(a.give('--skip-dialog', 'true', 'magnet:?xt=urn:btih:zz') == 0 and a.p.poll() is None, 'a bad link does no harm')
    if W: # names are given to programs, but never as commands
        bat, ran = os.path.join(work, 'run.bat'), os.path.join(work, 'ran.txt'); open(bat, 'w').write(f'@echo %~2>>"{ran}"\n')
        a.post('app/setPreferences', json=json.dumps({'autorun_on_torrent_added_enabled': True, 'autorun_on_torrent_added_program': f'"{bat}" x "%N"'})); new = []
        for n in ('good name', f'bad&echo hacked', 'bad" & echo hacked', '%PATH%'): t = benc({'info': {'length': 5, 'name': n, 'piece length': 16384, 'pieces': R.randbytes(20)}}); a.add([t], stopped='true'); new.append(hashlib.sha1(t[7:-1]).hexdigest()); time.sleep(.7)
        x = open(ran).read().split('\n') if os.path.exists(ran) else []; say(x == ['good name', ''], 'a batch file runs for good names only', x)
        a.post('app/setPreferences', json=json.dumps({'autorun_on_torrent_added_enabled': False})); a.post('torrents/delete', hashes='|'.join(new), deleteFiles='false'); time.sleep(.5)
    say(a.give(*[f'magnet:?xt=urn:btih:{i:040x}&dn={"n"*20}' for i in range(1, 200)], '--skip-dialog', 'true', '--add-stopped', 'true') == 0, '199 links at once are handed over'); time.sleep(2)
    say(len(a.list()) == 201, 'and added', len(a.list())); r = a.quit(); say(r[0] == 0, 'ends', r)
    store = os.path.join(a.dir, 'torrent-quick', 'data', 'BT_backup'); one = os.path.join(store, h1 + '.fastresume'); print('  ', len(os.listdir(store)), 'files kept')
    b = open(one, 'rb').read(); open(one, 'wb').write(b[:len(b)//3]); open(os.path.join(store, 'a' * 40 + '.fastresume'), 'wb').write(R.randbytes(99))
    a.start(); time.sleep(1); n = len(a.list()); say(n >= 200, 'spoiled notes of one torrent leave the others', n); r = a.quit(); say(r[0] == 0, 'ends', r)
    for f in ('window.ini',): open(os.path.join(a.conf, f), 'wb').write(R.randbytes(3000))
    a.start(); say(True, 'starts with spoiled window.ini'); r = a.quit(); say(r[0] == 0, 'ends', r)
def many():
    N = 3000; ts = []
    for i in range(N): info = {'length': 16384 * 40, 'name': f'торент {i}', 'piece length': 16384, 'pieces': R.randbytes(800)}; ts.append(benc({'info': info}))
    a = app('many', 'Session\\QueueingSystemEnabled=false'); a.start(); t = time.time()
    for i in range(0, N, 100): a.add(ts[i:i+100], stopped='true' if i % 200 else 'false')
    while len(a.list()) < N and time.time() - t < 60: time.sleep(.5)
    say(len(a.list()) == N, f'{N} torrents are added', f'{time.time()-t:.1f} s'); t = time.time(); a.get('app/version'); say(time.time() - t < 1, 'still answers', f'{time.time()-t:.3f} s')
    r = a.quit(60); say(r[0] == 0, 'ends', r); s = a.start(wait=60); t = time.time()
    while len(a.list()) < N and time.time() - t < 60: time.sleep(.3)
    say(len(a.list()) == N, 'all come back', f'{s + time.time() - t:.1f} s'); a.post('torrents/delete', hashes='all', deleteFiles='true'); t = time.time()
    while a.list() and time.time() - t < 60: time.sleep(.3)
    say(not a.list(), 'all are removed', f'{time.time()-t:.1f} s'); r = a.quit(); say(r[0] == 0, 'ends', r)
for p in parts or ['transfer', 'broken', 'ending', 'many']:
    try: globals()[p]()
    except Exception: say(False, p + ' stopped', traceback.format_exc())
    finally:
        for a in apps: a.stop()
for a in apps:
    e = open(os.path.join(a.dir, 'err.txt'), 'rb').read().decode(errors='replace') if os.path.exists(os.path.join(a.dir, 'err.txt')) else ''
    if e.strip(): print('-- said by', os.path.basename(a.dir), '\n', '\n '.join(dict.fromkeys(e.splitlines()).keys())[:1500])
print('FAILED:' if bad else 'ALL GOOD', bad or '')
sys.exit(bool(bad))
