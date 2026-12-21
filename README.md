<div align="center">

<img src="docs/icon.png" width="96" alt="">

# Vela Player

**The number 1 best build with the design of [Juxtopposed](https://www.youtube.com/@juxtopposed): a modern desktop media player built from their redesign of VLC.**
For Windows, macOS and Linux · plays almost anything with libVLC, the engine of VLC media player · native (Qt), no web browser inside.

[**⬇️ Download**](https://github.com/stanotermans/vlcmediaplayerv2/releases/latest) ·
[Download page](https://stanotermans.github.io/vlcmediaplayerv2/) ·
[Design video](https://www.youtube.com/watch?v=ERFeOgqk324)

<a href="https://apps.microsoft.com/detail/9NZVNDBJ7Q6W"><img src="docs/microsoft-store.png" alt="Get Vela Player from the Microsoft Store" width="200"></a>

<img src="docs/screenshots/library.png" alt="Library" width="860">

</div>

> [!TIP]
> 🎉 **Vela Player is now in the [Microsoft Store](https://apps.microsoft.com/detail/9NZVNDBJ7Q6W)**, free for Windows 10 and 11. The Store installs it without a SmartScreen warning and keeps it up to date.

> [!NOTE]
> **Vela Player was called VLC Redesign** up to version 3.0.7. Updating keeps your settings, library and playlists.
> It is not made by, affiliated with, or endorsed by VideoLAN, the makers of VLC. "VLC" is a trademark of VideoLAN.

## 🎨 Design credits: Juxtopposed

The entire design of this app comes from **Juxtopposed**: the library, the player, the onboarding, the settings window, the menus and the audio/video panels.

- 📺 Video: **[I Redesigned VLC After 25 Years](https://www.youtube.com/watch?v=ERFeOgqk324)** by [Juxtopposed](https://www.youtube.com/@juxtopposed)
- 🎨 Figma: **[VLC Redesign (Community)](https://www.figma.com/design/7fsD7tE4rIOTEfaLAAQiDY/VLC-Redesign--Community-)**

This repository turns that design into a working app. All credit for the design goes to Juxtopposed. Go watch the video! 🙌

## ✨ Version 3

Vela Player 3 is rebuilt from the ground up with **Qt** and **libVLC**: it starts faster, uses far less memory and disk space, and plays everything VLC plays without converting. Every screen of v2.x is still there, and your settings, library, playlists, positions and bookmarks move over by themselves the first time you start it (after v2.2 or later has run once). The source is in [`qt/`](qt); v2.x (Electron) stays in [`app/`](app).

## ⬇️ Download

Open the **[latest release](https://github.com/stanotermans/vlcmediaplayerv2/releases/latest)** and pick the file for your system:

| Operating system | File |
|---|---|
| 🪟 **Windows 10 / 11** | **[Microsoft Store](https://apps.microsoft.com/detail/9NZVNDBJ7Q6W)** (updates by itself), `Vela-Player-Setup-<version>-x64.exe` (installer) or `Vela-Player-Portable-<version>-x64.zip` |
| 🍎 **macOS** (Apple Silicon / Intel) | `Vela-Player-<version>-mac-arm64.dmg` / `…-mac-x64.dmg` |
| 🐧 **Debian, Ubuntu, Linux Mint, Chrome OS** | `vela-player-<version>-amd64.deb` |
| 🐧 **Fedora, openSUSE, Red Hat** | `vela-player-<version>-x86_64.rpm` |
| 🐧 **Arch Linux, Manjaro** | `vela-player-<version>-1-x86_64.pkg.tar.zst` |
| 🐧 **Any Linux with Flatpak** | `flatpak install https://stanotermans.github.io/vlcmediaplayerv2/flatpak/vela-player.flatpakref` (updates with `flatpak update`) or `Vela-Player-<version>-x86_64.flatpak` |
| 🐧 **Any Linux** (Gentoo, Slackware, …) | `vela-player-<version>-x86_64.AppImage` or `.tar.gz` |

Or use the **[download page](https://stanotermans.github.io/vlcmediaplayerv2/)**, which detects your system automatically.

> 🌍 The app is available in **English, Dutch, German, French, Spanish, Italian, Portuguese and Polish**. You pick your language on first launch and can change it any time in Settings.

<details>
<summary><b>Installing on Linux</b></summary>

```bash
sudo apt install ./vela-player-*-amd64.deb        # Debian, Ubuntu, Mint, Chrome OS
sudo dnf install ./vela-player-*-x86_64.rpm       # Fedora, Red Hat
sudo zypper install ./vela-player-*-x86_64.rpm    # openSUSE
sudo pacman -U ./vela-player-*.pkg.tar.zst        # Arch, Manjaro
flatpak install https://stanotermans.github.io/vlcmediaplayerv2/flatpak/vela-player.flatpakref   # any distribution with Flatpak; `flatpak update` brings new versions
chmod +x vela-player-*.AppImage && ./vela-player-*.AppImage   # any distribution
```

**Chrome OS:** turn on *Settings → About ChromeOS → Developers → Linux development environment*, then open the `.deb` file from the Files app.
</details>

<details>
<summary><b>First launch on Windows or macOS</b></summary>

The app is not code-signed (that requires a paid certificate), so your system shows a warning the first time:

- **Windows:** if the blue SmartScreen dialog appears, click *More info* → *Run anyway*. Windows releases are being set up for code signing via SignPath (see the [code signing policy](CODE_SIGNING.md)); even signed, a new release can trigger SmartScreen until it has built up reputation.
- **macOS:** right-click the app → *Open* → *Open*. Or in Terminal:
  ```bash
  xattr -dr com.apple.quarantine "/Applications/Vela Player.app"
  ```
</details>

## ✨ Features

- **Plays almost anything, with VLC's engine.** Since 2.0 the app plays through libVLC, the engine of VLC media player itself: MP4, MKV, AVI, MOV, WMV, FLV, WebM, MP3, FLAC, AC3/DTS and more, DVDs with their menus (also copy-protected ones), image subtitles (PGS, VobSub), VLC's equalizer and audio effects, surround and passthrough to an AV receiver, VLC's Record and frame-accurate seeking. Files you open yourself are always tried, whatever the extension. The **Classic** engine (Chromium with on-the-fly FFmpeg conversion, also for old game and cutscene formats like TGV, Bink and Smacker) stays available under *Settings → Playback → Engine*, and takes over for HDR films on HDR screens and for anything libVLC can't open.
- **DVDs:** open a DVD `.iso` image or a DVD folder (`VIDEO_TS`). A disc with several titles (episodes, extras) is added as *Title 1, Title 2, …* in disc order and plays them one after another (titles that repeat the same video, like "episode with intro" next to "episode" or a "play all" title, are listed once); DVD menus themselves are not shown. Copy-protected (CSS-encrypted) retail DVDs are not supported.
- **MIDI:** `.mid`, `.midi`, `.kar` and `.rmi` files play with a built-in General MIDI SoundFont (FluidR3 Mono), with no extra download, and start right away while the rest is rendered. Pick your own `.sf2`/`.sf3` SoundFont under *Settings → Audio → MIDI*.
- **Built-in updates.** The app checks GitHub for new releases and shows a notification. On Windows (installer) and Linux (AppImage) it downloads and installs the update itself; elsewhere it fetches the right file for you. You can also check manually under *Settings → ⓘ About*, which also shows the version, credits and licenses.
- **Compress and convert** (right-click a file → *Compress or convert…*, or *Compress or convert with Vela Player* in the Windows Explorer): make a video smaller (720p down to 144p) or fit it under a size in MB for upload limits, convert it to MP4, MKV or MOV, or save only its sound as MP3, M4A, FLAC or WAV, with Vela's own FFmpeg; the original stays as it is.
- **YouTube and other video sites**: paste a link and it plays, through yt-dlp (downloaded once after asking, and kept up to date).
- **TV channels**: add your provider's channel list (`.m3u`), or get over ten thousand free public channels with one extension. With logos, groups, a search and favorites.
- **Extensions** (*Settings → Extensions*): colour themes, SoundFonts, subtitle fonts radio stations and channel lists, from a built-in list with one click or from a `.velaext` file. Anyone can [make one](extensions/README.md).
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
- **Music with lyrics:** album covers in the player and as square tiles in the library. A `.lrc` file next to a song is loaded automatically and shown full-screen, scrolling along with the song (click a line to jump there); for videos `.lrc` files work as subtitles. The music player background can be a blurred cover, a gradient from the cover's colors or black, with adjustable dimming and cover size; press Y to switch between cover and lyrics. Hovering the timeline shows the lyric line at that moment. The full-screen lyrics have their own text size (*Settings → Subtitles → Lyrics*).
- **Surround sound:** 5.1 and 7.1 audio (Dolby Digital, DTS, TrueHD/Atmos core, AAC, FLAC …) keeps its channels, also when the file is converted and with the audio effects on (*Settings → Audio → Speakers*). Bitstream passthrough to a receiver is not possible in Chromium; the audio is decoded and sent as multichannel PCM.
- **Audio:** multiple audio tracks, a 10-band equalizer with 18 presets, compressor, spatial audio (reverb), stereo widener and volume boost up to 200%.
- **Video:** brightness, contrast, saturation, hue, gamma, sharpen, film grain, negative, posterize, grayscale, sepia, pixel cropping, rotate, zoom and mirror.
- **Themes:** light, dark, AMOLED black or system, with 9 accent colors, and an interface size from 75% to 150% (*Settings → General*, or Ctrl + / Ctrl − / Ctrl 0).
- **Recording** (R) and **snapshots** (Shift+S).
- **Your own keys:** every keyboard shortcut can be changed under *Settings → Controls*, and the media keys (play/pause, next, previous, stop) work too, also from the Windows media overlay, Linux (MPRIS) and headsets.
- **Settings:** right-click menu with submenus, quick settings in the player, and a full settings window with search (Ctrl+P).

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

### 🌐 Videos from your browser ("Open in VLC")
With the browser extension [Open in VLC](https://github.com/andy-portmen/open-in-vlc) set to Vela Player, a video or stream on a web page plays in Vela (with the page as referrer, so sites that require it work). Some sites embed the video from another site in a frame, such as Dailymotion videos on anime sites or match videos on sports sites, and the extension then sends a link that doesn't play. An extension that shows the frame's own address, such as [checkIframe](https://github.com/CarlosAMolina/checkIframe) or *Iframe Quicklink*, finds the original link (for example `geo.dailymotion.com/player/…?video=…`), and that one plays. Thanks to darklight9630-arch for finding this (#128).

## 🖼️ Screenshots

| Onboarding | Player with quick settings |
|---|---|
| <img src="docs/screenshots/onboarding.png" alt="Onboarding"> | <img src="docs/screenshots/player.png" alt="Player"> |
| **Settings** | **Light mode** |
| <img src="docs/screenshots/settings.png" alt="Settings"> | <img src="docs/screenshots/light.png" alt="Light mode"> |

## 🛠️ Building from source

Vela Player 3 is built with Qt 6.8 and libVLC 3. How to build it for Windows, macOS, Linux (and the Flatpak) and Android, how to run the tests and how a release is made: see **[BUILDING.md](BUILDING.md)**.

## 📱 iOS, Android, …?

We are working on making a port to iOS and Android.

- **Android** is on its way to **Google Play**: the same app with a layout for phones, the phone's videos and music, and the same libVLC engine.
- **iOS** follows after Android, through the **App Store**.
- **Apple TV** needs a separate app (the toolkit, Qt, doesn't run on tvOS); that may come later.
- **Windows Phone** has been discontinued. **FreeBSD and OpenBSD** can [run version 2 from source](BUILDING.md#bsd).

## 🤝 Community

- [Contributing guide](CONTRIBUTING.md): bug reports, ideas, translations and code
- [Code of Conduct](CODE_OF_CONDUCT.md)
- [Security policy](SECURITY.md): report vulnerabilities privately
- [Code signing policy](CODE_SIGNING.md): free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org)
- [Accessibility](ACCESSIBILITY.md): what's supported, known limitations and how to report barriers

## 📄 License

- **Code:** [MIT](LICENSE) © Stan Otermans
- **Design:** © [Juxtopposed](https://www.youtube.com/@juxtopposed), used with attribution based on the publicly shared Figma community file.
- Includes [FFmpeg](https://ffmpeg.org) with [x264](https://www.videolan.org/developers/x264.html), licensed under the GPL. Release builds use the slim build from [`app/build/ffmpeg/build.sh`](app/build/ffmpeg/build.sh) (source: the FFmpeg and x264 versions pinned there); development uses [ffmpeg-static](https://github.com/eugeneware/ffmpeg-static).
- Includes [libVLC](https://www.videolan.org/vlc/libvlc.html) 3 by VideoLAN (LGPL 2.1 or later; some plugins GPL), from VideoLAN's official builds on Windows and macOS and from Debian 12 on Linux (see `resources/vlc/README.txt` and `COPYING-VLC.txt` in the app). On Windows and macOS its DVD plugins include [libdvdcss](https://www.videolan.org/developers/libdvdcss.html) (GPL), which reads copy-protected DVDs. Source: [download.videolan.org](https://download.videolan.org/pub/videolan/vlc/).
- MIDI playback uses [SpessaSynth](https://github.com/spessasus/spessasynth_core) (Apache-2.0) and the [FluidR3 Mono](https://github.com/musescore/MuseScore/tree/master/share/sound) General MIDI SoundFont (MIT, see [`app/assets/FluidR3Mono_License.md`](app/assets/FluidR3Mono_License.md)).
- "VLC" and the cone logo are trademarks of [VideoLAN](https://www.videolan.org). This project is not affiliated with VideoLAN.
