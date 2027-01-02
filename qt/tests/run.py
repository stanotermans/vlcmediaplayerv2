# The Vela Player (formerly VLC Redesign) test suite: the v2.x tests (tests/*.mjs, issues #16 #36 #37 #40 #41 #42 #43 #44 #46 #47 #50 #51,
# recording, snapshots, migration) as scenarios for the Qt app. Each scenario starts the app with a fresh profile,
# runs test steps (VLCR_OPEN, see Main.qml testStep) that write "name=value" lines with log:<expression> to
# VLCR_LOG, quits after a screenshot (VLCR_SHOT) and checks those values and the files the app made.
#   python qt/tests/run.py <app> <test media (make-media.sh)> [--vlc <libVLC folder>] [--ffmpeg <ffmpeg>]
#                          [--soundfont <sf2/sf3>] [--out <folder>] [name …]
# The app's own libVLC, FFmpeg and SoundFont are used when it is a packaged app; for a development build pass them.
import argparse, functools, re, http.server, json, os, shutil, socket, socketserver, subprocess, sys, tempfile, threading, time, wave

ap = argparse.ArgumentParser()
ap.add_argument('app'); ap.add_argument('media')
ap.add_argument('--vlc'); ap.add_argument('--ffmpeg'); ap.add_argument('--soundfont'); ap.add_argument('--out')
ap.add_argument('only', nargs='*')
A = ap.parse_args()
sys.stdout.reconfigure(encoding="utf-8", errors="replace")
MEDIA = os.path.abspath(os.path.join(A.media, 'media'))
OUT = os.path.abspath(A.out or tempfile.mkdtemp(prefix='vlcr-tests-'))
os.makedirs(OUT, exist_ok=True)

