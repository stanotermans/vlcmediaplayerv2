// #controls: previous, play/pause, next, time, the timeline, length, mute, volume (bar, or a cone like classic VLC),
// audio, subtitles, settings and library/player. Buttons switched off in Settings → Interface → Player controls
// hide (#10); their keys keep working.
import QtQuick
import QtQuick.Shapes
import VLCR

Rectangle {
  id: root
  property alias nextButton: nextB   // (testing)
  property alias seekBar: seek       // (testing)
  property alias speedButton: speedB // (testing)
  property var ctl: null
  readonly property var pb: ctl.pb
  readonly property var player: ctl.player
  readonly property var c: Settings.values.ctl || {}
  readonly property bool compact: ctl.compact
  // #168: in a small window the timeline keeps at least 120 px: first the speed button goes, then the quality, then the
  // volume bar (its button stays, and so do their keys)
  readonly property int squeeze: fits.n
  readonly property int roomy: fits.w     // #167: the width where all of them fit
  readonly property var fits: {
    if (compact) return { n: 0, w: 0 };
    const w = (k, px) => c[k] !== false ? px : 0, few = w("volume", 96), speedW = w("speed", 50), qualW = quality.wanted ? quality.width + 6 : 0;
    let room = width - 26 - w("prevnext", 72) - w("play", 52) - w("time", 152) - w("volume", 36) - few - speedW - qualW
               - (c.audio !== false || c.subs !== false ? 7 : 0) - ["audio", "subs", "settings", "queue", "library"].reduce((n, k) => n + w(k, 36), 0);
    let n = 0; const all = Math.ceil(width - room + 120);
    for (const x of [speedW, qualW, few]) { if (room >= 120) break; room += x; n++; }
    return { n: n, w: all };
  }
  height: compact ? 60 : 52; color: Theme.bg
  Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: 1; color: Theme.edge }
  Row {
    id: leftCtl
    anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
    spacing: 6
    // #152: the buttons beside play skip seconds instead of files (Settings → Interface → Player controls)
    // (#155: "Skip" with any number of seconds)
    readonly property int skip: Settings.values.skipMode === "skip" ? Math.max(1, Math.min(3600, Math.round(Number(Settings.values.skipSecs) || 10))) : 0
    IconButton { html: parent.skip ? "replay" : "prevBtn";   // (#155: the circular arrows are in the html icons)
                 visible: root.c.prevnext !== false
                 tip: parent.skip ? qsTr("Back %1 s").arg(parent.skip) : qsTr("Previous (P)")
                 onClicked: parent.skip ? root.pb.jumpBy(-parent.skip, "−" + parent.skip + " s") : root.pb.prev() }
    Rectangle {   // #playBtn: 46×26, accent, rounded 5
      visible: root.c.play !== false
      width: root.compact ? 56 : 46; height: root.compact ? 36 : 26; radius: root.compact ? 8 : 5; anchors.verticalCenter: parent.verticalCenter
      color: pa.containsMouse ? Theme.accent2 : Theme.accent
      Accessible.role: Accessible.Button; Accessible.name: root.player.playing ? qsTr("Pause (Space)") : qsTr("Play (Space)")
      Icon { anchors.centerIn: parent; width: 14; height: 14; name: root.player.playing ? "pause_fill" : "play_fill"; filled: true; color: Theme.accentText }
      Tip { text: root.player.playing ? qsTr("Pause (Space)") : qsTr("Play (Space)"); show: pa.containsMouse }   // #168
      MouseArea { id: pa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.pb.togglePlay() }
    }
    IconButton { id: nextB; html: parent.skip ? "forward" : "nextBtn";
                 visible: root.c.prevnext !== false
                 tip: parent.skip ? qsTr("Forward %1 s").arg(parent.skip) : qsTr("Next (N)")
                 onClicked: parent.skip ? root.pb.jumpBy(parent.skip, "+" + parent.skip + " s") : root.pb.step(1) }
    T { visible: root.c.time !== false && !root.compact; width: 70; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter
        text: root.pb.fmt(root.pb.barTime()); color: Theme.muted; px: 12; font.features: { "tnum": 1 } }
  }
  Row {
    id: rightCtl
    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
    spacing: 6
    T {   // (#168: right beside the timeline, like the time on its left) #69: a click switches between the length and the time left ("-00:53"), like VLC; the choice is kept
      visible: root.c.time !== false; width: root.compact ? 56 : 70; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter
      text: Settings.values.showRemaining ? "-" + root.pb.fmt(Math.max(0, root.pb.curDur() - root.pb.barTime())) : root.pb.fmt(root.pb.curDur())
      color: tm.containsMouse ? Theme.text : Theme.muted; px: 12; font.features: { "tnum": 1 }
      MouseArea { id: tm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                  onClicked: Settings.set("showRemaining", !Settings.values.showRemaining) }
    }
    Rectangle {   // #127: the picture's quality ("480p SD", "1080p Full HD"), live: an HLS stream that changes quality updates it
      id: quality
      objectName: "qualityBadge"
      readonly property size sz: root.player.videoSize
      readonly property string label: root.pb.qualityLabel(sz)
      readonly property bool wanted: root.c.quality !== false && !root.compact && label !== "" && !Settings.values.audioOnly
      visible: wanted && root.squeeze < 2
      width: ql.implicitWidth + 12; height: 18; radius: 4; anchors.verticalCenter: parent.verticalCenter
      color: "transparent"; border.width: 1; border.color: qa.containsMouse ? Theme.muted : Theme.line
      Accessible.role: Accessible.StaticText; Accessible.name: qsTr("Video quality %1").arg(label)
      T { id: ql; anchors.centerIn: parent; text: quality.label; color: qa.containsMouse ? Theme.text : Theme.muted; px: 11; font.features: { "tnum": 1 } }
      MouseArea { id: qa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                  onClicked: quality.openMenu() }
      Tip { text: quality.choosable ? qsTr("Quality") : qsTr("Video: %1 × %2").arg(quality.sz.width).arg(quality.sz.height); show: qa.containsMouse }
      // #167: a stream's quality: Auto, or one of those its playlist offers (a link through yt-dlp: the usual heights). A file: its size.
      readonly property var cur: root.ctl.current
      readonly property bool web: !!cur && root.pb.webLink(cur)
      readonly property bool choosable: !!cur && cur.remote && (web || /^https?:\/\/[^?#]*\.m3u8/i.test(cur.src))
      property var menuNow: null                       // (testing: the menu that is open)
      function openMenu() {
        if (!choosable) return root.ctl.osd(qsTr("Video: %1 × %2").arg(sz.width).arg(sz.height));
        const src = cur.src, p = quality.mapToItem(null, 0, 0);
        root.ctl.en.readQualities(src, hs => {
          if (!root.ctl.current || root.ctl.current.src !== src) return;
          if (web && !hs.length) hs = [2160, 1440, 1080, 720, 480, 360];
          if (!hs.length) return root.ctl.osd(qsTr("This stream has one quality: %1 × %2").arg(sz.width).arg(sz.height));
          const now = root.ctl.en.streamQuality(src);
          const items = [{ header: qsTr("Quality") },
                         { label: qsTr("Auto"), checked: !now, action: () => root.ctl.en.setStreamQuality(src, 0) }]
                        .concat(hs.map(h => ({ label: h >= 2160 ? "4K (" + h + "p)" : h + "p", checked: now === h,
                                               action: () => { root.ctl.en.setStreamQuality(src, h); root.ctl.osd(qsTr("Quality: %1").arg(h + "p")); } })));
          menuNow = root.ctl.menu(items, p.x - 40, p.y - 12 - 34 * items.length);
        });
      }
    }
    IconButton { visible: root.c.volume !== false && !root.compact; tip: root.player.muted ? qsTr("Unmute (M)") : qsTr("Mute (M)"); onClicked: root.pb.toggleMute()
                 name: root.player.muted || root.pb.volume === 0 ? "vol_mute" : root.pb.volume > 0.5 ? "vol_high" : "vol_low" }
    Item {   // #vol: 90×18 bar, or a 24px cone
      id: vol
      visible: root.c.volume !== false && !root.compact && root.squeeze < 3
      readonly property bool cone: Settings.values.volShape === "cone"
      width: 90; height: cone ? 24 : 18; anchors.verticalCenter: parent.verticalCenter
      Rectangle { visible: !vol.cone; anchors.fill: parent; radius: 4; color: Theme.track; clip: true
        Rectangle { width: parent.width * root.pb.volume; height: parent.height; radius: 4; opacity: root.player.muted ? 0.35 : 1
          gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: Theme.vol1 } GradientStop { position: 1; color: Theme.vol2 } } } }
      Shape {   // the cone: narrow on the left, full height on the right
        visible: vol.cone; anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath { strokeWidth: -1; fillColor: Theme.track
          PathPolyline { path: [Qt.point(0, 24 * 0.38), Qt.point(90, 0), Qt.point(90, 24), Qt.point(0, 24 * 0.62), Qt.point(0, 24 * 0.38)] } }
      }
      Item { visible: vol.cone; width: parent.width * root.pb.volume; height: parent.height; clip: true; opacity: root.player.muted ? 0.35 : 1
        Shape { width: 90; height: 24; preferredRendererType: Shape.CurveRenderer
          ShapePath { strokeWidth: -1
            fillGradient: LinearGradient { x1: 0; x2: 90; GradientStop { position: 0; color: Theme.vol1 } GradientStop { position: 1; color: Theme.vol2 } }
            PathPolyline { path: [Qt.point(0, 24 * 0.38), Qt.point(90, 0), Qt.point(90, 24), Qt.point(0, 24 * 0.62), Qt.point(0, 24 * 0.38)] } } } }
      MouseArea {
        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
        function at(x) { return Math.min(1, Math.max(0, x / width)); }
        onPressed: m => { root.player.muted = false; root.pb.setVol(at(m.x)); }
        onPositionChanged: m => { if (pressed) root.pb.setVol(at(m.x)); }
        onReleased: root.pb.volOsd()
        onWheel: w => { root.player.muted = false; root.pb.setVol(root.pb.volume + (w.angleDelta.y > 0 ? 0.05 : -0.05)); root.pb.volOsd(); }
      }
    }
    Rectangle {   // #168: the playback speed. The wheel changes it by 0.1, a middle (or right) click sets 1×, a click opens the choices
      id: speedB
      objectName: "speedButton"
      property var popup: null                         // (testing: the choices that are open)
      visible: root.c.speed !== false && !root.compact && root.squeeze < 1
      width: 44; height: 30; radius: Theme.radius; color: sa.containsMouse ? Theme.panel2 : "transparent"; anchors.verticalCenter: parent.verticalCenter
      activeFocusOnTab: true
      Accessible.role: Accessible.Button; Accessible.name: qsTr("Speed") + " " + spd.text
      Keys.onPressed: e => { if (e.key === Qt.Key_Return || e.key === Qt.Key_Space) { choose(); e.accepted = true; } }
      T { id: spd; anchors.centerIn: parent; text: +root.pb.speed.toFixed(2) + "×"; px: 12; font.weight: Font.DemiBold; font.features: { "tnum": 1 }
          color: root.pb.speed !== 1 ? Theme.accent : sa.containsMouse ? Theme.text : Theme.muted }
      function wheel(d) { sa.acc += d; while (Math.abs(sa.acc) >= 120) { const s = sa.acc > 0 ? 1 : -1; sa.acc -= s * 120; root.pb.stepSpeed(s); } }
      function choose() {
        if (popup) return popup.close();
        if (Date.now() - closedAt < 200) return;       // (the click that closed it)
        const over = root.ctl.contentItem, p = speedB.mapToItem(null, 0, 0);
        const m = Qt.createComponent("SpeedPopup.qml").createObject(over, { pb: root.pb });
        popup = m; root.ctl.dialogs++;
        m.closed.connect(() => { root.ctl.dialogs--; speedB.closedAt = root.ctl.popupClosed = Date.now(); speedB.popup = null; m.destroy(); });
        m.open();
        m.x = Math.max(6, Math.min(over.width - m.width - 6, p.x + speedB.width / 2 - m.width / 2)); m.y = Math.max(6, p.y - m.height - 10);
      }
      property real closedAt: 0
      MouseArea { id: sa; property real acc: 0
                  anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                  onClicked: m => m.button === Qt.LeftButton ? speedB.choose() : root.pb.setSpeed(1)
                  onWheel: w => { speedB.wheel(w.angleDelta.y); w.accepted = true; } }
      Tip { text: qsTr("Speed (scroll to change, middle click for 1×)"); show: sa.containsMouse && !speedB.popup }
      Rectangle { anchors.fill: parent; anchors.margins: -2; radius: parent.radius + 2; color: "transparent"; border.width: 2; border.color: Theme.accent; visible: speedB.activeFocus }
    }
    Rectangle { visible: (root.c.audio !== false || root.c.subs !== false) && !root.compact; width: 1; height: 18; color: Theme.line; anchors.verticalCenter: parent.verticalCenter }
    IconButton { html: "eqBtn"; visible: root.c.audio !== false && !root.compact; tip: qsTr("Audio"); onClicked: root.ctl.quick.toggle("audio") }
    IconButton { id: subBtn; html: "subBtn"; visible: root.c.subs !== false && !root.compact; tip: qsTr("Subtitles")
                 onClicked: root.ctl.quick.toggle("subs") }
    IconButton { html: "setBtn"; visible: root.c.settings !== false; tip: qsTr("Settings"); onClicked: root.ctl.quick.toggle() }
    IconButton { name: "queueBtn"; visible: root.c.queue !== false && !root.compact; on: root.ctl.queueShown && root.ctl.inPlayer; tip: qsTr("Queue (Q)"); onClicked: { if (!root.ctl.inPlayer) root.ctl.toggleLibrary(); root.ctl.toggleQueue(); } }
    IconButton { html: "listBtn"; visible: root.c.library !== false; tip: qsTr("Library / player (L)"); onClicked: root.ctl.toggleLibrary() }
  }
  function testHover(f) { seek.testHover(f); }
  SeekBar {
    id: seek
    ctl: root.ctl
    anchors { left: leftCtl.right; right: rightCtl.left; leftMargin: 6; rightMargin: 6; verticalCenter: parent.verticalCenter }
  }
}
