// #150: Compress or convert from inside Vela, in a window of its own (with its own taskbar button): Minimize puts only
// this window away and Vela stays open; Run in background hides it, and the job shows in Vela's title bar (Main.qml).
import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic as C
import VLCR

Window {
  id: cw
  property var main: null                       // Vela's window (Main.qml)
  property var it: null
  property var box: null                        // the Compress or convert dialog in it
  readonly property bool standalone: false
  readonly property bool ownWindow: true
  readonly property var library: main ? main.library : null
  width: 560; height: box ? Math.max(260, box.implicitHeight) : 420
  minimumWidth: 420
  title: qsTr("Compress or convert — Vela Player")
  color: Theme.bg
  function osd(text) { if (main) main.osd(text); }
  function minimizeWin() { System.minimize(cw); }
  function convertEnded(d, text) { if (main) main.convertEnded(d, text); }
  function dialog(file, props, cb) {   // (Stop converting? opens over this window)
    const d = Qt.createComponent(file).createObject(cw.contentItem, Object.assign({ parent: cw.contentItem }, props || {}));
    if (!d) return null;
    d.finished.connect(v => { if (cb) cb(v); });
    d.closed.connect(() => d.destroy());
    d.open();
    return d;
  }
  function showWin() {
    if (!box) return;
    box.inBackground = false;
    if (!box.opened) box.open();
    cw.show(); if (cw.visibility === Window.Minimized) cw.showNormal();
    cw.raise(); cw.requestActivate();
  }
  onClosing: close => {
    if (main && main.quitting) { if (box && box.conv.busy) box.conv.cancel(); return; }   // (Vela quits: asked there)
    if (box && box.conv.busy) { close.accepted = false; box.askStop(); } else if (box) box.close();
  }
  Component.onCompleted: {
    if (main) { x = main.x + (main.width - width) / 2; y = main.y + Math.max(40, (main.height - height) / 3); }
    if (Qt.platform.os === "windows") System.setIcon(cw, Theme.logoSvg(true));
    box = Qt.createComponent("dialogs/Convert.qml").createObject(cw.contentItem, {
      parent: cw.contentItem, ctl: cw, it: it, fullScreen: true, showHead: false, modal: false, dim: false, closePolicy: C.Popup.NoAutoClose });
  }
}