# the HLS stream (and anything else in <media>/web) over HTTP
class Quiet(http.server.SimpleHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'   # like real servers (libVLC's HLS stalls on Python's default HTTP/1.0)
    def log_message(self, *a): pass
    # #128: under /guarded/ only with the referrer and user agent that "Open in VLC" gives (as on streaming sites)
    def do_GET(self):
        if self.path.startswith('/guarded/'):
            if self.headers.get('Referer') != 'https://example.test/page' or 'TestBrowser' not in (self.headers.get('User-Agent') or ''):
                GUARD['denied'] += 1
                self.send_response(403); self.send_header('Content-Length', '0'); self.end_headers(); return
            GUARD['allowed'] += 1
            self.path = self.path[len('/guarded'):]
        if self.path.startswith('/mark'):   # (how many pieces were asked for by then; the first time once every byte was given: libVLC can look at the end of a file first, and then "all is here" comes too early)
            t = time.time()
            while self.path == '/mark0' and time.time() - t < 15 and not (len(PIECES['got']) == 2 and all(sum(g.values()) >= os.path.getsize(f) for f, g in list(PIECES['got'].items()))): time.sleep(0.05)
            PIECES[self.path[1:]] = PIECES['asked']; d = b'ok'; self.send_response(200); self.send_header('Content-Length', str(len(d))); self.end_headers(); self.wfile.write(d); return
        if self.path.startswith('/live/'):   # #167: a live channel: its last 40 seconds, which move on with the clock
            n = self.path[len('/live/'):].split('?')[0]; last = int((44 + time.time() - LIVE['t0']) // 2)
            if n.endswith('.m3u8'):
                d = ('#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:2\n#EXT-X-MEDIA-SEQUENCE:%d\n' % (last - 20) + ''.join('#EXTINF:2.0,\ns%03d.ts\n' % k for k in range(last - 20, last))).encode()
            else:
                f = os.path.join(A.media, 'web', 'live', n); k = int(n[1:4])
                if k < last - 22 or not os.path.exists(f): self.send_response(404); self.send_header('Content-Length', '0'); self.end_headers(); return
                d = open(f, 'rb').read()
            self.send_response(200); self.send_header('Content-Type', 'application/vnd.apple.mpegurl' if n.endswith('.m3u8') else 'video/mp2t'); self.send_header('Content-Length', str(len(d))); self.end_headers(); self.wfile.write(d); return
        if self.path.startswith('/refused/'):   # (the start is given, the rest refused: an address that expired)
            self.send_response(403); self.send_header('Content-Length', '0'); self.end_headers(); return
        # #163: under /pieces/ as YouTube does: only a request for a small piece is answered (and one fails now and then)
        if self.path.startswith('/pieces/'):
            r = re.match(r'bytes=(\d+)-(\d+)$', self.headers.get('Range') or '')
            f = os.path.join(A.media, 'web', self.path[len('/pieces/'):])
            if not r or int(r[2]) - int(r[1]) >= 1 << 18:
                PIECES['refused'] += 1
                self.send_response(403); self.send_header('Content-Length', '0'); self.end_headers(); return
            PIECES['asked'] += 1
            if PIECES['asked'] % 5 == 3:
                self.send_response(503); self.send_header('Content-Length', '0'); self.end_headers(); return
            size = os.path.getsize(f); a = int(r[1]); b = min(int(r[2]), size - 1)
            if a <= b: PIECES.setdefault('got', {}).setdefault(f, {})[a] = b - a + 1
            with open(f, 'rb') as h: h.seek(a); d = h.read(b - a + 1)
            self.send_response(206); self.send_header('Content-Type', 'video/mp4'); self.send_header('Content-Range', f'bytes {a}-{b}/{size}')
            self.send_header('Content-Length', str(len(d))); self.end_headers(); self.wfile.write(d); return
        return super().do_GET()
LIVE = {'t0': 0}
GUARD = {'denied': 0, 'allowed': 0}
PIECES = {'refused': 0, 'asked': 0}
class Server(socketserver.ThreadingTCPServer):
    daemon_threads = True
    def handle_error(self, *a): pass   # players drop connections when they have enough
httpd = Server(('127.0.0.1', 0), functools.partial(Quiet, directory=os.path.join(A.media, 'web')))
threading.Thread(target=httpd.serve_forever, daemon=True).start()
WEB = 'http://127.0.0.1:%d' % httpd.server_address[1]

def js(s): return json.dumps(s)   # a string inside a step, e.g. a path for set:recDir=…

def run(name, steps, extra_env=None, profile=None, _again=0):
    """Starts the app, returns the logged values ({ name: [values] }) and the profile folder."""
    prof = profile or os.path.join(OUT, name, 'profile')
    if not profile: shutil.rmtree(prof, ignore_errors=True)   # every test starts from a fresh profile
    os.makedirs(prof, exist_ok=True)
    os.makedirs(os.path.join(OUT, name), exist_ok=True)
    log = os.path.join(OUT, name, 'log.txt')
    if os.path.exists(log): os.remove(log)
    ms = 1500 + sum(int(s[5:]) if s.startswith('wait:') else 60 if s.startswith('set:') else 500 for s in steps)
    extra = sum(int(s.split(':')[1]) for s in steps if s.startswith('until:'))   # (the longest those may take; the app quits after its last step)
    env = dict(os.environ, VLCR_TEST_DATE='2026-03-03T12:00:00', VLCR_USER_DATA=prof, VLCR_FOLDER=MEDIA, VLCR_NO_IMPORT='1', VLCR_LOG=log,
               VLCR_OPEN=';'.join(['set:language="en"', 'set:volume=0', 'set:cleanTitles=false'] + steps),   # (cleanTitles: the tests know files by their names)   # (volume 0: the test tones are no fun to hear)
               VLCR_SHOT=os.path.join(OUT, name, 'shot.png'), VLCR_SHOT_MS=str(ms))
    for k, v in (('VLCR_VLC', A.vlc), ('VLCR_FFMPEG', A.ffmpeg), ('VLCR_SOUNDFONT', A.soundfont)):
        if v: env[k] = os.path.abspath(v)
    env.pop('VLCR_PLAY', None)
    env.update(extra_env or {})
    for k in [k for k, v in env.items() if v is None]: env.pop(k)   # (None: leave that variable out)
    cmd = [A.app] if not A.app.endswith('.app') else [os.path.join(A.app, 'Contents', 'MacOS', os.path.basename(A.app)[:-4])]
    args = env.pop('ARGS', ''); cmd += args.strip('\n').split('\n') if '\n' in args else args.split()   # (extra_env ARGS: arguments for the app; one per line when they hold spaces)
    p = subprocess.Popen(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try: out = p.communicate(timeout=(ms + extra) / 1000 + 60)[0]
    except subprocess.TimeoutExpired:   # it hangs: what its threads do (macOS), and what it printed
        if sys.platform == 'darwin':
            subprocess.run(['sample', str(p.pid), '2', '-file', os.path.join(OUT, name, 'hang.txt')], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
        p.kill(); out = p.communicate()[0]
        with open(os.path.join(OUT, name, 'output.txt'), 'wb') as f: f.write(out)
        raise
    with open(os.path.join(OUT, name, 'output.txt'), 'wb') as f: f.write(out)
    if p.returncode == 3 and os.environ.get('VLCR_SCREEN') and _again < 5:   # not on the test screen: again
        print('      ( not on the test screen:', (out.decode('utf-8', 'replace').strip().splitlines() or ['?'])[-1][:200], ')')
        return run(name, steps, extra_env, profile, _again + 1)
    vals = {}
    if os.path.exists(log):
        for line in open(log, encoding='utf-8'):
            k, _, v = line.rstrip('\n').partition('=')
            vals.setdefault(k, []).append(v)
    return vals, prof

# ---------- the scenarios ----------
TESTS = []
def test(fn): TESTS.append(fn); return fn

class Check:
    def __init__(self, name, vals): self.name, self.vals, self.fails = name, vals, []
    def get(self, k, i=-1):
        v = self.vals.get(k)
        return v[i] if v else None
    def ok(self, cond, what):
        if not cond: self.fails.append(what)
    def eq(self, k, want, i=-1): v = self.get(k, i); self.ok(v == str(want), f'{k} = {v!r}, want {want!r}')
    def near(self, k, want, tol, i=-1):
        v = self.get(k, i)
        try: good = abs(float(v) - want) <= tol
        except (TypeError, ValueError): good = False
        self.ok(good, f'{k} = {v!r}, want {want} ± {tol}')
    def more(self, k, low, i=-1):
        v = self.get(k, i)
        try: good = float(v) > low
        except (TypeError, ValueError): good = False
        self.ok(good, f'{k} = {v!r}, want more than {low}')
    def has(self, k, part, i=-1): v = self.get(k, i); self.ok(v is not None and part in v, f'{k} = {v!r}, want it to contain {part!r}')

PLAY = lambda f, w=2000: [f'play:{f}', f'wait:{w}']

@test
def library(c):
    v, _ = run(c.name, ['view:videos', 'wait:1500', 'log:"items="+library.items.length', 'log:"folders="+pg.cards.filter(e => e.kind === "folder").length',
                        'view:music', 'log:"music="+vis.length', 'view:videos', 'query:surround', 'log:"found="+vis.map(i => i.name).join(",")',
                        'log:"nat="+["ep11", "Ep2", "ep1", "ep10", "ep2b"].sort(Lib.natCompare).join(",")'])
    c.vals = v
    c.eq('items', 9); c.eq('folders', 1); c.eq('music', 2); c.eq('found', 'surround.mp4')
    c.eq('nat', 'ep1,Ep2,ep2b,ep10,ep11')   # #62: numbers in their order

@test
def playback(c):
    c.vals, _ = run(c.name, PLAY('video.mp4', 2500) + ['log:"playing="+player.playing', 'log:"time="+player.time', 'log:"length="+player.length',
                    'log:"size="+player.frameSize.width+"x"+player.frameSize.height', 'log:"frames="+player.framesShown', 'pause', 'wait:300',
                    'log:"playing="+player.playing', 'log:"error="+player.error', 'log:"buffer=" + player.testBars().size'])
    c.eq('playing', 'true', 0); c.more('time', 1000); c.near('length', 12000, 300); c.eq('size', '640x360'); c.more('frames', 10)
    c.eq('buffer', '640x360')   # (the frames at the picture's own size: libVLC offered 640 × 386 and stretched the picture to it)
    c.eq('playing', 'false'); c.eq('error', '')

@test
def keys(c):   # #37: the skip keys, mute, speed
    c.vals, _ = run(c.name, ['set:jump=5'] + PLAY('video.mp4', 1500) + ['pause', 'seek:2', 'wait:600', 'key:ArrowRight', 'wait:700', 'log:"t="+player.time',
                    'key:ArrowLeft', 'wait:700', 'log:"t="+player.time', 'key:m', 'log:"muted="+player.muted', 'key:]', 'log:"rate="+player.rate',
                    'key:j', 'key:j', 'log:"delay="+Settings.values.audioDelay',
                    'seek:2', 'wait:500', 'key:Ctrl+ArrowRight', 'wait:700', 'log:"tmin="+player.time', 'key:Alt+ArrowLeft', 'wait:700', 'log:"t5="+player.time'])
    c.near('t', 7000, 400, 0); c.near('t', 2000, 400, 1); c.eq('muted', 'true'); c.more('rate', 1.01); c.eq('delay', -20)   # #58: 10 ms steps
    c.near('tmin', 11500, 500); c.near('t5', 0, 400)   # #70: Ctrl+→ 1 min (to the end of 12 s), Alt+← 5 min (to the start)

@test
def ab_repeat(c):   # #42 (libVLC reports the time in steps: B can be seen up to ~0.5 s late)
    c.vals, _ = run(c.name, PLAY('video.mp4', 1000) + ['ab:1-2', 'wait:3500', 'log:"t="+player.time', 'wait:1100', 'log:"t="+player.time'])
    for i in (0, 1): c.ok(700 <= float(c.get('t', i) or -1) <= 2700, f't = {c.get("t", i)}, want 1–2 s, it should loop (without A-B it is past 4 s)')

@test
def chapters(c):   # #40: chapters from the file, jumping, bookmarks
    c.vals, _ = run(c.name, PLAY('chapters.mkv', 1500) + ['log:"chapters="+pb.chapters().map(x => x.title).join(",")', 'pause', 'seek:0.5', 'wait:500',
                    'key:N', 'wait:700', 'log:"t="+player.time', 'bookmark:7.5', 'log:"bookmarks="+pb.bookmarks().length', 'key:N', 'wait:700', 'log:"t="+player.time'])
    c.eq('chapters', 'One,Two,Three'); c.near('t', 3000, 400, 0); c.eq('bookmarks', 1); c.near('t', 6000, 400, 1)

@test
def subtitles(c):   # the .srt next to the video, and the embedded track
    c.vals, _ = run(c.name, PLAY('video.mp4', 2500) + ['log:"tracks="+sb.tracks.length', 'log:"active="+sb.active', 'log:"now="+sb.now',
                    'play:tracks.mkv', 'wait:2500', 'log:"tracks2="+sb.tracks.length', 'log:"audio="+player.audioTracks().filter(x => x.id >= 0).length',
                    'log:"atrack="+player.audioTrack()', 'key:b', 'wait:600', 'log:"atrack="+player.audioTrack()'])
    c.more('tracks', 0); c.eq('active', 0); c.has('now', 'Hello from the test subtitles'); c.more('tracks2', 0); c.eq('audio', 2)
    c.ok(c.get('atrack', 0) != c.get('atrack', 1), f'audio track did not change ({c.get("atrack", 0)} → {c.get("atrack", 1)})')

@test
def lyrics(c):   # #41
    c.vals, _ = run(c.name, ['view:music'] + PLAY('song.flac', 3500) + ['log:"lines="+(sb.lyrics ? sb.lyrics.length : 0)', 'log:"synced="+sb.synced',
                    'log:"now="+player.time+" "+sb.lyricIndex', 'log:"playing="+player.playing'])
    c.eq('lines', 3); c.eq('synced', 'true'); c.eq('playing', 'true')
    t, idx = (c.get('now') or '-1 -9').split()   # the line for the moment it was asked (lines at 1, 3 and 5 s)
    want = sum(int(t) + 50 >= ms for ms in (1000, 3000, 5000)) - 1   # a line shows 50 ms early (Subtitles.lineAt)
    c.ok(int(idx) == want and want >= 0, f'lyric line {idx} at {t} ms, want {want}')

KARAOKE = """[Script Info]
ScriptType: v4.00+

[V4+ Styles]
Format: Name, Fontname, Fontsize
Style: Default,Arial,40

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
Dialogue: 0,0:00:06.00,0:00:07.00,Default,,0,0,0,,{\\k50}La, {\\K50}<b> & é
Dialogue: 0,0:00:01.00,0:00:05.00,Default,,0,0,0,,{\\an8\\k50}Ka{\\k50}ra{\\kf100}o{\\k20}{\\ko180}ke
Dialogue: 1,0:00:01.00,0:00:05.00,Default,,0,0,0,,{\\k50}Ka{\\k50}ra{\\kf100}o{\\k20}{\\ko180}ke
Dialogue: 0,0:00:01.00,0:00:01.50,Default,,0,0,0,fx,{\\k50}Ka
Comment: 0,0:00:02.00,0:00:03.00,Default,,0,0,0,,not a line
Dialogue: 0,0:00:12.00,0:00:13.00,Default,,0,0,0,,spoken\\Nline
"""

@test
def karaoke(c):   # #178: a song's .ass with karaoke times: the lyrics view, syllable by syllable, also in an old code page and next to a .lrc; without those times it is a subtitle, as for a video
    d = os.path.join(OUT, c.name + '-files'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d); src = os.path.join(A.media, 'extra', 'seek.mp3')
    for n in ('one', 'two'): shutil.copy(src, os.path.join(d, n + '.mp3'))
    shutil.copy(os.path.join(MEDIA, 'video.mp4'), os.path.join(d, 'film.mp4'))
    open(os.path.join(d, 'one.lrc'), 'w').write('[00:01.00]from the lrc\n')
    for n, t in (('one', KARAOKE), ('two', re.sub(r'\\k[fo]?\d+', '', KARAOKE, flags=re.I)), ('film', KARAOKE)): open(os.path.join(d, n + '.ass'), 'w', encoding='cp1252').write(t)
    S = lambda k: 'log:"%s=" + sb.karaoke + " " + sb.lyricsOn + " " + sb.tracks.length + " " + sb.active' % k
    # (what lights up, against the time libVLC gives; two of its steps of about 0.27 s apart at most)
    watch = 'log:(sb.sungChanged.connect(() => sb.lyricIndex === 0 && sb.sung && player.log("at" + sb.sung + "=" + player.time)), "watch")'
    c.vals, _ = run(c.name, ['set:subEncoding="1252"', watch, 'playfile:' + os.path.join(d, 'one.mp3'), 'until:9000:player.time > 3600', S('one'), 'log:"lines=" + JSON.stringify(sb.lyrics.map(l => [l.t, l.text, l.syl ? l.syl.map(s => [+s.t.toFixed(2), s.x]) : 0]))',
                             'log:(player.pause(), "hold")', 'wait:700', 'log:"held=" + sb.lyricIndex + " " + sb.sung', 'log:(pb.seekTo(1.2), "back")', 'wait:700', 'log:"back=" + sb.lyricIndex + " " + sb.sung',
                             'playfile:' + os.path.join(d, 'two.mp3'), 'wait:1500', S('two'), 'playfile:' + os.path.join(d, 'film.mp4'), 'wait:1500', S('film')])
    c.eq('one', 'true true 0 -1'); c.eq('two', 'false false 1 0'); c.eq('film', 'false false 1 0'); c.eq('held', '0 4')
    c.ok(c.get('back') in ('0 1', '0 2'), f'back at 1.2 s: {c.get("back")}')
    c.eq('lines', '[[1,"Karaoke",[[1,"Ka"],[1.5,"ra"],[2,"o"],[3.2,"ke"]]],[6,"La, <b> & é",[[6,"La, "],[6.5,"<b> & é"]]],[7,"",0],[12,"spoken line",0]]')
    for n, ms in ((2, 1500), (3, 2000), (4, 3200)): c.ok(abs(int(c.get('at%d' % n, 0) or -9999) - ms) < 400, f'syllable {n} lit up at {c.get("at%d" % n, 0)} ms, sung at {ms}')

@test
def fast(c):   # #46: hold for 2× speed
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + ['log:(pb.fastStart(0), "rate="+player.rate)', 'wait:300', 'log:"rate="+player.rate',
                    'log:(pb.fastEnd(), "end")', 'wait:300', 'log:"rate="+player.rate'])
    c.near('rate', 2, 0.01, 1); c.near('rate', 1, 0.01, 2)

@test
def surround(c):   # #44
    c.vals, _ = run(c.name, PLAY('surround.mp4', 2500) + ['log:"ch="+pb.info.audio[0].ch', 'log:"playing="+player.playing', 'log:"error="+player.error'])
    c.eq('ch', 6); c.eq('playing', 'true'); c.eq('error', '')

@test
def midi(c):   # #36: MIDI through FluidSynth and the built-in SoundFont
    c.vals, _ = run(c.name, ['view:music'] + PLAY('tune.mid', 3000) + ['log:"playing="+player.playing', 'log:"time="+player.time', 'log:"error="+player.error'])
    c.eq('playing', 'true'); c.more('time', 500); c.eq('error', '')

@test
def hls(c):   # #16: a network stream
    c.vals, _ = run(c.name, [f'playfile:{WEB}/hls/index.m3u8', 'wait:5000', 'log:"playing="+player.playing', 'log:"time="+player.time',
                    'log:"size="+player.frameSize.width', 'log:"error="+player.error'])
    c.eq('playing', 'true'); c.more('time', 500); c.eq('size', 640); c.eq('error', '')

@test
def preview(c):   # #43: the storyboard for the timeline preview
    c.vals, _ = run(c.name, PLAY('video.mp4', 6000) + ['log:"frames="+pb.frames.board.filter(x => x).length', 'log:"near="+pb.frames.nearest(5)'])
    c.more('frames', 2); c.ok((c.get('near') or '') != '', 'no storyboard frame near 5 s')

@test
def playlists(c):   # #47 #50 #51: adding, moving, exporting, importing
    m3u = os.path.join(OUT, c.name, 'list.m3u8')
    c.vals, _ = run(c.name, ['view:videos', 'wait:1000', 'pladd:3', 'plmove', 'log:"pl="+library.playlists[0].srcs.map(s => s.split(/[\\\\/]/).pop()).join(",")',
                    f'log:"export="+library.exportPlaylist("Test", library.playlists[0].srcs, {js(m3u)})',
                    f'log:(library.addSources([{js(m3u)}], false, true), "count="+library.playlists.length)', 'wait:300',
                    'log:"imported="+library.playlists[library.playlists.length - 1].name+":"+library.playlists[library.playlists.length - 1].srcs.length'])
    c.eq('export', 'true')
    names = (c.get('pl') or '').split(',')
    c.ok(len(names) == 3, f'playlist has {names}, want 3 items')
    lines = [l for l in open(m3u, encoding='utf-8').read().splitlines() if l and not l.startswith('#')] if os.path.exists(m3u) else []
    c.ok(len(lines) == 3, f'exported playlist has {len(lines)} entries, want 3')
    c.eq('imported', 'Test:3')

@test
def recording(c):
    d = os.path.join(OUT, c.name, 'rec'); os.makedirs(d, exist_ok=True)
    c.vals, _ = run(c.name, [f'set:recDir={js(d)}'] + PLAY('video.mp4', 1000) + ['rec', 'wait:200', 'log:"recording="+player.recording', 'wait:5000', 'rec', 'wait:1500',
                    'log:"recording="+player.recording'])
    c.eq('recording', 'true', 0); c.eq('recording', 'false', 1)
    files = [f for f in os.listdir(d) if os.path.getsize(os.path.join(d, f)) > 20000]
    c.ok(files, f'no recording in {d}: {os.listdir(d)}')

@test
def snapshot(c):
    d = os.path.join(OUT, c.name, 'snap'); os.makedirs(d, exist_ok=True)
    c.vals, _ = run(c.name, [f'set:snapshotDir={js(d)}'] + PLAY('video.mp4', 1500) + ['pause', 'key:S', 'wait:800'])
    files = [f for f in os.listdir(d) if f.endswith('.png') and os.path.getsize(os.path.join(d, f)) > 1000]
    c.ok(files, f'no snapshot in {d}: {os.listdir(d)}')

@test
def settings_kept(c):   # settings and positions survive a restart
    v1, prof = run(c.name, ['set:accent="#3b82f6"', 'set:jump=30'] + PLAY('video.mp4', 1500) + ['pause', 'seek:6', 'wait:1000'])   # resume skips the first and the last 5 s
    c.vals, _ = run(c.name, ['log:"accent="+Settings.values.accent', 'log:"jump="+Settings.values.jump',
                             'log:"pos="+Math.round(library.positions[vis.find(i => i.name === "video.mp4").src] || 0)'], profile=prof)
    c.eq('accent', '#3b82f6'); c.eq('jump', 30); c.near('pos', 6, 1)

@test
def reset_settings(c):   # #157: "Reset all settings" asks first (also with the confirmations off), puts every setting back and leaves what the user made alone; kept after a restart
    BTN = '(function q(o) { return o.objectName === "resetAll" ? o : Array.from(o.children).map(q).find(x => x) || null })(settingsWin.contentItem)'
    SET = ['set:theme="light"', 'set:jump=30', 'set:confirmDialogs=false', 'set:vf.hue=40', 'set:keys={"mute":["X"]}', 'set:leftClick="none"', 'set:skipMode="skip"', 'set:sideHidden=true', 'set:audioDelay=300', 'set:eqOn=true', 'set:hwDecode="off"', 'set:powerSave=true',
           'set:networkHistory=["http://a.test/x"]', 'set:vfPresets={"Mine":{"hue":3}}', 'set:liveModel="small"', 'set:volume=0.01']
    SHOW = lambda k: 'log:"%s=" + JSON.stringify([Settings.values.theme, Settings.values.jump, Settings.values.confirmDialogs, Settings.values.vf.hue, Settings.values.keys, Settings.values.leftClick ?? null, Settings.values.skipMode, sideHidden, Settings.values.audioDelay, Settings.values.eqOn, Settings.values.hwDecode, Settings.values.powerSave])' % k
    KEPT = lambda k: 'log:"%s=" + JSON.stringify([Settings.values.networkHistory, Settings.values.vfPresets, Settings.values.liveModel, Settings.values.volume, (Settings.values.mediaFolders || []).length, library.playlists.some(p => p.name === "Mine")])' % k
    steps = ['log:(library.createPlaylist("Mine", [], ""), "x")'] + SET + ['log:(win.sideHidden = true, "x")'] + PLAY('video.mp4', 1500) + ['settings:general', 'wait:600',
             f'log:({BTN}.clicked(), "x")', 'wait:400', 'log:"asks=" + !!resetAsk', 'log:(resetAsk.done(null), "x")', 'wait:400', SHOW('no'),
             f'log:({BTN}.clicked(), "x")', 'wait:400', 'log:(resetAsk.done(true), "x")', 'wait:1800', SHOW('yes'), KEPT('kept'), 'log:"plays=" + player.playing + " " + player.videoSize.width', 'log:"again=" + Settings.resetAll().filter(k => k !== "sideHidden").length', 'wait:400']
    c.vals, prof = run(c.name, steps)
    want = '["dark",10,true,0,{},null,"files",false,0,false,"auto",false]'; kept = '[["http://a.test/x"],{"Mine":{"hue":3}},"small",0.01,1,true]'
    c.eq('asks', 'true'); c.ok((c.get('no') or '').startswith('["light",30,false,40'), f'cancelled: nothing changed: {c.get("no")}')
    c.eq('yes', want); c.eq('kept', kept); c.eq('plays', 'true 640'); c.eq('again', 0)
    v, _ = run(c.name + '-2', [SHOW('yes'), KEPT('kept')], profile=prof)   # (run sets language, volume and cleanTitles itself)
    c.ok(v.get('yes') == [want], f'after a restart: {v.get("yes")}'); c.ok('"Mine":{"hue":3}' in (v.get('kept') or [''])[0], f'kept after a restart: {v.get("kept")}')

@test
def resume_ask(c):   # #79: Resume set to Ask starts from the beginning and offers the saved place; Never starts over
    c.vals, _ = run(c.name, ['set:resumeMode="ask"'] + PLAY('video.mp4', 1500) + ['pause', 'seek:6', 'wait:800', 'play:video.mp4', 'wait:1500',
                    'log:"offer=" + Math.round(pb.resumeOffer)', 'log:"bar=" + resumeBar.visible', 'log:"t=" + player.time', 'resume', 'wait:800',
                    'log:"offer=" + Math.round(pb.resumeOffer)', 'log:"bar=" + resumeBar.visible', 'log:"t=" + player.time',
                    'set:resumeMode="never"', 'pause', 'seek:6', 'wait:800', 'play:video.mp4', 'wait:1500', 'log:"offer=" + Math.round(pb.resumeOffer)', 'log:"t=" + player.time'])
    c.eq('offer', 6, 0); c.eq('bar', 'true', 0); c.near('t', 2500, 1700, 0)   # from the beginning (each step takes 0.5 s), with the bar
    c.eq('offer', 0, 1); c.eq('bar', 'false', 1); c.near('t', 8000, 1300, 1)   # Resume: on from the saved place
    c.eq('offer', 0, 2); c.near('t', 2500, 1700, 2)                            # Never: from the beginning, no bar

@test
def shuffle_start(c):   # #135: what shuffle picks starts at the beginning (also with Ask: no bar); a file that is clicked still resumes
    SRC = 'library.items.find(i => i.name === "Show_S01E0%d.mp4").src'
    c.vals, _ = run(c.name, ['view:videos', 'dir:0', 'wait:800', 'play:Show_S01E01.mp4', 'wait:1500', 'set:shuffle=true', 'log:(library.setPosition(' + SRC % 2 + ', 6), "set")',
                             'log:(pb.step(1), "stepped")', 'wait:1500', 'log:"now=" + current.name + " " + player.time',
                             'set:resumeMode="ask"', 'log:(library.setPosition(' + SRC % 1 + ', 6), "set")', 'log:(pb.step(1), "stepped")', 'wait:1200', 'log:"ask=" + current.name + " " + pb.resumeOffer',
                             'set:resumeMode="always"', 'log:(library.setPosition(' + SRC % 2 + ', 6), "set")', 'play:Show_S01E02.mp4', 'wait:1500', 'log:"click=" + current.name + " " + player.time'])
    n, t = c.get('now').rsplit(' ', 1); c.ok(n == 'Show_S01E02.mp4' and 0 < int(t) < 4500, f'shuffle from the beginning: {n} at {t} ms')
    c.eq('ask', 'Show_S01E01.mp4 0')
    n, t = c.get('click').rsplit(' ', 1); c.ok(n == 'Show_S01E02.mp4' and int(t) >= 6000, f'clicked: resumes ({n} at {t} ms)')

@test
def midi_not_ffmpeg(c):   # #76: MIDI on the "always with FFmpeg" list still plays (with FluidSynth, not through FFmpeg)
    c.vals, _ = run(c.name, ['set:classicTypes="mid, tgv"', 'view:music'] + PLAY('tune.mid', 0) + ['until:9000:player.time > 500', 'log:"playing="+player.playing', 'log:"time="+player.time'])
    c.eq('playing', 'true'); c.more('time', 500)   # (as soon as it does: a slow build server starts later, and the tune lasts only 4 s)

@test
def side_kept(c):   # #91: a hidden sidebar stays hidden after a restart
    _, prof = run(c.name, ['wait:1800', 'log:(win.sideHidden = true, "hid")', 'wait:300'])
    c.vals, _ = run(c.name, ['wait:500', 'log:"hidden=" + win.sideHidden'], profile=prof)
    c.eq('hidden', 'true')

@test
def video_shape(c):   # #89: with "resize window to the video" on, a resized window takes the video's shape again
    c.vals, _ = run(c.name, ['set:fitWindow=true', 'size:1000x500'] + PLAY('video.mp4', 1500) + ['size:1000x900', 'wait:1200',
                    'log:"ratio=" + Math.round(playerView.height / playerView.width * 1000)'])
    c.near('ratio', 563, 25)   # (640x360)

@test
def holidays(c):   # the pixel cat dresses up: which day is which holiday, only while nothing plays, and off with the setting
    days = {'2026-12-31': 'newyear', '2027-01-01': 'newyear', '2027-01-02': '', '2027-02-14': 'valentine', '2027-03-28': 'easter', '2027-03-29': 'easter', '2027-03-30': '',
            '2024-03-31': 'easter', '2038-04-25': 'easter', '2027-10-24': '', '2027-10-25': 'halloween', '2027-10-31': 'halloween', '2027-12-17': '', '2027-12-18': 'christmas', '2027-12-26': 'christmas', '2027-12-27': ''}
    dutch = {'2027-04-27': 'kingsday', '2025-04-26': 'kingsday', '2025-04-27': '', '2027-12-05': 'sinterklaas'}   # (2025: the 27th was a Sunday)
    at = lambda d, nl: f'Holidays.at(new Date("{d}T12:00:00"), {nl})'
    c.vals, _ = run(c.name, ['log:"none=" + Holidays.key + holidayCat.visible']
        + ['log:"days=" + [' + ','.join(at(d, 'false') for d in days) + '].join()', 'log:"dutch=" + [' + ','.join(at(d, 'true') for d in dutch) + '].join()', 'log:"notdutch=" + [' + ','.join(at(d, 'false') for d in dutch) + '].join()']
        + ['log:(Holidays.testDate("2027-12-25T12:00:00"), "xmas=" + Holidays.key + " " + holidayCat.visible)', 'log:(win.showPlayer(), "in=" + win.inPlayer)', 'wait:900', 'log:"stage=" + playerView.holidayStage.active + " " + (playerView.holidayStage.t > 0.3) + " " + !!playerView.pixelCat.hat',
           'log:(playerView.pixelCat.play(), "trick=" + playerView.pixelCat.trick)', 'wait:2600', 'log:"done=" + playerView.pixelCat.trick', 'log:(Holidays.testDate("2026-12-31T23:59:50"), "count=" + (Holidays.countdown > 0 && Holidays.countdown <= 10))',
           'until:14000:Holidays.now.getDate() === 1', 'log:"next=" + Holidays.key + " " + Holidays.countdown + " " + Holidays.greeting', 'view:videos', 'log:(win.showBrowser(), "cat=" + holidayCat.visible)', 'log:"why=" + [win.inPlayer, !!win.current, body.bare, win.selectedItems.length, main.width, main.visible, nav.view].join()']
        + PLAY('video.mp4', 600) + ['log:"plays=" + playerView.holidayStage.active + " " + holidayCat.visible', 'log:(pb.stop(), "stopped=" + holidayCat.visible)', 'set:holidays=false', 'log:"off=" + Holidays.key + holidayCat.visible'])
    fit = 'playerView.holidayStage.says.y + playerView.holidayStage.says.height <= playerView.holidayStage.hatTop + 0.5 || !playerView.holidayStage.says.visible'
    days2 = ('2027-01-01', '2027-02-14', '2027-03-28', '2027-10-31', '2027-12-25')
    v, _ = run(c.name + '_fit', ['log:(win.showPlayer(), "in")'] + sum([[f'size:{w}x{h}', 'wait:350'] + [f'log:(Holidays.testDate("{d}T12:00:00"), "fit=" + ({fit}) + " {w}x{h} {d} " + playerView.holidayStage.says.visible)' for d in days2] + [f'log:(Holidays.testDate("2026-12-31T23:59:30"), "fit=" + ({fit}) + " {w}x{h} count")'] for w, h in ((1343, 658), (900, 560), (1280, 984), (700, 640))], []))
    bad = [x for x in v.get('fit', []) if not x.startswith('true')]
    c.ok(len(v.get('fit', [])) == 24 and not bad and sum(x.endswith('true') for x in v['fit']) >= 15, f'the greeting above the hat (#168): {bad or v.get("fit")}')
    c.eq('none', 'false'); c.eq('days', ','.join(days.values())); c.eq('dutch', ','.join(dutch.values())); c.eq('notdutch', ',,,')
    c.eq('xmas', 'christmas true'); c.eq('stage', 'true true true'); c.eq('trick', 'holiday'); c.eq('done', ''); c.eq('count', 'true')
    c.eq('next', 'newyear 0 Happy New Year!'); c.ok(c.get('cat') == 'true', f'the cat is in the library: {c.get("cat")} (in the player, playing, bare, selected, width, shown, view: {c.get("why")})'); c.eq('plays', 'false false'); c.eq('stopped', 'true'); c.eq('off', 'false')

@test
def live_track(c):   # #174: live subtitles of the audio track you hear, not the file's first (here: silence), and of the other after a change
    models = os.environ.get('VLCR_WHISPER_MODELS', ''); f = os.path.join(A.media, 'extra', 'twotracks.mkv')
    if not models: return c.ok(True, 'no Whisper model given (VLCR_WHISPER_MODELS): skipped')
    if not os.path.exists(f): return c.ok(True, 'older test media: skipped')
    c.vals, _ = run(c.name, ['set:liveModel="tiny"', 'set:liveLang="en"', 'set:audioLang="en"', f'playfile:{f}', 'until:9000:player.time > 400 && player.audioTracks().length > 2', 'log:"heard=" + sb.heardTrack()', 'log:(sb.startLive(), player.pause(), "x")',
                             'until:90000:(sb.cues || []).length > 0', 'log:"n=" + (sb.cues || []).length', 'log:(player.play(), "z")', 'log:(player.setAudioTrack(player.audioTracks().filter(x => x.id >= 0)[0].id), "y")', 'until:9000:sb.liveTrack === 0', 'log:"then=" + sb.liveTrack + " " + (sb.cues || []).length'])
    c.eq('heard', '1'); c.more('n', 0); c.eq('then', '0 0')

@test
def live_slow(c):   # #174: a Whisper model that can't keep up (every piece takes 8 s longer, at 4x speed): still lines, a word about it, and off at once; then on again
    models = os.environ.get('VLCR_WHISPER_MODELS', ''); src = os.path.join(A.media, 'extra', 'speech.wav')
    if not models: return c.ok(True, 'no Whisper model given (VLCR_WHISPER_MODELS): skipped')
    if not os.path.exists(src) or not os.path.exists(os.path.join(models, 'ggml-tiny.bin')):
        return c.ok(not os.environ.get('CI'), f'no extra/speech.wav or no tiny model in {models}')
    f = os.path.join(OUT, c.name + '.wav'); w = wave.open(src, 'rb'); o = wave.open(f, 'wb')   # (440 s of it; without FFmpeg, which the CI doesn't give)
    o.setparams(w.getparams()); o.writeframes(w.readframes(w.getnframes()) * 40); o.close(); w.close()
    c.vals, _ = run(c.name, ['set:liveModel="tiny"', 'set:liveLang="en"', f'playfile:{f}', 'wait:1500', 'log:(pb.ab = { a: null, b: null, slow: 0 }, sb.live.tooSlow.connect(() => { pb.ab.slow++ }), "hook")', 'log:(player.rate = 4, sb.startLive(), "on=" + sb.liveOn)',
                             'until:100000:pb.ab.slow > 0', 'log:"slow=" + pb.ab.slow + " " + ((sb.cues || []).length > 2)', 'log:(player.rate = 1, pb.ab.t = Date.now(), sb.toggleLive(), "off=" + sb.live.running + " " + (Date.now() - pb.ab.t < 500))',
                             'log:(sb.startLive(), "again=" + sb.live.running)', 'wait:1500', 'log:(sb.toggleLive(), "end=" + sb.live.running)'],
                    extra_env={'VLCR_WHISPER_MODELS': models, 'VLCR_WHISPER_CPU': '1', 'VLCR_TEST_WHISPER_SLOW': '8'})
    c.eq('on', 'true'); c.eq('slow', '1 true'); c.eq('off', 'false true'); c.eq('again', 'true'); c.eq('end', 'false')

@test
def live_shape(c):   # #89: while the window is resized it keeps the video's shape (Windows: WM_SIZING; Linux: our own edges)
    ratio = lambda s, f=1: f'Math.round(({s}.height - (win.height - playerView.height) * {f}) / ({s}.width - (win.width - playerView.width) * {f}) * 1000)'
    steps = ['set:fitWindow=true', 'size:1000x500'] + PLAY('video.mp4', 1500) + [
        'log:"edge=" + ' + ratio('win.lockedSize(Qt.RightEdge, 1200, 500)'),
        'log:"corner=" + ' + ratio('win.lockedSize(Qt.BottomEdge | Qt.RightEdge, 1200, 300)'),
        'log:"top=" + ' + ratio('win.lockedSize(Qt.TopEdge, 1000, 800)')]
    if sys.platform == 'win32':
        d = 'Screen.devicePixelRatio'
        steps += [f'log:"win=" + ' + ratio(f'frame.sizingAt(2, 1200 * {d}, 500 * {d})', d),
                  f'log:"wincorner=" + ' + ratio(f'frame.sizingAt(4, 900 * {d}, 900 * {d})', d)]
    c.vals, _ = run(c.name, steps)
    for k in ('edge', 'corner', 'top') + (('win', 'wincorner') if sys.platform == 'win32' else ()): c.near(k, 563, 8)   # (640x360)

@test
def max_whole_screen(c):   # #95: a maximised window that covers the whole screen (no taskbar) is not taken for fullscreen
    if sys.platform == 'darwin': return   # (#108: a Mac window has the system's zoom; on a small screen it has nothing to zoom to)
    c.vals, _ = run(c.name, ['wait:1800', 'log:(win.toggleMax(), "max")', 'wait:900', 'view:music', 'wait:900',
                    'log:"max=" + win.maximized + " fs=" + win.fullscreen'] + PLAY('video.mp4', 1200) + [
                    'log:"fsMode=" + win.fsMode', 'fs', 'wait:900', 'log:"fs=" + win.fullscreen', 'fs', 'wait:900',
                    'log:"back=" + win.maximized + " fs=" + win.fullscreen'])
    c.eq('max', 'true fs=false'); c.eq('fsMode', 'false'); c.eq('fs', 'true'); c.eq('back', 'true fs=false')

@test
def side_l_key(c):   # #91: a hidden sidebar stays hidden when L goes from the player to the library and back
    S = 'log:"side=" + win.sideHidden + " " + Settings.values.navExpanded + " " + Math.round(side.width) + " rail=" + rail.width'
    c.vals, _ = run(c.name, ['set:autoHideSide=true', 'wait:1500', 'log:(win.sideHidden = true, "hid")', 'wait:400', S] + PLAY('video.mp4', 1200) + [
                    'key:l', 'wait:600', S, 'key:l', 'wait:600', 'key:l', 'wait:600', S, 'key:Ctrl+3', 'wait:600', S,
                    'key:l', 'wait:600', 'log:(win.sideToggle(), "peek")', 'wait:500', 'log:"peek=" + Math.round(side.width)',
                    'log:(win.sideToggle(), "unpeek")', 'key:l', 'wait:600', S])
    c.eq('peek', 250)
    for i in range(5): c.ok((c.get('side', i) or '').startswith('true') and ' 0 ' in (c.get('side', i) or ''), f"sidebar shows: {c.get('side', i)}")

@test
def lyrics_snap(c):   # #96: fullscreen lyrics, then the window manager takes the window out of fullscreen and tiles it
    c.vals, _ = run(c.name, ['set:fitWindow=true', 'size:1000x600', 'view:music'] + PLAY('song.flac', 2500) + ['fs', 'wait:900',
                    'log:(win.normalWin(), win.y = win.screen.virtualY, win.height = Math.min(win.screen.height, Screen.desktopAvailableHeight), "tiled")', 'wait:1500',   # (as high as its own screen allows, as a window manager tiles)
                    'log:"lock=" + win.lockAspect', 'log:"win=" + win.visible + " " + win.visibility', 'log:"h=" + (win.height === Math.min(win.screen.height, Screen.desktopAvailableHeight))',
                    'log:"tiled=" + win.tiled + " " + win.corner'])
    c.eq('lock', 0); c.eq('win', 'true 2')
    if sys.platform == 'win32': c.eq('h', 'true')   # (the height the window manager gave it is kept; macOS keeps it under its menu bar)
    if sys.platform.startswith('linux'): c.eq('tiled', 'true 0')

@test
def preview_av1(c):   # #94: AV1 videos (YouTube downloads) get a storyboard and a thumbnail (FFmpeg with dav1d)
    f = os.path.join(A.media, 'extra', 'av1.mkv')
    if not os.path.exists(f): return c.ok(not os.environ.get('CI'), 'no extra/av1.mkv in the test media (no AV1 encoder?)')
    c.vals, _ = run(c.name, [f'playfile:{f}', 'wait:6000', 'log:"frames="+pb.frames.board.filter(x => x).length', 'log:"playing="+player.playing'])
    c.more('frames', 2); c.eq('playing', 'true')

@test
def audio_sync(c):   # #119, #133, #134: what libVLC does to the sound to stay in time. After quick seeks in an MP3, at 2× and in
    # ordinary play: never more than 0.3 % faster or slower (VLC 3 went up to several percent: the pitch dropped for seconds),
    # and nothing thrown away or silenced (3.2.23's patch flushed: the sound dropped out). Read from the log of Vela's core.
    f = os.path.join(A.media, 'extra', 'seek.mp3')
    if not os.path.exists(f): return c.ok(not os.environ.get('CI'), 'no extra/seek.mp3 in the test media')
    # (seeking at 2×, VLC itself throws the sound that is late away once per seek: allowed, not more)
    cases = (('mp3 seeks', 0, [f'playfile:{f}', 'wait:2000', 'seek:8', 'wait:200', 'seek:14', 'wait:200', 'seek:20', 'wait:200', 'seek:26', 'wait:5000']),
             ('2x seeks', 2, [f'playfile:{f}', 'wait:1500', 'log:(player.rate = 2, "fast")', 'wait:1500', 'seek:10', 'wait:300', 'seek:30', 'wait:4000']),
             ('video', 0, PLAY('video.mp4', 9000)))
    for name, drops, steps in cases:
        vlog = os.path.join(OUT, c.name, name.replace(' ', '_') + '.txt')
        if os.path.exists(vlog): os.remove(vlog)
        run(c.name, ['set:logLevel="info"', f'set:logFile={js(vlog)}', 'set:logOn=true', 'wait:300'] + steps)
        text = open(vlog, encoding='utf-8', errors='replace').read() if os.path.exists(vlog) else ''
        rs = [(int(m.group(1)), int(m.group(2))) for m in re.finditer(r'resampling ([+-]\d+) Hz of (\d+)', text)]
        started = re.findall(r'(up|down)-sampling', text)
        # (what the drift correction throws away: a flush or silence, as 3.2.23's patch did. Not VLC's own "buffer too late:
        # dropped", for a buffer that came seconds late because the machine stalled, as a test machine sometimes does)
        dropped = [l for l in text.splitlines() if re.search(r'flushing|playing silence', l)]
        late = [l for l in text.splitlines() if 'buffer too late' in l]
        if late: print(f'      {name}: {len(late)} buffer(s) the machine delivered too late: {late[0][-70:]}')
        c.ok(not started or rs, f'{name}: libVLC resampled but the core does not say how much (not Vela\'s patched core?)')
        worst = max([abs(r) * 1000.0 / rate for r, rate in rs] or [0])
        c.ok(worst <= 3.01, f'{name}: resampling up to {worst / 10:.2f} % (at most 0.3 %)')
        c.ok(len(dropped) <= drops, f'{name}: sound thrown away or silenced {len(dropped)} times (at most {drops}): {dropped[:2]!r}')
        print(f'      {name}: {len(started)} corrections, at most {worst / 10:.2f} %, {len(dropped)} drops')

@test
def speed_change(c):   # #168: no gap in the sound when the speed changes: nothing thrown away, no silence (read from the log of Vela's core)
    f = os.path.join(A.media, 'extra', 'seek.mp3')
    if not os.path.exists(f): return c.ok(not os.environ.get('CI'), 'no extra/seek.mp3 in the test media')
    vlog = os.path.join(OUT, c.name, 'vlc.txt')
    if os.path.exists(vlog): os.remove(vlog)
    rates = [1.1, 1.2, 1.4, 1.6, 1.8, 1, 0.8, 1, 2, 1]
    c.vals, _ = run(c.name, ['set:logLevel="info"', f'set:logFile={js(vlog)}', 'set:logOn=true', 'wait:300', f'playfile:{f}', 'wait:2500'] +
                    sum([[f'log:(player.rate = {r}, "r")', 'wait:1200'] for r in rates], []) + ['log:"end=" + player.time + " " + player.playing'])
    text = open(vlog, encoding='utf-8', errors='replace').read() if os.path.exists(vlog) else ''
    gaps = [l for l in text.splitlines() if re.search(r'flushing|playing silence', l)]
    e = (c.get('end') or '0 false').split()
    c.ok(e[1] == 'true' and int(e[0]) > 12000, f'it plays on: {e}')
    c.ok(len(gaps) <= 1, f'{len(gaps)} gaps in the sound at {len(rates)} changes of the speed: {[l[-70:] for l in gaps[:3]]}')
    print(f'      {len(gaps)} gaps at {len(rates)} changes')

@test
def read_aloud(c):   # #138: each new subtitle line goes to the voice (Qt's silent "mock" engine here), formatting removed;
    # pausing stops it; the film's sound is lowered while it speaks; off unloads it
    c.vals, _ = run(c.name, ['set:readAloud=true', 'set:readDuck=40'] + PLAY('video.mp4', 1200) + ['seek:0.5', 'wait:2500',
                             'log:"loaded=" + !!readAloud', 'log:"engine=" + (readAloud ? readAloud.tts.engine : "-")',
                             'log:"spoken=" + (readAloud ? readAloud.spoken : "-")', 'log:"now=" + sb.now',
                             'log:"voices=" + (readAloud ? readAloud.voiceOptions.length : 0)', 'log:"duck=" + (readAloud ? readAloud.duckSeen : "-")',
                             'pause', 'wait:400', 'log:"paused=" + (readAloud ? readAloud.speaking : "-") + " " + pb.duck',
                             'set:readAloud=false', 'wait:400', 'log:"off=" + !!readAloud + " " + pb.duck'],
                    extra_env={'VLCR_TTS_ENGINE': 'mock'})
    c.eq('loaded', 'true'); c.eq('engine', 'mock')
    c.ok(c.get('spoken') in ('Hello from the test subtitles', 'Second line'), f'a subtitle line was read: {c.get("spoken")!r} (showing {c.get("now")!r})')
    c.eq('duck', '0.4')
    c.ok(int(c.get('voices') or 0) >= 2, f'voices offered: {c.get("voices")}')
    c.eq('paused', 'false 1'); c.eq('off', 'false 1')

@test
def accent_logo(c):   # the logo in the title bar and the window's icon (the taskbar) follow the accent colour, also when it changes
    c.vals, _ = run(c.name, ['nowait', 'set:accent="#3b82f6"', 'wait:1500', 'log:"t1=" + Theme.accentLogo.indexOf("3b82f6") + " " + Theme.sail', 'log:"i1=" + System.testIconColor(win)',
                             'set:accent="#f28c1b"', 'wait:400', 'log:"i2=" + System.testIconColor(win)', 'log:"t2=" + Theme.accentLogo.indexOf("f28c1b") + " " + Theme.sail'])
    c.ok(not (c.get('t1') or '-1').startswith('-1'), f'the title-bar logo in blue: {c.get("t1")}')
    c.eq('i1', '#3b82f6'); c.eq('i2', '#f28c1b'); c.ok((c.get('t2') or '').endswith('#141414'), f'a dark sail on orange: {c.get("t2")}')

@test
def max_volume_osd(c):   # #151: the OSD says what you hear: with the boost at 80 % and a maximum of 80 %, the bar goes to 100 % but the sound stays at 80 %
    c.vals, _ = run(c.name, ['set:volume=0.5', 'set:gain=80', 'set:maxVolume=80'] + PLAY('video.mp4', 1200) + ['key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp', 'key:ArrowUp',
                             'wait:200', 'log:"osd=" + osdText.text + " | " + pb.volume + " " + player.volume'])
    c.ok((c.get('osd') or '').startswith('Volume 80% (maximum) | 1 80'), f'the OSD and the sound: {c.get("osd")}')

@test
def max_volume(c):   # #139: the maximum volume holds for the bar, the keys and the wheel, and for the boost; lowering it lowers what plays
    c.vals, _ = run(c.name, ['set:volume=0.5', 'set:gain=100'] + PLAY('video.mp4', 1200) + ['set:maxVolume=80',
                             'log:(pb.setVol(1), "bar=" + pb.volume + " " + player.volume)', 'key:ArrowUp', 'wait:200', 'log:"key=" + pb.volume + " " + player.volume',
                             'set:gain=200', 'wait:200', 'log:"boost=" + pb.volume + " " + player.volume',
                             'set:maxVolume=200', 'set:gain=100', 'log:(pb.setVol(1), "free=" + pb.volume + " " + player.volume)'])
    c.eq('bar', '0.8 80'); c.eq('key', '0.8 80'); c.ok((c.get('boost') or '').endswith(' 80'), f'with the boost still at most 80: {c.get("boost")}'); c.eq('free', '1 100')

@test
def sub_sync_offset(c):   # #163: auto-sync works out the delay that lays the subtitles over the speech (subtitles 2.3 s early: +2.3), and gives up without speech
    cues, t = [], 3.0
    for i in range(25):
        l = 1.2 + (i * 7 % 5) * 0.4; cues.append({'s': round(t, 2), 'e': round(t + l, 2), 'h': 'x'}); t += l + 0.6 + (i * 3 % 4) * 0.7
    late = [{'s': q['s'] + 2.3, 'e': q['e'] + 2.5} for q in cues]
    early = [{'s': q['s'] - 4.15, 'e': q['e'] - 4.15} for q in cues]
    long = [{'s': q['s'] + 1.5, 'e': q['e'] + 1.5 + 1.0} for q in cues]   # (speech a second longer than each line: the starts decide)
    q = lambda v: json.dumps(v, separators=(',', ':'))
    c.vals, _ = run(c.name, ['wait:500', f'log:"late=" + sb.syncer.offset({q(cues)}, {q(late)}, 0, 70)', f'log:"early=" + sb.syncer.offset({q(cues)}, {q(early)}, 0, 70)',
                             f'log:"none=" + sb.syncer.offset({q(cues)}, [{{"s":10,"e":11}}], 0, 70)', f'log:"long=" + sb.syncer.offset({q(cues)}, {q(long)}, 0, 70)'])
    c.eq('late', '2.3'); c.eq('early', '-4.15'); c.eq('none', 'null'); c.eq('long', '1.5')

@test
def sub_sync(c):   # #163, #174: a subtitle file is synced by one click, with the speech detector (no Whisper model); stopping never holds the app up; without speech it says so
    import wave
    f = os.path.join(A.media, 'extra', 'speech.wav')
    if not os.path.exists(f): return c.ok(not os.environ.get('CI'), 'no extra/speech.wav in the test media')
    d = os.path.join(OUT, c.name, 'media'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    # the sample again and again, with pauses that differ: five minutes of talk; each time it is spoken is one subtitle line
    w = wave.open(f); rate, width, ch = w.getframerate(), w.getsampwidth(), w.getnchannels(); data = w.readframes(w.getnframes())
    if width == 2:   # (from where the talking starts)
        import array; q = array.array('h', data); k = next((i for i, x in enumerate(q) if abs(x) > 1500), 0) // ch * ch; data = q[k:].tobytes()
    one = len(data) / width / ch / rate
    talk = os.path.join(d, 'talk.wav'); quiet = os.path.join(d, 'quiet.wav'); lines, t = [], 0.0
    with wave.open(talk, 'wb') as o:
        o.setnchannels(ch); o.setsampwidth(width); o.setframerate(rate)
        for i in range(400):
            if t > 300: break
            pause = 1.5 + (i * 7 % 11) * 0.9; part = one * (0.35 + 0.13 * (i * 5 % 6))
            o.writeframes(b'\0' * (int(pause * rate) * width * ch)); t += int(pause * rate) / rate
            n = int(part * rate); o.writeframes(data[:n * width * ch]); lines.append((t, t + n / rate)); t += n / rate
    with wave.open(quiet, 'wb') as o:
        o.setnchannels(ch); o.setsampwidth(width); o.setframerate(rate); o.writeframes(b'\0' * (rate * 60 * width * ch))
    def ts(x): x = max(0.0, x); return f'{int(x // 3600):02}:{int(x % 3600 // 60):02}:{int(x % 60):02},{int(round(x % 1 * 1000)) % 1000:03}'
    def srt(name, by):
        p = os.path.join(d, name); open(p, 'w', encoding='utf-8').write(''.join(f'{i + 1}\n{ts(a + by)} --> {ts(b + by)}\nline {i + 1}\n\n' for i, (a, b) in enumerate(lines) if a + by > 0)); return p
    late, early = srt('late.srt', 7.4), srt('early.srt', -12.6)
    go = lambda s: [f'log:(sb.addFile({js(s)}, true), "added")', 'until:5000:sb.canSync', 'wait:200', 'log:(sb.autoSync(), "sync=" + sb.syncing)', 'until:60000:!sb.syncing', 'log:"delay=" + sb.delay.toFixed(2)', 'log:"said=" + osdText.text', 'wait:100']
    c.vals, _ = run(c.name, [f'playfile:{talk}', 'wait:1500', 'seek:100', 'wait:300', 'pause', 'wait:200'] + go(late) + go(early) +
                    ['log:(sb.autoSync(), "again=" + sb.syncing + ((t, x) => " " + (Date.now() - t < 100) + " " + sb.syncing)(Date.now(), sb.autoSync()))', 'wait:500',
                     f'playfile:{quiet}', 'wait:1500'] + go(late)[:5] + ['wait:300', 'log:"none=" + osdText.text'], extra_env={'VLCR_WHISPER_LOG': '1'})
    ds = [float(x) for x in c.vals.get('delay', [])] + [0, 0]
    c.eq('sync', 'true')
    c.ok(abs(ds[0] + 7.4) <= 0.3 and abs(ds[1] - 12.6) <= 0.3, f'the delays found: {ds[:2]} (want -7.4 and 12.6): {c.vals.get("said")}')
    c.ok(c.get('again') == 'true true false', f'stopping is at once: {c.get("again")}')
    c.ok("Couldn't find" in (c.get('none') or ''), f'without speech it says so: {c.get("none")!r}')
    # half an hour, with subtitles made for another frame rate (they run away from the sound: 1.3 s at the start, 78 s at the end)
    film = os.path.join(d, 'film.wav'); part = wave.open(talk).readframes(10 ** 9); long, n = [], len(part) / width / ch / rate; k = 0; at = 0.0
    with wave.open(film, 'wb') as o:
        o.setnchannels(ch); o.setsampwidth(width); o.setframerate(rate)
        while at < 1830:
            gap = 2 + k * 1.7; o.writeframes(b'\0' * (int(gap * rate) * width * ch)); at += int(gap * rate) / rate
            o.writeframes(part); long += [(at + a, at + b) for a, b in lines]; at += n; k += 1
    q = 25 / 23.976; p = os.path.join(d, 'pal.srt'); open(p, 'w', encoding='utf-8').write(''.join(f'{i + 1}\n{ts((a - 1.3) / q)} --> {ts((b - 1.3) / q)}\nline {i + 1}\n\n' for i, (a, b) in enumerate(long)))
    v, _ = run(c.name + '_film', [f'playfile:{film}', 'wait:1500', 'pause'] + go(p) + ['log:"last=" + sb.cues[sb.cues.length - 1].s.toFixed(2)'], extra_env={'VLCR_WHISPER_LOG': '1'})
    got = float((v.get('delay') or ['0'])[-1]); end = float((v.get('last') or ['0'])[-1]) + got
    c.ok(abs(got - 1.3) <= 0.4 and abs(end - long[-1][0]) <= 0.5, f'another frame rate: delay {got} (want 1.3), the last line at {end:.2f} (want {long[-1][0]:.2f}): {v.get("said")}')

@test
def picture_stops(c):   # #171: a decoder that gives no more pictures while the sound goes on (libVLC shows the last one again and again): opened again there, the second time on the processor
    f = os.path.join(A.media, 'web', 'yt2', 'v.mp4')
    if not os.path.exists(f): return c.ok(True, 'older test media: skipped')
    stop = lambda k, said, most: [f'log:"{k}0=" + player.time', f'log:(player.testFreeze({said}), "freeze")', f'until:{most}:pb.stopped > {k == "b" and 1 or 0}', f'log:"{k}n=" + pb.stopped', 'until:8000:player.playing && player.framesShown > 5',
                                  f'log:"{k}1=" + player.time + " " + player.playing + " " + player.framesShown', f'log:"{k}hw=" + en.hwOn(current.src)']
    c.vals, _ = run(c.name, [f'playfile:{f}', 'until:9000:player.time > 5000'] + stop('a', 'true', 6000) + ['until:15000:player.stats().decoded > 260'] + stop('b', 'false', 16000))
    for k, n, least, what in (('a', '1', 0, 'it said so: at once, or within seconds'), ('b', '2', 5000, 'silently')):
        q = (c.get(k + '1') or '0 false 0').split()
        c.ok(c.get(k + 'n') == n and q[1] == 'true' and int(q[2]) > 5 and int(c.get(k + '0') or 0) + least < int(q[0]), f'{what}: opened again ({c.get(k + "n")}), it goes on where it was: {c.get(k + "0")} to {q}')
    if sys.platform == 'win32': c.ok(c.get('ahw') == 'true' and c.get('bhw') == 'false', f'the graphics card first, then the processor: {c.get("ahw")} {c.get("bhw")}')

@test
def audio_delay(c):   # #181: up to 30 s; a large change goes on at once from the same place (opened again), paused stays paused; music ignores more than a second
    f = os.path.join(A.media, 'web', 'yt2', 'v.mp4')
    if not os.path.exists(f): return c.ok(True, 'older test media: skipped')
    mark = lambda n: f'log:(pb.ab = {{ a: null, b: null, t: player.time, at: Date.now() }}, "{n}0=" + pb.ab.t)'
    c.vals, _ = run(c.name, ['set:audioDelay=-500', f'playfile:{f}', 'until:15000:player.time > 12000', 'key:j', 'log:"n=" + Settings.values.audioDelay', 'wait:600', 'log:"small=" + (player.framesShown > 200) + " " + player.audioDelayNow()',
        mark('a'), 'log:(pb.nudgeAudio(-40000), "far")', 'log:"lo=" + Settings.values.audioDelay', 'log:"o=" + osdText.text', 'wait:400', 'until:9000:player.framesShown > 20 && player.time > pb.ab.t', 'log:"a1=" + player.time + " " + player.audioDelayNow() + " " + (Date.now() - pb.ab.at)',
        'log:(player.pause(), "pause")', 'wait:700', mark('b'), 'log:(pb.nudgeAudio(99999), "far")', 'log:"hi=" + Settings.values.audioDelay', 'wait:2500', 'log:"b1=" + player.time + " " + player.audioDelayNow() + " " + player.playing',
        'log:(player.play(), "play")', 'until:9000:player.time > pb.ab.t + 1000', 'log:"c1=" + player.time + " " + player.playing + " " + pb.stopped'] + [f'playfile:{os.path.join(A.media, "media", "song.flac")}', 'wait:1500', 'log:"music=" + player.audioDelayNow() + " " + Settings.values.audioDelay'])
    c.eq('n', -510); c.eq('small', 'true -510'); c.eq('lo', -30000); c.ok('-30000 ms' in (c.get('o') or ''), f'it says so: {c.get("o")!r}')
    num = lambda k, i=0: int(((c.get(k) or '').split() + ['-1'] * 3)[i])
    c.ok(0 < num('a1') - num('a0') < num('a1', 2) + 700 and num('a1', 1) == -30000, f'earlier: on from the same place: {c.get("a0")} to {c.get("a1")}')
    c.ok(abs(num('b1') - num('b0')) < 700 and (c.get('b1') or '').endswith(' 30000 false'), f'later, paused: the same place, still paused: {c.get("b0")} to {c.get("b1")}')
    c.ok(1000 < num('c1') - num('b0') < 9000 and (c.get('c1') or '').endswith(' true 0'), f'plays on from there: {c.get("b0")} to {c.get("c1")}')
    c.eq('hi', 30000); c.eq('music', '0 30000')

@test
def delay_typed(c):   # #181: the slider goes to 10 s, the box takes up to 30; keys and the wheel go on from there, and the thumb stays on the track
    find = '(f => f(f, quick))((f, o) => o.label === "Audio delay" && o.setValue ? o : Array.from(o.children || []).reduce((r, k) => r || f(f, k), null))'
    edit = f'(f => f(f, {find}))((f, o) => o.commit ? o : Array.from(o.children || []).reduce((r, k) => r || f(f, k), null))'
    T = lambda n, t: [f'log:({edit}.forceActiveFocus(), {edit}.text = "{t}", {edit}.accepted(), "typed")', 'wait:100', f'log:"{n}=" + Settings.values.audioDelay + " " + {find}.p.toFixed(2) + " " + {edit}.text']
    S = lambda n, e: [f'log:({find}.{e}, "s")', f'log:"{n}=" + Settings.values.audioDelay']
    c.vals, _ = run(c.name, PLAY('video.mp4', 500) + ['quick:audio', 'wait:600'] + T('a', '-15500') + S('b', 'stepBy(-10)') + S('c', 'stepBy(100)') + T('d', '99999') + S('e', 'stepBy(10)') + S('f', 'setValue(12000)') + S('g', 'stepBy(10)') + T('h', '250'))
    c.eq('a', '-15500 0.00 -15500 ms'); c.eq('b', -15510); c.eq('c', -15410); c.eq('d', '30000 1.00 +30000 ms'); c.eq('e', 30000); c.eq('f', 10000); c.eq('g', 10000); c.eq('h', '250 0.51 +250 ms')

@test
def delay_wait(c):   # #181: where it can't be opened again (live) the picture waits for the sound: that is no decoder that stopped
    f = os.path.join(A.media, 'web', 'yt2', 'v.mp4')
    if not os.path.exists(f): return c.ok(True, 'older test media: skipped')
    if sys.platform == 'darwin': return c.ok(True, 'the build server waits far longer than the delay: skipped')
    c.vals, _ = run(c.name, ['set:hwDecode="off"', f'playfile:{f}', 'until:15000:player.stats().decoded > 260', 'log:(player.setAudioDelay(-10000), "far")', 'wait:14000', 'log:"stops=" + pb.stopped + " " + player.playing'])
    c.eq('stops', '0 true')

@test
def pause_card(c):   # #171, #163: pausing leaves the graphics card's decoder alone: it ran out of room, gave up, and the picture stood still after the pause
    f = os.path.join(A.media, 'web', 'yt2', 'v.mp4')
    if not os.path.exists(f): return c.ok(True, 'older test media: skipped')
    vlog = os.path.join(OUT, c.name, 'vlc.txt')
    if os.path.exists(vlog): os.remove(vlog)
    n = 14
    c.vals, _ = run(c.name, ['set:logLevel="info"', f'set:logFile={js(vlog)}', 'set:logOn=true', 'wait:300', f'playfile:{f}', 'until:9000:player.time > 1500'] +
                    sum([['pause', f'wait:{1400 + i * 17}', 'log:(player.play(), "play")', f'wait:{300 + i * 41}'] for i in range(n)], []) +
                    ['log:"a=" + player.framesShown', 'wait:1500', 'log:"b=" + player.framesShown', 'log:"stops=" + pb.stopped'])
    text = open(vlog, encoding='utf-8', errors='replace').read() if os.path.exists(vlog) else ''
    bad = [l for l in text.splitlines() if re.search(r'allocation failed|critical error|map source surface|gave up', l)]
    c.ok(not bad, f'{len(bad)} errors of the decoder at {n} pauses: {[l[-70:] for l in bad[:3]]}')
    c.ok(int(c.get('b') or 0) > int(c.get('a') or 0) + 15, f'the picture goes on: {c.get("a")} to {c.get("b")}'); c.eq('stops', '0')
    print('      ' + ('on the graphics card' if 'for hardware decoding' in text else 'on the processor (no graphics card that decodes this)'))

@test
def live_subs(c):   # #132: live subtitles: Whisper (tiny model) writes what is said in a speech sample as a subtitle track (paused: it works ahead), which can be saved as .srt
    f = os.path.join(A.media, 'extra', 'speech.wav')
    models = os.environ.get('VLCR_WHISPER_MODELS', '')
    if not models: return c.ok(True, 'no Whisper model given (VLCR_WHISPER_MODELS): skipped')
    if not os.path.exists(f) or not os.path.exists(os.path.join(models, 'ggml-tiny.bin')):
        return c.ok(not os.environ.get('CI'), f'no extra/speech.wav or no tiny model in {models}')
    srt = os.path.join(OUT, c.name, 'live.srt')
    if os.path.exists(srt): os.remove(srt)
    c.vals, _ = run(c.name, ['set:liveModel="tiny"', 'set:liveLang="en"', f'playfile:{f}', 'wait:3000', 'pause', 'seek:0', 'wait:300', 'log:(sb.startLive(), "on=" + sb.liveOn + " " + sb.live.running)', 'until:180000:/country[^]*ask|ask[^]*country/i.test((sb.cues || []).map(x => x.h).join(" "))', 'wait:1000',   # (macOS: ggml compiles Metal's shaders first, or works on the processor; how long differs per machine)
                             'log:"text=" + (sb.cues || []).map(x => x.h).join(" ")', 'log:"times=" + (sb.cues || []).map(x => x.s.toFixed(1) + "-" + x.e.toFixed(1)).join(",")',
                             f'log:"saved=" + sb.live.saveSrt({js(srt)}, sb.cues || [])', 'log:(sb.toggleLive(), "off=" + sb.live.running)'],
                    extra_env=dict({'VLCR_WHISPER_MODELS': models, 'VLCR_WHISPER_LOG': '1'}, **({'VLCR_WHISPER_CPU': '1'} if os.environ.get('CI') and sys.platform == 'darwin' else {})))   # (the CI's Macs: a virtual GPU)
    c.eq('on', 'true true')
    text = c.get('text').lower()
    c.ok('country' in text and 'ask' in text, f'what is said: {c.get("text")!r} ({c.get("times")})')
    c.ok(c.get('saved') == 'true' and os.path.exists(srt) and '-->' in open(srt, encoding='utf-8').read(), f'saved as .srt: {c.get("saved")}')
    c.eq('off', 'false')

@test
def black_bars(c):   # #137: black bars inside the picture are found and cut off (when switched on); a dark start does not cut the picture for good
    E = os.path.join(A.media, 'extra')
    if not os.path.exists(os.path.join(E, 'letterbox.mp4')): return c.ok(not os.environ.get('CI'), 'no extra/letterbox.mp4 in the test media')
    CROP = 'JSON.stringify(player.autoCrop) + " " + Math.round(playerView.children[0].ch)'
    got = {}
    for name, on in (('letterbox', True), ('pillarbox', True), ('darkstart', True), ('letterbox', False)):
        v, _ = run(c.name + '-' + name + ('' if on else '-off'), [f'set:autoCrop={"true" if on else "false"}', 'playfile:' + os.path.join(E, name + '.mp4'), 'wait:9000', 'log:"crop=" + JSON.stringify(player.autoCrop)',
                   'log:"frame=" + player.frameSize.width + "x" + player.frameSize.height'])
        got[name + ('' if on else '-off')] = json.loads((v.get('crop') or ['{}'])[0])
    near = lambda d, t, b, l, r: all(abs(d.get(k, -99) - w) <= 2 for k, w in zip('tblr', (t, b, l, r)))   # (in the picture's pixels)
    c.ok(near(got['letterbox'], 44, 44, 0, 0), f"letterbox: {got['letterbox']}")
    c.ok(near(got['pillarbox'], 0, 0, 80, 80), f"pillarbox: {got['pillarbox']}")
    c.ok(near(got['darkstart'], 0, 0, 0, 0), f"dark start, then a full picture: {got['darkstart']}")
    c.ok(near(got['letterbox-off'], 0, 0, 0, 0), f"switched off: {got['letterbox-off']}")

@test
def ogg_seek(c):   # #114: seeking in an Ogg file lands where asked (it plays from its Matroska copy), paused stays paused
    f = os.path.join(A.media, 'extra', 'song.ogg')
    if not os.path.exists(f): return c.ok(not os.environ.get('CI'), 'no extra/song.ogg in the test media')
    c.vals, _ = run(c.name, [f'playfile:{f}', 'wait:3000', 'seek:40', 'wait:1200', 'log:"t=" + player.time', 'pause', 'wait:300',
                    'seek:20', 'wait:1200', 'log:"t=" + player.time', 'log:"playing=" + player.playing'])
    t1, t2 = (int(x) for x in c.vals.get('t', ['0', '0'])[:2])
    c.ok(40000 <= t1 <= 42500, f'seek to 40 s landed at {t1} ms'); c.ok(19800 <= t2 <= 20600, f'seek to 20 s (paused) landed at {t2} ms')
    c.eq('playing', 'false')

@test
def search_blur(c):   # #115: a click outside the search field takes the typing away from it (the keys work again)
    c.vals, _ = run(c.name, ['size:1200x700', 'view:videos', 'wait:800', 'log:(browser.search.input.forceActiveFocus(), "f=" + browser.search.input.activeFocus)',
                    'click:640,660', 'wait:300', 'log:"f=" + browser.search.input.activeFocus',
                    'log:"at=" + Math.round(browser.search.mapToItem(null, 30, 10).x) + "," + Math.round(browser.search.mapToItem(null, 30, 10).y)'])
    c.eq('f', 'true', 0); c.eq('f', 'false', 1)
    at = c.get('at')   # a click in the field itself keeps it
    c.vals, _ = run(c.name, ['size:1200x700', 'view:videos', 'wait:800', 'log:(browser.search.input.forceActiveFocus(), "f=" + browser.search.input.activeFocus)',
                    f'click:{at}', 'wait:300', 'log:"f=" + browser.search.input.activeFocus'])
    c.eq('f', 'true', 0); c.eq('f', 'true', 1)

@test
def repeat_one(c):   # #118: a song that resumed from its saved place and repeats starts again from the beginning
    song = js(os.path.join(MEDIA, 'song.flac'))
    c.vals, _ = run(c.name, ['view:music'] + PLAY('song.flac', 1000) + ['key:l', 'view:videos', 'wait:600'] + PLAY('video.mp4', 1000) + [f'log:(library.setPosition({song}, 4), "saved")', 'key:l', 'view:music', 'wait:600'] + PLAY('song.flac', 1000)
                    + ['log:"t=" + player.time', 'set:repeat="one"', 'wait:6000', 'log:"t=" + player.time', 'log:"playing=" + player.playing'])
    t0, t1 = (int(x) for x in c.vals.get('t', ['0', '0'])[:2])
    c.ok(4000 <= t0 <= 6500, f'resumed at {t0} ms'); c.ok(t1 < 4500, f'after repeating it played at {t1} ms (from the start: below 4500; back at the saved place it would be past 6000)')
    c.eq('playing', 'true')

@test
def jump_hold(c):   # #119: a held skip key adds its steps up and seeks at most every 250 ms
    c.vals, _ = run(c.name, ['set:jump=1'] + PLAY('video.mp4', 1500) + ['pause', 'seek:1', 'wait:500',
                    'log:(pb.key("ArrowRight", false, 0), pb.key("ArrowRight", true, 0), pb.key("ArrowRight", true, 0), "t=" + player.time)', 'wait:700', 'log:"t=" + player.time'])
    t0, t1 = (int(x) for x in c.vals.get('t', ['0', '0'])[:2])
    c.ok(1900 <= t0 <= 2100, f'the first press seeks at once ({t0} ms)'); c.ok(3900 <= t1 <= 4100, f'the repeats add up to +3 s ({t1} ms)')

@test
def bookmarks_panel(c):   # #120: Ctrl+Shift+B ("Ctrl+B") opens "Chapters and bookmarks"; Ctrl+B still adds a bookmark
    c.vals, _ = run(c.name, ['key:Ctrl+B', 'wait:300', 'log:"idle=" + win.dialogs'] + PLAY('video.mp4', 1500) + ['pause', 'seek:2', 'wait:400',
                    'key:Ctrl+b', 'wait:300', 'log:"marks=" + pb.bookmarks().length', 'key:Ctrl+B', 'wait:500', 'log:"open=" + win.dialogs'])
    c.eq('idle', 0); c.eq('marks', 1); c.eq('open', 1)

@test
def subs_expired(c):   # #121: a saved OpenSubtitles login that has run out is dropped at start, with "log in again"
    import base64
    prof = os.path.join(OUT, c.name, 'profile'); shutil.rmtree(prof, ignore_errors=True); os.makedirs(prof)
    b = lambda o: base64.urlsafe_b64encode(json.dumps(o).encode()).decode().rstrip('=')
    tok = b({'alg': 'HS256'}) + '.' + b({'exp': 1700000000, 'user_id': 1}) + '.sig'
    with open(os.path.join(prof, 'opensubtitles.json'), 'w') as f: json.dump({'base': 'https://api.opensubtitles.com/api/v1', 'token': tok, 'user': {'name': 'someone'}}, f)
    c.vals, _ = run(c.name, ['wait:500', 'log:"user=" + subs.user', 'log:"expired=" + subs.expired'], profile=prof)
    c.eq('user', ''); c.eq('expired', 'true')

@test
def setup_cleanup(c):   # #122: (Windows) an installer left in the temp folder by an update is removed after the start
    if sys.platform != 'win32': return c.ok(True, 'Windows only')
    tmp = os.path.join(OUT, c.name, 'temp'); shutil.rmtree(tmp, ignore_errors=True); os.makedirs(tmp)
    for f in ('Vela-Player-Setup-3.2.14-x64.exe', 'Vela-Player-Setup-3.2.15-x64.exe.part', 'other-Setup.exe'): open(os.path.join(tmp, f), 'w').close()
    run(c.name, ['wait:11500'], extra_env={'TEMP': tmp, 'TMP': tmp})
    c.ok(sorted(os.listdir(tmp)) == ['other-Setup.exe'], f'left in temp: {sorted(os.listdir(tmp))}')

@test
def no_gray_frames(c):   # #145: after seeks, frames with missing references (gray blocks) are not shown. A video without keyframes
                         # (intra refresh) has such frames after every seek; the frames shown are checked for flat mid-gray
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name); os.makedirs(d, exist_ok=True); f = os.path.join(d, 'ir.mkv'); fs = os.path.join(d, 'fs.txt')
    if os.path.exists(fs): os.remove(fs)
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'mandelbrot=size=640x360:rate=30', '-t', '20', '-c:v', 'libx264', '-preset', 'veryfast',
                    '-x264-params', 'intra-refresh=1:keyint=60', '-pix_fmt', 'yuv420p', f], check=True)
    steps = [f'playfile:{f}', 'wait:2000'] + [x for s in (6.3, 13.1, 3.7, 9.9) for x in (f'seek:{s}', 'wait:1200')]
    c.vals, _ = run(c.name, steps + ['log:"t=" + player.time'], extra_env={'VLCR_FRAMESTATS': fs})
    g = [float(l.split()[1]) for l in open(fs)] if os.path.exists(fs) else []
    c.ok(len(g) > 30, f'frames shown: {len(g)}'); c.ok(max(g or [1]) < 0.05, f'the grayest frame: {max(g or [1]):.3f} of the picture flat gray')
    v, _ = run(c.name + '_stream', [f'playfile:{WEB}/hls/index.m3u8', 'wait:4000', 'log:"opts=" + en.options(current.src).join(" ")'])
    c.ok('no-avcodec-corrupted' not in (v.get('opts') or [''])[-1], f'a stream keeps the way VLC does it: {v.get("opts")}')

@test
def plugin_cache(c):   # #142 (Windows): on the first start of a version libVLC rebuilds its plugin cache (so it matches the installed
                       # files and the plugins aren't all loaded at every start), and notes it; the next start leaves it alone
    if sys.platform != 'win32': return c.ok(True, 'Windows only')
    src = os.path.abspath(A.vlc) if A.vlc else os.path.join(os.path.dirname(os.path.abspath(A.app)), 'vlc')
    vlc = os.path.join(OUT, c.name, 'vlc'); shutil.rmtree(vlc, ignore_errors=True); shutil.copytree(src, vlc)
    note, dat = os.path.join(vlc, 'plugins', 'vela-cache.txt'), os.path.join(vlc, 'plugins', 'plugins.dat')
    if os.path.exists(note): os.remove(note)
    before = os.path.getmtime(dat) if os.path.exists(dat) else 0
    time.sleep(1.2)
    run(c.name, ['nowait', 'wait:9000'], extra_env={'VLCR_VLC': vlc})   # (time for a virus scanner that checks each of the ~300 copied plugins)
    first = os.path.getmtime(dat) if os.path.exists(dat) else 0
    c.ok(os.path.exists(note) and first > before, f'the cache was rebuilt and noted (note: {os.path.exists(note)}, plugins.dat newer: {first > before})')
    run(c.name, ['nowait', 'wait:2500'], extra_env={'VLCR_VLC': vlc})
    c.ok(os.path.exists(dat) and os.path.getmtime(dat) == first, 'the second start left the cache alone')

@test
def audio_language(c):   # #144: the preferred audio language picks that track; without it the file's first one plays
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name); os.makedirs(d, exist_ok=True); f = os.path.join(d, 'two.mkv')
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc=size=320x240:rate=25', '-f', 'lavfi', '-i', 'sine=frequency=440', '-f', 'lavfi', '-i', 'sine=frequency=880',
                    '-t', '8', '-map', '0', '-map', '1', '-map', '2', '-c:v', 'libx264', '-preset', 'ultrafast', '-c:a', 'aac', '-metadata:s:a:0', 'language=eng', '-metadata:s:a:1', 'language=nld', f], check=True)
    ask = 'log:"tracks=" + JSON.stringify(player.audioTracks()) + " active=" + player.audioTrack()'
    c.vals, _ = run(c.name, ['set:audioLang="Nederlands"', f'playfile:{f}', 'wait:2500', ask])
    v2, _ = run(c.name + '_none', [f'playfile:{f}', 'wait:2500', ask])
    def active(vals):
        s = (vals.get('tracks') or [''])[-1]; m = re.match(r'(\[.*\]) active=(-?\d+)$', s)
        if not m: return None, s
        tr = json.loads(m.group(1)); ids = [t['id'] for t in tr if t['id'] != -1]
        return (ids.index(int(m.group(2))) if int(m.group(2)) in ids else None), s
    a1, s1 = active(c.vals); a2, s2 = active(v2)
    c.ok(a1 == 1, f'with Nederlands the second (Dutch) track plays: {s1}'); c.ok(a2 == 0, f'without, the first: {s2}')
    # another track marked as the default one (libVLC keeps that in an MP4), a language only in the name, a commentary first
    kinds = {'mp4': ('def.mp4', ['-metadata:s:a:0', 'language=hin', '-metadata:s:a:1', 'language=eng', '-disposition:a:0', 'default', '-disposition:a:1', '0'], 1),
             'name': ('name.mkv', ['-metadata:s:a:0', 'title=Hindi 5.1', '-metadata:s:a:1', 'title=English 5.1'], 1),
             'comment': ('com.mkv', ['-metadata:s:a:0', 'language=eng', '-metadata:s:a:0', 'title=Commentary', '-metadata:s:a:1', 'language=eng'], 1),
             'none': ('none.mkv', ['-metadata:s:a:0', 'language=hin', '-metadata:s:a:1', 'language=fra'], 0)}
    st = ['set:audioLang="en"']
    for k, (n, meta, _) in kinds.items():
        g = os.path.join(d, n)
        subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-i', f, '-t', '6', '-map', '0', '-map_metadata', '-1', '-map_metadata:s:a:0', '-1', '-map_metadata:s:a:1', '-1', '-c', 'copy', *meta, g], check=True)
        st += [f'playfile:{g}', 'wait:1800', ask.replace('"tracks="', f'"{k}="')]
    v3, _ = run(c.name + '_kinds', st)
    for k, (_, _, want) in kinds.items():
        a, s = active({'tracks': v3.get(k) or ['']}); c.ok(a == want, f'{k}: track {want + 1} plays: {s}')

