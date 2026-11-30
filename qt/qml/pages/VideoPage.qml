// Settings → Video (v2.x panels.js "video")
import QtQuick
import VLCR

Column {
  id: page
  property var ctl: null
  width: parent ? parent.width : 600
  Section {
    title: "Playback mode"
    SettingRow { label: "Default aspect ratio"; Select { path: "aspect"; options: [["", "Default"], ["fill", "Fill (crop)"], ["stretch", "Stretch"]] } }
    SettingRow { label: "Remove black bars automatically"; info: "Black bars inside the video (letterbox or pillarbox) are cut off. Vela finds them in the first seconds and after a seek. Your own crop (Video → Crop) goes first."   // #137
                 Toggle { path: "autoCrop" } }
    SettingRow { label: "Smooth motion (experimental)"; info: "Makes in-between frames on the graphics card, so a 24 or 30 fps video moves as smoothly as your screen refreshes. The picture is one frame later (the sound waits for it). Things that change shape quickly can blur a little. Not with the 360° view or sharp upscaling."   // #140
                 Toggle { path: "motion" } }
    SettingRow { label: "In-between frames"; shown: !!Settings.values.motion; info: "2× puts one in-between frame between two frames of the video (24 fps becomes 48), 3× two, 4× three. Fewer in-between frames show fewer mistakes. 'As many as the screen' makes a new one on every refresh of your screen."   // #140
                 Select { path: "motionRate"; options: [[2, "2×"], [3, "3×"], [4, "4×"], [0, "As many as the screen"]] } }
    // #126
    SettingRow { label: "Deinterlacing"; info: "Removes the comb lines of interlaced video (old TV recordings, DVDs). Automatic only does it for interlaced video; Off saves processing power."
                 Select { path: "deinterlace"; options: [["auto", "Automatic"], ["off", "Off"], ["on", "On"]] } }
    SettingRow { label: "Sound only"; info: "Plays only the sound of videos, without decoding the picture: saves battery, for example to listen to a documentary."
                 Toggle { path: "audioOnly" } }
    SettingRow { label: "Power saving"; info: "Decodes video with less work (H.264's in-loop filter skipped, faster decoding, no post-processing): a slightly less sharp picture, but less battery and fan noise, and smoother on slow computers."
                 Toggle { path: "powerSave" } }
  }
  Section {
    title: "Snapshots"
    SettingRow { label: "Format"; Select { path: "snapshotFormat"; options: [["png", "PNG"], ["jpg", "JPG"]] } }
    FolderRow { label: "Folder"; path: "snapshotDir"; fallback: page.ctl.library.snapshotsDir(); ctl: page.ctl }
  }
  Section {
    title: "Filters"
    last: true
    ProLock { ctl: page.ctl; what: "video"; text: qsTr("Video filters and 360° video are part of Vela Player Pro") }
    SettingRow { shown: Store.pro; label: "Sharp upscaling"; info: "Scales low-resolution videos up with a sharper method and sharpens the edges (AMD FidelityFX's RCAS)."
                 Toggle { path: "vf.upscale" } }
    Row { topPadding: 10; bottomPadding: 10; visible: SettingsSearch.q === ""
          Button { text: qsTr("Reset video filters"); kind: "ghost"; onClicked: { page.ctl.resetVideoFilters(); page.ctl.osd(qsTr("Video filters reset")); } } }
  }
}
