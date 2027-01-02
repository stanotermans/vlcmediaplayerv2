// The settings that go to libVLC (v2.x vlcplayer.js _applyEq / _applyFx and app.js recording, DVD menus):
// the equalizer (VLC's own 10 bands; the app's presets are VLC's), compressor, spatial audio and stereo widening
// (VLC's audio filters with the same settings; reverb's 0–10 sliders are VLC's 0–1), surround, audio delay, fast
// seek, passthrough, the MIDI SoundFont, recording and the DVD menus.
import QtQuick
import VLCR

QtObject {
  id: en
  property var ctl: null
  readonly property VlcPlayer player: ctl ? ctl.player : null

  function applyEq() { player.setEqualizer(Settings.values.eqOn && Store.pro ? Settings.values.eq : null); }   // (#53: Pro)
  function applyFx() {
    const f = [], o = [], c = Settings.values.comp || {}, r = Settings.values.reverb || {}, w = Settings.values.widen || {};
    if (!Store.pro) return player.setAudioFx("", o);   // (#53: Pro)
    if (Settings.values.compOn) { f.push("compressor"); o.push(["compressor-threshold", "f", c.threshold], ["compressor-ratio", "f", c.ratio], ["compressor-knee", "f", c.knee],
                                   ["compressor-attack", "f", c.attack], ["compressor-release", "f", c.release], ["compressor-makeup-gain", "f", c.makeup]); }
    if (Settings.values.reverbOn) { f.push("spatializer"); o.push(["spatializer-roomsize", "f", r.size / 10], ["spatializer-width", "f", r.width / 10], ["spatializer-wet", "f", r.wet / 10],
                                     ["spatializer-dry", "f", r.dry / 10], ["spatializer-damp", "f", r.damp / 10]); }
    if (Settings.values.widenOn) { f.push("stereo_widen"); o.push(["stereowiden-delay", "f", w.delay], ["stereowiden-feedback", "f", w.feedback], ["stereowiden-crossfeed", "f", w.crossfeed], ["stereowiden-dry-mix", "f", w.dry]); }
    player.setAudioFx(f.join(":"), o);
  }
  // #181: up to 30 s. Each change lets the picture or the sound wait for the other, so only where a slider or key ends up
  // counts. Music has no picture to wait for: a delay of seconds would only be silence at its start
  function applyDelay() {
    delayT.stop();
    player.setAudioDelay(delayFor(ctl.current));
  }
  function delayFor(i) { const d = Settings.values.audioDelay || 0; return i && i.type === "audio" && Math.abs(d) > 1000 ? 0 : d; }
  property Timer delayT: Timer { interval: 250; onTriggered: { const i = ctl.current; if (i && !i.channel && i.type !== "audio") en.player.changeAudioDelay(en.delayFor(i), en.options(i.src)); else en.applyDelay(); } }
  function applyAll() {
    applyEq(); applyFx();
    player.setStereo(Settings.values.surround === false);
    applyDelay();
    player.setFastSeek(!!Settings.values.fastSeek);
  }
  property Connections settings: Connections {
    target: Settings
    function onChanged(p) {
      if (p.startsWith("eq")) en.applyEq();
      else if (/^(comp|reverb|widen)/.test(p)) en.applyFx();
      else if (p === "surround") en.player.setStereo(Settings.values.surround === false);
      else if (p === "audioDelay") en.delayT.restart();
      else if (p === "fastSeek") en.player.setFastSeek(!!Settings.values.fastSeek);
    }
  }
  property Connections store: Connections { target: Store; function onChanged() { en.applyEq(); en.applyFx(); } }
  property Connections started: Connections { target: en.player; function onVersionChanged() { en.applyAll(); } }
  // passthrough (Settings → Audio): Dolby/DTS go to the receiver as they are; a libVLC start option
  // (Windows: WASAPI incl. the HD formats; elsewhere VLC's S/PDIF option)
  readonly property var startArgs: (Settings.values.passthrough ? [Qt.platform.os === "windows" ? "--mmdevice-passthrough=2" : "--spdif"] : []).concat(extraArgs())
  // #123: Settings → Playback → Extra VLC options ("--network-caching=60000 --gnutls-priorities=PERFORMANCE"): given to
  // libVLC at the start (all options, after a restart) and to every file (as ":network-caching=60000": the options that
  // work per file apply from the next file on). Quotes keep spaces in a value.
  function extraArgs() {
    const out = [], re = /(?:^|\s)--?([A-Za-z0-9][A-Za-z0-9-]*)(?:=("[^"]*"|'[^']*'|\S*))?/g, s = String(Settings.values.vlcArgs || "");
    let m;
    while ((m = re.exec(s))) out.push("--" + m[1] + (m[2] !== undefined ? "=" + m[2].replace(/^(["'])(.*)\1$/, "$2") : ""));
    return out;
  }

  // MIDI: libVLC's FluidSynth plays it with the chosen SoundFont, or the built-in FluidR3 Mono
  readonly property var midiRe: /\.(mid|midi|kar|rmi|smf)$/i
  // "Play another media synchronously" (Open network stream → Show more options): its audio plays with the stream
  property var extra: ({})
  // #128: options that came with a source on the command line ("Open in VLC": :http-referrer=, :http-user-agent=, ...)
  property var srcOpts: ({})
  // #156: what yt-dlp said a video site's link needs (its sound stream, user agent, referrer), by the page's link
  property var webOpts: ({})
  // #167: the quality chosen in the quality badge for a stream (its height; 0: Auto), while Vela runs, and the qualities an
  // HLS stream offers (its master playlist's RESOLUTION=, read once), by the stream's link
  property var streamQ: ({})
  property var qualityList: ({})
  function streamQuality(src) { return Number(streamQ[src]) || 0; }
  // (a link to a playlist of qualities only: anything else may be a live stream that never ends)
  function readQualities(src, then) {
    if (qualityList[src] !== undefined || !/^https?:\/\/[^?#]*\.m3u8/i.test(src)) return then(qualityList[src] || []);
    const x = new XMLHttpRequest();
    x.onreadystatechange = () => {
      if (x.readyState !== XMLHttpRequest.DONE) return;
      const hs = [], re = /#EXT-X-STREAM-INF:[^\n]*?RESOLUTION=(\d+)x(\d+)/g, t = String(x.responseText || "");
      for (let m = re.exec(t); m; m = re.exec(t)) { const h = Number(m[2]); if (h > 0 && hs.indexOf(h) < 0) hs.push(h); }   // (no matchAll in QML)
      hs.sort((a, b) => b - a);
      const l = Object.assign({}, qualityList); l[src] = hs; qualityList = l;
      then(hs);
    };
    x.open("GET", src); x.send();
  }
  // a quality for what plays: opened again from where it is (a link through yt-dlp: asked again at that height)
  function setStreamQuality(src, h) {
    const q = Object.assign({}, streamQ); if (h > 0) q[src] = h; else delete q[src]; streamQ = q;
    const pb = ctl.pb;
    if (pb.webLink(ctl.current)) return pb.openWeb(ctl.current, ctl.player.time / 1000);
    ctl.player.reopen(options(src));
  }
  function addSrcOpts(map) {
    const x = Object.assign({}, srcOpts)
    for (const src in map) { x[src] = map[src].opts || []; if (map[src].title) ctl.library.rename(src, map[src].title); }
    srcOpts = x
  }
  // #66 (v2.x's "Always play with Classic (FFmpeg)"): file types that VLC reads and decodes with FFmpeg
  function ext(src) { const m = /\.([a-z0-9]{1,5})$/i.exec(String(src).split(/[?#]/)[0]); return m ? m[1].toLowerCase() : ""; }
  function ffmpegTypes() { return String(Settings.values.classicTypes || "").toLowerCase().split(/[\s,;.]+/).filter(x => x); }
  // (#76: never MIDI: FFmpeg cannot turn it into sound, libVLC's FluidSynth plays it)
  function byFfmpeg(src) { const e = ext(src); return !!e && !midiRe.test(src) && ffmpegTypes().indexOf(e) >= 0; }
  function setByFfmpeg(e, on) { const l = ffmpegTypes().filter(x => x !== e); if (on) l.push(e); Settings.set("classicTypes", l.join(", ")); }
  // #126: a change of these settings applies to what is playing at once (opened again from where it is)
  property Connections settingsWatch: Connections {
    target: Settings
    function onChanged(p) { if (["deinterlace", "audioOnly", "powerSave", "hwDecode"].indexOf(p) >= 0 && ctl.current) Qt.callLater(en.openAgain); }   // (once, when several change together: #157)
  }
  function openAgain() { if (ctl.current) ctl.player.reopen(options(ctl.current.src)); }
  property string softFor: ""              // the file that is decoded on the processor whatever the setting says (#174, #171)
  function hwOn(src) {
    const hw = Settings.values.hwDecode || "auto";
    return hw !== "off" && softFor !== src && !ctl.pb.dvdRe.test(src) && !byFfmpeg(src) && Qt.platform.os !== "android" && (Qt.platform.os !== "linux" || hw === "vaapi");
  }
  function options(src) {
    const o = midiRe.test(src) ? [":soundfont=" + (Settings.values.soundfont || ctl.library.builtinSoundfont())] : [];
    // #145: no damaged frames. After a seek or a resume, frames whose reference frames are missing come out with gray
    // blocks (what FFmpeg fills in); VLC shows them by default. Without them the last good picture stays until a whole one.
    // Files only: a stream that loses data (IPTV, a weak connection) is better with a few damaged blocks than a frozen picture.
    if (!/^[a-z][a-z0-9+.-]*:\/\//i.test(src) || /^file:/i.test(src) || ctl.pb.webLink(ctl.library.item(src) || { src: src, remote: true })) o.push(":no-avcodec-corrupted");   // (#163: YouTube comes in whole too)
    if (byFfmpeg(src)) o.push(":vlcr-ffmpeg=" + ((ctl.library.item(src) || {}).duration || 0));   // #66: converted by FFmpeg
    // #126: deinterlacing off / on (default: libVLC decides), sound only (no picture is decoded), and power saving
    // (H.264's in-loop filter skipped, the decoder's faster shortcuts on, no post-processing)
    const di = Settings.values.deinterlace || "auto";
    if (di === "off") o.push(":deinterlace=0"); else if (di === "on") o.push(":deinterlace=1");
    if (Settings.values.audioOnly) o.push(":no-video");
    if (Settings.values.powerSave) o.push(":avcodec-skiploopfilter=4", ":avcodec-fast", ":postproc-q=0");
    // #159: decoding on the graphics card. libVLC's own choice ("any") stayed on the processor on Windows with Vela's video
    // output (a 4K HEVC film: 70 % of a core against 20 % with D3D11VA); now asked for by name, with DXVA2 and Off to choose
    const hw = Settings.values.hwDecode || "auto";
    // #174: image subtitles (PGS, DVD, DVB) and a DVD's menus are drawn into the picture by libVLC, which it can't do with
    // the graphics card's pictures (nothing showed): the processor decodes while one is on, and for a DVD
    if (softFor === src || ctl.pb.dvdRe.test(src)) o.push(":avcodec-hw=none", ...(Qt.platform.os === "osx" ? [":no-videotoolbox"] : []));
    else if (hw === "off") o.push(":avcodec-hw=none");
    // #171, #163: one thread hands the graphics card its work. With more (libVLC's default) one of them could wait for room
    // for its picture when you pause: the paused pictures keep all the room, it gave up after a second, and after the pause
    // the picture stood still or came with coloured blocks. (Not decoded on the graphics card after all: see checkPicture)
    else if (Qt.platform.os === "windows") o.push(":avcodec-hw=" + (hw === "dxva2" ? "dxva2" : "d3d11va"), ":avcodec-threads=1");
    // #171: on Linux libVLC's own choice is VA-API, whose pictures Vela copies back from the graphics card: on a Steam
    // Deck that stuttered with 4K HEVC and broke the picture up. Automatic is the processor there; VA-API on request
    else if (Qt.platform.os === "linux") o.push(":avcodec-hw=" + (hw === "vaapi" ? "vaapi" : "none"));
    // #144: the preferred audio language (Settings → Audio), like the subtitles' one: libVLC picks the first audio track in
    // one of these languages ("en, nl", or names: "English", "Nederlands"); a file without it plays its own default
    const al = ctl.subs ? ctl.subs.langCodes(Settings.values.audioLang || "").map(c => c.slice(0, 2)) : [];
    if (al.length) o.push(":audio-language=" + al.join(","));
    // #127: streams in several qualities (HLS / DASH, YouTube) never above the chosen height
    const mq = Number(Settings.values.maxQuality) || 0, sq = streamQuality(src);
    // #167: a quality chosen in the badge: the best up to that height, and no lower while the connection allows
    if (sq > 0) o.push(":adaptive-maxheight=" + sq, ":preferred-resolution=" + sq, ":adaptive-logic=highest");
    else if (mq > 0) o.push(":adaptive-maxheight=" + mq, ":preferred-resolution=" + mq);
    // #141: the network buffer (Settings → Playback), in seconds. HLS and DASH streams (.m3u8, .mpd) go through VLC's
    // adaptive-streaming module, which keeps its own buffer (15 s behind a live stream, up to 30 s ahead) and does not
    // follow network-caching: 30 and 60 s stretch that buffer too. (Before the extra options, so those still win.)
    const nb = Number(Settings.values.netBuffer) || 0;
    if (nb > 0) {
      o.push(":network-caching=" + nb * 1000);
      if (nb >= 30) o.push(":adaptive-livedelay=" + nb * 1000, ":adaptive-maxbuffer=" + nb * 2000);
    }
    // Lower Linux default from 1000 ms so 2x switches respond faster; Extra VLC options still overrides.
    if (Qt.platform.os === "linux") o.push(":file-caching=300");
    for (const a of extraArgs()) o.push(":" + a.slice(2));   // #123
    for (const so of (srcOpts[src] || [])) o.push(so);   // #128
    for (const wo of (webOpts[src] || [])) o.push(wo);   // #156
    const x = extra[src];
    if (x) o.push(":input-slave=" + (/^[a-z][a-z0-9+.-]*:\/\//i.test(x) ? x : "file:///" + x.replace(/\\/g, "/").replace(/^\/+/, "")));
    return o;
  }

  // ---------- recording (R): like VLC's Record button, the file's own streams saved unchanged from the next keyframe ----------
  property real recStart: 0
  function toggleRecord() {
    if (player.recording) return stopRecord();
    if (!Store.pro) return ctl.pro("extras");
    if (!ctl.current) return ctl.osd(qsTr("Play something first"));
    const dir = Settings.values.recDir || ctl.library.recordingsDir();
    ctl.library.makeDir(dir);
    if (!player.record(true, dir)) return ctl.osd(qsTr("Recording not possible"));
    recStart = Date.now(); ctl.osd(qsTr("Recording started"));
    if (!player.playing) player.play();
  }
  function stopRecord() {
    if (!player.recording) return;
    player.record(false);
    ctl.osd(qsTr("Recording saved to %1").arg(Settings.values.recDir || ctl.library.recordingsDir()));
  }

  // ---------- DVD menus: in a menu the arrow keys, Enter and clicks work its buttons ----------
  readonly property bool dvdMenu: {
    if (!player || !player.isDvd || player.title < 0) return false;
    const t = player.titles()[player.title];
    return player.title === 0 || !!(t && (t.menu || t.interactive));
  }
  function showDvdMenu() { if (!player.isDvd) return ctl.osd(qsTr("No DVD is playing")); player.dvdMenu(); ctl.osd(qsTr("DVD menu")); }
  function dvdKey(name) {
    const m = { Enter: 0, ArrowUp: 1, ArrowDown: 2, ArrowLeft: 3, ArrowRight: 4 }[name];
    if (!dvdMenu || m === undefined) return false;
    player.navigate(m); return true;
  }
  // a point on the video item → the picture's pixels
  function dvdMouse(item, x, y, click) {
    if (!dvdMenu || !player.frameSize.width) return false;
    return player.dvdMouse(Math.round(x / item.width * player.frameSize.width), Math.round(y / item.height * player.frameSize.height), click) > 0;
  }
}