@test
def pip_alone(c):   # #143: I opens picture-in-picture, which stays on screen when the main window is minimised; I again closes it
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + ['key:i', 'wait:800', 'log:"open=" + pipOpen + " " + System.testShown(pip)', 'log:"sinks=" + (player.videoSink === null) + " " + (player.extraSink !== null)',
                    'log:(win.minimizeWin(), "min")', 'wait:1200', 'log:"min=" + System.testShown(win) + " " + System.testShown(pip)',
                    'log:"corner=" + (pip.x + pip.width > pip.screen.virtualX + pip.screen.width * 0.7) + " " + (pip.y + pip.height > pip.screen.virtualY + pip.screen.height * 0.6)',
                    'log:(win.raiseMain(), "back")', 'wait:800', 'log:(System.testKey(pip, Qt.Key_I, "i"), "k")', 'wait:600', 'log:"closed=" + pipOpen + " " + (player.videoSink !== null)',
                    'log:"btn=" + (win.inPlayer && Settings.values.titlePip !== false)',
                    'key:i', 'wait:800', 'log:(pip.width = 700, "wide")', 'wait:900', 'log:"shape=" + (pip.width / pip.height).toFixed(2) + " " + pip.aspect.toFixed(2)',
                    'log:(pip.dragResize(Qt.RightEdge, Qt.rect(pip.x, pip.y, pip.width, pip.height), 5000, 0), "drag")', 'wait:300',
                    'log:"edge=" + (pip.width / pip.height).toFixed(2) + " " + pip.aspect.toFixed(2) + " " + (pip.x + pip.width <= pip.screen.virtualX + pip.screen.width) + " " + (pip.y + pip.height <= pip.screen.virtualY + pip.screen.height)', 'key:i', 'wait:400'])
    c.eq('open', 'true true'); c.eq('min', 'false true'); c.eq('closed', 'false true')
    c.eq('sinks', 'true true')   # (only picture-in-picture gets frames, the main window none)
    c.eq('corner', 'true true')   # (it opens in the bottom-right corner of the screen)
    ed = (c.get('edge') or '0 1 x x').split(); c.ok(abs(float(ed[0]) - float(ed[1])) < 0.03 and ed[2:] == ['true', 'true'], f'dragging a side edge far: its shape, on the screen: {c.get("edge")}')
    sh = (c.get('shape') or '0 1').split(); c.ok(abs(float(sh[0]) - float(sh[1])) < 0.03, f'after a resize it keeps the shape of the video: {c.get("shape")}')

@test
def track_names(c):   # #146: track names lead with their language, also when the title is a website's name
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name); os.makedirs(d, exist_ok=True); f = os.path.join(d, 'named.mkv'); srt = os.path.join(d, 's.srt')
    open(srt, 'w').write('1\n00:00:00,500 --> 00:00:05,000\nHello\n')
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc=size=320x240:rate=25', '-f', 'lavfi', '-i', 'sine=frequency=440', '-f', 'lavfi', '-i', 'sine=frequency=880', '-i', srt,
                    '-t', '6', '-map', '0', '-map', '1', '-map', '2', '-map', '3', '-c:v', 'libx264', '-preset', 'ultrafast', '-c:a', 'aac', '-c:s', 'srt',
                    '-metadata:s:a:0', 'language=hin', '-metadata:s:a:0', 'title=1.targamovies.tw', '-metadata:s:a:1', 'language=eng',
                    '-metadata:s:s:0', 'language=eng', '-metadata:s:s:0', 'title=HDHub4u.Ag', f], check=True)
    c.vals, _ = run(c.name, [f'playfile:{f}', 'wait:3500', 'log:"subs=" + sb.tracks.map(t => t.label).join(" | ")',
                             'log:"audio=" + ((pb.info || {}).audio || []).map(a => System.trackLabel(a.label, a.lang)).join(" | ")',
                             'log:"vlc=" + System.vlcTrackLabel("1.targamovies.tw - [Hindi]") + " | " + System.vlcTrackLabel("Track 1 - [English]") + " | " + System.vlcTrackLabel("Track 2")'])
    c.eq('audio', 'Hindi — 1.targamovies.tw | English'); c.ok('English — HDHub4u.Ag' in (c.get('subs') or ''), f'subtitles: {c.get("subs")}')
    c.eq('vlc', 'Hindi — 1.targamovies.tw | English — Track 1 | Track 2')
    v, _ = run(c.name + '_files', ['nowait', 'wait:800', 'log:"files=" + ["C:/v/Film.2023.en.srt", "C:/v/Film.eng.forced.srt", "C:/v/Film.Arabic.srt", "C:/v/Film.pt-BR.srt", "C:/v/Film.2023.1080p.srt"].map(f => System.fileTrackLabel(f)).join(" | ")'])
    c.ok((v.get('files') or [''])[-1] == 'English — Film.2023.en.srt | English — Film.eng.forced.srt | Arabic — Film.Arabic.srt | Portuguese — Film.pt-BR.srt | Film.2023.1080p.srt', f'subtitle files (#146): {v.get("files")}')

@test
def fs_max_restore(c):   # #148: full screen → maximise (title bar) → restore gives the normal window, not full screen again
    for k in range(4 if sys.platform == 'darwin' else 1):   # (macOS: it went wrong now and then)
        c.vals, _ = run(f'{c.name}{k}', ['wait:1800', 'log:"w0=" + win.width', 'log:"sw=" + win.screen.width', 'log:(win.toggleFs(), "fs")', 'wait:1200', 'log:"a=" + win.fullscreen',
                                 'log:(win.toggleMax(), "max")', 'wait:1500', 'until:20000:!win.fullscreen && win.maximized && System.testZoomed(win)', 'log:"b=" + win.fullscreen + " " + win.maximized + " " + System.testZoomed(win)',
                                 'wait:600', 'log:(win.toggleMax(), "restore")', 'wait:1500', 'until:20000:!win.fullscreen && !win.maximized && !System.testZoomed(win)', 'log:"c=" + win.fullscreen + " " + win.maximized + " " + System.testZoomed(win) + " " + win.width', 'log:"trail=" + win.visTrail'])
        c.eq('a', 'true'); c.ok(c.get('b') == 'false true true', f'maximised from full screen (run {k + 1}): {c.get("b")}, window states {c.get("trail")}')
        cc = (c.get('c') or '').split(); w0 = int(c.get('w0') or 0); sw = int(c.get('sw') or 0)
        c.ok(cc[:3] == ['false', 'false', 'false'], f'back to the normal window: {c.get("c")}')
        if w0 < sw * 0.85: c.ok(abs(int(cc[3]) - w0) < 40, f'with its own width ({w0}): {c.get("c")}')   # (a window nearly as wide as a small screen can come back a little narrower)

@test
def hide_ui_shape(c):   # #149: hiding the interface in a window leaves no black bars: the window takes the video's shape
    shape = 'log:"r=" + (playerView.width / playerView.height).toFixed(3) + " " + (player.videoSize.width / player.videoSize.height).toFixed(3)'
    c.vals, _ = run(c.name, ['set:fitWindow=true'] + PLAY('video.mp4', 2500) + ['log:"win=" + (win.visibility === Window.Windowed && !win.tiled)', shape, 'log:(win.toggleHideUi(), "h")', 'wait:1500', shape, 'log:(win.toggleHideUi(), "s")', 'wait:1500', shape])
    if c.get('win') != 'true': return c.ok(True, 'the window is not a normal window here (a small screen): nothing to fit')
    rs = [tuple(map(float, x.split())) for x in c.vals.get('r', [])]
    c.ok(len(rs) == 3 and all(abs(a - b) < 0.02 for a, b in rs), f'the picture keeps the video\'s shape (shown, hidden, shown again): {c.vals.get("r")}')

@test
def skip_buttons(c):   # #152: the buttons beside play can skip seconds instead of going to another file
    c.vals, _ = run(c.name, ['set:skipMode="skip"', 'set:skipSecs="10"'] + PLAY('video.mp4', 1500) + ['pause', 'seek:5', 'wait:700', 'log:"t0=" + player.time',
                             'log:(controls.nextButton.clicked(), "f")', 'wait:700', 'log:"t1=" + player.time', 'log:"cur=" + current.name'])
    t0, t1 = int(c.get('t0') or 0), int(c.get('t1') or 0)
    c.ok(9000 < t1 - t0 < 11000 or (t1 > 9000 and t0 < 6000), f'+10 s: {t0} → {t1}'); c.eq('cur', 'video.mp4')
    c.vals2, _ = run(c.name + '_icons', ['set:skipMode="skip"', 'set:skipSecs="7"'] + PLAY('video.mp4', 1200) + ['log:"icons=" + controls.nextButton.html + " " + controls.nextButton.tip'])
    c.ok((c.vals2.get('icons') or [''])[-1] == 'forward Forward 7 s', f'the skip button shows the circular arrow (#155): {c.vals2.get("icons")}')

@test
def fs_from_max(c):   # #168: maximised → full screen → back → restore gives the normal window with its own size (it became as large as the screen), by the buttons
    if sys.platform != 'win32': return c.ok(True, 'Windows only')
    CL = ['log:(win.fsTop = true, "bar")', 'wait:500', 'log:(System.testClick(win, win.width - 66, 18), "click")']
    st = ['wait:1500', 'log:"w0=" + win.width', 'log:"sw=" + win.screen.width']
    for k in range(2):
        st += ['log:(maximizeWin(), "max")', 'wait:700', f'log:"m{k}=" + win.maximized'] + CL + ['until:5000:win.fullscreen', 'wait:700', f'log:"f{k}=" + win.fullscreen'] + CL
        st += ['until:5000:!win.fullscreen', 'wait:700', f'log:"b{k}=" + win.fullscreen + " " + win.maximized', 'log:(win.toggleMax(), "restore")', 'wait:900', f'log:"n{k}=" + win.maximized + " " + System.testZoomed(win) + " " + win.width']
    c.vals, _ = run(c.name, st)
    w0 = int(c.get('w0') or 0); sw = int(c.get('sw') or 0)
    for k in range(2):
        c.eq(f'm{k}', 'true'); c.eq(f'f{k}', 'true'); c.eq(f'b{k}', 'false true')
        n = (c.get(f'n{k}') or '').split()
        c.ok(n[:2] == ['false', 'false'], f'restored to a normal window: {c.get(f"n{k}")}')
        if w0 < sw * 0.85: c.ok(len(n) == 3 and abs(int(n[2]) - w0) < 40, f'with its own width ({w0}): {c.get(f"n{k}")}')

@test
def fs_native_max(c):   # #148: Windows' own maximise (the title bar's button, which Windows 11 handles itself) from full screen, then restore: the normal window
    if sys.platform != 'win32': return c.ok(True, 'Windows only')
    c.vals, _ = run(c.name, ['wait:1800', 'log:"w0=" + win.width', 'log:"sw=" + win.screen.width', 'log:(win.toggleFs(), "fs")', 'wait:1200', 'log:"a=" + win.fullscreen',
                             'log:(win.visTrail = "", "t")', 'log:(System.maximize(win), "nmax")', 'wait:1500', 'log:"trail=" + win.visTrail', 'log:"b=" + win.fullscreen + " " + win.maximized + " " + System.testZoomed(win)',
                             'log:(win.toggleMax(), "restore")', 'wait:1500', 'log:"c=" + win.fullscreen + " " + win.maximized + " " + System.testZoomed(win) + " " + win.width'])
    c.eq('a', 'true'); c.eq('b', 'false true true')
    cc = (c.get('c') or '').split(); w0 = int(c.get('w0') or 0); sw = int(c.get('sw') or 0)
    c.ok(cc[:3] == ['false', 'false', 'false'], f'back to the normal window: {c.get("c")}')
    if w0 < sw * 0.85: c.ok(abs(int(cc[3]) - w0) < 40, f'with its own width ({w0}): {c.get("c")}')

def make_abr():   # an HLS stream in two qualities (320x180 and 1280x720), in the test web folder
    d = os.path.join(A.media, 'web', 'abr'); os.makedirs(d, exist_ok=True)
    for n, size, rate in (('lo', '320x180', '150k'), ('hi', '1280x720', '2500k')):
        subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', f'testsrc2=size={size}:rate=25:duration=40', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-b:v', rate, '-maxrate', rate,
                        '-bufsize', rate, '-g', '50', '-keyint_min', '50', '-sc_threshold', '0', '-hls_time', '2', '-hls_list_size', '0', '-f', 'hls', os.path.join(d, n + '.m3u8')], check=True)
    open(os.path.join(d, 'master.m3u8'), 'w').write('#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=200000,RESOLUTION=320x180\nlo.m3u8\n#EXT-X-STREAM-INF:BANDWIDTH=3000000,RESOLUTION=1280x720\nhi.m3u8\n')
    return d

@test
def quality_menu(c):   # #167: the quality badge of a stream in several qualities: Auto and its qualities; one chosen plays at that quality
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = make_abr()
    Q = '(function q(o) { return o.objectName === "qualityBadge" ? o : Array.from(o.children).map(q).find(x => x) || null })(win.contentItem)'
    c.vals, _ = run(c.name, [f'playfile:{WEB}/abr/master.m3u8', 'until:20000:player.testBars().size === "1280x720"', f'log:({Q}.openMenu(), "open")', f'until:5000:!!{Q}.menuNow',
                    f'log:"items=" + {Q}.menuNow.list.map(i => i.header ? "[" + i.header + "]" : i.label + (i.checked ? "*" : "")).join(",")',
                    f'log:({Q}.menuNow.activate({Q}.menuNow.list[3], null), "low")', 'until:15000:player.testBars().size === "320x180"', 'wait:1500',
                    'log:"low=" + player.testBars().size + " " + en.streamQuality(current.src) + " " + en.options(current.src).filter(o => /adaptive-(maxheight|logic)/.test(o)).join(",")',
                    f'log:({Q}.openMenu(), "again")', f'until:5000:!!{Q}.menuNow && {Q}.menuNow.visible', f'log:"items2=" + {Q}.menuNow.list.map(i => i.header ? "[" + i.header + "]" : i.label + (i.checked ? "*" : "")).join(",")',
                    f'log:({Q}.menuNow.activate({Q}.menuNow.list[1], null), "auto")', 'until:15000:player.testBars().size === "1280x720"', 'log:"auto=" + player.testBars().size + " " + en.streamQuality(current.src)'])
    shutil.rmtree(d, ignore_errors=True)
    c.eq('items', '[Quality],Auto*,720p,180p'); c.eq('low', '320x180 180 :adaptive-maxheight=180,:adaptive-logic=highest')
    c.eq('items2', '[Quality],Auto,720p,180p*'); c.eq('auto', '1280x720 0')

@test
def abr_size(c):   # #167: a stream that goes to a higher quality while it plays shows the whole picture, not its top left corner
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = make_abr()
    # (every 100 ms while it plays and goes to the other quality: the frames' size, the part of them shown, the picture's shape; v3.2.42 still
    # showed the top left corner for a second or two at the switch)
    look = ['log:"s=" + player.testBars().size + " " + player.testBars().viewport + " " + player.videoSize.width + "x" + player.videoSize.height', 'wait:100']
    c.vals, _ = run(c.name, [f'playfile:{WEB}/abr/master.m3u8'] + look * 90 + ['log:"frame=" + player.testBars().size', 'log:"shown=" + player.testBars().viewport + " " + player.videoSize.width + "x" + player.videoSize.height'])
    shutil.rmtree(d, ignore_errors=True)   # (the other tests count what is in the media folder)
    c.eq('frame', '1280x720'); c.eq('shown', '1280x720 1280x720')
    ss = [x.split() for x in c.vals.get('s', []) if not x.startswith('undefined')]
    bad = [' '.join(x) for x in ss if len(x) == 3 and x[0] != x[1]]
    c.ok(len(ss) > 60 and not bad, f'{len(ss)} looks, the part shown not the frame\'s size (its top left corner, or black around it): {bad[:8]}')
    late = [' '.join(x) for x in ss if len(x) == 3 and x[0] != x[2]]
    c.ok(len(late) <= 1, f'the picture\'s shape follows within a look: {late[:8]}')

@test
def text_menu(c):   # #170: the right-click menu of a text field, and a copied link filled in under Open network stream
    link = 'https://example.test/a.m3u8'
    c.vals, _ = run(c.name, ['view:videos', 'wait:1000', 'log:"link=" + System.clipboardLinks()',
        'log:(browser.search.text = "hello", browser.search.input.selectAll(), browser.search.editMenu.open(600, 80), "menu")', 'wait:300',
        'log:"items=" + browser.search.editMenu.menu.list.map(i => i.sep ? "-" : i.label).join(",")', 'log:"kept=" + browser.search.input.selectedText',
        'log:(browser.search.editMenu.menu.activate(browser.search.editMenu.menu.list[4], null), "all")', 'wait:400', 'log:"after=" + browser.search.editMenu.menu + " " + browser.search.input.selectedText',
        'dialog:network', 'wait:600'], extra_env={'VLCR_CLIPBOARD': link})
    c.eq('link', link); c.eq('items', 'Cut,Copy,Paste,-,Select all'); c.eq('kept', 'hello'); c.eq('after', 'null hello')
    c.vals, _ = run(c.name, ['log:"none=[" + System.clipboardLinks() + "]"'], extra_env={'VLCR_CLIPBOARD': 'just some text https://example.test/'})
    c.eq('none', '[]')

@test
def tooltips(c):   # #168: what a button does shows after the mouse rests on it and goes again (on the button itself: on macOS it sits elsewhere); the details of a file; #169: no Welcome screen in the main menu
    c.vals, _ = run(c.name, ['view:videos', 'wait:1000', 'log:"before=" + menuBtn.tipShown', 'log:(System.testMouseMove(win, menuBtn.mapToItem(null, menuBtn.width / 2, menuBtn.height / 2).x, menuBtn.mapToItem(null, menuBtn.width / 2, menuBtn.height / 2).y), "on")', 'until:3000:menuBtn.tipShown', 'log:"tip=" + menuBtn.tipShown', 'mouse:600,500', 'wait:300', 'log:"gone=" + menuBtn.tipShown',
        'log:(System.factsRead.connect((p, n, t) => player.log("facts=" + (p === vis[0].src) + " " + (n > 1000) + " " + (t > 1e12))), System.fileFacts(vis[0].src), "asked")', 'wait:500'])
    c.eq('before', 'false'); c.eq('tip', 'true'); c.eq('gone', 'false'); c.eq('facts', 'true true true')

@test
def pip_key(c):   # #143: with another key for picture-in-picture, that key closes it too (only I did)
    c.vals, _ = run(c.name, ['set:keys={"pip":["F7"]}'] + PLAY('video.mp4', 1500) + ['key:F7', 'wait:900', 'log:"open=" + pipOpen', 'log:(System.testKey(pip, Qt.Key_I, "i"), "i")', 'wait:400', 'log:"still=" + pipOpen',
        'log:(System.testKey(pip, Qt.Key_M, "m"), "m")', 'wait:200', 'log:"muted=" + player.muted', 'log:(System.testKey(pip, Qt.Key_F7, ""), "f7")', 'wait:500', 'log:"closed=" + pipOpen'])
    c.eq('open', 'true'); c.eq('still', 'true'); c.eq('muted', 'true'); c.eq('closed', 'false')

@test
def convert_steady(c):   # #150: the convert window gets no shorter with another tab, so it does not jump
    h = 'log:"h=" + Math.round(convertJobs[0].implicitHeight) + " " + Math.round(convertJobs[0].ctl.height)'
    c.vals, _ = run(c.name, ['view:videos', 'wait:1200', 'log:(convertDialog(vis.find(i => /video/.test(i.src))), "open")', 'wait:900', h] + [x for m in ('size', 'video', 'audio', 'resolution') for x in (f'log:(convertJobs[0].mode = "{m}", "m")', 'wait:300', h)]
        + ['log:(convertJobs[0].close(), "shut")', 'wait:300'])
    hs = c.vals.get('h', []); c.ok(len(hs) == 5 and len(set(hs)) == 1 and int(hs[0].split()[0]) > 250, f'one height in every tab: {hs}')

