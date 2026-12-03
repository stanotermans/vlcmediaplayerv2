// Picture-in-picture: the video in a small window that stays on top of other windows (v2.x used Chromium's PiP).
// It opens in the bottom-right corner of the screen (or where you left it), drag it anywhere, resize it at any edge or
// corner; on hover: back to the app (top left), close (top right), play/pause (bottom middle). I, Space and Esc work
// in it too (#143).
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
  // the main window is on, a little away from the edges
  function place() {
    const scr = ctl.screen || Screen, saved = Settings.values.pipRect;
    const onScreen = r => Qt.application.screens.some(s => r.x + 40 < s.virtualX + s.width && r.x + r.w - 40 > s.virtualX && r.y >= s.virtualY - 8 && r.y + 40 < s.virtualY + s.height);
    if (saved && saved.w >= minimumWidth && onScreen(saved)) { width = saved.w; height = saved.h; x = saved.x; y = saved.y; return; }
    x = scr.virtualX + scr.width - width - 24;
    y = scr.virtualY + scr.height - height - 24 - 48;   // (48: room for the taskbar)
  }
  function remember() { if (visible) Settings.set("pipRect", { x: x, y: y, w: width, h: height }); }
  onClosing: remember()

  VideoOutput { id: video; anchors.fill: parent; fillMode: VideoOutput.Stretch }   // the window keeps the picture's shape
  Item {   // (#143: the keys while this window has the focus)
    anchors.fill: parent; focus: true
    Keys.onPressed: e => {
      if (e.key === Qt.Key_I || e.key === Qt.Key_Escape) { e.accepted = true; pip.ctl.togglePip(); }
      else if (e.key === Qt.Key_Space || e.key === Qt.Key_K) { e.accepted = true; pip.ctl.pb.togglePlay(); }
    }
  }
  MouseArea {
    id: area
    anchors.fill: parent; hoverEnabled: true
    onPressed: pip.startSystemMove()
    onDoubleClicked: { pip.close(); pip.ctl.raiseMain(); }
  }
  Rectangle {
    anchors.fill: parent; color: "#33000000"; opacity: area.containsMouse || b1.hovered || b2.hovered || b3.hovered ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 150 } }
    // the controls at the edges, so the picture stays free (#143)
    IconButton { id: b2; anchors { left: parent.left; top: parent.top; margins: 10 } width: 36; height: 36; iconSize: 20; name: "pip"; tip: qsTr("Back to the app")
                 onClicked: { pip.close(); pip.ctl.raiseMain(); } }
    IconButton { id: b3; anchors { right: parent.right; top: parent.top; margins: 10 } width: 36; height: 36; iconSize: 20; name: "x"; tip: qsTr("Close"); onClicked: pip.close() }
    IconButton { id: b1; anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 } width: 40; height: 40; iconSize: 22
                 name: pip.ctl.player.playing ? "pause" : "play"; onClicked: pip.ctl.pb.togglePlay() }
  }
  // resizing at every edge and corner (#143)
  component Grip: MouseArea {
    property int edges: 0
    onPressed: pip.startSystemResize(edges)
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
  // keep the picture's shape
  Connections { target: pip.ctl.player; function onVideoSizeChanged() { const s = pip.ctl.player.videoSize; if (s.width > 0) pip.height = Math.round(pip.width * s.height / s.width); } }
}
