// #168: the playback speed, above its button in the control bar: − and + (0.1), a slider and the usual speeds
import QtQuick
import QtQuick.Controls.Basic as C
import VLCR

C.Popup {
  id: pop
  property var pb: null
  readonly property var presets: [0.5, 0.75, 1, 1.25, 1.5, 1.75, 2, 2.5, 3, 4]
  width: 272; padding: 14
  closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
  background: MenuBackground {}
  enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 90 } }
  contentItem: Column {
    spacing: 10
    Item {
      width: parent.width; height: 32
      Button { text: "−"; compact: true; width: 40; anchors.verticalCenter: parent.verticalCenter; enabled: pop.pb.speed > 0.25; Accessible.name: qsTr("Slower"); onClicked: pop.pb.stepSpeed(-1) }
      T { anchors.centerIn: parent; text: pop.pb.speed.toFixed(2) + "×"; px: 18; font.weight: Font.DemiBold; font.features: { "tnum": 1 } }
      Button { text: "+"; compact: true; width: 40; anchors { right: parent.right; verticalCenter: parent.verticalCenter } enabled: pop.pb.speed < 4; Accessible.name: qsTr("Faster"); onClicked: pop.pb.stepSpeed(1) }
    }
    Slider { id: sl; ctrlWheel: false; label: "Speed"; min: 0.25; max: 4; step: 0.05; wheelStep: 0.1; controlled: true; value: pop.pb.speed; fmt: v => v.toFixed(2) + "×"; onMoved: v => Settings.set("speed", v) }
    Grid {
      columns: 5; spacing: 6
      Repeater {
        model: pop.presets
        Rectangle {
          required property real modelData
          readonly property bool on: Math.abs(pop.pb.speed - modelData) < 0.001
          width: 44; height: 28; radius: 6
          color: on ? Theme.accent : ma.containsMouse ? Theme.panel3 : Theme.panel2
          Accessible.role: Accessible.Button; Accessible.name: modelData === 1 ? qsTr("Normal speed") : modelData + "×"
          T { anchors.centerIn: parent; text: parent.modelData + "×"; px: 12; color: parent.on ? Theme.accentText : Theme.text2; font.features: { "tnum": 1 } }
          Tip { text: qsTr("Normal speed"); show: ma.containsMouse && parent.modelData === 1 }
          MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: pop.pb.setSpeed(parent.modelData) }
        }
      }
    }
  }
}