@test
def store_mode(c):   # the Microsoft Store version (an MSIX package; VLCR_STORE=1 acts as one): the Store updates it, so no update check of its own
    vals = {}
    for v in ('1', '0'):
        c.vals, _ = run(c.name, ['wait:800', 'log:"s=" + System.store + " " + selfUpdates'], extra_env={'VLCR_STORE': v})
        vals[v] = c.get('s')
    c.ok(vals['1'] == 'true false', f'the Store version checks for no updates itself: {vals["1"]}')
    c.ok(vals['0'] == 'false true', f'the other versions do: {vals["0"]}')

@test
def yt_cookies(c):   # #173: yt-dlp signs in with a browser's cookies when chosen (Settings → Network), only a known browser, and never by default
    a = 'YtDlp.resolveArgs("https://x.com/i/status/1", 720, {}).join(" ")'
    c.vals, _ = run(c.name, ['wait:500', 'log:"default=" + JSON.stringify(Settings.values.ytCookies)', 'log:"off=" + ' + a.format('""'), 'log:"ff=" + ' + a.format('"firefox"'),
                             'log:"bad=" + ' + a.format('"firefox --exec calc"')])
    c.eq('default', '""')
    c.ok('cookies' not in c.get('off'), f'no cookies by default: {c.get("off")}')
    c.ok('--cookies-from-browser firefox -- https://x.com/i/status/1' in c.get('ff'), f'with Firefox: {c.get("ff")}')
    c.ok('cookies' not in c.get('bad') and 'calc' not in c.get('bad').replace('https', ''), f'only a known browser: {c.get("bad")}')

@test
def trash_after(c):   # #172: a file played to its end goes to the trash (here a folder of the test's own) and out of the library; Undo puts it back; a stream is never touched; the menu's Move to the trash
    d = os.path.join(OUT, c.name); trash = os.path.join(d, 'trash'); shutil.rmtree(d, ignore_errors=True); os.makedirs(trash)
    f = os.path.join(d, 'episode.mp4'); shutil.copy(os.path.join(MEDIA, 'video.mp4'), f)
    c.vals, _ = run(c.name, ['set:trashAfter=true', 'set:autoNext=false', 'set:repeat="off"', f'playfile:{f}', 'wait:1500', 'log:(pb.seekTo(pb.curDur() - 1.5), "end")',
                             'until:15000:!!pb.trashed', 'log:"bar=" + trashBar.visible + " " + pb.trashed.name', f'log:"gone=" + (System.fileSize({js(f)}) === 0)',
                             'log:(pb.undoTrash(), "undo")', 'wait:300', f'log:"back=" + (System.fileSize({js(f)}) > 0)',
                             'log:"stream=" + pb.canTrash("https://example.com/a.mp4") + " " + pb.canTrash("C:/nothing/here.mp4")',
                             'set:trashAfter=false', f'playfile:{f}', 'wait:1500', 'log:(pb.trashCurrent(), "menu")', 'until:8000:!!pb.trashed', f'log:"menu=" + (System.fileSize({js(f)}) === 0) + " " + !!current',
                             'log:(pb.undoTrash(), "undo2")', 'wait:300'],
                    extra_env={'VLCR_TRASH_DIR': trash})
    c.eq('bar', 'true episode.mp4'); c.eq('gone', 'true'); c.eq('back', 'true'); c.eq('stream', 'false false'); c.eq('menu', 'true false')
    c.ok(os.path.exists(f) and not os.listdir(trash), f'the file is back: {os.path.exists(f)}, left in the trash: {os.listdir(trash)}')

@test
def convert_info(c):   # #150: an ⓘ in the convert window floats over the window: one at a time, and the window keeps its height
    h = 'log:"h=" + Math.round(convertJobs[0].implicitHeight) + " " + Math.round(convertJobs[0].ctl.height)'
    rows = 'convertJobs[0].infoRows()'
    c.vals, _ = run(c.name, ['view:videos', 'wait:1200', 'log:(convertDialog(vis.find(i => /video/.test(i.src))), "open")', 'wait:900', 'log:(convertJobs[0].mode = "video", "m")', 'wait:400', h,
        f'log:"rows=" + {rows}.length', f'log:({rows}[0].infoOpen = true, "one")', 'wait:300', h, f'log:({rows}[1].infoOpen = true, "two")', 'wait:300', h,
        f'log:"open=" + {rows}.map(r => r.infoOpen).join(" ")', f'log:({rows}[1].infoOpen = false, "shut")', 'log:(convertJobs[0].close(), "close")', 'wait:300'])
    hs = c.vals.get('h', []); c.ok(len(hs) == 3 and len(set(hs)) == 1, f'one height with an ⓘ open: {hs}')
    c.ok(int(c.get('rows') or 0) >= 2, f'rows with an ⓘ: {c.get("rows")}'); c.eq('open', 'false true')

@test
def tv_side(c):   # #167: the channels in the side panel while one plays, and the section's name in the title bar goes back to it
    d = os.path.join(A.media, 'web', 'tv'); os.makedirs(d, exist_ok=True)
    url = WEB + '/hls/index.m3u8'
    open(os.path.join(d, 'side.m3u'), 'w', encoding='utf-8').write('#EXTM3U\n' + ''.join(f'#EXTINF:-1 group-title="G{i % 2}",Side {i}\n{url}?{i}\n' for i in range(40)))
    c.vals, _ = run(c.name, ['view:tv', 'wait:800', f'log:(Channels.add("{WEB}/tv/side.m3u", "Side"), "add")', 'until:8000:Channels.total === 40', 'wait:300', 'log:(tvPlay(30), "play")', 'wait:2000', 'log:(sideToggle(), "panel")', 'wait:700',
        'log:"side=" + inPlayer + " " + sideTv + " " + side.tvList.visible + " " + side.tvList.count + " " + sideData.count', 'log:"row=" + Channels.rowOf(current.src) + " " + (side.tvList.contentY > 100)',
        'log:(tvPlay(3), "other")', 'wait:1500', 'log:"now=" + current.name',
        'log:(Channels.group = "G1", "g")', 'wait:300', 'log:"group=" + side.tvList.count + " " + sideData.title',
        'log:(System.testClick(win, folderArea.mapToItem(null, 30, 8).x, folderArea.mapToItem(null, 30, 8).y), "label")', 'wait:500', 'log:"back=" + inPlayer + " " + nav.view'])
    c.eq('side', 'true true true 40 40'); c.eq('row', '30 true'); c.eq('now', 'Side 3'); c.eq('group', '20 G1'); c.eq('back', 'false tv')

@test
def hdr_tone(c):   # #154: an HDR video (PQ) is recognised and mapped to SDR in the video shader; the switch turns it off
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name); os.makedirs(d, exist_ok=True); f = os.path.join(d, 'pq.mkv')
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc=size=640x360:rate=25', '-t', '6', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p',
                    '-color_primaries', 'bt2020', '-color_trc', 'smpte2084', '-colorspace', 'bt2020nc', f], check=True)
    st = 'log:"s=" + (pb.info || {}).hdr + " " + player.hdr + " " + playerView.video.layer.enabled'
    c.vals, _ = run(c.name, [f'playfile:{f}', 'wait:2500', st, 'set:hdrToSdr=false', 'wait:300', st])
    c.eq('s', 'pq pq true', 0); c.eq('s', 'pq  false', 1)

@test
def clean_titles(c):   # #153: titles without dots, sites and release tags; episodes as Show S01E02 Title
    cases = [('Show.Name.S01E01.Episode.Title.1080p.WEB-DL.mkv', 'Show Name S01E01 Episode Title'), ('Harry.Potter.S01E01.480p.WEB-DL.mkv', 'Harry Potter S01E01'), ('Show Name (2019) - 1x02 - Pilot.mkv', 'Show Name (2019) S01E02 Pilot'), ('S01E03.mkv', 'S01E03'), ('The.Movie.2023.1080p.BluRay.x264-GRP.mkv', 'The Movie (2023)'), ('vegamovies.com - Some Film 2021 720p HEVC.mp4', 'Some Film (2021)'), ('[SubsPlease] Anime Show - 05 (1080p) [ABCD1234].mkv', 'Anime Show - 05'), ('show_name_s2e10_the_finale.avi', 'show name S02E10 the finale'), ('holiday video.mp4', 'holiday video'), ('1080p.mkv', '1080p')]
    c.vals, _ = run(c.name, ['nowait', 'wait:800', 'log:"t=" + ' + repr("|".join(x for x, _ in cases)) + '.split("|").map(f => library.cleanTitle(f)).join("|")'])
    got = (c.get('t') or '').split('|')
    for (f, want), g in zip(cases, got): c.ok(g == want, f'{f} → {g!r}, want {want!r}')

def ffinfo(path):   # (what FFmpeg says about a file: its duration in s, video height, audio codec)
    err = subprocess.run([A.ffmpeg, '-hide_banner', '-i', path], capture_output=True, text=True, errors='replace').stderr
    d = re.search(r'Duration: (\d+):(\d+):([\d.]+)', err); h = re.search(r'Video: .*?, (\d{2,5})x(\d{2,5})', err); au = re.search(r'Audio: (\w+)', err)
    return (int(d.group(1)) * 3600 + int(d.group(2)) * 60 + float(d.group(3)) if d else 0), (int(h.group(2)) if h else 0), (au.group(1) if au else '')

@test
def convert(c):   # #150: Compress (a lower resolution, under a target size) and Convert (only the sound) with Vela's own FFmpeg
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    src = os.path.join(d, 'clip.mkv')
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc2=size=1280x720:rate=30', '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=48000',
                    '-t', '12', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '12', '-c:a', 'aac', '-b:a', '192k', src], check=True)
    dur, h, _ = ffinfo(src)
    job = lambda **k: 'log:"o=" + converter.start(' + json.dumps(dict(dict(src=src.replace(os.sep, '/'), duration=dur, srcHeight=h), **k)) + ')'
    fm = 'log:"fm=" + JSON.stringify(converter.formats())'
    c.vals, _ = run(c.name, ['nowait', 'wait:800', fm, job(mode='resolution', height=360, format='mp4'), 'wait:12000', 'log:"e1=" + converter.error',
                             job(mode='size', sizeMB=0.5, format='mp4'), 'wait:20000', 'log:"e2=" + converter.error'])
    fmts = json.loads(c.get('fm') or '{}'); outs = c.vals.get('o', [])
    c.ok(len(outs) == 2 and all(outs), f'two jobs started: {outs}')
    if len(outs) == 2:
        _, h1, a1 = ffinfo(outs[0]); c.ok(os.path.exists(outs[0]) and h1 == 360 and a1 == 'aac', f'smaller: {outs[0]} {h1}p {a1} ({c.get("e1")})')
        sz = os.path.getsize(outs[1]) if os.path.exists(outs[1]) else 0
        c.ok(0 < sz <= 0.5 * 1024 * 1024, f'under 0.5 MB: {sz} bytes ({c.get("e2")})')
    af = 'mp3' if fmts.get('mp3') else 'm4a'
    v2, _ = run(c.name + '_audio', ['nowait', 'wait:800', job(mode='audio', format=af), 'wait:6000', 'log:"e=" + converter.error',
                                    job(mode='size', sizeMB=0.1, format=af), 'wait:6000', 'log:"e=" + converter.error'])
    o = (v2.get('o') or [''])[0]; ad, ah, ac = ffinfo(o) if o and os.path.exists(o) else (0, 0, '')
    c.ok(o.endswith('.' + af) and ah == 0 and ac in ('mp3', 'aac') and abs(ad - dur) < 1, f'only the sound as {af}: {o} {ac} {ad:.1f} s ({(v2.get("e") or [""])[0]})')
    o2 = (v2.get('o') or ['', ''])[-1]; sz2 = os.path.getsize(o2) if o2 and os.path.exists(o2) else 0
    c.ok('(compressed)' in o2 and 0 < sz2 <= 0.1 * 1024 * 1024, f'sound under 0.1 MB (#150): {o2} {sz2} bytes ({(v2.get("e") or [""])[-1]})')

@test
def convert_dialog(c):   # #150: a dialog per file (another file gets its own), the original's size in it and in Media information
    c.vals, _ = run(c.name, ['view:videos', 'wait:800', 'log:"vs=" + JSON.stringify(library.items.filter(i => i.type === "video").slice(0, 2).map(i => i.src))',
                             'log:"err=" + Qt.createComponent("dialogs/Convert.qml").errorString().replace(/\\n/g, " ")', 'log:"b1=" + convertDialog(library.items.filter(i => i.type === "video")[0]).srcBytes',
                             'log:"two=" + (convertDialog(library.items.filter(i => i.type === "video")[0]) !== convertDialog(library.items.filter(i => i.type === "video")[1]))',
                             'log:"fmt=" + Lib.sizeFmt(500) + "|" + Lib.sizeFmt(5 * 1048576) + "|" + Lib.sizeFmt(3 * 1073741824)',
                             'log:"sz=" + System.fileSize(library.items.filter(i => i.type === "video")[0].src)'])
    vs = json.loads(c.get('vs') or '[]')
    c.ok(len(vs) == 2 and int(float(c.get('b1') or 0)) == os.path.getsize(vs[0]), f'the original\'s size: {c.get("b1")}')
    c.ok(c.get('two') == 'true', 'another file: its own dialog')
    c.ok(c.get('fmt') == '1 KB|5.0 MB|3.00 GB', f'sizes: {c.get("fmt")}')

@test
def convert_more(c):   # #150 (3.2.39): a window of its own (Minimize: only that one), the size each height makes, the job in the title bar while in the background, a small target size that stays sharp
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    src = os.path.join(d, 'clip.mp4').replace(os.sep, '/')
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc2=size=1280x720:rate=30', '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=48000',
                    '-t', '150', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '14', '-c:a', 'aac', src], check=True)
    J = json.dumps
    D = 'convertJobs[0]'
    I2 = 'library.items.filter(i => /clip\\.mp4$/.test(i.src))[0]'
    args = lambda **k: 'JSON.stringify(converter.testArgs(' + J(dict(dict(src='a.mp4', mode='size', format='mp4', duration=600, srcHeight=1080), **k)) + ', "o.mp4"))'
    c.vals, _ = run(c.name, ['nowait', 'wait:800', f'log:(library.addSources([{J(src)}]), "add")', 'wait:1500',
        f'log:"d=" + !!convertDialog(library.items.filter(i => /clip\\.mp4$/.test(i.src))[0])', f'log:"win=" + ({D}.ctl !== win) + " " + {D}.ctl.ownWindow + " " + {D}.ctl.visible',
        f'log:"same=" + (convertDialog(library.items.filter(i => /clip\\.mp4$/.test(i.src))[0]) === {D}) + " " + convertJobs.length',
        'wait:25000', f'log:"est=" + JSON.stringify({D}.estimates)', f'log:"lab=" + JSON.stringify({D}.heights)',
        f'log:({D}.toHeight = 360, {D}.start(), "go=" + {D}.conv.busy)', 'wait:100', f'log:"busy=" + {D}.conv.busy + " " + {D}.conv.error', f'log:({D}.hideToBackground(), "hid=" + convertJobs.length + " " + {D}.conv.busy + " " + convertRunning.length)', 'wait:500', f'log:"dbg=" + convertJobs.length + " " + {D}.inBackground + " " + {D}.conv.busy + " " + {D}.visible', 'log:"bg=" + convertRunning.length + " " + convertRunning[0].ctl.visible + " " + win.visible',
        'wait:60000', 'log:"after=" + convertRunning.length + " " + convertJobs.length',
        f'log:(convertDialog({I2}), convertJobs[0].toHeight = 144, convertJobs[0].start(), win.quit(), "ask=" + !!win.quitAsk + " " + convertJobs[0].conv.busy)', 'log:(win.quitAsk.done(false), "kept=" + convertJobs[0].conv.busy + " " + win.quitting)', 'log:(convertJobs[0].conv.cancel(), "c")', 'wait:1500',
        'log:"a10=" + ' + args(sizeMB=10), 'log:"a40=" + ' + args(sizeMB=40), 'log:"a100=" + ' + args(sizeMB=100)])
    c.ok(c.get('d') == 'true' and c.get('win') == 'true true true', f'a window of its own: {c.get("win")}')
    c.ok(c.get('same') == 'true 1', f'the same file again: the same window: {c.get("same")}')
    est = json.loads(c.get('est') or '{}'); lab = c.get('lab') or ''
    c.ok(set(est) == {'480', '360', '240', '144'} and all(v > 0 for v in est.values()) and est['480'] > est['144'] and '≈' in lab, f'a size for each height: {est} {lab}')
    c.ok(c.get('bg') == '1 false true', f'in the background: in the title bar, its window hidden: {c.get("bg")}')
    c.ok(c.get('after') == '0 0', f'done: gone from the title bar: {c.get("after")}')
    c.ok(c.get('ask') == 'true true' and c.get('kept') == 'true false', f'quitting while it works: asked first, No keeps it going: {c.get("ask")} {c.get("kept")}')
    outs = [f for f in os.listdir(d) if 'compressed' in f]
    c.ok(len(outs) == 1, f'one file made (the stopped one is gone): {outs}')
    if outs and est.get('360'):
        real = os.path.getsize(os.path.join(d, outs[0]))
        c.ok(0.5 < real / est['360'] < 2, f'the estimate is about right: {est["360"]:.0f} for {real}')
    else: c.ok(False, f'the 360p file: {outs}')
    a10, a40, a100 = (json.loads(c.get(k) or '[]') for k in ('a10', 'a40', 'a100'))
    f10 = ' '.join(a10[-1]) if a10 else ''; f40 = ' '.join(a40[-1]) if a40 else ''; f100 = ' '.join(a100[-1]) if a100 else ''
    c.ok('scale=-2:720,fps=15' in f10 and '-ac 1' in f10 and '-maxrate' not in f10, f'10 MB for 10 min: 720p at 15 fps, mono: {f10}')
    c.ok('scale=-2:720' in f40 and 'fps=' not in f40 and '-b:a 96k' in f40, f'40 MB: 720p: {f40}')
    c.ok('scale=' not in f100 and 'fps=' not in f100, f'100 MB: as it is: {f100}')

@test
def convert_window(c):   # #150: vela --convert <file> (the Explorer's menu): only the Compress or convert dialog, for a file outside the library
    for f, kind, h in (('video.mp4', 'video', 360), ('song.flac', 'audio', 0)):
        run(c.name, [], extra_env={'ARGS': '--convert ' + os.path.join(MEDIA, f), 'VLCR_SHOT_MS': '3000'})
        lf = os.path.join(OUT, c.name, 'log.txt'); out = open(lf, encoding='utf-8').read() if os.path.exists(lf) else ''
        m = re.search(r'convert-window (\{.*\})', out); v = json.loads(m.group(1)) if m else {}
        it = v.get('it') or {}
        c.ok(it.get('name') == f and it.get('type') == kind and it.get('height') == h and abs((it.get('duration') or 0) - 10.5) < 2.5, f'{f}: what it is: {it}')
        c.ok(540 <= (v.get('w') or 0) <= 600 and 260 <= (v.get('h') or 0) < 900 and v.get('bytes') == os.path.getsize(os.path.join(MEDIA, f)), f'{f}: a small window of its own: {v.get("w")}x{v.get("h")}, {v.get("bytes")} bytes')

FAKE_YTDLP = r"""
import json, os, sys
a = sys.argv[1:]
open(os.environ['FAKE_YTDLP_ARGS'], 'a', encoding='utf-8').write(json.dumps(a) + '\n')
url = a[-1]
if '--version' in a: print('2099.01.01'); sys.exit(0)
if 'bad' in url: sys.stderr.write('ERROR: [youtube] bad: Video unavailable\n'); sys.exit(1)
web = os.environ['FAKE_YTDLP_WEB']
h = {'User-Agent': 'VelaTestAgent/1.0', 'Referer': 'https://www.youtube.com/'}
print(json.dumps({'title': 'A video from the web', 'duration': 12, 'is_live': False, 'http_headers': h,
                  'requested_formats': [{'url': web + '/yt/v.mp4', 'vcodec': 'avc1', 'acodec': 'none', 'http_headers': h},
                                        {'url': web + '/yt/a.m4a', 'vcodec': 'none', 'acodec': 'mp4a', 'http_headers': h}]}))
"""

@test
def web_links(c):   # #156: a link to a video site plays through yt-dlp (here a stand-in): its picture and sound streams, title, headers; asked first when yt-dlp is missing
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    yt = os.path.join(A.media, 'web', 'yt'); os.makedirs(yt, exist_ok=True)
    src = os.path.join(MEDIA, 'video.mp4')
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-i', src, '-an', '-c:v', 'copy', '-movflags', '+faststart', os.path.join(yt, 'v.mp4')], check=True)
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-i', src, '-vn', '-c:a', 'copy', '-movflags', '+faststart', os.path.join(yt, 'a.m4a')], check=True)
    py = os.path.join(d, 'fake_ytdlp.py'); open(py, 'w', encoding='utf-8').write(FAKE_YTDLP)
    if sys.platform == 'win32':
        fake = os.path.join(d, 'yt-dlp.cmd'); open(fake, 'w').write(f'@"{sys.executable}" "{py}" %*\n')
    else:
        fake = os.path.join(d, 'yt-dlp'); open(fake, 'w').write(f'#!/bin/sh\nexec "{sys.executable}" "{py}" "$@"\n'); os.chmod(fake, 0o755)
    argf = os.path.join(d, 'args.txt')
    J = json.dumps
    good, bad = 'https://www.youtube.com/watch?v=abc123', 'https://www.youtube.com/watch?v=bad'
    c.vals, _ = run(c.name, ['wait:500',
        'log:"w=" + [YtDlp.wants("' + good + '", "known"), YtDlp.wants("https://youtu.be/x", "known"), YtDlp.wants("https://example.com/a.mp4", "any"), YtDlp.wants("https://example.com/page", "known"), YtDlp.wants("https://example.com/page", "any"), YtDlp.wants("' + good + '", "off")].join(",")',
        f'log:(addSources([{J(good)}]), "add")', 'wait:4000',
        f'log:"p=" + player.playing + " " + (player.time > 500) + " " + (player.frameSize.width > 0)', f'log:"name=" + library.item({J(good)}).name',
        f'log:"o=" + JSON.stringify(en.options({J(good)}).filter(o => /input-slave|http-user-agent|http-referrer/.test(o)))',
        f'log:"len=" + player.length', 'log:"at=" + player.audioTracks().filter(t => t.id >= 0).length', f'log:"lib=" + library.item({J(good)}).src',
        f'log:(addSources([{J(bad)}]), "bad")', 'wait:2500', 'log:"err=" + osdText.text'],
        extra_env={'VLCR_YTDLP': fake, 'FAKE_YTDLP_ARGS': argf, 'FAKE_YTDLP_WEB': WEB})
    c.ok(c.get('w') == 'true,true,false,false,true,false', f'which links: {c.get("w")}')
    c.ok(c.get('p') == 'true true true', f'it plays: {c.get("p")}')
    c.ok(c.get('name') == 'A video from the web' and c.get('lib') == good, f'the title, the page link kept: {c.get("name")!r} {c.get("lib")!r}')
    o = json.loads(c.get('o') or '[]')
    c.ok(any(x.startswith(':input-slave=' + WEB + '/yt/a.m4a') for x in o) and ':http-user-agent=VelaTestAgent/1.0' in o and ':http-referrer=https://www.youtube.com/' in o, f'sound, user agent, referrer: {o}')
    c.ok(int(c.get('at') or 0) >= 1, f'its sound stream plays with it: {c.get("at")} audio track(s)')
    c.ok('Video unavailable' in (c.get('err') or ''), f'an error from yt-dlp shows: {c.get("err")!r}')
    calls = [json.loads(l) for l in open(argf, encoding='utf-8')] if os.path.exists(argf) else []
    r = [x for x in calls if good in x]
    c.ok(r and r[0][-2:] == ['--', good] and '-J' in r[0] and '--no-playlist' in r[0], f'yt-dlp asked safely: {r[:1]}')
    # without yt-dlp: asked first, nothing downloaded on its own
    v2, _ = run(c.name + '_ask', ['wait:500', 'log:"inst=" + YtDlp.installed', f'log:(addSources([{J(good)}]), "add")', 'wait:1500', 'log:"dlg=" + dialogs + " " + YtDlp.state'])
    c.ok((v2.get('inst') or [''])[0] == 'false' and (v2.get('dlg') or [''])[0] == '1 ', f'asked first: {v2.get("inst")} {v2.get("dlg")}')

@test
def web_pieces(c):   # #163: a site that gives a stream in small pieces only (YouTube): picture and sound play and seek through Vela's relay, and it shows how far it has come in
    if not os.path.exists(os.path.join(A.media, 'web', 'yt2', 'v.mp4')): return c.ok(True, 'older test media: skipped')
    if 'flatpak' in A.app: return c.ok(True, 'the stand-in for yt-dlp needs Python, which is not in the sandbox: skipped')
    d = os.path.join(OUT, c.name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    py = os.path.join(d, 'fake_ytdlp.py')
    open(py, 'w', encoding='utf-8').write(FAKE_YTDLP.replace("/yt/v.mp4'", "/pieces/yt2/v.mp4', 'downloader_options': {'http_chunk_size': 262144}").replace("/yt/a.m4a'", "/pieces/yt2/a.m4a', 'downloader_options': {'http_chunk_size': 262144}"))
    if sys.platform == 'win32':
        fake = os.path.join(d, 'yt-dlp.cmd'); open(fake, 'w').write(f'@"{sys.executable}" "{py}" %*\n')
    else:
        fake = os.path.join(d, 'yt-dlp'); open(fake, 'w').write(f'#!/bin/sh\nexec "{sys.executable}" "{py}" "$@"\n'); os.chmod(fake, 0o755)
    PIECES.update(refused=0, asked=0)
    c.vals, _ = run(c.name, ['wait:300', 'log:(addSources(["https://www.youtube.com/watch?v=pieces"]), "add")', 'until:15000:player.time > 1500', 'until:8000:player.framesShown > 20',
        'log:"p=" + player.playing + " " + (player.framesShown > 20) + " " + player.audioTracks().filter(t => t.id >= 0).length',
        'log:"buf=" + pb.buffered', 'log:"local=" + /^http:\\/\\/127\\.0\\.0\\.1:\\d+\\/[0-9a-f]{32}$/.test(pb.webUrl)',
        'log:(pb.seekTo(30), "seek")', 'until:12000:player.time > 31000', 'log:"f1=" + player.framesShown', 'wait:1500',
        'log:"s=" + player.time + " " + player.playing', 'log:"f2=" + player.framesShown'],
        extra_env={'VLCR_YTDLP': fake, 'FAKE_YTDLP_ARGS': os.path.join(d, 'args.txt'), 'FAKE_YTDLP_WEB': WEB})
    c.ok(c.get('p') == 'true true 1', f'picture and sound play: {c.get("p")}')
    c.ok(float(c.get('buf') or 0) > 0.05 and c.get('local') == 'true', f'how far it has come in: {c.get("buf")}, on this computer: {c.get("local")}')
    s = (c.get('s') or '0 false').split()
    c.ok(31000 < int(s[0]) < 39000 and s[1] == 'true' and int(c.get('f2') or 0) > int(c.get('f1') or 0), f'after a seek it goes on: {s}, frames {c.get("f1")} to {c.get("f2")}')
    c.ok(PIECES['refused'] == 0 and PIECES['asked'] > 5, f'only small pieces asked for: {PIECES}')

def stand_in(d, code):   # a program in yt-dlp's place that runs this Python code
    py = os.path.join(d, 'fake_ytdlp.py'); open(py, 'w', encoding='utf-8').write(code)
    if sys.platform == 'win32':
        fake = os.path.join(d, 'yt-dlp.cmd'); open(fake, 'w').write(f'@"{sys.executable}" "{py}" %*\n')
    else:
        fake = os.path.join(d, 'yt-dlp'); open(fake, 'w').write(f'#!/bin/sh\nexec "{sys.executable}" "{py}" "$@"\n'); os.chmod(fake, 0o755)
    return fake

@test
def web_refused(c):   # #163: a stream the site refuses after a while (an expired address): asked again, it goes on from there; refused each time: it says so. And a video in two languages
    if not os.path.exists(os.path.join(A.media, 'web', 'yt2', 'v.mp4')): return c.ok(True, 'older test media: skipped')
    if 'flatpak' in A.app: return c.ok(True, 'the stand-in for yt-dlp needs Python, which is not in the sandbox: skipped')
    d = os.path.join(OUT, c.name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    code = FAKE_YTDLP.replace("print(json.dumps({", "n = sum(1 for l in open(os.environ['FAKE_YTDLP_ARGS'], encoding='utf-8') if url in l)\nway = '/refused' if 'never' in url or n == 1 else '/pieces'\nz = {'http_chunk_size': 262144}\n"
        "snd = lambda lang, p: {'url': web + '/pieces/yt2/a.m4a', 'vcodec': 'none', 'acodec': 'mp4a', 'ext': 'm4a', 'protocol': 'https', 'abr': 128, 'language': lang, 'language_preference': p, 'downloader_options': z, 'http_headers': h}\n"
        "print(json.dumps({'formats': [snd('en', 10), snd('nl', -1)], ").replace("web + '/yt/v.mp4',", "web + way + '/yt2/v.mp4', 'downloader_options': z,").replace("web + '/yt/a.m4a',", "web + '/pieces/yt2/a.m4a', 'language': 'en', 'downloader_options': z,")
    fake = stand_in(d, code)
    c.vals, _ = run(c.name, ['wait:300', 'log:(addSources(["https://www.youtube.com/watch?v=once"]), "add")', 'until:25000:pb.webTries === 1 && player.framesShown > 90 && player.time > 1500',
        'log:"p=" + player.playing + " " + pb.webTries + " " + (player.time > 1500)', 'log:"l=" + pb.webSounds.map(s => s.lang + s.current + s.original).join()', 'log:"m=" + System.trackLabel("", pb.webSounds[1].lang)',
        'log:(pb.pickSound(1), "pick")', 'until:9000:player.framesShown > 20', 'log:"l2=" + pb.webSounds.map(s => s.lang + s.current).join() + " " + player.playing + " " + (player.time > 1500) + " " + player.audioTracks().filter(t => t.id >= 0).length',
        'log:(addSources(["https://www.youtube.com/watch?v=never"]), "add")', 'until:40000:/refuses/.test(osdText.text)', 'log:"no=" + osdText.text'],
        extra_env={'VLCR_YTDLP': fake, 'FAKE_YTDLP_ARGS': os.path.join(d, 'args.txt'), 'FAKE_YTDLP_WEB': WEB})
    c.ok(c.get('p') == 'true 1 true', f'refused once, asked again, plays: {c.get("p")}')
    c.ok(c.get('l') == 'entruetrue,nlfalsefalse' and c.get('m') == 'Dutch', f'its languages: {c.get("l")} ({c.get("m")})')
    c.ok(c.get('l2') == 'enfalse,nltrue true true 1', f'the other language plays from there: {c.get("l2")}')
    c.ok('youtube.com refuses' in (c.get('no') or ''), f'refused each time: {c.get("no")!r}')

@test
def web_keep(c):   # #163: a jump inside the loaded part of a YouTube video uses what is here: nothing is downloaded again
    if not os.path.exists(os.path.join(A.media, 'web', 'yt2', 'v.mp4')): return c.ok(True, 'older test media: skipped')
    if 'flatpak' in A.app: return c.ok(True, 'the stand-in for yt-dlp needs Python, which is not in the sandbox: skipped')
    d = os.path.join(OUT, c.name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    fake = stand_in(d, FAKE_YTDLP.replace("/yt/v.mp4'", "/pieces/yt2/v.mp4', 'downloader_options': {'http_chunk_size': 262144}").replace("/yt/a.m4a'", "/pieces/yt2/a.m4a', 'downloader_options': {'http_chunk_size': 262144}"))
    PIECES.update(refused=0, asked=0, mark0=0, mark1=-1, got={})
    c.vals, _ = run(c.name, ['wait:300', 'log:(addSources(["https://www.youtube.com/watch?v=keep"]), "add")', 'until:15000:player.time > 1500', 'until:15000:pb.buffered >= 0.999', 'wait:500',
        f'log:([new XMLHttpRequest()].map(x => (x.open("GET", "{WEB}/mark0"), x.send(), 1)), "n")', 'wait:2000',
        'log:(pb.seekTo(30), "seek")', 'until:12000:player.time > 31000', 'log:(pb.seekTo(5), "seek")', 'until:12000:player.time > 6000 && player.time < 15000', 'log:"f1=" + player.framesShown', 'wait:1500',
        'log:"s=" + player.time + " " + player.playing + " " + pb.buffered.toFixed(2)', 'log:"f2=" + player.framesShown',
        f'log:([new XMLHttpRequest()].map(x => (x.open("GET", "{WEB}/mark1"), x.send(), 1)), "n")', 'wait:300'],
        extra_env={'VLCR_YTDLP': fake, 'FAKE_YTDLP_ARGS': os.path.join(d, 'args.txt'), 'FAKE_YTDLP_WEB': WEB})
    s = (c.get('s') or '0 false 0').split()
    c.ok(6000 < int(s[0]) < 15000 and s[1] == 'true' and s[2] == '1.00' and int(c.get('f2') or 0) > int(c.get('f1') or 0), f'forward and back, it goes on, all still here: {s}, frames {c.get("f1")} to {c.get("f2")}')
    c.ok(PIECES['mark0'] > 5 and PIECES['mark0'] == PIECES['mark1'], f'nothing asked again: {PIECES}')

@test
def live_tv(c):   # #167: live TV: after a while a jump back goes back by just that, never past what the channel keeps, and the timeline shows the place in it
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(A.media, 'web', 'live'); os.makedirs(d, exist_ok=True)
    subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc2=size=320x180:rate=25', '-t', '160', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-g', '50', '-keyint_min', '50', '-sc_threshold', '0',
                    '-hls_time', '2', '-hls_list_size', '0', '-f', 'hls', '-hls_segment_filename', os.path.join(d, 's%03d.ts'), os.path.join(d, 'all.m3u8')], check=True)
    LIVE['t0'] = time.time()
    # (time is counted from the start of what the channel had: with the first jump the place in the picture itself is known too)
    st = lambda k: f'log:"{k}=" + player.time + " " + player.liveStart + " " + player.length + " " + pb.barTime().toFixed(1) + " " + player.playing'
    c.vals, _ = run(c.name, ['set:hwDecode="off"', 'wait:300', f'log:(playItem({{ src: "{WEB}/live/ch.m3u8", name: "Live", remote: true, type: "video", channel: true, opts: [] }}), "play")', 'until:40000:player.liveStart > 12000 && player.time > 4000', st('a'),
        'log:(pb.jumpBy(-5, "x"), "j")', 'log:"o=" + osdText.text', 'wait:1200', st('b'), 'log:(pb.jumpBy(-60, "x"), "j")', 'log:"o2=" + osdText.text', 'wait:1200', st('d'), 'log:"f1=" + player.framesShown', 'wait:1000', 'log:"f2=" + player.framesShown'])
    v = {k: (c.get(k) or '0 0 0 0 x').split() for k in 'abd'}; n = lambda k, i: float(v[k][i])
    c.ok(n('a', 1) > 12000 and 34000 <= n('a', 2) <= 44000 and 9 < n('a', 3) <= 40, f'the part the channel keeps has moved on: {v["a"]}')
    c.ok(-5500 < n('b', 0) - n('a', 0) < 500 and v['b'][4] == 'true' and c.get('o') == 'x', f'5 s back: {v["a"]} to {v["b"]}')
    c.ok(n('d', 0) >= n('d', 1) - 500 and n('d', 3) < 9 and v['d'][4] == 'true' and 'keeps only the last' in (c.get('o2') or ''), f'60 s back: to the start of it: {v["d"]}, {c.get("o2")!r}')
    c.ok(int(c.get('f2') or 0) > int(c.get('f1') or 0), f'the picture goes on: {c.get("f1")} to {c.get("f2")}')

@test
def fs_no_flash(c):   # #168: on the way into full screen the bars never lie over the picture
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + ['log:(win.fsModeChanged.connect(() => { if (win.fsMode) Qt.callLater(() => System.testMouseMove(win, 300, 30)) }), "mouse")',
        'log:(pb.trashQueue = [], win.frameSwapped.connect(() => { if (win.fsMode && ((controls.opacity > 0.02 && controls.y < win.height - 1) || (titlebar.opacity > 0.02 && titlebar.y > 1 - titlebar.height))) pb.ab = { a: null, b: null, seen: (pb.ab.seen || 0) + 1, why: pb.ab.why || [win.fsTop, win.fsBottom, win.fsSlide, controls.opacity, controls.y, titlebar.opacity, titlebar.y, win.width, win.height, hover.last.y].join(" ") } }), "hook")',
        'log:(win.toggleFs(), "fs")', 'wait:1700', 'log:"why=" + pb.ab.why', 'log:"fs=" + win.fsMode + " " + (pb.ab.seen || 0)', 'log:(win.fsBottom = true, "show")', 'wait:600', 'log:"bar=" + (controls.y === win.height - controls.height) + " " + controls.opacity', 'log:(win.toggleFs(), "back")', 'wait:1200',
        'log:"end=" + win.fsMode + " " + (controls.y === win.height - controls.height) + " " + controls.opacity'])
    c.ok(c.get('fs') == 'true 0', f'no bar over the picture: {c.get("fs")}, the first time (top, bottom, slide, controls, title bar, window, mouse): {c.get("why")}'); c.eq('bar', 'true 1'); c.eq('end', 'false true 1')

