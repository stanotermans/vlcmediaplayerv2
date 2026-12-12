// #150: "Compress or convert with Vela Player" from the Explorer's right-click menu (vela --convert <file>): only the
// Compress or convert dialog, in a small window of its own, without the player or the library. Closes when done.
import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic as C
import VLCR

Window {
  id: win
  readonly property bool standalone: true
  readonly property bool ownWindow: true
  property var box: null
  width: 560; height: box ? Math.max(260, box.implicitHeight) : 420
  minimumWidth: 420
  visible: true
  title: qsTr("Compress or convert — Vela Player")
  color: Theme.bg
  Library { id: library }   // (Show in folder)
  Converter { id: prober }
  function osd(text) {}
  function minimizeWin() { System.minimize(win); }
  function convertEnded(d, text) {}
  function dialog(file, props, cb) {
    const d = Qt.createComponent(file).createObject(win.contentItem, Object.assign({ parent: win.contentItem }, props || {}));
    if (!d) return null;
    d.finished.connect(v => { if (cb) cb(v); });
    d.closed.connect(() => d.destroy());
    d.open();
    return d;
  }
  onClosing: close => { if (box && box.conv.busy) { close.accepted = false; box.askStop(); } }
  Component.onCompleted: {
    if (testScreen) { const s = Qt.application.screens.filter(s => s.name === testScreen)[0]; if (s) { win.x = s.virtualX + 120; win.y = s.virtualY + 120; } }
    const probe = prober.probe(convertFile);
    I18n.setLanguage(Settings.values.language || "");
    if (Qt.platform.os === "windows") System.setIcon(win, Theme.logoSvg(true));
    box = Qt.createComponent("dialogs/Convert.qml").createObject(win.contentItem, {
      parent: win.contentItem, ctl: win, it: probe, fullScreen: true, showHead: false, modal: false, dim: false, closePolicy: C.Popup.NoAutoClose });
    box.closed.connect(() => { if (!box.conv.busy) Qt.quit(); });
    box.open();
    if (shotPath) shotTimer.start();
  }
  Timer { id: shotTimer; interval: shotMs; onTriggered: {
    System.testLog("convert-window " + JSON.stringify({ it: win.box ? win.box.it : null, w: win.width, h: win.height, bytes: win.box ? win.box.srcBytes : 0 }));   // (testing)
    win.contentItem.grabToImage(r => { r.saveToFile(shotPath); Qt.quit(); });
  } }
}
