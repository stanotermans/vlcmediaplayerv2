// What is around the cat on the empty player screen on a holiday: fireworks, snow, bats … Only while nothing plays and
// the window shows. Everything follows one clock (t, 30 times a second), so nothing runs when it stands still.
import QtQuick
import VLCR

Item {
  id: st
  property bool active: false
  property alias says: says          // testing
  readonly property string key: Holidays.key
  property real hatTop: height               // where the cat and its hat begin: the greeting stays above it (#168)
  readonly property real need: says.visible ? says.height + 22 : 8   // the room above the hat
  property real t: 0                        // seconds
  property real u: Math.max(2, Math.min(5, height / 170, width / 110))   // one pixel of the drawings
  readonly property real floorY: height * 0.8
  Timer { property real last: 0; interval: 33; repeat: true; running: st.active && st.key !== ""
          onRunningChanged: last = Date.now()
          onTriggered: { const n = Date.now(); st.t += Math.min(0.1, (n - last) / 1000); last = n; } }
  function rnd(n) { const v = Math.sin(n * 127.1 + 311.7) * 43758.5453; return v - Math.floor(v); }   // always the same for n
  function frac(v) { return v - Math.floor(v); }
  clip: true

  Loader { anchors.fill: parent; active: st.active; sourceComponent: ({ newyear: fireworks, valentine: hearts, easter: eggs, kingsday: party, halloween: bats, sinterklaas: nuts, christmas: snow })[st.key] || null }
  Column {
    id: says
    visible: st.active && st.key !== "" && st.height > 430 && st.width > 280   // (a low window: the cat's hat is there)
    anchors.horizontalCenter: parent.horizontalCenter; y: Math.max(8, Math.min(st.height * 0.09, st.hatTop - height - 12)); spacing: 2
    T { anchors.horizontalCenter: parent.horizontalCenter; visible: !Holidays.countdown; text: Holidays.greeting; px: Math.max(16, Math.min(30, st.width / 26)); font.weight: Font.Light; color: Theme.text }
    T { anchors.horizontalCenter: parent.horizontalCenter; visible: Holidays.countdown > 0; text: Holidays.countdown; px: Math.max(34, Math.min(84, st.height / 8)); font.weight: Font.DemiBold; color: Theme.accent }
  }

  Component { id: fireworks
    Item {
      Repeater {
        model: 5
        Item {   // up for a third of its time, then sparks that fall and fade
          id: rocket
          required property int index
          readonly property real c: st.t / 3 + index * 0.41
          readonly property int n: Math.floor(c) * 7 + index * 53
          readonly property real p: c - Math.floor(c)
          readonly property real px: st.width * (0.08 + 0.84 * st.rnd(n)); readonly property real peak: st.height * (0.14 + 0.34 * st.rnd(n + 1))
          readonly property color col: ["#ffd23f", "#e84a9c", "#38c6d9", "#ff8a1f", "#7ed957"][Math.floor(st.rnd(n + 2) * 5)]
          Rectangle { visible: rocket.p < 0.33; width: st.u; height: st.u * 3; color: rocket.col; x: rocket.px; y: st.floorY + (rocket.peak - st.floorY) * Math.sin(rocket.p / 0.33 * Math.PI / 2) }
          Repeater {
            model: 18
            Rectangle {
              required property int index
              readonly property real q: Math.max(0, (rocket.p - 0.33) / 0.67); readonly property real a: index / 18 * 2 * Math.PI; readonly property real far: st.height * (index % 2 ? 0.17 : 0.1)
              visible: q > 0; width: st.u; height: st.u; color: index % 3 ? rocket.col : "#ffffff"; opacity: 1 - q * q
              x: rocket.px + Math.cos(a) * far * (1 - Math.pow(1 - q, 3)); y: rocket.peak + Math.sin(a) * far * (1 - Math.pow(1 - q, 3)) + st.height * 0.08 * q * q
            }
          }
        }
      }
    }
  }
  Component { id: hearts
    Item { Repeater { model: 16
      Sprite { required property int index
        readonly property real p: st.frac(st.t * (0.05 + 0.05 * st.rnd(index)) + st.rnd(index + 40))
        name: "heart"; px: st.u * (0.7 + 0.8 * st.rnd(index + 80)); opacity: Math.min(1, p * 5, (1 - p) * 4) * 0.85
        x: st.width * (0.04 + 0.9 * st.rnd(index + 120)) + Math.sin(st.t + index) * st.u * 5; y: st.height * (1 - p) - height } } }
  }
  Component { id: eggs
    Item {
      Repeater { model: 9
        Sprite { required property int index
          name: "grass"; px: st.u; x: st.width * (0.04 + 0.108 * index); y: st.floorY + st.height * (0.03 + 0.07 * st.rnd(index + 9)) - height } }
      Repeater { model: [0.1, 0.19, 0.28, 0.72, 0.8, 0.9]
        Sprite { required property int index; required property real modelData
          name: "egg" + (index % 4 + 1); px: st.u * 1.6; x: st.width * modelData - width / 2; y: st.floorY + st.height * 0.05 * st.rnd(index + 3) - height
          readonly property real w: st.frac(st.t / 6 + index * 0.31)      // now and then one wobbles
          transformOrigin: Item.Bottom; rotation: w < 0.18 ? Math.sin(w / 0.18 * Math.PI * 4) * 11 : 0 } }
    }
  }
  Component { id: party
    Item {
      Repeater { model: Math.ceil(st.width / (st.u * 13)) + 1    // flags on two lines that hang through and sway
        Item { required property int index
          readonly property real f: st.frac(index * st.u * 13 / (st.width / 2)); readonly property real hang: Math.sin(f * Math.PI)
          x: index * st.u * 13; y: st.height * 0.05 * hang + Math.sin(st.t * 1.4 + index * 0.5) * st.u * 0.6 * hang
          Rectangle { width: st.u * 13; height: st.u * 0.6; color: "#d96a08" }
          Repeater { model: 5
            Rectangle { required property int index
              width: st.u * (9 - index * 2); height: st.u * 1.6; x: st.u * (2 + index); y: st.u * 0.6 + index * height
              color: ["#ff8a1f", "#d8332f", "#ffffff", "#2f6fd6"][parent.index % 4] } } } }
      Repeater { model: 22
        Rectangle { required property int index
          readonly property real p: st.frac(st.t * (0.06 + 0.05 * st.rnd(index)) + st.rnd(index + 30))
          width: st.u * 1.4; height: st.u * (0.5 + Math.abs(Math.sin(st.t * 3 + index))); color: index % 3 ? "#ff8a1f" : "#ffb066"
          x: st.width * st.rnd(index + 60) + Math.sin(st.t * 1.3 + index) * st.u * 6; y: st.height * (0.1 + 0.9 * p); opacity: Math.min(1, p * 6, (1 - p) * 5) } }
    }
  }
  Component { id: bats
    Item {
      Repeater { model: 6
        Sprite { required property int index
          readonly property real p: st.frac(st.t * (0.045 + 0.04 * st.rnd(index)) + st.rnd(index + 20))
          name: Math.floor(st.t * 6 + index) % 2 ? "bat1" : "bat2"; px: st.u * (0.8 + 0.6 * st.rnd(index + 50))
          x: (index % 2 ? 1 - p : p) * (st.width + width * 2) - width; y: st.height * (0.12 + 0.4 * st.rnd(index + 70)) + Math.sin(st.t * 1.8 + index * 2) * st.height * 0.04 } }
      Repeater { model: [0.15, 0.86]
        Item { required property int index; required property real modelData
          x: st.width * modelData - lit.width / 2; y: st.floorY + st.height * 0.03 - lit.height
          Sprite { name: "pumpkin0"; px: lit.px }
          Sprite { id: lit; name: "pumpkin"; px: st.u * (parent.index ? 1.9 : 1.4); opacity: 0.82 + 0.18 * Math.sin(st.t * 7 + parent.index) * Math.sin(st.t * 3.1) } } }
    }
  }
  Component { id: nuts
    Item {
      Repeater { model: 26
        Sprite { required property int index
          readonly property real p: st.frac(st.t * (0.1 + 0.08 * st.rnd(index)) + st.rnd(index + 30))
          name: "nut"; px: st.u * (0.6 + 0.5 * st.rnd(index + 90)); x: st.width * st.rnd(index + 60); y: p * (st.height + height) - height; rotation: Math.floor(p * 12) * 90 } }
      Sprite { name: "gift"; px: st.u * 1.8; x: st.width * 0.14 - width / 2; y: st.floorY + st.height * 0.03 - height }
      Sprite { name: "gift2"; px: st.u * 1.4; x: st.width * 0.23 - width / 2; y: st.floorY + st.height * 0.06 - height }
      Sprite { name: "gift2"; px: st.u * 1.9; x: st.width * 0.86 - width / 2; y: st.floorY + st.height * 0.04 - height }
    }
  }
  Component { id: snow
    Item {
      Sprite { name: "tree"; px: st.u * 2.6; x: st.width * 0.14 - width / 2; y: st.floorY + st.height * 0.02 - height }
      Sprite { name: "gift"; px: st.u * 1.4; x: st.width * 0.23 - width / 2; y: st.floorY + st.height * 0.05 - height }
      Sprite { name: "gift2"; px: st.u * 1.5; x: st.width * 0.86 - width / 2; y: st.floorY + st.height * 0.04 - height }
      Repeater { model: 60
        Rectangle { required property int index
          readonly property real p: st.frac(st.t * (0.05 + 0.07 * st.rnd(index)) + st.rnd(index + 100))
          width: st.u * (0.6 + 0.7 * st.rnd(index + 200)); height: width; color: Theme.light ? "#ffffff" : "#e8eef8"; opacity: 0.9
          x: st.width * st.rnd(index + 300) + Math.sin(st.t * 0.8 + index) * st.u * 5; y: p * (st.height + height) - height } }
    }
  }
}
