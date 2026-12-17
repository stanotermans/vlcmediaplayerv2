// #165: add a channel list: the link to an .m3u, or a file. finished({ where, name }) or null.
import QtQuick
import QtQuick.Dialogs
import VLCR

DialogBox {
  id: dlg
  title: "Add a channel list"
  maxWidth: 520
  buttons: [{ label: "Cancel", value: null }, { label: "Add", primary: true, value: () => ({ where: where.text, name: name.text }) }]
  Column {
    width: parent.width; spacing: 6
    T { text: qsTr("Link or file"); font.weight: Font.DemiBold; color: Theme.text }
    Row {
      width: parent.width; spacing: 8
      TextField { id: where; width: parent.width - browse.width - 8; placeholder: "https://…/playlist.m3u"; onAccepted: if (text.trim()) dlg.done({ where: text, name: name.text }) }
      Button { id: browse; text: qsTr("Browse"); kind: "ghost"; onClicked: fileDlg.open() }
    }
    T { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; px: 12; color: Theme.muted
        text: qsTr("An .m3u list, for example from your TV or internet provider. Vela loads a link again once a day. Only use lists whose channels you may watch.") }
    Item { width: 1; height: 8 }
    Row { spacing: 4
      T { text: qsTr("Name"); font.weight: Font.DemiBold; color: Theme.text }
      T { text: qsTr("(optional)"); color: Theme.muted } }
    TextField { id: name; width: parent.width; onAccepted: if (where.text.trim()) dlg.done({ where: where.text, name: text }) }
  }
  FileDialog { id: fileDlg; title: qsTr("Add a channel list"); nameFilters: [qsTr("Channel lists") + " (*.m3u *.m3u8)"]; onAccepted: where.text = String(selectedFile) }
  onOpened: {
    const l = System.clipboardLinks();   // #170 (one link to a list)
    if (!where.text && /^https?:\/\/\S*\.m3u\S*$/i.test(l)) { where.text = l; where.input.selectAll(); }
    where.input.forceActiveFocus();
  }
}
