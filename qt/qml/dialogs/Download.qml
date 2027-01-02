// #183: a video, or only its sound, from a link to this computer (webdownload.h): first what it is (title, picture, how
// large), then the choices, then the download. × or "Run in background" keeps it going (the button in the title bar shows
// it again), like Convert.qml. Not in the Microsoft Store version and not on a phone (Main.canDownload).
import QtQuick
import QtQuick.Controls.Basic as C
import VLCR
import "../Lib.js" as Lib

DialogBox {
  id: dlg
  property var ctl: null
  property string url: ""
  readonly property var it: ({ src: url })       // (convertJobs: the job of this link)
  readonly property bool downloads: true
  readonly property alias conv: job
  property var info: null                        // what the link holds (WebDownload.looked)
  property string mode: "video"
  property int toHeight: 0
  property string lang: ""
  property string format: "m4a"                  // (sound)
  property string made: ""
  property string failed: ""
  property bool inBackground: false
  readonly property string fileName: (info && info.title) || url
  readonly property string folder: Settings.values.downloadDir || ctl.library.downloadsDir()
  readonly property var heights: ((info && info.heights) || []).map(x => [x.h, x.h + "p" + (x.bytes > 0 ? "  ·  ≈ " + Lib.sizeFmt(x.bytes) : "")])
  readonly property var langs: ((info && info.langs) || []).map(l => [l.lang, System.trackLabel("", l.lang) + (l.original ? " (" + qsTr("original") + ")" : "")])
  readonly property real bytes: !info ? 0 : mode === "audio" ? info.soundBytes : ((info.heights || []).find(x => x.h === toHeight) || { bytes: 0 }).bytes
  title: "Download"
  maxWidth: 560
  buttons: []
  closePolicy: job.busy ? C.Popup.NoAutoClose : C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
  beforeClose: () => { if (job.busy) { hideToBackground(); return false; } return true; }
  onClosed: if (job.looking) job.cancel()
  WebDownload {
    id: job
    onLooked: r => {
      if (!r.ok) { dlg.failed = r.error; return; }
      dlg.info = r;
      if (!r.picture) dlg.mode = "audio";
      const hs = r.heights.map(x => x.h);
      dlg.toHeight = hs.find(h => h <= 1080) || hs[hs.length - 1] || 0;   // (Full HD at first: higher is a choice)
      const l = r.langs.find(x => x.original) || r.langs[r.langs.length - 1]; dlg.lang = l ? l.lang : "";
    }
    onFinished: (ok, file, err) => {
      if (ok) dlg.made = file; else if (err !== qsTr("Cancelled")) dlg.failed = err;
      if (dlg.inBackground && dlg.ctl) dlg.ctl.convertEnded(dlg, ok ? qsTr("Downloaded: %1").arg(file.split(/[\\/]/).pop()) : qsTr("Could not download it: %1").arg(err));
    }
  }
  function look() { failed = ""; job.look(url, Settings.values.ytCookies || ""); }
  function start() {
    made = ""; failed = "";
    job.start({ url: url, mode: mode, height: toHeight, lang: lang, format: format, dir: folder, bytes: bytes, cookies: Settings.values.ytCookies || "" });
  }
  function hideToBackground() { inBackground = true; close(); ctl.osd(qsTr("Still working in the background: %1").arg(fileName)); }
  onOpened: if (!info && !job.busy) look()

  Column {
    width: parent.width; spacing: 12
    Row {
      width: parent.width; spacing: 12
      Rectangle {
        width: 128; height: 72; radius: Theme.radius; color: Theme.track; clip: true
        Image { anchors.fill: parent; fillMode: Image.PreserveAspectCrop; asynchronous: true; sourceSize.width: 256
                source: dlg.info && /^https?:/.test(dlg.info.thumb) ? dlg.info.thumb : "" }
        Icon { anchors.centerIn: parent; width: 22; height: 22; name: "download"; color: Theme.dim; visible: !(dlg.info && dlg.info.thumb) }
      }
      Column {
        width: parent.width - 140; spacing: 4; anchors.verticalCenter: parent.verticalCenter
        T { width: parent.width; text: dlg.fileName; textFormat: Text.PlainText; color: Theme.text; font.weight: Font.DemiBold; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
        T { width: parent.width; px: 12; color: Theme.muted; textFormat: Text.PlainText
            text: job.looking ? qsTr("Looking at what this link holds…") : dlg.info ? [dlg.info.by, Lib.shortFmt(dlg.info.duration)].filter(x => x).join(" · ") : "" }
      }
    }
    Column {   // the choices: locked while it works
      width: parent.width; spacing: 6
      visible: !!dlg.info
      enabled: !job.busy; opacity: enabled ? 1 : 0.45
      Segmented {
        visible: !!dlg.info && dlg.info.picture && dlg.info.sound
        options: [["video", qsTr("Video with sound")], ["audio", qsTr("Audio only")]]
        value: dlg.mode; onPicked: v => { dlg.mode = v; dlg.made = ""; }
      }
      SettingRow { label: "Quality"; shown: dlg.mode === "video" && dlg.heights.length > 0
                   Select { options: dlg.heights; value: dlg.toHeight; onPicked: v => { dlg.toHeight = v; dlg.made = ""; } } }
      SettingRow { label: "Format"; shown: dlg.mode === "audio"
                   Select { options: [["m4a", "M4A (AAC)"], ["mp3", "MP3"]]; value: dlg.format; onPicked: v => { dlg.format = v; dlg.made = ""; } } }
      SettingRow { label: "Language"; shown: dlg.langs.length > 1
                   Select { options: dlg.langs; value: dlg.lang; onPicked: v => { dlg.lang = v; dlg.made = ""; } } }
      FolderRow { label: "Save in"; path: "downloadDir"; fieldWidth: 190; fallback: dlg.ctl.library.downloadsDir(); ctl: dlg.ctl }
    }
    Rectangle {
      visible: job.busy || dlg.made !== ""
      width: parent.width; height: 6; radius: 3; color: Theme.track
      Rectangle { width: parent.width * (dlg.made !== "" ? 1 : job.progress); height: parent.height; radius: 3; color: Theme.accent }
    }
    T { width: parent.width; px: 12; wrapMode: Text.Wrap; elide: Text.ElideNone; textFormat: Text.PlainText
        visible: text !== ""; color: dlg.failed ? Theme.danger : dlg.made ? Theme.text : Theme.muted
        text: dlg.failed ? dlg.failed
            : dlg.made ? qsTr("Downloaded: %1").arg(dlg.made.split(/[\\/]/).pop()) + " (" + Lib.sizeFmt(System.fileSize(dlg.made)) + ")"
            : job.finishing ? qsTr("Almost done: making the file…")
            : job.busy ? qsTr("Downloading") + " · " + Math.round(job.progress * 100) + "%" + (job.speed > 0 ? " · " + Lib.sizeFmt(job.speed) + "/s" : "")
            : "" }
    T { width: parent.width; px: 12; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.muted; visible: !!dlg.info && !job.busy && !dlg.made
        text: qsTr("Only download what you are allowed to: your own videos, free videos, or with the maker's permission. Many sites don't allow it in their terms.") }
    Row {
      anchors.right: parent.right; spacing: 8
      Button { visible: dlg.made !== ""; text: qsTr("Show in folder"); kind: "ghost"; onClicked: dlg.ctl.library.reveal(dlg.made) }
      Button { visible: dlg.made !== ""; text: qsTr("Play"); kind: "ghost"; onClicked: { const f = dlg.made, c = dlg.ctl; dlg.done(null); c.addSources([f]); } }
      Button { visible: job.busy; text: qsTr("Run in background"); kind: "ghost"; onClicked: dlg.hideToBackground() }
      Button { text: job.busy ? qsTr("Stop") : qsTr("Close"); kind: "ghost"; onClicked: job.busy ? job.cancel() : dlg.done(null) }
      Button { visible: !dlg.info && dlg.failed !== ""; text: qsTr("Try again"); kind: "primary"; onClicked: dlg.look() }
      Button { visible: !!dlg.info && !job.busy && !dlg.made; text: qsTr("Download"); kind: "primary"; onClicked: dlg.start() }
    }
  }
}
