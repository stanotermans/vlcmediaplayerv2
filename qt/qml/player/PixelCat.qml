// The pixel cat of the idle player (v2.x catSVG). Its pixels are grouped (body, eyes, mouth, tail) so a click can
// animate them (#48): it blinks, wags, jumps, spins, says meow or sends hearts.
import QtQuick
import QtMultimedia
import VLCR

Item {
  id: cat
  property bool clickable: false
  property real volume: 1             // the player's volume (0…1) and mute: the meow follows them, like in v2.x
  property bool muted: false
  // #77; #180: the sound is only there while it plays. A SoundEffect keeps a sound stream to the system open, from the moment it
  // is made, so earphones connected to a computer and a phone never went over to the phone. (Windows: played by the system)
  Loader { id: meowSound; active: false
           sourceComponent: SoundEffect { source: Qt.resolvedUrl("../../assets/meow.wav"); volume: Math.min(1, cat.volume) * 0.5; Component.onCompleted: play() } }
  Timer { interval: 1200; running: meowSound.active; onTriggered: meowSound.active = false }   // (the meow takes 0.6 s)
  readonly property var rows: [
    "..K..........K....", "..KW........WK....", "..KWW......WWK....", "..KWWWWWWWWWWK....", "..KWWWWWWWWWWK....",
    "KKWKKWWWWWWKKWKK..", "..WWWWWWWWWWWWW...", "KKWPPWKWWKWPPWKK..", "..WWWWWKKKWWWWW...", "....WWWWWWWWW.....",
    "....WWWWWWWWW.....", "....WWWWWWWWW..W..", "....WGWWWWWWW...W.", "....WGWWWWWWWW..W.", "....WGWWWGWWWW.WW.",
    "....WGWWWGWWWWWW..", "....W.W.W.W.WW...."
  ]
  function part(x, y) { return y === 7 && (x === 6 || x === 9) ? "eyes" : y === 8 && x >= 7 && x <= 9 ? "mouth" : (x >= 15 && y >= 11) || (y === 15 && x === 14) ? "tail" : "body"; }
  function svg(which) {
    const C = { W: "#ececec", K: "#111", P: "#f6b8c4", G: "#a8a8a8" };
    let r = "";
    rows.forEach((row, y) => [...row].forEach((c, x) => {
      const p = part(x, y);
      // #77: the body has skin under the eyes and the mouth, so closed eyes look closed (not a hole to the background)
      const fill = p === which ? C[c] : which === "body" && (p === "eyes" || p === "mouth") ? C.W : "";
      if (C[c] && fill) r += '<rect x="' + x + '" y="' + y + '" width="1.02" height="1.02" fill="' + fill + '"/>';
    }));
    return "data:image/svg+xml;utf8," + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 18 17" shape-rendering="crispEdges">' + r + "</svg>");
  }
  implicitWidth: 180; implicitHeight: width * 17 / 18
  property string trick: ""
  property string lastTrick: ""
  function play() {
    if (trick) return;
    const names = ["meow", "blink", "wag", "jump", "spin", "hearts"].filter(n => n !== lastTrick);
    trick = lastTrick = names[Math.floor(Math.random() * names.length)];
    anim[trick]();
    done.restart();
  }
  readonly property var anim: ({
    meow: () => { mouthA.restart(); say.visible = true; sayA.restart(); if (!cat.muted && cat.volume > 0) { if (!System.playWav(":/qt/qml/VLCR/assets/meow.wav", Math.min(1, cat.volume) * 0.5)) meowSound.active = true; } },
    blink: () => blinkA.restart(), wag: () => wagA.restart(), jump: () => jumpA.restart(), spin: () => spinA.restart(),
    hearts: () => { for (let i = 0; i < 5; i++) heart.createObject(cat, { x: cat.width * (0.15 + Math.random() * 0.7), delay: i * 120 }); }
  })
  Timer { id: done; interval: 1400; onTriggered: { cat.trick = ""; say.visible = false; } }

  // #77: the tricks as in v2.x's CSS (style.css .catbox): the same pivots, angles and timing
  Item {
    id: body
    width: parent.width; height: parent.height
    transformOrigin: Item.Center                          // spin: around the middle (transform-origin: center)
    transform: [ Scale { id: jumpScale; origin.x: body.width / 2; origin.y: body.height }, Translate { id: jumpMove },   // jump: from the bottom
                 Rotation { id: tilt; origin.x: body.width / 2; origin.y: body.height } ]                                 // blink: a tilt of the head
    Image { anchors.fill: parent; source: cat.svg("body"); smooth: false; sourceSize: Qt.size(180, 170) }
    Image { id: tail; anchors.fill: parent; source: cat.svg("tail"); smooth: false; sourceSize: Qt.size(180, 170)
            transform: Rotation { id: tailRot; origin.x: cat.width * 14 / 18; origin.y: cat.height * 16 / 17 } }   // its bottom left (0% 100%)
    Image { id: eyes; anchors.fill: parent; source: cat.svg("eyes"); smooth: false; sourceSize: Qt.size(180, 170)
            transform: Scale { id: eyeScale; origin.y: cat.height * 7.5 / 17 } }    // their middle
    Image { id: mouth; anchors.fill: parent; source: cat.svg("mouth"); smooth: false; sourceSize: Qt.size(180, 170)
            transform: Scale { id: mouthScale; origin.y: cat.height * 8 / 17 } }    // its top
  }
  // blink: the eyes shut twice while the cat tilts its head (#77: v2.x's 15 % squint of one-pixel eyes was hard to see)
  ParallelAnimation { id: blinkA
    SequentialAnimation { loops: 2
      NumberAnimation { target: eyeScale; property: "yScale"; to: 0; duration: 90 } PauseAnimation { duration: 170 }
      NumberAnimation { target: eyeScale; property: "yScale"; to: 1; duration: 90 } PauseAnimation { duration: 150 } }
    SequentialAnimation {
      NumberAnimation { target: tilt; property: "angle"; to: -8; duration: 250; easing.type: Easing.OutQuad } PauseAnimation { duration: 500 }
      NumberAnimation { target: tilt; property: "angle"; to: 0; duration: 250; easing.type: Easing.InOutQuad } } }
  // meow: the mouth opens wide while the sound plays (#77: v2.x's 2.2× was hard to see)
  SequentialAnimation { id: mouthA
    NumberAnimation { target: mouthScale; property: "yScale"; to: 3.4; duration: 110 } PauseAnimation { duration: 420 }
    NumberAnimation { target: mouthScale; property: "yScale"; to: 1; duration: 160 } }
  // wag: -14° to 16°, .35 s, three times back and forth, then rest
  SequentialAnimation { id: wagA
    PropertyAction { target: tailRot; property: "angle"; value: -14 }
    NumberAnimation { target: tailRot; property: "angle"; to: 16; duration: 350; easing.type: Easing.InOutSine }
    NumberAnimation { target: tailRot; property: "angle"; to: -14; duration: 350; easing.type: Easing.InOutSine }
    NumberAnimation { target: tailRot; property: "angle"; to: 16; duration: 350; easing.type: Easing.InOutSine }
    PropertyAction { target: tailRot; property: "angle"; value: 0 } }
  // jump: squash, stretch, up 28 %, land squashed, rest (.8 s)
  SequentialAnimation { id: jumpA
    PropertyAction { target: jumpScale; property: "xScale"; value: 1.08 } PropertyAction { target: jumpScale; property: "yScale"; value: 0.9 }
    ParallelAnimation { NumberAnimation { target: jumpScale; property: "xScale"; to: 0.94; duration: 120 } NumberAnimation { target: jumpScale; property: "yScale"; to: 1.08; duration: 120 } }
    ParallelAnimation { NumberAnimation { target: jumpScale; property: "xScale"; to: 1; duration: 240; easing.type: Easing.OutQuad }
                        NumberAnimation { target: jumpScale; property: "yScale"; to: 1; duration: 240; easing.type: Easing.OutQuad }
                        NumberAnimation { target: jumpMove; property: "y"; to: -cat.height * 0.28; duration: 240; easing.type: Easing.OutQuad } }
    ParallelAnimation { NumberAnimation { target: jumpMove; property: "y"; to: 0; duration: 240; easing.type: Easing.InQuad }
                        NumberAnimation { target: jumpScale; property: "xScale"; to: 1.1; duration: 240; easing.type: Easing.InQuad }
                        NumberAnimation { target: jumpScale; property: "yScale"; to: 0.88; duration: 240; easing.type: Easing.InQuad } }
    ParallelAnimation { NumberAnimation { target: jumpScale; property: "xScale"; to: 1; duration: 200 } NumberAnimation { target: jumpScale; property: "yScale"; to: 1; duration: 200 } } }
  // spin: a full turn around the middle, .9 s ease-in-out
  NumberAnimation { id: spinA; target: body; property: "rotation"; from: 0; to: 360; duration: 900; easing.type: Easing.InOutQuad }
  Rectangle {   // .cat-say
    id: say
    visible: false
    x: cat.width * 0.85; y: -cat.height * 0.1
    width: st.implicitWidth + 20; height: st.implicitHeight + 8; radius: 10; color: "#ffffff"
    T { id: st; anchors.centerIn: parent; text: qsTr("Meow!"); color: "#111111"; font.weight: Font.Bold; px: Math.max(12, Math.min(18, cat.width / 12)) }
    Canvas { x: 10; y: parent.height - 1; width: 12; height: 6
             onPaint: { const g = getContext("2d"); g.fillStyle = "#ffffff"; g.beginPath(); g.moveTo(0, 0); g.lineTo(12, 0); g.lineTo(6, 6); g.fill(); } }
    NumberAnimation on opacity { id: sayA; from: 1; to: 0; duration: 1300; easing.type: Easing.InQuart; running: false }
  }
  Component {
    id: heart
    T {
      property int delay: 0
      text: "♥"; color: "#f6b8c4"; px: Math.max(14, Math.min(24, cat.width / 9)); y: cat.height * 0.2; opacity: 0
      SequentialAnimation on y { running: true
        PauseAnimation { duration: delay } NumberAnimation { to: -cat.height * 0.3; duration: 1200; easing.type: Easing.OutQuad } }
      SequentialAnimation on opacity { running: true
        PauseAnimation { duration: delay } NumberAnimation { to: 1; duration: 200 } NumberAnimation { to: 0; duration: 1000 } ScriptAction { script: destroy() } }
    }
  }
  MouseArea { anchors.fill: parent; enabled: cat.clickable; cursorShape: Qt.PointingHandCursor; onClicked: cat.play(); onDoubleClicked: {} }
}
