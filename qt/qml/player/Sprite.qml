// A pixel drawing of the holidays (Holidays.art): px is how large one of its pixels is
import QtQuick
import VLCR

Image {
  property string name: ""
  property real px: 4
  readonly property var rows: Holidays.art[name] || ["."]
  width: rows[0].length * px; height: rows.length * px
  sourceSize: Qt.size(rows[0].length * 10, rows.length * 10); smooth: false
  source: name ? Holidays.picture(name, rows) : ""
}
