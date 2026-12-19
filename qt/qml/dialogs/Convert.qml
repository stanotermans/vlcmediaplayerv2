// #150: Compress or convert a file with Vela's own FFmpeg: smaller (a lower resolution), under a target size in MB,
// to another video format, or its sound to an audio file. The new file goes next to the original; the original stays.
// Each dialog has its own job, so another file can be converted at the same time. While it works, × asks whether to stop
// or keep it going in the background (the dialog hides; Compress or convert on the same file shows it again).
import QtQuick
import QtQuick.Controls.Basic as C
import VLCR
import "../Lib.js" as Lib

DialogBox {
  id: dlg
  property var ctl: null
  property var it: null                        // the library item
  readonly property alias conv: job
  readonly property var fmts: job.formats()
  readonly property bool audioOnly: !!it && it.type === "audio"
  // (a file the library has not looked at yet: its length and height from FFmpeg, #150; a target size and the estimates need them)
  readonly property var probed: it && it.type !== "audio" && !(it.duration > 0 && it.height > 0) ? job.probe(it.src) : null
  readonly property int srcHeight: (it && it.height) || (probed && probed.height) || 0
  readonly property real duration: (it && it.duration) || (probed && probed.duration) || 0
  readonly property real srcBytes: it ? System.fileSize(it.src) : 0
  property string mode: audioOnly ? "audio" : "resolution"
  property string made: ""                     // the file that was made
  property string failed: ""
  property string summary: ""                  // "Done — compressed to 8.4 MB (under 10 MB)"
  property bool inBackground: false              // hidden while the job runs on
  title: "Compress or convert"
  maxWidth: 540
  buttons: []
  closePolicy: job.busy ? C.Popup.NoAutoClose : C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
  beforeClose: () => { if (!job.busy) return true; askStop(); return false; }
  Converter { id: job; onFinished: (ok, out, err) => dlg.jobDone(ok, out, err) }
  Converter { id: guess; onEstimated: (h, b) => { const e = Object.assign({}, dlg.estimates); e[h] = b; dlg.estimates = e; } }
  function runEstimate() {
    estimates = ({});
    if (!it || audioOnly || mode !== "resolution" || job.busy || !(duration > 0)) { guess.estimate({}, []); return; }
    guess.estimate({ src: it.src, duration: duration, srcHeight: srcHeight, fps: fps }, heightList);
  }
  onModeChanged: Qt.callLater(runEstimate)
  onItChanged: Qt.callLater(runEstimate)
  onFpsChanged: Qt.callLater(runEstimate)

  readonly property var videoFormats: [["mp4", "MP4 (H.264)"], ["mkv", "MKV (H.264)"], ["mov", "MOV (H.264)"]].filter(f => fmts[f[0]])
  readonly property var audioFormats: [["mp3", "MP3"], ["m4a", "M4A (AAC)"], ["flac", "FLAC (lossless)"], ["wav", "WAV (uncompressed)"]].filter(f => fmts[f[0]])
  readonly property var sizeAudioFormats: audioFormats.filter(f => f[0] === "mp3" || f[0] === "m4a")   // (a lossless file has no size to aim at)
  // #150: each height with about how large it makes the file (a short trial in the background, see Converter.estimate)
  property var estimates: ({})
  readonly property var heightList: [1080, 720, 480, 360, 240, 144].filter(h => !srcHeight || h < srcHeight)
  readonly property var heights: heightList.map(h => [h, h + "p" + (estimates[h] ? "  ·  ≈ " + Lib.sizeFmt(estimates[h]) : "")])
  property string vFormat: videoFormats.length ? videoFormats[0][0] : ""
  property string aFormat: audioFormats.length ? audioFormats[0][0] : ""
  property string sFormat: sizeAudioFormats.length ? sizeAudioFormats[0][0] : ""
  property int toHeight: heights.length ? heights[0][0] : 0
  property int fps: 0
  readonly property string format: mode === "audio" ? aFormat : mode === "size" && audioOnly ? sFormat : vFormat
  readonly property string fileName: it ? it.name || String(it.src).split(/[\\/]/).pop() : ""

  function label(f) { return ({ mp4: "MP4", mkv: "MKV", mov: "MOV", mp3: "MP3", m4a: "M4A", flac: "FLAC", wav: "WAV" })[f] || f.toUpperCase(); }
  // what it is doing, in words
  readonly property string doing: mode === "resolution" ? qsTr("Compressing %1 to %2p").arg(fileName).arg(toHeight)
                                : mode === "size" ? qsTr("Compressing %1 to under %2 MB").arg(fileName).arg(Number(sizeField.text) || 0)
                                : mode === "video" ? qsTr("Converting %1 to %2").arg(fileName).arg(label(vFormat))
                                : qsTr("Saving the sound of %1 as %2").arg(fileName).arg(label(aFormat))
  function start() {
    made = ""; failed = ""; summary = "";
    guess.estimate({}, []);   // (the trial stops: the real job needs the processor)
    const j = { src: it.src, mode: mode, duration: duration, srcHeight: srcHeight, fps: mode === "audio" || audioOnly ? 0 : fps,
                format: format, height: mode === "resolution" ? toHeight : 0, sizeMB: Number(sizeField.text) || 0 };
    if (mode === "size" && !(j.sizeMB > 0)) { failed = qsTr("Type a size in MB"); return; }
    if (mode === "size" && srcBytes > 0 && j.sizeMB * 1048576 >= srcBytes) { failed = qsTr("The file is already smaller than that (%1)").arg(Lib.sizeFmt(srcBytes)); return; }
    if (!job.start(j)) failed = job.error;
  }
  function jobDone(ok, out, err) {
    if (ok) {
      made = out;
      const sz = Lib.sizeFmt(System.fileSize(out));
      summary = mode === "resolution" ? qsTr("Done — compressed to %1p (%2)").arg(toHeight).arg(sz)
              : mode === "size" ? qsTr("Done — compressed to %1 (under %2 MB)").arg(sz).arg(Number(sizeField.text) || 0)
              : qsTr("Done — converted to %1 (%2)").arg(label(format)).arg(sz);
    } else if (err !== qsTr("Cancelled")) failed = err;
    if (ctl && ctl.ownWindow && ok) ctl.alert(0);   // (its own window: the taskbar button flashes)
    if (inBackground && ctl) ctl.convertEnded(dlg, ok ? summary + " · " + out.split(/[\\/]/).pop() : qsTr("Could not make it: %1").arg(err));
  }
  function askStop() {
    ctl.dialog("dialogs/Ask.qml", { title: "Stop converting?", text: qsTr("%1 is still being made.").arg(fileName), okLabel: "Stop", cancelLabel: "Keep going in the background" },
               v => { if (v) job.cancel(); else hideToBackground(); });
  }
  function hideToBackground() { if (ctl.standalone) return ctl.minimizeWin(); inBackground = true; close(); ctl.osd(qsTr("Still working in the background: %1").arg(fileName)); }

  function infoRows(it) {   // testing: the rows with an ⓘ that show now
    let out = [];
    for (const c of (it || dlg.contentItem).children) { if (c.popover === true && c.visible) out.push(c); out = out.concat(infoRows(c)); }
    return out;
  }
  // #150: the window only gets taller, never shorter, and the buttons stay at the bottom: it jumped with every tab and (i)
  property real most: 0
  Column {
   width: parent.width; spacing: 12
   Item {
    width: parent.width; height: Math.max(dlg.most, upper.height)
   Column {
    id: upper
    onHeightChanged: if (height > dlg.most) dlg.most = height
    width: parent.width; spacing: 12
    T { width: parent.width; text: dlg.fileName; elide: Text.ElideMiddle; color: Theme.text; font.weight: Font.DemiBold }
    T { width: parent.width; px: 12; color: Theme.muted; visible: dlg.srcBytes > 0
        text: qsTr("Original: %1").arg(Lib.sizeFmt(dlg.srcBytes)) + (dlg.srcHeight ? " · " + dlg.srcHeight + "p" : "") + (dlg.duration ? " · " + Lib.shortFmt(dlg.duration) : "") }
    Column {   // the choices: locked while it works
      width: parent.width; spacing: 12
      enabled: !job.busy; opacity: enabled ? 1 : 0.45
      Segmented {
        options: dlg.audioOnly ? [["audio", qsTr("Convert")], ["size", qsTr("Target size")]]
                               : [["resolution", qsTr("Smaller")], ["size", qsTr("Target size")], ["video", qsTr("Video format")], ["audio", qsTr("Audio only")]]
        value: dlg.mode; onPicked: v => dlg.mode = v
      }
      T { width: parent.width; px: 12; color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone
          text: dlg.mode === "resolution" ? qsTr("A lower resolution: a much smaller file that still looks good on a phone or in a chat.")
              : dlg.mode === "size" ? (dlg.audioOnly ? qsTr("Under this size, for upload limits (Discord, WhatsApp, e-mail). The sound quality follows from the size and the length.")
                                                     : qsTr("Under this size, for upload limits (Discord, WhatsApp, e-mail). The quality and resolution follow from the size and the length."))
              : dlg.mode === "video" ? qsTr("The same picture in another video format.")
              : dlg.audioOnly ? qsTr("The same sound in another audio format.") : qsTr("Only the sound, as an audio file.") }
      SettingRow { popover: true; label: "Resolution"; shown: dlg.mode === "resolution"
                   info: "How many lines high the new video is. 1080p and 720p look sharp on a laptop or TV; 480p and 360p are fine on a phone and in chats; 240p and 144p are only for the smallest files (the picture gets blurry). The size after each is an estimate, from a short trial of this video."
                   Select { options: dlg.heights; value: dlg.toHeight; onPicked: v => dlg.toHeight = v } }
      SettingRow { popover: true; label: "Size (MB)"; shown: dlg.mode === "size"
                   info: "The new file stays just under this size. The smaller the size and the longer the video, the lower the quality: a few minutes fit well in 10 MB, a whole film needs a few hundred."
                   TextField { id: sizeField; width: 90; text: "10"; placeholder: "10" } }
      SettingRow { popover: true; label: "Format"; shown: dlg.mode === "resolution" || dlg.mode === "video" || (dlg.mode === "size" && !dlg.audioOnly)
                   info: "MP4 plays everywhere (phones, browsers, chats, TVs): the safe choice. MKV keeps more inside (several audio and subtitle tracks) and suits players on a computer. MOV is Apple's own: for iPhone, iMovie and Final Cut."
                   Select { options: dlg.videoFormats; value: dlg.vFormat; onPicked: v => dlg.vFormat = v } }
      SettingRow { popover: true; label: "Frame rate"; shown: !dlg.audioOnly && (dlg.mode === "video" || dlg.mode === "resolution")
                   info: "Pictures per second. As it is keeps the original (best). 24 and 25 suit films and series, 30 most phone videos, 60 games and sport (smooth, but a bigger file). A lower rate than the original makes the file a little smaller."
                   Select { options: [[0, qsTr("As it is")], [24, "24"], [25, "25"], [30, "30"], [60, "60"]]; value: dlg.fps; onPicked: v => dlg.fps = v } }
      SettingRow { popover: true; label: "Format"; shown: dlg.mode === "audio"
                   info: "MP3 plays everywhere. M4A (AAC) sounds a little better at the same size (Apple devices). FLAC keeps every detail but is several times bigger. WAV is uncompressed: the biggest, for editing."
                   Select { options: dlg.audioFormats; value: dlg.aFormat; onPicked: v => dlg.aFormat = v } }
      SettingRow { popover: true; label: "Format"; shown: dlg.mode === "size" && dlg.audioOnly
                   info: "MP3 plays everywhere. M4A (AAC) sounds a little better at the same size."
                   Select { options: dlg.sizeAudioFormats; value: dlg.sFormat; onPicked: v => dlg.sFormat = v } }
    }
    // progress
    Rectangle {
      visible: job.busy || dlg.made !== ""
      width: parent.width; height: 6; radius: 3; color: Theme.track
      Rectangle { width: parent.width * (dlg.made !== "" ? 1 : job.progress); height: parent.height; radius: 3; color: Theme.accent }
    }
    T { width: parent.width; px: 12; wrapMode: Text.Wrap; elide: Text.ElideNone
        visible: text !== ""; color: dlg.failed ? Theme.danger : dlg.made ? Theme.text : Theme.muted
        text: dlg.failed ? dlg.failed
            : dlg.made ? dlg.summary + "\n" + dlg.made.split(/[\\/]/).pop()
            : job.busy ? dlg.doing + "… " + Math.round(job.progress * 100) + "%" + (dlg.mode === "size" && !dlg.audioOnly ? " " + qsTr("(two passes)") : "")
            : "" }
   }
   }
    Row {
      anchors.right: parent.right; spacing: 8
      Button { visible: dlg.made !== ""; text: qsTr("Show in folder"); kind: "ghost"; onClicked: dlg.ctl.library.reveal(dlg.made) }
      Button { visible: job.busy; text: qsTr("Minimize"); kind: "ghost"; onClicked: dlg.ctl.minimizeWin() }
      Button { visible: job.busy; text: qsTr("Run in background"); kind: "ghost"; onClicked: dlg.hideToBackground() }
      Button { text: job.busy ? qsTr("Stop") : qsTr("Close"); kind: "ghost"; onClicked: job.busy ? job.cancel() : dlg.done(null) }
      Button { visible: !job.busy; text: dlg.made ? qsTr("Again") : qsTr("Start"); kind: "primary"; enabled: dlg.format !== ""; onClicked: dlg.start() }
    }
  }
}
