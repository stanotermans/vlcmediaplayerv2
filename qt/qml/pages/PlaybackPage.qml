// Settings → Playback (v2.x panels.js "playback"; the engine choice is gone, file types can still go to FFmpeg: #66)
import QtQuick
import VLCR

Column {
  property var ctl: null
  width: parent ? parent.width : 600
  Section {
    title: "Engine"
    SettingRow { label: "Fast seek"; info: "Like VLC’s own setting. Jumps to the nearest keyframe instead of the exact moment: quicker in large files, less precise. Applies from the next file on."
                 Toggle { path: "fastSeek" } }
    SettingRow { label: "Always play with FFmpeg"; info: "File types (extensions) that VLC reads and decodes with FFmpeg, for files that don't play well otherwise. Separate them with commas. Also in the right-click menu of a file."
                 TextField { width: 220; path: "classicTypes"; placeholder: "e.g. tgv, bik" } }
    SettingRow { label: "Network buffer"; info: "How much of a stream Vela loads ahead before it plays. More helps against stuttering on a slow or unsteady connection, but a stream takes longer to start. HLS and DASH streams (.m3u8, .mpd, most streaming sites) already keep about 15 seconds themselves, so for those only 30 and 60 seconds make a difference. Applies from the next stream on."   // #141
                 Select { path: "netBuffer"; options: [[0, "Default"], [1, "1 second"], [3, "3 seconds"], [5, "5 seconds"], [10, "10 seconds"], [30, "30 seconds"], [60, "60 seconds"]] } }
    SettingRow { label: "Extra VLC options"; info: "VLC command-line options for settings that aren't in Vela, separated by spaces, e.g. --network-caching=60000. Options that work per file apply from the next file on, the others after a restart. Options VLC doesn't know are ignored."
                 TextField { width: 220; path: "vlcArgs"; placeholder: "e.g. --network-caching=60000" } }
    SettingRow { label: "Maximum stream quality"; info: "For streams that come in several qualities (HLS and DASH, such as .m3u8, and YouTube): the stream never plays above this, which saves data and work. Applies from the next stream on."
                 Select { path: "maxQuality"; options: [[0, "Best available"], [1080, "1080p"], [720, "720p"], [480, "480p"], [360, "360p"]] } }
  }
  Section {
    title: "Defaults"
    last: true
    SettingRow { label: "Repeat"; Select { path: "repeat"; options: [["off", "Off"], ["one", "Current"], ["all", "All"]] } }
    SettingRow { label: "Shuffle"; Toggle { path: "shuffle" } }
    SettingRow { label: "Autoplay next item"; Toggle { path: "autoNext" } }
    SettingRow { label: "Move files to the trash after playing"   // #172
                 info: "A file on this computer that plays to its end goes to the Recycle Bin (Windows) or the Trash, and out of the library. Handy for episodes you only watch once. Undo puts it back; it also stays in the Recycle Bin or Trash until you empty it. Streams and links are never touched."
                 Toggle { path: "trashAfter" } }
    SettingRow { label: "Resume where you left off"; Select { path: "resumeMode"; options: [["always", "Always"], ["ask", "Ask"], ["never", "Never"]] } }
    SettingRow { label: "Play only the file you choose"; info: "Nothing else is queued after it. Off: the other files of the same list play next."; Toggle { path: "playOne" } }
    SettingRow { label: "Skip interval"; Select { path: "jump"; options: [[5, "5 seconds"], [10, "10 seconds"], [30, "30 seconds"], [60, "1 minute"]] } }
  }
}
