// .frow: a setting's label (with an optional ⓘ) on the left and its control on the right, at least 42px high.
// A click on ⓘ (or Enter / Space) opens the explanation in a panel under the row (#56); again or Escape closes it.
// popover: the explanation floats over the window (above the row in the lower half, by the buttons), one at a time, so the
// window doesn't jump or push its buttons away (#150: the convert window).
import QtQuick
import QtQuick.Controls.Basic as C
import VLCR

Column {
  id: root
  property string label: ""
  property string info: ""
  default property alias control: holder.data
  property bool infoOpen: false
  property bool popover: false
  readonly property alias popItem: pop   // (testing)
  onInfoOpenChanged: if (infoOpen && popover) {
    if (parent) for (const s of parent.children) if (s !== root && s.popover && s.infoOpen) s.infoOpen = false;   // one at a time
    placePop();
  }
  onVisibleChanged: if (!visible) infoOpen = false
  function placePop() {
    let o = C.Overlay.overlay;                     // (asked here, where the row is in its window: over the dialog)
    if (!o) { o = root; while (o.parent) o = o.parent; }
    pop.parent = o;
    const below = rowItem.mapToItem(o, 0, rowItem.height + 2), above = rowItem.mapToItem(o, 0, -2);
    pop.x = below.x;
    // under the row; a row in the lower half (the buttons are below it) or without room: above it
    pop.y = (below.y > o.height / 2 || below.y + pop.height > o.height - 8) && above.y - pop.height >= 8 ? above.y - pop.height : below.y;
  }
  property bool shown: true                       // false: not on this system
  readonly property string searchLabel: label
  visible: shown && SettingsSearch.match(label)
  width: parent ? parent.width : 400
  Item {
    id: rowItem
    width: root.width
    height: Math.max(42, holder.childrenRect.height + 8, lbl.implicitHeight + 8)
    Row {
      anchors.verticalCenter: parent.verticalCenter
      spacing: 8
      T { id: lbl; text: qsTr(root.label); color: Theme.text2; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, root.width - holder.childrenRect.width - 40) }
      Item {
        id: infoBtn
        visible: root.info !== ""
        width: 15; height: 15; anchors.verticalCenter: parent.verticalCenter
        activeFocusOnTab: visible
        Accessible.role: Accessible.Button; Accessible.name: qsTr("More information")
        Keys.onPressed: e => { if (e.key === Qt.Key_Return || e.key === Qt.Key_Space || (e.key === Qt.Key_Escape && root.infoOpen)) { root.infoOpen = !root.infoOpen; e.accepted = true; } }
        Icon { anchors.fill: parent; name: "info"; color: root.infoOpen || ia.containsMouse ? Theme.accent : Theme.dim }
        MouseArea { id: ia; anchors.fill: parent; anchors.margins: -3; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.infoOpen = !root.infoOpen }
        Rectangle { anchors.fill: parent; anchors.margins: -2; radius: width; color: "transparent"; border.width: 2; border.color: Theme.accent; visible: infoBtn.activeFocus }
      }
    }
    Item { id: holder; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; width: childrenRect.width; height: childrenRect.height }
  }
  Rectangle {   // the popover (#150)
    id: pop
    visible: root.popover && root.infoOpen && root.visible
    z: 1000
    width: root.width; height: popNote.implicitHeight + 20
    radius: Theme.radius; color: Theme.panel2; border.width: 1; border.color: Theme.accent
    T { id: popNote; x: 12; y: 10; width: parent.width - 24; text: qsTr(root.info); wrapMode: Text.Wrap; elide: Text.ElideNone
        px: 12.5; lineHeight: 1.5; color: Theme.text }
    MouseArea { anchors.fill: parent; onClicked: root.infoOpen = false }   // (a click on it closes it)
  }
  Rectangle {   // .frow-note
    visible: root.infoOpen && !root.popover
    width: root.width; height: visible ? note.implicitHeight + 20 : 0
    radius: Theme.radius; color: Theme.panel2; border.width: 1; border.color: Theme.line
    T { id: note; x: 12; y: 10; width: parent.width - 24; text: qsTr(root.info); wrapMode: Text.Wrap; elide: Text.ElideNone
        px: 12.5; lineHeight: 1.5; color: Theme.text }
  }
  Item { width: 1; height: root.infoOpen && !root.popover ? 8 : 0 }
}
