// #170: the right-click menu of a text field (cut, copy, paste, select all). Put it in the field, over its text.
import QtQuick
import QtQuick.Controls.Basic as C
import VLCR

MouseArea {
  id: root
  property var field: null          // the TextInput or TextEdit
  property var menu: null           // (while it is open)
  readonly property bool secret: !!field && field.echoMode !== undefined && field.echoMode !== TextInput.Normal
  acceptedButtons: Qt.RightButton
  cursorShape: Qt.IBeamCursor
  onClicked: m => { const p = mapToItem(null, m.x, m.y); open(p.x, p.y); }
  function act(fn) { return () => { field.forceActiveFocus(); fn(); }; }
  function open(x, y) {
    field.forceActiveFocus();
    field.persistentSelection = true;   // (a click on the menu takes the focus off the field)
    const some = field.selectedText !== "";
    menu = Qt.createComponent("ContextMenu.qml").createObject(C.Overlay.overlay, { items: [
      field.readOnly ? null : { label: qsTr("Cut"), kbd: "Ctrl + X", disabled: !some || secret, action: act(() => field.cut()) },
      { label: qsTr("Copy"), kbd: "Ctrl + C", disabled: !some || secret, action: act(() => field.copy()) },
      field.readOnly ? null : { label: qsTr("Paste"), kbd: "Ctrl + V", disabled: !field.canPaste, action: act(() => field.paste()) },
      { sep: true },
      { label: qsTr("Select all"), kbd: "Ctrl + A", disabled: !field.length, action: act(() => field.selectAll()) }] });
    menu.closed.connect(() => { menu = null; Qt.callLater(() => { if (field) field.persistentSelection = false; }); });
    menu.open(); menu.placeAt(x, y);
  }
}
