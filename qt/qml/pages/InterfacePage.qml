// Settings → Interface, as in v2.x (app/src/panels.js, "interface")
import QtQuick
import VLCR

Column {
  property var ctl: null
  width: parent ? parent.width : 600
  Section {
    title: "Layout"
    SettingRow { label: "Sidebar with labels"; Toggle { path: "navExpanded" } }
    SettingRow { label: "Show the file name in the title bar"; info: "Off: the title bar and the taskbar only say Vela Player."; Toggle { path: "titleName" } }
    SettingRow { label: "Show the folder in the title bar"; Toggle { path: "titleFolder" } }
    SettingRow { label: "Clean up titles"; info: "Shows \"Movie Name (2023)\" or \"Show Name S01E02 Episode Title\" instead of the file name with dots, website names and tags like 1080p or WEB-DL. Names you set yourself stay."   // #153
                 Toggle { path: "cleanTitles" } }
    SettingRow { label: "Window at start"; info: "As last time: the size, place and maximised or not, as you left it."   // #148
                 Select { path: "startWindow"; options: [["last", "As last time"], ["maximized", "Maximized"], ["normal", "Normal size"]] } }
    SettingRow { label: "Open files in a new window"; info: "A file you open from a folder gets its own window, and what plays goes on. Off: it opens in the window that is already there."   // #176
                 shown: !Theme.mobile; Toggle { path: "newWindow" } }
    SettingRow { label: "Picture-in-picture button in the title bar"; info: "Next to the window buttons while a video plays."; Toggle { path: "titlePip" } }   // #143
    SettingRow { label: "Call the music section \"Audio\""; Toggle { path: "audioLabel" } }
    SettingRow { label: "Rounded window corners"; info: "Windows 11 rounds window corners automatically."; shown: Qt.platform.os === "windows"
                 Note { width: implicitWidth; text: qsTr("Set by Windows"); topPadding: 0; bottomPadding: 0 } }
    SettingRow { label: "Hide sidebar while media plays"; info: "Gives videos and music the full width. The sidebar button (Q) brings it back."; Toggle { path: "autoHideSide" } }
    SettingRow { label: "Queue beside the video"; info: "The video moves aside for the queue. Off: the queue lies over the video."; Toggle { path: "queueBeside" } }
    SettingRow { label: "Resize window to the video"; info: "Matches the window to the video's shape when a new video starts, up to 70% of the screen, and again after you resize it (no black bars)."; Toggle { path: "fitWindow" } }
    SettingRow { label: "Show mini player while browsing"; Toggle { path: "miniPlayer" } }
    SettingRow { label: "Show preview when hovering the timeline"; Toggle { path: "seekPreview" } }
    SettingRow { label: "Waveform in the timeline for music"; info: "Shows how loud a song is across its length, so you can find its parts."; Toggle { path: "waveform" } }
    SettingRow { label: "Show thumbnails"; Toggle { path: "showThumbs" } }
    SettingRow { label: "Show details when pointing at a file"; info: "The whole title with the length, size and date, after the mouse rests on a file in the library."; Toggle { path: "cardInfo" } }   // #168
    SettingRow { label: "Dim watched items"; Toggle { path: "dimWatched" } }
    SettingRow { label: "Holidays"; info: "On days such as New Year, Easter, Halloween and Christmas, the pixel cat dresses up and sits in the library while nothing plays. Click it to see more."; Toggle { path: "holidays" } }
  }
  Section {
    title: "Music player"
    SettingRow { label: "Background"; info: "Blur and gradient use the colors of the album cover."
                 Segmented { path: "audioBg"; options: [["blur", "Blur"], ["gradient", "Gradient"], ["black", "Black"], ["stage", "Default"]] } }
    Slider { label: "Background dimming"; min: 0; max: 90; step: 5; path: "audioBgDim"; fmt: v => v + "%" }
    Slider { label: "Cover size"; min: 15; max: 100; step: 5; path: "coverSize"; fmt: v => v + "%" }
    Note { text: qsTr("Press Y or use the button in the corner of the player to switch between the cover and the lyrics.") }
  }
  Section {
    title: "Player controls"
    SettingRow { label: "Previous / next"; Toggle { path: "ctl.prevnext" } }
    SettingRow { label: "The buttons beside play"; info: "Go to the previous or next file, or skip back and forward in what plays. P and N still go to the previous and next file."   // #152
                 Select { path: "skipMode"; options: [["files", "Previous / next file"], ["skip", "Skip"]] } }
    SettingRow { label: "Skip seconds"; shown: Settings.values.skipMode === "skip"; info: "How far the buttons beside play skip back and forward."   // #155
                 TextField { width: 90; path: "skipSecs"; placeholder: "10" } }
    SettingRow { label: "Play / pause"; Toggle { path: "ctl.play" } }
    SettingRow { label: "Time"; Toggle { path: "ctl.time" } }
    SettingRow { label: "Video quality"; info: "The quality of the picture next to the length, such as 480p SD or 1080p Full HD. For streams it changes when the stream changes quality."; Toggle { path: "ctl.quality" } }
    SettingRow { label: "Volume"; Toggle { path: "ctl.volume" } }
    SettingRow { label: "Speed"; Toggle { path: "ctl.speed" } }
    SettingRow { label: "Volume bar shape"; Segmented { path: "volShape"; options: [["bar", "Bar"], ["cone", "Cone"]] } }
    SettingRow { label: "Audio"; Toggle { path: "ctl.audio" } }
    SettingRow { label: "Subtitles"; Toggle { path: "ctl.subs" } }
    SettingRow { label: "Settings"; Toggle { path: "ctl.settings" } }
    SettingRow { label: "Queue"; Toggle { path: "ctl.queue" } }
    SettingRow { label: "Library / player"; Toggle { path: "ctl.library" } }
    Note { text: qsTr("Hidden controls still work with the keyboard. Press F1 for all shortcuts.") }
  }
  Section {
    title: "Fullscreen"
    last: true
    SettingRow { label: "Hide the mouse cursor"; info: "When off, the cursor stays visible in fullscreen; only the controls hide."; Toggle { path: "hideCursor" } }
    Slider { label: "Hide cursor and controls after"; min: 1; max: 10; step: 0.5; path: "hideCursorDelay"; fmt: v => v.toFixed(1) + " s" }
  }
}
