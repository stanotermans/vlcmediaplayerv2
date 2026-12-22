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

  function clear() { if (live.running) live.stop(); tracks = []; active = -1; delay = 0; speed = 1; dur = 0; lyrics = null; hoverLines = null; synced = false; lyricsHidden = false; waiting = ({}); player.setSpu(-1); player.setSpuDelay(0); }
  // a new file: its own tracks, then files next to it (and .lrc lyrics), then the preferred language (Settings → Subtitles)
  function setup(i) {
    clear();
    const info = ctl.library.item(i.src);
    const list = ((info && info.subs) || []).map((s, k) => ({ label: System.trackLabel(s.label, s.lang), lang: s.lang, src: i.src, idx: s.i, bitmap: bitmapRe.test(s.codec), k: k }));
    tracks = list;
    if (!i.remote && (Settings.values.subAuto !== false || Settings.values.lrcAuto !== false)) {
      const all = subs.siblings(i.src);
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
    if (it.type === "audio" && Settings.values.lyricsView !== false) { lyrics = lrc.lines; synced = lrc.synced; lyricsHidden = false; return true; }
    const cues = lrc.lines.map((l, i, a) => ({ s: l.t || 0, e: a[i + 1] ? a[i + 1].t : (l.t || 0) + 5, h: esc(l.text) })).filter(c => c.h);
    tracks = tracks.concat([{ label: baseName(file), src: file, idx: null, cues: cues }]);
    select(tracks.length - 1);
    return true;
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
  function runLive() {
    if (!live.hasModel(liveModel)) { active = -1; osd(qsTr("Download a model for live subtitles first")); ctl.openSettings("subtitles"); return; }
    live.start(it.src, player.time / 1000, liveModel, Settings.values.liveLang || "auto", !!Settings.values.liveTranslate);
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
  }
  property Connections livePos: Connections {
    target: sb.player
    function onTimeChanged() { if (sb.live.running) sb.live.setPosition(sb.player.time / 1000); }
  }
  property Connections liveSettings: Connections {
    target: Settings
    function onChanged(p) {
      if (["liveModel", "liveLang", "liveTranslate"].indexOf(p) < 0 || !sb.liveOn) return;
      const t = sb.tracks.slice(); t[sb.liveIndex] = Object.assign({}, t[sb.liveIndex], { cues: [] }); sb.tracks = t;   // (other words now)
      sb.runLive();
    }
  }

  // ---------- #163: subtitles in sync with one click: Whisper listens to a minute from here (on this computer), and the
  // subtitle file is moved to where speech is. Only when there is speech, not what is said, is compared, so subtitles in
  // another language than the film's work too. ----------
  property LiveSubs syncer: LiveSubs {}
  property var syncSegs: []
  property real syncFrom: 0
  property bool syncing: false
  readonly property real syncListen: 60          // seconds of sound to listen to
  readonly property bool canSync: active >= 0 && !!tracks[active] && !tracks[active].live && !tracks[active].bitmap && (tracks[active].cues || []).length > 0
  function autoSync() {
    if (syncing) { syncer.stop(); syncing = false; return osd(qsTr("Subtitle sync stopped")); }
    if (!it) return osd(qsTr("Play something first"));
    if (!canSync) return osd(qsTr("Choose a subtitle file first"));
    if (!syncer.available) return osd(syncer.unavailableReason);
    if (!syncer.hasModel(liveModel)) { osd(qsTr("Download a model for live subtitles first")); ctl.openSettings("subtitles"); return; }
    syncSegs = []; syncFrom = player.time / 1000; syncing = true;
    syncer.start(it.src, syncFrom, liveModel, Settings.values.liveLang || "auto", false);
    syncer.setPosition(syncFrom);
    syncTimer.restart();
    osd(qsTr("Syncing subtitles: listening…"));
  }
  // the delay that lays the cues (shown at s + delay) best over the speech Whisper heard, in steps of 0.05 s up to a minute
  // either way: the most subtitle time with speech, less half the subtitle time without. Where several delays do that
  // as well (a line shorter than the speech under it), the one where lines start as someone starts to speak. null when
  // nothing stands out (too little speech, or no subtitles there).
  function syncOffset(cues, segs, from, to, sp) {
    sp = sp || 1;
    const speech = segs.filter(g => g.e > g.s).map(g => [g.s, g.e]);
    const talk = speech.reduce((a, g) => a + g[1] - g[0], 0);
    if (talk < 5) return null;
    const near = cues.map(c => [c.s / sp, c.e / sp]).filter(c => c[1] > from - 70 && c[0] < to + 70);
    if (!near.length) return null;
    function overlap(d) {
      let sum = 0, shown = 0;
      for (const c of near) {
        const a = c[0] + d, b = c[1] + d;
        if (b <= from || a >= to) continue;
        shown += Math.min(b, to) - Math.max(a, from);
        for (const g of speech) { const x = Math.max(a, g[0]), y = Math.min(b, g[1]); if (y > x) sum += y - x; }
      }
      return [sum, sum - 0.5 * Math.max(0, shown - sum)];
    }
    function onsets(d) {   // how far the lines' starts are from where speech starts (at most 2 s each)
      let cost = 0;
      for (const c of near) {
        const a = c[0] + d; if (a < from || a >= to) continue;
        let m = 2; for (const g of speech) m = Math.min(m, Math.abs(a - g[0])); cost += m;
      }
      return cost;
    }
    const all = [];
    let best = -1e9;
    for (let i = -1200; i <= 1200; i++) { const d = i * 0.05, v = overlap(d); all.push({ d: d, over: v[0], score: v[1] }); if (v[1] > best) best = v[1]; }
    const top = all.filter(x => x.score >= best - Math.max(0.05, Math.abs(best) * 0.01));
    let pick = top[0], pickCost = 1e9;
    for (const x of top) { const k = onsets(x.d); if (k < pickCost - 1e-9) { pick = x; pickCost = k; } }
    const typical = all.map(x => x.over).sort((a, b) => a - b)[Math.floor(all.length / 2)];
    return pick.over >= talk * 0.35 && pick.over >= typical * 1.5 + 1 ? Math.round(pick.d * 20) / 20 : null;
  }
  function finishSync() {
    if (!syncing) return;
    syncer.stop(); syncing = false; syncTimer.stop();
    const d = canSync ? syncOffset(tracks[active].cues, syncSegs, syncFrom, Math.max(syncFrom + 1, syncer.doneUntil), speed) : null;
    if (d === null) return osd(qsTr("Couldn't find where the subtitles belong: too little speech here"));
    delay = d;
    osd(qsTr("Subtitles synced: %1 s").arg((d > 0 ? "+" : "") + d.toFixed(2)));
  }
  property Timer syncTimer: Timer { interval: 180000; onTriggered: sb.finishSync() }   // (a slow computer: what was heard by then)
  property Connections syncLines: Connections {
    target: sb.syncer
    function onSegments(list) { if (sb.syncing) sb.syncSegs = sb.syncSegs.concat(list); }
    function onProgressChanged() {   // a minute heard, or the end of the file
      const end = sb.player.length > 0 ? sb.player.length / 1000 - 0.5 : 1e9;
      if (sb.syncing && sb.syncer.doneUntil >= Math.min(sb.syncFrom + sb.syncListen, end)) sb.finishSync();
    }
    function onError(text) { if (sb.syncing) { sb.syncing = false; sb.syncTimer.stop(); sb.osd(text); } }
  }

  // what to show now
  readonly property var cues: active >= 0 && tracks[active] && tracks[active].cues ? tracks[active].cues : null
  readonly property string now: {
    if (!cues || !player) return "";
    const t = player.time / 1000 - delay, sp = speed || 1;
    return cues.filter(c => t >= c.s / sp && t <= c.e / sp + dur).map(c => c.h).join("\n");
  }
  readonly property int lyricIndex: lyricsOn && synced && player ? lineAt(lyrics, player.time / 1000) : -1
}
