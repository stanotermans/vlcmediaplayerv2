// Settings → Audio (v2.x panels.js "audio")
import QtQuick
import QtQuick.Dialogs
import VLCR

Column {
  id: page
  property var ctl: null
  width: parent ? parent.width : 600
  Section {
    title: "Effects"
    ProLock { ctl: page.ctl; what: "eq" }
    EffectRows { visible: Store.pro; vertical: true }
  }
  Section {
    title: "Speakers"
    SettingRow { label: "Surround sound (5.1 / 7.1)"; info: "Keeps the surround channels of films and music, also when the file is converted. Turn it off to always get stereo. Your speakers or receiver must be set to 5.1 or 7.1 in the system sound settings."
                 Toggle { path: "surround" } }
    SettingRow { label: "Passthrough (Dolby / DTS to receiver)"; info: "Sends Dolby Digital, Dolby TrueHD (Atmos), DTS and DTS-HD unchanged to an AV receiver or soundbar over HDMI or S/PDIF, which decodes them. The equalizer, effects and volume of the app do not apply to that sound. Takes effect after restarting the app."
                 Toggle { path: "passthrough"; onToggled: page.ctl.osd(qsTr("Restart the app to apply this")) } }
  }
  Section {   // #144
    title: "Tracks and languages"
    SettingRow { label: "Preferred language"; info: "When a file has several audio tracks, the one in this language plays. Several languages: the first one the file has. Applies from the next file on."
                 TextField { path: "audioLang"; placeholder: "e.g. en, nl" } }
  }
  Section {
    title: "Volume"
    Slider { label: "Volume boost"; min: 0; max: 200; path: "gain"; fmt: v => v + "%"; ticks: 2 }
    SettingRow { label: "Maximum volume"; info: "Vela never plays louder than this, whatever the volume bar, the mouse wheel, the keys or the boost say. It protects small laptop speakers. For sudden loud moments, the compressor (Effects, above) helps too."   // #139
                 Select { path: "maxVolume"; options: [[200, "No limit"], [100, "100 %"], [90, "90 %"], [80, "80 %"], [70, "70 %"], [60, "60 %"], [50, "50 %"]] } }
  }
  Section {
    title: "Audio sync"
    Slider { label: "Audio delay"; box: true; min: -10000; max: 10000; typeMax: 30000; step: 10; wheelStep: 100; path: "audioDelay"; fmt: v => (v > 0 ? "+" : "") + v + " ms"; center: true; ticks: 2 }
    Note { text: qsTr("Sound late, for example with Bluetooth headphones? Move it to the left so the sound comes earlier; to the right makes it later. Also in the quick settings (Audio) and with J / Shift + J.") }
    Note { text: qsTr("You can also type the number, up to 30 seconds (30000 ms). With the sound made later, it is silent for that long at the start and after each jump in the video. Music without a picture ignores more than a second.") }   // #181
  }
  Section {
    title: "MIDI"
    last: true
    SettingRow { label: "SoundFont"; info: "The instrument sounds used to play MIDI files (.sf2 or .sf3)."
                 TextField { width: 260; text: Settings.values.soundfont || qsTr("Built-in (FluidR3 Mono)"); input.readOnly: true; input.color: Theme.muted } }
    SettingRow { shown: Extensions.soundfonts.length > 0; label: "SoundFont from an extension"   // #163
                 Select { width: 260; options: [["", qsTr("None")]].concat(Extensions.soundfonts.map(s => [s.file, s.name])); value: Extensions.soundfonts.some(s => s.file === Settings.values.soundfont) ? Settings.values.soundfont : ""
                          onPicked: v => Settings.set("soundfont", v) } }
    Row { spacing: 8; topPadding: 10; bottomPadding: 10; visible: SettingsSearch.q === ""
      Button { text: qsTr("Choose SoundFont"); kind: "ghost"; onClicked: sf.open() }
      Button { text: qsTr("Use built-in"); kind: "ghost"; onClicked: Settings.set("soundfont", "") } }
    FileDialog { id: sf; nameFilters: ["SoundFont (*.sf2 *.sf3)"]; onAccepted: Settings.set("soundfont", page.ctl.library.toLocal(selectedFile)) }
  }
}
