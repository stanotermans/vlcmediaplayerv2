// #150: Compress or convert a file with Vela's own FFmpeg: smaller (a lower resolution), under a target size in MB,
// to another video format, or its sound to an audio file. The new file goes next to the original; the original stays.
// The job runs in the main window's converter, so closing this dialog doesn't stop it.
import QtQuick
import VLCR

DialogBox {
  id: dlg
  property var ctl: null
  property var it: null                        // the library item
  readonly property var conv: ctl.converter
  readonly property var fmts: conv.formats()
  readonly property bool audioOnly: !!it && it.type === "audio"
  readonly property int srcHeight: (it && it.height) || 0
  property string mode: audioOnly ? "audio" : "resolution"
  property string made: ""                     // the file that was made
  property string failed: ""
  title: "Compress or convert"
  maxWidth: 520
  buttons: []
  readonly property var videoFormats: [["mp4", "MP4 (H.264)"], ["mkv", "MKV (H.264)"], ["mov", "MOV (H.264)"]].filter(f => fmts[f[0]])
  readonly property var audioFormats: [["mp3", "MP3"], ["m4a", "M4A (AAC)"], ["flac", "FLAC (lossless)"], ["wav", "WAV (uncompressed)"]].filter(f => fmts[f[0]])
  readonly property var heights: [1080, 720, 480, 360, 240, 144].filter(h => !srcHeight || h < srcHeight).map(h => [h, h + "p"])
  property string vFormat: videoFormats.length ? videoFormats[0][0] : ""
  property string aFormat: audioFormats.length ? audioFormats[0][0] : ""
  property int toHeight: heights.length ? heights[0][0] : 0
  property int fps: 0
  function start() {
    made = ""; failed = "";
    const job = { src: it.src, mode: mode, duration: it.duration || 0, srcHeight: srcHeight, fps: mode === "audio" ? 0 : fps,
                  format: mode === "audio" ? aFormat : vFormat, height: mode === "resolution" ? toHeight : 0, sizeMB: Number(sizeField.text) || 0 };
    if (mode === "size" && !(job.sizeMB > 0)) { failed = qsTr("Type a size in MB"); return; }
    if (!conv.start(job)) failed = conv.error;
  }
  Connections { target: dlg.conv; function onFinished(ok, out, err) { if (ok) dlg.made = out; else if (err !== qsTr("Cancelled")) dlg.failed = err; } }

  Column {
    width: parent.width; spacing: 12
    T { width: parent.width; text: dlg.it ? dlg.it.name : ""; elide: Text.ElideMiddle; color: Theme.text; font.weight: Font.DemiBold }
    Segmented {
      visible: !dlg.audioOnly
      options: [["resolution", qsTr("Smaller")], ["size", qsTr("Target size")], ["video", qsTr("Video format")], ["audio", qsTr("Audio only")]]
      value: dlg.mode; onPicked: v => dlg.mode = v
    }
    T { width: parent.width; px: 12; color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone
        text: dlg.mode === "resolution" ? qsTr("A lower resolution: a much smaller file that still looks good on a phone or in a chat.")
            : dlg.mode === "size" ? qsTr("Under this size, for upload limits (Discord, WhatsApp, e-mail). The quality and resolution follow from the size and the length.")
            : dlg.mode === "video" ? qsTr("The same picture in another video format.")
            : qsTr("Only the sound, as an audio file.") }
    SettingRow { label: "Resolution"; shown: dlg.mode === "resolution"
                 Select { options: dlg.heights; value: dlg.toHeight; onPicked: v => dlg.toHeight = v } }
    SettingRow { label: "Size (MB)"; shown: dlg.mode === "size"
                 TextField { id: sizeField; width: 90; text: "10"; placeholder: "10" } }
    SettingRow { label: "Format"; shown: dlg.mode !== "audio"
                 Select { options: dlg.videoFormats; value: dlg.vFormat; onPicked: v => dlg.vFormat = v } }
    SettingRow { label: "Frame rate"; shown: dlg.mode === "video" || dlg.mode === "resolution"
                 Select { options: [[0, qsTr("As it is")], [24, "24"], [25, "25"], [30, "30"], [60, "60"]]; value: dlg.fps; onPicked: v => dlg.fps = v } }
    SettingRow { label: "Format"; shown: dlg.mode === "audio"
                 Select { options: dlg.audioFormats; value: dlg.aFormat; onPicked: v => dlg.aFormat = v } }
    // progress
    Rectangle {
      visible: dlg.conv.busy || dlg.made !== ""
      width: parent.width; height: 6; radius: 3; color: Theme.track
      Rectangle { width: parent.width * (dlg.made !== "" ? 1 : dlg.conv.progress); height: parent.height; radius: 3; color: Theme.accent }
    }
    T { width: parent.width; px: 12; wrapMode: Text.Wrap; elide: Text.ElideNone
        visible: text !== ""; color: dlg.failed ? Theme.danger : Theme.muted
        text: dlg.failed ? dlg.failed
            : dlg.made ? qsTr("Saved: %1").arg(dlg.made.split(/[\\/]/).pop())
            : dlg.conv.busy ? qsTr("Working… %1%").arg(Math.round(dlg.conv.progress * 100)) + (dlg.mode === "size" ? " " + qsTr("(two passes)") : "")
            : "" }
    Row {
      anchors.right: parent.right; spacing: 8
      Button { visible: dlg.made !== ""; text: qsTr("Show in folder"); kind: "ghost"; onClicked: dlg.ctl.library.reveal(dlg.made) }
      Button { text: dlg.conv.busy ? qsTr("Stop") : qsTr("Close"); kind: "ghost"; onClicked: dlg.conv.busy ? dlg.conv.cancel() : dlg.done(null) }
      Button { visible: !dlg.conv.busy; text: dlg.made ? qsTr("Again") : qsTr("Start"); kind: "primary"; enabled: (dlg.mode === "audio" ? dlg.aFormat : dlg.vFormat) !== ""; onClicked: dlg.start() }
    }
  }
}
