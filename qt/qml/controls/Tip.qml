// #168: a small label that shows what a button does after the mouse rests on it. A child of the button; it goes above it,
// under it near the top of the window, or beside it (side). Not on a phone (no mouse).
import QtQuick
import QtQuick.Controls.Basic as C
import VLCR

Loader {
  id: root
  property string text: ""
  property bool show: false        // the mouse is on the button
  property bool side: false        // to the right of it (the sidebar's icons)
  property int wait: 500
  property int maxWidth: 360
  readonly property bool shown: !!item && item.visible   // (testing)
  anchors.fill: parent
  active: show && text !== "" && !Theme.mobile
  sourceComponent: C.ToolTip {
    id: tip
    delay: root.wait; visible: root.show; timeout: -1
    readonly property bool below: root.mapToItem(null, 0, 0).y < implicitHeight + 10
    x: root.side ? root.width + 6 : Math.round((root.width - width) / 2)
    y: root.side ? Math.round((root.height - height) / 2) : below ? root.height + 6 : -height - 6
    margins: 6; leftPadding: 8; rightPadding: 8; topPadding: 4; bottomPadding: 5
    contentItem: T { text: root.text; px: 12; color: Theme.text; wrapMode: Text.Wrap; elide: Text.ElideNone
                     width: Math.min(implicitWidth, root.maxWidth) }
    contentWidth: Math.min(contentItem.implicitWidth, root.maxWidth)
    background: Rectangle { color: Theme.panel3; radius: 5; border.width: 1; border.color: Theme.line }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100 } }
    exit: Transition {}
  }
}
