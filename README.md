<div align="center">

<img src="docs/icon.png" width="112" alt="">

# Vela Player

### VLC, reimagined.

**The number 1 best build with the design of [Juxtopposed](https://www.youtube.com/@juxtopposed): a modern media player built from their redesign of VLC.**<br>
Plays almost anything with libVLC, the engine of VLC media player. Native (Qt), with no web browser inside.

<a href="https://apps.microsoft.com/detail/9NZVNDBJ7Q6W"><img src="docs/microsoft-store.png" alt="Get Vela Player from the Microsoft Store" height="52"></a>&nbsp;
<a href="https://github.com/sponsors/stanotermans"><img src="docs/sponsor.svg" alt="Sponsor Vela Player" height="52"></a>

**[⬇️ Download](#️-download)** · **[Website](https://stanotermans.github.io/vlcmediaplayerv2/)** · **[Features](#-features)** · **[Sponsor](#-help-vela-get-to-the-mac-and-iphone)** · **[Design video](https://www.youtube.com/watch?v=ERFeOgqk324)**

<sub>Windows · macOS · Linux · Android on its way · 8 languages · free and open source</sub>

<br>

<img src="docs/shots/hero/player.webp" alt="Vela Player playing a video, with subtitles and the quick settings open" width="900">

</div>

> [!TIP]
> 🎉 **Vela Player is now in the [Microsoft Store](https://apps.microsoft.com/detail/9NZVNDBJ7Q6W)**, free for Windows 10 and 11. The Store installs it without a SmartScreen warning and keeps it up to date.

## 👀 A look around

<table>
<tr>
<td width="50%"><img src="docs/shots/hero/home.webp" alt="Home screen with recently added music and videos" width="100%"><br><b>Everything in one place</b><br>Videos, music, playlists, TV channels and radio, and it remembers where you left off.</td>
<td width="50%"><img src="docs/shots/hero/seek-preview.webp" alt="A preview frame above the timeline" width="100%"><br><b>See it before you jump</b><br>Point at the timeline and the moment appears, with chapters and bookmarks.</td>
</tr>
<tr>
<td><img src="docs/shots/hero/lyrics.webp" alt="Synced lyrics over a blurred album cover" width="100%"><br><b>Lyrics that keep up</b><br>They scroll along with the song. Click a line to jump there.</td>
<td><img src="docs/shots/lang/en/subtitles.webp" alt="Subtitle settings" width="100%"><br><b>Subtitles your way</b><br>Your own font and colours, search online, or let Whisper write them live on your computer.</td>
</tr>
<tr>
<td><img src="docs/shots/lang/en/series.webp" alt="A series with its episodes in the library" width="100%"><br><b>Series and seasons</b><br>Browse your folders and carry on with the next episode.</td>
<td><img src="docs/shots/hero/onboarding.webp" alt="Welcome screen where you choose your language" width="100%"><br><b>Ready in a minute</b><br>Choose your language, folder, theme and colour when you first start it.</td>
</tr>
</table>

<details>
<summary><b>🎨 More: themes, colours and settings</b></summary>
<br>

<table>
<tr>
<td width="50%"><img src="docs/shots/color/dark/blue-home.webp" alt="Dark theme with a blue accent" width="100%"></td>
<td width="50%"><img src="docs/shots/color/amoled/purple-library.webp" alt="AMOLED black theme with a purple accent" width="100%"></td>
</tr>
<tr>
<td><img src="docs/shots/lang/en/themes.webp" alt="Choosing a theme and an accent colour" width="100%"></td>
<td><img src="docs/shots/lang/en/settings.webp" alt="The settings window" width="100%"></td>
</tr>
<tr>
<td><img src="docs/shots/lang/en/album.webp" alt="An album in the music library" width="100%"></td>
<td><img src="docs/shots/lang/en/menu.webp" alt="The right-click menu in the player" width="100%"></td>
</tr>
</table>

Try all 10 colours and 8 languages yourself on the [website](https://stanotermans.github.io/vlcmediaplayerv2/).
</details>

## 💛 Help Vela get to the Mac and iPhone

<a href="https://github.com/sponsors/stanotermans"><img src="docs/sponsor.svg" alt="Sponsor Vela Player" height="52" align="right"></a>

**I'm saving up for a MacBook Pro**, so I can develop, test and release Vela Player properly on **macOS** and **iOS**.

Making and releasing an app for the iPhone takes a Mac. The macOS version is built on GitHub's servers now; with a MacBook Pro I can try every version on a real Mac, fix Mac problems faster and start on the iPhone and iPad version.

Vela Player stays free. If you enjoy it and want to help, you can **[sponsor me on GitHub](https://github.com/sponsors/stanotermans)**. Every bit helps, and starring the project or telling a friend helps too. Thank you! 🧡

## ⬇️ Download

On Windows, the easiest way is the **[Microsoft Store](https://apps.microsoft.com/detail/9NZVNDBJ7Q6W)**. For everything else, the **[website](https://stanotermans.github.io/vlcmediaplayerv2/)** picks the right file for your system, or choose it yourself from the **[latest release](https://github.com/stanotermans/vlcmediaplayerv2/releases/latest)**:

| Operating system | File |
|---|---|
| 🪟 **Windows 10 / 11** | **[Microsoft Store](https://apps.microsoft.com/detail/9NZVNDBJ7Q6W)** (updates by itself), `Vela-Player-Setup-<version>-x64.exe` (installer) or `Vela-Player-Portable-<version>-x64.zip` |
| 🍎 **macOS** (Apple Silicon / Intel) | `Vela-Player-<version>-mac-arm64.dmg` / `…-mac-x64.dmg` |
| 🐧 **Debian, Ubuntu, Linux Mint, Chrome OS** | `vela-player_<version>_amd64.deb` |
| 🐧 **Fedora, openSUSE, Red Hat** | `vela-player-<version>-1.x86_64.rpm` |
| 🐧 **Arch Linux, Manjaro** | `vela-player-<version>-1-x86_64.pkg.tar.zst` |
| 🐧 **Any Linux with Flatpak** | `flatpak install https://stanotermans.github.io/vlcmediaplayerv2/flatpak/vela-player.flatpakref` (updates with `flatpak update`) or `Vela-Player-<version>-x86_64.flatpak` |
| 🐧 **Any Linux** (Gentoo, Slackware, …) | `Vela-Player-<version>-x86_64.AppImage` or `vela-player-<version>-x64.tar.gz` |

<details>
<summary><b>Installing on Linux</b></summary>

```bash
sudo apt install ./vela-player_*_amd64.deb        # Debian, Ubuntu, Mint, Chrome OS
sudo dnf install ./vela-player-*.x86_64.rpm       # Fedora, Red Hat
sudo zypper install ./vela-player-*.x86_64.rpm    # openSUSE
sudo pacman -U ./vela-player-*.pkg.tar.zst        # Arch, Manjaro
flatpak install https://stanotermans.github.io/vlcmediaplayerv2/flatpak/vela-player.flatpakref   # any distribution with Flatpak; `flatpak update` brings new versions
chmod +x Vela-Player-*.AppImage && ./Vela-Player-*.AppImage   # any distribution
```

**Chrome OS:** turn on *Settings → About ChromeOS → Developers → Linux development environment*, then open the `.deb` file from the Files app.
</details>

<details>
<summary><b>First launch on Windows or macOS</b></summary>

The app is not code-signed (that requires a paid certificate), so your system shows a warning the first time:

- **Windows:** if the blue SmartScreen dialog appears, click *More info* → *Run anyway*. The version from the [Microsoft Store](https://apps.microsoft.com/detail/9NZVNDBJ7Q6W) is signed by Microsoft and doesn't show this warning.
- **macOS:** right-click the app → *Open* → *Open*. Or in Terminal:
  ```bash
  xattr -dr com.apple.quarantine "/Applications/Vela Player.app"
  ```
</details>

## ✨ Features

| | |
|---|---|
| 🎬 **Plays almost anything** | MP4, MKV, AVI, HEVC, AV1, FLAC, MP3, MIDI, DVDs with menus, streams and playlists |
| ⚡ **Smooth** | Decodes on the graphics card, for 4K and HDR |
| 💬 **Subtitles** | Live subtitles and automatic sync with Whisper, and search on OpenSubtitles |
| 🎵 **Music** | Album covers, synced lyrics, a 10-band equalizer, 5.1 and 7.1 sound |
| 📺 **TV, radio and video sites** | Your own channel list, free public channels, YouTube and other links |
| 🗜️ **Compress and convert** | Make a video smaller, or save only its sound |
| 🎨 **Yours** | Light, dark and AMOLED, 10 accent colours, your own keys, extensions |
| 🌍 **8 languages** | English, Dutch, German, French, Spanish, Italian, Portuguese and Polish |

<details>
<summary><b>All features in detail</b></summary>
<br>

- **Plays almost anything, with VLC's engine.** The app plays through libVLC, the engine of VLC media player itself: MP4, MKV, AVI, MOV, WMV, FLV, WebM, MP3, FLAC, AC3/DTS and more, DVDs with their menus (also copy-protected ones), image subtitles (PGS, VobSub), VLC's equalizer and audio effects, surround and passthrough to an AV receiver, VLC's Record and frame-accurate seeking. Files you open yourself are always tried, whatever the extension.
- **DVDs:** open a DVD `.iso` image or a DVD folder (`VIDEO_TS`). A disc with several titles (episodes, extras) is added as *Title 1, Title 2, …* in disc order and plays them one after another (titles that repeat the same video, like "episode with intro" next to "episode" or a "play all" title, are listed once).
- **MIDI:** `.mid`, `.midi`, `.kar` and `.rmi` files play with a built-in General MIDI SoundFont (FluidR3 Mono), with no extra download, and start right away while the rest is rendered. Pick your own `.sf2`/`.sf3` SoundFont under *Settings → Audio → MIDI*.
- **Built-in updates.** The app checks GitHub for new releases and shows a notification. On Windows (installer) and Linux (AppImage) it downloads and installs the update itself; elsewhere it fetches the right file for you. You can also check manually under *Settings → ⓘ About*, which also shows the version, credits and licenses.
- **Compress and convert** (right-click a file → *Compress or convert…*, or *Compress or convert with Vela Player* in the Windows Explorer): make a video smaller (720p down to 144p) or fit it under a size in MB for upload limits, convert it to MP4, MKV or MOV, or save only its sound as MP3, M4A, FLAC or WAV, with Vela's own FFmpeg; the original stays as it is.
- **YouTube and other video sites**: paste a link and it plays, through yt-dlp (downloaded once after asking, and kept up to date). You can also download a video, or only its sound, when you are allowed to (not in the Microsoft Store and Android versions).
- **TV channels**: add your provider's channel list (`.m3u`), or get over ten thousand free public channels with one extension. With logos, groups, a search and favorites.
- **Extensions** (*Settings → Extensions*): colour themes, SoundFonts, subtitle fonts, radio stations and channel lists, from a built-in list with one click or from a `.velaext` file. Anyone can [make one](extensions/README.md).
- **Hardware decoding** on the graphics card (Direct3D 11 on Windows) by default, so 4K and HEVC videos take little processor power; choose the graphics card on computers with two.
- **Instant seek preview.** Hover the timeline to see a thumbnail; a storyboard of frames is generated in the background so the preview follows your mouse without delay.
- **8 languages:** English, Nederlands, Deutsch, Français, Español, Italiano, Português and Polski, switchable instantly without restarting.
- **Onboarding** on first launch: choose your language, pick a media folder, choose a theme and accent color (with live preview), make Vela Player your default player, and learn the key shortcuts.
- **Default player:** *Settings → General → Default player* (also in the welcome screen). On Windows it opens *Default apps* right on Vela Player (the installer registers it there), on Linux it sets itself as default for all its file types, on macOS it explains the Finder steps.
- **Library** with videos, music, network streams, playlists and recently played, and *Shuffle play* for a page, a playlist or a folder. Browse folders with breadcrumbs (Videos ▸ Shows ▸ The Wand ▸ S01), "continue watching", and watched items dimmed.
- **Playlists:** play `.m3u`, `.m3u8`, `.xspf` and `.pls` files by opening or dragging them, or keep them with *Playlists → Import playlist…*; drag the items of your own playlists to change their order, and export any playlist as `.xspf` or `.m3u8` (right-click it → *Export playlist…*), an *All media* playlist with everything, and a list view with title, artist/album and duration columns you can sort by.
- **Player** with a timeline preview (hover the seek bar to see that moment), mini player, queue, resume where you left off, repeat/shuffle, playback speed, picture-in-picture, fullscreen and hide-UI mode.
- **Made for watching:** while a video plays, the sidebar tucks away so the video gets the full width, and the window resizes to the video's shape (up to 70% of the screen, like VLC). Both can be turned off in *Settings → Interface*. There you can also hide individual player controls (e.g. keep only the timeline), make the volume bar a cone like classic VLC, and turn on rounded window corners.
- **Hold for 2× speed:** hold Shift+Space, or hold the mouse button on the video, to play at double speed until you let go.
- **A-B repeat:** press A to set the start, A again to set the end and loop that part, and A once more to stop (also in the right-click menu under *Playback*). The looped part is shown on the timeline.
- **Chapters and bookmarks:** chapters embedded in a file (MKV, MP4, DVD) show as marks on the timeline, with the chapter name above the preview. Add your own bookmarks with Ctrl+B, jump between chapters and bookmarks with Shift+N / Shift+P, and manage, import or export them (OGM chapter files, FFmpeg metadata, Matroska XML, CUE and "1:23 Title" lists) via Ctrl+Shift+B.
- **Subtitles:** embedded and external `.srt`/`.ass`/`.vtt` files load automatically. You can set the delay, speed, duration, font, color, outline and background.
- **Subtitle fonts:** pick any font installed on your computer, or add your own `.ttf`/`.otf`/`.woff` files in *Settings → Subtitles*.
- **Online subtitles:** search and download subtitles from [OpenSubtitles.com](https://www.opensubtitles.com) without leaving the player (right-click → *Subtitle → Search online…*). Results that fit your exact file are marked. Searching works right away; downloading needs a free OpenSubtitles.com account (20 downloads per day), which you can log in with inside the app.
- **Music with lyrics:** album covers in the player and as square tiles in the library. A `.lrc` file next to a song is loaded automatically and shown full-screen, scrolling along with the song (click a line to jump there); for videos `.lrc` files work as subtitles. An `.ass` file with karaoke times next to a song lights up each syllable as it is sung. The music player background can be a blurred cover, a gradient from the cover's colors or black, with adjustable dimming and cover size; press Y to switch between cover and lyrics. Hovering the timeline shows the lyric line at that moment. The full-screen lyrics have their own text size (*Settings → Subtitles → Lyrics*).
- **Surround sound:** 5.1 and 7.1 audio (Dolby Digital, DTS, TrueHD/Atmos core, AAC, FLAC …) keeps its channels, also when the file is converted and with the audio effects on (*Settings → Audio → Speakers*). Passthrough sends Dolby and DTS to your receiver as it is.
- **Audio:** multiple audio tracks, a 10-band equalizer with 18 presets, compressor, spatial audio (reverb), stereo widener and volume boost up to 200%.
- **Video:** brightness, contrast, saturation, hue, gamma, sharpen, film grain, negative, posterize, grayscale, sepia, pixel cropping, rotate, zoom and mirror.
- **Themes:** light, dark, AMOLED black or system, with 10 accent colors, and an interface size from 75% to 150% (*Settings → General*, or Ctrl + / Ctrl − / Ctrl 0).
- **Recording** (R) and **snapshots** (Shift+S).
- **Your own keys:** every keyboard shortcut can be changed under *Settings → Controls*, and the media keys (play/pause, next, previous, stop) work too, also from the Windows media overlay, Linux (MPRIS) and headsets.
- **Settings:** right-click menu with submenus, quick settings in the player, and a full settings window with search (Ctrl+P).
</details>

<details>
<summary><b>Keyboard shortcuts</b></summary>

| Key | Action | Key | Action |
|---|---|---|---|
| `Space` | Play / pause | `F` | Fullscreen |
| `←` `→` | Seek | `↑` `↓` | Volume |
| `<` `>` / `P` `N` | Previous / next | `Q` | Queue |
| `,` `.` | Previous / next frame | `L` | Library / player |
| `V` | Cycle subtitle track | `B` | Cycle audio track |
| `Shift+S` | Snapshot | `R` | Record |
| `S` | Stop | `M` | Mute |
| `[` `]` `=` | Slower / faster / normal | `G` `H` | Subtitle delay |
| `Ctrl+O` | Open files | `Ctrl+N` | Network stream |
| `Ctrl+P` | Settings | `Ctrl+\` | Hide interface |
| `Shift+N` `Shift+P` | Next / previous chapter or bookmark | `Ctrl+B` | Add bookmark |
| `Ctrl+Shift+B` | Chapters and bookmarks | `A` | A-B repeat (A, B, off) |
| `Shift+Space` (hold) | 2× speed while held | `I` | Picture-in-picture |
| `F1` | All shortcuts | `Ctrl+Q` | Quit |
</details>

<details>
<summary><b>Videos from your browser ("Open in VLC")</b></summary>
<br>

With the browser extension [Open in VLC](https://github.com/andy-portmen/open-in-vlc) set to Vela Player, a video or stream on a web page plays in Vela (with the page as referrer, so sites that require it work). Some sites embed the video from another site in a frame, such as Dailymotion videos on anime sites or match videos on sports sites, and the extension then sends a link that doesn't play. An extension that shows the frame's own address, such as [checkIframe](https://github.com/CarlosAMolina/checkIframe) or *Iframe Quicklink*, finds the original link (for example `geo.dailymotion.com/player/…?video=…`), and that one plays. Thanks to darklight9630-arch for finding this (#128).
</details>

## 📱 Android, iPhone and more

- **Android** is on its way to **Google Play**: the same app with a layout for phones, the phone's videos and music, and the same libVLC engine.
- **iPhone and iPad** follow after Android, through the **App Store**. That is what [the MacBook Pro](#-help-vela-get-to-the-mac-and-iphone) is for.
- **Apple TV** needs a separate app (the toolkit, Qt, doesn't run on tvOS); that may come later.
- **Windows Phone** has been discontinued. **FreeBSD and OpenBSD** can [run version 2 from source](BUILDING.md#bsd).

## 🎨 Design by Juxtopposed

The entire design of this app comes from **Juxtopposed**: the library, the player, the onboarding, the settings window, the menus and the audio/video panels. This repository turns that design into a working app. Go watch the video! 🙌

- 📺 **[I Redesigned VLC After 25 Years](https://www.youtube.com/watch?v=ERFeOgqk324)** by [Juxtopposed](https://www.youtube.com/@juxtopposed)
- 🖌️ **[VLC Redesign (Community)](https://www.figma.com/design/7fsD7tE4rIOTEfaLAAQiDY/VLC-Redesign--Community-)** on Figma

## 🛠️ Building from source

Vela Player 3 is built with Qt 6.8 and libVLC 3. How to build it for Windows, macOS, Linux (and the Flatpak) and Android, how to run the tests and how a release is made: see **[BUILDING.md](BUILDING.md)**. The source of version 3 is in [`qt/`](qt); version 2 (Electron) stays in [`app/`](app).

> [!NOTE]
> **Vela Player was called VLC Redesign** up to version 3.0.7. Updating keeps your settings, library and playlists.
> It is not made by, affiliated with, or endorsed by VideoLAN, the makers of VLC. "VLC" is a trademark of VideoLAN.

## 🤝 Community

- [Contributing guide](CONTRIBUTING.md): bug reports, ideas, translations and code
- [Code of Conduct](CODE_OF_CONDUCT.md)
- [Security policy](SECURITY.md): report vulnerabilities privately
- [Code signing](CODE_SIGNING.md): which downloads are signed, and how to check that a file is real
- [Accessibility](ACCESSIBILITY.md): what's supported, known limitations and how to report barriers

## 📄 License

- **Code:** [MIT](LICENSE) © Stan Otermans
- **Design:** © [Juxtopposed](https://www.youtube.com/@juxtopposed), used with attribution based on the publicly shared Figma community file.
- Includes [FFmpeg](https://ffmpeg.org) with [x264](https://www.videolan.org/developers/x264.html), licensed under the GPL. Release builds use the slim build from [`app/build/ffmpeg/build.sh`](app/build/ffmpeg/build.sh) (source: the FFmpeg and x264 versions pinned there); development uses [ffmpeg-static](https://github.com/eugeneware/ffmpeg-static).
- Includes [libVLC](https://www.videolan.org/vlc/libvlc.html) 3 by VideoLAN (LGPL 2.1 or later; some plugins GPL), from VideoLAN's official builds on Windows and macOS and from Debian 12 on Linux (see `resources/vlc/README.txt` and `COPYING-VLC.txt` in the app). On Windows and macOS its DVD plugins include [libdvdcss](https://www.videolan.org/developers/libdvdcss.html) (GPL), which reads copy-protected DVDs. Source: [download.videolan.org](https://download.videolan.org/pub/videolan/vlc/).
- MIDI playback uses [SpessaSynth](https://github.com/spessasus/spessasynth_core) (Apache-2.0) and the [FluidR3 Mono](https://github.com/musescore/MuseScore/tree/master/share/sound) General MIDI SoundFont (MIT, see [`app/assets/FluidR3Mono_License.md`](app/assets/FluidR3Mono_License.md)).
- "VLC" and the cone logo are trademarks of [VideoLAN](https://www.videolan.org). This project is not affiliated with VideoLAN.
