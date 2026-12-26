// Settings → Network: open a stream, and the streams opened before (v2.x panels.js "network")
import QtQuick
import VLCR

Column {
  id: page
  property var ctl: null
  width: parent ? parent.width : 600
  Section {   // #156: links to video sites, through yt-dlp
    title: "Video sites"
    visible: YtDlp.supported
    SettingRow { label: "Links to video sites"
                 info: "A link to a page on YouTube, Vimeo, Twitch, SoundCloud and other sites plays through yt-dlp, a free program that finds the video behind the page. Any web page: also links to other sites (yt-dlp knows over a thousand)."
                 Select { options: [["known", qsTr("Play them")], ["any", qsTr("Play them, and any web page")], ["off", qsTr("Off")]]
                          value: Settings.values.webLinks || "known"; onPicked: v => Settings.set("webLinks", v) } }
    SettingRow { label: "yt-dlp"
                 info: "Downloaded once from yt-dlp's own page on GitHub (about 18 MB) and checked, the first time a link to a video site plays, or here. It updates itself once a week, because sites change often."
      Row { spacing: 8
        T { anchors.verticalCenter: parent.verticalCenter; px: 12; color: YtDlp.state && !YtDlp.busy ? Theme.danger : Theme.muted
            text: YtDlp.state === "downloading" ? qsTr("Downloading… %1%").arg(Math.round(YtDlp.progress * 100))
                : YtDlp.state === "updating" ? (YtDlp.progress > 0 ? qsTr("Updating… %1%").arg(Math.round(YtDlp.progress * 100)) : qsTr("Updating…"))
                : YtDlp.state ? YtDlp.state
                : YtDlp.installed ? (YtDlp.version ? (YtDlp.latest ? qsTr("Version %1, the newest") : qsTr("Version %1")).arg(YtDlp.version) : qsTr("Installed")) : qsTr("Not downloaded") }
        Button { visible: !YtDlp.installed && !YtDlp.busy; text: qsTr("Download"); kind: "ghost"; onClicked: YtDlp.install() }
        Button { visible: YtDlp.installed && !YtDlp.busy; text: YtDlp.latest ? qsTr("Up to date") : qsTr("Check for updates"); enabled: !YtDlp.latest; opacity: enabled ? 1 : 0.5; kind: "ghost"; onClicked: YtDlp.update(true) }
        Button { visible: YtDlp.installed && !YtDlp.busy; text: qsTr("Remove"); kind: "ghost"; onClicked: YtDlp.remove() }
      } }
    SettingRow { label: "Sign in with the cookies of"   // #173
                 info: "For videos that need you to be signed in: age-restricted videos on YouTube, and videos on Twitter/X or Facebook. yt-dlp uses the cookies of the browser you choose, where you are signed in to that site. It reads them on this computer; nothing is sent anywhere else. Firefox works best: on Windows, Chrome, Edge and Brave lock their cookies while they are open."
                 Select { options: [["", qsTr("Off")], ["firefox", "Firefox"], ["chrome", "Chrome"], ["edge", "Edge"], ["brave", "Brave"], ["opera", "Opera"], ["vivaldi", "Vivaldi"]].concat(Qt.platform.os === "osx" ? [["safari", "Safari"]] : [])
                          value: Settings.values.ytCookies || ""; onPicked: v => Settings.set("ytCookies", v) } }
  }
  Section {
    title: "Streams"
    last: true
    SettingRow { label: "Open network stream"; Button { text: qsTr("Open…"); kind: "ghost"; onClicked: { page.ctl.closeSettings(); page.ctl.doAct("url"); } } }
    Column {   // .histlist
      readonly property string searchLabel: "Streams"
      width: parent.width; spacing: 4; topPadding: 6; bottomPadding: 6
      Repeater {
        model: Settings.values.networkHistory || []
        Rectangle {
          required property string modelData
          width: parent.width; height: 36; radius: Theme.radius; color: Theme.track
          Row { x: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 10; width: parent.width - 50
            Icon { name: "link"; color: Theme.text2; anchors.verticalCenter: parent.verticalCenter }
            T { text: modelData; color: Theme.text2; width: parent.width - 30; elide: Text.ElideMiddle; anchors.verticalCenter: parent.verticalCenter } }
          IconButton { anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } name: "play"; tip: qsTr("Play"); onClicked: page.ctl.addSources([modelData]) }
        }
      }
      Note { visible: !(Settings.values.networkHistory || []).length && SettingsSearch.q === ""; text: qsTr("No streams opened yet.") }
    }
  }
}
