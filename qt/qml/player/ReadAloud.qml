// #138: subtitles read aloud by the computer's own voices (Qt TextToSpeech: Windows' narrator voices, macOS' voices,
// speech-dispatcher on Linux). Nothing is sent anywhere. A new line stops the one before (so it keeps up with the
// picture); pausing stops it too. While it speaks, the film's own sound can be turned down. Loaded only while it is on
// (Main.qml), so a system without the module only misses this.
import QtQuick
import QtTextToSpeech
import VLCR

Item {
  id: ra
  property var ctl: null
  readonly property var player: ctl ? ctl.player : null
  readonly property var sb: ctl ? ctl.sb : null
  readonly property alias tts: tts
  readonly property bool speaking: tts.state === TextToSpeech.Speaking
  // the voices for Settings → Subtitles: [[name, "name (language)"]]
  readonly property var voiceOptions: { tts.state; return [["", qsTr("System default")]].concat(tts.availableVoices().map(v => [v.name, v.name + " (" + v.locale.nativeLanguageName + ")"])); }
  property string lastText: ""
  property string spoken: ""   // (testing: the last line given to the voice)
  property real duckSeen: 1     // (testing: the film's sound while it spoke)
  onDuckChanged: if (speaking) duckSeen = duck

  TextToSpeech {
    id: tts
    // (testing: VLCR_TTS_ENGINE=mock speaks without sound)
    engine: ttsEngine
    rate: Math.max(-1, Math.min(1, (Settings.values.readRate ?? 0) / 10))
    volume: Math.max(0, Math.min(1, (Settings.values.readVolume ?? 100) / 100))
    onStateChanged: if (state === TextToSpeech.Error) ra.ctl.osd(qsTr("Read aloud: %1").arg(errorString()))
  }
  function applyVoice() {
    const want = Settings.values.readVoice || "";
    if (!want) return;
    const v = tts.availableVoices().find(x => x.name === want);
    if (v) tts.voice = v;
  }
  Component.onCompleted: applyVoice()
  property Connections voiceSet: Connections { target: Settings; function onChanged(p) { if (p === "readVoice") ra.applyVoice(); } }
  property Connections engineReady: Connections { target: tts; function onStateChanged() { if (tts.state === TextToSpeech.Ready && Settings.values.readVoice && tts.voice.name !== Settings.values.readVoice) ra.applyVoice(); } }

  // the text of what shows now, without its formatting
  function plain(h) { return String(h || "").replace(/<br\s*\/?>/gi, " ").replace(/<[^>]*>/g, "").replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, "\"").replace(/&#39;/g, "'").replace(/&amp;/g, "&").replace(/\s+/g, " ").trim(); }
  function say(text) {
    tts.stop();
    spoken = text;
    if (text) tts.say(text);
  }
  property Connections lines: Connections {
    target: ra.sb
    function onNowChanged() {
      const t = ra.plain(ra.sb.now);
      if (t === ra.lastText) return;
      ra.lastText = t;
      if (t && ra.player.playing) ra.say(t);
    }
  }
  property Connections playing: Connections {
    target: ra.player
    function onStateChanged() { if (!ra.player.playing) tts.stop(); }
  }
  // the film's sound turned down while a line is read (Settings → Subtitles → Read aloud → Lower the film's sound)
  readonly property real duck: speaking ? Math.max(0, Math.min(1, (Settings.values.readDuck ?? 40) / 100)) : 1
  Binding { target: ra.ctl ? ra.ctl.pb : null; property: "duck"; value: ra.duck; when: !!ra.ctl }
  Component.onDestruction: { tts.stop(); if (ctl) ctl.pb.duck = 1; }
}