@test
def fit_controls(c):   # #167: the window that takes a small video's shape stays wide enough for all the controls
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name); os.makedirs(d, exist_ok=True)
    for n, size in (('wide', '640x360'), ('tall', '360x640')):
        f = os.path.join(d, n + '.mp4')
        subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', f'testsrc=size={size}:rate=25', '-t', '8', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', f], check=True)
        v, _ = run(c.name + '_' + n, ['set:fitWindow=true', f'playfile:{f}', 'wait:2500', 'log:"r=" + win.width + " " + controls.squeeze + " " + controls.roomy + " " + win.visibility'])
        r = (v.get('r') or ['0 9 0 0'])[0].split()
        c.ok(int(r[0]) >= int(r[2]) - 1 and r[1] == '0', f'{n}: {r[0]} px wide, {r[1]} controls hidden (needs {r[2]})')

FAKE_YTDLP_DL = r"""
import json, os, shutil, sys, time
a = sys.argv[1:]
open(os.environ['FAKE_YTDLP_ARGS'], 'a', encoding='utf-8').write(json.dumps(a) + '\n')
url = a[-1]
if '--version' in a: print('2099.01.01'); sys.exit(0)
if 'bad' in url: sys.stderr.write('ERROR: [youtube] bad: Video unavailable\n'); sys.exit(1)
if '-J' in a:
    s = lambda id, lang, pref: {'format_id': id, 'ext': 'm4a', 'vcodec': 'none', 'acodec': 'mp4a.40.2', 'abr': 128, 'tbr': 128, 'filesize': 500000, 'language': lang, 'language_preference': pref, 'protocol': 'https'}
    v = lambda id, w, h, size: {'format_id': id, 'ext': 'mp4', 'vcodec': 'avc1.64', 'acodec': 'none', 'width': w, 'height': h, 'tbr': h, 'filesize': size, 'protocol': 'https'}
    print(json.dumps({'title': 'Live' if 'live' in url else 'A video: "to keep"', 'uploader': 'Someone', 'duration': 12, 'is_live': 'live' in url, 'id': 'abc', 'extractor_key': 'Youtube', 'thumbnail': '',
        'formats': [{'format_id': 'sb', 'ext': 'mhtml', 'vcodec': 'none', 'acodec': 'none'}, dict(s('1', 'nl', -1), acodec=None), s('2', 'en', 10), v('3', 640, 360, 1000000), v('4', 1920, 1080, 4000000), v('5', 3840, 2160, 9000000)]}))
    sys.exit(0)
home = [x[5:] for x in a if x.startswith('home:')][0]; temp = [x[5:] for x in a if x.startswith('temp:')][0]
part = os.path.join(temp, 'x.mp4.part'); open(part, 'wb').write(b'0' * 1000)
for what, total in (('v', 4000000), ('a', 500000)):
    for i in range(1, 5):
        print('VELA downloading %d %d NA 1000000.5' % (total * i // 4, total), flush=True); time.sleep(0.6)
    if 'slow' in url: time.sleep(60)
print('VELAEND', flush=True); time.sleep(0.4)
out = os.path.join(home, 'A video é [abc].' + ('mp3' if 'mp3' in a else 'mp4'))
shutil.copyfile(os.environ['FAKE_YTDLP_FILE'], out); sys.stdout.buffer.write(('VELAFILE ' + out + '\n').encode('utf-8'))
"""

@test
def web_download(c):   # #183: a link's video, or its sound, to a file: what there is, the choices, progress, stop (nothing left behind), in the background; not in the Microsoft Store version
    if 'flatpak' in A.app: return c.ok(True, 'the stand-in for yt-dlp needs Python, which is not in the sandbox: skipped')
    d = os.path.join(OUT, c.name); shutil.rmtree(d, ignore_errors=True); to = os.path.join(d, 'dl'); os.makedirs(to)
    J = json.dumps; argf = os.path.join(d, 'args.txt'); fake = stand_in(d, FAKE_YTDLP_DL)
    yt = 'https://www.youtube.com/watch?v='; env = {'VLCR_YTDLP': fake, 'FAKE_YTDLP_ARGS': argf, 'FAKE_YTDLP_FILE': os.path.join(MEDIA, 'video.mp4')}
    dl = 'convertJobs[0]'
    c.vals, _ = run(c.name, ['wait:500', f'log:(Settings.set("downloadDir", {J(to)}), "set")',
        f'log:"can=" + [downloadable({{src:{J(yt + "a")},remote:true}}), downloadable({{src:{J(yt + "a")},remote:true,channel:true}}), downloadable({{src:"https://example.com/live.m3u8",remote:true}}), downloadable({{src:"C:/a.mp4"}})].join(",")',
        f'log:(downloadLinks({J(yt + "a")}), "open")', 'wait:1800',
        f'log:"info=" + JSON.stringify([{dl}.info.title, {dl}.toHeight, {dl}.lang, {dl}.bytes, {dl}.info.heights.map(x => x.h), {dl}.info.langs.length])',
        f'log:({dl}.start(), "start")', 'wait:900', f'log:"mid=" + {dl}.conv.busy + " " + ({dl}.conv.progress > 0.05 && {dl}.conv.progress < 0.95) + " " + Math.round({dl}.conv.speed)',
        f'log:({dl}.hideToBackground(), "bg")', 'wait:200', 'log:"bg=" + convertRunning.length + " " + dialogs', 'log:(showJob(convertRunning[0]), "show")', 'wait:300', 'log:"again=" + convertRunning.length + " " + dialogs',
        'wait:6000', f'log:"done=" + JSON.stringify([{dl}.made, {dl}.failed, {dl}.conv.busy, {dl}.conv.progress])', f'log:({dl}.done(null), "close")', 'wait:400', 'log:"closed=" + convertJobs.length + " " + dialogs',
        f'log:(downloadLinks({J(yt + "slow")}), "open")', 'wait:1800', f'log:({dl}.mode = "audio", "mode")', f'log:({dl}.start(), "start")', 'wait:1500', f'log:({dl}.conv.cancel(), "stop")', 'wait:1200',
        f'log:"stop=" + JSON.stringify([{dl}.made, {dl}.failed, {dl}.conv.busy])', f'log:({dl}.done(null), "close")', 'wait:300',
        f'log:(downloadLinks({J(yt + "live")}), "open")', 'wait:1800', f'log:"live=" + {dl}.failed', f'log:({dl}.done(null), "close")', 'wait:300',
        f'log:(downloadLinks({J(yt + "bad")}), "open")', 'wait:1800', f'log:"bad=" + {dl}.failed', f'log:({dl}.done(null), "close")'], extra_env=env)
    c.eq('can', 'true,false,false,false')
    c.ok(json.loads(c.get('info') or '[]') == ['A video: "to keep"', 1080, 'en', 4500000, [2160, 1080, 360], 2], f'what the link holds, Full HD and the original language chosen: {c.get("info")}')
    c.ok(c.get('mid') == 'true true 1000001' or c.get('mid') == 'true true 1000000', f'progress and speed: {c.get("mid")}')
    c.ok(c.get('bg') == '1 0' and c.get('again') == '0 1', f'in the background, and back: {c.get("bg")} {c.get("again")}')
    r = json.loads(c.get('done') or '[""]'); c.ok(r[1:] == ['', False, 1] and os.path.isfile(r[0]) and os.path.basename(r[0]) == 'A video é [abc].mp4', f'the file: {r}')
    c.ok(c.get('closed') == '0 0', f'closed: {c.get("closed")}')
    c.ok(c.get('stop') == '["","",false]', f'stopped: {c.get("stop")}')
    left = sorted(os.listdir(to)); c.ok(left == ['A video é [abc].mp4'], f'nothing else left in the folder: {left}')
    c.ok('live' in (c.get('live') or '') and 'Video unavailable' in (c.get('bad') or ''), f'a live stream, an error: {c.get("live")!r} {c.get("bad")!r}')
    calls = [json.loads(l) for l in open(argf, encoding='utf-8')] if os.path.exists(argf) else []
    g = [x for x in calls if '--print' in x]; v, s = (g + [[], []])[:2]
    c.ok(v[-2:] == ['--', yt + 'a'] and 'bv*+ba[language=en]/bv*+ba/b' in v and any(x.startswith('res:1080,') for x in v) and '--ffmpeg-location' in v and '--no-playlist' in v, f'asked for a video: {v}')
    c.ok(s[-2:] == ['--', yt + 'slow'] and '-x' in s and s[s.index('--audio-format') + 1] == 'm4a', f'asked for its sound: {s}')
    # the Microsoft Store version: none of it, also not when it is asked for
    n = len(calls)
    w, _ = run(c.name + '_store', ['wait:500', f'log:"can=" + canDownload + " " + downloadable({{src:{J(yt + "a")},remote:true}})', f'log:(downloadLinks({J(yt + "a")}), "open")', 'wait:800', 'log:"jobs=" + convertJobs.length + " " + dialogs'],
               extra_env=dict(env, VLCR_STORE='1'))
    calls = [json.loads(l) for l in open(argf, encoding='utf-8')]
    c.ok((w.get('can') or [''])[0] == 'false false' and (w.get('jobs') or [''])[0] == '0 0' and not [x for x in calls[n:] if '-J' in x], f'the Store version has no download: {w}')

@test
def ytdlp_update(c):   # #163: "Update now" gets yt-dlp's newest itself (checked), says when there is nothing newer, and what went wrong
    import hashlib
    if 'flatpak' in A.app: return c.ok(True, 'the sandbox: skipped')
    asset = 'yt-dlp.exe' if sys.platform == 'win32' else 'yt-dlp_macos' if sys.platform == 'darwin' else 'yt-dlp_linux'
    prof = os.path.join(OUT, c.name, 'prof'); shutil.rmtree(prof, ignore_errors=True); os.makedirs(os.path.join(prof, 'yt-dlp'))
    mine = os.path.join(prof, 'yt-dlp', asset); open(mine, 'wb').write(b'old')
    web = os.path.join(A.media, 'web', 'ytnew'); shutil.rmtree(web, ignore_errors=True); os.makedirs(web)
    new = b'the newest one' * 1000; open(os.path.join(web, asset), 'wb').write(new)
    open(os.path.join(web, 'SHA2-256SUMS'), 'w').write(hashlib.sha256(new).hexdigest() + '  ' + asset + '\n')
    up = lambda k: ['log:(YtDlp.update(true), "%s0=" + YtDlp.busy)' % k, 'until:9000:!YtDlp.busy', 'log:"%s=" + YtDlp.latest + " [" + YtDlp.state + "]"' % k]
    c.vals, _ = run(c.name, ['wait:300'] + up('a') + up('b'), extra_env={'VLCR_YTDLP_URL': WEB + '/ytnew/'}, profile=prof)
    c.ok(c.get('a0') == 'true' and c.get('a') == 'true []' and open(mine, 'rb').read() == new, f'updated: {c.get("a0")} {c.get("a")}')
    c.ok(c.get('b') == 'true []', f'nothing newer: {c.get("b")}')
    open(os.path.join(web, 'SHA2-256SUMS'), 'w').write('0' * 64 + '  ' + asset + '\n')
    v, _ = run(c.name, ['wait:300'] + up('d'), extra_env={'VLCR_YTDLP_URL': WEB + '/ytnew/'}, profile=prof)
    w, _ = run(c.name, ['wait:300'] + up('e'), extra_env={'VLCR_YTDLP_URL': WEB + '/not-there/'}, profile=prof)
    c.ok('damaged' in v.get('d', [''])[0] and open(mine, 'rb').read() == new, f'a damaged one is not used: {v.get("d")}')
    c.ok('could not be downloaded' in w.get('e', [''])[0], f'not found: {w.get("e")}')

@test
def image_subs(c):   # #174: a Blu-ray (PGS) subtitle shows, with hardware decoding on; it goes off again; the picture that stopped (#171) goes on
    d = os.path.abspath(os.path.join(A.media, 'extra', 'bluray'))
    if not os.path.exists(os.path.join(d, 'bluray.mkv')): return c.ok(True, 'older test media: skipped')
    box = lambda k: f'log:"{k}=" + player.testBars().col.split(",")[6]'   # (the picture's brightness at the middle of row 300: in the box)
    c.vals, _ = run(c.name, ['play:bluray.mkv', 'until:8000:player.time > 1500 && sb.tracks.length > 0', 'log:"hw=" + en.hwOn(current.src)',
        'log:(sb.select(0), "act=" + sb.active)', 'until:8000:player.time > 3200', 'until:8000:Number(player.testBars().col.split(",")[6]) > 200', box('on'), 'wait:300', box('on'), 'log:"spu=" + en.hwOn(current.src)',
        'log:(sb.select(-1), "off")', 'wait:900', box('off'),
        'log:(sb.select(0), "again")', 'wait:4300', box('on2'), 'wait:300', box('on2'),   # (two, a moment apart: one can fall between two subtitles)
        'log:(en.softFor = "", player.pictureStopped(false), "stopped")', 'wait:300', 'until:8000:player.framesShown > 5 && player.time > 4000', 'log:"go=" + player.playing + " " + (player.time > 4000) + " " + (player.framesShown > 5)'],
        extra_env={'VLCR_FOLDER': d})
    b = [max([int(x) for x in c.vals.get(k, []) if x.isdigit()] or [-1]) for k in ('on', 'off', 'on2')]
    c.ok(c.get('act') == '0' and b[0] > 200, f'the subtitle shows (brightness {b[0]}, hardware decoding before: {c.get("hw")})')
    c.ok(0 <= b[1] < 90 and b[2] > 200, f'off, and on again: {b[1]}, {b[2]}')
    c.ok(c.get('spu') == 'false', 'decoded on the processor while it is on')
    c.ok(c.get('go') == 'true true true', f'a picture that stopped goes on: {c.get("go")}')

@test
def speed_button(c):   # #168: the speed button: the wheel, back to 1×, the choices; and the scrollbar beside the keys in F1's window
    B = 'controls.speedButton'
    c.vals, _ = run(c.name, ['set:fitWindow=false', 'play:video.mp4', 'wait:900', 'log:(win.width = 1000, "wide")', 'wait:300', f'log:"v=" + {B}.visible', f'log:({B}.wheel(120), "w1=" + pb.speed)', f'log:({B}.wheel(60), {B}.wheel(60), "w2=" + pb.speed)', f'log:({B}.wheel(-360), "w3=" + pb.speed)',
        'wait:200', 'log:"rate=" + player.rate', f'log:({B}.choose(), "d=" + dialogs)', 'wait:300',
        f'log:"in=" + ({B}.popup.x >= 0 && {B}.popup.y >= 0 && {B}.popup.y + {B}.popup.height <= height - 40)', f'log:({B}.choose(), "x")', 'wait:200', f'log:"d2=" + dialogs + " " + ({B}.popup === null)',
        'log:(pb.setSpeed(9), "max=" + pb.speed)', 'log:(pb.setSpeed(1), "one=" + pb.speed)', 
        'log:(win.width = 720, "small")', 'wait:300', f'log:"n=" + {B}.visible + " " + (controls.seekBar.width >= 100)', 'log:(win.width = 1000, "wide")', 'wait:300',
        'set:ctl.speed=false', 'wait:100', f'log:"v2=" + {B}.visible'])
    c.ok([c.get('w1'), c.get('w2'), c.get('w3'), c.get('rate')] == ['1.1', '1.2', '0.9', '0.9'], f'the wheel: {c.get("w1")} {c.get("w2")} {c.get("w3")}, plays at {c.get("rate")}')
    c.ok(c.get('d') == '1' and c.get('in') == 'true' and c.get('d2') == '0 true', f'the choices open in the window and close: {c.get("d")} {c.get("in")} {c.get("d2")}')
    c.ok(c.get('max') == '4' and c.get('one') == '1', f'4× at most, and back: {c.get("max")} {c.get("one")}')
    c.ok(c.get('n') == 'false true', f'in a small window the timeline keeps its room (button, room): {c.get("n")}')
    c.ok(c.get('v') == 'true' and c.get('v2') == 'false', f'shown, and hidden by the setting: {c.get("v")} {c.get("v2")}')

@test
def frame_pacing(c):   # #140: frames land on the screen's refreshes evenly (24 fps on 144 Hz: 6 refreshes each, not 5 then 7)
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    import bisect, collections, statistics
    d = os.path.join(OUT, c.name, 'media'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    r = subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc2=size=640x360:rate=24000/1001', '-t', '14',
                        '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', os.path.join(d, 'pan.mp4')], capture_output=True)
    if r.returncode: return c.ok(True, f'this ffmpeg makes no test clip: skipped ({r.stderr[-120:]!r})')
    log = os.path.join(OUT, c.name, 'pacing.txt')
    if os.path.exists(log): os.remove(log)
    c.vals, _ = run(c.name, ['play:pan.mp4', 'wait:11000', 'log:"f=" + player.framesShown'], extra_env={'VLCR_FOLDER': d, 'VLCR_PACING': log, 'VLCR_PACING_IDLE': '1'})
    L = [l.split() for l in open(log)] if os.path.exists(log) else []
    vb = [int(l[1]) for l in L if l[0] == 'vb']
    if len(vb) < 100: return c.ok(int(c.get('f') or 0) > 150, f'no screen refreshes known here (no DXGI output): frames as they come, {c.get("f")} shown')
    shows = [int(l[1]) for l in L if l[0] == 'show']
    t0 = shows[0] + 4_000_000
    first = {}
    for l in L:
        if l[0] == 'swap' and int(l[1]) > t0: first.setdefault(int(l[2]), int(l[1]))
    seqs = sorted(first)
    # (the refresh a picture shows on: a present that waited for a refresh shows on that one, else on the next)
    disp = [bisect.bisect_left(vb, first[q] - 600) for q in seqs]
    gaps = [b - a for a, b in zip(disp, disp[1:])]
    vp = statistics.median(b - a for a, b in zip(vb, vb[1:]))
    want = 1001 / 24000 * 1e6 / vp
    cnt = collections.Counter(gaps)
    near = sum(n for g, n in cnt.items() if abs(g - want) < 1) / max(1, len(gaps))
    c.ok(len(gaps) > 120 and near >= 0.95, f'{len(gaps)} frames on {1e6 / vp:.1f} Hz, {want:.2f} refreshes each: {dict(sorted(cnt.items()))}, {near:.0%} on the nearest')
    if abs(want - round(want)) < 0.05:
        even = cnt[round(want)] / max(1, len(gaps))
        c.ok(even >= 0.9, f'{round(want)} refreshes each for {even:.0%} of the frames (before #140: about 75-88 % at 144 Hz)')

@test
def stats_panel(c):   # #171: the statistics panel: libVLC's counts (decoded, shown) and Vela's (to the window, left out), per second
    c.vals, _ = run(c.name, PLAY('video.mp4', 1200) + ['log:(statsOn = true, "on")', 'wait:2600',
        'log:"panel=" + statsPanel.visible + " " + statsPanel.rows.length', 'log:"s=" + ["decoded", "displayed", "toWindow"].map(k => player.stats()[k] > 0).join(" ")',
        'log:"rate=" + (statsPanel.rate.toWindow > 5)', 'log:(statsOn = false, "off")', 'wait:200', 'log:"gone=" + statsPanel.visible'])
    c.eq('panel', 'true 10'); c.eq('s', 'true true true'); c.eq('rate', 'true'); c.eq('gone', 'false')

@test
def unpaced_frames(c):   # #171: where the screen's refreshes aren't known (Linux, macOS) every frame still reaches the screen: one each picture, not the newest of those that came
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name, 'media'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    r = subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc2=size=640x360:rate=60', '-t', '12',
                        '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', os.path.join(d, 'sixty.mp4')], capture_output=True)
    if r.returncode: return c.ok(True, f'this ffmpeg makes no test clip: skipped ({r.stderr[-120:]!r})')
    log = os.path.join(OUT, c.name, 'pacing.txt')
    if os.path.exists(log): os.remove(log)
    c.vals, _ = run(c.name, ['play:sixty.mp4', 'wait:10000', 'log:"f=" + player.framesShown'], extra_env={'VLCR_FOLDER': d, 'VLCR_PACING': log, 'VLCR_PACING_IDLE': '1', 'VLCR_NO_PACE': '1'})
    L = [l.split() for l in open(log)] if os.path.exists(log) else []
    shows = [int(l[1]) for l in L if l[0] == 'show']
    if len(shows) < 200: return c.ok(int(c.get('f') or 0) > 100, f'too few frames to tell here ({len(shows)}): {c.get("f")} shown')
    t0, t1 = shows[0] + 3_000_000, shows[0] + 8_000_000
    vlc = sum(1 for l in L if l[0] == 'vlc' and t0 <= int(l[1]) < t1)
    handed = sum(1 for t in shows if t0 <= t < t1)
    seqs = sorted({int(l[2]) for l in L if l[0] == 'swap' and t0 <= int(l[1]) < t1})
    lost = sum(max(0, b - a - 1) for a, b in zip(seqs, seqs[1:]))
    c.ok(vlc > 200 and handed >= vlc - 3 and lost <= 3, f'{vlc} frames from libVLC in 5 s, {handed} to the window, {lost} never on screen')

@test
def ten_bit(c):   # #164: 10-bit video (HDR) reaches the picture as 10-bit (P010), without libVLC turning each frame into 8 bits; black bars still found
    if not A.ffmpeg: return c.ok(True, 'no ffmpeg: skipped')
    d = os.path.join(OUT, c.name, 'media'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    r = subprocess.run([A.ffmpeg, '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc2=size=640x272:rate=30', '-t', '8', '-vf', 'pad=640:360:0:44:black',
                        '-c:v', 'libx264', '-preset', 'ultrafast', '-profile:v', 'high10', '-pix_fmt', 'yuv420p10le',
                        '-color_primaries', 'bt2020', '-color_trc', 'smpte2084', '-colorspace', 'bt2020nc', os.path.join(d, 'ten.mkv')], capture_output=True)
    if r.returncode: return c.ok(True, f'this ffmpeg makes no 10-bit H.264: skipped ({r.stderr[-120:]!r})')
    c.vals, _ = run(c.name, ['play:ten.mkv', 'wait:2500', 'log:"a=" + player.framesShown', 'wait:1500', 'log:"b=" + player.framesShown',
                             'log:"tb=" + JSON.stringify(player.testBars())'], extra_env={'VLCR_FOLDER': d})
    tb = json.loads(c.get('tb') or '{}')
    c.ok(tb.get('fmt') == 26 and tb.get('planes') == 2, f'as P010: {tb.get("chroma")} → format {tb.get("fmt")}, {tb.get("planes")} planes')
    c.ok(int(c.get('b') or 0) - int(c.get('a') or 0) >= 30, f'it plays: {c.get("a")} → {c.get("b")} frames')
    c.ok(tb.get('valid') and 40 <= (tb.get('t') or 0) <= 48 and 264 <= (tb.get('h') or 0) <= 280, f'black bars in a 10-bit picture: top {tb.get("t")}, height {tb.get("h")}')

@test
def hw_decode(c):   # #159: hardware decoding asked for by name (Windows: D3D11VA, or DXVA2), Off: the processor; the graphics card preference; #171: Linux: Automatic is the processor, VA-API on request
    win = sys.platform == 'win32'; lin = sys.platform.startswith('linux')
    fake = os.path.join(OUT, c.name, 'not-vela.exe').replace(os.sep, '/')
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + ['log:"auto=" + en.options(current.src).filter(o => /avcodec-hw/.test(o)).join(",")',
                    'set:hwDecode="dxva2"', 'log:"dxva2=" + en.options(current.src).filter(o => /avcodec-hw/.test(o)).join(",")',
                    'set:hwDecode="vaapi"', 'log:"vaapi=" + en.options(current.src).filter(o => /avcodec-hw/.test(o)).join(",")',
                    'set:hwDecode="off"', 'wait:1200', 'log:"off=" + en.options(current.src).filter(o => /avcodec-hw/.test(o)).join(",")', 'log:"playing=" + player.playing',
                    f'log:"g0=" + System.gpuPreference({json.dumps(fake)})', f'log:"set=" + System.setGpuPreference(2, {json.dumps(fake)})', f'log:"g2=" + System.gpuPreference({json.dumps(fake)})',
                    f'log:"del=" + System.setGpuPreference(0, {json.dumps(fake)})', f'log:"g3=" + System.gpuPreference({json.dumps(fake)})'])
    c.ok(c.get('auto') == (':avcodec-hw=d3d11va' if win else ':avcodec-hw=none' if lin else ''), f'Automatic: {c.get("auto")!r}')
    c.ok(c.get('dxva2') == (':avcodec-hw=dxva2' if win else ':avcodec-hw=none' if lin else ''), f'DXVA2: {c.get("dxva2")!r}')
    if lin: c.ok(c.get('vaapi') == ':avcodec-hw=vaapi', f'VA-API: {c.get("vaapi")!r}')
    c.ok(c.get('off') == ':avcodec-hw=none' and c.get('playing') == 'true', f'Off: {c.get("off")!r}, playing again: {c.get("playing")}')
    if win: c.ok((c.get('g0'), c.get('set'), c.get('g2'), c.get('del'), c.get('g3')) == ('0', 'true', '2', 'true', '0'), f'graphics card preference: {c.get("g0")} {c.get("set")} {c.get("g2")} {c.get("del")} {c.get("g3")}')

@test
def sub_menu(c):   # #161: the subtitle menu in two parts: from a file, and live (Whisper) with its language and translation
    c.vals, _ = run(c.name, PLAY('tracks.mkv', 2500) + ['log:"m=" + JSON.stringify(subtitleMenu().filter(x => x).map(x => x.header ? "#" + x.header : x.label || "-"))',
                    'log:"langs=" + subtitleMenu().filter(x => x && x.label === "Spoken language")[0].sub().length',
                    'log:(subtitleMenu().filter(x => x && x.label === "Spoken language")[0].sub().filter(x => x.label === "Español")[0].action(), "lang=" + Settings.values.liveLang)'])
    m = json.loads(c.get('m') or '[]')
    c.ok('#From a file' in m and '#Live (Whisper)' in m and m.index('#From a file') < m.index('Add file…') < m.index('#Live (Whisper)') < m.index('Start live subtitles'), f'two parts: {m}')
    c.ok(int(c.get('langs') or 0) >= 19 and c.get('lang') == 'es', f'the spoken language from the menu: {c.get("langs")} {c.get("lang")}')

