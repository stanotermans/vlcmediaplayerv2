// Settings → Subtitles (v2.x panels.js "subtitles"): tracks and languages, appearance with a preview, the
// OpenSubtitles account, lyrics, and your own subtitle fonts.
import QtQuick
import QtQuick.Dialogs
import VLCR
import "../Lib.js" as Lib

Column {
  id: page
  property var ctl: null
  width: parent ? parent.width : 600
  Section {
    title: "Tracks and languages"
    SettingRow { label: "Load subtitles automatically"; info: "Loads .srt/.ass files with the same name as the video."; Toggle { path: "subAuto" } }
    SettingRow { label: "Character set of subtitle files"; info: "For subtitle files that aren't saved as UTF-8 (often older Spanish, French, Russian or Arabic subtitles): Automatic uses UTF-8 when the file is, else your system's own. Choose another when letters come out wrong."   // #158
                 Select { width: 220; path: "subEncoding"; options: [["auto", "Automatic"], ["1252", "Western (Windows-1252)"], ["1250", "Central European (1250)"], ["1251", "Cyrillic (1251)"], ["1253", "Greek (1253)"], ["1254", "Turkish (1254)"], ["1255", "Hebrew (1255)"], ["1256", "Arabic (1256)"], ["1257", "Baltic (1257)"], ["1258", "Vietnamese (1258)"], ["utf8", "UTF-8"]] } }
    SettingRow { label: "Preferred language"; info: "Embedded subtitles in this language are selected automatically."; TextField { path: "subLang"; placeholder: "e.g. en, nl" } }
  }
  Section {
    title: "Appearance"
    SettingRow { label: "Font"; info: "Your own fonts, followed by every font installed on this computer."; FontSelect { ctl: page.ctl } }
    Slider { label: "Size"; min: 50; max: 250; path: "subSize"; fmt: v => v + "%" }
    SettingRow { label: "Text color"; ColorField { path: "subColor" } }
    SettingRow { label: "Outline color"; ColorField { path: "subOutline" } }
    Slider { label: "Background opacity"; min: 0; max: 100; path: "subBg"; fmt: v => v + "%" }
    SettingRow { label: "Drop shadow"; info: "A dark shadow behind the letters. Set the background opacity to 0% for subtitles without a box."
                 Toggle { path: "subShadow" } }
    Rectangle {   // .subpreview
      visible: SettingsSearch.q === ""
      width: parent.width; height: 90; radius: 8
      gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "#3a4a5a" } GradientStop { position: 1; color: "#1d2a1d" } }
      Rectangle {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 12 }
        width: pv.implicitWidth + 16; height: pv.implicitHeight + 2; radius: 3
        color: Qt.rgba(0, 0, 0, (Settings.values.subBg ?? 60) / 100)
        Text { id: pv; anchors.centerIn: parent; text: qsTr("Subtitle preview"); font.family: Settings.values.subFont || "Segoe UI"
               font.pixelSize: 18 * (Settings.values.subSize || 100) / 100; color: Settings.values.subColor || "#ffffff"
               style: Text.Outline; styleColor: Settings.values.subOutline || "#0c0c0c" }
      }
    }
    Item { width: 1; height: 6 }
  }
  Section {   // #132
    id: liveSec
    title: "Live subtitles (Whisper)"
    readonly property LiveSubs live: page.ctl.sb.live
    readonly property var models: { liveSec.live.modelsVersion; return liveSec.live.models(); }
    property string failed: ""
    Component.onCompleted: liveSec.live.probeBackend()
    function mb(b) { return Math.round(b / 1048576); }
    Connections { target: liveSec.live; function onError(text) { liveSec.failed = text; } }
    Note { visible: !liveSec.live.available; text: liveSec.live.unavailableReason }
    Note { text: qsTr("Whisper listens to what plays and writes what is said as subtitles, in about 100 languages. It runs on this computer: nothing is sent anywhere. Start it with Shift+V, or under Subtitles in the player. It needs a model, downloaded once.") }
    Repeater {
      model: liveSec.models
      SettingRow {
        required property var modelData
        label: modelData.label
        info: modelData.size + " MB"
        readonly property bool loading: liveSec.live.downloading === modelData.id
        Row {
          spacing: 8
          Column {   // #174: how far, and how fast
            visible: loading; anchors.verticalCenter: parent.verticalCenter; spacing: 5; width: 210
            T { width: parent.width; color: Theme.muted; px: 12; horizontalAlignment: Text.AlignRight
                text: liveSec.live.downloadState === "load" ? liveSec.mb(liveSec.live.gotBytes) + " / " + liveSec.mb(liveSec.live.totalBytes) + " MB" + (liveSec.live.speed > 0 ? " · " + (liveSec.live.speed / 1048576).toFixed(1) + " MB/s" : "")
                    : liveSec.live.downloadState === "retry" ? qsTr("Connection lost, trying again…") : qsTr("Connecting…") }
            Rectangle { width: parent.width; height: 4; radius: 2; color: Theme.panel3
                        Rectangle { width: parent.width * liveSec.live.progress; height: 4; radius: 2; color: Theme.accent } }
          }
          Button { visible: loading; text: qsTr("Cancel"); kind: "ghost"; onClicked: liveSec.live.cancelDownload() }
          Button { visible: !modelData.have && !loading; enabled: liveSec.live.available && liveSec.live.downloading === ""
                   text: qsTr("Download"); kind: "ghost"; onClicked: { liveSec.failed = ""; liveSec.live.download(modelData.id); } }
          Row {   // (the one in use: a mark, not a button)
            visible: modelData.have && Settings.values.liveModel === modelData.id; spacing: 6; anchors.verticalCenter: parent.verticalCenter; rightPadding: 8
            Icon { name: "check"; width: 15; height: 15; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
            T { text: qsTr("In use"); color: Theme.accent; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
          }
          Button { visible: modelData.have && Settings.values.liveModel !== modelData.id; text: qsTr("Use")
                   onClicked: Settings.set("liveModel", modelData.id) }
          Button { visible: modelData.have; text: qsTr("Remove"); kind: "ghost"; danger: true; onClicked: liveSec.live.removeModel(modelData.id) }
        }
      }
    }
    T { visible: liveSec.failed !== ""; width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.danger; text: liveSec.failed; bottomPadding: 6 }
    SettingRow { label: "Language"; info: "The language that is spoken. Detecting it takes a moment at the start."
                 Select { path: "liveLang"; options: Lib.LIVE_LANGS } }
    SettingRow { label: "Translate into English"; info: "Whisper writes the subtitles in English, whatever language is spoken."; Toggle { path: "liveTranslate" } }
    Note { visible: liveSec.live.available && liveSec.live.backend !== ""
           text: qsTr("Compute backend: %1").arg(liveSec.live.backend) }
    Note { visible: liveSec.live.available && liveSec.live.backend !== "" && !liveSec.live.usingGpu && (Settings.values.liveModel || "").indexOf("large") === 0
           color: Theme.danger
           text: qsTr("Running a large model on the processor may not keep up with playback. Use a smaller model.") }
  }
  Section {   // #138
    id: readSec
    title: "Read aloud"
    readonly property var ra: page.ctl.readAloud
    Note { text: qsTr("The computer's own voices read the subtitles aloud, also the live subtitles. On Windows these are the narrator voices; more come with a language pack (Settings → Time & language → Speech). Nothing is sent anywhere. Turn it on and off with T.") }
    SettingRow { label: "Read subtitles aloud"; Toggle { path: "readAloud" } }
    SettingRow { label: "Voice"; shown: !!readSec.ra
                 Select { width: 260; path: "readVoice"; options: readSec.ra ? readSec.ra.voiceOptions : [["", "System default"]] } }
    SettingRow { label: "Speed"; info: "From slow (−10) to fast (10)."
                 Select { path: "readRate"; options: [[-6, "Slow"], [-3, "A little slower"], [0, "Normal"], [3, "A little faster"], [6, "Fast"], [10, "Fastest"]] } }
    SettingRow { label: "Voice volume"; Select { path: "readVolume"; options: [[50, "50 %"], [75, "75 %"], [100, "100 %"]] } }
    SettingRow { label: "Film sound while reading"; info: "How loud the film itself stays while a line is read."
                 Select { path: "readDuck"; options: [[100, "Unchanged"], [60, "60 %"], [40, "40 %"], [20, "20 %"], [0, "Silent"]] } }
  }
  Section {
    title: "Online subtitles (OpenSubtitles)"
    OsAccount { subs: page.ctl.subs; readonly property string searchLabel: "OpenSubtitles" }
  }
  Section {
    title: "Lyrics"
    SettingRow { label: "Load lyrics (.lrc) automatically"; info: "Loads a .lrc file with the same name as the song, also when subtitles are not loaded automatically."; Toggle { path: "lrcAuto" } }
    SettingRow { label: "Show lyrics full-screen for music"; info: "Shows the lyrics large, following the song. Off: lyrics appear as subtitles. For videos, .lrc files are always shown as subtitles."; Toggle { path: "lyricsView" } }
    Slider { label: "Lyrics text size"; min: 50; max: 300; path: "lyricsSize"; fmt: v => v + "%" }
    Note { text: qsTr("Separate from the subtitle size above. Lyrics shown as subtitles use the subtitle size.") }
  }
  Section {
    title: "Your fonts"
    last: true
    Column {   // .folderlist
      readonly property string searchLabel: "Your fonts"
      width: parent.width; spacing: 4; topPadding: 6; bottomPadding: 6
      Repeater {
        model: Settings.values.customFonts || []
        Rectangle {   // .folderitem
          required property var modelData
          width: parent.width; height: 36; radius: Theme.radius; color: Theme.track
          Row { x: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 10
            Icon { name: "subtitle"; color: Theme.text2; anchors.verticalCenter: parent.verticalCenter }
            Text { text: modelData.name; font.family: modelData.name; font.pixelSize: 13; color: Theme.text2; anchors.verticalCenter: parent.verticalCenter } }
          IconButton { anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } name: "trash"; tip: qsTr("Remove")
                       onClicked: { Settings.set("customFonts", Settings.values.customFonts.filter(x => x.file !== modelData.file)); page.ctl.subs.removeFont(modelData.file);
                                    if (Settings.values.subFont === modelData.name) Settings.set("subFont", "Segoe UI"); } }
        }
      }
      Note { visible: !(Settings.values.customFonts || []).length && SettingsSearch.q === ""
             text: qsTr("Add .ttf, .otf or .woff files to use them for subtitles. They are copied into the app, so you can delete the originals.") }
    }
    Row { topPadding: 10; bottomPadding: 10; visible: SettingsSearch.q === ""
          Button { text: qsTr("Add font file…"); kind: "primary"; onClicked: fontDlg.open() } }
    FileDialog {
      id: fontDlg; fileMode: FileDialog.OpenFiles; nameFilters: [qsTr("Fonts") + " (*.ttf *.otf *.woff *.woff2)"]
      onAccepted: {
        const ok = page.ctl.subs.addFonts(selectedFiles.map(u => u.toString()));
        if (!ok.length) return page.ctl.osd(qsTr("Not a valid font file: %1").arg(selectedFiles[0].toString().split("/").pop()));
        Settings.set("customFonts", (Settings.values.customFonts || []).concat(ok));
        Settings.set("subFont", ok[0].name);
      }
    }
  }
}
