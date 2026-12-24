// #174: "Keep me logged in" under the OpenSubtitles login. OpenSubtitles ends a login by itself after some time; with this on
// the app logs in again. Only where the password can be kept encrypted (Windows), and off until you choose it.
import QtQuick
import VLCR

Row {
  id: root
  property Subs subs: null
  readonly property bool on: visible && toggle.checked
  visible: !!subs && subs.online && !subs.user && subs.canKeep
  spacing: 10
  Toggle { id: toggle; anchors.verticalCenter: parent.verticalCenter; Accessible.name: qsTr("Keep me logged in") }
  Column {
    anchors.verticalCenter: parent.verticalCenter; spacing: 2
    T { text: qsTr("Keep me logged in"); color: Theme.text }
    T { px: 12; color: Theme.muted; text: qsTr("Stores your password on this computer, encrypted by Windows") }
  }
}
