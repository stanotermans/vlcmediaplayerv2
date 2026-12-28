// #177: a server that asks for a name and password (FTP, SFTP, Windows shares, web pages). finished({ user, password })
// or null. Nothing is saved: libVLC remembers what worked until Vela closes.
import QtQuick
import VLCR

DialogBox {
  id: dlg
  title: "Log in"
  maxWidth: 420
  property string host: ""
  property string user: ""
  property bool again: false
  property alias nameField: nameField; property alias passField: passField   // (testing)
  function give() { return { user: nameField.text, password: passField.text }; }
  buttons: [{ label: "Cancel", value: null }, { label: "Log in", primary: true, value: () => dlg.give() }]
  Column {
    width: parent.width; spacing: 8
    T { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.text2; text: qsTr("%1 asks for a username and password.").arg(dlg.host) }
    T { visible: dlg.again; width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.danger; text: qsTr("That didn't work. Check the username and password.") }
    TextField { id: nameField; width: parent.width; placeholder: "Username"; text: dlg.user; onAccepted: passField.input.forceActiveFocus() }
    TextField { id: passField; width: parent.width; placeholder: "Password"; onAccepted: dlg.done(dlg.give()); Component.onCompleted: input.echoMode = TextInput.Password }
    T { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; px: 12; color: Theme.muted; text: qsTr("Vela remembers this until you close it. The password is not saved.") }
  }
  onOpened: (user === "" ? nameField : passField).input.forceActiveFocus()
}
