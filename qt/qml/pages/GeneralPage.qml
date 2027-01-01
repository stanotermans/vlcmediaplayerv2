// Settings → General (v2.x panels.js "general")
import QtQuick
import VLCR

Column {
  id: page
  property var ctl: null
  width: parent ? parent.width : 600
  Section {
    title: "Appearance"
    SettingRow { label: "Interface language"
                 Select { options: I18n.languages; value: I18n.language; onPicked: v => Settings.set("language", v) } }
    ProLock { ctl: page.ctl; what: "theme"; text: qsTr("Other themes and accent colours are part of Vela Player Pro") }
    SettingRow { shown: Store.pro; label: "Theme"; info: "Black is pure black (AMOLED): easier on the eyes in the dark and saves battery on OLED screens."
                 Segmented { path: "theme"; options: [["dark", "Dark"], ["black", "Black"], ["light", "Light"], ["system", "System"]] } }
    SettingRow { shown: Store.pro && Extensions.themes.length > 0; label: "Theme from an extension"; info: "Colour themes that extensions add (Settings → Extensions). Choosing one of the themes above goes back to Vela's own."   // #163
                 Select { width: 240; options: [["", qsTr("None")]].concat(Extensions.themes.map(t => ["ext:" + t.key, t.name]))
                          value: String(Settings.values.theme || "").startsWith("ext:") ? Settings.values.theme : ""
                          onPicked: v => { const t = Extensions.themes.find(x => "ext:" + x.key === v); Settings.set("theme", v || "dark"); if (t && t.accent) Settings.set("accent", t.accent); } } }
    Slider { label: "Interface size"; min: 75; max: 150; step: 5; path: "uiScale"; fmt: v => v + "%"; ticks: 2 }
    SettingRow { shown: Store.pro; label: "Accent color"; Swatches { path: "accent"; colors: Settings.accents } }
  }
  Section {
    visible: !Theme.mobile   // (a phone: Android asks which app opens a file)
    title: "Default player"
    SettingRow { label: "Open videos and music with Vela Player"
                 Button { text: qsTr("Set as default player"); kind: "ghost"; onClicked: defNote.text = ctl.setDefaultPlayer() } }
    Note { id: defNote; visible: text !== "" }
  }
  Section {
    title: "Startup"
    SettingRow { label: "Start page"; info: "The library page the app opens on."
                 Select { path: "startView"; options: ["home", "videos", "music", "network", "tv", "playlists", "recent"].map(v => [v, v === "tv" ? "TV channels" : v === "music" && Settings.values.audioLabel ? "Audio" : v.charAt(0).toUpperCase() + v.slice(1)]) } }
    SettingRow { label: "Show confirmation and error dialogs"; info: "Ask for confirmation before deleting or clearing."; Toggle { path: "confirmDialogs" } }
    SettingRow { shown: !Theme.mobile && !System.store; label: "Check for updates automatically"; Toggle { path: "autoUpdate" } }
    SettingRow { label: "Show welcome screen again"; Button { text: qsTr("Start onboarding"); kind: "ghost"; onClicked: ctl.showOnboarding() } }
  }
  Section {
    title: "Diagnostics"
    SettingRow { label: "Save a log"; info: "Write ffmpeg and playback messages to a file."; Toggle { path: "logOn" } }
    SettingRow { label: "Log file"
      Row { spacing: 6
        TextField { width: 260; text: Settings.values.logFile || ctl.library.logFile(); input.readOnly: true; input.color: Theme.muted }
        Button { text: qsTr("Open"); kind: "ghost"; onClicked: ctl.library.openPath(Settings.values.logFile || ctl.library.logFile()) } } }
    SettingRow { label: "Log details"; Select { path: "logLevel"; options: [["error", "Errors only"], ["info", "All"]] } }
  }
  Section {
    title: "Reset"
    last: true
    SettingRow { label: "Reset all settings"; info: "Your library, playlists, media folders, playback positions and own presets stay."   // #157
                 Button { objectName: "resetAll"; text: qsTr("Reset…"); kind: "ghost"; danger: true; onClicked: ctl.resetSettings() } }
  }
}
