// Picture-in-picture: the video in a small window that stays on top of other windows (v2.x used Chromium's PiP).
// It opens in the bottom-right corner of the screen (or where you left it), drag it anywhere, resize it at any edge or
// corner; on hover: back to the app (top left), close (top right), and at the bottom the timeline, skip back and
// forward, play/pause, the time, mute and full screen, as far as they fit (#143). I, Space and Esc work in it too.
import QtQuick
import QtQuick.Window
import QtMultimedia
import VLCR

Window {
  id: pip
  property var ctl: null
  property alias video: video
  width: 400; height: 225
  minimumWidth: 200; minimumHeight: 112
  flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
  // #143: a window of its own, not owned by the main one: Windows hides owned windows when their owner is minimised,
  // and the point of picture-in-picture is to keep watching with the main window out of the way
  transientParent: null
  color: "#000000"
  title: ctl.current && Settings.values.titleName !== false ? ctl.current.name : "Vela Player"

  // #143: where it opens: where it was last (if that is still on a screen), else the bottom-right corner of the screen
  // the main window is on, a little away from the edges. In the shape of the video, whole on the screen: see shapeTo
  function place() {
    const scr = ctl.screen || Screen, saved = Settings.values.pipRect;
    const onScreen = r => Qt.application.screens.some(s => r.x + 40 < s.virtualX + s.width && r.x + r.w - 40 > s.virtualX && r.y >= s.virtualY - 8 && r.y + 40 < s.virtualY + s.height);
    if (saved && saved.w >= minimumWidth && onScreen(saved)) { area_ = saved.a || saved.w * saved.h; return shapeTo(Qt.rect(saved.x, saved.y, saved.w, saved.h)); }
    area_ = 400 * 225;
    shapeTo(Qt.rect(scr.virtualX + scr.width - 400 - 24, scr.virtualY + scr.height - 225 - 24 - 48, 400, 225));   // (48: room for the taskbar)
  }
  function remember() { if (visible) Settings.set("pipRect", { x: x, y: y, w: width, h: height, a: area_ }); }
  // #143: the window r in the shape of the video. It stays in its corner (the edges nearest to those of the screen don't
  // move), as large as before in area, so a tall video is not a tower as wide as a wide one, and all of it on the screen.
  // The area is the one you chose, not what a shape came to: going back to a wide video gives the same window again
  property real area_: 400 * 225
  function shapeTo(r) {
    const v = ctl.player.videoSize, a = v.width > 0 && v.height > 0 ? v.width / v.height : 16 / 9;   // (aspect may not have followed yet)
    const cx = r.x + r.width / 2, cy = r.y + r.height / 2, all = Array.from(Qt.application.screens);
    const off = s => Math.max(s.virtualX - cx, cx - s.virtualX - s.width, 0) + Math.max(s.virtualY - cy, cy - s.virtualY - s.height, 0);
    const s = all.reduce((b, t) => off(t) < off(b) ? t : b, all[0]);   // (the screen its middle is on, or the nearest)
    let w = Math.max(Math.sqrt(area_ * a), minimumWidth, minimumHeight * a);
    w = Math.min(w, s.width - 16, (s.height - 16) * a);
    const h = Math.max(minimumHeight, Math.round(w / a)); w = Math.max(minimumWidth, Math.round(w));
    let nx = cx > s.virtualX + s.width / 2 ? r.x + r.width - w : r.x, ny = cy > s.virtualY + s.height / 2 ? r.y + r.height - h : r.y;
    nx = Math.max(s.virtualX, Math.min(nx, s.virtualX + s.width - w)); ny = Math.max(s.virtualY, Math.min(ny, s.virtualY + s.height - h));
    fitting = true; System.setGeometry(pip, Math.round(nx), Math.round(ny), w, h); fitted = Qt.size(w, h); fitting = false;
  }
  onClosing: remember()

  VideoOutput { id: video; anchors.fill: parent; fillMode: VideoOutput.Stretch }   // the window keeps the picture's shape
  Item {   // (#143: the keys while this window has the focus)
    anchors.fill: parent; focus: true
    Keys.onPressed: e => {
      // (the keys as you set them: with another key for picture-in-picture, only I closed it. Only what makes sense in
      // this window: playing, seeking and the sound)
      const name = pip.ctl.keyName(e.key, e.modifiers, e.text), act = pip.ctl.pb.keyMap[name] || "";
      if (act === "pip" || e.key === Qt.Key_Escape) { e.accepted = true; pip.ctl.togglePip(); }
      else if (/^(play|seek|vol|mute|next|prev)/.test(act)) { e.accepted = true; pip.ctl.pb.runAction(act, /^Media/.test(name)); }
    }
  }
  MouseArea {
    id: area
    anchors.fill: parent; hoverEnabled: true
    onPressed: pip.startSystemMove()
    onDoubleClicked: { pip.close(); pip.ctl.raiseMain(); }
  }
  // #143: the controls, on a shade at the top and the bottom so they show on any picture. A smaller window drops the time
  // first, then the timeline, then the skip buttons; what is left always fits.
  Item {
    id: ui
    anchors.fill: parent
    readonly property var pb: pip.ctl.pb
    readonly property var player: pip.ctl.player
    readonly property real dur: pb.curDur()
    readonly property bool tall: height > width   // (a tall video: narrow, but with room above each other)
    readonly property bool line: dur > 0 && (width >= 300 || tall) && height >= 150
    readonly property bool time: line && width >= 380
    readonly property bool skips: dur > 0 && (width >= 240 || tall)
    readonly property int secs: Number(Settings.values.jump) || 10
    opacity: hov.hovered || seek.dragging || pip.showUi ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 150 } }
    HoverHandler { id: hov }
    Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: Math.min(64, parent.height / 2)
                gradient: Gradient { GradientStop { position: 0; color: "#b0000000" } GradientStop { position: 1; color: "#00000000" } } }
    Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: Math.min(ui.line ? 104 : 72, parent.height / 2)
                gradient: Gradient { GradientStop { position: 0; color: "#00000000" } GradientStop { position: 1; color: "#d0000000" } } }
    component Btn: IconButton { width: 32; height: 32; iconSize: 19; iconColor: "#ffffff"; color: hovered ? "#38ffffff" : "transparent"; activeFocusOnTab: false }
    Btn { anchors { left: parent.left; top: parent.top; margins: 8 } name: "pip"; tip: qsTr("Back to the app"); onClicked: { pip.close(); pip.ctl.raiseMain(); } }
    Btn { anchors { right: parent.right; top: parent.top; margins: 8 } name: "x"; tip: qsTr("Close"); onClicked: pip.close() }

    Item {   // the timeline
      id: seek
      property bool dragging: false
      property real dragF: 0
      readonly property real f: dragging ? dragF : ui.dur > 0 ? Math.min(1, Math.max(0, ui.pb.barTime() / ui.dur)) : 0
      visible: ui.line
      anchors { left: parent.left; right: parent.right; bottom: row.top; leftMargin: 14; rightMargin: 14 }
      height: 20
      Rectangle {
        anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: sa.containsMouse || seek.dragging ? 6 : 4; radius: 2; color: "#59ffffff"
        Rectangle { width: parent.width * seek.f; height: parent.height; radius: 2; color: Theme.accent }
      }
      Rectangle { visible: sa.containsMouse || seek.dragging; x: parent.width * seek.f - 6; anchors.verticalCenter: parent.verticalCenter; width: 12; height: 12; radius: 6; color: Theme.accent }
      MouseArea {
        id: sa
        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; preventStealing: true
        function at(x) { return Math.min(1, Math.max(0, x / width)); }
        onPressed: m => { seek.dragF = at(m.x); seek.dragging = true; }
        onPositionChanged: m => { if (pressed) seek.dragF = at(m.x); }
        onReleased: m => { seek.dragging = false; ui.pb.seekBar(at(m.x) * ui.dur); }
        onCanceled: seek.dragging = false
      }
    }
    Item {
      id: row
      anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 8; rightMargin: 8; bottomMargin: 7 }
      height: 32
      Row {
        id: mid
        anchors.verticalCenter: parent.verticalCenter
        x: ui.time ? 0 : (parent.width - width - sound.width) / 2   // (with the time: on the left; else together in the middle)
        Btn { id: back; visible: ui.skips; html: "replay"; tip: qsTr("Back %1 s").arg(ui.secs); onClicked: ui.pb.jumpBy(-ui.secs, "−" + ui.secs + " s") }
        Btn { id: play; iconSize: 21; name: ui.player.playing ? "pause" : "play"; tip: ui.player.playing ? qsTr("Pause") : qsTr("Play"); onClicked: ui.pb.togglePlay() }
        Btn { id: fwd; visible: ui.skips; html: "forward"; tip: qsTr("Forward %1 s").arg(ui.secs); onClicked: ui.pb.jumpBy(ui.secs, "+" + ui.secs + " s") }
      }
      T { visible: ui.time; anchors { left: mid.right; leftMargin: 8; verticalCenter: parent.verticalCenter }
          readonly property var short_: t => ui.pb.fmt(t).replace(/^00:/, "")
          text: short_(seek.dragging ? seek.dragF * ui.dur : ui.pb.barTime()) + " / " + short_(ui.dur); px: 12; color: "#ffffff"; font.features: { "tnum": 1 } }
      Row {
        id: sound
        anchors.verticalCenter: parent.verticalCenter
        x: ui.time ? parent.width - width : mid.x + mid.width
        Btn { id: muteB; name: ui.player.muted || ui.pb.volume === 0 ? "vol_mute" : ui.pb.volume > 0.5 ? "vol_high" : "vol_low"; tip: ui.player.muted ? qsTr("Unmute (M)") : qsTr("Mute (M)"); onClicked: ui.pb.toggleMute() }
        Btn { id: fsB; name: "fullscreen"; tip: qsTr("Full screen (F)"); onClicked: { pip.close(); pip.ctl.raiseMain(); pip.ctl.showPlayer(); if (!pip.ctl.fullscreen) pip.ctl.toggleFs(); } }
      }
    }
  }
  property bool showUi: false   // (testing)
  readonly property string shownControls: ["time", "line", "skips"].filter(k => ui[k]).join(" ")   // (testing)
  // resizing at every edge and corner (#143)
  // (#143: resized by Vela itself, not the system's resize: the window scales with the video's shape while you drag,
  // from any edge or corner, the opposite side staying put, and stays on the screen)
  component Grip: MouseArea {
    property int edges: 0
    property point start
    property rect geo
    // (the cursor's place on the screen: converting the mouse through the window wobbles when the window itself moves along)
    onPressed: m => { start = System.cursorPos(); geo = Qt.rect(pip.x, pip.y, pip.width, pip.height); pip.fitting = true; }
    onPositionChanged: m => { if (!pressed) return; const p = System.cursorPos(); pip.dragResize(edges, geo, p.x - start.x, p.y - start.y); }
    onReleased: { pip.fitted = Qt.size(pip.width, pip.height); pip.area_ = pip.width * pip.height; pip.fitting = false; }
  }
  function dragResize(e, g, dx, dy) {
    let grow = 0, n = 0;   // how much wider, from each dragged side
    if (e & Qt.RightEdge) { grow += dx; n++; } if (e & Qt.LeftEdge) { grow -= dx; n++; }
    if (e & Qt.BottomEdge) { grow += dy * aspect; n++; } if (e & Qt.TopEdge) { grow -= dy * aspect; n++; }
    if (n) grow /= n;
    const sc = screen, sx = sc.virtualX, sy = sc.virtualY;
    let w = Math.max(minimumWidth, Math.min(g.width + grow, sc.width - 16, (sc.height - 16) * aspect));
    const h = Math.round(w / aspect); w = Math.round(w);
    let nx = e & Qt.LeftEdge ? g.x + g.width - w : e & Qt.RightEdge ? g.x : g.x + (g.width - w) / 2;
    let ny = e & Qt.TopEdge ? g.y + g.height - h : e & Qt.BottomEdge ? g.y : g.y + (g.height - h) / 2;
    nx = Math.max(sx, Math.min(nx, sx + sc.width - w)); ny = Math.max(sy, Math.min(ny, sy + sc.height - h));
    System.setGeometry(pip, Math.round(nx), Math.round(ny), w, h);   // (in one step)
  }
  readonly property int g: 7
  Grip { anchors { left: parent.left; right: parent.right; top: parent.top } anchors.leftMargin: 14; anchors.rightMargin: 14; height: pip.g; edges: Qt.TopEdge; cursorShape: Qt.SizeVerCursor }
  Grip { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } anchors.leftMargin: 14; anchors.rightMargin: 14; height: pip.g; edges: Qt.BottomEdge; cursorShape: Qt.SizeVerCursor }
  Grip { anchors { top: parent.top; bottom: parent.bottom; left: parent.left } anchors.topMargin: 14; anchors.bottomMargin: 14; width: pip.g; edges: Qt.LeftEdge; cursorShape: Qt.SizeHorCursor }
  Grip { anchors { top: parent.top; bottom: parent.bottom; right: parent.right } anchors.topMargin: 14; anchors.bottomMargin: 14; width: pip.g; edges: Qt.RightEdge; cursorShape: Qt.SizeHorCursor }
  Grip { anchors { left: parent.left; top: parent.top } width: 14; height: 14; edges: Qt.LeftEdge | Qt.TopEdge; cursorShape: Qt.SizeFDiagCursor }
  Grip { anchors { right: parent.right; bottom: parent.bottom } width: 14; height: 14; edges: Qt.RightEdge | Qt.BottomEdge; cursorShape: Qt.SizeFDiagCursor }
  Grip { anchors { right: parent.right; top: parent.top } width: 14; height: 14; edges: Qt.RightEdge | Qt.TopEdge; cursorShape: Qt.SizeBDiagCursor }
  Grip { anchors { left: parent.left; bottom: parent.bottom } width: 14; height: 14; edges: Qt.LeftEdge | Qt.BottomEdge; cursorShape: Qt.SizeBDiagCursor }
  // keep the picture's shape: when a file changes, and (#143) after you resize it at any edge or corner, the side you
  // changed most stays and the other follows
  readonly property real aspect: { const v = ctl.player.videoSize; return v.width > 0 && v.height > 0 ? v.width / v.height : 16 / 9; }
  property size fitted: Qt.size(width, height)
  property bool fitting: false
  function fit() {
    if (fitting || !visible) return;
    const dw = Math.abs(width - fitted.width) / Math.max(1, fitted.width), dh = Math.abs(height - fitted.height) / Math.max(1, fitted.height);
    fitting = true;
    if (dh > dw) width = Math.max(minimumWidth, Math.round(height * aspect)); else height = Math.max(minimumHeight, Math.round(width / aspect));
    fitted = Qt.size(width, height); area_ = width * height; fitting = false;
  }
  Timer { id: fitT; interval: 180; onTriggered: pip.fit() }
  onWidthChanged: if (!fitting) fitT.restart()
  onHeightChanged: if (!fitting) fitT.restart()
  onVisibleChanged: if (visible) fitted = Qt.size(width, height)
  Connections { target: pip.ctl.player; function onVideoSizeChanged() { if (pip.visible && pip.ctl.player.videoSize.width > 0) pip.shapeTo(Qt.rect(pip.x, pip.y, pip.width, pip.height)); } }   // (none: between two files)
}
