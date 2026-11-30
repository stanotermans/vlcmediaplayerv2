// #140 (smooth motion, prototype): in-between frames on the graphics card, so a 24 fps film moves as smoothly as the
// screen refreshes (60, 120, 144 Hz). The last two frames are kept; when a new one comes the motion between them is
// searched (mi_search: wide on a 1/32 copy, then finer on a 1/8 copy; mi_median: smoothed), and on every refresh of
// the screen the frame for that moment is made from both (mi_blend). The picture is one frame behind, like SVP.
// When the screen cannot stay well ahead of the video (a slow graphics card, software drawing, or a video as fast
// as the screen), it turns itself off for that video: in-between frames would only make it worse there.
import QtQuick
import QtMultimedia
import VLCR

Item {
  id: mi
  property Item source: null           // the VideoOutput
  property size frameSize: Qt.size(0, 0)
  property bool on: false
  property real forceT: -1             // testing: hold the moment (0…1)
  property real showVectors: 0         // testing: the vectors as colours
  property real thresh: 0.25
  property real cutLimit: 0.12           // the average cost (a colour difference 0…1 per channel) of a scene change
  // the search: a wide one on a 1/coarseDiv copy (±coarseRange of its pixels), refined on a 1/fineDiv copy
  // (4K: one step coarser, so the work stays the same as for 1080p)
  property int fineDiv: fw > 2600 ? 16 : 8
  property int coarseDiv: fineDiv * 4
  property int coarseRange: 4
  property bool hold: false            // testing: keep the two frames (the video plays on)
  property real heldTime: 0            // testing: the player's time when held
  // the moment between the two frames, the time between frames (ms), and what it measured
  property real t: 1
  property real interval: 41.7
  property real lastAt: 0
  property bool flip: false            // false: capA has the newest frame
  property int frames: 0               // frames that came in
  property int drawn: 0                // frames the screen drew
  readonly property real fw: Math.max(16, frameSize.width)
  readonly property real fh: Math.max(16, frameSize.height)

  function newFrame() {
    if (!on || hold) return;
    if (player) heldTime = player.time;
    const now = Date.now();
    const d = now - lastAt;
    if (lastAt && d > 5 && d < 250) interval = interval * 0.9 + d * 0.1;
    lastAt = now;
    flip = !flip;
    (flip ? capB : capA).scheduleUpdate();
    frames++;
  }
  property var player: null            // the VlcPlayer (frameShown: each new frame once)
  Connections { target: mi.on ? mi.player : null; function onFrameShown() { mi.newFrame(); } }
  FrameAnimation {
    running: mi.on
    onTriggered: { mi.drawn++; mi.t = mi.forceT >= 0 ? mi.forceT : Math.max(0, Math.min(1, (Date.now() - mi.lastAt) / mi.interval)); }
  }

  // too slow: each second the screen must draw at least 1.3 times as many frames as came in, else after 2 seconds off
  // (what the video should have plays a role too: a stalled picture lets fewer frames in)
  property bool tooSlow: false
  property int checkFrames: 0
  property int checkDrawn: 0
  property int slowSeconds: 0
  onOnChanged: { checkFrames = frames; checkDrawn = drawn; slowSeconds = 0; }
  Timer {
    interval: 1000; repeat: true; running: mi.on && !!mi.player && mi.player.playing && !mi.hold
    onTriggered: {
      const f = mi.frames - mi.checkFrames, d = mi.drawn - mi.checkDrawn;
      mi.checkFrames = mi.frames; mi.checkDrawn = mi.drawn;
      // (at least 24 a second: when the drawing chokes, fewer video frames come in too, so those alone don't tell)
      if (d < Math.max(f, 24) * 1.3) { if (++mi.slowSeconds >= 2) mi.tooSlow = true; } else mi.slowSeconds = 0;
    }
  }

  // the last two frames (with mipmaps: the search reads the small copies from them)
  ShaderEffectSource { id: capA; sourceItem: mi.on ? mi.source : null; hideSource: mi.on; live: false; visible: false; mipmap: true; textureSize: mi.frameSize }
  ShaderEffectSource { id: capB; sourceItem: mi.on ? mi.source : null; hideSource: mi.on; live: false; visible: false; mipmap: true; textureSize: mi.frameSize }
  readonly property var curTex: flip ? capB : capA
  readonly property var prevTex: flip ? capA : capB

  // the passes, drawn off screen into float textures
  Item {
    visible: mi.on; width: 1; height: 1   // (in the scene so they render; their sources hide them)
    ShaderEffect {
      id: coarse
      width: Math.ceil(mi.fw / mi.coarseDiv); height: Math.ceil(mi.fh / mi.coarseDiv)
      readonly property var prev: mi.prevTex
      readonly property var cur: mi.curTex
      readonly property var prior: mi.prevTex   // (not used: usePrior 0)
      readonly property real lod: Math.log2(mi.coarseDiv)
      readonly property size step: Qt.size(1 / width, 1 / height)
      readonly property size priorStep: step
      readonly property real range: mi.coarseRange
      readonly property real usePrior: 0
      readonly property real bias: 0.06
      fragmentShader: "qrc:/shaders/mi_search.frag.qsb"
    }
    ShaderEffectSource { id: coarseTex; sourceItem: mi.on ? coarse : null; hideSource: true; format: ShaderEffectSource.RGBA16F; textureSize: Qt.size(coarse.width, coarse.height); smooth: true; mipmap: true; visible: false }   // (mipmaps: the average cost, for scene changes)
    ShaderEffect {
      id: fine
      width: Math.ceil(mi.fw / mi.fineDiv); height: Math.ceil(mi.fh / mi.fineDiv)
      readonly property var prev: mi.prevTex
      readonly property var cur: mi.curTex
      readonly property var prior: coarseTex
      readonly property real lod: Math.log2(mi.fineDiv)
      readonly property size step: Qt.size(1 / width, 1 / height)
      readonly property size priorStep: Qt.size(1 / coarse.width, 1 / coarse.height)
      readonly property real range: 2
      readonly property real usePrior: 1
      readonly property real bias: 0.03
      fragmentShader: "qrc:/shaders/mi_search.frag.qsb"
    }
    ShaderEffectSource { id: fineTex; sourceItem: mi.on ? fine : null; hideSource: true; format: ShaderEffectSource.RGBA16F; textureSize: Qt.size(fine.width, fine.height); smooth: false; visible: false }
    ShaderEffect {
      id: median
      width: fine.width; height: fine.height
      readonly property var mv: fineTex
      readonly property size step: Qt.size(1 / width, 1 / height)
      fragmentShader: "qrc:/shaders/mi_median.frag.qsb"
    }
    ShaderEffectSource { id: medTex; sourceItem: mi.on ? median : null; hideSource: true; format: ShaderEffectSource.RGBA16F; textureSize: Qt.size(median.width, median.height); smooth: true; visible: false }
  }
  // what the screen shows
  ShaderEffect {
    id: out
    anchors.fill: parent
    visible: mi.on
    readonly property var prev: mi.prevTex
    readonly property var cur: mi.curTex
    readonly property var mv: medTex
    readonly property real t: mi.t
    readonly property real thresh: mi.thresh
    readonly property real show: mi.showVectors
    readonly property var costs: coarseTex
    readonly property real cutLimit: mi.cutLimit
    fragmentShader: "qrc:/shaders/mi_blend.frag.qsb"
  }
  // testing: the in-between frame at its own size
  function grab(path) { out.grabToImage(r => r.saveToFile(path), Qt.size(fw, fh)); }
}
