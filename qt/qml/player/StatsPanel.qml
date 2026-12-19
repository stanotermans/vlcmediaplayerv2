// #171: statistics while something plays: what libVLC decoded, showed and lost, what Vela handed to the window and left
// out, damaged data, the input's rate, the frames' format and the screen's refreshes. Rates are per second, from two
// readings a second apart. Where the frames go missing tells the bottleneck: not decoded in time (the processor or the
// graphics card's decoder), lost by libVLC (late), or left out by Vela (the window did not draw in time).
import QtQuick
import VLCR

Rectangle {
  id: root
  property var ctl: null
  property var now: ({})
  property var rate: ({})
  property var before: null
  width: col.implicitWidth + 24; height: col.implicitHeight + 20
  radius: 8; color: Qt.rgba(0, 0, 0, 0.72); border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.12)
  function read() {
    const s = ctl.player.stats(), r = {};
    if (before) for (const k of ["decoded", "displayed", "lost", "fromVlc", "toWindow", "skipped", "corrupted", "lostAudio"])
      r[k] = Math.max(0, (Number(s[k]) || 0) - (Number(before[k]) || 0));
    before = s; now = s; rate = r;
  }
  Timer { interval: 1000; repeat: true; running: root.visible; triggeredOnStart: true; onTriggered: root.read() }
  onVisibleChanged: if (!visible) before = null
  function n(k) { return root.rate[k] === undefined ? "–" : String(root.rate[k]); }
  function total(k) { return root.now[k] === undefined ? "" : "  (" + root.now[k] + ")"; }
  readonly property var rows: [
    [qsTr("Video"), (now.codec || "?") + "  " + (now.frame || "") + (now.fps ? "  " + Number(now.fps).toFixed(3).replace(/\.?0+$/, "") + " fps" : "")],
    [qsTr("Decoder output"), now.chroma || "?"],
    [qsTr("Decoded"), n("decoded") + " /s" + total("decoded")],
    [qsTr("Shown by libVLC"), n("displayed") + " /s" + total("displayed")],
    [qsTr("Lost (late)"), n("lost") + " /s" + total("lost")],
    [qsTr("To the window"), n("toWindow") + " /s" + total("toWindow")],
    [qsTr("Left out by Vela"), n("skipped") + " /s" + total("skipped")],
    [qsTr("Damaged data"), (now.corrupted || 0) + "  ·  " + qsTr("audio lost") + " " + (now.lostAudio || 0)],
    [qsTr("Input"), now.inputKbps !== undefined ? Math.round(now.inputKbps) + " kb/s" : "–"],
    [qsTr("Screen"), now.hz ? Number(now.hz).toFixed(1) + " Hz" : qsTr("refreshes not known")]
  ]
  Column {
    id: col
    x: 12; y: 10; spacing: 3
    Row {
      spacing: 8
      T { text: qsTr("Statistics"); px: 13; font.weight: Font.DemiBold; color: "#ffffff" }
      T { text: "×"; px: 14; color: "#bbbbbb"; MouseArea { anchors.fill: parent; anchors.margins: -6; cursorShape: Qt.PointingHandCursor; onClicked: root.ctl.statsOn = false } }
    }
    Repeater {
      model: root.rows
      Row {
        spacing: 10
        T { width: 130; text: modelData[0]; px: 12; color: "#bbbbbb" }
        T { text: modelData[1]; px: 12; color: "#ffffff"; font.features: { "tnum": 1 } }
      }
    }
  }
}
