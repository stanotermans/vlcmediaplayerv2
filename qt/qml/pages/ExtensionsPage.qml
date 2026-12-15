// Settings → Extensions (#163): the installed extensions (on / off, update, remove), the catalog (one click), installing
// a .velaext file (or dropping it here) and where to find more. Extensions hold data only: themes, SoundFonts, fonts and stations.
import QtQuick
import QtQuick.Dialogs
import VLCR
import "../Lib.js" as Lib

Column {
  id: page
  property var ctl: null
  width: parent ? parent.width : 600
  property string message: ""
  property bool failed: false
  function say(text, bad) { message = text; failed = !!bad; }
  function typeLabel(t) { return ({ themes: qsTr("Themes"), soundfonts: qsTr("SoundFonts"), fonts: qsTr("Fonts"), stations: qsTr("Stations"), channels: qsTr("Channel lists") })[t] || t; }
  function installed(id) { return Extensions.installed.find(e => e.id === id); }
  function installPath(file) {
    const r = Extensions.installFile(file);
    if (r.ok) say(r.updated ? qsTr("%1 updated to %2").arg(r.name).arg(r.version) : qsTr("%1 installed").arg(r.name));
    else say(r.error, true);
  }
  Component.onCompleted: if (Extensions.catalogState === "" || Extensions.catalogState !== "ok") Extensions.fetchCatalog()
  Connections {
    target: Extensions
    function onDone(ok, id, error) { const e = page.installed(id); if (ok) page.say(qsTr("%1 installed").arg(e ? e.name : id)); else page.say(error, true); }
  }

  Section {
    title: "Installed"
    Column {
      readonly property string searchLabel: "Extensions"
      width: parent.width; spacing: 6; topPadding: 6; bottomPadding: 6
      Repeater {
        model: Extensions.installed
        Rectangle {
          required property var modelData
          readonly property var newer: Extensions.catalog.find(c => c.id === modelData.id && Extensions.compareVersions(c.version || "0", modelData.version) > 0)
          width: parent.width; height: col.implicitHeight + 20; radius: Theme.radius; color: Theme.track
          Column {
            id: col; x: 12; y: 10; width: parent.width - 24 - side.width - 12; spacing: 3
            Row { spacing: 8
              T { text: modelData.name; color: modelData.enabled ? Theme.text : Theme.muted; font.weight: Font.DemiBold }
              T { text: modelData.version + (modelData.author ? " · " + modelData.author : ""); color: Theme.muted; px: 12; anchors.baseline: parent.children[0].baseline } }
            T { width: parent.width; visible: !!modelData.description; text: modelData.description || ""; color: Theme.text2; px: 12; wrapMode: Text.Wrap; elide: Text.ElideNone }
            T { text: modelData.types.map(page.typeLabel).join(" · "); color: Theme.dim; px: 11 }
          }
          Row {
            id: side; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } spacing: 6
            Button { visible: !!parent.parent.newer; text: qsTr("Update"); kind: "primary"; enabled: Extensions.downloading === ""; onClicked: Extensions.installFromCatalog(modelData.id) }
            Toggle { anchors.verticalCenter: parent.verticalCenter; checked: modelData.enabled; onToggled: on => Extensions.setEnabled(modelData.id, on) }
            IconButton { name: "trash"; tip: qsTr("Remove"); onClicked: { const n = modelData.name; if (Extensions.remove(modelData.id)) page.say(qsTr("%1 removed").arg(n)); } }
          }
        }
      }
      Column {   // .empty-ext
        visible: !Extensions.installed.length
        width: parent.width; spacing: 8; topPadding: 24; bottomPadding: 18
        Icon { anchors.horizontalCenter: parent.horizontalCenter; width: 40; height: 40; strokeWidth: 1.2; name: "puzzle"; color: Theme.muted }
        T { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("No extensions installed."); color: Theme.muted }
        T { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Install one below, or drop a .velaext file here."); px: 12; color: Theme.muted }
      }
      Row { spacing: 8; topPadding: 6; visible: SettingsSearch.q === ""
        Button { text: qsTr("Install from file…"); kind: "ghost"; onClicked: fileDlg.open() }
        Button { text: qsTr("Find more extensions"); kind: "ghost"; onClicked: Qt.openUrlExternally(Extensions.browseUrl()) } }
      T { width: parent.width; visible: page.message !== ""; text: page.message; px: 12; color: page.failed ? Theme.danger : Theme.accent; wrapMode: Text.Wrap; elide: Text.ElideNone; topPadding: 4 }
    }
  }
  Section {
    title: "Get extensions"
    last: true
    Column {
      readonly property string searchLabel: "Get extensions"
      width: parent.width; spacing: 6; topPadding: 6; bottomPadding: 6
      T { visible: Extensions.catalogState === "loading"; text: qsTr("Loading…"); color: Theme.muted; px: 12 }
      Row { spacing: 8; visible: Extensions.catalogState !== "ok" && Extensions.catalogState !== "loading" && Extensions.catalogState !== ""
        T { text: Extensions.catalogState; color: Theme.danger; px: 12; anchors.verticalCenter: parent.verticalCenter }
        Button { text: qsTr("Try again"); kind: "ghost"; onClicked: Extensions.fetchCatalog() } }
      Repeater {
        model: Extensions.catalog
        Rectangle {
          required property var modelData
          readonly property var have: page.installed(modelData.id)
          width: parent.width; height: cc.implicitHeight + 20; radius: Theme.radius; color: Theme.panel2
          Column {
            id: cc; x: 12; y: 10; width: parent.width - 24 - btn.width - 12; spacing: 3
            Row { spacing: 8
              T { text: modelData.name; color: Theme.text; font.weight: Font.DemiBold }
              T { text: (modelData.version || "") + (modelData.author ? " · " + modelData.author : "") + (modelData.size ? " · " + Lib.sizeFmt(modelData.size) : ""); color: Theme.muted; px: 12; anchors.baseline: parent.children[0].baseline } }
            T { width: parent.width; text: modelData.description || ""; color: Theme.text2; px: 12; wrapMode: Text.Wrap; elide: Text.ElideNone }
            T { text: (modelData.types || []).map(page.typeLabel).join(" · "); color: Theme.dim; px: 11 }
          }
          Button {
            id: btn; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
            readonly property bool newer: !!parent.have && Extensions.compareVersions(modelData.version || "0", parent.have.version) > 0
            text: Extensions.downloading === modelData.id ? qsTr("Installing…") : !parent.have ? qsTr("Install") : newer ? qsTr("Update") : qsTr("Installed")
            kind: !parent.have || newer ? "primary" : "ghost"
            enabled: Extensions.downloading === "" && (!parent.have || newer)
            onClicked: Extensions.installFromCatalog(modelData.id)
          }
        }
      }
      Note { visible: SettingsSearch.q === ""
             text: qsTr("Extensions add colour themes, SoundFonts for MIDI, fonts for subtitles and radio or TV stations. They hold no programs, only that data. Anyone can make one: see “Find more extensions”.") }
    }
  }
  FileDialog { id: fileDlg; nameFilters: [qsTr("Vela Player extensions") + " (*.velaext extension.json)"]; onAccepted: page.installPath(page.ctl.library.toLocal(selectedFile)) }
  DropArea {   // a .velaext dropped on the page
    parent: page.parent; anchors.fill: parent
    keys: ["text/uri-list"]
    onDropped: drop => { for (const u of drop.urls) { const f = page.ctl.library.toLocal(u); if (/\.velaext$|extension\.json$/i.test(f)) page.installPath(f); } }
  }
}
