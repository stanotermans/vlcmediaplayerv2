# Vela Player extensions

Extensions add things to Vela Player: **colour themes**, **SoundFonts** for MIDI, **fonts** for subtitles, **radio or TV stations** and **channel lists** for *TV channels*. Install them in **Settings → Extensions**: pick one from the list, choose *Install from file…*, or drop a `.velaext` file on that page. You can switch each one on or off, update it and remove it there.

An extension holds **no program code**, only data and files. Vela checks it when it is installed (the paths, the file types and the sizes), so installing one can't run anything on your computer.

## The extensions in this list

| Extension | What it adds |
|---|---|
| [Vela colour themes](src/vela-themes/extension.json) | Midnight, Forest, Plum and Paper |
| [Free TV channels (iptv-org)](src/iptv-org/extension.json) | Links to iptv-org's lists of publicly available TV channels, in *TV channels* |
| [SomaFM radio](src/somafm/extension.json) | Ten SomaFM stations, in *Network* |

## Making one

An extension is a folder with an `extension.json` and the files it names. Zip that folder's contents (with `extension.json` at the top) and rename the zip to `.velaext`. While you work on one, *Install from file…* also takes the `extension.json` itself, so there's no need to zip it after every change.

```json
{
  "id": "my-extension",
  "name": "My extension",
  "version": "1.0.0",
  "author": "Your name",
  "description": "What it adds, in one or two sentences.",
  "homepage": "https://…",
  "minVela": "3.2.38",
  "contributes": {
    "themes": [
      { "id": "ocean", "name": "Ocean", "base": "dark", "accent": "#2bb3c0",
        "colors": { "bg": "#0d1a1f", "panel": "#132730", "text": "#e0eef2" } }
    ],
    "soundfonts": [ { "name": "My piano", "file": "piano.sf2" } ],
    "fonts": [ { "file": "fonts/MyFont.ttf" } ],
    "stations": [ { "name": "My radio", "url": "https://stream.example.org/live.mp3", "group": "Pop" } ],
    "channels": [ { "name": "My channel list", "url": "https://example.org/channels.m3u" } ]
  }
}
```

- **id:** lower-case letters, digits, `.`, `_` and `-`. It must stay the same in every version: a newer version with the same id replaces the old one.
- **version:** numbers with dots. Vela offers an update when this list has a higher version than the one you installed.
- **themes:**
  - **base:** `dark`, `light` or `black`. It decides everything a theme leaves out.
  - **colors:** any of `bg`, `bg2`, `panel`, `panel2`, `panel3`, `line`, `track`, `text`, `text2`, `muted`, `dim`, `edge`, `stage` and `floor`, as `#rrggbb`.
  - **accent:** becomes the accent colour when the theme is chosen.
  - Themes appear in *Settings → General → Theme from an extension*.
- **soundfonts:** `.sf2` or `.sf3` files. They appear in *Settings → Audio → SoundFont from an extension*.
- **fonts:** `.ttf`, `.otf`, `.woff` or `.woff2` files. They appear in the subtitle font list. Only share fonts whose licence allows it, such as the SIL Open Font License.
- **stations:** an `http(s)`, `rtsp`, `rtmp` or `mms` address and a name. They appear in *Network*, and go again when the extension is switched off or removed.
- **channels** (Vela 3.2.41 and newer): a name and the `http(s)` link of a channel list (`.m3u`). Vela loads the list itself once a day and shows it in *TV channels*, with its groups and logos. Only link to lists whose channels may be watched freely.

What an extension may contain: `.json`, `.md`, `.txt`, `.png`, `.jpg`, `.svg`, `.sf2`, `.sf3`, `.ttf`, `.otf`, `.woff`, `.woff2`, `.m3u` and `.m3u8`, up to 400 MB in all. Other files are left out.

## Adding yours to this list

Open a pull request that adds your extension's folder to `extensions/src`, then run `python extensions/build.py`. It packs every folder into `extensions/packages` and writes `index.json` (with each package's checksum), which is the list Vela shows. You can also share a `.velaext` file anywhere; people install it with *Install from file…*.