@test
def extensions(c):   # #163: Vela's own extensions: install (a file, the catalog), themes, stations, fonts, on/off, update, remove; bad packages refused
    import zipfile, hashlib
    d = os.path.join(OUT, c.name, 'pk'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    repo = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', 'extensions'))
    def pack(name, files):
        f = os.path.join(d, name)
        with zipfile.ZipFile(f, 'w') as z:
            for k, v in files.items(): z.writestr(k, v if isinstance(v, bytes) else json.dumps(v))
        return f.replace(os.sep, '/')
    themes = pack('themes.velaext', {'extension.json': json.load(open(os.path.join(repo, 'src', 'vela-themes', 'extension.json'), encoding='utf-8'))})
    radio = json.load(open(os.path.join(repo, 'src', 'somafm', 'extension.json'), encoding='utf-8'))
    evil = pack('evil.velaext', {'extension.json': {'id': 'evil', 'name': 'Evil', 'contributes': {'stations': [{'name': 'x', 'url': 'https://a.b/c'}]}}, '../outside.json': '{}'})
    empty = pack('empty.velaext', {'extension.json': {'id': 'empty', 'name': 'Nothing', 'contributes': {}}, 'run.exe': b'MZ'})
    font = 'C:/Windows/Fonts/arial.ttf'
    fonts = pack('fonts.velaext', {'extension.json': {'id': 'fonts', 'name': 'Fonts', 'contributes': {'fonts': [{'file': 'f/a.ttf'}]}}, 'f/a.ttf': open(font, 'rb').read()}) if os.path.exists(font) else ''
    # the catalog: a local index.json whose download is the radio package (v1.0.1, an update after 1.0.0)
    r100 = pack('radio100.velaext', {'extension.json': radio}); r101 = pack('radio101.velaext', {'extension.json': dict(radio, version='1.0.1')})
    idx = os.path.join(d, 'index.json')
    json.dump({'extensions': [{'id': 'somafm', 'name': 'SomaFM radio', 'version': '1.0.1', 'types': ['stations'], 'download': 'file:///' + r101.lstrip('/'),
                               'sha256': hashlib.sha256(open(r101, 'rb').read()).hexdigest()}]}, open(idx, 'w'))
    J = json.dumps
    c.vals, _ = run(c.name, ['nowait', 'wait:800',
        f'log:"t=" + JSON.stringify(Extensions.installFile({J(themes)}))', 'log:"themes=" + Extensions.themes.length',
        'set:theme="ext:vela-themes/midnight"', 'wait:200', 'log:"bg=" + Theme.bg',
        'log:(Extensions.setEnabled("vela-themes", false), "off=" + Extensions.themes.length)', 'wait:200', 'log:"bg2=" + Theme.bg',
        f'log:"r=" + JSON.stringify(Extensions.installFile({J(r100)}))', 'wait:800',
        'log:"st=" + library.items.filter(i => i.remote && /somafm/.test(i.src)).length', 'log:"name=" + library.item("https://ice1.somafm.com/groovesalad-128-mp3").name',
        'log:(Extensions.fetchCatalog(), "fetch")', 'wait:300', 'log:"cat=" + Extensions.catalogState + " " + Extensions.catalog.length',
        'log:(Extensions.done.connect((ok, id, e) => System.testLog("done=" + ok + " " + e)), "c")', 'log:(Extensions.installFromCatalog("somafm"), "inst")', 'wait:800', 'log:"ver=" + Extensions.installed.find(e => e.id === "somafm").version',
        f'log:"evil=" + JSON.stringify(Extensions.installFile({J(evil)}))', f'log:"empty=" + JSON.stringify(Extensions.installFile({J(empty)}))',
        f'log:"f=" + JSON.stringify({J(fonts)} ? Extensions.installFile({J(fonts)}) : {{ ok: true }})', 'log:"fonts=" + JSON.stringify(Extensions.fonts.map(x => x.name))',
        'log:"rm=" + Extensions.remove("somafm")', 'wait:800', 'log:"st2=" + library.items.filter(i => i.remote && /somafm/.test(i.src)).length',
        'log:"left=" + Extensions.installed.map(e => e.id).join(",")'],
        extra_env={'VLCR_EXT_CATALOG': idx})
    t = json.loads(c.get('t') or '{}'); r = json.loads(c.get('r') or '{}')
    c.ok(t.get('ok') and c.get('themes') == '4', f'themes installed: {t} {c.get("themes")}')
    c.ok((c.get('bg') or '').lower() == '#0e1424' and (c.get('bg2') or '').lower() == '#141414' and c.get('off') == '0', f'the theme is used, and off again: {c.get("bg")} {c.get("bg2")}')
    c.ok(r.get('ok') and c.get('st') == '10' and c.get('name') == 'SomaFM: Groove Salad', f'stations in Network: {c.get("st")} {c.get("name")!r}')
    c.ok(c.get('cat') == 'ok 1' and c.get('ver') == '1.0.1', f'the catalog updates it: {c.get("cat")} {c.get("ver")}')
    ev = json.loads(c.get('evil') or '{}'); em = json.loads(c.get('empty') or '{}')
    prof = os.path.join(OUT, c.name, 'profile')   # (a path out of the folder: refused, or kept inside it by Qt's zip reader)
    c.ok(not em.get('ok') and not os.path.exists(os.path.join(prof, 'outside.json')) and not os.path.exists(os.path.join(prof, 'extensions', 'outside.json')), f'refused or kept inside: {ev} / {em.get("error")}')
    if fonts: c.ok(json.loads(c.get('f') or '{}').get('ok') and 'Arial' in (c.get('fonts') or ''), f'fonts: {c.get("fonts")}')
    c.ok(c.get('rm') == 'true' and c.get('st2') == '0' and 'somafm' not in (c.get('left') or ''), f'removed, and its stations too: {c.get("st2")} left {c.get("left")}')

@test
def tv_channels(c):   # #165: channel lists: read (names, groups, user agent), search, groups, favourites, play, refresh, a list of an extension, bad ones refused
    J = json.dumps
    os.makedirs(os.path.join(A.media, 'web', 'tv'), exist_ok=True)
    lst = os.path.join(A.media, 'web', 'tv', 'list.m3u')
    m3 = os.path.join(A.media, 'web', 'hls'); hls = WEB + '/hls/' + next(f for f in sorted(os.listdir(m3)) if f.endswith('.m3u8'))
    guarded = WEB + '/guarded/hls/' + hls.rsplit('/', 1)[1]
    rows = ['#EXTM3U x-tvg-url="http://x/y.xml"',
            '#EXTINF:-1 tvg-id="One.nl" tvg-logo="" group-title="News;Public",One, the first', '#EXTVLCOPT:http-referrer=https://example.test/page', '#EXTVLCOPT:http-user-agent=TestBrowser/1.0', '#EXTVLCOPT:sout=#file{dst=C:/evil.ts}', guarded,
            '#EXTINF:-1 tvg-id="Two.be" group-title="Movies, and series",Two Ünï', hls + '?two',
            '#EXTINF:-1,Local file', 'file:///C:/Windows/win.ini', '#EXTINF:-1,Relative', 'some/file.ts',
            '#EXTINF:-1 group-title="News",Dead', WEB + '/tv/none.m3u8']
    many = [x for i in range(12000) for x in (f'#EXTINF:-1 group-title="Bulk",Channel {i:05d}', f'http://127.0.0.1:9/ch/{i}')]
    open(lst, 'w', encoding='utf-8').write('\n'.join(rows + many) + '\n')
    open(os.path.join(A.media, 'web', 'tv', 'page.html'), 'w').write('<!DOCTYPE html><html></html>')
    ext = os.path.join(OUT, c.name, 'ext'); os.makedirs(ext, exist_ok=True)
    json.dump({'id': 'tvtest', 'name': 'TV', 'contributes': {'channels': [{'name': 'From ext', 'url': WEB + '/tv/list.m3u?ext'}]}}, open(os.path.join(ext, 'extension.json'), 'w'))
    e = J(os.path.join(ext, 'extension.json').replace(os.sep, '/'))
    url = WEB + '/tv/list.m3u'
    c.vals, prof = run(c.name, ['nowait', 'log:"lib0=" + library.items.length', 'view:tv', 'wait:800', 'log:"none=" + channels.item.none',
        'log:(Channels.added.connect((id, ok, err) => System.testLog("added=" + ok + " " + err)), "c")',
        f'log:(Channels.add({J(WEB + "/tv/page.html")}, ""), "a")', 'wait:900', f'log:(Channels.add({J(hls)}, ""), "a")', 'wait:900', f'log:(Channels.add({J(WEB + "/tv/nope.m3u")}, ""), "a")', 'wait:900', 'log:"bad=" + Channels.lists.length + " [" + Channels.add("C:/not/there.m3u", "") + "]"',
        f'log:(Channels.add({J(url)}, "Mine"), "a")', 'wait:1500', 'log:"total=" + Channels.total', 'log:"groups=" + Channels.groups.map(g => g.name + ":" + g.count).join("|")', 'log:"names=" + [0, 1, 2].map(i => Channels.item(i).name).join("|")',
        'log:"opts=" + JSON.stringify(Channels.item(0).opts)', 'log:"lib1=" + library.items.length',
        'log:(Channels.group = "News", "g=" + Channels.count)', 'log:(Channels.group = "", Channels.query = "channel 0119", "q=" + Channels.count)', 'log:(Channels.query = "ünï", "q2=" + Channels.count)',
        'log:(Channels.toggleFavourite(Channels.item(0)), "fav=" + Channels.favourites)', 'log:(Channels.query = "", "x")',
        'log:(channels.item.play(0), "play")', 'wait:4000', 'log:"playing=" + player.playing + " " + player.videoSize.width + " " + (current || {}).name', 'log:"queue=" + pb.queue().length', 'log:(pb.step(1), "n")', 'wait:3000', 'log:"next=" + (current || {}).name + " " + player.playing',
        'log:(pb.step(1), "n")', 'wait:4000', 'log:"dead=" + (current || {}).name + " " + player.playing', 'log:"recent=" + library.recent.length', 'log:(pb.stop(), "s")', 'wait:500', 'log:"back=" + nav.view + " " + inPlayer',
        f'log:"ext=" + Extensions.installFile({e}).ok', 'wait:600', 'log:"lists=" + Channels.lists.map(l => l.name + "/" + l.ext).join("|")', 'log:(Extensions.remove("tvtest"), "rm")', 'wait:400', 'log:"lists2=" + Channels.lists.map(l => l.name).join("|")',
        'log:(Channels.list = "fav", "favs=" + Channels.count + " " + Channels.item(0).name)',
        'set:webLinks="any"', 'log:"web=" + [{ src: "http://tv.test/live/1", remote: true, channel: true }, { src: "http://tv.test/live/1", remote: true }, { src: "https://www.youtube.com/watch?v=x", remote: true, channel: true }].map(i => pb.webLink(i)).join(" ")'])
    if c.get('web') != 'false false false': c.eq('web', 'false true true')   # (a provider's channel never goes through yt-dlp; all false: no yt-dlp on this system)
    c.eq('none', 'true'); ad = c.vals.get('added') or []
    c.ok(len(ad) == 4 and [a.split(' ')[0] for a in ad] == ['false', 'false', 'false', 'true'] and 'web page' in ad[0] and 'single stream' in ad[1] and '404' in ad[2], f'a web page, a stream and a missing list are refused, the list is added: {ad}')
    c.eq('bad', '0 []'); c.eq('total', 12003); c.eq('groups', 'Bulk:12000|Movies, and series:1|News:2|Public:1'); c.eq('names', 'One, the first|Two Ünï|Dead')
    c.eq('opts', '[":http-user-agent=TestBrowser/1.0",":http-referrer=https://example.test/page"]')
    c.ok(c.get('lib0') == c.get('lib1'), f'the library keeps its items: {c.get("lib0")} → {c.get("lib1")}')
    c.eq('g', 2); c.eq('q', 12); c.eq('q2', 1); c.eq('fav', 1)
    c.ok(re.match(r'true [1-9]\d* One, the first', c.get('playing') or ''), f'plays with the user agent and referrer of the list: {c.get("playing")}'); c.eq('queue', 500)
    c.eq('next', 'Two Ünï true'); c.eq('dead', 'Dead false'); c.eq('recent', 0); c.eq('back', 'tv false')
    c.eq('ext', 'true'); c.eq('lists', 'Mine/|From ext/tvtest'); c.eq('lists2', 'Mine'); c.eq('favs', '1 Two Ünï')
    # the next start: the list comes from its copy, the favourite follows a new address
    moved = [r.replace('?two', '?moved') for r in rows]; open(lst, 'w', encoding='utf-8').write('\n'.join(moved) + '\n')
    v, _ = run(c.name, ['nowait', 'view:tv', 'wait:700', 'log:"list=" + Channels.list + " " + Channels.count', 'log:(Channels.list = Channels.lists[0].id, "copy=" + Channels.total)', 'log:(Channels.refresh(Channels.list), "r")', 'wait:1200', 'log:"after=" + Channels.total',
                        'log:(Channels.list = "fav", "moved=" + Channels.item(0).src)', 'log:(Channels.remove(Channels.lists[0].id), "left=" + Channels.lists.length + " " + Channels.favourites)'], profile=prof)
    c.vals = v
    # #167: the list and the group you chose are there again at the next start
    for x in ('_g1', '_g2'): os.makedirs(os.path.join(OUT, c.name + x), exist_ok=True)
    p2 = os.path.join(OUT, c.name, 'prof2'); shutil.rmtree(p2, ignore_errors=True); open(lst, 'w', encoding='utf-8').write('\n'.join(rows) + '\n')
    run(c.name + '_g1', ['nowait', 'view:tv', 'wait:600', f'log:(Channels.add({J(url)}, "Mine"), "a")', 'wait:1200', f'log:(Channels.add({J(url + "?b")}, "Other"), "a")', 'wait:1200', 'log:(Channels.group = "News", "g")', 'wait:300'], profile=p2)
    g, _ = run(c.name + '_g2', ['nowait', 'view:tv', 'wait:900', 'log:"g=" + Channels.lists.find(l => l.id === Channels.list).name + " " + Channels.group + " " + Channels.count', 'log:(Channels.list = Channels.lists[0].id, "g=" + Channels.group + "|" + Channels.count)',
                                'log:(Channels.list = Channels.lists[1].id, "g=" + Channels.group)'], profile=p2)
    c.ok(g.get('g') == ['Other News 2', '|3', 'News'], f'the list and its group stay: {g.get("g")}')
    c.eq('list', 'fav 1'); c.eq('copy', 12003); c.eq('after', 3); c.has('moved', '?moved'); c.eq('left', '0 1')

@test
def volume_boost(c):   # #168: the most the volume can be goes to libVLC when a file opens (heard at once above 100 %); not in the middle of one, except for the voice that reads subtitles
    c.vals, _ = run(c.name, ['set:volume=0', 'set:gain=200', 'set:maxVolume=200', 'log:"b0=" + player.boost'] + PLAY('video.mp4', 1200) + ['log:"b1=" + player.boost', 'set:gain=130', 'wait:900', 'log:"b2=" + player.boost',
                    'log:(playItem(win.current), "again")', 'wait:900', 'log:"b3=" + player.boost.toFixed(1) + " " + player.playing', 'set:readAloud=true', 'wait:1500', 'log:"b4=" + player.boost + " " + player.playing'])
    c.eq('b0', 1); c.eq('b1', 2); c.eq('b2', 2); c.eq('b3', '1.3 true'); c.eq('b4', '1 true')

@test
def slider_wheel(c):   # #157: the wheel over a slider, a notch at a time; on a page that scrolls only with Ctrl: without it the page scrolls
    P = 'controls.speedButton.popup'; pt = f'{P}.contentItem.children[1].mapToItem(null, 60, {P}.contentItem.children[1].height - 18)'
    W = lambda n: [f'log:(System.testWheel(win, {pt}.x, {pt}.y, {n}), "w")', 'wait:250']
    # the slider for the boost in the quick settings
    find = '(f => f(f, quick))((f, o) => o.label === "Volume boost" && o.setValue ? o : Array.from(o.children || []).reduce((r, k) => r || f(f, k), null))'
    Q = lambda n, ctrl: [f'log:(pb.ab = {{ a: null, b: null, p: {find}.mapToItem(null, 60, {find}.height - 18) }}, System.testWheel(win, pb.ab.p.x, pb.ab.p.y, {n}, {ctrl}), "w")', 'wait:350']
    c.vals, _ = run(c.name, ['size:1100x700', 'set:fitWindow=false', 'set:gain=100'] + PLAY('video.mp4', 900) + ['log:(controls.speedButton.choose(), "open")', 'wait:300'] + W(1) + ['log:"s1=" + pb.speed.toFixed(2)'] + W(-3) + ['log:"s2=" + pb.speed.toFixed(2)', 'log:(controls.speedButton.choose(), "close")',
                    'quick:audio', 'wait:600', f'log:"y0=" + {find}.mapToItem(null, 0, 0).y'] + Q(2, 'true') + ['log:"g1=" + Settings.values.gain', f'log:"y1=" + {find}.mapToItem(null, 0, 0).y'] + Q(-1, 'false') + ['log:"g2=" + Settings.values.gain', f'log:"y2=" + {find}.mapToItem(null, 0, 0).y'])
    c.eq('s1', '1.10'); c.eq('s2', '0.80'); c.eq('g1', '104'); c.eq('g2', '104')
    c.ok(c.get('y0') == c.get('y1') and float(c.get('y2') or 1e9) < float(c.get('y1') or 0) - 20, f'the page scrolls without Ctrl only: {c.get("y0")}, {c.get("y1")}, {c.get("y2")}')

@test
def home_rows(c):   # #174: Home: what was watched last comes first, and a new file in a media folder is at the front of Recently added
    d = os.path.join(OUT, c.name + '-files'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d); src = os.path.join(A.media, 'media', 'video.mp4')
    for i in range(17): shutil.copyfile(src, os.path.join(d, f'film{i + 10}.mp4'))
    time.sleep(1.2); shutil.copyfile(src, os.path.join(d, 'znew.mp4'))
    c.vals, _ = run(c.name, ['until:9000:library.items.length > 17', 'log:(library.items.forEach((x, i) => { if (i < 12 || /znew/.test(x.src)) library.setPosition(x.src, 6) }), "p")', 'log:(library.addRecent(library.items[3].src), library.addRecent(library.items.find(x => /znew/.test(x.src)).src), "r")',
        'view:home', 'wait:300', 'log:"home=" + pg.cards.map(x => x.kind === "section" ? "|" : x.it ? x.it.src.replace(/.*[\\\\/]/, "").replace(".mp4", "") : "").join(" ")'], extra_env={'VLCR_FOLDER': d})
    q = [x.split() for x in (c.get('home') or '').split('|')]
    c.ok(len(q) == 3 and q[1][:2] == ['znew', 'film13'] and len(q[1]) == 10, f'watched last first: {q[1:2]}')
    c.ok(len(q) == 3 and q[2][:1] == ['znew'] and len(q[2]) == 15, f'the new one first: {q[2:]}')

@test
def click_closes(c):   # #168: the click on the video that closes a menu, the speed popup or the queue over it does nothing else
    CLICK = ['log:(System.testClick(win, playerView.mapToItem(null, 0, 0).x + 60, playerView.mapToItem(null, 0, 0).y + playerView.height / 3), "c")', 'wait:600']
    L = lambda k: [f'log:"{k}=" + player.playing + " " + dialogs + " " + queuePanel.open']
    c.vals, _ = run(c.name, ['size:1100x700', 'set:fitWindow=false'] + PLAY('video.mp4', 1200) + ['log:(menu(playerMenu(), 500, 200), "m")', 'wait:300'] + L('m0') + CLICK + L('m1')
                    + ['log:(controls.speedButton.choose(), "s")', 'wait:300'] + L('s0') + CLICK + L('s1') + ['seek:1', 'log:(toggleQueue(), "q")', 'wait:300'] + L('q0') + CLICK + L('q1') + CLICK + ['until:4000:!player.playing'] + L('p'))   # (back to the start: the clip is 12 s, and a click on a video that is over plays it again)
    c.eq('m0', 'true 1 false'); c.eq('m1', 'true 0 false'); c.eq('s0', 'true 1 false'); c.eq('s1', 'true 0 false')
    c.eq('q0', 'true 0 true'); c.eq('q1', 'true 0 false'); c.eq('p', 'false 0 false')   # (nothing open: it pauses)

@test
def fs_cover(c):   # #168: the window is black while it grows to full screen, and F twice in a row stays in the window; the quick settings end above the control bar
    c.vals, _ = run(c.name, ['set:fitWindow=false'] + PLAY('video.mp4', 1200) + ['log:(win.toggleFs(), "c0=" + win.fsGoing + " " + win.fullscreen)', 'wait:1200', 'log:"c1=" + win.fsGoing + " " + win.fullscreen', 'quick:video', 'wait:300',
                    'log:"gap=" + (win.height - controls.height - quick.mapToItem(null, 0, quick.height).y)', 'log:(win.toggleFs(), "o0=" + win.fsLeaving + " " + win.fullscreen)', 'wait:1200', 'log:"c2=" + win.fsGoing + " " + win.fullscreen', 'log:"o1=" + win.fsLeaving',
                    'log:(win.toggleFs(), win.toggleFs(), "twice")', 'wait:900', 'log:"c3=" + win.fsGoing + " " + win.fullscreen + " " + win.fsWanted'])
    c.eq('c1', 'false true'); c.eq('gap', 12); c.eq('c2', 'false false')
    if sys.platform != 'darwin': c.eq('c0', 'true false'); c.eq('o0', 'true true'); c.eq('o1', 'false'); c.eq('c3', 'false false false')   # (macOS animates it itself)

@test
def pip_controls(c):   # #143: what the picture-in-picture window shows on hover, by its size; its buttons work
    sizes = (420, 340, 260, 210); at = lambda w: [f'log:(pip.width = {w}, "w")', 'wait:500', f'log:"w{w}=" + pip.shownControls']
    c.vals, _ = run(c.name, PLAY('video.mp4', 1200) + ['key:i', 'wait:700'] + sum((at(w) for w in sizes), []) + ['log:(pip.width = 420, "w")', 'wait:500',
                    'log:(System.testClick(pip, pip.width - 14, pip.height - 52), "seek")', 'until:4000:player.time > 10000', 'log:"t=" + (player.time > 10000 || player.time)',
                    'log:(System.testClick(pip, pip.width - 24, pip.height - 23), "fs")', 'wait:1500', 'log:"fs=" + pipOpen + " " + win.fullscreen + " " + win.inPlayer'])
    c.eq('w420', 'time line skips'); c.eq('w340', 'line skips'); c.eq('w260', 'skips'); c.eq('w210', '')
    c.eq('t', 'true'); c.eq('fs', 'false true true')

@test
def pip_corner(c):   # #143: a wide and a tall video in turn: the window stays in its corner and whole on the screen, open or opened again
    G = lambda k: ['log:"%s=" + [pip.x - pip.screen.virtualX, pip.y - pip.screen.virtualY, pip.width, pip.height, pip.screen.width, pip.screen.height, pip.contentItem.width, pip.contentItem.height].join(" ")' % k]
    tall = json.dumps(os.path.join(os.path.abspath(A.media), 'extra', 'tall.mp4').replace('\\', '/')); back = ['log:(playItem(library.item(library.items.find(i => /video.mp4$/.test(i.src)).src)), "wide")', 'wait:1500']
    c.vals, _ = run(c.name, PLAY('video.mp4', 1200) + ['key:i', 'wait:800'] + G('a') + [f'log:(addSources([{tall}]), "tall")', 'wait:2000'] + G('b') + ['log:"ctl=" + pip.shownControls', 'key:i', 'wait:500', 'key:i', 'wait:800'] + G('c')
                    + back + G('d') + ['key:i', 'wait:500', f'log:(addSources([{tall}]), "tall")', 'wait:1500', 'key:i', 'wait:800'] + G('e')
                    + ['log:(System.setGeometry(pip, pip.screen.virtualX + pip.screen.width - 140, pip.screen.virtualY + 40, pip.width, pip.height), "off")', 'wait:400', 'key:i', 'wait:500', 'key:i', 'wait:800'] + G('f')
                    + ['log:(System.setGeometry(pip, pip.screen.virtualX + 10, pip.screen.virtualY + 40, pip.width, pip.height), "tl")', 'wait:400'] + back + G('g'))
    v = {k: [float(x) for x in (c.get(k) or '0 0 1 1 0 0 0 0').split()] for k in 'abcdefg'}
    for k, (x, y, w, h, sw, sh, cw, ch) in v.items():
        c.ok(cw == w and ch == h, f'{k}: what is in it is as large as the window: {v[k]}')
        c.ok(x >= 0 and y >= 0 and x + w <= sw and y + h <= sh, f'{k}: whole on the screen: {v[k]}')
        c.ok(abs(w / h - (9 / 16 if k in 'bcef' else 16 / 9)) < 0.03, f'{k}: the shape of the video: {v[k]}')
    c.eq('ctl', 'line skips')   # (narrow, but they fit)
    corner = lambda k: (v[k][0] + v[k][2], v[k][1] + v[k][3])
    for k in 'bcde': c.ok(max(abs(p - q) for p, q in zip(corner(k), corner('a'))) <= 2, f'{k}: in the same corner: {corner(k)}, was {corner("a")}')
    c.ok(max(abs(p - q) for p, q in zip(v['d'][:4], v['a'][:4])) <= 2, f'back to a wide video: the window it was: {v["d"]}, was {v["a"]}')
    c.ok(abs(v['g'][0] - 10) <= 2 and abs(v['g'][1] - 40) <= 2, f'at the top left it stays at the top left: {v["g"]}')

@test
def max_clean(c):   # #143: while the window is maximised or restored it is empty, until it has drawn itself at its new size; then it shows everything again
    if sys.platform != 'win32': return c.ok(True, 'only Windows does this: skipped')
    # (pb.ab: w the width it had, n the pictures drawn since at another width, bad those of the first two that weren't empty)
    hook = 'log:(pb.ab = { a: null, b: null, w: 0, n: 0, bad: 0 }, win.frameSwapped.connect(() => pb.ab.w && win.width !== pb.ab.w && ++pb.ab.n < 3 && !maxCover.visible && ++pb.ab.bad), "hook")'
    T = lambda k: ['log:(pb.ab.w = win.width, pb.ab.n = 0, win.toggleMax(), "%s=" + win.maxing + " " + maxCover.visible)' % k, 'wait:1100', 'log:"%s_end=" + win.maximized + " " + win.maxing + " " + maxCover.visible + " " + (pb.ab.n > 2) + " " + pb.ab.bad' % k]
    c.vals, _ = run(c.name, ['set:fitWindow=false', 'size:960x600'] + PLAY('video.mp4', 1500) + [hook] + T('max') + T('back'))
    c.eq('max', 'true true'); c.eq('max_end', 'true false false true 0'); c.eq('back', 'true true'); c.eq('back_end', 'false false false true 0')

@test
def rail_fold(c):   # #143: the arrow under the views shows their names or only the icons; Videos opens at its first page, Back goes to the folder you were in
    J = 'log:"%s=" + rail.width + " " + !!Settings.values.navExpanded'
    click = lambda it: 'log:(System.testClick(win, %s.mapToItem(null, %s.width / 2, %s.height / 2).x, %s.mapToItem(null, 0, %s.height / 2).y), "c")' % ((it,) * 5)
    D = 'log:"%s=" + nav.view + " " + (nav.dir.videos || "-")'
    c.vals, _ = run(c.name, ['view:videos', 'size:1100x700', 'wait:900', J % 'a', click('rail.fold'), 'wait:500', J % 'b', click('rail.fold'), 'wait:500', J % 'c', 'size:1100x380', 'wait:400', 'log:"low=" + rail.fold.visible',
                             'log:(win.openDir("X:/some/folder"), "dir")', 'wait:300', D % 'in', 'log:(win.showView("home"), "h")', 'log:(win.showView("videos"), "v")', 'wait:300', D % 'top', 'log:(win.goBack(), win.goBack(), "bk")', 'wait:300', D % 'again'])
    c.eq('a', '52 false'); c.eq('b', '200 true'); c.eq('c', '52 false'); c.eq('low', 'false')
    c.eq('in', 'videos X:/some/folder'); c.eq('top', 'videos -'); c.eq('again', 'videos X:/some/folder')

@test
def seek_wheel(c):   # #157: the mouse wheel over the seek bar seeks by the skip interval (up: forward)
    pt = 'controls.seekBar.mapToItem(null, controls.seekBar.width / 2, controls.seekBar.height / 2)'   # (no ; in a step: steps are split at ;)
    c.vals, _ = run(c.name, ['set:jump=5'] + PLAY('video.mp4', 1500) + ['pause', 'seek:1', 'wait:700', 'log:"t0=" + player.time',
                             f'log:(System.testWheel(win, {pt}.x, {pt}.y, 2), "w")', 'wait:900', 'log:"t1=" + player.time',
                             f'log:(System.testWheel(win, {pt}.x, {pt}.y, -1), "w")', 'wait:900', 'log:"t2=" + player.time'])
    t0, t1, t2 = (int(c.get(k) or 0) for k in ('t0', 't1', 't2'))
    c.ok(9000 <= t1 - t0 <= 11000, f'two notches up: +10 s ({t0} → {t1})'); c.ok(4000 <= t1 - t2 <= 6000, f'one notch down: −5 s ({t1} → {t2})')

@test
def shuffle_play(c):   # #160: Shuffle play on a page plays all of it in a random order, Next follows that order
    c.vals, _ = run(c.name, ['view:videos', 'wait:800', 'log:"n=" + pageItems().length', 'log:(shufflePlay(pageItems()), "q=" + pb.queue().length)', 'wait:1500',
                             'log:"first=" + (current ? current.src : "")', 'log:"order=" + pb.queue().map(x => x.src).join("|")'])
    n = int(c.get('n') or 0); q = int(c.get('q') or 0)
    c.ok(n >= 2 and q == n, f'the whole page in the queue: {q} of {n}')
    order = (c.get('order') or '').split('|'); c.ok(len(set(order)) == len(order) == n, 'each once')
    c.ok((c.get('first') or '') == order[0], f'starts at the shuffled list\'s first: {c.get("first")}')

@test
def sub_charset(c):   # #158: an .srt saved in Windows-1252 (accents, ñ) shows every line, with the right letters
    d = os.path.join(OUT, c.name); os.makedirs(d, exist_ok=True); f = os.path.join(d, 'es.srt')
    open(f, 'wb').write('1\n00:00:00,500 --> 00:00:04,000\nAquí está el niño\n\n2\n00:00:04,500 --> 00:00:08,000\nSin acentos\n'.encode('cp1252'))
    u = os.path.join(d, 'utf.srt'); open(u, 'wb').write('1\n00:00:00,500 --> 00:00:04,000\nAquí está el niño\n'.encode('utf-8'))
    c.vals, _ = run(c.name, ['set:subEncoding="1252"', 'nowait', 'wait:800', f'log:"d=" + JSON.stringify(subs.testDecode({json.dumps(f.replace(os.sep, "/"))}))', f'log:"u=" + JSON.stringify(subs.testDecode({json.dumps(u.replace(os.sep, "/"))}))']
                    + PLAY('video.mp4', 1000) + [f'log:(sb.addFile({json.dumps(f.replace(os.sep, "/"))}, true), "add")', 'wait:2500', 'log:"cues=" + JSON.stringify((sb.tracks[sb.active] || {}).cues ? sb.tracks[sb.active].cues.map(x => x.h) : null)'])
    c.ok('Aquí está el niño' in (c.get('d') or ''), f'Windows-1252 read right: {c.get("d")!r}'); c.ok('Aquí está el niño' in (c.get('u') or ''), f'UTF-8 stays UTF-8: {c.get("u")!r}')
    c.ok('Aquí está el niño' in (c.get('cues') or '') and 'Sin acentos' in (c.get('cues') or ''), f'both lines as subtitles: {c.get("cues")}')

@test
def net_buffer(c):   # #141: the network buffer reaches every file as network-caching, and from 30 s also VLC's own buffer for HLS / DASH
    c.vals, _ = run(c.name, ['set:netBuffer=5'] + PLAY('video.mp4', 1800) + ['log:"o5=" + en.options(current.src).join(" ")',
                             'set:netBuffer=30', 'log:"o30=" + en.options(current.src).join(" ")',
                             'set:vlcArgs="--network-caching=7000"', 'log:"own=" + en.options(current.src).join(" ")', 'log:"t=" + player.time'])
    o5, o30, own = c.get('o5') or '', c.get('o30') or '', c.get('own') or ''
    c.ok(':network-caching=5000' in o5 and 'adaptive' not in o5, f'5 s: {o5!r}')
    c.ok(':network-caching=30000' in o30 and ':adaptive-livedelay=30000' in o30 and ':adaptive-maxbuffer=60000' in o30, f'30 s: {o30!r}')
    c.ok(own.index(':network-caching=7000') > own.index(':network-caching=30000'), f'your own option comes after (wins): {own!r}')
    c.ok(int(c.get('t') or 0) > 500, f'plays ({c.get("t")} ms)')
    v, _ = run(c.name + '_hls', ['set:netBuffer=30', f'playfile:{WEB}/hls/index.m3u8', 'wait:6000', 'log:"playing="+player.playing', 'log:"time="+player.time', 'log:"error="+player.error'])
    c.ok(v.get('playing', [''])[-1] == 'true' and int((v.get('time') or ['0'])[-1]) > 500 and not (v.get('error') or [''])[-1], f'an HLS stream with the 30 s buffer plays: {v}')

@test
def vlc_args(c):   # #123: Extra VLC options go to every file; an option libVLC doesn't know doesn't stop playback
    c.vals, _ = run(c.name, ['set:vlcArgs="--network-caching=3000 --bogus-option-x=1 --gnutls-priorities=\\"PERFORMANCE\\""'] + PLAY('video.mp4', 2500)
                    + ['log:"opts=" + en.options(current.src).join(" ")', 'log:"t=" + player.time'])
    o = c.get('opts'); c.ok(':network-caching=3000' in o and ':gnutls-priorities=PERFORMANCE' in o, f'options: {o!r}')
    c.ok(int(c.get('t') or 0) > 500, f'plays ({c.get("t")} ms)')

@test
def open_in_vlc(c):   # #128: VLC's command line from "Open in VLC": the referrer and user agent go with the stream, the page is not queued, the title is used
    url = f'{WEB}/guarded/hls/index.m3u8'
    args = ['--http-referrer', 'https://example.test/page', '--http-user-agent', 'Mozilla/5.0 TestBrowser', '--fullscreen', url, ':meta-title=Episode 8']
    c.vals, _ = run(c.name, [
        f'log:"parsed=" + JSON.stringify(System.testArgs({js(args)}))',
        f'log:(en.addSrcOpts(System.testArgs({js(args)}).reduce((m, x) => (m[x.src] = x, m), {{}})), queueList = null, addSources([{js(url)}]), "added")',
        'wait:6000', 'log:"playing=" + player.playing + " " + (player.time > 0) + " " + current.name', 'log:"opts=" + en.options(current.src).join(" ")'])
    p = json.loads(c.get('parsed'))
    c.ok(len(p) == 1 and p[0]['src'] == url and p[0]['title'] == 'Episode 8', f'one source, the stream, with its title: {p!r}')
    c.ok(':http-referrer=https://example.test/page' in p[0]['opts'] and ':http-user-agent=Mozilla/5.0 TestBrowser' in p[0]['opts'] and not any('fullscreen' in o for o in p[0]['opts']), f'options: {p[0]["opts"]!r}')
    c.ok(c.get('playing') == 'true true Episode 8', f'plays with the referrer, under its title ({c.get("playing")}; server allowed {GUARD["allowed"]}, refused {GUARD["denied"]})')

@test
def minimize_max(c):   # #129: a maximised window that is minimised comes back maximised
    c.vals, _ = run(c.name, ['wait:1800', 'log:(win.maximizeWin(), "max")', 'wait:800', 'log:"v0=" + win.maximized', 'log:"z0=" + System.testZoomed(win)', 'log:(win.minimizeWin(), "min")', 'wait:800',
                             'log:"v1=" + win.visibility', 'log:(System.testRestore(win), "res")', 'wait:1500', 'log:"v2=" + win.maximized + " " + win.visibility', 'log:"trail=" + win.visTrail', 'log:"z2=" + System.testZoomed(win)', 'log:(win.toggleFs(), "fs")', 'wait:900', 'log:(win.toggleFs(), "fs")', 'wait:1200', 'log:"z3=" + System.testZoomed(win) + " " + win.maximized + " " + win.fullscreen'])
    c.eq('v0', 'true'); c.eq('v1', '3'); c.ok(c.get('v2').startswith('true '), f'maximised again ({c.get("v2")})')
    c.eq('z0', 'true'); c.eq('z2', 'true'); c.eq('z3', 'true true false')   # #134: for the system too, also after fullscreen

@test
def startup_log(c):   # #131: every start writes how long its parts took to startup.log in the data folder
    c.vals, prof = run(c.name, ['wait:6500', 'log:"line=" + System.startupLine()'])
    p = os.path.join(prof, 'startup.log')
    text = open(p, encoding='utf-8').read() if os.path.exists(p) else ''
    c.ok(all(k in text for k in ('interface loaded', 'window shown', 'libVLC started', 'library read')), f'startup.log: {text.strip()!r}')
    c.ok('window shown' in c.get('line'), f'line: {c.get("line")!r}')

def _handover(c, hang):
    srv = 'vela-test-%d' % os.getpid()
    first = {}
    t = threading.Thread(target=lambda: first.update(vals=run(c.name + '-a', ['wait:9000'], extra_env=dict({'VLCR_SERVER': srv}, **({'VLCR_TEST_NO_ACK': '1'} if hang else {})))[0]))
    t.start(); time.sleep(4)
    t0 = time.time()
    second, _ = run(c.name + '-b', ['wait:2500', 'log:"line=" + System.startupLine()'], extra_env={'VLCR_SERVER': srv, 'ARGS': os.path.join(MEDIA, 'video.mp4')})
    took = time.time() - t0
    t.join()
    return first.get('vals', {}), second, took

@test
def slow_vlc_stop(c):   # a file stopped or paused while libVLC still starts does not play once it is ready
    for k, step in (('stop', 'log:(pb.stop(), "did=stop")'), ('pause', 'pause')):
        v, _ = run(c.name + '-' + k, ['nowait', 'play:video.mp4', step, 'log:"early=" + (player.version !== "")', 'wait:9000', 'log:"playing=" + player.playing + " " + player.time'],
                   extra_env={'VLCR_TEST_SLOW_VLC': '5000'})
        c.ok(v.get('early') == ['false'], f'{k}: libVLC was still starting ({v.get("early")})')
        c.ok((v.get('playing') or [''])[0].startswith('false'), f'{k}: does not play ({v.get("playing")})')

@test
def slow_vlc(c):   # #131: while libVLC starts slowly the window is already there, and a file asked for meanwhile plays once it is ready
    c.vals, _ = run(c.name, ['nowait', 'play:video.mp4', 'wait:10000', 'log:"line=" + System.startupLine()', 'log:"playing=" + player.playing + " " + (player.time > 0)'],
                    extra_env={'VLCR_TEST_SLOW_VLC': '6000'})
    import re as _re
    ms = dict((k, int(v)) for k, v in _re.findall(r'(window shown|libVLC started) (\d+)', c.get('line')))
    c.ok(ms.get('window shown', 1e9) + 2500 < ms.get('libVLC started', 0), f'window before libVLC: {c.get("line")!r}')
    text = open(os.path.join(_, 'startup.log'), encoding='utf-8').read() if os.path.exists(os.path.join(_, 'startup.log')) else ''
    c.ok('libVLC started' in text, f'startup.log waits for libVLC: {text.strip()!r}')
    c.eq('playing', 'true true')

@test
def handover(c):   # #131: a second start hands its file to the running Vela, which answers, and ends at once
    a, b, took = _handover(c, False)
    c.ok(took < 3 and not b, f'second start ended at once ({took:.1f} s, logged {sorted(b)})')
    c.ok(any('video.mp4' in v for v in a.get('opened', [])) or 'opened' in str(a), f'the running Vela got the file: {a!r}')

@test
def handover_hang(c):   # #131: a running Vela that doesn't answer (closing, hanging): the second start goes on by itself
    a, b, took = _handover(c, True)
    line = (b.get('line') or [''])[0]
    c.ok('did not answer' in line and 'window shown' in line, f'second start opened its own window: {line!r} ({took:.1f} s)')

@test
def new_window(c):   # #176: with "Open files in a new window" a file gets a window beside the one that plays, files chosen together share one, and neither window wipes what the other keeps
    srv, prof, got = 'vela-new-%d' % os.getpid(), os.path.join(OUT, c.name, 'profile'), {}
    shutil.rmtree(prof, ignore_errors=True); os.makedirs(prof)
    json.dump({'newWindow': True}, open(os.path.join(prof, 'settings.json'), 'w'))
    video, song, clip = (os.path.join(OUT, c.name, n) for n in ('one.mp4', 'two.mp4', 'three.mp4'))
    for f in (video, song, clip): shutil.copy(os.path.join(MEDIA, 'video.mp4'), f)
    def start(k, steps, *files):
        def go(): got[k] = run(c.name + '-' + k, steps, extra_env={'VLCR_SERVER': srv, 'ARGS': '\n'.join(files) + '\n' if files else ''}, profile=prof)[0]
        t = threading.Thread(target=go); t.start(); return t
    kept = lambda k: ['log:(library.setPosition(%r, %d), library.createPlaylist(%r, [%r], ""), Settings.set(%r, true), "kept")' % (k + '.mkv', len(k), 'List ' + k, k + '.mkv', 'test' + k)]
    a = start('a', ['wait:7000'] + kept('A') + ['log:(player.seek(1000), "again")', 'wait:3000', 'log:"src=" + win.current.name + " " + player.playing + " " + player.time'], video); time.sleep(4)
    b = [start(k, ['wait:4500'] + kept('B') + ['log:"src=" + (win.queueList || []).map(i => i.name).sort().join(" ") + " " + player.playing', 'wait:9000', 'log:"end=" + win.visible'], f) for k, f in (('b', song), ('c', clip))]
    a.join(); time.sleep(1.5)
    t0 = time.time(); start('d', ['wait:3000', 'log:"own=true"']).join(); took = time.time() - t0
    for t in b: t.join()
    c.ok(re.match(r'one(\.mp4)? true ', (got['a'].get('src') or [''])[0]), f"the first window keeps playing its own file: {got['a'].get('src')}")
    wins = [k for k in 'bc' if got[k].get('src')]
    c.ok(len(wins) == 1 and got[wins[0]]['src'][0].replace('.mp4', '') == 'three two true', f"two files opened together: one window with both: {[got[k].get('src') for k in 'bc']}")
    c.ok(not got['d'] and took < 4, f"started again after the first window closed: the other window answers ({took:.1f} s, {got['d']})")
    lib = json.load(open(os.path.join(prof, 'library.json'), encoding='utf-8')); st = json.load(open(os.path.join(prof, 'settings.json'), encoding='utf-8'))
    c.ok({'A.mkv', 'B.mkv'} <= set(lib['positions']), f"positions of both: {list(lib['positions'])}")
    c.ok({'List A', 'List B'} <= {p['name'] for p in lib['playlists']}, f"playlists of both: {[p['name'] for p in lib['playlists']]}")
    c.ok(st.get('testA') is True and st.get('testB') is True, f"settings of both: {st.get('testA')} {st.get('testB')}")

@test
def play_new_window(c):   # #176: "Play in a new window" in the library's menu: another window with that file, also with the setting off, and this one plays on
    srv, prof, got = 'vela-pnw-%d' % os.getpid(), os.path.join(OUT, c.name, 'profile'), {}
    shutil.rmtree(prof, ignore_errors=True); os.makedirs(prof)
    one, two = (os.path.join(OUT, c.name, n) for n in ('one.mp4', 'two.mp4'))
    for f in (one, two): shutil.copy(os.path.join(MEDIA, 'video.mp4'), f)
    src = json.dumps(two)
    got['a'] = {}
    def first(): got['a'] = run(c.name + '-a', ['wait:2500', 'log:(library.addSources([%s], true, false), "add")' % src, 'wait:500', 'log:(win.entryMenu({ kind: "item", it: library.item(%s) }, 200, 200, true), "m")' % src, 'wait:300',
        'log:(newWindowEntry([library.item(%s)]).action(), "go")' % src, 'wait:300', 'log:(player.seek(1000), "again")', 'wait:4000', 'log:"src=" + win.current.name + " " + player.playing'],
        extra_env={'VLCR_SERVER': srv, 'VLCR_TEST_START': '1', 'ARGS': one + '\n'}, profile=prof)[0]
    t = threading.Thread(target=first); t.start(); time.sleep(5)
    got['b'] = run(c.name + '-b', ['wait:2500', 'log:"src=" + win.current.name + " " + player.playing + " " + extraWindow'], extra_env={'VLCR_SERVER': srv, 'ARGS': '--new-window\n' + two + '\n'}, profile=prof)[0]
    t.join()
    c.ok((got['a'].get('started') or [''])[0] == '--new-window|' + two, f"starts another Vela with the file: {got['a'].get('started')}")
    c.ok(re.match(r'one(\.mp4)? true$', (got['a'].get('src') or [''])[0]), f"the first window plays on: {got['a'].get('src')}")
    c.ok(re.match(r'two(\.mp4)? true true$', (got['b'].get('src') or [''])[0]), f"the other window has the file: {got['b'].get('src')}")

@test
def channel_window(c):   # #168: "Play in a new window" for a TV channel: it stays a channel there (name, user agent, favourite, the channels around it), and nothing goes into the library
    d = os.path.join(A.media, 'web', 'tv'); os.makedirs(d, exist_ok=True)
    prof = os.path.join(OUT, c.name, 'profile'); shutil.rmtree(prof, ignore_errors=True); os.makedirs(prof)
    open(os.path.join(d, 'win.m3u'), 'w', encoding='utf-8').write('#EXTM3U\n' + ''.join(f'#EXTINF:-1 group-title="G & \'x\'",Zënder "{i}" 100%\n#EXTVLCOPT:http-referrer=https://example.test/page\n#EXTVLCOPT:http-user-agent=TestBrowser/1.0\n{WEB}/guarded/hls/index.m3u8?{i}\n' for i in range(5)))
    a, _ = run(c.name + '-a', ['nowait', 'view:tv', 'wait:600', f'log:(Channels.add("{WEB}/tv/win.m3u", "Win"), "add")', 'until:8000:Channels.total === 5', 'wait:300', 'log:(win.testMenu = menu([{ label: "x" }], 1, 1), win.testMenu.close(), "x")',
        'log:(newWindowEntry([Channels.item(3)]).action(), "go")', 'wait:500', 'log:"here=" + !!win.current'], extra_env={'VLCR_TEST_START': '1'}, profile=prof)
    st = (a.get('started') or [''])[0].split('|')
    c.ok(len(st) == 3 and st[0] == '--new-window' and st[1].endswith('?3') and st[2].startswith(':vela-channel='), f'starts another Vela with the channel: {st}')
    ST = 'win.current.name + " " + win.current.channel + " " + player.playing + " " + pb.queue().length + " " + win.current.groups'
    b, _ = run(c.name + '-b', ['until:9000:player.playing && player.videoSize.width > 0', f'log:"b=" + {ST}', 'log:"opts=" + en.options(win.current.src).filter(o => /^:http|vela/.test(o)).join(" ")', 'log:"lib=" + library.items.filter(i => i.remote).length + " " + library.recent.length',
        'log:(Channels.toggleFavourite(win.current), "fav=" + Channels.item(3).name + "|" + Channels.isFavourite(win.current.src))', 'log:(pb.step(1), "n")', 'wait:2500', f'log:"next=" + {ST}', 'log:(pb.stop(), "s")', 'wait:400', 'log:"back=" + inPlayer + " " + nav.view'],
        extra_env={'VLCR_SERVER': 'vela-chw-%d' % os.getpid(), 'ARGS': '\n'.join(st) + '\n'}, profile=prof)
    c.vals = b
    c.eq('b', 'Zënder "3" 100% true true 5 G & \'x\''); c.eq('opts', ':http-user-agent=TestBrowser/1.0 :http-referrer=https://example.test/page'); c.eq('lib', '0 0')
    c.eq('fav', 'Zënder "3" 100%|true'); c.eq('next', 'Zënder "4" 100% true true 5 G & \'x\''); c.eq('back', 'false tv')

@test
def mini_buttons(c):   # #168: the mini player's play and close buttons are large enough to hit, and work
    B = lambda n: '(function q(o) { return o.objectName === "%s" ? o : Array.from(o.children).map(q).find(x => x) || null })(win.contentItem)' % n
    CL = lambda n: f'log:(System.testClick(win, {B(n)}.mapToItem(null, 4, 4).x, {B(n)}.mapToItem(null, 4, 4).y), "c")'
    c.vals, _ = run(c.name, PLAY('video.mp4', 1200) + ['browse', 'wait:500', f'log:"size=" + {B("miniPlay")}.width + " " + {B("miniClose")}.width + " " + {B("miniPlay")}.visible', CL('miniPlay'), 'wait:500', 'log:"paused=" + !player.playing', CL('miniClose'), 'wait:500', 'log:"closed=" + !win.current'])
    c.eq('size', '38 38 true'); c.eq('paused', 'true'); c.eq('closed', 'true')

@test
def mini_solid(c):   # the mouse on the mini player doesn't reach the card under it: no label of it over the buttons, no click or wheel through it
    B = lambda n: '(function q(o) { return o.objectName === "%s" ? o : Array.from(o.children).map(q).find(x => x) || null })(win.contentItem)' % n
    AT = lambda f, n, x, y: f'log:(System.{f}(win, {B(n)}.mapToItem(null, {x}, {y}).x, {B(n)}.mapToItem(null, {x}, {y}).y), "c")'
    c.vals, _ = run(c.name, PLAY('video.mp4', 1200) + ['browse', 'wait:800', AT('testClick', 'miniPlay', -40, 41), 'wait:600', 'log:"through=" + win.inPlayer',
                    AT('testMouseMove', 'miniPlay', 19, 41), 'wait:300', AT('testMouseMove', 'miniPlay', 20, 41), 'wait:1600',
                    AT('testClick', 'miniPlay', 4, 4), 'wait:500', 'log:"paused=" + !player.playing', AT('testClick', 'miniClose', 4, 4), 'wait:500', 'log:"closed=" + !win.current'])
    c.eq('through', 'false'); c.eq('paused', 'true'); c.eq('closed', 'true')

@test
def sound_released(c):   # #180: no sound stream stays open at the start, while paused, after the cat's meow or after stopping (earphones on two devices could not go over to the phone)
    CAT = '(function q(o) { return o.lastTrick !== undefined && o.clickable ? o : Array.from(o.children).map(q).find(x => x) || null })(win.contentItem)'
    N = lambda n: f'log:"{n}=" + System.testSoundStreams()'
    c.vals, _ = run(c.name, ['set:volume=0.01', 'wait:1500', N('start'), f'log:({CAT}.anim.meow(), "m")', 'until:2000:System.testSoundStreams() !== 0', N('meow'), 'wait:2500', N('quiet')] + PLAY('video.mp4', 2500)
                    + [N('playing'), 'pause', 'wait:2000', N('paused'), 'log:(pb.togglePlay(), "t")', 'wait:1500', N('again'), 'log:(pb.stop(), "s")', 'wait:2000', N('stopped')])
    if c.get('start') == '-1': return c.ok(True, 'Windows with a sound device only')
    for k, v in (('start', '0'), ('meow', '1'), ('quiet', '0'), ('playing', '1'), ('paused', '0'), ('again', '1'), ('stopped', '0')): c.eq(k, v)

@test
def new_window_mac(c):   # #176: macOS gives opened files to the Vela that runs, which starts another one for them (with the setting on)
    c.vals, _ = run(c.name, ['wait:2500', 'log:(System.testFileOpen(["/x/a.mp4", "/x/b.mp4"]), "off")', 'wait:900', 'set:newWindow=true', 'wait:600', 'log:(System.testFileOpen(["/x/c.mp4", "/x/d.mp4"]), "on")', 'wait:900'],
                    extra_env={'VLCR_SERVER': 'vela-open-%d' % os.getpid(), 'VLCR_TEST_START': '1'})
    v = [x.replace('\\', '/') for x in c.vals.get('started', [])]
    c.ok(v == ['/x/c.mp4|/x/d.mp4'], f'one start for the two files, only with the setting on: {v}')

@test
def mouse_buttons(c):   # #124: right and middle click actions in the player
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + ['log:(playerView.mouseAction("mute"), "muted=" + player.muted)',
                    'log:(playerView.mouseAction("play"), "x")', 'wait:600', 'log:"playing=" + player.playing'])
    c.eq('muted', 'true'); c.eq('playing', 'false')

