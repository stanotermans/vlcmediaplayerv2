// #mini: while you browse the library, what plays keeps going in a small card at the bottom right: the picture (or
// the music's cover on a blurred copy, or the cat), its progress, the name, the time, play/pause and close.
import QtQuick
import QtQuick.Effects
import QtMultimedia
import VLCR

Item {
  id: root
  property var ctl: null
  property alias video: video
  readonly property var it: ctl.current
  readonly property bool audio: !!it && it.type === "audio"
  width: 288; height: col.height + 8
  // the mouse stays here: the library under it gets no clicks, wheel or hovering (a card's label came up over the buttons)
  MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: w => { w.accepted = true; } }
  // #176: a frame with a light edge and a shadow around it all, so that a dark picture doesn't disappear into the page
  Rectangle { id: card; anchors.fill: parent; radius: 10; color: Theme.panel3; border.width: 1; border.color: Theme.alpha(Theme.text, 0.34); visible: false }
  MultiEffect { source: card; anchors.fill: card; shadowEnabled: true; shadowColor: Theme.shadow; shadowVerticalOffset: 6; shadowBlur: 1.0; blurMax: 32; paddingRect: Qt.rect(36, 36, 72, 72) }
  Column {
    id: col
    x: 6; y: 6; width: parent.width - 12
    Rectangle {   // #miniCanvasWrap
      width: parent.width; height: width * 9 / 16; color: Theme.stage; clip: true
      VideoOutput { id: video; anchors.centerIn: parent; visible: !root.audio && root.ctl.player.videoSize.width > 0; fillMode: VideoOutput.Stretch
                    readonly property real ar: root.ctl.player.videoSize.width > 0 ? root.ctl.player.videoSize.width / root.ctl.player.videoSize.height : 16 / 9
                    width: parent.width / parent.height > ar ? parent.height * ar : parent.width; height: width / ar }
      Image { id: art; anchors.fill: parent; visible: false; source: root.audio ? root.it.thumb || "" : ""; fillMode: Image.PreserveAspectCrop; sourceSize.width: 320 }
      MultiEffect { anchors.fill: parent; autoPaddingEnabled: false; source: art; visible: root.audio && art.status === Image.Ready; blurEnabled: true; blur: 1; blurMax: 48; opacity: 0.55 }
      Image { visible: root.audio && art.status === Image.Ready; anchors.centerIn: parent; width: parent.height * 132 / 180; height: width; source: art.source; fillMode: Image.PreserveAspectCrop }
      PixelCat { visible: !video.visible && !(root.audio && art.status === Image.Ready); width: parent.width * 0.26; anchors.centerIn: parent }
      MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.ctl.showPlayer() }
      Accessible.role: Accessible.Button; Accessible.name: qsTr("Back to player")
    }
    Rectangle {   // #miniProg
      width: parent.width; height: 3; color: Theme.accentDark
      Rectangle { height: 3; color: Theme.accent; width: root.ctl.player.length > 0 ? parent.width * Math.min(1, root.ctl.pb.barTime() * 1000 / root.ctl.player.length) : 0 }
    }
    T { width: parent.width; leftPadding: 10; rightPadding: 10; topPadding: 8; bottomPadding: 2; px: 12; text: root.it ? root.it.name : "—"; color: Theme.text }
    Item {   // #miniBar (#168: buttons that are easy to hit)
      width: parent.width; height: 44
      T { x: 10; anchors.verticalCenter: parent.verticalCenter; px: 12; color: Theme.muted; text: root.ctl.pb.fmt(root.ctl.pb.barTime()).replace(/^00:/, "") }
      Row { anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } spacing: 2
        IconButton { objectName: "miniPlay"; width: 38; height: 38; iconSize: 22; name: root.ctl.player.playing ? "pause" : "play"; tip: root.ctl.player.playing ? qsTr("Pause (Space)") : qsTr("Play (Space)"); onClicked: root.ctl.pb.togglePlay() }
        IconButton { objectName: "miniClose"; width: 38; height: 38; iconSize: 22; name: "x"; tip: qsTr("Close"); onClicked: root.ctl.pb.stop() } }
    }
  }
}
