// #player: the stage with the floor and the pixel cat (nothing playing), the video, music with its cover on a
// blurred copy of it, the play/pause flash, the spinner and the 2× badge. A click plays/pauses (after a short wait,
// so a double click only goes fullscreen, #32), holding the button plays at 2× (#46), the wheel sets the volume.
import QtQuick
import QtQuick.Window
import QtQuick.Effects
import QtQuick.Shapes
import QtMultimedia
import VLCR

Rectangle {
  id: root
  property var ctl: null
  property alias video: video
  readonly property var it: ctl.current
  readonly property bool audio: !!it && it.type === "audio"
  readonly property bool showVideo: !!it && !audio && ctl.player.videoSize.width > 0 && !Settings.values.audioOnly   // #126: sound only
  readonly property string art: audio ? (it.thumb || "") : ""
  readonly property bool hideCursor: false
  color: showVideo ? "#000000" : Theme.stage
  property alias pixelCat: pixelCat   // testing
  property alias holidayStage: holidayStage
  clip: true

  // ---------- #78: 360° video: drag to look around, the wheel zooms (VLC's own default view: 80°) ----------
  property var force360: null          // the menu's choice for this file (null: the file says it)
  readonly property bool want360: showVideo && (force360 !== null ? force360 : ctl.player.projection === 1)
  readonly property bool on360: want360 && Store.pro   // (#53: Pro)
  onWant360Changed: if (want360 && !Store.pro) ctl.osd(qsTr("360° view is part of Vela Player Pro"))
  property real yaw: 0                 // degrees
  property real pitch: 0
  property real fov: 80
  function reset360() {
    const p = ctl.player.pose || [];
    yaw = p[0] || 0; pitch = p[1] || 0; fov = p[2] > 0 ? Math.max(30, Math.min(120, p[2])) : 80;
  }
  function look360(dx, dy) {           // a drag of dx, dy pixels: the picture follows the mouse
    const k = fov / Math.max(1, height);
    yaw = ((yaw - dx * k) % 360 + 540) % 360 - 180;
    pitch = Math.max(-90, Math.min(90, pitch + dy * k));
  }
  function zoom360(steps) { fov = Math.max(30, Math.min(120, fov - steps * 5)); }
  // #81: sharp upscaling (Video → Filters): a picture smaller than its place on screen is scaled up with Catmull-Rom and
  // sharpened with FSR's RCAS instead of the graphics card's soft bilinear scaling
  readonly property bool upscale: Store.pro && !!(Settings.values.vf || {}).upscale && showVideo && !on360
                                  && video.width * Screen.devicePixelRatio > ctl.player.frameSize.width * 1.05
  readonly property string src: it ? it.src : ""
  onSrcChanged: { force360 = null; reset360(); }   // another file (not the same one with fresh library data)
  Connections { target: root.ctl.player; function onProjectionChanged() { root.reset360(); } }
  onOn360Changed: if (on360 && force360 === null) ctl.osd(qsTr("360° video: drag to look around"))

  Rectangle {   // .floor
    visible: !root.showVideo && !root.abOn && !root.ctl.sb.lyricsOn
    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
    height: parent.height * 0.27; color: Theme.floor
  }
  Item {   // the picture in its real shape (pixel aspect applied), fitted, filled or stretched (Video → Aspect ratio),
            // cropped, zoomed, rotated and mirrored, with the video filters (Video → Filters) on the graphics card
    id: stage
    anchors.fill: parent
    visible: root.showVideo
    clip: true
    readonly property var vf: Settings.values.vf || {}
    // your own crop (Video → Crop), or else the black bars Vela found (#137, Settings → Video)
    readonly property var ownCrop: vf.crop || { t: 0, b: 0, l: 0, r: 0 }
    readonly property bool ownSet: !!(ownCrop.t || ownCrop.b || ownCrop.l || ownCrop.r)
    readonly property var crop: ownSet || !Settings.values.autoCrop ? ownCrop : root.ctl.player.autoCrop
    readonly property size full: root.ctl.player.videoSize
    readonly property real sx: root.ctl.player.frameSize.width > 0 ? full.width / root.ctl.player.frameSize.width : 1   // crop is in the picture's pixels
    readonly property real cw: Math.max(1, full.width - (crop.l + crop.r) * sx)
    readonly property real ch: Math.max(1, full.height - crop.t - crop.b)
    readonly property real ar: full.width > 0 ? cw / ch : 16 / 9
    readonly property string mode: Settings.values.aspect || ""
    readonly property bool wide: width / height > ar
    // the box the visible (cropped) part fills
    readonly property real bw: mode === "stretch" ? width : (wide !== (mode === "fill")) ? height * ar : width
    readonly property real bh: mode === "stretch" ? height : (wide !== (mode === "fill")) ? height : width / ar
    Item {
      id: box
      anchors.centerIn: parent
      width: stage.bw; height: stage.bh
      clip: stage.crop.t || stage.crop.b || stage.crop.l || stage.crop.r
      rotation: stage.vf.rotate || 0
      transform: Scale { origin.x: box.width / 2; origin.y: box.height / 2; xScale: (stage.vf.zoom || 1) * (stage.vf.mirror ? -1 : 1); yScale: stage.vf.zoom || 1 }
      VideoOutput {
        id: video
        fillMode: VideoOutput.Stretch
        width: box.width * (stage.full.width > 0 ? stage.full.width / stage.cw : 1)
        height: box.height * (stage.full.height > 0 ? stage.full.height / stage.ch : 1)
        x: -stage.crop.l * stage.sx * box.width / stage.cw
        y: -stage.crop.t * box.height / stage.ch
        readonly property bool filtered: Store.pro && (stage.vf.brightness !== 100 || stage.vf.contrast !== 100 || stage.vf.saturate !== 100 || !!stage.vf.hue || !!stage.vf.sepia
                                         || !!stage.vf.gray || !!stage.vf.negate || !!stage.vf.posterize || (stage.vf.gamma ?? 1) !== 1 || !!stage.vf.sharpen || !!stage.vf.grain)
        // #154: an HDR video is mapped to an ordinary screen in the same shader (not a Pro feature: the filters stay off then)
        readonly property real hdrMode: root.ctl.player.hdr === "pq" ? 1 : root.ctl.player.hdr === "hlg" ? 2 : 0
        layer.enabled: filtered || hdrMode > 0
        layer.effect: ShaderEffect {
          readonly property real brightness: video.filtered ? ((stage.vf.brightness ?? 100) / 100) : 1
          readonly property real contrast: video.filtered ? ((stage.vf.contrast ?? 100) / 100) : 1
          readonly property real saturate: video.filtered ? ((stage.vf.saturate ?? 100) / 100) : 1
          readonly property real hue: video.filtered ? ((stage.vf.hue || 0) * Math.PI / 180) : 0
          readonly property real sepia: video.filtered ? ((stage.vf.sepia || 0) / 100) : 0
          readonly property real gray: video.filtered ? (stage.vf.gray ? 1 : 0) : 0
          readonly property real negate: video.filtered ? (stage.vf.negate ? 1 : 0) : 0
          readonly property real posterize: video.filtered ? (stage.vf.posterize ? 1 : 0) : 0
          readonly property real gamma: video.filtered ? (stage.vf.gamma ?? 1) : 1
          readonly property real sharpen: video.filtered ? (stage.vf.sharpen || 0) : 0
          readonly property real grain: video.filtered ? (stage.vf.grain || 0) : 0
          property real time: 0
          readonly property size texel: Qt.size(1 / Math.max(1, width), 1 / Math.max(1, height))
          NumberAnimation on time { running: (stage.vf.grain || 0) > 0 && root.ctl.player.playing; from: 0; to: 100; duration: 100000; loops: Animation.Infinite }
          readonly property real hdr: video.hdrMode   // #154
          fragmentShader: "qrc:/shaders/videofx.frag.qsb"
        }
        // DVD menus: the mouse moves the highlight, a click presses the button under it
        MouseArea {
          anchors.fill: parent
          enabled: root.ctl.en.dvdMenu
          hoverEnabled: enabled
          onPositionChanged: m => root.ctl.en.dvdMouse(video, m.x, m.y, false)
          onClicked: m => root.ctl.en.dvdMouse(video, m.x, m.y, true)
        }
      }
    }
    ShaderEffectSource {   // #81: the picture at its own size for the sharp upscaling
      id: srcUp
      sourceItem: root.upscale ? video : null
      hideSource: root.upscale
      visible: false
      textureSize: root.ctl.player.frameSize
    }
    ShaderEffect {
      parent: box
      x: video.x; y: video.y; width: video.width; height: video.height
      visible: root.upscale
      readonly property var source: srcUp
      readonly property size srcSize: root.ctl.player.frameSize
      fragmentShader: "qrc:/shaders/upscale.frag.qsb"
      layer.enabled: visible
      layer.effect: ShaderEffect {
        readonly property size texel: Qt.size(1 / Math.max(1, width * Screen.devicePixelRatio), 1 / Math.max(1, height * Screen.devicePixelRatio))
        readonly property real sharpness: 0.1   // (stops below the strongest)
        fragmentShader: "qrc:/shaders/rcas.frag.qsb"
      }
    }
    ShaderEffectSource {   // #78: the whole picture (at its own size) for the 360° view
      id: src360
      sourceItem: root.on360 ? video : null
      hideSource: root.on360
      visible: false
      wrapMode: ShaderEffectSource.Repeat
      textureSize: Qt.size(Math.min(4096, root.ctl.player.frameSize.width), Math.min(4096, root.ctl.player.frameSize.height))
    }
    ShaderEffect {
      anchors.fill: parent
      visible: root.on360
      readonly property var source: src360
      readonly property real yaw: root.yaw * Math.PI / 180
      readonly property real pitch: root.pitch * Math.PI / 180
      readonly property real fov: root.fov * Math.PI / 180
      readonly property real aspect: width / Math.max(1, height)
      fragmentShader: "qrc:/shaders/view360.frag.qsb"
    }
  }

  Rectangle {   // #143: while picture-in-picture is open, only that window draws the video
    anchors.fill: parent
    visible: root.ctl.pipOpen && root.showVideo
    color: "#000000"
    Column {
      anchors.centerIn: parent; spacing: 14
      T { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Playing in picture-in-picture"); px: 15; color: "#ffffff" }
      Button { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Back to this window"); onClicked: root.ctl.togglePip() }
    }
  }

  Rectangle {   // #rec: REC and the time while recording
    visible: root.ctl.player.recording
    x: 12; y: 12; z: 5
    width: recRow.implicitWidth + 18; height: 24; radius: 12; color: "#bb000000"
    property int secs: 0
    Timer { running: parent.visible; interval: 500; repeat: true; triggeredOnStart: true; onTriggered: parent.secs = Math.floor((Date.now() - root.ctl.en.recStart) / 1000) }
    Row { id: recRow; anchors.centerIn: parent; spacing: 6
      Rectangle { width: 9; height: 9; radius: 5; color: "#e5393a"; anchors.verticalCenter: parent.verticalCenter
        SequentialAnimation on opacity { running: root.ctl.player.recording; loops: Animation.Infinite
          PropertyAction { value: 1 } PauseAnimation { duration: 500 } PropertyAction { value: 0.2 } PauseAnimation { duration: 500 } } }
      T { px: 12; color: "#ffffff"; font.features: { "tnum": 1 }; anchors.verticalCenter: parent.verticalCenter
          text: "REC " + String(Math.floor(parent.parent.secs / 60)).padStart(2, "0") + ":" + String(parent.parent.secs % 60).padStart(2, "0") } }
  }

  // #audioBg (Settings → Interface → Music background, like v2.x): blur = the cover blurred, gradient = two colours
  // of the cover (a dark default without one, also for blur), black; dimmed. "stage" keeps the normal stage.
  readonly property string abMode: Settings.values.audioBg || "blur"
  readonly property bool abOn: audio && abMode !== "stage"
  readonly property var abColors: abOn && abMode === "gradient" && art !== "" ? root.ctl.library.coverColors(art) : []
  Item {
    anchors.fill: parent
    visible: root.abOn
    Shape {   // CSS linear-gradient(135deg, …): the line runs corner to corner through the middle
      id: abGrad
      anchors.fill: parent
      visible: root.abMode !== "black" && !(root.abMode === "blur" && root.art !== "")
      readonly property real d: (width + height) / 4
      ShapePath {
        strokeWidth: -1
        fillGradient: LinearGradient {
          x1: abGrad.width / 2 - abGrad.d; y1: abGrad.height / 2 - abGrad.d; x2: abGrad.width / 2 + abGrad.d; y2: abGrad.height / 2 + abGrad.d
          GradientStop { position: 0; color: root.abColors.length ? root.abColors[0] : "#3a3a46" }
          GradientStop { position: 1; color: root.abColors.length ? root.abColors[1] : "#121214" }
        }
        PathRectangle { width: abGrad.width; height: abGrad.height }
      }
    }
    Image { id: abArt; anchors.fill: parent; source: root.abMode === "blur" ? root.art : ""; fillMode: Image.PreserveAspectCrop; visible: false; sourceSize.width: 320 }
    MultiEffect { anchors.fill: parent; autoPaddingEnabled: false; source: abArt; blurEnabled: true; blur: 1; blurMax: 64; saturation: 0.3; visible: root.abMode === "blur" && root.art !== "" }
    Rectangle { anchors.fill: parent; color: "#000000"; opacity: root.abMode === "black" ? 1 : (Settings.values.audioBgDim ?? 65) / 100 }
  }
  Item {   // #idle: the music's cover, or the pixel cat
    anchors.fill: parent
    visible: !root.showVideo && !root.ctl.sb.lyricsOn
    Rectangle {   // .np-cover
      visible: root.audio && root.art !== ""
      anchors.centerIn: parent
      width: Math.min(parent.width, parent.height) * (Settings.values.coverSize || 40) / 100; height: width; radius: 8; clip: true
      color: "transparent"
      // #83: decoded at the size it is shown (the screen's pixels), from the cover in its own size
      Image { anchors.fill: parent; source: root.visible && root.audio ? root.art : ""; fillMode: Image.PreserveAspectCrop; asynchronous: true
              sourceSize.width: Math.min(4096, Math.ceil(width * Screen.devicePixelRatio)) }
    }
    HolidayStage {   // around the cat on a holiday, while nothing plays
      id: holidayStage
      anchors.fill: parent
      hatTop: pixelCat.y + pixelCat.hatTop
      active: visible && !root.it && Window.visibility !== Window.Hidden && Window.visibility !== Window.Minimized
    }
    PixelCat {
      id: pixelCat
      visible: !(root.audio && root.art !== "")
      clickable: true
      volume: root.ctl.pb.volume; muted: root.ctl.player.muted
      width: Math.min(parent.width * 0.32, 260)
      anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.verticalCenter; verticalCenterOffset: -height * 0.06 + low }
      // #168: lower when the greeting needs the room, as far as there is room below it
      readonly property real low: !hat ? 0 : Math.max(0, Math.min(holidayStage.need - ((parent.height - height) / 2 - height * 0.06 + hatTop), parent.height / 2 - height * 0.44 - 8))
    }
  }

  function mouseAction(a) {
    if (a === "fullscreen") root.ctl.toggleFs();
    else if (a === "play") root.ctl.pb.togglePlay();
    else if (a === "stop") root.ctl.pb.stop();
    else if (a === "mute") root.ctl.player.muted = !root.ctl.player.muted;
    else if (a === "quit") root.ctl.quit();
  }
  // clicks on the picture (not on the cat): play/pause, double click fullscreen, hold for 2×, wheel volume
  MouseArea {
    id: area
    enabled: !root.ctl.phone   // (a phone: PhoneControls takes the taps and swipes)
    anchors.fill: parent
    z: -1
    acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
    hoverEnabled: true
    cursorShape: root.ctl.cursorHidden ? Qt.BlankCursor : root.on360 ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.ArrowCursor
    property bool skipClick: false
    property point last
    property bool dragged: false
    onPressed: m => {
      // #98: a click on the video with the quick settings open only closes them (no pause)
      if (root.ctl.quick.open) { root.ctl.quick.open = false; skipClick = true; return; }
      // #168: the same for the click that closed a menu or the speed popup, and with the queue over the video
      if (m.button !== Qt.RightButton && Date.now() - root.ctl.popupClosed < 80) { skipClick = true; return; }
      if (m.button === Qt.LeftButton && root.ctl.queuePanel.open && !root.ctl.fsMode && !Settings.values.queueBeside) { root.ctl.toggleQueue(); skipClick = true; return; }
      last = Qt.point(m.x, m.y); dragged = false; if (m.button === Qt.LeftButton) hold.restart();
    }
    onPositionChanged: m => {   // #78: dragging a 360° video looks around (and is no click or 2× hold)
      if (!root.on360 || !(m.buttons & Qt.LeftButton)) return;
      const dx = m.x - last.x, dy = m.y - last.y;
      if (!dragged && Math.abs(dx) + Math.abs(dy) < 4) return;
      if (!dragged) { dragged = true; hold.stop(); skipClick = true; }
      root.look360(dx, dy); last = Qt.point(m.x, m.y);
    }
    onReleased: { hold.stop(); if (root.ctl.pb.fast && root.ctl.pb.fastKey === 0) root.ctl.pb.fastEnd(); }
    onCanceled: { hold.stop(); if (root.ctl.pb.fast && root.ctl.pb.fastKey === 0) root.ctl.pb.fastEnd(); }
    onClicked: m => {
      if (skipClick) { skipClick = false; return; }
      // #124: what the right and middle button do (Settings → Controls → Mouse)
      if (m.button === Qt.RightButton) {
        const r = Settings.values.rightClick || "menu";
        if (r === "menu") { const p = mapToItem(null, m.x, m.y); root.ctl.menu(root.ctl.playerMenu(), p.x, p.y); } else root.mouseAction(r);
        return;
      }
      if (m.button === Qt.MiddleButton) return root.mouseAction(Settings.values.middleClick || "none");
      if (root.ctl.en.dvdMenu) return;            // the menu's buttons take the clicks
      if ((Settings.values.leftClick || "play") === "none") return;
      click.restart();
    }
    onDoubleClicked: { click.stop(); if ((Settings.values.dblclick || "fullscreen") === "fullscreen") root.ctl.toggleFs(); else root.ctl.pb.togglePlay(); }
    onWheel: w => {
      if (root.on360) return root.zoom360(w.angleDelta.y / 120);   // #78: zoom in and out of a 360° video
      const mode = Settings.values.wheel || "volume";
      if (mode === "volume") { root.ctl.player.muted = false; root.ctl.pb.setVol(root.ctl.pb.volume + (w.angleDelta.y > 0 ? 0.05 : -0.05)); root.ctl.pb.volOsd(); }
      else if (mode === "seek") root.ctl.pb.seekTo(root.ctl.pb.curTime() + (w.angleDelta.y > 0 ? 5 : -5));
    }
    Timer { id: click; interval: 230; onTriggered: root.ctl.pb.togglePlay() }
    // Slightly shorter than 450 ms so mouse hold feels snappier without catching slow clicks.
    Timer { id: hold; interval: 300; onTriggered: { root.ctl.pb.fastStart(0); if (root.ctl.pb.fast) area.skipClick = true; } }
  }

  LyricsView { ctl: root.ctl; anchors.fill: parent }
  SubtitleView { ctl: root.ctl; anchors.fill: parent; visible: !root.ctl.sb.lyricsOn; text: root.ctl.sb.now }

  Item {   // #bigplay: the play/pause flash (a phone: PhoneControls has its own button there)
    visible: !root.ctl.phone
    anchors.centerIn: parent
    width: 64; height: 64
    Rectangle {
      id: big
      anchors.fill: parent; radius: 32; color: "#aa000000"
      opacity: 0; scale: 0.8
      property bool paused: false
      Icon { anchors.centerIn: parent; width: 26; height: 26; name: big.paused ? "pause_fill" : "play_fill"; filled: true; color: "#ffffff" }
      states: State { name: "flash"; PropertyChanges { target: big; opacity: 1; scale: 1 } }
      transitions: Transition { NumberAnimation { properties: "opacity,scale"; duration: 250 } }
      Timer { id: flashT; interval: 350; onTriggered: big.state = "" }
    }
  }
  function flash(playing) { big.paused = !playing; big.state = "flash"; flashT.restart(); }

  Rectangle {   // #spinner
    id: spinner
    visible: (root.ctl.player.loading || root.ctl.player.stalled) && !!root.it   // (#163: also a stream that waits for data)
    anchors.centerIn: parent
    width: 44; height: 44; radius: 22; color: "transparent"; border.width: 3; border.color: "#22ffffff"
    Canvas {
      anchors.fill: parent
      onPaint: { const g = getContext("2d"); g.reset(); g.lineWidth = 3; g.strokeStyle = Theme.accent; g.beginPath(); g.arc(22, 22, 20.5, -Math.PI / 2, 0); g.stroke(); }
    }
    RotationAnimation on rotation { from: 0; to: 360; duration: 800; loops: Animation.Infinite; running: spinner.visible }
  }

  Rectangle {   // #fastBadge: 2× while held
    anchors.horizontalCenter: parent.horizontalCenter
    y: root.ctl.pb.fast ? 18 : 12; opacity: root.ctl.pb.fast ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 150 } }
    Behavior on y { NumberAnimation { duration: 150 } }
    width: fr.implicitWidth + 28; height: 32; radius: 16; color: "#aa000000"
    Row { id: fr; anchors.centerIn: parent; spacing: 6
      T { text: Math.max(2, root.ctl.pb.speed) + "×"; color: "#ffffff"; px: 15; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
      Icon { width: 18; height: 18; name: "fast"; filled: true; color: "#ffffff"; anchors.verticalCenter: parent.verticalCenter } }
  }
  T { anchors.centerIn: parent; anchors.verticalCenterOffset: 60; visible: root.ctl.player.error !== "" && !!root.it; text: root.it && root.it.channel ? qsTr("This channel can't be played now") : root.ctl.player.error; color: "#ffffff" }
}