@test
def left_click(c):   # PR 136: a left click on the video plays / pauses, or does nothing; a double click still works
    CLICK = 'log:(System.testClick(win, playerView.mapToItem(null, 0, 0).x + playerView.width / 2, playerView.mapToItem(null, 0, 0).y + playerView.height / 3), "c")'
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + [CLICK, 'wait:700', 'log:"p1=" + player.playing', CLICK, 'wait:700', 'log:"p2=" + player.playing',
                    'set:leftClick="none"', CLICK, 'wait:700', 'log:"p3=" + player.playing', 'set:leftClick="play"', CLICK, 'wait:700', 'log:"p4=" + player.playing'])
    c.eq('p1', 'false'); c.eq('p2', 'true'); c.eq('p3', 'true'); c.eq('p4', 'false')

@test
def own_names(c):   # #125: text taken out of the names of selected items (in the app only), and the names back
    S = 'library.items.filter(i => /(video|surround)[.]mp4$/.test(i.src)).map(i => i.src)'
    c.vals, _ = run(c.name, ['view:videos', 'wait:1500', f'log:"n=" + {S}.length', f'log:"changed=" + library.removeFromNames({S}, "sur")',
                    f'log:"names=" + {S}.map(s => library.item(s).name).sort().join("|")', f'log:(library.resetNames({S}), "back=" + {S}.map(s => library.item(s).name).sort().join("|"))'])
    c.eq('n', 2); c.eq('changed', 1); c.eq('names', 'round.mp4|video.mp4'); c.eq('back', 'surround.mp4|video.mp4')

@test
def power_options(c):   # #126: sound only (no picture decoded, from where it was), deinterlacing off and power saving
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + ['seek:3', 'wait:300', 'set:audioOnly=true', 'wait:1200',
                    'log:"f0=" + player.framesShown', 'wait:1000', 'log:"a=" + player.framesShown + " " + player.time + " " + playerView.showVideo', 'set:audioOnly=false', 'wait:1200', 'log:"b=" + player.videoSize.width + " " + playerView.showVideo',
                    'set:deinterlace="off"', 'set:powerSave=true', 'wait:800', 'log:"opts=" + en.options(current.src).join(" ")', 'log:"c=" + player.videoSize.width'])
    f, t, sv = c.get('a').split(); c.ok(int(f) - int(c.get('f0')) <= 1 and sv == 'false', f'sound only: no picture decoded ({c.get("f0")} → {f} frames, shown {sv})')
    c.ok(int(t) >= 3000, f'went on from where it was ({t} ms)'); c.ok(c.get('b') == '640 true', f'picture back ({c.get("b")})'); c.ok(c.get('c') == '640', f'plays with power saving ({c.get("c")})')
    o = c.get('opts'); c.ok(':deinterlace=0' in o and ':avcodec-skiploopfilter=4' in o and ':no-video' not in o, f'options: {o!r}')

@test
def quality_badge(c):   # #127: the video quality next to the length ("360p SD"), live from the picture; it can be hidden; the maximum stream quality goes to libVLC
    Q = '(function q(o) { return o.objectName === "qualityBadge" ? o : Array.from(o.children).map(q).find(x => x) || null })(win.contentItem)'
    c.vals, _ = run(c.name, ['set:fitWindow=false'] + PLAY('video.mp4', 1500) + ['log:(win.width = 1000, "wide")', 'wait:300',   # (#168: in a small window it makes way for the timeline)
        'log:"lbl=" + [Qt.size(640,360), Qt.size(854,480), Qt.size(1280,720), Qt.size(1920,800), Qt.size(1920,1080), Qt.size(2560,1440), Qt.size(3840,2160), Qt.size(0,0)].map(s => pb.qualityLabel(s)).join("|")',
        'log:"b1=" + ' + Q + '.visible + " " + ' + Q + '.label',
        'log:"order=" + (b => (t => /^-?[0-9:]+$/.test(t[0].text || "") + " " + (t[1] === b))(Array.from(b.parent.children).filter(x => x.visible && x.width > 0).sort((p, q) => p.x - q.x)))(' + Q + ')',   # (#168: the time beside the timeline, then the quality)
        'set:ctl.quality=false', 'wait:200', 'log:"b2=" + ' + Q + '.visible',
        'set:maxQuality=480', 'log:"opts=" + en.options(current.src).join(" ")'])
    c.eq('lbl', '360p SD|480p SD|720p HD|1080p Full HD|1080p Full HD|1440p QHD|4K|')
    c.ok(c.get('b1').startswith('true ') and c.get('b1').endswith('p SD'), f'badge shown: {c.get("b1")!r}')
    c.eq('order', 'true true')
    c.eq('b2', 'false')
    o = c.get('opts'); c.ok(':adaptive-maxheight=480' in o and ':preferred-resolution=480' in o, f'options: {o!r}')

@test
def key_names(c):   # #97: Shift+letter is the capital, also without text (input methods) or with Caps Lock on
    E, S = 0x45, 0x02000000
    c.vals, _ = run(c.name, [f'log:"n=" + keys.nameOf({E}, 0, "e") + keys.nameOf({E}, {S}, "E") + keys.nameOf({E}, {S}, "") + keys.nameOf({E}, 0, "") + keys.nameOf({E}, 0, "E") + keys.nameOf({E}, {S}, "e")'])
    c.eq('n', 'eEEeeE')

@test
def quick_close(c):   # #98: a click on the video closes the quick settings
    c.vals, _ = run(c.name, ['size:1100x700'] + PLAY('video.mp4', 1500) + ['quick:video', 'wait:500', 'log:"open=" + quick.open',
                    'click:200,300', 'wait:700', 'log:"open=" + quick.open', 'log:"playing=" + player.playing'])
    c.eq('open', 'true', 0); c.eq('open', 'false', 1); c.eq('playing', 'true')

@test
def preset_list(c):   # #98: the preset list at the bottom of the quick settings stays inside the window
    c.vals, _ = run(c.name, ['size:1100x600'] + PLAY('video.mp4', 1500) + ['quick:subs', 'wait:500', 'log:(quick.presetBox.item.popup.open(), "opened")', 'wait:400',
                    'log:"bottom=" + (quick.presetBox.item.popup.contentItem.mapToItem(null, 0, quick.presetBox.item.popup.contentItem.height).y <= win.height)'])
    c.eq('bottom', 'true')

@test
def own_presets(c):   # #98: your own video filter presets: save, pick again, remove
    vf = 'Settings.values.vf'
    c.vals, _ = run(c.name, PLAY('video.mp4', 1200) + ['quick:video', 'wait:300',
        f'log:(Settings.set("vf", Object.assign({{}}, {vf}, {{ brightness: 130, saturate: 40, rotate: 90 }})), quick.savePreset("Anime"), "saved")',
        'log:"stored=" + Settings.values.vfPresets.Anime.brightness + " " + Settings.values.vfPresets.Anime.saturate + " " + ("rotate" in Settings.values.vfPresets.Anime)',
        'log:"listed=" + quick.vpresetOptions.map(o => o[0]).join(",")',
        'log:(quick.videoPreset(""), "reset")', f'log:"after=" + {vf}.brightness + " " + {vf}.rotate',
        'log:(quick.videoPreset("u:Anime"), "picked")', f'log:"again=" + {vf}.brightness + " " + {vf}.saturate + " " + {vf}.rotate',
        'log:(quick.videoPreset("__del"), "removed")', 'log:"left=" + Object.keys(Settings.values.vfPresets).length + " " + quick.vpreset'])
    c.eq('stored', '130 40 false'); c.eq('listed', ',vivid,cinema,bw,warm,vintage,u:Anime,__save,__del')
    c.eq('after', '100 90'); c.eq('again', '130 40 90'); c.eq('left', '0 ')

@test
def original_size(c):   # #99: the video area takes the video's own size, one video pixel on one screen pixel
    c.vals, _ = run(c.name, ['size:1200x800'] + PLAY('video.mp4', 1500) + ['log:(win.originalSize(), "go")', 'wait:600',
                    'log:"px=" + Math.round(playerView.width * Screen.devicePixelRatio) + "x" + Math.round(playerView.height * Screen.devicePixelRatio)',
                    'log:(win.toggleMax(), "max")', 'wait:900', 'log:(win.originalSize(), "go")', 'wait:900',
                    'log:"px=" + Math.round(playerView.width * Screen.devicePixelRatio) + "x" + Math.round(playerView.height * Screen.devicePixelRatio) + " " + win.maximized'])
    for i, want in ((0, '640x360'), (1, '640x360 false')): c.ok(c.get('px', i) in (want, want.replace('640x360', '641x360'), want.replace('640x360', '640x361')), f"video area {c.get('px', i)}, want {want}")

@test
def state_paint(c):   # #96: after maximise / back the window keeps drawing; it is never see-through (Linux: corners by a mask)
    c.vals, _ = run(c.name, ['size:1000x600'] + PLAY('video.mp4', 1200) + ['log:(win.toggleMax(), "max")', 'wait:900',
                    'log:(win.showNormal(), "normal")', 'wait:900', 'log:(win.swaps = 0, "count")', 'wait:1500',
                    'log:"swaps=" + win.swaps', 'log:"alpha=" + win.color.a', 'log:"mask=" + frame.masked()'])
    c.more('swaps', 10); c.eq('alpha', 1)
    c.eq('mask', 'true' if sys.platform.startswith('linux') else 'false')   # (Linux: rounded corners by the window mask)

@test
def restore_size(c):   # #102: back from maximised at a size of a few pixels (or bigger than the screen): the last good size
    c.vals, _ = run(c.name, ['size:1000x600', 'wait:1500', 'log:(win.toggleMax(), "max")', 'wait:900',
                    # what Windows did on the reporter's PC: the restored window at its minimum size in the corner
                    'log:(win.normalWin(), win.x = Screen.virtualX, win.y = Screen.virtualY, win.width = 136, win.height = 39, "tiny")', 'wait:900',
                    'log:"size=" + win.width + "x" + win.height'])
    c.eq('size', '1000x600')

@test
def phone_player(c):   # #53: the phone player: tabs and mini player, swipes for seek / volume, double tap, lock
    P = 'phoneControls'
    c.vals, _ = run(c.name, ['set:compactTest=true', 'size:412x860'] + PLAY('video.mp4', 1200) + ['pause', 'seek:1', 'wait:300',
        f'log:"phone=" + win.phone + " " + {P}.visible + " " + controls.visible',
        'log:"t0=" + Math.round(player.time / 1000)', 'drag:100,250,300,250', 'wait:600', 'log:"t1=" + Math.round(player.time / 1000)',
        'log:(pb.setVol(0.2), "v")', 'log:(System.testDrag(win, 330, win.height * 0.62, 330, win.height * 0.32), "swipe")', 'wait:300',   # (relative: a small screen makes the window shorter)
         'log:"vol=" + Math.round(pb.volume * 100)',
        'seek:2', 'wait:300', 'log:(System.testClick(win, 380, 250), System.testClick(win, 380, 250), "double tap")', 'wait:600', 'log:"t2=" + Math.round(player.time / 1000)',
        f'log:({P}.locked = true, "lock")', 'seek:2', 'wait:300', 'drag:100,250,300,250', 'wait:500', 'log:"t3=" + Math.round(player.time / 1000)',
        f'log:({P}.locked = false, "unlock")', 'browse', 'wait:500', 'log:"lib=" + bottomRail.visible + " " + phoneMini.visible'])
    c.eq('phone', 'true true false')
    c.more('t1', 4)                 # (a swipe of half the screen: about 45 s ahead, so the end of the 12 s video)
    c.more('vol', 50)               # (from 20 %)
    c.near('t2', 12, 1)             # (2 s + 10 s)
    c.near('t3', 2, 1)              # (locked: the swipe did nothing)
    c.eq('lib', 'true true')

@test
def pro_trial(c):   # #53: Pro on a phone: a 7-day trial, once; then Pro works without buying
    c.vals, _ = run(c.name, ['log:"before=" + Store.pro + " " + Store.trialAvailable + " " + Store.trialDays', 'log:(Store.startTrial(), "start")',
                    'log:"after=" + Store.pro + " " + Store.trialAvailable + " " + Store.trialDays + " " + Store.owned'], extra_env={'VLCR_STORE': '1', 'VLCR_PRO': None})
    c.eq('before', 'false true 0'); c.eq('after', 'true false 7 false')

@test
def start_maximized(c):   # #104: --maximized (and a Windows shortcut set to "Run: Maximized") starts the window maximised
    c.vals, _ = run(c.name, ['wait:1500', 'log:"max=" + win.maximized', 'log:"zoomed=" + System.testZoomed(win)'], extra_env={'ARGS': '--maximized'})
    c.eq('max', 'true'); c.eq('zoomed', 'true')   # #134: for the system too, not only for Qt

@test
def open_playlist(c):   # #106: an opened .m3u plays its files and is kept as a playlist (also when it is Latin-1)
    m3u = os.path.join(OUT, c.name, 'Mix café.m3u'); os.makedirs(os.path.dirname(m3u), exist_ok=True)
    with open(m3u, 'wb') as f: f.write(('#EXTM3U\r\n# caf\xe9\r\n' + os.path.join(MEDIA, 'video.mp4') + '\r\n' + os.path.join(MEDIA, 'song.flac') + '\r\n').encode('latin-1'))
    c.vals, _ = run(c.name, [f'log:(win.addSources([{js(m3u)}]), "opened")', 'wait:1500', 'log:"playing=" + (win.current ? win.current.name : "")',
                    'log:"lists=" + library.playlists.map(p => p.name + ":" + p.srcs.length).join(",")'])
    c.eq('playing', 'video.mp4'); c.ok((c.get('lists') or '').endswith('Mix café:2'), f"playlists: {c.get('lists')}")

@test
def sub_shadow(c):   # #107: the subtitle drop shadow is off by default and can be switched on
    c.vals, _ = run(c.name, ['log:"default=" + !!Settings.values.subShadow', 'set:subShadow=true'] + PLAY('video.mp4', 1500) + ['log:"on=" + Settings.values.subShadow'])
    c.eq('default', 'false'); c.eq('on', 'true')

@test
def scroll_speed(c):   # #109: the mouse wheel scrolls lists faster than Qt's own 72 pixels a notch, and the setting changes it
    look = 'log:"lines=" + Qt.styleHints.wheelScrollLines + " y=" + Math.round(browser.listView.contentY)'
    c.vals, _ = run(c.name, ['size:700x300', 'wait:1500', 'log:"default=" + win.scrollSpeed', 'set:scrollSpeed=100', 'wait:200', look, 'wheel:500,200,-1', 'wait:600', look,
                    'wheel:500,200,5', 'wait:600', 'log:"up=" + browser.listView.contentY + " ch=" + browser.listView.contentHeight + " h=" + browser.listView.height', 'set:scrollSpeed=200', 'wait:200', 'wheel:500,200,-1', 'wait:600', look, 'wheel:500,200,-1', 'wait:600', 'log:"again=" + browser.listView.contentY'])
    def f(i, k): return int(dict(p.split('=') for p in ('lines=' + (c.get('lines', i) or '0 y=0')).split())[k])
    base, slow, quick = f(0, 'lines'), f(1, 'y') - f(0, 'y'), f(2, 'y') - f(0, 'y')
    c.eq('default', 150)
    c.ok(f(2, 'lines') == base * 2, f"{base} lines at 100%, {f(2, 'lines')} at 200%")
    c.ok(slow == base * 24 and quick == slow * 2, f"one notch scrolled {slow}px at 100% and {quick}px at 200%")

@test
def queue_panel(c):   # #110: the queue on the right in the player: Q shows it, rows move and leave, Q hides it
    names = 'queuePanel.q.map(i => i.name).join("|")'
    c.vals, _ = run(c.name, ['size:1200x700', 'view:videos', 'wait:800'] + PLAY('video.mp4', 1500) + ['pause',
                    'log:"open=" + queuePanel.open', 'key:q', 'wait:500', 'log:"open=" + queuePanel.open', 'log:"n=" + queuePanel.q.length',
                    'log:"first=" + ' + names, 'log:(queuePanel.move(0, 1), "moved=" + ' + names + ')',
                    'log:(queuePanel.remove(queuePanel.q.find(i => i.src !== win.current.src).src), "left=" + queuePanel.q.length)',
                    'log:"cur=" + queuePanel.q.some(i => i.src === win.current.src)', 'wait:400'])
    c.eq('open', 'false', 0); c.eq('open', 'true', 1)
    n = int(c.get('n') or 0); c.ok(n >= 3, f'{n} items in the queue')
    a, b = (c.get('first') or '').split('|'), (c.get('moved') or '').split('|')
    c.ok(len(a) > 1 and b[:2] == [a[1], a[0]] and b[2:] == a[2:], f'moved {a} to {b}')
    c.eq('left', n - 1); c.eq('cur', 'true')

@test
def queue_more(c):   # #110: the queue lies over the video (or next to it), can be cleared, and one file can play alone; #111: Shift+L is the sidebar; #113: F5 rescans
    side = 'log:"side=" + nav.sideMode + "/" + win.sideHidden'
    c.vals, _ = run(c.name, ['size:1200x700', 'view:videos', 'wait:800'] + PLAY('video.mp4', 1500) + ['pause', 'key:q', 'wait:500',
                    'log:"margin=" + playerView.anchors.rightMargin', 'set:queueBeside=true', 'wait:300', 'log:"margin=" + (playerView.anchors.rightMargin > 300)',
                    'log:"n=" + queuePanel.q.length', 'log:(queuePanel.clear(), "left=" + queuePanel.q.length)',
                    'log:"cur=" + (queuePanel.q[0].src === win.current.src)', side, 'key:L', 'wait:300', side, 'key:L', 'wait:300', side,
                    'log:"f5=" + pb.keyMap["F5"]', 'set:playOne=true',
                    'log:(win.entryClicked({ kind: "item", it: win.vis[1] }, 0), "one=" + queuePanel.q.length)', 'wait:600', 'pause',
                    'log:"playing=" + (win.current.src === win.vis[1].src)'])
    c.eq('margin', 0, 0); c.eq('margin', 'true', 1)
    c.ok(int(c.get('n') or 0) >= 3, 'queue too short'); c.eq('left', 1); c.eq('cur', 'true')
    c.eq('side', 'view/false', 0); c.eq('side', 'queue/false', 1); c.eq('side', 'view/true', 2)   # (shown with the queue, then hidden)
    c.eq('f5', 'rescan'); c.eq('one', 1); c.eq('playing', 'true')

@test
def waveform(c):   # #114: a song gets its waveform in the timeline (read by FFmpeg, kept in the cache); a video does not; the setting switches it off
    w = ['log:"n=" + frames.wave.length', 'log:"top=" + (frames.wave.length ? Math.max.apply(null, frames.wave) : 0)', 'log:"src=" + frames.waveSrc.split(/[\\\\/]/).pop()']
    c.vals, _ = run(c.name, ['size:1200x700', 'view:music', 'wait:800'] + PLAY('song.flac', 3000) + ['pause'] + w + ['set:waveform=false', 'wait:300'] + w[:1]
                    + ['set:waveform=true', 'wait:1500'] + w[:1] + ['key:l', 'view:videos', 'wait:800'] + PLAY('video.mp4', 1500) + ['pause'] + w[:1])
    c.eq('n', 600, 0); c.eq('top', 1); c.eq('src', 'song.flac'); c.eq('n', 0, 1); c.eq('n', 600, 2); c.eq('n', 0, 3)

@test
def max_tap(c):   # #95: a tap that maximises twice at once (Windows and the button) keeps the window maximised
    if sys.platform == 'darwin': return   # (#108: a Mac window has the system's zoom; on a small screen it has nothing to zoom to)
    c.vals, _ = run(c.name, ['wait:1800', 'log:(win.toggleMax(), win.toggleMax(), "tap")', 'wait:800', 'log:"vis=" + win.visibility'])
    c.ok(c.get('vis') in ('4', '5'), f"window went back to {c.get('vis')}")   # (maximised; on a screen without a taskbar Windows reports it as fullscreen)

@test
def view360(c):   # #78: a 360° video is shown as a view to look around in (drag) and zoom (wheel); a flat one is not
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + ['log:"on=" + playerView.on360'] + PLAY('sphere.mkv', 2000) + [
                    'log:"playing=" + player.playing', 'pause',   # (paused: the next file in the folder must not start during the test)
                    'log:"on=" + playerView.on360', 'log:"p=" + player.projection', 'log:"yaw=" + playerView.yaw', 'look:-100,0', 'zoom:2',
                    'log:"yaw=" + Math.round(playerView.yaw)', 'log:"fov=" + playerView.fov'])
    c.eq('on', 'false', 0); c.eq('on', 'true', 1); c.eq('p', 1); c.eq('yaw', 0, 0)
    c.ok(c.get('yaw', 1) not in (None, '0'), 'dragging did not turn the view'); c.eq('fov', 70); c.eq('playing', 'true')

@test
def renamed(c):   # 3.1: VLC Redesign is now Vela Player: the first start copies the old data folder (Linux: under XDG_DATA_HOME)
    if not sys.platform.startswith('linux') or A.app.endswith('run.sh'): return   # (the Flatpak keeps its own XDG folders)
    xdg = os.path.join(OUT, c.name, 'xdg'); shutil.rmtree(xdg, ignore_errors=True)
    old = os.path.join(xdg, 'VLC Redesign', 'VLC Redesign 3'); os.makedirs(old)
    json.dump({'language': 'en', 'accent': '#123456', 'onboarded': True}, open(os.path.join(old, 'settings.json'), 'w'))
    c.vals, _ = run(c.name, ['log:"accent=" + Settings.values.accent'], extra_env={'XDG_DATA_HOME': xdg, 'VLCR_USER_DATA': None})
    c.eq('accent', '#123456')
    c.ok(os.path.exists(os.path.join(xdg, 'Vela Player', 'Vela Player', 'settings.json')), 'no settings.json under the new name')
    c.ok(os.path.exists(os.path.join(old, 'settings.json')), 'the old data folder is gone (it should be copied, not moved)')

