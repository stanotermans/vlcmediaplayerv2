// What happens around the player (v2.x app.js "playback engine", chapters and bookmarks #40, A-B repeat #42, hold
// for 2× #46, volume, keyboard actions #37): which file plays, where it resumes, what comes next, and every action a
// key, a menu or a button can start. The libVLC player itself is VlcPlayer (C++).
import QtQuick
import VLCR
import "../Lib.js" as Lib

QtObject {
  id: pb
  property var ctl: null                 // the main window
  property VlcPlayer player: null
  property Library library: null
  property Frames frames: null
  readonly property var it: ctl ? ctl.current : null

  // #127: a picture size → "480p SD", "720p HD", "1080p Full HD", "1440p QHD", "4K" (a wide 1920 × 800 film is 1080p)
  function qualityLabel(sz) {
    if (!sz || sz.width <= 0 || sz.height <= 0) return "";
    const h = Math.max(Math.min(sz.width, sz.height), Math.round(Math.max(sz.width, sz.height) * 9 / 16));
    if (h >= 2000) return h >= 4000 ? "8K" : "4K";
    if (h >= 1400) return "1440p QHD";
    if (h >= 1000) return "1080p Full HD";
    if (h >= 700) return "720p HD";
    const std = [576, 480, 360, 240, 144];
    let best = std[0];
    for (const v of std) if (Math.abs(v - h) < Math.abs(best - h)) best = v;
    return best + "p SD";
  }
  function fmt(s) { if (!isFinite(s) || s < 0) s = 0; s = Math.floor(s); return [Math.floor(s / 3600), Math.floor(s % 3600 / 60), s % 60].map(n => String(n).padStart(2, "0")).join(":"); }
  function curTime() { return player.time / 1000; }
  // #167: live TV: where the part begins that the channel still has (it moves on), and the place in it, for the timeline
  function liveStart() { return player.liveStart / 1000; }
  function barTime() { return Math.max(0, curTime() - liveStart()); }
  function seekBar(t) { seekTo(liveStart() + t); }
  function curDur() { return player.length > 0 ? player.length / 1000 : (it && it.duration) || 0; }
  function osd(t) { ctl.osd(t); }

  // ---------- opening ----------
  // A DVD for libVLC: dvd:///<the .iso, or the folder holding VIDEO_TS>, plus #<title> for one title (none: the menu)
  function dvdMrl(src) {
    const tm = /#t(\d+)(?:n\d+)?$/.exec(src), file = tm ? src.slice(0, tm.index) : src;
    const disc = /\.iso$/i.test(file) ? file : file.replace(/[\\/]VIDEO_TS[\\/]VIDEO_TS\.IFO$/i, "") + "/";
    return "dvd://" + (disc.startsWith("/") ? "" : "/") + disc.replace(/\\/g, "/") + (tm ? "#" + tm[1] : "");
  }
  readonly property var dvdRe: /(\.iso|[\\/]VIDEO_TS\.IFO)(#t\d+(?:n\d+)?)?$/i
  function mrl(i) { return i.remote ? i.src : dvdRe.test(i.src) ? dvdMrl(i.src) : i.src; }

  property bool fit: false               // resize the window to the next video once its size is known
  property real resumeOffer: 0           // #79: the saved place the resume bar offers (seconds; 0 = no bar)
  function acceptResume() { const t = resumeOffer; resumeOffer = 0; if (t) { seekTo(t); osd(qsTr("Resuming from %1").arg(Lib.shortFmt(t))); } }
  function playItem(i, list, fresh) {   // fresh: from the beginning (what shuffle picks, #135)
    if (!i) return;
    savePos();
    abClear(true);
    if (list !== undefined) ctl.queueList = list;
    if (!(i && i.channel && ctl.current && ctl.current.channel && ctl.inPlayer)) ctl.sideOverride = false;   // (#167: from channel to channel the side panel stays)
    ctl.current = i;
    library.playing = i.src; library.hurry(i.src);
    const pos = library.positions[i.src];
    const saved = !fresh && Settings.values.resume && pos && pos < (i.duration || 1e9) - 5 ? pos : 0;
    // #79: "always" resumes, "ask" starts from the beginning and offers the saved place (the bar), "never" starts over
    const mode = Settings.values.resumeMode || "always";
    const resumeAt = mode === "always" ? saved : 0;
    resumeOffer = mode === "ask" ? saved : 0;
    fit = true; failedRow = 0; audioPicked = false;
    if (player.boost !== top) player.boost = top;
    webUrl = ""; webSound = ""; webSounds = []; webTries = 0; webLang = ""; stopped = 0; ctl.en.softFor = "";
    player.keepSpu = dvdRe.test(i.src);              // a DVD's menus and subtitles stay libVLC's
    if (i.channel) { const w = Object.assign({}, ctl.en.webOpts); w[i.src] = i.opts || []; ctl.en.webOpts = w; }   // #165: the user agent and referrer its list gives
    ctl.en.applyDelay();
    if (webLink(i)) openWeb(i, resumeAt);   // #156: a page on a video site, through yt-dlp
    else player.open(mrl(i), resumeAt * 1000, ctl.en.options(i.src));
    ctl.sb.setup(i);
    if (resumeAt) osd(qsTr("Resuming from %1").arg(Lib.shortFmt(resumeAt)));
    else if (i.type !== "audio" && Math.abs(Settings.values.audioDelay || 0) > 1000) sayDelay(Settings.values.audioDelay);   // (#181: a large one is easily forgotten)
    if (Settings.values.rememberRecent && !i.channel) library.addRecent(i.src);
    ctl.showPlayer();
    if (i.type !== "audio" && !i.remote && Settings.values.seekPreview && i.duration) frames.storyboard(i.src, i.duration, i.width * i.height > 2560 * 1440);
    else frames.clear();
  }
  // ---------- #156: links to video sites (YouTube, Vimeo, Twitch, …) through yt-dlp ----------
  // yt-dlp tells the streams behind the page (they expire after some hours: asked again each time); the library keeps the
  // page's link. Settings → Network → "Links to video sites": known sites (default), any web page, or off.
  // (#165: a TV channel is a stream already, also with "any web page" on and no .m3u8 in its address: only the known sites)
  function webLink(i) { const m = Settings.values.webLinks || "known"; return !!i && i.remote && YtDlp.wants(i.src, i.channel && m === "any" ? "known" : m); }
  property string webWaiting: ""          // the link yt-dlp is reading
  property real webAt: 0
  property var webNext: null              // what to do once yt-dlp is downloaded
  function openWeb(i, at) {
    if (!YtDlp.supported) return osd(qsTr("Links to video sites can't play on this device"));
    player.stop();
    if (!YtDlp.installed) return askYtDlp(() => { if (it && it.src === i.src) openWeb(i, at); });
    webWaiting = i.src; webAt = at;
    // #163: an old yt-dlp first gets the newest (YouTube refuses what one of some months ago gives); without one it goes on as it is
    if (webOld !== i.src && !YtDlp.latest && YtDlp.age() > 45) { webOld = i.src; osd(qsTr("Updating yt-dlp…")); return YtDlp.update(true); }
    osd(qsTr("Getting the video…"));
    YtDlp.resolve(i.src, ctl.en.streamQuality(i.src) || Number(Settings.values.maxQuality) || 0, Settings.values.ytCookies || "");   // (#167: the badge's choice first; #173: signed in)
  }
  // the first time: yt-dlp is a program of its own, downloaded only when the user agrees
  function askYtDlp(then) {
    if (YtDlp.state === "downloading") { webNext = then; return osd(qsTr("Downloading yt-dlp…")); }
    ctl.dialog("dialogs/Ask.qml", { title: "Play links from video sites?", okLabel: "Download",
               text: qsTr("Vela plays YouTube and other video sites with yt-dlp, a free program. It downloads it once (about 18 MB) from yt-dlp's own page on GitHub, checks it, and keeps it up to date.") },
               v => { if (!v) return; webNext = then; osd(qsTr("Downloading yt-dlp…")); YtDlp.install(); });
  }
  property Connections ytdlp: Connections {
    target: YtDlp
    function onInstallDone(ok, error) {
      const next = pb.webNext; pb.webNext = null;
      if (!ok) return pb.osd(error);
      if (next) next();
    }
    function onUpdateDone(ok, error) {   // (openWeb waits for it, or webAgain)
      if (pb.webWaiting && pb.it && pb.it.src === pb.webWaiting && pb.webWaiting === pb.webOld) pb.openWeb(pb.it, pb.webAt);
    }
    function onResolved(url, r) {
      if (url !== pb.webWaiting) return;
      pb.webWaiting = "";
      if (!pb.it || pb.it.src !== url) return;   // (something else was opened meanwhile)
      if (!r.ok) return pb.osd(qsTr("This link can't be played: %1").arg(r.error));
      const o = [];
      let sound = r.audio || "";
      if (pb.webLang && (r.sounds || []).length) { const s = r.sounds.find(x => x.lang === pb.webLang); if (s && !s.current) { sound = YtDlp.address(s); r.sounds.forEach(x => x.current = x === s); } }   // (asked again: the language chosen)
      pb.webSound = sound; pb.webSounds = r.sounds || [];
      if (sound) o.push(":input-slave=" + sound);
      if (r.userAgent) o.push(":http-user-agent=" + r.userAgent);
      if (r.referrer) o.push(":http-referrer=" + r.referrer);
      if (r.title) o.push(":meta-title=" + r.title);
      const w = Object.assign({}, pb.ctl.en.webOpts); w[url] = o; pb.ctl.en.webOpts = w;
      if (r.title && !pb.library.hasOwnName(url)) pb.library.rename(url, r.title);
      pb.webUrl = r.url;
      pb.player.open(r.url, (r.live ? 0 : pb.webAt) * 1000, pb.ctl.en.options(url));
      YtDlp.update(false);   // (once a week: sites change, an old yt-dlp stops working)
    }
  }
  // #163: the site stopped giving the stream (its address expired, or it refused it): a new address, from where it was. With
  // a yt-dlp that is not the newest: updated first. Twice a video; after that it says so
  property int webTries: 0
  property string webOld: ""              // the link yt-dlp was updated for (once)
  function webAgain(code) {
    if (!it || webWaiting) return;
    player.note("the stream was refused (" + code + "): asked again");
    if (++webTries > 2) { webUrl = ""; player.pause(); return osd(qsTr("%1 refuses to give this video now. Try again later, or choose a lower quality.").arg(String(it.src).replace(/^https?:\/\/(www\.)?/, "").split("/")[0])); }
    const at = curTime();
    if (webTries === 1 && !YtDlp.latest && webOld !== it.src) { webOld = it.src; webWaiting = it.src; webAt = at; player.stop(); osd(qsTr("Updating yt-dlp…")); return YtDlp.update(true); }
    openWeb(it, at);
  }
  // #163: a video dubbed in more languages: [{ lang, original, current, … }], and the sound that plays
  property var webSounds: []
  property string webSound: ""
  property string webLang: ""
  function pickSound(k) {
    const s = webSounds[k]; if (!s || s.current || !it) return;
    const from = webSound; webSound = YtDlp.address(s); webLang = s.lang;
    webSounds = webSounds.map((x, i) => Object.assign({}, x, { current: i === k }));
    const w = Object.assign({}, ctl.en.webOpts); w[it.src] = (w[it.src] || []).map(o => o === ":input-slave=" + from ? ":input-slave=" + webSound : o); ctl.en.webOpts = w;
    player.reopen(ctl.en.options(it.src));
  }
  // #114: the waveform of the song that plays (not for streams; its length may arrive a little later)
  readonly property string waveWant: it && it.type === "audio" && !it.remote && Settings.values.waveform !== false && curDur() > 0 ? it.src : ""
  onWaveWantChanged: frames.waveform(waveWant, curDur())
  // an item's latest data from the library (duration, chapters … arrive after it was opened)
  readonly property var info: { library.items; return it ? library.item(it.src) : null; }
  onInfoChanged: {
    if (info && it && info.duration && !frames.src && it.type !== "audio" && !it.remote && Settings.values.seekPreview)
      frames.storyboard(it.src, info.duration, info.width * info.height > 2560 * 1440);
    if (info && info.ready) ctl.sb.refreshTracks(info);
    if (info && info.ready && it && it.type === "video" && !it.remote && info.hdr === undefined) library.checkHdr(it.src);   // (#154: read before HDR was noted)
    if (info && info.duration > 0 && player.length <= 0) player.setKnownLength(info.duration);   // (the FFmpeg route, #66: a length that came after opening)
  }

  function togglePlay() {
    if (!it) { const v = ctl.vis[0] || library.items[0]; if (v) playItem(v, ctl.vis); else ctl.doAct("files"); return; }
    player.togglePause();
    ctl.flashBig(player.playing);
  }
  function stop() {
    savePos(); abClear(true); ctl.en.stopRecord();
    player.stop(); frames.clear(); ctl.sb.clear();
    ctl.current = null; library.playing = "";
    ctl.showBrowser();
  }
  function queue() {
    const q = ctl.queueList;
    if (q && it && q.some(x => x.src === it.src)) return q;
    const v = ctl.vis;
    if (it && v.some(x => x.src === it.src)) return v;
    if (it && !it.remote) {                // the files next to it
      const dir = it.src.split(Lib.SEP).slice(0, -1).join("\\");
      return Lib.sortItems(library.items.filter(x => x.type === it.type && x.src.split(Lib.SEP).slice(0, -1).join("\\") === dir), "name", false);
    }
    return library.items;
  }
  property int failedRow: 0   // files after each other that couldn't be played (#177)
  property Timer failNext: Timer { id: failNext; property string src: ""; interval: 1500; onTriggered: if (pb.it && pb.it.src === src && pb.player.error !== "") { const n = pb.failedRow; pb.step(1, true); pb.failedRow = n; } }
  function step(dir, auto) {
    const q = queue(); if (!q.length) return;
    if (Settings.values.shuffle && q.length > 1) { let n; do { n = q[Math.floor(Math.random() * q.length)]; } while (it && n.src === it.src); return playItem(n, undefined, true); }
    let pos = q.findIndex(x => it && x.src === it.src) + dir;
    if (pos >= q.length) { if (Settings.values.repeat === "all") pos = 0; else return auto ? null : osd(qsTr("End of the list")); }
    if (pos < 0) pos = Settings.values.repeat === "all" ? q.length - 1 : 0;
    playItem(q[pos]);
  }
  function prev() { if (curTime() > 3 && !(it && it.channel)) return seekTo(0); step(-1); }
  function seekTo(t) { const d = curDur(), a = liveStart(); t = Math.max(a, d ? Math.min(a + d - 0.5, t) : t); player.seek(t * 1000); }
  // #119: a held skip key seeks at most every 250 ms (the steps in between add up): a seek every key repeat could
  // leave libVLC's sound out of step for a while (with MP3 the pitch dropped for a few seconds)
  property real seekGoal: -1
  property double lastJump: 0
  property Timer jumpLater: Timer { interval: 250; onTriggered: { const t = pb.seekGoal; pb.seekGoal = -1; pb.lastJump = Date.now(); if (t >= 0) pb.seekTo(t); } }
  function jumpBy(d, label) {
    if (!it) return;
    const dur = curDur(), from = seekGoal >= 0 ? seekGoal : curTime();
    const a = liveStart(), t = Math.max(a, dur ? Math.min(a + dur - 0.5, from + d) : from + d);
    if (it.channel && dur && d < 0 && from + d < a) label = qsTr("This channel keeps only the last %1").arg(fmt(dur).replace(/^00:/, ""));   // #167
    if (Date.now() - lastJump < 250 || jumpLater.running) { seekGoal = t; if (!jumpLater.running) jumpLater.start(); }
    else { lastJump = Date.now(); seekTo(t); }
    osd(label);
  }

  // ---------- positions and watched marks ----------
  function savePos() {
    if (!it || it.channel) return;                   // (#165: live TV has no place to keep)
    const d = curDur(), t = curTime(); if (!d) return;
    if (resumeOffer) return;                         // #79: the offered place stays saved until it is taken or turned down
    if (t > d * 0.95) library.setWatched([it.src], true);
    library.setPosition(it.src, Settings.values.resume && t > 5 && t < d - 5 ? Math.floor(t) : 0);
  }
  // ---------- #172: a file played to its end (or by the menu) into the Recycle Bin / Trash, with Undo ----------
  readonly property string trashName: Qt.platform.os === "windows" ? qsTr("Recycle Bin") : qsTr("Trash")
  property var trashed: null           // { src, where, name }: the last one, for Undo
  property var trashQueue: []          // [{ src, tries }]: waiting for the player to let go of the file
  function canTrash(src) { return !!src && !/^[a-z][a-z0-9+.-]+:\/\//i.test(src) && System.fileSize(src) > 0; }
  function trashLater(src) { trashQueue = trashQueue.filter(x => x.src !== src).concat([{ src: src, tries: 0 }]); trashTimer.restart(); }
  function trashCurrent() {   // the menu: stop it, then into the trash
    if (!it || !canTrash(it.src)) return osd(qsTr("Only files on this computer can go to the %1").arg(trashName));
    const src = it.src;
    stop();
    trashLater(src);
  }
  property Timer trashTimer: Timer {
    interval: 400
    onTriggered: {
      const left = [];
      for (const x of pb.trashQueue) {
        if (pb.it && pb.it.src === x.src && pb.player.playing) continue;   // (playing it again, Repeat all with one file: it stays)
        const where = System.moveToTrash(x.src);
        if (where) {
          pb.library.remove([x.src]);
          pb.trashed = { src: x.src, where: where, name: x.src.split(/[\\/]/).pop() };
          System.testLog("trashed " + x.src);
        } else if (++x.tries < 12) left.push(x);
        else pb.osd(qsTr("Could not move %1 to the %2").arg(x.src.split(/[\\/]/).pop()).arg(pb.trashName));
      }
      pb.trashQueue = left;
      if (left.length) restart();
    }
  }
  function undoTrash() {
    const t = trashed; trashed = null;
    if (!t) return;
    if (System.restoreFromTrash(t.where, t.src)) { ctl.rescan(); osd(qsTr("%1 is back").arg(t.name)); }
    else osd(qsTr("Could not put %1 back. It is still in the %2.").arg(t.name).arg(trashName));
  }
  property Timer saver: Timer { interval: 5000; repeat: true; running: pb.player && pb.player.playing; onTriggered: pb.savePos() }
  // #163: how far a stream has come in (0…1, 0: not known), for the lighter part of the timeline
  property real buffered: 0
  property Timer bufferT: Timer { interval: 500; repeat: true; triggeredOnStart: true; running: pb.webUrl !== "" && !!pb.it && pb.it.remote
                                  onTriggered: { pb.buffered = YtDlp.buffered(pb.webUrl); const e = YtDlp.streamError(pb.webUrl) || (pb.webSound ? YtDlp.streamError(pb.webSound) : 0); if (e) pb.webAgain(e); } onRunningChanged: if (!running) pb.buffered = 0 }
  // #144: the audio track in the preferred language (Settings → Audio). libVLC looks for it itself (Engine.options), but not
  // when an MP4 marks another track as the default one, nor when only the track's name says the language. A commentary or a
  // description for the blind only when there is nothing else in that language
  property bool audioPicked: false
  function pickAudio() {
    if (audioPicked) return;
    const t = player.audioTracks().filter(x => x.id >= 0); if (!t.length) return;
    audioPicked = true;
    if (t.length < 2 || player.audioWasChosen()) return;
    const two = s => ctl.subs.langCodes(s).map(c => c.slice(0, 2)), want = two(Settings.values.audioLang || "");
    const lang = x => x.lang && x.lang !== "und" ? two(x.lang.replace("_", "-"))[0] || x.lang.slice(0, 2).toLowerCase()
                                                 : two(x.name.split(/[\s\d.,_()\[\]\/|:+–-]+/).filter(w => w.length > 2 && !/^(may|ind|slo|nor)$/i.test(w)).join(","))[0];   // (words that are codes too)
    const extra = x => /comment|descri|\bAD\b/i.test(x.name), now = player.audioTrack();
    for (const l of want) {
      const own = t.filter(x => lang(x) === l); if (!own.length) continue;
      const best = own.filter(x => !extra(x)), from = best.length ? best : own;
      if (!from.some(x => x.id === now)) player.setAudioTrack(from[0].id);
      return;
    }
  }
  property int stopped: 0                 // how often this file's picture stopped (#171)
  property string webUrl: ""              // the address of the stream yt-dlp gave for what plays
  property Connections events: Connections {
    target: pb.player
    // #171: the graphics card's decoder stopped (the sound goes on, the picture stands still): on from here on the processor
    function onPictureStopped(card) {   // #171: opened again where it was; the second time decoded on the processor; then left alone
      const i = pb.it, en = pb.ctl.en;
      if (!i || (!card && (i.channel || (i.remote && !pb.webUrl))) || i.type === "audio" || Settings.values.audioOnly || ++pb.stopped > 2) return;
      if (pb.stopped === 2 && !en.hwOn(i.src)) return;
      pb.player.note((card ? "the graphics card's decoder gave up" : "no new picture while the sound goes on") + ": opened again" + (pb.stopped === 2 ? " with decoding on the processor" : ""));
      if (pb.stopped === 1) return pb.player.reopen(en.options(i.src));
      pb.ctl.sb.softPicture();
      pb.osd(qsTr("The picture had stopped. Vela now decodes this video on the processor."));
    }
    function onEnded() {
      if (!pb.it) return;
      if (pb.it.channel) return pb.osd(qsTr("%1 has stopped broadcasting").arg(pb.it.name));   // #165: never on to the next channel by itself
      pb.library.setPosition(pb.it.src, 0); pb.library.setWatched([pb.it.src], true);
      if (pb.ab.b !== null) { pb.seekTo(pb.ab.a); pb.player.play(); return; }   // B at the very end
      if (Settings.values.repeat === "one") { pb.seekTo(0); pb.player.play(); return; }
      const done = pb.it.src;
      if (Settings.values.autoNext || Settings.values.repeat === "all") pb.step(1, true);
      if (Settings.values.trashAfter && pb.canTrash(done)) {   // #172 (nothing after it: stopped, so the player lets go of the file)
        if (pb.it && pb.it.src === done) pb.stop();
        pb.trashLater(done);
      }
    }
    function onFailed() {
      if (pb.webTries > 2 && pb.webLink(pb.it)) return;   // (webAgain has said why: the site refuses it)
      if (pb.webUrl && pb.webLink(pb.it)) {               // refused at the start: asked again at once, as when it happens on the way
        const e = YtDlp.streamError(pb.webUrl) || (pb.webSound ? YtDlp.streamError(pb.webSound) : 0);
        if (e) return pb.webAgain(e);
      }
      pb.osd(pb.it && pb.it.channel ? qsTr("%1 can't be played now. It may be off the air, or not available in your country.").arg(pb.it.name) : pb.player.error);
      // on to the next one, as before; not on and on when none of them plays, and not from a link to some other file
      const q = pb.it && !pb.it.remote && !pb.it.channel && (Settings.values.autoNext || Settings.values.repeat === "all") ? pb.queue() : [];
      if (q.length > 1 && ++pb.failedRow < q.length) { failNext.src = pb.it.src; failNext.restart(); }
    }
    function onTimeChanged() { if (pb.failedRow && pb.player.playing && pb.player.time > 0) pb.failedRow = 0; }   // (not as soon as it says "playing": libVLC says so for a moment with a file it can't read, too)
    function onStateChanged() { if (pb.player.playing) pb.pickAudio(); if (!pb.player.playing && pb.player.active) pb.savePos(); }
    function onVideoSizeChanged() { if (pb.fit && pb.player.videoSize.width > 0) { pb.fit = false; pb.ctl.fitWindow(pb.player.videoSize); } }
  }

  // ---------- volume (0…1 like v2.x; above 100 % via Settings → Audio → gain) ----------
  readonly property real volume: Settings.values.volume ?? 0.8
  property real duck: 1   // #138: the film's sound while a subtitle is read aloud (ReadAloud.qml)
  // #139: never louder than the maximum (Settings → Audio), whatever the bar, the wheel, the keys and the boost say
  readonly property real maxOut: Math.max(0.1, Math.min(2, (Settings.values.maxVolume || 200) / 100))
  readonly property real volTop: Math.min(1, maxOut * 100 / (Settings.values.gain || 100))   // the highest the bar goes
  property Binding volBinding: Binding { target: pb.player; property: "volume"; value: Math.round(Math.min(pb.maxOut, pb.volume * (Settings.values.gain || 100) / 100) * pb.duck * 100) }
  // #168: how loud it can get, for a change above 100 % that is heard at once. Not while subtitles are read aloud: that voice shares the system's volume for Vela
  readonly property real top: Settings.values.readAloud ? 1 : Math.max(1, Math.min(maxOut, (Settings.values.gain || 100) / 100))
  // (set when a file opens; while one plays only for the voice: the sound starts again then)
  onTopChanged: if (Settings.values.readAloud) player.boost = 1
  function setVol(v) { Settings.set("volume", Math.round(Math.min(volTop, Math.max(0, v)) * 100) / 100); }
  // #151: what you hear (the bar times the volume boost, never above the maximum), not only where the bar is: with the
  // boost below 100 % the bar could reach 100 % while the sound stayed at the maximum, and the OSD said 100 %
  readonly property real outLevel: Math.min(maxOut, volume * (Settings.values.gain || 100) / 100)
  function volOsd() {
    const pct = Math.round(outLevel * 100), capped = maxOut < 2 && outLevel >= maxOut - 0.001;
    osd(capped ? qsTr("Volume %1% (maximum)").arg(pct) : qsTr("Volume %1%").arg(pct));
  }
  function toggleMute() { player.muted = !player.muted; osd(player.muted ? qsTr("Muted") : qsTr("Volume %1%").arg(Math.round(volume * 100))); }

  // ---------- speed, and hold for 2× (#46): while Shift+Space or the mouse button on the video is held ----------
  readonly property real speed: Settings.values.speed || 1
  property bool fast: false
  property real fastFrom: 1
  property int fastKey: 0                // the key that is held (0: the mouse)
  property Binding rateBinding: Binding { target: pb.player; property: "rate"; value: pb.fast ? Math.max(2, pb.speed) : pb.speed }
  function setSpeed(r) { r = Math.min(4, Math.max(0.25, +r.toFixed(2))); Settings.set("speed", r); osd(qsTr("Speed %1×").arg(r)); }
  function stepSpeed(d) { setSpeed(Math.round((speed + d * 0.1) * 20) / 20); }   // #168: the speed button's − and +, and the wheel over it
  property real fastSince: 0
  function fastStart(key) { if (fast || !it || !player.playing) return; fastKey = key; fast = true; fastSince = Date.now(); }
  // #74: after a speed change libVLC 3 can leave the sound behind the picture with some formats; a seek to the same
  // moment lines them up again (only after a real stretch at 2×, not after a tap)
  function fastEnd() {
    if (!fast) return;
    fast = false;
    // Skip forced seek on Linux/PipeWire: libVLC pulse flushes buffers and pauses on seek.
    if (Qt.platform.os !== "linux" && Date.now() - fastSince > 400 && player.playing) Qt.callLater(() => player.seek(player.time));
  }
  function frameStep(dir) {
    if (!it) return;
    if (dir > 0) return player.nextFrame();
    player.pause(); seekTo(curTime() - 1 / 30);
  }

  // ---------- chapters (embedded) and bookmarks (your own), #40 ----------
  function chapters() { return (info && info.chapters) || []; }
  function bookmarks() { return (it && library.bookmarks[it.src]) || []; }
  function markTimes() { return [...new Set(chapters().map(c => c.start).concat(bookmarks().map(b => b.t)).map(x => Math.round(x * 10) / 10))].sort((a, b) => a - b); }
  function addBookmark(at, name) {
    if (!it) return;
    if (at === undefined) at = curTime();
    const list = bookmarks();
    if (list.some(b => Math.abs(b.t - at) < 0.5)) return osd(qsTr("There is already a bookmark here"));
    library.setBookmarks(it.src, list.concat([{ t: at, name: name || qsTr("Bookmark %1").arg(list.length + 1) }]));
    osd(qsTr("Bookmark added at %1").arg(fmt(at)));
  }
  // "previous" within 2 s after a mark goes to the mark before it, like ⏮ on a CD player
  function jumpMark(dir) {
    if (!it) return;
    const now = curTime(), times = markTimes();
    const target = dir > 0 ? times.find(x => x > now + 0.5) : times.slice().reverse().find(x => x < now - 2);
    if (target === undefined) { if (dir < 0) seekTo(0); return osd(dir > 0 ? qsTr("No next chapter") : qsTr("Beginning")); }
    seekTo(target);
    const label = markLabel(target + 0.01);
    osd(label ? label + " · " + fmt(target) : fmt(target));
  }
  // the name for a moment: a bookmark close to it (within 1 % of the length), otherwise the chapter it lies in
  function markLabel(at) {
    if (!it) return "";
    const d = curDur(), near = Math.max(1, d * 0.01);
    const b = bookmarks().find(x => Math.abs(x.t - at) <= near);
    if (b) return b.name;
    const ch = chapters(); let c = null;
    for (const x of ch) if (x.start <= at + 0.001) c = x;
    return c ? (c.title || qsTr("Chapter %1").arg(ch.indexOf(c) + 1)) : "";
  }

  // ---------- A-B repeat (#42): one key cycles like VLC: set A → set B (the loop starts) → off ----------
  property var ab: ({ a: null, b: null })
  function abCycle() {
    if (!it) return;
    const now = curTime();
    if (ab.a === null || ab.b !== null) { if (ab.b !== null) return abClear(); ab = { a: now, b: null }; osd(qsTr("A-B repeat: A set at %1").arg(fmt(now))); }
    else if (now <= ab.a + 0.3) osd(qsTr("Point B must come after point A"));
    else { ab = { a: ab.a, b: now }; seekTo(ab.a); osd(qsTr("A-B repeat: %1 – %2").arg(fmt(ab.a)).arg(fmt(ab.b))); }
  }
  function abSet(which) {
    if (!it) return;
    const now = curTime();
    if (which === "a") ab = { a: now, b: ab.b !== null && ab.b <= now + 0.3 ? null : ab.b };
    else { const a = ab.a === null ? 0 : ab.a; if (now <= a + 0.3) return osd(qsTr("Point B must come after point A")); ab = { a: a, b: now }; seekTo(a); }
    osd(ab.b !== null ? qsTr("A-B repeat: %1 – %2").arg(fmt(ab.a)).arg(fmt(ab.b)) : qsTr("A-B repeat: A set at %1").arg(fmt(ab.a)));
  }
  function abClear(quiet) { const was = ab.a !== null; ab = { a: null, b: null }; if (was && !quiet) osd(qsTr("A-B repeat off")); }
  property Timer abLoop: Timer { interval: 50; repeat: true; running: pb.ab.b !== null && pb.player.playing
    onTriggered: if (pb.curTime() >= pb.ab.b) pb.seekTo(pb.ab.a) }

  // ---------- snapshot (Shift+S): the picture on screen, into Pictures (or Settings → Video → Snapshot folder) ----------
  function snapshot() {
    if (!Store.pro) return ctl.pro("extras");   // (#53: Pro)
    if (!it || it.type === "audio") return osd(qsTr("Nothing to take a snapshot of"));
    const dir = Settings.values.snapshotDir || library.snapshotsDir();
    library.makeDir(dir);
    const ext = Settings.values.snapshotFormat === "jpg" ? "jpg" : "png";
    const base = it.name.replace(/\.[^.]+$/, "").replace(/[\\/:*?"<>|]/g, "_");
    const file = dir + "/" + base + " " + fmt(curTime()).replace(/:/g, "-") + "." + ext;
    osd(player.snapshot(file) ? qsTr("Snapshot saved") : qsTr("Snapshot failed"));
  }

  // ---------- audio track ----------
  function cycleAudio() {
    const t = player.audioTracks().filter(x => x.id >= 0); if (t.length < 2) return osd(qsTr("Only one audio track"));
    const i = t.findIndex(x => x.id === player.audioTrack()), n = t[(i + 1) % t.length];
    player.setAudioTrack(n.id); osd(qsTr("Audio: %1").arg(System.vlcTrackLabel(n.name)));   // (#146)
  }
  // #55 #58: the sound against the picture, in 10 ms steps (the effect itself comes with the audio settings, phase 6)
  function nudgeAudio(d) { const v = Math.max(-30000, Math.min(30000, (Settings.values.audioDelay || 0) + d)); Settings.set("audioDelay", v); sayDelay(v); }
  function sayDelay(v) { osd(qsTr("Audio delay %1 ms").arg((v > 0 ? "+" : "") + v)); }

  // ---------- keyboard: actions with changeable keys (Settings → Controls, #37) ----------
  readonly property var actions: [
    ["playPause", "Play / pause", ["Space", "k", "MediaPlayPause"], () => togglePlay()],
    ["stop", "Stop", ["s", "MediaStop"], () => { if (it) { stop(); osd(qsTr("Stopped")); } }],
    ["next", "Next", ["n", ">", "MediaTrackNext"], () => step(1)],
    ["prev", "Previous", ["p", "<", "MediaTrackPrevious"], () => prev()],
    ["fastHold", "Hold for 2× speed", ["Shift+Space"], () => {}],
    ["seekFwd", "Seek forward", ["ArrowRight"], () => jumpBy(Settings.values.jump, "+" + Settings.values.jump + " s")],
    ["seekBack", "Seek backward", ["ArrowLeft"], () => jumpBy(-Settings.values.jump, "−" + Settings.values.jump + " s")],
    ["seekFwdShort", "Seek 3 s forward", ["Shift+ArrowRight"], () => jumpBy(3, "+3 s")],
    ["seekBackShort", "Seek 3 s backward", ["Shift+ArrowLeft"], () => jumpBy(-3, "−3 s")],
    // #70: bigger jumps for long videos
    ["seekFwdMin", "Seek 1 min forward", ["Ctrl+ArrowRight"], () => jumpBy(60, "+1 min")],
    ["seekBackMin", "Seek 1 min backward", ["Ctrl+ArrowLeft"], () => jumpBy(-60, "−1 min")],
    ["seekFwd5Min", "Seek 5 min forward", ["Alt+ArrowRight"], () => jumpBy(300, "+5 min")],
    ["seekBack5Min", "Seek 5 min backward", ["Alt+ArrowLeft"], () => jumpBy(-300, "−5 min")],
    ["volUp", "Volume up", ["ArrowUp"], () => { player.muted = false; setVol(volume + 0.05); volOsd(); }],
    ["volDown", "Volume down", ["ArrowDown"], () => { setVol(volume - 0.05); volOsd(); }],
    ["mute", "Mute", ["m"], () => toggleMute()],
    ["fullscreen", "Fullscreen", ["f"], () => ctl.toggleFs()],
    ["pip", "Picture-in-picture on / off", ["i"], () => ctl.togglePip()],   // #143
    ["library", "Library / player", ["l"], () => ctl.toggleLibrary()],
    ["queue", "Show / hide queue", ["q"], () => ctl.toggleQueue()],
    ["sidebar", "Show / hide sidebar", ["L"], () => ctl.toggleSide()],   // #111
    ["rescan", "Rescan", ["F5"], () => ctl.rescan()],                    // #113
    ["lyrics", "Show lyrics", ["y"], () => ctl.sb.toggleLyrics()],
    ["subs", "Cycle subtitle track", ["v"], () => ctl.sb.cycle()],
    ["liveSubs", "Live subtitles on / off", ["V"], () => ctl.sb.toggleLive()],   // #132
    ["readAloud", "Read subtitles aloud on / off", ["t"], () => { Settings.set("readAloud", !Settings.values.readAloud); ctl.osd(Settings.values.readAloud ? qsTr("Reading subtitles aloud") : qsTr("Reading aloud off")); }],   // #138
    ["audio", "Cycle audio track", ["b"], () => cycleAudio()],
    ["subMinus", "Subtitle delay −", ["g"], () => ctl.sb.nudge(-0.1)],
    ["subPlus", "Subtitle delay +", ["h"], () => ctl.sb.nudge(0.1)],
    ["subSync", "Sync subtitles automatically", ["G"], () => ctl.sb.autoSync()],   // #163
    ["snapshot", "Snapshot", ["S"], () => snapshot()],
    ["record", "Record", ["r", "R"], () => ctl.en.toggleRecord()],
    ["slower", "Slower", ["["], () => setSpeed(speed - 0.25)],
    ["faster", "Faster", ["]"], () => setSpeed(speed + 0.25)],
    ["normalSpeed", "Normal speed", ["="], () => setSpeed(1)],
    ["frameNext", "Next frame", ["."], () => frameStep(1)],
    ["framePrev", "Previous frame", [","], () => frameStep(-1)],
    ["nextChapter", "Next chapter / bookmark", ["N"], () => jumpMark(1)],
    ["prevChapter", "Previous chapter / bookmark", ["P"], () => jumpMark(-1)],
    ["bookmark", "Add bookmark", ["Ctrl+b"], () => addBookmark()],
    ["abRepeat", "A-B repeat (set A, set B, off)", ["a"], () => abCycle()],
    ["bookmarks", "Chapters and bookmarks", ["Ctrl+B"], () => ctl.bookmarksPanel()],
    ["dvdMenu", "DVD menu", ["M"], () => ctl.en.showDvdMenu()],
    ["audioEarlier", "Audio delay − (sound earlier)", ["j"], () => nudgeAudio(-10)],
    ["audioLater", "Audio delay + (sound later)", ["J"], () => nudgeAudio(10)]
  ]
  // Give one action new keys (taken away from any other action that had them); [] removes its keys.
  function setKeys(id, list) {
    const c = Object.assign({}, Settings.values.keys || {});
    for (const k of list) for (const a of actions) if (a[0] !== id && keysFor(a[0]).indexOf(k) >= 0) c[a[0]] = keysFor(a[0]).filter(x => x !== k);
    c[id] = list; Settings.set("keys", c);
  }
  function keysFor(id) { const c = Settings.values.keys || {}; const a = actions.find(x => x[0] === id); return c[id] || (a ? a[2] : []); }
  readonly property var keyMap: { const m = {}; Settings.values.keys; for (const a of actions) for (const k of keysFor(a[0])) if (!(k in m)) m[k] = a[0]; return m; }
  property real lastMedia: 0
  function runAction(id, media) {
    if (media) { const now = Date.now(); if (now - lastMedia < 350) return; lastMedia = now; }   // a media key can arrive twice
    const a = actions.find(x => x[0] === id); if (a) a[3]();
  }
  // a key press (KeyFilter): true when it was used
  function key(name, repeat, code) {
    const act = keyMap[name];
    if (act === "fastHold") { if (!repeat) fastStart(code); return true; }
    if (act) { runAction(act, /^Media/.test(name)); return true; }
    if (/^[0-9]$/.test(name) && it && curDur()) { seekBar(curDur() * (+name / 10)); return true; }
    return false;
  }
  function keyUp(code) { if (fast && fastKey === code) fastEnd(); }
}
