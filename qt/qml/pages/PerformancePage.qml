// Settings → Performance (v2.x panels.js "performance"; converting with FFmpeg and Chromium's graphics settings are
// gone with Electron)
import QtQuick
import VLCR

Column {
  property var ctl: null
  width: parent ? parent.width : 600
  Section {   // #159
    title: "Video decoding"
    SettingRow { label: "Hardware decoding"; info: "Decodes video on the graphics card instead of the processor: much less work for 4K and HEVC films, so a laptop stays cooler and quieter. Automatic uses Direct3D 11 (DXVA2 on older systems). Off: only the processor, for a graphics driver that shows a wrong picture. Applies at once." + (Qt.platform.os === "linux" ? " On Linux, Automatic uses the processor: choose VA-API to decode on the graphics card." : "")
                 Select { width: 220; path: "hwDecode"
                          options: Qt.platform.os === "windows" ? [["auto", "Automatic"], ["d3d11va", "Direct3D 11"], ["dxva2", "DXVA2"], ["off", "Off"]]
                                 : Qt.platform.os === "linux" ? [["auto", "Automatic"], ["vaapi", "VA-API"], ["off", "Off"]] : [["auto", "Automatic"], ["off", "Off"]] } }
    SettingRow { shown: Qt.platform.os === "windows" && !System.store; label: "Graphics card"   // (the Store version: Windows keeps a package's registry to itself, so the choice would not reach Windows)
                 info: "On a computer with two graphics cards (a laptop with built-in and gaming graphics): which one Vela uses. Power saving keeps the battery going longer, High performance handles the heaviest videos. This is Windows' own setting for Vela (Settings → System → Display → Graphics) and applies after Vela is restarted."
                 Select { width: 220; options: [[0, "Let Windows decide"], [1, "Power saving"], [2, "High performance"]]; value: System.gpuPreference()
                          onPicked: v => { if (System.setGpuPreference(v)) { value = v; ctl && ctl.osd && ctl.osd(qsTr("Applies after a restart of Vela")); } } } }
  }
  Section {
    title: "Library"
    last: true
    SettingRow { label: "Generate thumbnails"; Toggle { path: "thumbs" } }
  }
}