@test
def probe_cache(c):   # #59: the next start shows the library complete at once, without FFmpeg reading every file again
    _, prof = run(c.name, ['view:videos', 'wait:4000'])
    c.vals, _ = run(c.name, ['view:videos', 'log:"dur="+Math.round(vis.find(i => i.name === "video.mp4").duration)', 'log:"busy="+library.busy'],
                    extra_env={'VLCR_FFMPEG': os.path.join(OUT, 'no-ffmpeg-here')}, profile=prof)
    c.eq('dur', 12); c.eq('busy', 0)

@test
def controls_follow(c):   # #68: a switch follows its setting while it is shown
    make = """Qt.createQmlObject('import VLCR\\nToggle { path: "autoUpdate" }', win)"""   # (no ";": it splits steps)
    c.vals, _ = run(c.name, ['settings:general', 'wait:500',
        f'log:((t) => ((b) => (Settings.set("autoUpdate", false), "flip=" + b + ">" + t.checked))(t.checked))({make})'])
    c.eq('flip', 'true>false')

@test
def episodes(c):   # #72: at the end of an episode the next one starts (this crashed: the old player was used after release)
    c.vals, prof = run(c.name, ['view:videos', 'dir:0', 'wait:800', 'play:Show_S01E01.mp4', 'wait:1500', 'seek:9', 'wait:6000',
                                'log:"now=" + (current ? current.name : "-")', 'log:"playing=" + player.playing'])
    c.eq('now', 'Show_S01E02.mp4'); c.eq('playing', 'true')
    c.ok(not os.path.exists(os.path.join(prof, 'crash.log')), 'the app crashed (crash.log)')

@test
def cursor(c):   # #60: in fullscreen the cursor hides after the delay, also while the video keeps the hover going; not over Settings
    c.vals, _ = run(c.name, ['set:hideCursorDelay=1.5'] + PLAY('video.mp4', 500) + ['fs', 'wait:1000', 'log:"fs=" + win.fsMode', 'mouse:600,400', 'wait:300',
                    'mouse:610,410', 'log:"h=" + win.cursorHidden', 'wait:2500', 'log:"h=" + win.cursorHidden', 'mouse:650,420', 'log:"h=" + win.cursorHidden',
                    'wait:2500', 'log:"h=" + win.cursorHidden', 'settings:general', 'log:"h=" + win.cursorHidden', 'wait:2500', 'log:"h=" + win.cursorHidden'])
    # only where it means something: under xvfb the real (virtual) pointer stays at 0,0, the top edge, where the
    # controls come in and the cursor rightly stays; macOS runners have no real fullscreen either
    if c.get('fs') != 'true' or sys.platform != 'win32': return
    c.eq('h', 'false', 0); c.eq('h', 'true', 1); c.eq('h', 'false', 2)
    c.eq('h', 'true', 3); c.eq('h', 'false', 4); c.eq('h', 'false', 5)   # Settings opened in fullscreen: the cursor comes back and stays

@test
def ffmpeg_route(c):   # #66: file types on the FFmpeg list play converted by FFmpeg (time, length and seeking still right)
    c.vals, _ = run(c.name, ['set:classicTypes="mkv"'] + PLAY('tracks.mkv', 500) + ['until:15000:player.time > 800', 'wait:1500', 'log:"a=" + player.playing + " " + player.frameSize.width + "x" + player.frameSize.height',
                    'log:"t=" + player.time', 'log:"len=" + player.length', 'seek:5', 'wait:1500', 'log:"t=" + player.time', 'log:"err=" + player.error'])
    c.eq('a', 'true 640x360'); c.near('t', 2700, 1300, 0); c.near('len', 11000, 300); c.near('t', 6300, 900, 1); c.eq('err', '')   # (its subtitles run to 11 s; FFmpeg starts slower on 2-core build servers)

@test
def migration(c):   # v2.x → v3: export-for-v3.json in v2.x's data folder
    v2 = os.path.join(OUT, c.name, 'v2data'); os.makedirs(v2, exist_ok=True)
    src = os.path.join(MEDIA, 'video.mp4')
    # what v2.x writes (main.js exportForV3): its localStorage, every value as JSON text
    data = {'vlcx-settings': {'accent': '#22c55e', 'jump': 5, 'engine': 'ffmpeg', 'engineV': 2}, 'vlcx-listView': True,
            'vlcx-playlists3': [{'name': 'From v2', 'srcs': [src]}], 'vlcx-recent2': [src], 'vlcx-watched': [src], 'vlcx-pos': {src: 4.5},
            'vlcx-bookmarks': {src: [{'t': 3, 'name': 'Mark'}]}}
    json.dump({'version': '2.1.1', 'data': {k: json.dumps(v) for k, v in data.items()}}, open(os.path.join(v2, 'export-for-v3.json'), 'w', encoding='utf-8'))
    c.vals, _ = run(c.name, ['wait:500', 'log:"accent="+Settings.values.accent', 'log:"jump="+Settings.values.jump', 'log:"engine="+Settings.values.engine',
                             'log:"list="+Settings.values.listView', 'log:"pls="+library.playlists.map(p => p.name).join(",")',
                             f'log:"bm="+(library.bookmarks[{js(src)}] || []).length'],
                    extra_env={'VLCR_NO_IMPORT': '', 'VLCR_V2_DATA': v2})
    c.eq('accent', '#22c55e'); c.eq('jump', 5); c.ok(c.get('engine') != 'ffmpeg', 'the Classic engine setting was taken over')
    c.eq('list', 'true'); c.has('pls', 'From v2'); c.eq('bm', 1)

@test
def srt_kinds(c):   # #174: .srt files as they come: UTF-16, doubled line ends, no numbers, no empty lines; all give their lines, so they can be synced
    d = os.path.join(OUT, c.name); os.makedirs(d, exist_ok=True)
    b = '1\n00:00:01,000 --> 00:00:04,000\nHello <i>there</i>\n\n2\n00:00:05,000 --> 00:00:08,000\nSecond\n42\n\n3\n00:00:09,000 --> 00:00:12,000\nThird\n'
    w = b.replace('\n', '\r\n')
    kinds = {'plain': b.encode(), 'crlf': w.encode(), 'utf16le': b'\xff\xfe' + w.encode('utf-16le'), 'utf16be': b'\xfe\xff' + w.encode('utf-16be'), 'utf16nomark': w.encode('utf-16le'),
             'doubled': b.replace('\n', '\r\r\n').encode(), 'mac': b.replace('\n', '\r').encode(), 'twomarks': b'\xef\xbb\xbf' * 2 + w.encode(), 'noblank': b.replace('\n\n', '\n').encode(),
             'nonumbers': re.sub(r'(?m)^[123]\n', '', b).encode(), 'dots': b.replace(',', '.').encode()}
    steps = PLAY('video.mp4', 1500)
    for k, x in kinds.items():
        f = os.path.join(d, k + '.srt').replace(os.sep, '/'); open(f, 'wb').write(x)
        steps += [f'subfile:{f}', 'until:5000:!!(sb.tracks[sb.active] || {}).cues', f'log:"{k}=" + sb.canSync + " " + JSON.stringify((sb.tracks[sb.active].cues || []).map(x => [x.s, x.e, x.h]))']
    c.vals, _ = run(c.name, steps)
    for k in kinds: c.eq(k, 'true [[1,4,"Hello <i>there</i>"],[5,8,"Second\\n42"],[9,12,"Third"]]')

@test
def srt_late_tracks(c):   # #174: the video's own tracks come in while the .srt next to it is read: its lines stay with the .srt
    c.vals, _ = run(c.name, PLAY('video.mp4', 1500) + ['log:(sb.tracks = [Object.assign({}, sb.tracks[0], { cues: undefined })], sb.active = -1, sb.select(0), sb.tracks = [{ label: "own", src: "other.mkv", idx: 0 }].concat(sb.tracks), sb.active = 1, "go")',
                    'wait:1500', 'log:"cues=" + sb.tracks.map(t => (t.cues || []).length).join(",")', 'log:"sync=" + sb.canSync'])
    c.eq('cues', '0,2'); c.eq('sync', 'true')

@test
def menu_scroll(c):   # #168, #174: a menu higher than the window scrolls, a long name is cut off, and Check for updates is in Settings → About only
    long = 'English — ' + 'Very.Long.Film.Name.' * 8 + 'en.srt'
    M = 'win.testMenu'
    c.vals, _ = run(c.name, ['size:900x420', 'wait:600', f'log:({M} = menu(subtitleMenu().concat([{{ label: {js(long)} }}]), 300, 60), "open")', 'wait:400',
                    f'log:"fits=" + ({M}.y >= 0 && {M}.y + {M}.height <= win.height) + " " + {M}.scrolls + " " + ({M}.width <= 460)',
                    'key:x', f'log:({M}.current = -1, {M}.reveal({M}.list.length - 1), "end=" + ({M}.view.contentY > 0 && {M}.view.atYEnd))', f'log:({M}.close(), "closed")',
                    'size:1200x900', 'wait:500', f'log:({M} = menu([{{ label: "One" }}, {{ label: "Two" }}], 300, 60), "open")', 'wait:300', f'log:"small=" + {M}.scrolls', f'log:({M}.close(), "closed")',
                    f'log:({M} = titleMenu(60, 40), "open")', 'wait:300', f'log:"updates=" + {M}.list.some(i => i.label === "Check for updates")'])
    c.eq('fits', 'true true true'); c.eq('end', 'true'); c.eq('small', 'false'); c.eq('updates', 'false')

@test
def model_download(c):   # #174: a Whisper model: bytes and speed while it loads; a dropped connection goes on where it was; a wrong file is refused
    size = 3 * 1024 * 1024; body = bytes(size); seen = []
    class H(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass
        def do_GET(self):
            r = self.headers.get('Range'); at = int(r[6:-1]) if r else 0; seen.append(at)
            self.send_response(206 if r else 200); self.send_header('Content-Length', str(size - at)); self.end_headers()
            end = size // 2 if len(seen) == 1 else size
            try:
                for i in range(at, end, 131072): self.wfile.write(body[i:min(end, i + 131072)]); self.wfile.flush(); time.sleep(0.12)
            except OSError: pass
            self.close_connection = True
    srv = Server(('127.0.0.1', 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
    c.vals, _ = run(c.name, ['settings:subtitles', 'wait:300', 'log:(sb.live.error.connect(e => player.log("err=" + e)), sb.live.download("tiny"), "state=" + sb.live.downloadState)', 'until:8000:sb.live.gotBytes > 1000000',
                    'log:"load=" + sb.live.downloadState + " " + (sb.live.speed > 0) + " " + sb.live.totalBytes', 'until:8000:sb.live.downloadState === "retry"', 'log:"drop=" + sb.live.downloadState',
                    'until:12000:sb.live.downloading === ""', 'wait:200', 'log:"left=" + sb.live.hasModel("tiny")',
                    'log:(sb.live.download("tiny"), sb.live.cancelDownload(), "x")', 'wait:500', 'log:"cancelled=" + sb.live.downloading + "|"'],
                    extra_env={'VLCR_WHISPER_URL': 'http://127.0.0.1:%d/' % srv.server_address[1], 'VLCR_WHISPER_MODELS': None})
    srv.shutdown()
    c.eq('state', 'connect'); c.eq('load', f'load true {size}'); c.eq('drop', 'retry'); c.ok(len(seen) >= 2 and seen[1] > 1000000, f'went on where it was: {seen}')
    c.has('err', 'checksum'); c.eq('left', 'false'); c.eq('cancelled', '|')

@test
def sub_sync_film(c):   # #174: a whole film, of which the detector misses much and hears music as speech: found, also minutes away or made for another frame rate; another film's subtitles are refused
    from urllib.parse import quote
    js_ = """((seed) => { const R = () => (seed = (seed * 16807) % 2147483647) / 2147483647, X = m => -m * Math.log(1 - R());
      const film = () => { const o = []; let t = 5 + 50 * R(); while (t < 6000) { const end = Math.min(6000, t + X(90) + 10); while (t < end) { const l = 0.4 + X(1) + X(1); o.push([t, t + l]); t += l + X(1.2) + 0.15; } t += X(60); } return o; };
      const subs = f => f.filter(() => R() > 0.12).map(p => ({ s: p[0] + 0.3 * (R() - 0.5), e: p[1] + 0.1 + R() }));
      const a = film(), b = film(), heard = a.filter(() => R() > 0.5).map(p => ({ s: p[0], e: p[1] })); for (let t = X(20); t < 6000; t += X(20)) heard.push({ s: t, e: t + X(1.5) + X(1.5) });
      heard.sort((x, y) => x.s - y.s); const mv = (l, d, q) => l.map(p => ({ s: (p.s + d) / q, e: (p.e + d) / q })), S = subs(a);
      const go = l => { const r = sb.syncer.fit(l, heard, 0, 6000); return r.rate ? r.delay.toFixed(1) + " " + r.rate.toFixed(3) : "none"; };
      return [go(mv(S, -31, 1)), go(mv(S, 240, 1)), go(mv(S, 0, 25 / 23.976)), go(subs(b))].join(" | "); })"""
    c.vals, _ = run(c.name, ['wait:500'] + [f'log:"r=" + eval(decodeURIComponent({js(quote(js_, safe=""))}))({s})' for s in (11, 77)])   # (encoded: a step can't hold a semicolon)
    for r in c.vals.get('r', []) + [''] * (2 - len(c.vals.get('r', []))):
        p = [x.split() for x in r.split(' | ')]
        c.ok(len(p) == 4 and all(len(x) == 2 and abs(float(x[0]) - d) <= 0.5 and x[1] == q for x, d, q in zip(p, (31, -240, 0), ('1.000', '1.000', '1.043'))) and p[3] == ['none'], f'late, early, another rate, another film: {r}')

def os_server(answer):   # OpenSubtitles as far as the app asks it; answer(self, method, path, body) → (status, json), bytes, or None: the connection is broken off
    class H(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass
        def go(self):
            n = int(self.headers.get('Content-Length') or 0); body = json.loads(self.rfile.read(n) or b'{}') if n else {}
            r = answer(self, self.command, self.path.split('?')[0], body); self.close_connection = True
            if r is None: return
            st, data = (200, r) if isinstance(r, bytes) else (r[0], json.dumps(r[1]).encode())
            self.send_response(st); self.send_header('Content-Length', str(len(data))); self.end_headers(); self.wfile.write(data)
        do_GET = do_POST = do_DELETE = go
    srv = Server(('127.0.0.1', 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, 'http://127.0.0.1:%d' % srv.server_address[1]
OS_FOUND = {'data': [{'attributes': {'release': 'Film', 'language': 'en', 'files': [{'file_id': 7, 'file_name': 'Film.srt'}]}}]}
OS_SRT = b'1\n00:00:01,000 --> 00:00:03,000\nhello\n'

@test
def os_retry(c):   # #174: a connection to OpenSubtitles that is broken off now and then is tried again, for searching, downloading and the file itself; it gives up after four
    seen = []
    def answer(h, m, p, body):
        seen.append(p); k = seen.count(p)
        if p.endswith('/subtitles'): return None if k <= 2 else (503, {}) if k == 3 else (200, OS_FOUND)
        if p.endswith('/download'): return None if k == 1 else (200, {'link': url + '/f.srt', 'file_name': 'f.srt', 'remaining': 9})
        if p == '/f.srt': return None if k == 1 else OS_SRT
    srv, url = os_server(answer)
    prof = os.path.join(OUT, c.name, 'profile'); shutil.rmtree(prof, ignore_errors=True); os.makedirs(prof)
    with open(os.path.join(prof, 'opensubtitles.json'), 'w') as f: json.dump({'base': url, 'token': 'abc', 'user': {'name': 'someone'}}, f)
    hook = 'log:(subs.searched.connect(r => player.log("s=" + (r.error || r.results.length))), subs.downloaded.connect(r => player.log("d=" + (r.error || r.remaining))), "hook")'
    c.vals, _ = run(c.name, ['wait:500', hook, 'log:(subs.search("film", "en", ""), "go")', 'wait:6500', 'log:(subs.download(7, "", "en"), "go")', 'wait:2500'], profile=prof, extra_env={'OPENSUBTITLES_API_KEY': 'test'})
    n = {p: seen.count(p) for p in set(seen)}; srv.shutdown()
    c.eq('s', 1); c.eq('d', 9); c.ok(n == {'/subtitles': 4, '/download': 2, '/f.srt': 2}, f'asked: {n}')

@test
def os_keep(c):   # #174: "Keep me logged in": a login that has run out is renewed by itself; the password is never on the disk as it is, and forgotten when it is refused
    import base64
    b = lambda o: base64.urlsafe_b64encode(json.dumps(o).encode()).decode().rstrip('=')
    logins, good, PW = [], ['s3cret-Pass'], 's3cret-Pass'
    def answer(h, m, p, body):
        if p.endswith('/login'):
            logins.append(body.get('password'))
            if body.get('password') not in good: return 401, {'message': 'Error, invalid username/password'}
            return 200, {'token': b({'alg': 'x'}) + '.' + b({'exp': 1700000000 if len(logins) == 1 else 4000000000, 'n': len(logins)}) + '.sig', 'user': {'username': 'someone'}}
        if p.endswith('/download'):
            tok = (h.headers.get('Authorization') or '')
            return (200, {'link': url + '/f.srt', 'file_name': 'f.srt', 'remaining': 9}) if good and tok.count('.') == 2 else (401, {'message': 'invalid token'})
        return OS_SRT
    srv, url = os_server(answer)
    prof = os.path.join(OUT, c.name, 'profile'); shutil.rmtree(prof, ignore_errors=True); os.makedirs(prof); store = os.path.join(prof, 'opensubtitles.json')
    with open(store, 'w') as f: json.dump({'base': url}, f)
    env = {'OPENSUBTITLES_API_KEY': 'test'}; hook = 'log:(subs.downloaded.connect(r => player.log("d=" + (r.error || r.remaining))), "hook")'; get = ['log:(subs.download(7, "", "en"), "go")', 'wait:2000']
    end = ['log:"u=" + subs.user + " " + subs.expired']
    v1, _ = run(c.name, ['wait:500', f'log:(subs.login("someone", {js(PW)}, true), "can=" + subs.canKeep)', 'wait:1200'] + end, profile=prof, extra_env=env)
    raw = open(store).read(); can = v1.get('can') == ['true']
    c.ok(can == (sys.platform == 'win32'), f'only where it can be encrypted: {v1.get("can")}'); c.ok(v1.get('u') == ['someone false'], f'logged in: {v1.get("u")}')
    c.ok(PW not in raw and base64.b64encode(PW.encode()).decode() not in raw and ('"pw"' in raw) == can, 'the password is not readable in the file')
    for x in '23': os.makedirs(os.path.join(OUT, c.name + x), exist_ok=True)
    v2, _ = run(c.name + '2', ['wait:500', hook] + end + get + end, profile=prof, extra_env=env)   # (the first token has run out by now)
    if can: c.ok(v2.get('u') == ['someone false'] * 2 and v2.get('d') == ['9'] and len(logins) == 2, f'logged in again by itself: {v2} {len(logins)}')
    else: c.ok(v2.get('u', [''])[0] == ' true' and v2.get('d') == ['login'], f'asked to log in again: {v2}')
    good.clear()                                                         # (the password was changed)
    v3, _ = run(c.name + '3', ['wait:500', hook] + get + end, profile=prof, extra_env=env); srv.shutdown()
    if can: c.ok(v3.get('d') == ['expired'] and v3.get('u') == [' true'] and '"pw"' not in open(store).read() and len(logins) == 3, f'refused: forgotten, and asked: {v3} {len(logins)}')

class Ftp(socketserver.ThreadingTCPServer):   # a small FTP server (#177): one folder, read only; asked = the commands it got
    daemon_threads = True
    def __init__(self, root, user=None, pw=None): self.root, self.user, self.pw, self.asked = root, user, pw, []; super().__init__(('127.0.0.1', 0), FtpLine)
    def handle_error(self, *a): pass
class FtpLine(socketserver.StreamRequestHandler):
    def handle(self):
        s, data, rest, name = self.server, None, 0, ''
        say = lambda t: self.wfile.write((t + '\r\n').encode())
        say('220 ready')
        for line in self.rfile:
            cmd, _, arg = line.decode('utf-8', 'replace').strip().partition(' '); cmd = cmd.upper(); s.asked.append((cmd + ' ' + arg).strip())
            f = os.path.join(s.root, os.path.basename(arg))
            if cmd == 'USER': name = arg; say('331 password')
            elif cmd == 'PASS': say('230 in' if s.user is None or (name, arg) == (s.user, s.pw) else '530 no')
            elif cmd == 'TYPE': say('200 ok')
            elif cmd == 'CWD': say('250 ok' if arg in ('/', '') else '550 not a folder')
            elif cmd == 'SIZE': say(f'213 {os.path.getsize(f)}' if os.path.isfile(f) else '550 no such file')
            elif cmd in ('EPSV', 'PASV'):
                if data: data.close()
                data = socket.create_server(('127.0.0.1', 0)); port = data.getsockname()[1]
                say(f'229 ok (|||{port}|)' if cmd == 'EPSV' else f'227 ok (127,0,0,1,{port >> 8},{port & 255})')
            elif cmd == 'REST': rest = int(arg); say('350 ok')
            elif cmd == 'RETR' and data and os.path.isfile(f):
                say('150 here'); con = data.accept()[0]
                try:
                    with open(f, 'rb') as h, con: h.seek(rest); shutil.copyfileobj(h, con.makefile('wb'))
                except OSError: pass                                     # (the player jumped: it hangs up)
                rest = 0; say('226 done')
            elif cmd == 'QUIT': say('221 bye'); break
            else: say('502 not here')

@test
def ftp(c):   # #177: a file on an FTP server through Open network stream, without and with a name and password; it can jump; other text is refused
    open_, pw = Ftp(MEDIA), Ftp(MEDIA, 'me', 'pa55')
    for s in (open_, pw): threading.Thread(target=s.serve_forever, daemon=True).start()
    a, b = ('ftp://127.0.0.1:%d/video.mp4' % open_.server_address[1]), ('ftp://me:pa55@127.0.0.1:%d/video.mp4' % pw.server_address[1])
    go = lambda u: f'log:(openLinks({{ urls: {js(u)}, name: "", extra: "" }}), "go")'
    look = lambda k: f'log:"{k}=" + player.playing + " " + (player.framesShown > 10) + " " + (player.length > 3000)'
    c.vals, _ = run(c.name, ['wait:500', 'log:"clip=" + System.clipboardLinks()', 'log:"is=" + ["ftp://h/a.mkv", "ftps://h/a", "sftp://u@h/a", "smb://h/s/a", "https://h", "RTSP://h/a", "file:///C:/a", "javascript:1", "hello", "dvd:///C:/"].map(u => System.isLink(u) ? 1 : 0).join("")',
        go(a), 'until:9000:player.framesShown > 10 && player.length > 3000', look('open'), 'log:"name=" + current.name',
        'log:(player.seek(player.length * 0.6), "jump")', 'wait:1500', 'log:"at=" + (player.time >= player.length * 0.55) + " " + player.playing',
        go(b), 'until:9000:player.framesShown > 10 && player.length > 3000 && current.src.indexOf("me:") > 0', look('login')], extra_env={'VLCR_CLIPBOARD': a})
    for s in (open_, pw): s.shutdown()
    c.eq('clip', a); c.eq('is', '1111110000'); c.eq('open', 'true true true'); c.eq('at', 'true true'); c.eq('login', 'true true true')

@test
def ftp_login(c):   # #177: a server that wants a name and password: Vela asks, again after a wrong one; Cancel says why nothing plays; the password is not in the history, nor in the log
    pw, log = Ftp(MEDIA, 'me', 'pa55'), os.path.join(OUT, c.name + '-vlc.log'); threading.Thread(target=pw.serve_forever, daemon=True).start()
    if os.path.exists(log): os.remove(log)
    port = pw.server_address[1]; a = 'ftp://127.0.0.1:%d/video.mp4' % port; full = 'ftp://me:pa55@127.0.0.1:%d/video.mp4' % port
    go = lambda u: f'log:(openLinks({{ urls: {js(u)}, name: "", extra: "" }}), "go")'
    give = lambda n, p: f'log:(loginDlg.nameField.text = {js(n)}, loginDlg.passField.text = {js(p)}, loginDlg.done(loginDlg.give()), "gave")'
    c.vals, _ = run(c.name, ['set:logLevel="info"', 'set:logFile=' + js(log), 'set:logOn=true', f'set:networkHistory=["ftp://old:secret@h/a.mkv","https://x/y"]', 'log:(cleanHistory(), "old=" + Settings.values.networkHistory.join(" "))',
        go(a), 'until:9000:!!loginDlg', 'log:"ask=" + !!loginDlg + " " + (loginDlg && loginDlg.host + " " + loginDlg.again)', 'log:(loginDlg.done(null), "no")', 'until:6000:player.error !== ""',
        'log:"refused=" + player.error + "|" + !!library.watched[current.src]',
        go(a), 'until:9000:!!loginDlg', give('me', 'wrong'), 'wait:300', 'until:9000:!!loginDlg', 'log:"again=" + !!loginDlg + " " + (loginDlg && loginDlg.again)', give('me', 'pa55'),
        'until:9000:player.framesShown > 10', 'log:"plays=" + player.playing + " " + (player.framesShown > 10) + " " + !!loginDlg', go(full), 'wait:1500', 'log:"hist=" + Settings.values.networkHistory[0]',
        'log:(player.log("x"), "x")'])
    pw.shutdown()
    c.eq('old', 'ftp://old@h/a.mkv https://x/y'); c.eq('ask', 'true 127.0.0.1 false'); c.eq('refused', 'This server needs a username and password|false')
    c.eq('again', 'true true'); c.eq('plays', 'true true false'); c.eq('hist', 'ftp://me@127.0.0.1:%d/video.mp4' % port)
    text = open(log, encoding='utf-8', errors='replace').read() if os.path.exists(log) else ''
    c.ok('pa55' not in text, f'the password is not in the log ({len(text)} characters)')

@test
def unplayable(c):   # #177: a file that can't be opened says so, is not "watched" and never goes to the trash; the next one plays; not on and on when none of them can
    d = os.path.join(OUT, c.name + '-files'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    bad = [os.path.join(d, n) for n in ('a.mkv', 'b.mkv')]; good = os.path.join(d, 'c.mp4'); shutil.copy(os.path.join(MEDIA, 'video.mp4'), good)
    short = os.path.join(d, 's.wav'); w = __import__('wave').open(short, 'wb'); w.setparams((2, 2, 48000, 0, 'NONE', '')); w.writeframes(bytes(4 * 24000)); w.close()   # half a second: it does play, also without a sound device
    for f in bad: open(f, 'wb').write(bytes((i * 7919 >> 3) & 255 for i in range(60000)))
    lst = lambda l: '[' + ','.join('{ src: %s, name: "%s", type: "video" }' % (js(f), os.path.basename(f)[0]) for f in l) + ']'
    play = lambda l: f'log:((l => playItem(l[0], l))({lst(l)}), "p")'
    c.vals, _ = run(c.name, ['set:trashAfter=true', 'set:autoNext=true', 'set:repeat="all"', play(bad), 'until:5000:player.error !== ""', 'log:"e=" + player.error + "|" + !!library.watched[current.src] + "|" + pb.trashQueue.length',
        'wait:6000', 'log:"both=" + pb.failedRow + " " + current.name + " " + pb.trashQueue.length', 'set:trashAfter=false', play([bad[0], good]), 'until:7000:player.framesShown > 5 && pb.failedRow === 0', 'log:"next=" + current.name + " " + player.playing + " " + pb.failedRow', 'set:repeat="off"', play([short]), 'wait:1500', 'log:"short=" + player.error + "|" + !!library.watched[current.src]'], extra_env={'VLCR_TRASH_DIR': d})
    c.eq('e', 'Cannot play this file|false|0'); c.eq('both', '2 b 0'); c.eq('next', 'c true 0')
    c.eq('short', '|true'); c.ok(all(os.path.exists(f) for f in bad), 'the files are still there')
    # libVLC says "playing" for a moment before it gives up on such a file: that is not a file that played
    c.vals, _ = run(c.name + '-blink', ['set:autoNext=true', 'set:repeat="all"', 'log:(player.stateChanged.connect(() => { if (player.playing) player.log("blinked=true") }), "c")', play(bad), 'wait:6000', 'log:"both=" + pb.failedRow + " " + current.name'], extra_env={'VLCR_TEST_BLINK': '1'})
    c.eq('blinked', 'true'); c.eq('both', '2 b')

@test
def short_sound(c):   # half a second of sound without a sound device: libVLC says "ended" before it has counted what it decoded (here 300 ms)
    d = os.path.join(OUT, c.name + '-files'); prof = os.path.join(d, 'profile'); shutil.rmtree(d, ignore_errors=True); os.makedirs(prof)
    json.dump({'vlcArgs': '--aout=none', 'repeat': 'off'}, open(os.path.join(prof, 'settings.json'), 'w'))   # (read when libVLC starts)
    short = os.path.join(d, 's.wav'); w = __import__('wave').open(short, 'wb'); w.setparams((2, 2, 48000, 0, 'NONE', '')); w.writeframes(bytes(4 * 24000)); w.close()
    c.vals, _ = run(c.name, ['wait:500'] + [f'log:(playItem({{ src: {js(short)}, name: "s", type: "video" }}, []), "p")', 'wait:1300', 'log:"s=" + (player.error || "fine") + " " + (player.stats().playedAudio || 0)'] * 8, profile=prof, extra_env={'VLCR_TEST_LATE_COUNTS': '300'})
    v = c.vals.get('s', []); c.ok(len(v) == 8 and all(x == 'fine 0' for x in v), f'{sum(x != "fine 0" for x in v)} of {len(v)}: {sorted(set(v))}')

@test
def no_session_volume(c):   # Windows refuses the sound session's volume (AVG's sandbox): libVLC plays through DirectSound instead of crashing
    if sys.platform != 'win32': return
    c.vals, _ = run(c.name, PLAY('video.mp4', 2500) + ['log:"p=" + player.playing + " " + (player.framesShown > 10) + " " + player.audioTracks().filter(t => t.id >= 0).length', 'log:"heard=" + (player.stats().playedAudio || 0)'], extra_env={'VLCR_TEST_NO_VOLUME': '1'})
    c.eq('p', 'true true 1')
    if c.get('heard') == '0':   # a build server without a sound device plays nothing in the ordinary way either
        usual, _ = run(c.name + '-usual', PLAY('video.mp4', 2500) + ['log:"heard=" + (player.stats().playedAudio || 0)'])
        c.ok(usual.get('heard') == ['0'], f'no sound was played, but without the refusal there is: {usual.get("heard")}')

@test
def translations(c):   # every text of the interface is in every language: the same texts in each file, and none that the code has and they don't
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); S = r'"(?:[^"\\]|\\.)*"'
    langs = {f[:-5]: json.load(open(os.path.join(root, 'lang', f), encoding='utf-8')) for f in os.listdir(os.path.join(root, 'lang')) if f.endswith('.json')}
    def ways(d):   # as i18n.cpp: "{n} items" is also "%1 items"
        out = set(d)
        for k in d:
            names = list(dict.fromkeys(re.findall(r'\{(\w+)\}', k)))
            for i, n in enumerate(names): k = k.replace('{' + n + '}', f'%{i + 1}')
            out.add(k)
        return out
    texts, NAMES = {}, {'MIDI', 'SoundFont', 'SoundFonts', 'Vela Player', 'Vela Player Pro', 'DVD', 'yt-dlp', 'Firefox', 'Chrome', 'Edge', 'Brave', 'Opera', 'Vivaldi', 'UTF-8', 'PNG', 'JPG', 'MP3', 'M4A (AAC)'}
    for d, _, files in list(os.walk(os.path.join(root, 'qml'))) + list(os.walk(os.path.join(root, 'src'))):
        for f in files:
            if not f.endswith(('.qml', '.cpp')) or f == 'ComponentsPage.qml': continue
            src = re.sub(r'(?m)^\s*//.*$', '', open(os.path.join(d, f), encoding='utf-8').read())
            found = re.findall(r'(?:qsTr|\btr)\(\s*(' + S + r')\s*[),]', src)
            if f.endswith('.qml'):
                found += re.findall(r'\b(?:label|info|title|placeholder|okLabel|cancelLabel)\s*:\s*(' + S + r')\s*(?=[;,}\n/])', src)
                for o in re.findall(r'options\s*:\s*(\[\[.*?\]\])', src, re.S): found += re.findall(r'\[\s*(?:"[^"]*"|[-\w.]+)\s*,\s*(' + S + ')', o)
            for x in found:
                k = json.loads(x)
                if k not in NAMES and re.search('[A-Za-z]{2}', k) and not re.match(r'(Ctrl|Shift|Alt)\b|https?:', k): texts.setdefault(k, f)
    c.ok(len(texts) > 800 and len(langs) == 7, f'looked at {len(texts)} texts, {len(langs)} languages')
    for l, d in sorted(langs.items()):
        have = ways(d); gone = [f'{k[:60]!r} ({f})' for k, f in texts.items() if k not in have]
        c.ok(not gone, f'{l}: {len(gone)} without a translation: {"; ".join(gone[:12])}')
        ph = lambda x: set(re.findall(r'\{\w+\}|%\d', x)); odd = [k[:50] for k, v in d.items() if ph(k) != ph(v)]
        c.ok(not odd, f'{l}: a translation without its place for a number or name: {odd[:8]}')

# ---------- run ----------
# a first start: libVLC makes its plugin cache, Windows and macOS look at the new program; later starts are quicker
run('warmup', ['play:video.mp4', 'wait:2000'])
failed = []
for fn in TESTS:
    name = fn.__name__
    if A.only and name not in A.only: continue
    c = Check(name, {})
    t0 = time.time()
    try: fn(c)
    except Exception as e: c.fails.append(f'{type(e).__name__}: {e}')
    print(('PASS' if not c.fails else 'FAIL') + f'  {name}  ({time.time() - t0:.0f} s)', flush=True)
    for f in c.fails: print('      ' + f)
    if c.fails: failed.append(name)
httpd.shutdown()
print(f'\n{len(failed)} failed' + (': ' + ', '.join(failed) if failed else '') + f'   (output in {OUT})')
sys.exit(1 if failed else 0)
