## 3.2.66
- ⬇️ **Download a video or its sound from a link** (#183): paste a link in *Open network stream* and choose **Download**, or right-click a saved link in the library. Vela shows what it is and about how large, and you choose the quality, M4A or MP3 for only the sound, the language when a video has several, and the folder. It can go on in the background. It uses yt-dlp, the program Vela already plays these sites with. Only download what you are allowed to. Not in the Microsoft Store and Android versions.

## 3.2.65
- ↩️ **Reset all settings** (#157): a button in Settings → General puts every setting back to its default, after a question. Your library, playlists, media folders, playback positions and own presets stay, and so does the volume.

## 3.2.64
- 💬 **Live subtitles listen to the audio track you hear** (#174). In a film with several languages Vela gave Whisper the file's default track, so with English chosen over Hindi the lines had nothing to do with what was said. They also start again when you choose another track.
- 🏠 **Home shows what you watched last and what is new** (#174). Continue watching kept to the order of the library, so with more than ten videos begun a new one never showed, and Recently added listed the files of your media folders by name.
- 🎉 **The holiday greeting stays above the cat's hat** (#168), also in a low, wide window.
- 🖱️ **Scrolling the settings no longer moves a slider** (#157) that happens to be under the mouse. Hold Ctrl to move a slider with the wheel.
- 🔊 **Audio delay up to 30 seconds** (#181): type the number, in Settings → Audio or in the quick settings. The slider still goes to 10 seconds, so it stays precise. With the sound made later, it is silent for that long at the start and after each jump in the video.
- 🔊 **A large change of the audio delay works at once** (#181) while a video plays. The picture or the sound waited for as long as the change, and the time shown was wrong meanwhile.
- 🔈 **A very short sound no longer says "Cannot play this file"** on a computer without a sound device.

## 3.2.63
- 🔊 **Audio delay up to 10 seconds** (#181), earlier or later, for example for old recordings. It was 1 second at most. You can also type the number, in Settings → Audio and in the quick settings. A delay of more than a second is shown when a video starts, so you don't forget it, and music without a picture ignores it. When you change it a lot while a video plays, the picture or the sound waits for the other for a moment.

## 3.2.62
- 🎉 **The pixel cat celebrates**: on New Year, Valentine's Day, Easter, Halloween and Christmas it dresses up and sits in the corner of the library while nothing plays. Click it for a screen with fireworks, hearts, eggs, bats or snow, and click it there for a new trick. On New Year's Eve it counts down the last minute. In Dutch it also celebrates King's Day and Sinterklaas. It never shows over your video or music, uses only your computer's date, and can be turned off in **Settings → Interface → Holidays**.

## 3.2.61
- 💬 **Live subtitles with a large model** (#174): Large v3 Turbo could go on for minutes without a single line. Whisper got far too much sound at once, and when it fell behind, every piece was given up for a new one before it was done. It now works in short pieces, finishes them, and goes on where the video is. When a model can't keep up with your computer, Vela says so.
- ⚡ **Turning live subtitles off works at once** (#174). Vela stood still until Whisper had finished its piece, which could take many seconds.
- 🎤 **Karaoke for music** (#178): an `.ass` or `.ssa` file with karaoke times next to a song, with the same name, opens in the lyrics view, and each syllable lights up as it is sung. When there is also a `.lrc` file, the karaoke file is used.

## 3.2.59
- 🖼️ **Picture-in-picture has the shape of the new video** (#143) when you open it again after going from a wide video to a tall one or back. The window was right, but the picture and the buttons in it were still laid out for the video before.
- 🪟 **Maximising and restoring the window is clean** (#143) on Windows: the small window's picture and control bar stayed in the top left corner for a moment while the window grew, and a corner of the large picture could flash when it shrank.
- ◀️ **An arrow at the bottom of the sidebar** (#143) shows the names of the views, or only their icons.
- 🏠 **Videos and Music open at their first page** (#143) when you click them, not in the folder you were in. Back still goes to that folder.
- 👆 **The folder names above the library** (#143) show the hand cursor and light up when you point at them, and in a narrow window you see the folder you are in instead of the first ones.
- 📂 **A list in which no file can be played** now always stops after one round (#177). Now and then Vela went through the list again and repeated the message.

## 3.2.57
- 🖱️ **The mini player keeps the mouse to itself**: a click beside its buttons went to the video under it, and that video's label could come up over the play and close buttons, which then did nothing.
- 🎧 **Earphones connected to two devices can go over to the other one** (#180): on Windows, Vela kept a silent sound stream open from the start, for the pixel cat's meow, so for the earphones the computer never stopped playing.

## 3.2.56
- 📺 **Play a TV channel in a new window** (#168): in the right-click menu of a channel, as for videos. In the new window it is still a channel, with its name, favorites and the next and previous channel.
- 🕒 **The time is right beside the timeline** (#168) on both sides; the video quality is now to the right of it.
- 🔍 **Larger play and close buttons on the mini player** (#168).

## 3.2.55
- 🪟 **Picture-in-picture stays in its corner** (#143) when you go from a wide video to a tall one or back, and is always whole on the screen. A tall video now gets a window about as large as a wide one, instead of one just as wide and three times as high, and keeps the timeline and the skip buttons.
- 🖥️ **Back from full screen to your own window size** (#168): after a maximised window had been full screen, the maximise button left a window as large as the screen, so nothing seemed to happen and there was no way back. The maximise button also works in full screen now.
- ✨ **Leaving full screen is clean too** (#168): the small window showed a corner of the full-screen picture for a moment. It now goes through black, like the way in.
- 🔊 **No gap in the sound at a speed change** (#168) when the sound and the picture don't run together, as with an audio delay.
- 🗣️ **The preferred audio language is followed** (#144), also in an MP4 that marks another track as the default, and when the language is only in the track's name. A commentary track is only chosen when there is nothing else in that language.

## 3.2.54
- 🖥️ **Full screen opens cleanly** (#168): on the way in, Windows showed the small window for a moment in the top left corner, with its control bar in the middle of the screen. Full screen now opens from black.
- 🔊 **Volume above 100 % changes at once** (#168): with the volume boost on, a change was heard more than a second later on Windows, because the sound was amplified before it went into the system's buffer.
- 🖱️ **The mouse wheel works on every slider** (#157), in small steps: speed, picture, sound and subtitles in the quick settings, the equalizer, and Settings. While you scroll through a page, a slider that passes under the mouse doesn't change.
- 🪟 **New picture-in-picture window** (#143): a timeline, the time, skip back and forward, mute and full screen, next to play and close. In a smaller window the time goes first, then the timeline, then the skip buttons. Flat icons, and rounded corners on Windows 11.
- 🗑️ **A file that can't be opened no longer counts as watched** (#177): Vela now says so, and with *Move files to the trash after playing* on it is never thrown away. Until now a damaged file, or one another program was using, could be.
- 🔑 **Vela asks for the username and password** (#177) when a server wants them (FTP, SFTP, Windows shares and others), instead of showing nothing. Passwords are no longer kept in the history of *Open network stream*, and are taken out of the links that were already there.
- ➕ **Play in a new window** (#176): right-click a video or a selection in the library. It opens in a Vela window of its own, and what plays goes on.
- 🔲 **The mini player stands out** (#176): a frame with a light edge and a shadow, also around a dark picture.
- 📺 **Episodes keep the name of the show** (#153): *Harry Potter S01E01* instead of only *S01E01*.
- 👆 **A click that closes a menu only closes it** (#168): the video no longer pauses when you click beside a menu, the speed choices or the queue that lies over the video.
- ⚙️ **Quick settings in full screen** (#168) end above the control bar, so *Open advanced settings* stays within reach.

## 3.2.53
- 🪟 **Open files in a new window** (#176): a new setting in *Settings → Interface*. With it on, a file you open from a folder gets its own window, and what plays goes on. Files you open together share one window. It is off by default: a file then opens in the window that is already there, as before.
- 🌐 **Files on a server: `ftp://`, `sftp://` and `smb://` links** (#177): *Open network stream* refused them, although the player can read them. A name and password go in the link: `ftp://name:password@server/film.mkv`.
- 🌍 **The interface is translated again**: more than 200 newer texts were still English in Dutch, German, French, Spanish, Italian, Portuguese and Polish, such as the window for converting, the extensions and the explanations of many settings.
- 🛡️ **AVG and Avast**: they try a new version in a sandbox before its first start, and there the sound output of libVLC crashed. Vela now notices this and uses another output.

## 3.2.52
- 📺 **Live TV: jumping back works** (#167): after watching for a while, 10 seconds back could land somewhere else, because a channel keeps only its last seconds or minutes and Vela counted from the wrong place. Jumps are now exact, the timeline shows where you are in what the channel keeps, and Vela says so when you want to go further back than that. With decoding on the graphics card, a jump could also give a green picture or one that stood still: libVLC's video output is now started again with the new decoder.
- 📺 **TV channels: your list and group stay** (#167): after a restart you are back in the group you chose, for each list.
- 🪟 **The window stays wide enough for the controls** (#167): when it takes the shape of a small video or channel, the timeline, quality, speed and volume keep their room.
- ⏩ **YouTube: a jump inside the loaded part is immediate** (#163): what has come in is kept (about five minutes at 1080p) instead of downloaded again. Damaged pictures after a jump or a pause are no longer shown.
- 🔄 **yt-dlp** (#163): the button in *Settings → Network* now says *Check for updates*, and *Up to date* when you have the newest.
- 🖥️ **No more flash on the way into full screen** (#168): the control bar slid across the middle of the picture.

## 3.2.51
- 💬 **Sync subtitles automatically listens to the whole film** (#174): ten minutes were often too little to be sure, because music and effects sound like speech to the detector and quiet talk isn't heard. It then said there was too little speech. Going through a whole film takes about half a minute on a fast computer. It now also finds subtitles that are up to ten minutes off, and ones made for another frame rate, which drift further and further away. When the subtitles belong to another version of the film, it says so. For streams it still listens to ten minutes.
- 🔑 **Stay logged in to OpenSubtitles** (#174): OpenSubtitles ends a login by itself after some time, which looked as if an update of Vela logged you out. On Windows you can now turn on *Keep me logged in* when you log in: Vela then logs in again by itself. Your password is only stored if you turn this on, encrypted by Windows, on your own computer.
- 🔎 **OpenSubtitles: a failed connection is tried again** (#174): searching and downloading failed at once when a connection was refused or broken off. Vela now tries up to three more times, each time with a new connection.
- 🍎 **macOS: from full screen to a maximised window**: the window could go back to full screen, because Vela asked for a new state while macOS was still busy with its animation. Vela now waits for the animation.

## 3.2.50
- 🧊 **The picture no longer stops after a pause** (#171): with decoding on the graphics card, pausing at the wrong moment left its decoder without room for the next picture. It gave up after a second, and after the pause the picture stood still while the sound went on. This could happen with any graphics card. Vela now hands the card its work in a way that this can't happen. If the decoder does give up, for example because the card's driver restarts, Vela opens the video again at once where it was. The restart that 3.2.49 did inside libVLC could make it worse, and is gone for the graphics card.

## 3.2.49
- ▶️ **YouTube: jumping in a video works at every quality** (#163): at some qualities the picture froze or went black after a jump, because YouTube gives those streams in another form that libVLC reads wrongly when the sound is apart. Vela now prefers the other form, and puts picture and sound together itself where there is no choice. When YouTube refuses a stream halfway, Vela asks for a new address and goes on where it was.
- 🔄 **yt-dlp updates itself again** (#163): *Update now* could fail without saying so, and an old yt-dlp no longer gets every video from YouTube. Vela now downloads and checks the new version itself, shows how far it is, and says when you have the newest or what went wrong. A yt-dlp older than 45 days is updated before the next video.
- 🧊 **A picture that stands still** (#171): 3.2.48 didn't notice it, because libVLC keeps showing the last picture. Vela now counts the pictures libVLC really decodes, for YouTube too. When the graphics card's decoder gives up, libVLC starts it again; if that doesn't help, Vela opens the video again where it was, and the second time with the processor.
- 💬 **Sync subtitles automatically** (#163, #174) is new inside: it listens to ten minutes instead of one, in a few seconds, with a small speech detector that comes with Vela, so you no longer need to download a Whisper model for it. It also works in films with a lot of talking. Stopping it no longer makes Vela hang.
- ⏩ **No gap in the sound when you change the speed** (#168): libVLC counted the new speed from the wrong moment, so it threw away sound or played silence at each change.
- 🎧 **Choose the language of a YouTube video** (#163): for videos dubbed in several languages, the *Audio track* menu lists them, with the original marked.
- ⏳ **A stream that waits for data shows the loading circle** (#163).

## 3.2.48
- ▶️ **YouTube plays reliably again** (#163): videos could play without sound, with a black picture, or with a picture that froze while the sound went on. YouTube gives its videos only in small pieces and refuses or slows down a player that asks for a whole file at once, as libVLC does. Vela now asks for the pieces itself, some way ahead, and asks again when one fails. Starting and seeking are faster too, also in 4K.
- 💬 **Blu-ray (PGS), DVD and TV subtitles are back** (#174): with hardware decoding on, image subtitles didn't show. libVLC can't draw them into the graphics card's pictures, so Vela decodes on the processor while one is on. The same goes for DVDs, whose menus are drawn that way too.
- 🧊 **A picture that stands still** (#171): when a video file's picture stops while the sound goes on, for example because the graphics card's decoder gave up, Vela notices after 5 seconds and goes on from there with the processor. A frame also never waits longer than a quarter of a second for its turn on the screen.
- ⏩ **A speed button** (#168): in the control bar, on the right. Scroll over it to change the speed by 0.1, middle click for 1×, click for the usual speeds up to 4×, a slider and − / +. You can hide it in *Settings → Interface → Player controls*. In a small window the timeline keeps its room: the speed button, the quality and the volume bar make way for it.
- 📶 **See how far a video has loaded** (#163): for YouTube videos the timeline shows in a lighter colour how far the video has come in.
- ⌨️ **Keyboard shortcuts** (#168): the scrollbar is now beside the keys instead of over them.
- 🎧 **The audio track you chose stays** when Vela opens a file again, for example after you change hardware decoding.

## 3.2.47
- 💬 **Subtitle files that stayed empty** (#174): an .srt saved as UTF-16 (Notepad's *Unicode*), with doubled line ends or without numbers gave no lines, so nothing showed and *Sync automatically* stayed grey. Vela now reads .srt files itself. Lines also no longer end up on the wrong track when the video's own subtitle tracks are found a moment later, and a subtitle file no longer waits until a track has been read out of a large video.
- 🔎 **OpenSubtitles says what went wrong** (#174): instead of only *Check your internet connection* you see the reason: the address was not found or the connection was refused (some internet providers block it), no answer in time, no secure connection, or the server's own error with its number.
- ⬇️ **Whisper models: see the download** (#174): a progress bar with the MB so far and the speed. A dropped connection goes on where it was instead of starting over. The model in use has a check mark, and buttons you can't use now look that way.
- 📋 **Menus fit the window** (#168, #174): a menu that is higher than the window gets a scrollbar, and a long subtitle name is cut off with … (point at it for the whole name). A menu is now as wide as its longest item, so translated labels no longer run into their keys. *Check for updates* is gone from the ⋯ menu; it is in *Settings → About*.
- 🌍 **More of the app translated**: texts that were still in English are now in Dutch, German, French, Spanish, Italian, Portuguese and Polish too.

## 3.2.46
- 🛍️ **On the way to the Microsoft Store**: the Windows build now also makes an MSIX package for the Microsoft Store, signed by Microsoft, so Windows trusts it without a warning. That version opens videos, music and playlists like the installer does (with *Compress or convert with Vela Player* in the right-click menu), and the Store keeps it up to date: *Check for updates* opens its page there. The installer and the portable version stay as they are.

## 3.2.45
- 🗑️ **Into the Recycle Bin after watching** (#172): turn on *Settings → Playback → Move files to the trash after playing* (or the player's menu → *More settings*). A file on your computer that plays to its end goes to the Recycle Bin (the Trash on macOS and Linux) and out of the library. Handy for episodes you watch once. A bar with *Undo* puts it back, and it stays in the Recycle Bin until you empty it. Streams and links are never touched. You can also move the file that's playing yourself: ⋯ next to the logo → *Move to the Recycle Bin*.
- 🔑 **Videos that need you to be signed in** (#173): *Settings → Network → Sign in with the cookies of* lets yt-dlp use the cookies of your browser (Firefox, Chrome, Edge, Brave, Opera, Vivaldi, Safari on macOS). Age-restricted YouTube videos and videos on Twitter/X or Facebook then play when you are signed in there. yt-dlp reads the cookies on your computer; nothing is sent anywhere else. Firefox works best: on Windows, Chrome, Edge and Brave lock their cookies while they are open. Off by default.

## 3.2.44
- 📺 **Choose the quality of a stream** (#167): click the resolution badge (for example *720p HD*) next to the timeline. It shows *Auto* and the qualities the stream offers. Pick one and it keeps playing at that quality from where it was. This works for TV channels, other streams with several qualities and video sites.
- 🐛 **TV channels: the brief zoom into the top left corner is gone** (#167): when a stream changed quality, it still sometimes showed a corner of the picture for a moment. Each frame now carries its own size, so a frame from before the switch can't be shown at the new size, or the other way round.
- 📊 **Statistics** (#171): the player's menu (bottom right) → *More settings → Statistics*, or ⋯ next to the logo, shows, per second, what libVLC decoded, showed and lost, how many frames went to the window and how many Vela left out, damaged data, the stream's bitrate, the decoder's output format and the screen's refresh rate. It shows where frames go missing: in decoding, in libVLC or on their way to the screen.
- 💬 **Sync subtitles automatically** (#163): *Subtitle → Sync automatically* (or Shift + G). Whisper listens to the next minute, on this computer, and Vela moves the subtitle file to where people speak. Only when someone speaks is compared, not what is said, so subtitles in another language work too. It needs a model for live subtitles.
- 🗜️ **Compress or convert** (#150): the explanation behind an ⓘ now floats over the window, one at a time, so the window no longer jumps and *Close* and *Start* stay in view. Click the ⓘ or the explanation to close it.

## 3.2.43
- 🎞️ **No more skipped frames on Linux and macOS** (#171): where Vela doesn't know the screen's refreshes, it showed the newest frame each time the window drew, so when two frames came between two refreshes one was skipped. With a video about as fast as the screen (60 fps on a 60 Hz screen, as on a Steam Deck) that was a small stutter every few seconds. Each frame now gets its own picture. Measured with 143 fps on a 144 Hz screen: no frames lost, before about one a second.
- 🐧 **Hardware decoding on Linux** (#171): *Automatic* now decodes on the processor. libVLC chose VA-API, whose pictures Vela copies back from the graphics card, and on a Steam Deck that made 4K HEVC stutter and broke the picture up. Choose *VA-API* under *Settings → Performance → Hardware decoding* to decode on the graphics card.

## 3.2.42
- 🐛 **TV channels: the picture zoomed into its top left corner** (#167): when a stream went to a higher quality, only a part of the picture showed. This could happen with every stream that has several qualities.
- 📺 **TV channels in the side panel** (#167): while you watch, the side panel shows the channels, so you can switch without leaving the player.
- 🖱️ **Right-click menu in text fields** (#170): cut, copy, paste and select all. *Open network stream* also fills in a link you just copied, and links to My.Mail.Ru go through yt-dlp.
- 💬 **Labels when you point at a button** (#168), and the whole title, length, size and date when you point at a file in the library (*Settings → Interface* to switch that off).
- 📁 **The section's name in the title bar** (#167, #168): click it while something plays to go back to that folder or section.
- ⌨️ **Picture-in-picture** (#143): with a key of your own, that key now also closes it. Your keys for play, seek and volume work in its window too.
- 🗜️ **Compress or convert** (#150): the window no longer jumps when you choose another tab.
- The welcome screen is no longer in the main menu (#169). You can still open it under *Settings → General*.

## 3.2.41
- 📺 **TV channels** (#165): a new page for channel lists (.m3u, "IPTV"):
  - add the list of your provider with its link or as a file. Vela loads a link again once a day, and keeps the last copy for when it can't be reached;
  - the channels show with their logo, by group, with a search and **favorites** (the star). Next and Previous go to the next channel;
  - the new extension **Free TV channels (iptv-org)** (*Settings → Extensions*) adds over ten thousand publicly available channels, by category and by country. Vela holds no channels itself: the extension only links to the lists of the iptv-org project;
  - the channels stay out of the library, so a list of thousands doesn't slow it down. Logos come from the channels' own sites and can be switched off (⋮ → *Show logos*);
  - anyone can make an extension with links to channel lists.

## 3.2.40
- 🎞️ **Smooth camera pans** (#140): frames now land on the screen's refreshes evenly. A 24 fps film on a 144 Hz screen shows every frame for exactly 6 refreshes; before, about one frame in seven or eight stayed 5 or 7 refreshes, which made pans judder. Vela now follows the refreshes of the screen the video is on, works out from libVLC's timing which refresh each frame belongs to, and while a video plays the window draws at every refresh. Measured at 144 Hz: 96–97 % of the frames exactly even, before 72–89 %. On Windows; elsewhere frames still show as they come.

## 3.2.39
- 📺 **Links to YouTube and other video sites play** (#156, #163):
  - open a link to YouTube, Vimeo, Twitch, SoundCloud, Dailymotion and many more (*Open network stream*, or paste it), and it plays, with its title;
  - this works through yt-dlp, a free program. Vela downloads it once, after asking (about 18 MB, from yt-dlp's own GitHub page, checked against its checksums), and it updates itself once a week;
  - Settings → Network → *Video sites*: play such links (the default), also any other web page, or off; download, update or remove yt-dlp;
  - the quality follows *Maximum quality*, with H.264 first, which every graphics card decodes.
- 🎬 **4K HDR plays smoothly** (#164): 10-bit video (nearly all HDR) now stays 10-bit all the way to the screen. Before, every frame was first turned into 8 bits on the processor, which for 4K at 60 frames a second dropped about one frame in five. Ordinary 8-bit video is unchanged.
- 🎞️ **Compress or convert** (#150):
  - a small **target size** stays sharp: the picture keeps its resolution while the size allows it, otherwise at most 720p, and for very little room 15 frames a second with mono sound, instead of a much lower resolution. Text in a screen recording stays readable;
  - **Smaller** shows about how large each resolution makes the file (≈ 21 MB), from a short trial of the video;
  - it opens in a **window of its own** with its own taskbar button: **Minimize** puts only that window away, and Vela stays open;
  - jobs **running in the background** show in Vela's title bar with their progress, like a browser's downloads. Click to see one;
  - quitting Vela while a file is being made asks first, and a stopped file is removed.

## 3.2.38
- ✨ **Extensions** (Settings → Extensions) (#163):
  - extensions add **colour themes**, **SoundFonts** for MIDI, **fonts** for subtitles and **radio or TV stations**;
  - install one from the built-in list with one click, with *Install from file…*, or by dropping a `.velaext` file on the page;
  - switch each one on or off, update it when a newer version is in the list, or remove it;
  - *Find more extensions* opens the list on GitHub, with how to make your own;
  - extensions hold no program code, only data, and Vela checks every package when it is installed;
  - to start with: **Vela colour themes** (Midnight, Forest, Plum and Paper) and **SomaFM radio** (ten stations).

## 3.2.37
- 🐛 **Subtitles with accents show every line:** `.srt` files saved in an older character set (Windows-1252, common for Spanish, French or Portuguese subtitles) lost every line with á, é, ñ and the like. They are now read in the right character set, and Settings → Subtitles → *Character set of subtitle files* picks another one (Cyrillic, Greek, Turkish, Arabic …) when needed (#158).
- 🚀 **Hardware decoding:** videos are decoded on the graphics card by default on Windows (Direct3D 11), much less work for 4K and HEVC: a 4K HEVC video went from 70 % to 20 % of a processor core, so laptops stay cooler. Settings → Performance → *Hardware decoding* (Automatic, Direct3D 11, DXVA2 or Off), and *Graphics card* chooses between power saving and high performance on computers with two (#159).
- ✨ **Shuffle play:** a shuffle button at the top of every library page plays everything on it in a random order, and *Shuffle play* is in the right-click menu of playlists and folders (#160).
- ✨ **Compress or convert, improved** (#150):
  - **Compress or convert with Vela Player** in the Windows Explorer's right-click menu opens only the dialog, in a small window of its own, also for files on a USB drive or outside the library;
  - (i) buttons explain the resolution, format and frame rate;
  - the original's size is shown, and the new file's size when it is done ("Done — compressed to 8.4 MB (under 10 MB)"), with what it is doing while it works;
  - the choices are locked while it works; *Run in background* and *Minimize* keep it going, and × asks whether to stop;
  - another file gets its own dialog, so two can be made at once;
  - audio files can be compressed to a target size too (MP3, M4A).
- ✨ **Media information shows the file size** (KB, MB or GB) (#150).
- ✨ **The subtitle menu in two parts:** subtitles from a file, and live subtitles (Whisper) with the spoken language and *Translate into English* right in the menu (#161).
- ✨ **The mouse wheel over the seek bar seeks** by the skip interval (Settings → Playback) (#157).
- 🐛 **Picture-in-picture resizes without trembling** (#143).

## 3.2.36
- ✨ **Compress or convert** (right-click a file, or the menu while it plays → *Compress or convert…*), with Vela's own FFmpeg (#150):
  - **Smaller:** a lower resolution (720p down to 144p), a much smaller file that still looks good on a phone;
  - **Target size:** under a size in MB for upload limits (Discord, WhatsApp, e-mail), in two passes; the quality and resolution follow from the size and the length;
  - **Video format:** MP4, MKV or MOV (H.264), optionally at another frame rate;
  - **Audio only:** the sound as MP3, M4A, FLAC or WAV.

  The new file goes next to the original, which stays as it is. A progress bar shows how far it is, and it keeps going when you close the dialog.

## 3.2.35
- ✨ **HDR videos look right on an ordinary screen:** HDR10 and HLG videos are mapped to the screen's normal range (tone mapping on the graphics card), instead of looking flat and pale. On by default; Settings → Video → HDR to SDR, and in the quick settings while an HDR video plays (#154).
- ✨ **Clean titles:** the library and the title bar show `Movie Name (2023)` or `S01E02 Episode Title` instead of file names with dots, website names and tags like 1080p or WEB-DL. Names you set yourself stay; Settings → Interface → Clean up titles (#153).
- 🐛 **The skip buttons show their icons** (circular arrows), and Skip takes any number of seconds (Settings → Interface → Player controls) (#155).
- 🐛 **Restore after maximising from full screen, also with Windows' own maximise button** (Windows 11 handles that click itself), and the full-screen button shows inward arrows while in full screen (#148).
- ✨ **Picture-in-picture resizes smoothly from every edge and corner,** in the video's shape and within the screen, and its buttons have round hover backgrounds that match (#143).

## 3.2.34
- 🐛 **The volume OSD says what you hear:** with the volume boost below 100 %, the volume bar could reach 100 % while the sound stayed at the maximum you set, and the OSD said 100 %. It now shows the real level, with "(maximum)" when the limit is reached (#151).
- 🐛 **Restore after maximising from full screen** goes back to the normal window, not to full screen again (#148).
- ✨ **Window at start** (Settings → Interface): as last time (now also its size and place), maximized, or normal size (#148).
- 🐛 **No black bars when you hide the interface** in a window: the window takes the video's shape again, as when you leave full screen (#149).
- ✨ **Subtitle files show their language:** `film.en.srt`, `film.eng.forced.srt` or `film.Arabic.srt` now read `English — …`, `Arabic — …` in the subtitle lists (#146).
- ✨ **The buttons beside play can skip** 5, 10, 20, 30 or 85 seconds back and forward instead of going to the previous or next file (Settings → Interface → Player controls). P and N still change files (#152).
- ✨ **Picture-in-picture:** it keeps the video's shape when you resize it, and its buttons sit on dark round plates so they show on any picture (#143).
- 🚀 **Start after a boot (Windows):** Qt's own files for building the window are also read in the background at the start, in parallel with the window, instead of one by one while it is built (#142).

## 3.2.33
- ✨ **Picture-in-picture, easier to use** (#143):
  - it opens in the bottom-right corner of the screen, or where you left it last time;
  - it can be resized at every edge and corner;
  - the buttons sit at the edges (back to the app top left, close top right, play/pause bottom middle), so the picture stays free;
  - **I**, Space and Esc also work when the picture-in-picture window has the focus;
  - a picture-in-picture button in the title bar while a video plays (Settings → Interface can hide it).
- 🚀 **Start after a boot (Windows):** Qt's own video files and VLC's hardware-decoding plugins are also read in the background while the window is built, and startup.log now also notes when a file opened at start was added, opened and showed its first picture (#142).

## 3.2.32
- 🚀 **Faster start after a boot (Windows):** libVLC's files are read while the window is being built, instead of after it. Right after a boot that reading took 1 to 3 seconds on top of the window's own start (#142).
- ✨ **Picture-in-picture draws once:** while it is open, the main window no longer draws the video too (it says the video plays in picture-in-picture, with a button to bring it back), which saves work and memory (#143).
- ✨ **Track names lead with the language:** audio and subtitle tracks named after a website (`1.targamovies.tw`) now read `Hindi — 1.targamovies.tw` in the menus and settings, so the language is never cut off or missing (#146).
- ✨ **Check for updates, What's new and About in the menu** (⋯ at the top left; on a Mac in the app menu), with the version number, for when automatic updates are off (#147).
- 🐛 **Length and seeking for files played through FFmpeg:** a file opened before Vela had finished looking at it kept an unknown length, so its seek bar didn't work. The length now arrives as soon as it is known.

## 3.2.31
- 🐛 **No gray, blocky frames after seeking or resuming:** frames whose reference frames are missing (right after a seek, or when a file resumes where you left off) came out with gray blocks for a moment. They are no longer shown; the picture waits for a whole one. Streams keep showing them, so a stream that loses data doesn't freeze (#145).
- 🚀 **Faster first start (Windows):** libVLC's plugin cache didn't match the installed files, so every start loaded all ~300 of its plugins, which took seconds after a fresh boot. On the first start of a new version it is now rebuilt once; after that libVLC starts about 4× faster (#142).
- ✨ **Preferred audio language** (Settings → Audio): when a file has several audio tracks, the one in your language plays (#144).
- ✨ **Picture-in-picture:** press **I** to open or close it, and it now stays on screen when you minimise the main window (#143).

## 3.2.30
- ✨ **Network buffer** (Settings → Playback): how many seconds of a stream Vela loads ahead (1 to 60), against stuttering on a slow connection, without typing VLC options. For HLS and DASH streams (.m3u8, .mpd, most streaming sites), which VLC buffers with its own module, 30 and 60 seconds stretch that buffer too; shorter choices already fit inside it (#141).

## 3.2.29
- ✨ **Maximum volume** (Settings → Audio): Vela never plays louder than this, whatever the volume bar, the mouse wheel, the keys or the volume boost say. It protects small laptop speakers. No limit by default (#139).
- 🎨 **The logo in your colour:** the logo at the top left, in an empty library, in the welcome screens and on the start screen, and the icon in the taskbar now have the accent colour you choose in the settings. A shortcut pinned to the taskbar can keep the program's own orange icon.
- 📖 **Videos from your browser:** the README and the site explain how the Open in VLC extension plays web videos in Vela, and how an extension that shows a frame's own address finds the original link when a site embeds the video from another site (#128).

## 3.2.28
- ✨ **Subtitles read aloud** (Settings → Subtitles → Read aloud, or **T**): the computer's own voices read each subtitle line, also the live subtitles. Windows' narrator voices (more with a language pack), macOS' voices, speech-dispatcher on Linux; nothing is sent anywhere. Choose the voice, speed and volume, and how far the film's sound goes down while a line is read (#138).

## 3.2.27
- 🐛 **No lower pitch after seeking, without dropouts:** after quick seeks, VLC's playback engine played up to 1.1 % slower for a few seconds to get back in time, which lowered the pitch audibly (#119). Vela's libVLC now does the same correction but never more than 0.3 % (about 5 cents). Unlike 3.2.23's fix, no sound is thrown away (#133, #134); a small timing difference after a seek just takes longer to catch up.

## 3.2.26
- ✨ **Remove black bars automatically** (Settings → Video, and the quick settings): black bars inside the video (letterbox, pillarbox) are found in the frames that play and cut off. Frames from several moments must agree, so a dark scene or a logo on black does not cut the picture. Your own crop goes first. Off by default (#137).
- 🐛 **The whole picture again (Windows):** libVLC drew each frame a few rows taller than the video and Vela showed only its top: the picture was stretched a little and its bottom was cut off (7 % at 360p, 2.5 % at 720p, 1 % at 1080p). Frames now have the video's own size.

## 3.2.25
- ✨ **Shuffle starts at the beginning:** what shuffle picks now plays from the start instead of where you left off. A file you open yourself still resumes (#135).
- ✨ **Left-click in player** (Settings → Controls → Mouse): *Play / pause* (as before) or *Nothing*. Thanks to MrTomRod (#136).
- 🐛 **Really maximised (Windows):** starting maximised only gave the window the size of the screen, with round corners and a gap around it; Windows itself now maximises it. The same goes for coming back from fullscreen and from minimised (#134, #129).
- 🐛 **The window stays on its screen:** with several screens at different scaling, a window that came out too big for its screen was moved to the main screen; it now stays on its own screen at a size that fits.

## 3.2.24
- 🐛 **Sound cutting out or glitching:** 3.2.23 used a changed libVLC core against the lower pitch after seeking (#119). That change is the likely cause of sound dropping out (#133) and glitching at higher speeds (#134), so Vela uses VideoLAN's own libVLC again. The lower pitch for a few seconds after quick seeks can occur again until there is a better fix.
- 🐛 **Stop and pause while libVLC starts:** a file that was stopped or paused in that moment started playing anyway (since 3.2.22).

## 3.2.23
- ✨ **Live subtitles:** Whisper listens to what plays and writes what is said as subtitles, in about 100 languages, on this computer (nothing is sent anywhere). Turn it on with **Shift+V**, under *Subtitles* in the player or in the quick settings; it starts where you are, keeps ahead of playback and follows seeks. Choose and download a model once under *Settings → Subtitles → Live subtitles* (Tiny 75 MB to Large v3 Turbo 547 MB), the language (or automatic) and optionally a translation into English. What it wrote can be saved as a .srt file (#132).
- 🐛 **No more lower pitch after seeking:** after quick seeks, VLC's playback engine corrected a small timing difference by playing slower (or faster) for a few seconds, which made the sound lower (or higher). Vela now uses libVLC with a fix that corrects it at once, on Windows, macOS and Linux (#119).

## 3.2.22
- 🐛 **The window no longer waits for libVLC:** on some PCs starting libVLC (VLC's playback engine) sometimes takes 15–45 seconds, and the window stayed away all that time. libVLC now starts in the background: the window and the library are there at once, and a file you opened plays as soon as libVLC is ready (#131).
- 🔧 **startup.log** also shows how long loading libVLC's files took (*libVLC loaded*), apart from starting it, and waits for libVLC before it writes the line (#131).

## 3.2.21
- 🐛 **Slow starts:** when Vela is opened while an earlier Vela is still closing (or hangs), the new start no longer hands its files to that one and stops; it opens by itself after at most 3 seconds. A Vela that is closing also no longer accepts files from a new start (#131).
- 🔧 **Start times:** every start writes how long its parts took (from Windows starting the program to the window and the library) to *startup.log* in Vela's data folder, the last 30 starts, so a slow start can be looked into (#131).

## 3.2.20
- 🐛 **Streams from "Open in VLC" play again:** Vela now reads VLC's command line the way VLC does. The page's referrer and the browser's user agent (`--http-referrer`, `--http-user-agent`) go with the stream, so sites that require them no longer refuse it; the web page itself is no longer put in the queue; and `:meta-title=` gives the item its title (#128).
- 🐛 **A maximised window stays maximised after minimising:** it came back as a normal window (#129).
- 📝 **What's new on the release page:** every GitHub release now starts with that version's changes, and links to the website (#130).

## 3.2.19
- ✨ **Video quality in the playback bar:** next to the length, a small label shows the picture's quality, such as *480p SD*, *720p HD* or *1080p Full HD*. For streams (HLS .m3u8, YouTube) it changes when the stream changes quality; a click shows the exact size. It can be hidden under Settings → Interface → Player controls (#127).
- ✨ **Maximum stream quality** (Settings → Playback): streams that come in several qualities (HLS and DASH, YouTube) never play above the chosen height (1080p, 720p, 480p or 360p), which saves data and work (#127).

## 3.2.18
- ✨ **Saving battery** (Settings → Video): **Deinterlacing** can be set to Automatic (as before), Off or On; **Sound only** plays just the sound of videos without decoding the picture (also in the menu under *Video*); **Power saving** decodes video with less work (H.264's in-loop filter skipped, faster decoding, no post-processing). A change applies at once to what is playing (#126).

## 3.2.17
- ✨ **Extra VLC options:** Settings → Playback → *Extra VLC options* takes VLC command-line options for settings that aren't in Vela, such as `--network-caching=60000`. Options that work per file apply from the next file on, the others after a restart; if libVLC doesn't know an option, Vela starts without the extra options instead of not playing (#123).
- ✨ **Right and middle mouse button in the player:** Settings → Controls → Mouse. Right-click can open the menu (as before), switch fullscreen on and off, or play/pause; middle-click can do nothing (as before), play/pause, stop, switch fullscreen, mute or quit (#124).
- ✨ **Remove text from names:** with several items selected, *Remove text from names…* takes a piece of text out of all their names, such as the artist and album at the start of every track (suggested: the beginning they share). Only the names in Vela change, not the files; *Original names* brings them back (#125).

## 3.2.16
- 🐛 **The update's installer no longer stays behind:** on Windows, the installer that an update downloads into the temp folder is removed once the new version has started (#122).

## 3.2.15
- 🐛 **Chapters and bookmarks window:** Ctrl+Shift+B did nothing, because the window was missing in v3. It lists the file's chapters and your bookmarks: click a time to jump there, rename or remove a bookmark, or add one at the current place. It is also in the menu under *Playback* (#120).
- 🐛 **OpenSubtitles login that ran out:** after a restart the app could show you as logged in while every download asked you to log in, because OpenSubtitles no longer accepted the saved login. A login that has expired or is refused is now dropped, with a message to log in again (#121).

## 3.2.14
- 🐛 **Repeat starts the song from the beginning:** a song that resumed from its saved place went back to that place every time it repeated (#118).
- 🐛 **Every mouse wheel notch scrolls the same distance:** in the library, the sidebar, the queue and Settings, every other notch could go further than the one before (Qt carried the speed of one notch into the next). The scroll speed setting still applies (#116).
- ✨ **Subtitle delay up to ±60 seconds** in the quick panel (it stopped at ±10) (#117).
- 🐛 Holding a skip key (→/←) seeks at most four times a second, with the steps in between added up, instead of at every key repeat (#119).

## 3.2.13
- 🐛 **Seeking in Ogg files lands where you click:** in some .ogg files playback jumped seconds past the chosen point, more the further into the song. libVLC's own Ogg reader seeks inaccurately; an Ogg file is now copied once into Matroska (without re-encoding, kept with the app's data) and played from that copy, where seeking is exact. The first seek in a new file switches to the copy (#114).
- 🐛 **The search field lets go:** a click outside it ends typing, so the keyboard shortcuts work again instead of typing into the search (#115).

## 3.2.12
- 🐛 **The waveform reaches the end of the song:** for some files (Ogg without an index) it stopped halfway, because it was spread over a first guess of the length. It now follows the sound itself; waveforms that were saved cut off are made again (#114).
- ✨ The waveform's bars have room around them in the timeline, as in the design (#114).

## 3.2.11
- ✨ **Waveform in the timeline for music:** a song shows how loud it is across its length as bars in the timeline, as in the design, so its parts are easy to find and bookmark. It is read once per song and kept; *Settings → Interface → Waveform in the timeline for music* switches it off (#114).

## 3.2.10
- 🐛 **A crash during long playback is fixed:** the app could stop while a video played, more often with 60 fps videos. A picture could be written again while it was still being drawn; now it is used again only when nothing shows it any more (#112).
- ✨ **The queue lies over the video,** as in the design, so the picture keeps its size. *Settings → Interface → Queue beside the video* puts it next to the video again (#110).
- ✨ **Clear queue:** the bin in the queue's header leaves only what plays now. With *Settings → Playback → Play only the file you choose*, a file you click plays alone instead of with the rest of its list (#110).
- ✨ **Shift+L shows or hides the sidebar,** also in the player (Q opens the queue panel there since 3.2.8). The key can be changed in Settings → Controls (#111).
- ✨ **Rescan from the library:** a button in the toolbar, *More → Rescan* and F5 look for new files in your media folders (#113).

## 3.2.9
- ⚡ **Big libraries, faster again:** files found together are read together, so the first scan of 10,000 files takes about 45 seconds (it was over 4 minutes in 3.2.7).
- ⚡ Sorting and opening a long list (Music, All media) is more than twice as fast.

## 3.2.8
- ✨ **Queue next to the video:** a panel on the right of the player with what plays now and next. Open it with the new button in the control bar or with Q; click a row to play it, drag its handle to reorder, × takes it out of the queue. Sort, repeat, shuffle and add are in its header (#110).
- ⚡ **Big libraries are read much faster:** the first scan of 10,000 files took over 4 minutes and now under 2. More files are read at the same time, and the list is refreshed less often while they come in.

## 3.2.7
- ✨ **Scroll speed:** lists scroll faster with the mouse wheel, and *Settings → Controls → Mouse → Scroll speed* sets how fast (50% to 400%, 100% is your system's own speed) (#109).

## 3.2.6
- 🍎 **macOS feels like a Mac app:** the system's window buttons (top left), a menu bar, the ⏯ key and Control Center (Now Playing), and a picture-in-picture window that stays over full-screen apps (#108). Files opened from Finder play (#105).
- ✨ **Drop shadow for subtitles** (Settings → Subtitles) (#107); a **YouTube-red accent colour** (#101).
- ✨ Starts maximised from a shortcut set to *Run: Maximized*, or with `--maximized` (#104).
- ✨ A playlist file you open (.m3u, .m3u8, .xspf, .pls) plays and is kept under Playlists; older .m3u files that aren't UTF-8 are read correctly (#106).
- 🐛 A window that came back from maximised at a few pixels (or bigger than the screen) gets its last good size back (#102).
- 🔧 The log (Settings → General → Save a log) also records what the window does (#96).

## 3.2.5
- 🐧 **Linux:** the window is no longer see-through. On some systems everything in it came out transparent: the window seemed to vanish with dark content (lyrics, a paused frame) or blended with the desktop. The rounded corners now come from a window mask (#96, #100).
- 🐛 The window draws again after every window-state change (maximise, tiling, Super + arrows) (#96).
- 🔒 Settings → Privacy links to the privacy policy.

## 3.2.4
- ✨ **Original size (1:1)** (right-click → Video): the window wraps the video at its own size, one video pixel on one screen pixel, for upscalers such as Lossless Scaling (#99).
- ✨ **Sharp upscaling** can be switched on and off in the right-click Video menu (#99).

## 3.2.3
- ✨ **Your own video filter presets:** set the filters, then *Save as preset…* in the Video tab of the quick settings; remove one from the same list (#98).
- 🐛 **Shift + letter shortcuts** work next to the plain letter, also with input methods like Telex and with Caps Lock on (#97).
- 🐛 A click on the video closes the quick settings (without pausing), and lists open upward when there is no room below them (#98).

## 3.2.2
- ✨ **The window keeps the video's shape while you resize it**, like mpv (with *Resize window to the video* on) (#89), and the **corners resize both ways** (#87).
- 🐛 **A maximised window on a screen without a taskbar** (or with one that hides itself) is no longer taken for fullscreen: the window doesn't get smaller after you leave the player, and videos don't open in fullscreen (#95).
- 🐛 **Seek-bar previews and thumbnails of AV1 videos** (YouTube downloads): FFmpeg now has dav1d, VLC's AV1 decoder (#94).
- 🐛 With *Auto-hide sidebar*, opening the sidebar in the player no longer shows it again in the library (#91). Music covers in their own size (#83).
- 🐧 **Linux / GNOME:** GNOME's own file and folder dialogs now really load (#84); square corners for a window snapped to half the screen (#85); the window no longer resizes itself after Super + arrow with music playing (#96).

## 3.2.1
- 🐛 **Touchscreens and pens:** a tap on maximise isn't undone anymore, a tap on the title bar no longer makes a maximised window smaller, and in fullscreen the title bar stays while the pen was last at the top (#95).

## 3.2.0
- ✨ **Sharp upscaling** (Video → Filters): low-resolution videos are scaled up more sharply, with AMD FidelityFX's RCAS sharpening (#81).
- ✨ **The window keeps the video's shape:** with *Resize window to the video* on, it takes the video's shape again after you resize it (#89).
- ✨ Settings → Interface: hide the **file name** or the **folder** in the title bar (#90).
- 🐛 Starts maximised also from a desktop shortcut (#73); the sidebar stays hidden after a restart (#91).
- 🐛 Seek-bar previews of videos with an embedded thumbnail show the video (#94); music covers are sharp (#83).
- 🐛 The title bar fits narrow windows (#86).
- 🐧 **Linux / GNOME:** rounded window corners (#85), resizing at the edges works (#87), GNOME's cursor theme (#88) and GNOME's own file and folder dialogs (#84).

## 3.1.1
- 🐛 **No white line round the picture in fullscreen** on Windows 11 (#80).
- 🐱 The pixel cat's blink is easy to see now: its eyes really close and it tilts its head (#77).

## 3.1.0
- ✨ **VLC Redesign is now Vela Player**, with a new icon: a sail (*vela*) that is a play button. Juxtopposed's design stays the same. Your settings, library, playlists and positions come along, and the update replaces the old app.
- ℹ️ Why: "VLC" and the cone are VideoLAN's trademarks, and the app stores (Android and iOS versions are on the way) only accept apps with their own name and icon.
- 🎹 **MIDI plays again** when .mid was on the "always play with FFmpeg" list: MIDI always goes to the built-in synthesizer (#76).
- 🐱 The pixel cat says meow out loud again (at the player's volume), and its mouth opens wide enough to see (#77).

## 3.0.7
- ✨ **360° video:** 360° videos are shown as a view you look around in. Drag to look, use the wheel to zoom, and use the right-click menu → Video to turn it on for files that don't say they're 360° (#78).
- ✨ **Resume where you left off: Always, Ask or Never.** With *Ask* a video starts from the beginning and a bar offers to continue where you were (#79).

## 3.0.6
- 🐛 The cursor stays visible in Settings, dialogs and menus opened in fullscreen (#60).
- 📦 **Flatpak with updates:** `flatpak install https://stanotermans.github.io/vlcmediaplayerv2/flatpak/vlc-redesign.flatpakref`, then `flatpak update` brings new versions (#54).

## 3.0.5
- ✨ **TGV and other difficult files really play through FFmpeg** again: they are converted while they play, like the Classic engine of v2.x (#66).
- 🐛 The cursor hides in fullscreen while a video plays (#60).
- 🐛 The window stays maximised after minimising, after fullscreen and after a restart (#73), and is not resized at the screen edge when maximised (#75).
- 🎨 Rounded corners on Windows 11 for real (#65), and the pixel cat's tricks move like in v2.x (#77).
- 🔊 After holding 2× speed the sound lines up with the picture again (#74).

## 3.0.4
- 🐛 **No more crash at the end of an episode** when the next one starts (#72).
- ✨ **Bigger jumps:** Ctrl+← / → jumps 1 minute, Alt+← / → 5 minutes (#70). Change the keys in Settings → Controls.
- ✨ **What's new:** after an update the app shows what changed, once (#71). Also in Settings → About.

## 3.0.3
- ✨ **Play with FFmpeg again:** choose file types that VLC reads with FFmpeg, in Settings → Playback or the right-click menu of a file (#66).
- ✨ **Time left:** click the time at the right of the bar to see how much is left (#69).
- 🐛 Switches and lists in Settings show a change at once (#68).
- 🎨 Rounded window corners and a shadow on Windows 11 (#65), and the right font weights for headings (#67).

## 3.0.2
- ✨ **Flatpak** for every Linux distribution (#54).
- ✨ The screen stays on while a video plays (#61).
- 🐛 Maximising the window no longer crashes the app, and the window fits your screen (#64).
- 🐛 Updating from the app works again (#63), names with numbers sort correctly (#62), the cursor hides in fullscreen (#60).

## 3.0.1
- ✨ Click the value of any slider to type an exact number, e.g. 168 ms of audio delay (#58).
- ⚡ The library shows complete right away when you open the app (#59).

## 3.0.0
- 🎉 **VLC Redesign 3:** rebuilt with Qt and VLC's own engine. Faster, lighter, plays everything VLC plays, and takes over your settings and library from v2.x.
