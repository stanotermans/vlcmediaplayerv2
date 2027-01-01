// Subtitles and lyrics of what plays (v2.x app.js "subtitles" and "lyrics (.lrc)"): the tracks (inside the file,
// next to it, added by hand or downloaded), the chosen one, its cues at the current moment, the delay (G / H), and
// synced lyrics for music, shown full-screen in the player (Settings → Subtitles → lyrics view) or as subtitles.
import QtQuick
import VLCR

QtObject {
  id: sb
  property var ctl: null
  property Subs subs: null
  readonly property var player: ctl ? ctl.player : null
  readonly property var it: ctl ? ctl.current : null
  readonly property var bitmapRe: /pgs|dvd_sub|dvb_sub|xsub/

  property var tracks: []           // [{ label, lang, src, idx (stream), bitmap, k, cues }]
  property int active: -1
  property real delay: 0            // seconds; positive: subtitles later
  property real speed: 1            // for subtitles made for another frame rate
  property real dur: 0              // extra seconds each cue stays
  property int req: 0
  property var waiting: ({})        // req → { src, idx } of the track (#174: not its place in the list, which changes when the video's own tracks come in)

  // lyrics (.lrc)
  property var lyrics: null         // [{ t, text }]
  property bool synced: false
  property bool lyricsHidden: false
  // #178: karaoke: the syllables of the line that is sung light up. libVLC says about four times a second where the
  // song is, too coarse for that: in between, the time goes on by the clock
  property bool karaoke: false
  property real songAt: 0           // where the song is, in seconds
  property int saidT: -1
  property double saidAt: 0
  readonly property int sung: { const l = karaoke && lyricIndex >= 0 ? lyrics[lyricIndex] : null; let n = 0; if (l && l.syl) while (n < l.syl.length && l.syl[n].t <= songAt + 0.03) n++; return n; }
  property Timer songClock: Timer {
    interval: 30; repeat: true; triggeredOnStart: true; running: sb.karaoke && sb.lyricsOn
    onTriggered: {
      const now = Date.now(), t = sb.player.time;
      if (t !== sb.saidT || !sb.player.playing) { sb.saidT = t; sb.saidAt = now; }
      const at = t / 1000 + Math.min(0.5, (now - sb.saidAt) / 1000 * sb.player.rate);
      if (at > sb.songAt || sb.songAt - at > 0.4) sb.songAt = at;   // (a little back: only the clock that was ahead)
    }
  }
  property var hoverLines: null     // synced lines for the timeline preview (#41), whatever view shows them
  readonly property bool lyricsOn: !!lyrics && !lyricsHidden && Settings.values.lyricsView !== false && !!it && it.type === "audio"
  readonly property bool canLyrics: !!lyrics && Settings.values.lyricsView !== false && !!it && it.type === "audio"

  function osd(t) { ctl.osd(t); }
  function baseName(s) { return s.split(/[\\/]/).pop(); }
  function esc(s) { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
  function parseTime(s) { const p = s.trim().replace(",", ".").split(":").map(Number); return p.length === 3 ? p[0] * 3600 + p[1] * 60 + p[2] : p[0] * 60 + p[1]; }
  // WebVTT → cues { s, e, h } with h as styled text (italic, bold and underline kept; ASS overrides dropped)
  function parseVTT(text) {
    const cues = [];
    for (const block of text.replace(/\r/g, "").split(/\n\n+/)) {
      const lines = block.split("\n"), i = lines.findIndex(l => l.indexOf("-->") >= 0); if (i < 0) continue;
      const ab = lines[i].split("-->"), body = lines.slice(i + 1).join("\n").trim(); if (!body) continue;
      const h = esc(body.replace(/\{\\[^}]*\}/g, "")).replace(/&lt;(\/?)(i|b|u)&gt;/g, "<$1$2>").replace(/&lt;[^&]*&gt;/g, "");
      cues.push({ s: parseTime(ab[0]), e: parseTime(ab[1].trim().split(/\s/)[0]), h: h });
    }
    return cues;
  }
  // "[mm:ss.xx] text" lines; a line may carry several time tags; [offset:±ms] shifts everything; <mm:ss.xx> word tags are dropped
  function parseLRC(text) {
    let offset = 0; const timed = [], plain = [];
    for (const raw of text.replace(/\r/g, "").split("\n")) {
      const off = /^\s*\[offset:\s*([+-]?\d+)\s*\]/i.exec(raw); if (off) { offset = +off[1] / 1000; continue; }
      const tags = [], re = /\[(\d+):(\d+(?:[.:]\d+)?)\]/g;
      for (let m; (m = re.exec(raw));) tags.push(m);
      const body = raw.replace(/\[[^\]]*\]/g, "").replace(/<\d+:\d+(?:[.:]\d+)?>/g, "").trim();
      if (tags.length) tags.forEach(m => timed.push({ t: Math.max(0, +m[1] * 60 + parseFloat(m[2].replace(":", ".")) - offset), text: body }));
      else if (body) plain.push({ t: null, text: body });
    }
    timed.sort((a, b) => a.t - b.t);
    return timed.length ? { synced: true, lines: timed } : { synced: false, lines: plain };
  }

  // #178: an .ass file with karaoke times ({\\k50}Ka{\\k50}ra…, in hundredths of a second) → lines { t, text, syl: [{ t, x }] }
  // in time order; null when it has none. The styles, places and effects of the file are not kept
  function parseKaraoke(text) {
    if (!/\\k[tfo]?\d/i.test(text)) return null;
    let order = ["layer", "start", "end", "style", "name", "marginl", "marginr", "marginv", "effect", "text"], events = true, any = false;
    const out = [], seen = {};
    for (const raw of text.replace(/\r/g, "").split("\n")) {
      if (raw[0] === "[") { events = /^\[events\]/i.test(raw); continue; }
      const m = events && /^(Format|Dialogue|Comment):\s*(.*)$/i.exec(raw); if (!m) continue;
      const kind = m[1].toLowerCase();
      if (kind === "format") { order = m[2].split(",").map(x => x.trim().toLowerCase()); continue; }
      const parts = m[2].split(","), f = {}; order.forEach((k, i) => f[k] = i < order.length - 1 ? parts[i] || "" : parts.slice(i).join(","));   // (the text is last and may hold commas)
      // (Aegisub's effects: the lines you sing are comments then, and the "fx" lines are pieces of them)
      const fx = (f.effect || "").trim().toLowerCase(); if (kind === "comment" ? fx !== "karaoke" : fx === "fx") continue;
      const s = parseTime(f.start || ""), e = parseTime(f.end || ""), body = f.text || ""; if (!(s >= 0) || /\\p[1-9]/.test(body)) continue;   // (\p: a drawing)
      const syl = []; let at = s, last = 0, sung = false, x = "";
      const push = () => { if (x) syl.push({ t: at, x: x }); x = ""; };
      for (const piece of body.split(/(\{[^}]*\})/)) {
        if (piece[0] !== "{") { x += piece.replace(/\\[Nnh]/g, " "); continue; }
        const re = /\\(kt|kf|ko|k)(\d+(?:\.\d+)?)/gi;
        for (let k; (k = re.exec(piece));) {
          push(); sung = true;
          if (k[1].toLowerCase() === "kt") { at = s + k[2] / 100; last = 0; } else { at += last; last = k[2] / 100; }
        }
      }
      push();
      // (one space at most, none at the ends: as the view shows them)
      let end = " "; for (const y of syl) { y.x = (end === " " ? y.x.replace(/^\s+/, "") : y.x).replace(/\s+/g, " "); if (y.x) end = y.x[y.x.length - 1]; }
      const line = syl.map(y => y.x).join("").trim(), id = s + "|" + line; if (!line || seen[id]) continue;   // (the same line twice: a shadow or outline of its own)
      seen[id] = true; any = any || sung;
      out.push({ t: s, e: e, text: line, syl: sung ? syl.filter(y => y.x) : null });
    }
    if (!any) return null;
    out.sort((a, b) => a.t - b.t);
    const lines = []; out.forEach((l, i) => { lines.push(l); const n = out[i + 1]; if (n && l.e > l.t && n.t - l.e > 4) lines.push({ t: l.e, text: "" }); });   // (♪ in a longer stretch without singing)
    return lines;
  }

  function clear() { karaoke = false; if (live.running) live.stop(); tracks = []; active = -1; delay = 0; speed = 1; dur = 0; lyrics = null; hoverLines = null; synced = false; lyricsHidden = false; waiting = ({}); player.setSpu(-1); player.setSpuDelay(0); }
  // a new file: its own tracks, then files next to it (and .lrc lyrics), then the preferred language (Settings → Subtitles)
  function setup(i) {
    clear();
    const info = ctl.library.item(i.src);
    const list = ((info && info.subs) || []).map((s, k) => ({ label: System.trackLabel(s.label, s.lang), lang: s.lang, src: i.src, idx: s.i, bitmap: bitmapRe.test(s.codec), k: k }));
    tracks = list;
    if (!i.remote && (Settings.values.subAuto !== false || Settings.values.lrcAuto !== false)) {
      const all = subs.siblings(i.src);
      if (all.some(f => useKaraoke(f))) return;   // #178 (also when there is a .lrc)
      const lrc = all.filter(f => /\.lrc$/i.test(f)), sib = Settings.values.subAuto !== false ? all.filter(f => !/\.lrc$/i.test(f)) : [];
      if (lrc.length && Settings.values.lrcAuto !== false && useLyricsFile(lrc[0]) && i.type === "audio") return;
      if (sib.length) { tracks = tracks.concat(sib.map(f => ({ label: System.fileTrackLabel(f), src: f, idx: null }))); return select(tracks.length - sib.length); }
    }
    const prefs = subs.langCodes(Settings.values.subLang || "").map(c => c.slice(0, 2));
    if (prefs.length) { const k = tracks.findIndex(t => !t.bitmap && t.lang && prefs.some(p => t.lang.toLowerCase().startsWith(p))); if (k >= 0) select(k); }
  }
  // the probe arrives after a file was opened: add its tracks then
  function refreshTracks(info) {
    if (!it || !info || tracks.some(t => t.src === it.src && t.idx !== null)) return;
    const list = (info.subs || []).map((s, k) => ({ label: System.trackLabel(s.label, s.lang), lang: s.lang, src: it.src, idx: s.i, bitmap: bitmapRe.test(s.codec), k: k }));
    if (list.length) tracks = list.concat(tracks), active = active >= 0 ? active + list.length : -1;
  }
  function addFile(file, choose) {
    if (/\.lrc$/i.test(file)) { if (!useLyricsFile(file)) osd(qsTr("No lyrics found")); return; }
    if (useKaraoke(file)) return;
    tracks = tracks.concat([{ label: System.fileTrackLabel(file), src: file, idx: null }]);
    if (choose) select(tracks.length - 1);
  }
  // #174: libVLC draws image subtitles into pictures decoded on the processor only: the file opens again there, once
  function softPicture() {
    const i = ctl.current, en = ctl.en;
    if (!i || !en.hwOn(i.src)) return;
    en.softFor = i.src;
    player.reopen(en.options(i.src));   // (a link through yt-dlp too: the player knows its address)
  }
  function select(i) {
    player.setSpu(-1);
    if (live.running && !(tracks[i] && tracks[i].live)) live.stop();   // #132
    if (i < 0 || !tracks[i]) { active = -1; osd(qsTr("Subtitles off")); return; }
    active = i;
    const tr = tracks[i];
    if (tr.bitmap) {   // image subtitles: drawn by libVLC (k = the file's k-th subtitle track)
      const ids = player.spuTracks();
      if (ids[tr.k]) { const id = ids[tr.k].id; softPicture(); player.setSpu(id); player.setSpuDelay(delay); return osd(qsTr("Subtitles: %1").arg(tr.label)); }
      active = -1; return osd(qsTr("Image-based subtitles are not supported"));
    }
    if (tr.live) return runLive();   // #132
    if (!tr.cues) {
      osd(qsTr("Loading subtitles…"));
      const r = ++req, w = Object.assign({}, waiting); w[r] = { src: tr.src, idx: tr.idx ?? null }; waiting = w;
      subs.load(r, tr.src, tr.idx === null || tr.idx === undefined ? -1 : tr.idx);
      return;
    }
    osd(tr.cues.length ? qsTr("Subtitles: %1").arg(tr.label) : qsTr("No subtitles found"));
  }
  property Connections loads: Connections {
    target: sb.subs
    function onLoaded(r, text) {
      const w = sb.waiting[r]; if (!w) return;
      const mine = t => !t.live && t.src === w.src && (t.idx ?? null) === w.idx;
      if (!sb.tracks.some(mine)) return;
      const cues = text ? sb.parseVTT(text) : [];
      sb.tracks = sb.tracks.map(t => mine(t) ? Object.assign({}, t, { cues: cues }) : t);
      const tr = sb.tracks[sb.active];
      if (tr && mine(tr)) sb.osd(cues.length ? qsTr("Subtitles: %1").arg(tr.label) : qsTr("No subtitles found"));
    }
  }
  function cycle() { if (!tracks.length) return osd(qsTr("No subtitles")); select(active + 1 >= tracks.length ? -1 : active + 1); }
  function nudge(d) { delay = +(delay + d).toFixed(2); player.setSpuDelay(delay); osd(qsTr("Subtitle delay %1 s").arg(delay.toFixed(1))); }

  // Music with a .lrc file gets the lyrics view that follows the song; videos (or with the view off) show the lines
  // as ordinary subtitles.
  function useLyricsFile(file) {
    const txt = subs.readLyrics(file); if (!txt || !it) return false;
    const lrc = parseLRC(txt); if (!lrc.lines.some(l => l.text)) return false;
    if (lrc.synced) hoverLines = lrc.lines;
    if (it.type === "audio" && Settings.values.lyricsView !== false) { karaoke = false; lyrics = lrc.lines; synced = lrc.synced; lyricsHidden = false; return true; }
    const cues = lrc.lines.map((l, i, a) => ({ s: l.t || 0, e: a[i + 1] ? a[i + 1].t : (l.t || 0) + 5, h: esc(l.text) })).filter(c => c.h);
    tracks = tracks.concat([{ label: baseName(file), src: file, idx: null, cues: cues }]);
    select(tracks.length - 1);
    return true;
  }
  // #178: a song's .ass with karaoke times goes to the lyrics view (without them, or with that view off: subtitles, as ever)
  function useKaraoke(file) {
    if (!it || it.type !== "audio" || Settings.values.lyricsView === false || !/\.(ass|ssa)$/i.test(file)) return false;
    const l = parseKaraoke(subs.readLyrics(file)); if (!l) return false;
    songAt = 0; saidT = -1; lyrics = l; hoverLines = l; synced = true; karaoke = true; lyricsHidden = false; return true;
  }
  function toggleLyrics() { if (!lyrics) return osd(qsTr("No lyrics")); lyricsHidden = !lyricsHidden; }
  // the lyric line sung at a moment (synced .lrc), for the timeline preview of music (#41); "♪" between lines
  function lineAt(lines, at) {
    let i = -1;
    for (let lo = 0, hi = lines.length - 1; lo <= hi;) { const m = (lo + hi) >> 1; if (lines[m].t <= at + 0.05) { i = m; lo = m + 1; } else hi = m - 1; }
    return i;
  }
  function lyricAt(at) { if (!hoverLines) return ""; const i = lineAt(hoverLines, at); return i < 0 ? "" : (hoverLines[i].text || "♪"); }

  // ---------- #132: live subtitles (Whisper, on this computer): a track whose lines come in while it plays ----------
  property LiveSubs live: LiveSubs {}
  readonly property int liveIndex: tracks.findIndex(t => !!t.live)
  readonly property bool liveOn: active >= 0 && !!tracks[active] && !!tracks[active].live
  readonly property string liveModel: Settings.values.liveModel || "base"
  function toggleLive() { if (liveOn) select(-1); else startLive(); }
  function startLive() {
    if (!it) return osd(qsTr("Play something first"));
    if (!live.available) return osd(live.unavailableReason);
    if (!live.hasModel(liveModel)) { osd(qsTr("Download a model for live subtitles first")); ctl.openSettings("subtitles"); return; }
    let i = liveIndex;
    if (i < 0) { tracks = tracks.concat([{ label: qsTr("Live (Whisper)"), live: true, src: it.src, idx: null, cues: [] }]); i = tracks.length - 1; }
    select(i);
  }
  // #174: which of the file's audio tracks plays (-1: there is only one, or it isn't known)
  property int liveTrack: -1
  function heardTrack() {
    const t = player.audioTracks().filter(x => x.id >= 0), known = ((ctl.pb.info || {}).audio || []).length;
    if (t.length < 2 || (known && known !== t.length)) return -1;   // (sound from a file of its own: the numbers don't match)
    return t.findIndex(x => x.id === player.audioTrack());
  }
  function restartLive() {   // other words from now on
    const t = sb.tracks.slice(); t[sb.liveIndex] = Object.assign({}, t[sb.liveIndex], { cues: [] }); sb.tracks = t;
    sb.runLive();
  }
  function runLive() {
    if (!live.hasModel(liveModel)) { active = -1; osd(qsTr("Download a model for live subtitles first")); ctl.openSettings("subtitles"); return; }
    liveTrack = heardTrack();
    live.start(it.src, player.time / 1000, liveModel, Settings.values.liveLang || "auto", !!Settings.values.liveTranslate, liveTrack);
    osd(qsTr("Live subtitles: listening…"));
  }
  // new lines replace what they overlap (a seek back that is done again), in time order
  function addLive(list) {
    const i = liveIndex; if (i < 0) return;
    let cues = (tracks[i].cues || []).slice();
    for (const g of list) { cues = cues.filter(c => c.e <= g.s + 0.05 || c.s >= g.e - 0.05); cues.push({ s: g.s, e: g.e, h: esc(g.text) }); }
    cues.sort((a, b) => a.s - b.s);
    const t = tracks.slice(); t[i] = Object.assign({}, t[i], { cues: cues }); tracks = t;
  }
  property Connections liveLines: Connections {
    target: sb.live
    function onSegments(list) { sb.addLive(list); }
    function onError(text) { sb.osd(text); }
    function onTooSlow() { sb.osd(qsTr("This model is too slow for this computer: some lines will be missing. A smaller one does better.")); }   // #174
  }
  property Connections livePos: Connections {
    target: sb.player
    function onTimeChanged() {
      if (!sb.live.running) return;
      const n = sb.heardTrack();
      if (n >= 0 && n !== sb.liveTrack) sb.restartLive(); else sb.live.setPosition(sb.player.time / 1000);
    }
  }
  property Connections liveSettings: Connections {
    target: Settings
    function onChanged(p) {
      if (["liveModel", "liveLang", "liveTranslate"].indexOf(p) < 0 || !sb.liveOn) return;
      sb.restartLive();
    }
  }

  // ---------- #163, #174: subtitles in sync with one click: a speech detector goes through the sound of the whole file (of a
  // stream: ten minutes around here), on this computer, no Whisper model needed, and the subtitle file is moved to where speech is. Only when there
  // is speech, not what is said, is compared, so subtitles in another language than the film's work too (subsync.cpp) ----------
  property SubSync syncer: SubSync {
    onDone: (d, rate, talk) => {
      if (sb.activeKey !== sb.syncFor) return;
      if (d === null || d === undefined || !sb.canSync) return sb.osd(talk ? qsTr("These subtitles don't seem to belong to this version of the video") : qsTr("Couldn't find where the subtitles belong: too little speech here"));
      if (rate !== 1) {   // made for another frame rate: they ran away from the sound little by little
        const t = sb.tracks.slice(); t[sb.active] = Object.assign({}, t[sb.active], { cues: t[sb.active].cues.map(c => Object.assign({}, c, { s: c.s * rate, e: c.e * rate })) }); sb.tracks = t;
      }
      sb.delay = d;
      sb.osd(qsTr("Subtitles synced: %1 s").arg((d > 0 ? "+" : "") + d.toFixed(2)));
    }
    onFailed: text => sb.osd(text)
    onProgressChanged: if (running && progress > 0) sb.osd(qsTr("Syncing subtitles: %1%").arg(Math.round(progress * 100)))
  }
  readonly property bool syncing: syncer.running
  readonly property bool canSync: active >= 0 && !!tracks[active] && !tracks[active].live && !tracks[active].bitmap && (tracks[active].cues || []).length > 0
  // (another track, or another file: that answer is no use any more. Its number alone can change, as more tracks are found)
  property string syncFor: ""
  readonly property string activeKey: it && active >= 0 && tracks[active] ? it.src + "|" + (tracks[active].src || tracks[active].label) : ""
  onActiveKeyChanged: if (syncer.running && activeKey !== syncFor) syncStop.restart()
  property Timer syncStop: Timer { interval: 300; onTriggered: if (sb.syncer.running && sb.activeKey !== sb.syncFor) sb.syncer.stop() }
  function autoSync() {
    if (syncing) { syncer.stop(); return osd(qsTr("Subtitle sync stopped")); }
    if (!it) return osd(qsTr("Play something first"));
    if (!canSync) return osd(qsTr("Choose a subtitle file first"));
    if (!syncer.available) return osd(live.unavailableReason);
    osd(qsTr("Syncing subtitles: listening…")); syncFor = activeKey;
    syncer.start(it.remote ? (ctl.pb.webSound || ctl.pb.webUrl || it.src) : it.src, player.time / 1000, player.length / 1000, tracks[active].cues.map(c => ({ s: c.s, e: c.e })), speed || 1);
  }

  // what to show now
  readonly property var cues: active >= 0 && tracks[active] && tracks[active].cues ? tracks[active].cues : null
  readonly property string now: {
    if (!cues || !player) return "";
    const t = player.time / 1000 - delay, sp = speed || 1;
    return cues.filter(c => t >= c.s / sp && t <= c.e / sp + dur).map(c => c.h).join("\n");
  }
  readonly property int lyricIndex: lyricsOn && synced && player ? lineAt(lyrics, karaoke ? songAt : player.time / 1000) : -1
}
