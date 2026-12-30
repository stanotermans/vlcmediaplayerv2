// #165: TV channels: the channels of a channel list (.m3u), by group, with a search and favourites. The lists are added
// here (a link or a file) or by an extension. Channels.cpp holds them; they are not part of the library.
import QtQuick
import QtQuick.Controls.Basic as C
import VLCR

Item {
  id: root
  property var ctl: null
  readonly property bool narrow: ctl.phone || width < 760        // no column of groups: a second choice at the top instead
  readonly property var info: Channels.lists.find(l => l.id === Channels.list) || null
  readonly property bool none: !Channels.lists.length && !Channels.favourites
  property alias grid: grid       // (testing)
  property alias search: search

  Component.onCompleted: { Channels.syncExtensions(Extensions.channels); Channels.setList(Channels.list); }
  Connections {
    target: Extensions
    function onChanged() { const had = Channels.list; Channels.syncExtensions(Extensions.channels); if (Channels.list !== had || !had) Channels.setList(Channels.list); }
  }
  Connections {
    target: Channels
    function onAdded(id, ok, error) { root.ctl.osd(ok ? qsTr("%1 channels added").arg(Channels.total) : error); }
    function onFilterChanged() { grid.contentY = -grid.topMargin; }
  }
  readonly property var listChoices: (Channels.favourites ? [["fav", qsTr("Favorites")]] : []).concat(Channels.lists.map(l => [l.id, l.name]))
  readonly property var groupChoices: [["", qsTr("All channels")]].concat(Channels.groups.map(g => [g.name, g.name + " (" + g.count + ")"]))

  TextEdit { id: clip; visible: false }   // (the clipboard)
  function addList() {
    ctl.dialog("dialogs/AddChannels.qml", {}, r => {
      if (!r || !r.where.trim()) return;
      ctl.osd(Channels.add(r.where, r.name) ? qsTr("Loading the channel list…") : qsTr("Enter the link to an .m3u list, or choose a file"));
    });
  }
  function play(row) { const it = Channels.item(row); if (it.src) ctl.playItem(it, Channels.around(row, 500)); }
  function channelMenu(row, x, y) {
    const it = Channels.item(row); if (!it.src) return;
    ctl.menu([{ label: qsTr("Play"), icon: "play", accent: true, action: () => play(row) },
              ctl.newWindowEntry([it]),   // #168
              { label: Channels.isFavourite(it.src) ? qsTr("Remove from favorites") : qsTr("Add to favorites"), icon: "star", action: () => Channels.toggleFavourite(it) },
              { label: qsTr("Copy link"), icon: "link", action: () => { clip.text = it.src; clip.selectAll(); clip.copy(); ctl.osd(qsTr("Link copied")); } }], x, y);
  }
  function moreMenu(x, y) {
    const l = info;
    ctl.menu([{ label: qsTr("Add a channel list…"), icon: "plus", action: addList },
              { label: qsTr("Find lists in Extensions…"), icon: "puzzle", action: () => ctl.openSettings("extensions") },
              { sep: true },
              { label: qsTr("Show logos"), icon: "ph_video", checked: Settings.values.tvLogos !== false, action: () => Settings.set("tvLogos", Settings.values.tvLogos === false) },
              l ? { label: qsTr("Load this list again"), icon: "refresh", action: () => Channels.refresh(l.id) } : null,
              l && !l.ext ? { label: qsTr("Rename this list…"), icon: "general", action: () => ctl.dialog("dialogs/Ask.qml", { title: "Rename this list", mode: "prompt", value: l.name }, v => { if (v) Channels.rename(l.id, v); }) } : null,
              l && !l.ext ? { label: qsTr("Remove this list"), icon: "trash", danger: true, action: () => Channels.remove(l.id) } : null], x, y);
  }

  Item {   // the toolbar, like the library's
    id: toolbar
    anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 12; rightMargin: 12 }
    height: 56
    Row {
      id: tl
      anchors { left: parent.left; leftMargin: root.ctl.compact ? 0 : 18; verticalCenter: parent.verticalCenter }
      spacing: 6
      IconButton { html: "navBack"; tip: qsTr("Back"); opacity: root.ctl.nav.back.length ? 1 : 0.35; onClicked: root.ctl.goBack() }
      IconButton { html: "navFwd"; visible: !root.ctl.compact; tip: qsTr("Forward"); opacity: root.ctl.nav.fwd.length ? 1 : 0.35; onClicked: root.ctl.goFwd() }
      T { text: qsTr("TV channels"); px: root.ctl.phone ? 18 : 14; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter; leftPadding: 6 }
    }
    Row {
      id: tr
      anchors { right: parent.right; rightMargin: root.ctl.compact ? 0 : 18; verticalCenter: parent.verticalCenter }
      spacing: 6
      T { visible: !root.narrow && !root.none; text: Channels.count === 1 ? qsTr("1 channel") : qsTr("%1 channels").arg(Channels.count); color: Theme.muted; px: 12; anchors.verticalCenter: parent.verticalCenter; rightPadding: 6 }
      TextField {
        id: search
        visible: !root.none
        width: root.narrow ? 130 : 230; height: root.ctl.phone ? 38 : 30; color: Theme.panel2; border.color: input.activeFocus ? Theme.accent : "transparent"
        placeholder: "Search"; iconLeft: 20
        Icon { x: 9; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; name: "search"; color: Theme.muted }
        input.onTextEdited: Channels.query = input.text
      }
      IconButton { anchors.verticalCenter: parent.verticalCenter; name: "plus"; tip: qsTr("Add a channel list"); visible: !root.none; onClicked: root.addList() }
      IconButton { id: more; anchors.verticalCenter: parent.verticalCenter; html: "moreBtn"; tip: qsTr("More"); onClicked: { const p = more.mapToItem(null, more.width, more.height); root.moreMenu(p.x - 260, p.y + 4); } }
    }
    Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.line }
  }

  Row {   // narrow: the list and the group as two choices
    id: picks
    visible: root.narrow && !root.none
    anchors { left: parent.left; right: parent.right; top: toolbar.bottom; margins: 12; topMargin: 10 }
    height: visible ? 32 : 0; spacing: 8
    Select { width: (parent.width - 8) / 2; options: root.listChoices; value: Channels.list; onPicked: v => { Channels.list = v; value = Qt.binding(() => Channels.list); } }
    Select { width: (parent.width - 8) / 2; options: root.groupChoices; value: Channels.group; onPicked: v => { Channels.group = v; value = Qt.binding(() => Channels.group); } }
  }

  Item {   // the lists and the groups
    id: left
    visible: !root.narrow && !root.none
    anchors { left: parent.left; top: toolbar.bottom; bottom: parent.bottom; leftMargin: 30; topMargin: 14 }
    width: visible ? 210 : 0
    Select { id: pick; width: parent.width; options: root.listChoices; value: Channels.list; onPicked: v => { Channels.list = v; value = Qt.binding(() => Channels.list); } }
    ListView {
      anchors { left: parent.left; right: parent.right; top: pick.bottom; topMargin: 8; bottom: parent.bottom }
      clip: true; boundsBehavior: Flickable.StopAtBounds; bottomMargin: 20
      model: [{ name: "", count: Channels.total }].concat(Channels.groups)
      C.ScrollBar.vertical: ScrollBar {}
      WheelScroll {}
      delegate: Rectangle {
        id: gr
        required property var modelData
        readonly property bool on: Channels.group === modelData.name
        width: ListView.view.width - 10; height: 32; radius: Theme.radius
        color: on ? Theme.accentSoft : ga.containsMouse ? Theme.panel2 : "transparent"
        Accessible.role: Accessible.Button; Accessible.name: gl.text
        T { id: gl; anchors { left: parent.left; leftMargin: 10; right: gn.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: gr.modelData.name || qsTr("All channels"); color: gr.on ? Theme.text : Theme.text2 }
        T { id: gn; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: gr.modelData.count; px: 11; color: Theme.muted }
        MouseArea { id: ga; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Channels.group = gr.modelData.name }
      }
    }
  }

  T {   // the list could not be refreshed: its last copy shows
    id: warn
    visible: !!root.info && root.info.error !== "" && Channels.total > 0
    anchors { left: grid.left; leftMargin: 8; right: parent.right; rightMargin: 30; top: picks.visible ? picks.bottom : toolbar.bottom; topMargin: visible ? 10 : 0 }
    height: visible ? implicitHeight : 0
    text: visible ? qsTr("%1. These are the channels from the last time.").arg(root.info.error) : ""; px: 12; color: Theme.danger
  }
  GridView {
    id: grid
    anchors { left: left.visible ? left.right : parent.left; leftMargin: root.narrow ? 4 : 14; right: parent.right; rightMargin: root.narrow ? 4 : 22; top: warn.bottom; bottom: parent.bottom }
    readonly property int cols: Math.max(2, Math.floor(width / 172))
    cellWidth: Math.floor(width / cols); cellHeight: Math.round((cellWidth - 16) * 9 / 16) + 50
    topMargin: 14; bottomMargin: root.ctl.phone ? 16 : 140; cacheBuffer: 200
    clip: true; boundsBehavior: Flickable.StopAtBounds
    visible: !root.none
    model: Channels
    C.ScrollBar.vertical: ScrollBar {}
    WheelScroll {}
    delegate: Item {
      id: ch
      required property int index
      required property string name
      required property string url
      required property string logo
      required property string group
      required property bool fav
      readonly property bool on: !!root.ctl.current && root.ctl.current.src === url
      width: grid.cellWidth; height: grid.cellHeight
      Accessible.role: Accessible.Button; Accessible.name: name
      Rectangle {
        id: tile
        x: 8; width: parent.width - 16; height: Math.round(width * 9 / 16)
        radius: 8; clip: true
        color: pic.status === Image.Ready ? "#5b6069" : Theme.panel2   // (a middle grey: logos are made for light and for dark backgrounds)
        border.width: ch.on || ca.containsMouse ? 2 : 0; border.color: ch.on ? Theme.accent : Theme.panel3
        T { anchors.centerIn: parent; visible: pic.status !== Image.Ready; px: 22; font.weight: Font.DemiBold; color: Theme.dim
            text: ch.name.replace(/\([^)]*\)|\[[^\]]*\]/g, " ").replace(/[^A-Za-z0-9\u00c0-\uffff ]/g, "").split(" ").filter(w => w).slice(0, 2).map(w => w[0].toUpperCase()).join("") }
        Image {
          id: pic
          anchors { fill: parent; margins: 14 }
          source: Settings.values.tvLogos !== false ? ch.logo : ""; asynchronous: true; cache: true
          fillMode: Image.PreserveAspectFit; sourceSize: Qt.size(280, 160)
        }
      }
      T { x: 10; y: tile.height + 7; width: parent.width - 20; text: ch.name; color: ch.on ? Theme.accent : Theme.text; textFormat: Text.PlainText }
      T { x: 10; y: tile.height + 25; width: parent.width - 20; text: ch.group; px: 11; color: Theme.muted; textFormat: Text.PlainText }
      MouseArea {
        id: ca
        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: m => { if (m.button === Qt.RightButton) { const p = mapToItem(null, m.x, m.y); root.channelMenu(ch.index, p.x, p.y); } else root.play(ch.index); }
        onPressAndHold: m => { const p = mapToItem(null, m.x, m.y); root.channelMenu(ch.index, p.x, p.y); }
      }
      Rectangle {
        visible: ch.fav || ca.containsMouse || sa.containsMouse
        anchors { right: tile.right; top: tile.top; margins: 6 }
        width: 28; height: 28; radius: 14; color: "#99000000"
        Accessible.role: Accessible.Button; Accessible.name: ch.fav ? qsTr("Remove from favorites") : qsTr("Add to favorites")
        Icon { anchors.centerIn: parent; width: 15; height: 15; name: "star"; filled: ch.fav; color: ch.fav ? Theme.accent : "#ffffff" }
        MouseArea { id: sa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Channels.toggleFavourite(Channels.item(ch.index)) }
      }
    }
  }
  Column {   // loading, an error, or nothing found
    visible: !root.none && Channels.count === 0
    anchors.centerIn: grid; width: Math.min(420, grid.width - 32); spacing: 12
    readonly property bool busy: !!root.info && root.info.busy && Channels.total === 0
    T { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.muted
        text: parent.busy ? qsTr("Loading the channel list…") : Channels.total === 0 && root.info && root.info.error ? root.info.error : Channels.list === "fav" && !Channels.total ? qsTr("No favorites yet. Click the star on a channel.") : qsTr("No channels found") }
    Button { anchors.horizontalCenter: parent.horizontalCenter; visible: !parent.busy && Channels.total === 0 && !!root.info; text: qsTr("Try again"); onClicked: Channels.refresh(root.info.id) }
  }

  Column {   // no lists yet
    visible: root.none
    anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.verticalCenter; verticalCenterOffset: 20 }
    width: Math.min(460, parent.width - 40); spacing: 14
    Icon { anchors.horizontalCenter: parent.horizontalCenter; width: 64; height: 64; html: "view_tv"; strokeWidth: 1.1; color: Theme.accent }
    T { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Watch TV channels"); px: 18; font.weight: Font.Medium; color: Theme.text }
    T { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.muted
        text: qsTr("Add the channel list (.m3u) of your provider, or get a list of free public channels under Extensions.") }
    Grid {
      anchors.horizontalCenter: parent.horizontalCenter
      columns: root.ctl.phone ? 1 : 2; spacing: 8
      Button { text: qsTr("Add a channel list"); kind: "primary"; onClicked: root.addList() }
      Button { text: qsTr("Open Extensions"); onClicked: root.ctl.openSettings("extensions") }
    }
  }
}
