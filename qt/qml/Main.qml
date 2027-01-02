// The main window: title bar, rail, library panel, library (grid / list) or player, and the control bar, as in
// v2.x. The library and browsing (app.js "views & navigation", "library interactions", selection #49, playlists #50)
// are here; the player is in player/ (PlayerView, ControlBar, SeekBar, MiniPlayer, PipWindow) and Playback.qml.
import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic as C
import QtQuick.Dialogs
import VLCR
import "Lib.js" as Lib

C.ApplicationWindow {
  id: win
  width: 1600; height: 1000
  minimumWidth: Theme.mobile ? 0 : 360; minimumHeight: Theme.mobile ? 0 : 240   // (#102: never a window of a few pixels)
  visible: true
  // #85: on Linux the window draws its own rounded corners (no system frame); not maximised, fullscreen or bare
  readonly property int corner: Qt.platform.os === "linux" && !Theme.mobile && visibility === Window.Windowed && !tiled && !fsMode && !hideUi ? 10 : 0
  readonly property bool tiled: Qt.platform.os === "linux" && height >= Screen.desktopAvailableHeight - 2   // (GNOME: snapped to half the screen)
  color: Theme.bg
  title: current && Settings.values.titleName !== false ? current.name : "Vela Player"   // #90: can be hidden (Settings → Interface)
  // #108: a Mac keeps the system's title bar (see-through, the app draws under it) for its three round buttons
  readonly property bool mac: Qt.platform.os === "osx"
  flags: mac ? Qt.Window : Qt.Window | Qt.FramelessWindowHint
  property bool inPlayer: false
  property var current: null           // the item that plays
  property var queueList: null         // what plays next (the view it was started from)
  property bool sideHidden: false
  onSideHiddenChanged: if (stateKept) Settings.set("sideHidden", sideHidden)   // #91: kept for the next start
  property bool dragging: false        // an item is being dragged (playlist order)

  // ---------- navigation (app.js state / navigate / goBack / goFwd) ----------
  QtObject {
    id: nav
    property string view: ["home", "videos", "music", "network", "tv", "playlists", "recent"].indexOf(Settings.values.startView) >= 0 ? Settings.values.startView : "videos"
    property var dir: ({})               // view → the folder shown in Videos / Music
    property string query: ""
    property string sort: "name"
    property bool sortDesc: false
    readonly property bool list: !!Settings.values.listView
    property var pl: null                // the open playlist: null, "all" or its index
    property string sideMode: "view"     // or "queue"
    property var back: []
    property var fwd: []
  }
  property alias nav: nav
  property alias library: library
  readonly property var ctx: ({ items: library.items, playlists: library.playlists, recent: library.recent, watched: library.watched,
    positions: library.positions, folders: Settings.values.mediaFolders || [], view: nav.view, dir: nav.dir, query: nav.query,
    sort: nav.sort, sortDesc: nav.sortDesc, pl: nav.pl, musicLabel: !!Settings.values.audioLabel, tr: s => qsTranslate("Lib", s), lang: I18n.language })
  readonly property var pg: Lib.page(ctx)
  readonly property var vis: nav.view === "home" && !nav.query ? Lib.visibleItems(ctx) : pg.list      // what Ctrl+A selects
  // #167: in the player the TV channels show in the side panel too, as the TV page has them (its list, group and search)
  readonly property bool sideTv: nav.view === "tv" && nav.sideMode !== "queue"
  readonly property var sideData: sideTv ? { title: Channels.group || pg.title, count: Channels.count, rows: [] } : Lib.side(ctx, pg, nav.sideMode === "queue" ? pb.queue() : null)

  function channelsLabel(n) { return n === 1 ? qsTr("1 channel") : qsTr("%1 channels").arg(n); }
  function tvPlay(row) { if (channels.item) channels.item.play(row); }
  function tvMenu(row, x, y) { if (channels.item) channels.item.channelMenu(row, x, y); }
  function tvWanted() { channels.wanted = true; }   // (the lists are read with the TV page)
  function keyName(key, mods, text) { return keys.nameOf(key, mods, text); }
  function itemsLabel(n) { return n === 1 ? qsTr("1 item") : qsTr("%1 items").arg(n); }
  function snapshot() { return { view: nav.view, dir: Object.assign({}, nav.dir), pl: nav.pl }; }
  function navigate(patch, push) {
    if (push !== false) { nav.back = nav.back.concat([snapshot()]); nav.fwd = []; }
    for (const k in patch) nav[k] = patch[k];
    nav.query = ""; browser.search.text = "";
    clearSelection();                   // another view or folder: nothing selected
    showBrowser();
  }
  function restore(h) { nav.view = h.view; nav.dir = h.dir; nav.pl = h.pl; clearSelection(); }
  function goBack() {
    if (inPlayer) { showBrowser(); return; }
    if (!nav.back.length) return;
    const h = nav.back[nav.back.length - 1];
    nav.back = nav.back.slice(0, -1); nav.fwd = nav.fwd.concat([snapshot()]); restore(h);
  }
  function goFwd() {
    if (!nav.fwd.length) return;
    const h = nav.fwd[nav.fwd.length - 1];
    nav.fwd = nav.fwd.slice(0, -1); nav.back = nav.back.concat([snapshot()]); restore(h);
  }
  function openDir(path) { const d = Object.assign({}, nav.dir); d[nav.view] = path; navigate({ dir: d }); }
  function showView(v) {
    nav.sideMode = "view";
    const d = Object.assign({}, nav.dir); d[v] = null;   // #143: Videos and Music open at their first page, not in the folder you were in (Back goes there)
    navigate(v === "playlists" ? { view: v, pl: null } : { view: v, dir: d });
  }
  function crumb(c) {
    if (c.pl === null) return navigate({ pl: null });
    const d = Object.assign({}, nav.dir); d[c.dir] = c.path || null; navigate({ dir: d });
  }
  function setQuery(t) { nav.query = t.trim().toLowerCase(); }
  function toggleSort() { nav.sort = nav.sort === "name" ? "added" : "name"; nav.sortDesc = false; osd(nav.sort === "name" ? qsTr("Sort by name") : qsTr("Sort by date added")); }
  function sortBy(k) { if (nav.sort === k) nav.sortDesc = !nav.sortDesc; else { nav.sort = k; nav.sortDesc = false; } }
  function toggleList() { Settings.set("listView", !nav.list); }

  // ---------- playing (Playback.qml) ----------
  function playItem(it, list) { pb.playItem(it, list); }
  // #176: in a Vela window of its own; what plays here goes on
  function newWindowEntry(list) {
    return Theme.mobile || list.length > 50 ? null : { label: qsTr("Play in a new window"), icon: "newwindow", action: () => {
      const o = {}; list.forEach(i => { const w = en.webOpts[i.src]; if (w && w.length) o[i.src] = w;
        if (i.channel) o[i.src] = [":vela-channel=" + channelText(i)]; });
      clearSelection();
      if (!System.playInNewWindow(list.map(i => i.src), o)) playItem(list[0], list.length > 1 ? list : undefined);   // (not there any more: this window says so)
    } };
  }
  // #168: a TV channel in a new window stays a channel there: its name, what its list gives with it, its favourite, and the channels around it
  function channelText(i) {
    const o = { name: i.name, type: i.type, tvgId: i.tvgId, userAgent: i.userAgent, referrer: i.referrer, groups: i.groups, logo: String(i.logo || "").length < 1000 ? i.logo : "" };
    return encodeURIComponent(JSON.stringify(o));
  }
  function channelFrom(src, opts) {
    const t = (opts || []).find(x => x.startsWith(":vela-channel=")); if (!t) return null;
    try {
      const o = JSON.parse(decodeURIComponent(t.slice(14))), s = k => typeof o[k] === "string" ? o[k] : "", l = [];
      if (s("userAgent")) l.push(":http-user-agent=" + s("userAgent"));
      if (s("referrer")) l.push(":http-referrer=" + s("referrer"));
      return { src: src, name: s("name") || src, remote: true, type: s("type") === "audio" ? "audio" : "video", channel: true, opts: l, logo: s("logo"), tvgId: s("tvgId"),
               userAgent: s("userAgent"), referrer: s("referrer"), groups: Array.isArray(o.groups) ? o.groups.map(String) : [], thumb: "", duration: 0 };
    } catch (e) { return null; }
  }
  function openChannel(it) {
    nav.view = "tv"; channels.wanted = true;
    const row = Channels.rowOf(it.src);
    playItem(it, row >= 0 ? Channels.around(row, 500) : [it]);
  }
  // #160: play a list in a random order (shuffled once; Next and Previous walk that order, Shuffle in the queue keeps working as before)
  function shufflePlay(list) {
    const seen = {}, l = (list || []).filter(i => i && i.src && !seen[i.src] && (seen[i.src] = true));
    if (!l.length) return osd(qsTr("Nothing to shuffle"));
    for (let i = l.length - 1; i > 0; i--) { const j = Math.floor(Math.random() * (i + 1)); const t = l[i]; l[i] = l[j]; l[j] = t; }
    pb.playItem(l[0], l, true); osd(qsTr("Shuffle: %1").arg(itemsLabel(l.length)));
  }
  // what this page holds: its files and everything in its folders (Home: the whole library)
  function pageItems() {
    if (nav.view === "home" && !nav.query) return library.items;
    let l = pg.list.slice();
    pg.cards.forEach(c => { if (c.kind === "folder") l = l.concat(library.items.filter(i => Lib.under(i.src, c.path) && i.type === Lib.typeOf(nav.view))); });
    return l;
  }
  readonly property bool canShuffle: !(nav.view === "playlists" && nav.pl === null && !nav.query) && nav.view !== "network" && nav.view !== "tv"

  // ---------- clicks ----------
  function entryClicked(e, mods) {
    if (e.kind === "folder") return openDir(e.path);
    if (e.kind === "playlist") return navigate({ view: "playlists", pl: e.key });
    if (e.kind === "action") return doAct(e.act);
    if (mods & (Qt.ControlModifier | Qt.ShiftModifier)) return selectClick(e.it, !!(mods & Qt.ShiftModifier));
    clearSelection();
    playItem(e.it, Settings.values.playOne ? [e.it] : nav.view === "home" ? null : pg.list);   // (#110: or only the file that was chosen)
  }
  function sideClicked(e) {
    if (e.kind === "item") return playItem(e.it, nav.sideMode === "view" ? vis : undefined);
    entryClicked(e, 0);
  }

  // ---------- selecting several items (#49): Ctrl+click, Shift+click, Ctrl+A, Esc, Delete ----------
  property var sel: ({})
  property string selAnchor: ""
  readonly property var selectedItems: vis.filter(i => sel[i.src])
  function selectClick(it, range) {
    const s = Object.assign({}, sel);
    const a = vis.findIndex(i => i.src === selAnchor), b = vis.findIndex(i => i.src === it.src);
    if (range && a >= 0 && b >= 0) { for (let k = Math.min(a, b); k <= Math.max(a, b); k++) s[vis[k].src] = true; }
    else { if (s[it.src]) delete s[it.src]; else s[it.src] = true; selAnchor = it.src; }
    sel = s;
  }
  function selectAll() { const s = Object.assign({}, sel); vis.forEach(i => s[i.src] = true); sel = s; }
  function clearSelection() { if (Object.keys(sel).length) sel = ({}); selAnchor = ""; }
  readonly property bool inOwnPlaylist: nav.view === "playlists" && nav.pl !== null && nav.pl !== "all"
  function selActions(list) {
    const n = list.length, allWatched = list.every(i => library.watched[i.src]), srcs = list.map(i => i.src);
    return [
      { label: qsTr("Play"), icon: "play", accent: true, action: () => { clearSelection(); playItem(list[0], list); } },
      newWindowEntry(list),
      { label: qsTr("Add %1 items to a playlist…").arg(n), icon: "playlist", action: () => addToPlaylist(srcs) },
      { label: allWatched ? qsTr("Mark as unwatched") : qsTr("Mark as watched"), icon: "eye", action: () => library.setWatched(srcs, !allWatched) },
      { label: qsTr("Remove text from names…"), icon: "general", action: () => removeFromNames(list) },   // #125
      srcs.some(s => library.hasOwnName(s)) ? { label: qsTr("Original names"), icon: "general", action: () => library.resetNames(srcs) } : null,
      { sep: true },
      inOwnPlaylist
        ? { label: qsTr("Remove %1 items from playlist").arg(n), icon: "trash", danger: true, action: () => { library.removeFromPlaylist(nav.pl, srcs); clearSelection(); } }
        : { label: qsTr("Remove %1 items from library").arg(n), icon: "trash", danger: true, action: () => removeItems(srcs) }
    ];
  }
  // #125: take a piece of text out of the names of the selected items (shown in the app only; the files keep their
  // names). Suggested: the beginning all the names share, up to a separator ("Artist - Album - ")
  function removeFromNames(list) {
    const names = list.map(i => i.name || "");
    let p = names.reduce((a, b) => { let k = 0; while (k < a.length && k < b.length && a[k] === b[k]) k++; return a.slice(0, k); });
    if (names.length > 1 && !/[\s\-_.]$/.test(p)) p = p.replace(/[^\s\-_.]*$/, "");
    dialog("dialogs/Ask.qml", { title: "Remove text from names", mode: "prompt", value: p, okLabel: "Remove",
                                text: qsTr("This text is taken out of the names of the %1 selected items. Only the names in Vela change, not the files.").arg(list.length) },
           v => { if (!v) return; const n = library.removeFromNames(list.map(i => i.src), v); osd(n ? qsTr("%1 names changed").arg(n) : qsTr("No name contains this text")); });
  }
  function removeItems(srcs) {
    if (current && srcs.indexOf(current.src) >= 0) pb.stop();
    library.remove(srcs);
    const s = Object.assign({}, sel); srcs.forEach(x => delete s[x]); sel = s;
  }
  function moveItem(src, target, after) { if (inOwnPlaylist) library.movePlaylistItem(nav.pl, src, target, after); }

  // ---------- menus ----------
  property real popupClosed: 0   // #168: when a menu closed: the click on the video that closed it does nothing else
  function menu(items, x, y) {
    const m = Qt.createComponent("controls/ContextMenu.qml").createObject(C.Overlay.overlay, { items: items });
    dialogs++; m.closed.connect(() => { dialogs--; popupClosed = Date.now(); });
    m.open(); m.placeAt(x, y);
    return m;
  }
  function openMediaItems() {
    return [
      { label: qsTr("Open files…"), icon: "file", kbd: "Ctrl + O", action: () => doAct("files") },
      { label: qsTr("Open folder…"), icon: "folder", kbd: "Ctrl + F", action: () => doAct("folder") },
      { label: qsTr("Add media folder…"), icon: "library", action: () => doAct("addfolder") },
      { label: qsTr("Open network stream…"), icon: "network", kbd: "Ctrl + N", action: () => doAct("url") }
    ];
  }
  function moreMenu(x, y) {
    menu([
      { label: qsTr("Grid / list"), icon: "queue", action: toggleList },
      { label: qsTr("Rescan"), icon: "refresh", kbd: "F5", action: rescan },
      { label: nav.sort === "name" ? qsTr("Sort by date") : qsTr("Sort by name"), icon: "speed", action: toggleSort },
      nav.view === "playlists" && nav.pl !== null ? { label: qsTr("Export playlist…"), icon: "download", action: () => exportPlaylist(nav.pl) } : null,
      { sep: true }
    ].concat(openMediaItems(), [{ sep: true }, { label: qsTr("Manage media folders…"), icon: "library", action: () => openSettings("library") }]), x, y);
  }
  function rescan() { library.scanFolders(Settings.values.mediaFolders || []); osd(qsTr("Rescanning the library…")); }   // #113
  function sideMenu(x, y) {
    menu([
      { label: nav.sideMode === "queue" ? qsTr("Show library") : qsTr("Show queue"), icon: "queue", kbd: "Q", action: toggleQueue },
      { label: qsTr("Sidebar with labels"), icon: "pointer", checked: !!Settings.values.navExpanded, action: () => Settings.set("navExpanded", !Settings.values.navExpanded) },
      { label: qsTr("Hide sidebar"), icon: "hide", action: () => sideHidden = true }
    ], x, y);
  }
  readonly property bool queueShown: !!Settings.values.queuePanel   // #110: the queue on the right in the player
  function toggleQueue() {
    if (inPlayer && !compact) { Settings.set("queuePanel", !queueShown); if (!queueShown) quick.open = false; return; }
    toggleSide();
  }
  function toggleSide() {   // #111: the sidebar with the queue, also in the player (Shift+L; what Q did there before the queue panel)
    if (Settings.values.navExpanded) Settings.set("navExpanded", false);
    if (nav.sideMode === "queue" && !sideHidden) { nav.sideMode = "view"; sideHidden = true; }
    else { nav.sideMode = "queue"; sideHidden = false; }
  }
  function entryMenu(e, x, y, isCard) {
    if (e.kind === "item") {
      const it = e.it;
      if (isCard && selectedItems.length > 1 && sel[it.src])
        return menu([{ header: qsTr("%1 selected").arg(selectedItems.length) }].concat(selActions(selectedItems)), x, y);
      const p = inOwnPlaylist ? library.playlists[nav.pl] : null, i = p ? p.srcs.indexOf(it.src) : -1;
      return menu([
        { label: qsTr("Play"), icon: "play", accent: true, action: () => playItem(it) },
        newWindowEntry([it]),
        { label: qsTr("Add to playlist…"), icon: "playlist", action: () => addToPlaylist([it.src]) },
        { label: library.watched[it.src] ? qsTr("Mark as unwatched") : qsTr("Mark as watched"), icon: "eye", action: () => library.setWatched([it.src], !library.watched[it.src]) },
        !it.remote ? { label: qsTr("Show in folder"), icon: "folder", action: () => library.reveal(it.src) } : null,
        { label: qsTr("Media information"), icon: "info", action: () => dialog("dialogs/MediaInfo.qml", { it: library.item(it.src) }) },
        !it.remote ? { label: qsTr("Compress or convert…"), icon: "download", action: () => convertDialog(it) } : null,   // #150
        downloadable(it) ? { label: qsTr("Download…"), icon: "download", action: () => downloadDialog(it.src) } : null,   // #183
        en.ext(it.src) && !pb.dvdRe.test(it.src) && !en.midiRe.test(it.src) ? { label: qsTr("Always play .%1 files with FFmpeg").arg(en.ext(it.src)), checked: en.byFfmpeg(it.src),
                                                     action: () => en.setByFfmpeg(en.ext(it.src), !en.byFfmpeg(it.src)) } : null,
        isCard ? { label: sel[it.src] ? qsTr("Deselect") : qsTr("Select"), icon: "check", kbd: "Ctrl + click", action: () => selectClick(it, false) } : null
      ].concat(p ? [{ sep: true },
        { label: qsTr("Move up"), disabled: i <= 0, action: () => library.movePlaylistItem(nav.pl, it.src, p.srcs[i - 1], false) },
        { label: qsTr("Move down"), disabled: i < 0 || i >= p.srcs.length - 1, action: () => library.movePlaylistItem(nav.pl, it.src, p.srcs[i + 1], true) }] : [],
      [{ sep: true }, p
        ? { label: qsTr("Remove from playlist"), icon: "trash", danger: true, action: () => library.removeFromPlaylist(nav.pl, [it.src]) }
        : { label: qsTr("Remove from library"), icon: "trash", danger: true, action: () => removeItems([it.src]) }]), x, y);
    }
    if (e.kind === "playlist") {
      const k = e.key, all = k === "all";
      const srcs = () => all ? Lib.sortItems(library.items, nav.sort, nav.sortDesc).map(i => i.src) : library.playlists[k].srcs;
      return menu([
        { label: qsTr("Play"), icon: "play", accent: true, action: () => { const l = srcs().map(s => library.item(s)).filter(i => i.src); if (l.length) playItem(l[0], l); else osd(qsTr("Playlist is empty")); } },
        { label: qsTr("Shuffle play"), icon: "shuffle", action: () => shufflePlay(srcs().map(s => library.item(s))) },   // #160
        { label: qsTr("Export playlist…"), icon: "download", action: () => exportPlaylist(k) }
      ].concat(all ? [] : [
        { label: qsTr("Rename…"), icon: "general", action: () => dialog("dialogs/Ask.qml", { title: "Rename", mode: "prompt", value: library.playlists[k].name }, v => { if (v && v.trim()) library.renamePlaylist(k, v.trim()); }) },
        { label: qsTr("Choose cover…"), icon: "camera", action: () => { coverDlg.target = k; coverDlg.open(); } },
        { sep: true },
        { label: qsTr("Delete"), icon: "trash", danger: true, action: () => dialog("dialogs/Ask.qml", { title: "Delete playlist?", text: library.playlists[k].name, okLabel: "Delete" }, v => {
            if (!v) return; if (nav.pl === k) nav.pl = null; else if (typeof nav.pl === "number" && nav.pl > k) nav.pl--; library.deletePlaylist(k); }) }
      ]), x, y);
    }
    if (e.kind === "folder") {
      const path = e.path;
      return menu([
        { label: qsTr("Open"), icon: "folder", action: () => openDir(path) },
        { label: qsTr("Play all"), icon: "play", accent: true, action: () => { const l = Lib.sortItems(library.items.filter(i => Lib.under(i.src, path) && i.type === Lib.typeOf(nav.view)), nav.sort, nav.sortDesc); if (l.length) playItem(l[0], l); } },
        { label: qsTr("Shuffle play"), icon: "shuffle", action: () => shufflePlay(library.items.filter(i => Lib.under(i.src, path) && i.type === Lib.typeOf(nav.view))) },   // #160
        { label: qsTr("Show in folder"), icon: "open", action: () => library.openPath(path) }
      ], x, y);
    }
  }

  // ---------- adding media, playlists, dialogs ----------
  function dialog(file, props, cb) {
    const d = Qt.createComponent(file).createObject(C.Overlay.overlay, props || {});
    if (!d) { console.warn(file, Qt.createComponent(file).errorString()); return null; }
    d.finished.connect(v => { if (cb) cb(v); });
    dialogs++;
    d.closed.connect(() => { dialogs--; d.destroy(); });
    d.open();
    return d;
  }
  function addSources(srcs, play, keepLists) {
    // #106: a playlist file (.m3u, .m3u8, .xspf, .pls) that is opened plays, and is kept under Playlists
    if (keepLists === undefined) keepLists = srcs.some(s => /\.(m3u8?|xspf|pls)$/i.test(s));
    System.mark("adding files");
    const added = library.addSources(srcs, true, !!keepLists);
    System.mark("files added");   // (#142: startup.log; the first time only)
    if (play !== false && added.length) { playItem(library.item(added[0]), added.length > 1 ? added.map(s => library.item(s)) : undefined); System.mark("play asked"); }
    else if (added.length && play === false) osd(qsTr("%1 item(s) added").arg(added.length));
    return added;
  }
  function doAct(a) {
    if (a === "files") filesDlg.open();
    else if (a === "folder") folderDlg.open();
    else if (a === "addfolder") mediaFolderDlg.open();
    else if (a === "url") dialog("dialogs/Network.qml", { canDownload: canDownload }, r => { if (r) r.download ? downloadLinks(r.urls) : openLinks(r); });
    else if (a === "newpl") newPlaylist();
    else if (a === "importpl") importDlg.open();
  }
  function cleanHistory() {   // #177: 3.2.53 and before kept the passwords in the links
    const old = Settings.values.networkHistory || [], clean = [...new Set(old.map(u => System.withoutPassword(u)))];
    if (clean.join("\n") !== old.join("\n")) Settings.set("networkHistory", clean);
  }
  property var loginDlg: null
  Connections {   // #177: a server asks for a name and password
    target: player
    function onLoginAsked(host, user, again) {
      if (win.current && win.current.channel) return player.answerLogin(false);   // (not while zapping)
      if (win.pipOpen) win.togglePip();
      win.loginDlg = win.dialog("dialogs/Login.qml", { host: host, user: user, again: again }, r => { win.loginDlg = null; player.answerLogin(!!r, r ? r.user : "", r ? r.password : ""); });
    }
    function onLoginOver() { if (win.loginDlg) win.loginDlg.close(); }
  }
  function downloadLinks(text) {   // #183
    const list = text.split(/\s+/).filter(u => /^https?:\/\//i.test(u) && System.isLink(u));
    if (!list.length) return osd(qsTr("No valid URL entered"));
    if (list.length > 1) return osd(qsTr("Enter one link at a time to download"));
    downloadDialog(list[0]);
  }
  function openLinks(r) {   // what "Open network stream" was given
    const list = r.urls.split(/\s+/).filter(u => System.isLink(u));
    if (!list.length) return osd(qsTr("No valid URL entered"));
    const seen = [...new Set(list.map(u => System.withoutPassword(u)))];   // (#177: the password never goes into the history)
    Settings.set("networkHistory", seen.concat((Settings.values.networkHistory || []).filter(u => seen.indexOf(u) < 0)).slice(0, 30));
    if (r.name.trim()) library.createPlaylist(r.name.trim(), list, "");
    if (r.extra) { const x = Object.assign({}, en.extra); list.forEach(u => x[u] = r.extra); en.extra = x; }
    addSources(list);
  }
  function newPlaylist(then) {
    dialog("dialogs/NewPlaylist.qml", { library: library }, r => {
      if (!r) return;
      const i = library.createPlaylist(r.name, r.files, r.cover);
      if (then) then(i); else navigate({ view: "playlists", pl: i });
    });
  }
  function addToPlaylist(srcs) {
    if (!library.playlists.length) return newPlaylist(i => library.addToPlaylist(i, srcs));
    dialog("dialogs/Ask.qml", { title: "Add to playlist", mode: "choose", options: library.playlists.map(p => p.name), okLabel: "Add" }, i => {
      if (i !== null && i !== undefined) library.addToPlaylist(i, srcs);
    });
  }
  function exportPlaylist(k) {
    const srcs = k === "all" ? Lib.sortItems(library.items, nav.sort, nav.sortDesc).map(i => i.src) : library.playlists[k].srcs;
    if (!srcs.length) return osd(qsTr("Playlist is empty"));
    exportDlg.srcs = srcs; exportDlg.name = k === "all" ? qsTr("All media") : library.playlists[k].name;
    exportDlg.selectedFile = "file:///" + exportDlg.name.replace(/[\\/:*?"<>|]/g, "_") + ".xspf";
    exportDlg.open();
  }
  function addFolder(f) {
    const list = Settings.values.mediaFolders || [];
    if (list.indexOf(f) < 0) Settings.set("mediaFolders", list.concat([f]));
    osd(qsTr("Media folder added"));
  }
  FileDialog { id: filesDlg; title: qsTr("Open files"); fileMode: FileDialog.OpenFiles; onAccepted: win.addSources(selectedFiles.map(u => library.toLocal(u))) }
  FolderDialog { id: folderDlg; title: qsTr("Open folder"); onAccepted: { win.addSources([library.toLocal(selectedFolder)], false); win.queueList = null; } }
  FolderDialog { id: mediaFolderDlg; title: qsTr("Add media folder"); onAccepted: win.addFolder(library.toLocal(selectedFolder)) }
  FileDialog { id: importDlg; title: qsTr("Import playlist…"); fileMode: FileDialog.OpenFiles; nameFilters: [qsTr("Playlists") + " (*.m3u *.m3u8 *.xspf *.pls)"]
    onAccepted: { const before = library.playlists.length; win.addSources(selectedFiles.map(u => library.toLocal(u)), false, true);
                  if (library.playlists.length > before) win.navigate({ view: "playlists", pl: before }); } }
  FileDialog { id: exportDlg; property var srcs: []; property string name: ""; title: qsTr("Export playlist…"); fileMode: FileDialog.SaveFile
    nameFilters: ["XSPF (*.xspf)", "M3U8 (*.m3u8)"]; onAccepted: if (library.exportPlaylist(name, srcs, selectedFile)) win.osd(qsTr("Playlist exported")) }
  FileDialog { id: coverDlg; property var target: -1; title: qsTr("Cover image"); nameFilters: [qsTr("Images") + " (*.png *.jpg *.jpeg *.webp)"]
    onAccepted: library.setPlaylistCover(target, library.readImage(selectedFile)) }

  property double stateTime: 0                                     // #95: when the window last changed state
  function minimizeWin() { if (Theme.mobile) win.showMinimized(); else System.minimize(win); }   // #129
  function toggleMax() {
    if (Date.now() - stateTime < 500) return;
    // #148: from full screen, first back to the normal window and then maximised: maximising straight from full screen
    // made the full screen the window's "normal" size, so Restore went back to full screen
    if (win.fullscreen) { fsNormalRect = null; fsWanted = false; const again = wasMaximized; wasMaximized = false; if (mac) macAsk("max"); else { showNormal(); timerAt(80, again && Qt.platform.os === "windows" ? () => System.maximizeAgain(win) : maximizeWin); } return; }
    if (maxing) return;
    if (Qt.platform.os !== "windows" || !visible) { win.maximized ? win.normalWin() : win.maximizeWin(); return; }
    // #143: Windows makes the window grow in an animation, and shows the last picture Vela drew meanwhile: the small window
    // in the top left corner, with its control bar in the middle, up to half a second (and a corner of the large picture
    // when it shrinks). So the window is empty first, as for full screen (#168), until it has drawn itself at its new size
    maxTo = !win.maximized; maxFrom = width; maxing = true; maxSwaps = 0; maxGoT.restart(); update();
  }
  property bool maxing: false
  property bool maxTo: false
  property int maxFrom: 0
  property int maxSwaps: 0
  Timer { id: maxGoT; interval: 100; onTriggered: win.goMax() }   // (a window that doesn't draw)
  Timer { id: maxEndT; interval: 500; onTriggered: win.maxing = false }
  Connections { target: win; enabled: win.maxing
                function onFrameSwapped() {
                  if (maxGoT.running) { if (++win.maxSwaps >= 3) win.goMax(); else win.update(); }
                  else if (win.maximized === win.maxTo && win.width !== win.maxFrom && ++win.maxSwaps >= 3) { maxEndT.stop(); win.maxing = false; }
                  else win.update(); } }
  function goMax() {
    maxGoT.stop(); maxSwaps = 0; maxEndT.restart();
    maxTo ? maximizeWin() : normalWin(); update();
  }
  // macOS moves a window in and out of full screen with an animation, and Qt asks for it with a toggle: asked twice (first
  // normal, then maximised), the window went back into full screen. So here one state is wanted at a time, it is asked for
  // once, and never during the animation (Qt itself goes on from full screen to maximised)
  property string macWant: ""     // "fs", "max", "normal"; empty: nothing to do
  property int macTries: 0
  property int macRight: 0        // how many times in a row the window was as wanted
  property double macUntil: 0     // not asked again before this time
  Timer { interval: 100; repeat: true; running: win.macWant !== ""; onTriggered: win.macStep() }
  function macAsk(want) { macWant = want; macTries = 0; macRight = 0; macStep(); }
  function macStep() {
    const s = System.macFullScreen(win), now = Date.now();   // 0 no, 1 yes, 2 on its way in or out
    if (visibility === Window.Minimized || visibility === Window.Hidden) { macWant = ""; return; }
    if (s === 2) { macRight = 0; macUntil = now + 200; return; }
    if (macWant === "fs" ? s === 1 && visibility === Window.FullScreen : s === 0 && visibility === (macWant === "max" ? Window.Maximized : Window.Windowed)) {
      if (++macRight >= 10) macWant = "";
      return;
    }
    macRight = 0;
    if (now < macUntil) return;
    if (++macTries > 5) { macWant = ""; return; }
    macUntil = now + (s === 1 || macWant === "fs" ? 3000 : 300);   // (the animation can start a moment later)
    if (macWant === "fs") { fsWanted = true; showFullScreen(); }
    else if (macWant === "max") showMaximized();
    else showNormal();
  }
  function normalWin() { if (Qt.platform.os === "windows") System.restoreNormal(win); else if (mac) macAsk("normal"); else win.showNormal(); }   // #134
  function maximizeWin() { if (Qt.platform.os === "windows") System.maximize(win); else if (mac) macAsk("max"); else win.showMaximized(); }   // #134
  property var settingsWin: null
  property bool devPages: openAtStart.indexOf("components") >= 0   // the design system page (testing)
  function openSettings(page) {
    if (settingsWin) settingsWin.close();
    const w = Qt.createComponent("pages/SettingsWindow.qml").createObject(C.Overlay.overlay, { current: page || "general", ctl: win, phoneList: win.phone && !page });
    settingsWin = w; dialogs++;
    w.closed.connect(() => { dialogs--; if (settingsWin === w) settingsWin = null; w.destroy(); });
    w.open();
  }
  function closeSettings() { if (settingsWin) settingsWin.close(); }
  function confirm(title, text, ok, fn) {
    if (Settings.values.confirmDialogs === false) return fn();
    dialog("dialogs/Ask.qml", { title: title, text: qsTr(text), okLabel: ok }, v => { if (v) fn(); });
  }
  function removeFolder(f) { Settings.set("mediaFolders", (Settings.values.mediaFolders || []).filter(x => x !== f)); nav.dir = ({}); }
  // #157: Settings → General. Always asks, also with the confirmations off: it can't be undone
  property var resetAsk: null   // (the question, while it shows)
  function resetSettings() {
    resetAsk = dialog("dialogs/Ask.qml", { title: "Reset all settings?", okLabel: "Reset",
      text: qsTr("Every setting goes back to its default, also the shortcuts, the theme and the language. Your library, playlists, media folders, playback positions and own presets stay. This cannot be undone.") }, v => {
      resetAsk = null;
      if (!v) return;
      const ch = Settings.resetAll();
      sideHidden = false; quick.vpreset = quick.spreset = "";
      osd(["uiScale", "passthrough", "vlcArgs"].some(k => ch.indexOf(k) >= 0) ? qsTr("All settings reset. Restart the app to apply everything.") : qsTr("All settings reset"));
    });
  }
  function resetVideoFilters() { const vf = Settings.defaultValue("vf"); Settings.set("vf", vf); }
  function shortcuts() { dialog("dialogs/Shortcuts.qml", { pb: pb }); }
  // Make Vela Player the app that opens videos and music. The system decides how (System.setDefaultPlayer); the
  // installer registers the file types so it is listed there.
  function setDefaultPlayer() { return System.setDefaultPlayer(); }
  property Item onboarding: null
  function showOnboarding() {
    closeSettings(); showBrowser();
    if (onboarding) return;
    // below the title bar; a phone: the whole screen, under the status bar
    const top = () => win.phone ? win.safeTop : 36;
    onboarding = Qt.createComponent("Onboarding.qml").createObject(win.contentItem, { ctl: win, y: top(), width: win.width, height: win.height - top(), z: 60 });
    onboarding.y = Qt.binding(top); onboarding.width = Qt.binding(() => win.width); onboarding.height = Qt.binding(() => win.height - top());
    dialogs++;
    onboarding.done.connect(() => { dialogs--; onboarding.destroy(); onboarding = null; });
  }
  property int dialogs: 0              // open dialogs and menus (the keys wait)
  // a phone (#53): the start screen (the logo on the app's colour, carrying on from Android's own splash screen)
  // until the library is there and the layout has settled; splashTest: the same on a desktop
  property bool booting: Theme.mobile || !!Settings.values.splashTest
  Timer { running: win.booting; interval: 6000; onTriggered: win.booting = false }   // (at the latest)
  // a phone (#53): the views in a bar at the bottom, no library panel, a simpler control bar. compactTest: the same on the
  // desktop (testing)
  readonly property bool compact: Theme.mobile || !!Settings.values.compactTest   // (phones and tablets, any width)
  readonly property bool phone: compact   // the phone design: tabs at the bottom, a mini player bar, no desktop bars
  // a phone (#53): the status and navigation bars lie over the app (Android 15+); the bars of the app stay clear of them
  readonly property int safeTop: Theme.mobile && !fsMode ? (System.insets.top || 0) : 0
  readonly property int safeBottom: Theme.mobile && !fsMode ? (System.insets.bottom || 0) : 0
  onWidthChanged: { if (Theme.mobile) Qt.callLater(() => System.readInsets(Screen.devicePixelRatio)); if (!fitting) shapeT.restart(); geoNote.restart(); rectSave.restart(); }
  onHeightChanged: { if (Theme.mobile) Qt.callLater(() => System.readInsets(Screen.devicePixelRatio)); if (!fitting) shapeT.restart(); geoNote.restart(); rectSave.restart(); }
  // #89: with "Resize window to the video" on, a window you resize takes the video's shape again when you let go
  // (no black bars): its width stays, the height follows
  property bool fitting: false
  readonly property real lockAspect: Settings.values.fitWindow && visibility === Window.Windowed && !tiled && inPlayer && !!current && !playerView.audio && !Theme.mobile && !compact && player.videoSize.width > 0 && player.videoSize.height > 0 ? player.videoSize.width / player.videoSize.height : 0
  // a window of w x h with the video's shape: what the edge e (Qt edges) leaves alone stays where it is
  function lockedSize(e, w, h) {
    const a = lockAspect, cw = win.width - playerView.width, ch = win.height - playerView.height;
    if (!(a > 0)) return Qt.size(w, h);
    const hFromW = ch + (w - cw) / a, wFromH = cw + (h - ch) * a;
    const horiz = e & (Qt.LeftEdge | Qt.RightEdge), vert = e & (Qt.TopEdge | Qt.BottomEdge);
    if (horiz && (!vert || hFromW >= h)) return Qt.size(w, Math.round(hFromW));
    return Qt.size(Math.round(wFromH), h);
  }
  Timer { id: shapeT; interval: 450; onTriggered: win.keepVideoShape() }
  function keepVideoShape() {
    const size = player.videoSize;
    if (!Settings.values.fitWindow || visibility !== Window.Windowed || tiled || !inPlayer || !current || playerView.audio || Theme.mobile || compact || !(size.width > 0)) return;
    const chromeW = win.width - playerView.width, chromeH = win.height - playerView.height;
    const h = Math.round(chromeH + playerView.width * size.height / size.width);
    if (Math.abs(h - win.height) <= 2 || h < 200 || h > Screen.desktopAvailableHeight) return;
    fitting = true; win.height = h; fitting = false;
  }
  Connections { target: System; function onMediaAccessChanged() { if (System.mediaAccess) library.scanFolders(Settings.values.mediaFolders || []); } }
  function osd(text) { osdText.text = text; osdBox.opacity = 1; osdTimer.restart(); }

  // ---------- library / player, fullscreen, the interface (app.js showPlayer / showBrowser / toggleFs) ----------
  property bool sideOverride: false    // the sidebar button brought the rail and panel back while a video plays
  property bool hideUi: false          // Ctrl+\: only the picture
  onHideUiChanged: shapeT.restart()   // (#149: the picture's place changed: the window takes the video's shape again, no black bars)
  property bool fsTop: false           // fullscreen: the mouse is near the top / bottom edge
  property bool fsBottom: false
  property bool cursorHidden: false
  // The library never stays in fullscreen (#31: on Windows the taskbar can cover it); going back to the player
  // restores it.
  property bool fsForLibrary: false
  // #95: a maximised window that covers the whole screen (no taskbar there, or one that hides itself) is reported
  // as fullscreen by Windows; it is fullscreen only when the app asked for it
  property bool fsWanted: false
  readonly property bool fullscreen: visibility === Window.FullScreen && fsWanted
  readonly property bool maximized: visibility === Window.Maximized || (visibility === Window.FullScreen && !fsWanted)
  readonly property bool fsMode: fullscreen && inPlayer
  // while media plays the rail and library panel step aside (Settings → Interface → autoHideSide)
  readonly property bool focusVideo: !!Settings.values.autoHideSide && inPlayer && !!current && !sideOverride
  // #73: after fullscreen back to how the window was (maximised or not), and maximised again after a restart
  property bool wasMaximized: false
  property var fsNormalRect: null   // #148: the normal window before full screen
  function enterFs() {
    wasMaximized = maximized; fsNormalRect = visibility === Window.Windowed ? { x: x, y: y, w: width, h: height } : null;
    if (mac) { fsWanted = true; macAsk("fs"); return; }
    if (wasMaximized) System.keepNormalPlace(win);   // #168
    if (!current || !visible || Theme.mobile) return goFs();
    // #168: the system makes the window as large as the screen before Vela has drawn it at that size: for a moment it
    // shows the last picture of the small window, in the top left corner, with its control bar in the middle of the
    // screen. So the window goes black first (fsCover) and grows once that is on the screen: it opens from black.
    fsLeaving = false; fsLeaveT.stop(); fsLeftT.stop();
    fsGoing = true; fsSwaps = 0; fsGoT.restart(); win.update();
  }
  property bool fsGoing: false
  property int fsSwaps: 0
  Timer { id: fsGoT; interval: 150; onTriggered: win.goFs() }   // (a window that doesn't draw, behind another one)
  Connections { target: win; enabled: win.fsGoing && fsGoT.running; function onFrameSwapped() { if (++win.fsSwaps >= 3) win.goFs(); else win.update(); } }
  // … and stays black until it has drawn a few pictures at its full size: the state changes before the size does
  Connections { target: win; enabled: win.fsGoing && win.fullscreen
                function onFrameSwapped() { if (win.width >= win.screen.width && win.height >= win.screen.height && ++win.fsSwaps >= 3) win.fsGoing = false; else win.update(); } }
  function goFs() { fsSwaps = 0; fsGoT.stop(); fsWanted = true; showFullScreen(); fsShownT.restart(); }
  Timer { id: fsShownT; interval: 400; onTriggered: win.fsGoing = false }   // (when the system refuses)
  // #168: … and back the same way: the window became small while it still showed the picture of the full screen, a corner
  // of it. It goes black first, and stays so until it has drawn itself at its own size
  property bool fsLeaving: false
  Timer { id: fsLeaveT; interval: 150; onTriggered: win.shrinkFs() }
  Timer { id: fsLeftT; interval: 500; onTriggered: win.fsLeaving = false }
  Connections { target: win; enabled: win.fsLeaving
                function onFrameSwapped() {
                  if (fsLeaveT.running) { if (++win.fsSwaps >= 3) win.shrinkFs(); else win.update(); }
                  else if (win.visibility !== Window.FullScreen || win.maximized) { if (++win.fsSwaps >= 3 && (!win.fsBackMax || win.maximized)) win.fsLeaving = false; else win.update(); }
                  else win.update(); } }
  property bool fsBackMax: false
  function shrinkFs() { fsLeaveT.stop(); fsSwaps = 0; fsBackMax = wasMaximized; leaveNow(); if (fsLeaving) { fsLeftT.restart(); update(); } }
  function leaveFs() {
    if (mac || Theme.mobile || !fullscreen) { fsLeaving = false; leaveNow(); return; }
    if (fsLeaving && fsLeaveT.running) { fsLeaveT.stop(); fsLeaving = false; return; }   // (twice in a row: it stays)
    fsLeftT.stop(); fsSwaps = 0; fsLeaving = true; fsLeaveT.restart(); win.update();
  }
  function leaveNow() { fsGoT.stop(); fsShownT.stop(); fsGoing = false; if (!mac && visibility !== Window.FullScreen) { fsWanted = false; return; } fsNormalRect = null; fsWanted = false; if (mac) macAsk(wasMaximized ? "max" : "normal"); else if (wasMaximized) { if (Qt.platform.os === "windows") { showNormal(); timerAt(50, () => System.maximizeAgain(win)); } else showMaximized(); } else showNormal(); }
  property bool stateKept: false   // set a moment after the start: the first states are the app's own
  // #148: the normal window's size and place, kept for the next start (Settings → Interface → Window at start)
  Timer { id: rectSave; interval: 700; onTriggered: if (win.stateKept && !shotPath && win.visibility === Window.Windowed && !Theme.mobile) Settings.set("winRect", { x: win.x, y: win.y, w: win.width, h: win.height }) }
  Timer { interval: 1500; running: true; onTriggered: win.stateKept = true }
  // #129: Qt maximises this frameless window itself (Windows doesn't know it is maximised), so a maximised window that
  // was minimised came back as a normal window: maximised again
  // (maximised: also when Qt reports it as full screen, on a screen without a taskbar)
  property int lastVisibility: Window.Windowed
  property bool lastMaximized: false
  property bool minFromMax: false
  property string visTrail: ""   // testing (#129): the window states one after another
  onVisibilityChanged: {
    stateTime = Date.now();
    // #148: Windows maximised the full-screen window itself (Windows 11 handles a click on the maximise button, for its
    // snap layouts): the full screen became the window's "normal" size, and Restore came back to a window as large as
    // the screen (which counts as full screen). Then the window it was before full screen comes back.
    if (visibility === Window.FullScreen && !fsWanted && fsNormalRect && !Theme.mobile && !mac) {
      const r = fsNormalRect; fsNormalRect = null; showNormal();
      timerAt(60, () => { win.x = r.x; win.y = r.y; win.width = r.w; win.height = r.h; });
      return;
    }
    visTrail += visibility + (maximized ? "m" : "") + " ";
    if (visibility === Window.Minimized) minFromMax = lastMaximized;
    else if (visibility === Window.Windowed && lastVisibility === Window.Minimized && minFromMax && !Theme.mobile) { minFromMax = false; lastVisibility = visibility; maximizeWin(); return; }
    else if (visibility !== Window.Hidden) minFromMax = false;
    if (visibility !== Window.Hidden && visibility !== Window.Minimized) lastMaximized = visibility === Window.Maximized || (visibility === Window.FullScreen && !fsWanted);   // (not `maximized`: not updated yet here)
    if (visibility !== Window.Hidden) lastVisibility = visibility;
    winNote("state");
    if (mac) { System.styleWindow(win, "main"); timerAt(300, () => System.styleWindow(win, "main")); }   // (Qt sets the window's style again with its state)
    if (visibility === Window.Windowed) timerAt(60, () => win.checkNormal());
    // #96: draw again once the window manager has settled the new state (GNOME's tiling and Super + arrows)
    timerAt(120, () => win.update()); timerAt(450, () => win.update());
    if (visibility !== Window.FullScreen) fsWanted = false;
    if (stateKept && !shotPath && !fullscreen && visibility !== Window.Minimized && visibility !== Window.Hidden) Settings.set("winMaximized", maximized);
  }
  onFullscreenChanged: { if (fullscreen && fsGoing) win.update(); frame.setFullscreen(fullscreen); }   // #80
  // #96: what happens to the window, in the log (Settings → General → Save a log) and on the terminal
  function winNote(why) {
    player.note("window " + why + ": visibility " + ["hidden", "auto", "windowed", "minimised", "maximised", "fullscreen"][visibility]
                + (visible ? "" : " (not visible)") + (active ? ", active" : "") + ", " + x + "," + y + " " + width + "x" + height
                + ", screen " + (screen ? screen.name + " " + screen.virtualX + "," + screen.virtualY + " " + screen.width + "x" + screen.height : "?")
                + (fullscreen ? ", fullscreen" : "") + (maximized ? ", maximised" : "") + (tiled ? ", tiled" : "") + ", corner " + corner
                + (inPlayer ? ", player" : ", library"));
  }
  onVisibleChanged: winNote("shown/hidden")
  onScreenChanged: winNote("screen")
  Timer { id: geoNote; interval: 400; onTriggered: { win.winNote("moved/resized"); win.keepNormal(); } }
  // #102: a window that comes back from maximised (or fullscreen) at a size that makes no sense, a few pixels (Windows
  // restored a size it never had: Qt took a maximised window on a screen without a taskbar for fullscreen) or bigger
  // than the screen, gets the last good size back, or a size in the middle of the screen
  property rect normalRect: Qt.rect(0, 0, 0, 0)
  // (the screen the window is on, not the desktop of all screens together: that put the window on the main screen)
  function sane(r) { const sc = win.screen; return r.width >= 400 && r.height >= 280 && (!sc || (r.width <= sc.width + 8 && r.height <= sc.height + 8)); }
  function keepNormal() {
    const r = Qt.rect(x, y, width, height);
    if (visibility === Window.Windowed && !tiled && !fitting && sane(r)) normalRect = r;
  }
  function checkNormal() {
    if (visibility !== Window.Windowed || Theme.mobile || sane(Qt.rect(x, y, width, height))) return;
    const sc = win.screen, sw = sc.width, sh = sc.height - 48;   // (48: the taskbar)
    const onIt = r => r.x + r.width / 2 >= sc.virtualX && r.x + r.width / 2 < sc.virtualX + sc.width && r.y + r.height / 2 >= sc.virtualY && r.y + r.height / 2 < sc.virtualY + sc.height;
    let r = normalRect;
    if (!sane(r) || !onIt(r)) { const w = Math.min(1600, sw - 96), h = Math.min(1000, sh - 96); r = Qt.rect(sc.virtualX + (sw - w) / 2, sc.virtualY + (sh - h) / 2, w, h); }
    winNote("bad size after a state change, back to " + Math.round(r.width) + "x" + Math.round(r.height));
    fitting = true;
    win.width = Math.round(r.width); win.height = Math.round(r.height); win.x = Math.round(r.x); win.y = Math.round(r.y);
    fitting = false;
  }
  onXChanged: { geoNote.restart(); rectSave.restart(); }
  onYChanged: { geoNote.restart(); rectSave.restart(); }
  // the window stops drawing (while it should: something plays): noted once, and again when it draws again
  property int lastSwaps: 0
  property bool drawing: true
  Timer {
    interval: 2000; repeat: true; running: !!win.current && win.player.playing && win.visible
    onTriggered: {
      const now = win.swaps !== win.lastSwaps; win.lastSwaps = win.swaps;
      if (now !== win.drawing) { win.drawing = now; win.winNote(now ? "draws again" : "stopped drawing"); }
    }
  }
  function showPlayer() {
    if (fsForLibrary && fsLeaving && fsLeaveT.running) { fsLeaveT.stop(); fsLeaving = false; fsForLibrary = false; }
    if (fsForLibrary && !fullscreen) { fsForLibrary = false; enterFs(); }
    inPlayer = true;
  }
  function showBrowser() {
    if (fullscreen) { fsForLibrary = true; leaveFs(); }
    inPlayer = false;
  }
  function toggleLibrary() { if (inPlayer) showBrowser(); else if (current) showPlayer(); }
  function toggleFs() { fsForLibrary = false; if (fullscreen || fsGoing) leaveFs(); else { enterFs(); if (current) inPlayer = true; } }
  function toggleHideUi() { hideUi = !hideUi; if (hideUi) showPlayer(); osd(hideUi ? qsTr("Interface hidden – press Ctrl+\\ to show it again") : qsTr("Interface visible")); }
  function flashBig(playing) { playerView.flash(playing); }
  function raiseMain() { win.show(); win.raise(); win.requestActivate(); }
  // Resize the window to the video's shape once per new video (Settings → Interface → fitWindow), at most 70 % of
  // the screen
  function fitWindow(size) {
    if (!Settings.values.fitWindow || visibility !== Window.Windowed || !inPlayer || Theme.mobile || compact) return;
    Qt.callLater(() => {
      const chromeW = win.width - playerView.width, chromeH = win.height - playerView.height;
      const sw = Screen.desktopAvailableWidth, sh = Screen.desktopAvailableHeight;
      let s = Math.min((sw * 0.7 - chromeW) / size.width, (sh * 0.7 - chromeH) / size.height, Math.max(1, 720 / size.width));
      // #167: never so narrow that the controls make way (a tall video: black bars beside it rather than that)
      const least = Math.min(controls.roomy, sw * 0.9);
      if (chromeW + size.width * s < least) s = Math.max(s, Math.min((least - chromeW) / size.width, (sh * 0.7 - chromeH) / size.height));
      if (!(s > 0)) return;
      const w = Math.max(Math.round(chromeW + size.width * s), Math.ceil(least)), h = Math.round(chromeH + size.height * s);
      const cx = win.x + win.width / 2, cy = win.y + win.height / 2;
      win.x = Math.round(Math.min(Math.max(cx - w / 2, Screen.virtualX), Screen.virtualX + sw - w));
      win.y = Math.round(Math.min(Math.max(cy - h / 2, Screen.virtualY), Screen.virtualY + sh - h));
      fitting = true; win.width = w; win.height = h; fitting = false;
    });
  }
  // #99: the window around the video at its own size: one video pixel on one screen pixel (for upscalers such as
  // Lossless Scaling); fullscreen and maximised windows first go back to normal
  function originalSize() {
    const s = player.videoSize;
    if (!(s.width > 0) || Theme.mobile) return;
    const was = fullscreen || maximized;
    if (fullscreen) leaveNow();
    if (maximized) normalWin();
    timerAt(was ? 250 : 0, () => {
      const turned = ((Settings.values.vf || {}).rotate || 0) % 180 === 90, dpr = Screen.devicePixelRatio;
      const vw = (turned ? s.height : s.width) / dpr, vh = (turned ? s.width : s.height) / dpr;
      const cw = win.width - playerView.width, ch = win.height - playerView.height;
      const sw = Screen.desktopAvailableWidth, sh = Screen.desktopAvailableHeight;
      const w = Math.round(cw + vw), h = Math.round(ch + vh);
      if (w > sw || h > sh) return osd(qsTr("The video (%1 × %2) is bigger than the screen").arg(s.width).arg(s.height));
      const cx = win.x + win.width / 2, cy = win.y + win.height / 2;
      fitting = true;
      win.width = w; win.height = h;
      win.x = Math.round(Math.min(Math.max(cx - w / 2, Screen.virtualX), Screen.virtualX + sw - w));
      win.y = Math.round(Math.min(Math.max(cy - h / 2, Screen.virtualY), Screen.virtualY + sh - h));
      fitting = false;
      osd(qsTr("Original size") + "  ·  " + s.width + " × " + s.height);
    });
  }
  property bool pipOpen: false
  property bool statsOn: false   // #171: the statistics panel
  function togglePip() {
    if (!current || current.type === "audio") return osd(qsTr("Picture-in-picture not available"));
    if (pipOpen) { pip.remember(); pip.close(); return; }
    pip.place(); pip.show(); pipOpen = true;   // (#143: in a corner, or where it was)
    pip.requestActivate();
    System.styleWindow(pip, "pip");
  }

  Library {
    id: library
    cleanNames: Settings.values.cleanTitles !== false   // #153 (Settings → Interface)
    thumbs: Settings.values.thumbs !== false
    remember: Settings.values.rememberRecent !== false
    onMessage: t => win.osd(t)
  }
  Connections { target: Settings
    function onChanged(p) {
      if (p === "mediaFolders") library.scanFolders(Settings.values.mediaFolders || []);
      if (p === "language") I18n.setLanguage(Settings.values.language || "");
      if (p === "uiScale" || p === "passthrough") osd(qsTr("Restart the app to apply this"));
    } }
  Engine { id: en; ctl: win }
  property alias en: en
  VlcPlayer {
    autoCropOn: !!Settings.values.autoCrop   // #137
    id: player
    startArgs: en.startArgs
    logAll: Settings.values.logLevel === "info"
    logFile: Settings.values.logOn ? (Settings.values.logFile || library.logFile()) : ""
    // (#143: while picture-in-picture is open the main window gets no frames: one picture drawn, not two)
    videoSink: win.pipOpen ? null : playerView.video.videoSink
    hdr: Settings.values.hdrToSdr !== false && pb.info && pb.info.hdr ? pb.info.hdr : ""   // #154 (Settings → Video)
    // the mini player and picture-in-picture get the same frames
    extraSink: win.pipOpen ? pip.video.videoSink : mini.visible ? mini.video.videoSink : null
    paceWindow: win.pipOpen ? pip : win   // #140
  }
  property alias player: player
  // #150: Compress or convert (dialogs/Convert.qml); here so a job carries on when its dialog closes
  Converter { id: converter; onFinished: (ok, out, err) => { if (ok) osd(qsTr("Saved: %1").arg(String(out).split(/[\/]/).pop())); else if (err !== qsTr("Cancelled")) osd(qsTr("Could not make it: %1").arg(err)); } }
  property alias converter: converter
  // #150: a dialog per file, each with its own job; one that runs on in the background shows again for the same file.
  // On a computer each is a window of its own (ConvertWindow.qml): Minimize puts only that one away; on a phone a dialog.
  property var convertJobs: []
  readonly property var convertRunning: convertJobs.filter(d => d.inBackground && d.conv.busy)
  function convertDialog(it) {
    if (!it || it.remote) return null;
    const had = convertJobs.filter(d => !d.downloads && d.it && d.it.src === it.src)[0];
    if (had) { if (had.ctl.ownWindow) had.ctl.showWin(); else { had.inBackground = false; had.open(); } return had; }
    const item = library.item(it.src).src ? library.item(it.src) : it;
    if (!Theme.mobile) {
      const w = Qt.createComponent("ConvertWindow.qml").createObject(null, { main: win, it: item });
      if (!w || !w.box) { console.warn("ConvertWindow.qml", Qt.createComponent("ConvertWindow.qml").errorString()); return null; }
      const b = w.box;
      b.closed.connect(() => {
        if (b.conv.busy) w.hide();
        else { convertJobs = convertJobs.filter(x => x !== b); w.hide(); Qt.callLater(() => w.destroy()); }
      });
      convertJobs = convertJobs.concat([b]);   // (the same file again: this window comes forward)
      b.open(); w.showWin();
      return b;
    }
    const d = Qt.createComponent("dialogs/Convert.qml").createObject(C.Overlay.overlay, { ctl: win, it: item });
    if (!d) { console.warn("Convert.qml", Qt.createComponent("dialogs/Convert.qml").errorString()); return null; }
    d.aboutToShow.connect(() => dialogs++);
    d.closed.connect(() => { dialogs--; if (d.conv.busy) { if (convertJobs.indexOf(d) < 0) convertJobs = convertJobs.concat([d]); } else { convertJobs = convertJobs.filter(x => x !== d); d.destroy(); } });
    d.open();
    return d;
  }
  // #163: what the extensions add that lives elsewhere: their fonts (for subtitles) and their stations (in Network, in the
  // library). Stations of an extension that is switched off or removed go again; the ones you added yourself stay.
  function syncExtensions() {
    subs.loadFonts(Extensions.fonts);
    const want = {}, had = Settings.values.extStations || {}, next = {};
    Extensions.stations.forEach(s => (want[s.ext] = want[s.ext] || []).push(s));
    Object.keys(had).forEach(id => { const gone = (had[id] || []).filter(u => !(want[id] || []).some(s => s.url === u)); if (gone.length) library.remove(gone); });
    Object.keys(want).forEach(id => {
      const fresh = want[id].filter(s => (had[id] || []).indexOf(s.url) < 0);
      if (fresh.length) { library.addSources(fresh.map(s => s.url), true); fresh.forEach(s => library.rename(s.url, s.name)); }
      next[id] = want[id].map(s => s.url);
    });
    if (JSON.stringify(next) !== JSON.stringify(had)) Settings.set("extStations", next);
  }
  Connections { target: Extensions; function onChanged() { win.syncExtensions(); } }
  // #183: download a video or its sound from a link (dialogs/Download.qml): not in the Microsoft Store version, not on a phone
  readonly property bool canDownload: !Theme.mobile && !System.store && YtDlp.supported
  function downloadable(it) { return canDownload && !!it && !!it.remote && !it.channel && YtDlp.wants(it.src, "any"); }
  function downloadDialog(url) {
    if (!canDownload) return null;
    const had = convertJobs.filter(d => d.downloads && d.url === url)[0];
    if (had) { had.inBackground = false; had.open(); return had; }
    if (!YtDlp.installed) { pb.askYtDlp(() => downloadDialog(url)); return null; }
    const d = Qt.createComponent("dialogs/Download.qml").createObject(C.Overlay.overlay, { ctl: win, url: url });
    if (!d) { console.warn("Download.qml", Qt.createComponent("dialogs/Download.qml").errorString()); return null; }
    d.aboutToShow.connect(() => dialogs++);
    d.closed.connect(() => { dialogs--; if (!d.conv.busy) { convertJobs = convertJobs.filter(x => x !== d); d.destroy(); } });
    convertJobs = convertJobs.concat([d]);
    d.open();
    return d;
  }
  function convertEnded(d, text) {   // a job that ran in the background has finished
    osd(text); convertJobs = convertJobs.filter(x => x !== d);
    if (!d.visible) { if (d.ctl.ownWindow) Qt.callLater(() => d.ctl.destroy()); else d.destroy(); }
  }
  Frames { id: frames }
  property alias frames: frames
  Playback { id: pb; ctl: win; player: player; library: library; frames: frames }
  Subs { id: subs; encoding: Settings.values.subEncoding || "auto" }   // (#158)
  Subtitles { id: sb; ctl: win; subs: subs }
  // #138: subtitles read aloud (loaded only while on: a system without Qt's speech module only misses this)
  Loader { id: readAloudLoader; active: !!Settings.values.readAloud; source: "player/ReadAloud.qml"
           onLoaded: item.ctl = win
           onStatusChanged: if (status === Loader.Error) { console.warn("read aloud: not available"); osd(qsTr("Reading aloud is not available on this system")); } }
  readonly property var readAloud: readAloudLoader.item
  property Connections iconColour: Connections { target: Theme; enabled: !Theme.mobile; function onAccentChanged() { System.setIcon(win, Theme.logoSvg(true)); } }
  property alias sb: sb
  property alias quick: quick
  property alias playerView: playerView
  property alias keys: keys
  property alias subs: subs
  FileDialog { id: subDlg; title: qsTr("Add subtitle file"); nameFilters: [qsTr("Subtitles") + " (*.srt *.vtt *.ass *.ssa *.sub *.lrc)", qsTr("All files") + " (*)"]
    onAccepted: sb.addFile(library.toLocal(selectedFile), true) }
  // #132: the live subtitles made so far, as a .srt file (next to the video, with its name)
  FileDialog { id: srtDlg; title: qsTr("Save live subtitles"); fileMode: FileDialog.SaveFile; nameFilters: ["SubRip (*.srt)"]; defaultSuffix: "srt"
    onAccepted: { const f = library.toLocal(selectedFile); osd(sb.live.saveSrt(f, sb.tracks[sb.liveIndex].cues) ? qsTr("Saved %1").arg(f) : qsTr("Could not save %1").arg(f)); } }
  function saveLiveSrt() {
    if (sb.liveIndex < 0 || !current) return;
    if (!current.remote) srtDlg.selectedFile = "file:///" + current.src.replace(/\\/g, "/").replace(/\.[^./]*$/, "") + ".srt";
    srtDlg.open();
  }
  function addSubtitleFile() { if (!current) return osd(qsTr("Play something first")); subDlg.currentFolder = "file:///" + current.src.replace(/\\/g, "/").replace(/\/[^/]*$/, ""); subDlg.open(); }
  // Vela Player Pro (#53): the Pro screen, with the part that led there first
  function pro(what) { dialog("dialogs/ProDialog.qml", { ctl: win, what: what || "" }); }
  function searchSubtitles() { if (!Store.pro) return pro("extras"); if (!current) return osd(qsTr("Play something first")); dialog("dialogs/SearchSubs.qml", { ctl: win, subs: subs, it: current }); }
  // #161: two clear parts: subtitles from a file (in the video, next to it, added or downloaded) and live subtitles (Whisper)
  property var testMenu: null   // (testing)
  function subtitleMenu() {
    const lang = Settings.values.liveLang || "auto";
    const files = sb.tracks.map((t, i) => t.live ? null : { label: t.label, checked: sb.active === i, action: () => sb.select(i) }).filter(x => x);
    return [
      { label: qsTr("Off"), checked: sb.active < 0, action: () => sb.select(-1) },
      { header: qsTr("From a file") }
    ].concat(files.length ? files : [{ label: qsTr("None in this video"), disabled: true }], [
      { label: qsTr("Add file…"), icon: "file", action: addSubtitleFile, disabled: !current },
      { label: qsTr("Search online…"), icon: "search", action: searchSubtitles, disabled: !current },
      { header: qsTr("Live (Whisper)") },
      { label: sb.liveOn ? qsTr("Live subtitles on") : qsTr("Start live subtitles"), icon: "subtitle", checked: sb.liveOn, kbd: "Shift+V", action: () => sb.toggleLive(), disabled: !current },   // #132
      { label: qsTr("Spoken language"), sub: () => Lib.LIVE_LANGS.map(l => ({ label: l[0] === "auto" ? qsTr(l[1]) : l[1], checked: lang === l[0], action: () => Settings.set("liveLang", l[0]) })) },
      { label: qsTr("Translate into English"), checked: !!Settings.values.liveTranslate, action: () => Settings.set("liveTranslate", !Settings.values.liveTranslate) },
      sb.liveIndex >= 0 && (sb.tracks[sb.liveIndex].cues || []).length ? { label: qsTr("Save live subtitles as .srt…"), icon: "download", action: saveLiveSrt } : null,
      { label: qsTr("Live subtitle settings…"), icon: "settings", action: () => openSettings("subtitles") },
      { header: qsTr("Timing") },
      { label: sb.syncing ? qsTr("Syncing… (click to stop)") : qsTr("Sync automatically"), icon: "subtitle", kbd: "Shift+G", action: () => sb.autoSync(), disabled: !sb.canSync && !sb.syncing },   // #163
      sb.lyrics ? { label: qsTr("Show lyrics"), checked: !sb.lyricsHidden, kbd: "Y", action: () => sb.toggleLyrics() } : null,
      { label: qsTr("Delay −0.1 s"), kbd: "G", action: () => sb.nudge(-0.1) },
      { label: qsTr("Delay +0.1 s"), kbd: "H", action: () => sb.nudge(0.1) }
    ]);
  }
  property alias pb: pb
  property alias queuePanel: queuePanel
  PipWindow { id: pip; ctl: win; onClosing: win.pipOpen = false }
  // files opened while the app runs ("Open with", a double-click), media keys and the system's media overlay
  Connections {
    target: System
    function onOpenPaths(paths, opts) { player.log("opened by another start: " + paths.join(", ")); win.raiseMain(); if (paths.length) { en.addSrcOpts(opts || {}); win.queueList = null; win.addSources(paths); } }
    // #176: files chosen together with the one this window started with: after it, by name
    function onOpenMore(paths, opts) {
      en.addSrcOpts(opts || {});
      if (!win.current) { win.queueList = null; win.addSources(paths); return; }
      const added = library.addSources(paths, true, paths.some(s => /\.(m3u8?|xspf|pls)$/i.test(s))).map(s => library.item(s)), cur = win.current.src;
      const q = (win.queueList || [win.current]).concat(added.filter(i => i.src !== cur));
      const at = q.findIndex(i => i.src === cur);
      win.queueList = q.slice(0, at + 1).concat(q.slice(at + 1).sort((a, b) => a.name.localeCompare(b.name, undefined, { numeric: true })));
    }
    function onMediaButton(b) {
      if (b === "play" || b === "pause") pb.runAction("playPause", true);
      else if (b === "next") pb.runAction("next", true);
      else if (b === "previous") pb.runAction("prev", true);
      else if (b === "stop") pb.runAction("stop", true);
    }
    function onUpdateChanged() { if (System.update.state === "available" && !System.update.manual && Settings.values.skipVersion !== System.update.info.latest) updateBanner.shown = true; }
  }
  Connections { target: player; function onStateChanged() { System.mediaState(!win.current ? "closed" : player.playing ? "playing" : player.active ? "paused" : "stopped", player.time / 1000, player.length / 1000); } }
  onCurrentChanged: if (current) { const i = library.item(current.src); System.mediaInfo(current.name.replace(/\.[^.]+$/, ""), i.artist || "", i.album || "", current.type === "audio"); } else System.mediaState("closed")
  readonly property bool selfUpdates: !Theme.mobile && !System.store   // (a phone, the Microsoft Store version: the store updates it)
  Timer { id: updateTimer; interval: 5000; onTriggered: { System.checkUpdates(false); Settings.set("lastUpdateCheck", Date.now()); } }
  WindowFrame { id: frame; maximizeButton: maxBtn; corner: win.corner; onMaximizeInFullscreen: win.toggleMax(); onMaximizeClicked: win.toggleMax(); aspect: win.lockAspect; extra: Qt.size(win.width - playerView.width, win.height - playerView.height) }
  Component.onCompleted: {
    System.mark("window ready");   // #131
    cleanHistory();
    // #64: never bigger than the screen (1600 × 1000 is too big at 150 % on a 1080p screen), and in its middle
    // testing: the window on the screen VLCR_SCREEN names (before its size and a maximised start)
    const ts = testScreen ? Qt.application.screens.find(x => x.name === testScreen) : null;
    if (ts) { win.screen = ts; win.width = Math.min(1600, ts.width - 96); win.height = Math.min(1000, ts.height - 96); win.x = ts.virtualX + 40; win.y = ts.virtualY + 40; }
    if (testScreen) timerAt(60, () => {   // (on another screen after all: stop, do not test there)
      if (win.screen.name === testScreen) return;
      console.warn("VLCR_SCREEN: the window is on " + win.screen.name + " at " + win.x + "," + win.y + " (found: " + !!ts + ")"); Qt.exit(3);
    });
    if (Theme.mobile) win.visibility = Window.Maximized;   // a phone: the whole screen, never a desktop window size (#53)
    else if (!shotPath) {
      // this screen (desktopAvailable… spans all monitors), leaving room for the taskbar
      const sc = ts || Screen, aw = sc.width, ah = sc.height - 48;
      win.width = Math.min(1600, aw - 48); win.height = Math.min(1000, ah - 48);
      win.x = sc.virtualX + Math.round((aw - win.width) / 2); win.y = sc.virtualY + Math.round((ah - win.height) / 2);
      // #148: where it was last time (if that place is still on a screen)
      const r = Settings.values.winRect;
      if ((Settings.values.startWindow || "last") === "last" && r && r.w >= 400 && r.h >= 300
          && Qt.application.screens.some(s => r.x + 80 < s.virtualX + s.width && r.x + r.w - 80 > s.virtualX && r.y >= s.virtualY - 8 && r.y + 40 < s.virtualY + s.height)) {
        win.width = r.w; win.height = r.h; win.x = r.x; win.y = r.y;
        if (extraWindow) { win.x += 36; win.y += 36; }   // #176: not exactly over the other one
      }
    }
    const startMode = Settings.values.startWindow || "last";   // #148
    if (((!shotPath || Settings.values.testStartMax) && (startMode === "maximized" || (startMode === "last" && Settings.values.winMaximized)) || startMaximized) && !Theme.mobile) {   // (#104: or asked by the shortcut)   // #73: shown maximised (testStartMax: also in a test)
      // #134 (Windows): shown first, then maximised by Windows itself
      if (Qt.platform.os === "windows") timerAt(150, () => { if (!win.fullscreen) win.maximizeWin(); });
      else {
        win.visibility = Window.Maximized;
        timerAt(150, () => { if (!win.maximized && !win.fullscreen) win.showMaximized(); });
      }
    }
    // (#155: 3.2.34's "Skip N s" becomes Skip with N seconds)
    if (!Settings.values.skipMode) { const n = Number(Settings.values.skipButtons) || 0; Settings.set("skipMode", n > 0 ? "skip" : "files"); if (n > 0) Settings.set("skipSecs", n); }
    I18n.setLanguage(Settings.values.language || "");
    subs.loadFonts(Settings.values.customFonts || []);
    subs.loadFonts(Extensions.fonts);   // #163
    const opened = System.startPaths();
    if (!Settings.values.onboarded && !shotPath && !autoPlay) Qt.callLater(showOnboarding);
    // #71: after an update, what changed (once per version; a new install gets the onboarding instead)
    const before = Settings.values.lastVersion || (Settings.values.onboarded ? "3.0.3" : "");   // 3.0.3 and older did not keep it
    if (before && before !== System.version && !shotPath) Qt.callLater(() => dialog("dialogs/WhatsNew.qml", { since: before }));
    Settings.set("lastVersion", System.version);
    System.mediaAttach(win);
    if (!Theme.mobile) System.setIcon(win, Theme.logoSvg(true));   // the taskbar's icon in the accent colour too
    if (mac) {   // #108: the menu bar at the top of the screen, and the system's window buttons
      System.styleWindow(win, "main");
      const mc = Qt.createComponent("MacMenu.qml");
      if (mc.status === Component.Ready) mc.createObject(win, { ctl: win }); else console.warn(mc.errorString());
    }
    if (opened.length) Qt.callLater(() => {
      const so = System.startOptions(), ch = opened.length === 1 ? channelFrom(opened[0], (so[opened[0]] || {}).opts) : null;
      if (ch) return openChannel(ch);   // #168
      en.addSrcOpts(so); queueList = null; addSources(opened); });   // (#128: with their VLC options)
    if (Settings.values.autoUpdate !== false && !shotPath && selfUpdates && !extraWindow) updateTimer.start();
    sideHidden = !!Settings.values.sideHidden;   // #91
    if (startFolder) Settings.set("mediaFolders", [startFolder]);
    // Android (#53): the phone's own media folders, and Android's question for access to them
    if (Qt.platform.os === "android") {
      if (!(Settings.values.mediaFolders || []).length) Settings.set("mediaFolders", System.mobileFolders);
      if (!System.mediaAccess) System.askMediaAccess();
      System.readInsets(Screen.devicePixelRatio);
    }
    library.load();
    importFromV2();
    syncExtensions();   // #163
    if (!booting) library.scanFolders(Settings.values.mediaFolders || []);
    else timerAt(60, () => { library.scanFolders(Settings.values.mediaFolders || []); timerAt(350, () => win.booting = false); });
    if (autoPlay) addSources([autoPlay]);
    // testing: VLCR_OPEN=<step>;<step>… with view:<name>, dir:<n>, list, grid, select:<n>, pl:<n>, expanded,
    // dialog:<newpl|network|info|choose>, menu:<item|folder|playlist|more|player|title>, settings:<page>, play:<n>,
    // seek:<s>, pause, key:<name>, browse, hover:<fraction>, fs, cone, mini
    if (openAtStart) Qt.callLater(() => testSteps(openAtStart.split(";")), 0);
  }
  // First start after VLC Redesign 2 (Electron): its settings, library, playlists, positions and bookmarks, from the
  // file v2.x writes for this (export-for-v3.json); settings of things that are gone (the Classic engine) are left out
  function importFromV2() {
    if (Settings.values.importedV2) return;
    Settings.set("importedV2", true);
    const d = library.v2Export();
    if (!d._from) return;
    const gone = ["engine", "engineV", "forceTx", "txQuality", "txMaxW", "showBadge", "logFile"];
    const s = d.settings || {};
    for (const k in s) if (gone.indexOf(k) < 0 && Settings.defaultValue(k) !== undefined) Settings.set(k, s[k]);
    if (d.listView !== undefined) Settings.set("listView", !!d.listView);
    library.importV2(d);
    Qt.callLater(() => osd(qsTr("Settings and library taken over from VLC Redesign 2")));
  }
  // one step after the other, each after its own short wait (one long timer per step could fire out of order:
  // timers may be a few percent early or late)
  // (they begin once libVLC has started, which happens in the background; a step "nowait": at once)
  function testSteps(steps, i) {
    i = i || 0;
    if (i === 0 && steps.indexOf("nowait") < 0 && !player.version && !player.error) return timerAt(50, () => testSteps(steps, 0));
    if (i >= steps.length) { stepsDone = true; return; }
    const s = steps[i], k = s.split(":")[0], v = s.slice(k.length + 1);
    if (k === "until") return testUntil(v.slice(v.indexOf(":") + 1), Date.now() + parseInt(v), () => testSteps(steps, i + 1));
    timerAt((i === 0 ? 600 : 0) + (k === "wait" ? +v : k === "set" ? 60 : 500), () => {
      // (a step that fails is logged and the next one runs: it stopped the steps, and the app never quit)
      try { testStep(k, v); } catch (e) { player.log("step error=" + s + ": " + e); console.warn("test step", s, e); }
      testSteps(steps, i + 1);
    });   // first: the library is read
  }
  // "until:<ms>:<expression>": on as soon as it is true, at the latest after <ms> (a slow build server takes longer than a
  // fixed wait; what follows checks the result, so one that never comes still fails)
  function testUntil(expr, end, next) {
    let ok = false;
    try { ok = !!eval(expr); } catch (e) { player.log("step error=until " + expr + ": " + e); return next(); }
    if (!ok && Date.now() >= end) player.log("until=gave up on " + expr);
    if (ok || Date.now() >= end) return next();
    timerAt(100, () => testUntil(expr, end, next));
  }
  function timerAt(ms, fn) { const t = Qt.createQmlObject("import QtQuick; Timer {}", win); t.interval = ms; t.triggered.connect(() => { fn(); t.destroy(); }); t.start(); }
  function testStep(k, v) {
    if (k === "view") showView(v);
    else if (k === "dir") { const f = pg.cards.filter(e => e.kind === "folder")[+v || 0]; if (f) openDir(f.path); }
    else if (k === "list") Settings.set("listView", true);
    else if (k === "grid") Settings.set("listView", false);
    else if (k === "select") { for (let i = 0; i < +v; i++) selectClick(vis[i], false); }
    else if (k === "pl") navigate({ view: "playlists", pl: v === "all" ? "all" : +v });
    else if (k === "expanded") Settings.set("navExpanded", !!+v || v === "");
    else if (k === "pladd") library.addToPlaylist(0, vis.slice(0, +v).map(i => i.src));
    else if (k === "plmove") { const p = library.playlists[0].srcs; library.movePlaylistItem(0, p[0], p[p.length - 1], true); }
    else if (k === "watched") library.setWatched([vis[0].src], true);
    else if (k === "query") { browser.search.text = v; setQuery(v); }
    else if (k === "settings") openSettings(v);
    else if (k === "resume") pb.acceptResume();
    else if (k === "look") playerView.look360(+v.split(",")[0], +v.split(",")[1]);
    else if (k === "zoom") playerView.zoom360(+v);
    else if (k === "size") { win.normalWin(); win.width = +v.split("x")[0]; win.height = +v.split("x")[1]; }
    else if (k === "play") { const i = vis.find(x => x.name === v || String(x.src).split(/[\/]/).pop() === v) || vis[+v || 0]; playItem(i, vis); }
    else if (k === "seek") pb.seekTo(+v);
    else if (k === "pause") player.pause();
    else if (k === "key") keys.handler(v, false, 0);
    else if (k === "browse") showBrowser();
    else if (k === "fs") toggleFs();
    else if (k === "cone") Settings.set("volShape", v || "cone");
    else if (k === "ab") { pb.ab = { a: +v.split("-")[0], b: +v.split("-")[1] }; }
    else if (k === "bookmark") pb.addBookmark(+v);
    else if (k === "pip") togglePip();
    else if (k === "hover") controls.testHover(+v);
    else if (k === "sub") sb.select(+v);
    else if (k === "subfile") sb.addFile(v, true);
    else if (k === "search") searchSubtitles();
    else if (k === "submenu") menu(subtitleMenu(), 900, 400);
    else if (k === "quick") quick.toggle(v);
    else if (k === "lang") Settings.set("language", v);
    else if (k === "theme") Settings.set("theme", v);
    else if (k === "onboarding") { showOnboarding(); if (v) onboarding.step = +v; }
    else if (k === "settingsq") { openSettings("general"); timerAt(300, () => SettingsSearch.q = v); }
    else if (k === "shortcuts") shortcuts();
    else if (k === "set") { const i = v.indexOf("="); Settings.set(v.slice(0, i), JSON.parse(v.slice(i + 1))); }
    else if (k === "rec") en.toggleRecord();
    else if (k === "update") System.checkUpdates(true);
    else if (k === "dvdkey") en.dvdKey(v);
    else if (k === "dvdmenu") en.showDvdMenu();
    else if (k === "playfile") playItem(library.item(library.addSources([v], true)[0]));
    else if (k === "log") player.log(eval(v));
    else if (k === "wheel") { const a = v.split(",").map(Number); System.testWheel(win, a[0], a[1], a[2]); }
    else if (k === "click") { const xy = v.split(","); System.testClick(win, +xy[0], +xy[1]); }
    else if (k === "drag") { const a = v.split(",").map(Number); System.testDrag(win, a[0], a[1], a[2], a[3]); }
    else if (k === "mouse") { const xy = v.split(","); System.testMouseMove(win, +xy[0], +xy[1]); }
    else if (k === "dialog") {
      if (v === "newpl") dialog("dialogs/NewPlaylist.qml", { library: library, files: vis.slice(0, 3).map(i => i.src) });
      else if (v === "newpl0") dialog("dialogs/NewPlaylist.qml", { library: library });
      else if (v === "network") dialog("dialogs/Network.qml", { canDownload: canDownload });
      else if (v === "info") dialog("dialogs/MediaInfo.qml", { it: library.item(vis[0].src) });
      else if (v === "choose") addToPlaylist([vis[0].src]);
    } else if (k === "menu") {
      if (v === "more") moreMenu(win.width - 300, 92);
      else if (v === "player") { const m = menu(playerMenu(), 760, 260); }
      else if (v === "title") titleMenu(60, 40);
      else { const e = v === "item" ? { kind: "item", it: vis[1] } : pg.cards.filter(c => c.kind === v)[0]; if (e) entryMenu(e, v === "item" ? 848 : 700, v === "item" ? 206 : 300, true); }
    }
  }

  Rectangle { id: fsCover; anchors.fill: parent; z: 300; color: "#000000"; visible: win.fsGoing || win.fsLeaving }   // #168 (enterFs, leaveFs)
  Rectangle { id: maxCover; anchors.fill: parent; z: 300; color: win.color; visible: win.maxing }   // #143 (toggleMax)

  // ---------- title bar (36px); in fullscreen it slides in at the top edge ----------
  Rectangle {
    id: titlebar
    visible: !win.hideUi && !win.phone
    anchors { left: parent.left; right: parent.right }
    y: win.fsMode ? (win.fsTop ? 0 : -height) : win.safeTop
    opacity: win.fsMode && !win.fsTop ? 0 : 1
    Behavior on y { enabled: win.fsMode && win.fsSlide; NumberAnimation { duration: 200 } }
    Behavior on opacity { enabled: win.fsMode && win.fsSlide; NumberAnimation { duration: 200 } }
    z: 30
    height: win.phone ? 0 : 36; color: Theme.bg
    topLeftRadius: win.corner; topRightRadius: win.corner
    Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.edge }
    MouseArea {
      anchors.fill: parent; enabled: !Theme.mobile
      property point p0
      property bool moving: false
      onPressed: m => { p0 = Qt.point(m.x, m.y); moving = false; }
      onPositionChanged: m => { if (pressed && !moving && !win.fullscreen && Math.abs(m.x - p0.x) + Math.abs(m.y - p0.y) > 4) { moving = true; win.startSystemMove(); } }
      onDoubleClicked: win.toggleMax()
    }
    Row {
      id: titleLeft
      anchors { left: parent.left; leftMargin: win.mac && !win.fullscreen ? 82 : 10; verticalCenter: parent.verticalCenter }   // (a Mac: next to the window buttons)
      spacing: 4
      Image {   // the logo: Vela Player's sail in the accent colour
        width: 18; height: 18; anchors.verticalCenter: parent.verticalCenter; sourceSize: Qt.size(36, 36)
        source: Theme.accentLogo
      }
      IconButton { id: menuBtn; html: "menuBtn"; width: 28; height: 28; tip: qsTr("Menu")
                   onClicked: { const p = menuBtn.mapToItem(null, 0, menuBtn.height + 4); win.titleMenu(p.x, p.y); } }
      Rectangle { visible: !win.compact; width: 1; height: 16; color: Theme.line; anchors.verticalCenter: parent.verticalCenter }
      IconButton { html: "sideToggle"; visible: !win.compact; width: 28; height: 28; tip: qsTr("Sidebar (Q)"); onClicked: win.sideToggle() }
      Row {   // the folder (#86: not in a narrow window; #90: can be hidden)
        visible: !win.compact && win.width >= 640 && Settings.values.titleFolder !== false
        spacing: 6; anchors.verticalCenter: parent.verticalCenter; leftPadding: 4
        Icon { html: "crumbs"; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
        T {
          text: win.pg.title; color: folderArea.containsMouse ? Theme.text : Theme.muted; anchors.verticalCenter: parent.verticalCenter
          MouseArea {   // #167, #168: from the player back to that folder or section (over the icon too)
            id: folderArea
            anchors.fill: parent; anchors.leftMargin: -24; anchors.topMargin: -6; anchors.bottomMargin: -6; enabled: win.inPlayer; hoverEnabled: win.inPlayer; cursorShape: Qt.PointingHandCursor
            onClicked: win.showBrowser()
            Tip { text: qsTr("Open %1").arg(win.pg.title); show: folderArea.containsMouse }
          }
        }
      }
    }
    T {
      readonly property real room: parent.width - 2 * Math.max(titleLeft.x + titleLeft.width, winButtons.visible ? winButtons.width : 0) - 24
      anchors.centerIn: parent; text: win.title; color: Theme.text2
      width: Math.max(0, Math.min(implicitWidth, room)); visible: width > 40; elide: Text.ElideRight
    }
    Rectangle {   // #150: jobs running in the background (Compress or convert), like a browser's downloads: click to see one
      id: jobsPill
      readonly property var jobs: win.convertRunning
      readonly property real done: jobs.length ? jobs.reduce((a, d) => a + d.conv.progress, 0) / jobs.length : 0
      visible: jobs.length > 0
      anchors { right: winButtons.visible ? winButtons.left : parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
      width: jobsRow.implicitWidth + 20; height: 24; radius: 12; clip: true
      color: jobsArea.containsMouse ? Theme.panel3 : Theme.panel2
      Accessible.role: Accessible.Button
      Accessible.name: jobsText.text
      Rectangle { anchors { left: parent.left; bottom: parent.bottom } height: 2; width: parent.width * jobsPill.done; color: Theme.accent }
      Row {
        id: jobsRow; anchors.centerIn: parent; spacing: 6
        Icon { name: "download"; width: 14; height: 14; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
        T { id: jobsText; px: 12; color: Theme.text; anchors.verticalCenter: parent.verticalCenter
            text: (jobsPill.jobs.length > 1 ? qsTr("%1 files").arg(jobsPill.jobs.length) : jobsPill.jobs[0] && jobsPill.jobs[0].downloads ? qsTr("Downloading") : qsTr("Converting")) + " · " + Math.round(jobsPill.done * 100) + "%" }
      }
      MouseArea {
        id: jobsArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
        onClicked: {
          if (jobsPill.jobs.length === 1) return win.showJob(jobsPill.jobs[0]);
          const p = jobsPill.mapToItem(null, 0, jobsPill.height + 4);
          win.menu(jobsPill.jobs.map(d => ({ label: d.fileName + " · " + Math.round(d.conv.progress * 100) + "%", icon: "download", action: () => win.showJob(d) })), p.x, p.y);
        }
      }
    }
    Row {
      id: winButtons
      visible: !Theme.mobile && !Settings.values.compactTest && !win.mac   // (a Mac: the system's own, top left)
      anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
      Repeater {
        // (#143: picture-in-picture while a video plays; Settings → Interface can hide it)
        model: (win.inPlayer && current && current.type !== "audio" && Settings.values.titlePip !== false ? ["pipBtn"] : []).concat(["minBtn", "maxBtn", "fsBtn2", "closeBtn"])
        Rectangle {
          id: wbtn
          required property string modelData
          readonly property bool hot: a.containsMouse || (modelData === "maxBtn" && frame.maximizeHovered)
          width: 44; height: 36
          color: hot ? (modelData === "closeBtn" ? "#c42b1c" : Theme.panel2) : "transparent"
          Component.onCompleted: if (modelData === "maxBtn") maxBtn = wbtn
          Icon { anchors.centerIn: parent; color: parent.hot ? (modelData === "closeBtn" ? "#fff" : Theme.text) : Theme.muted
                 html: (modelData === "maxBtn" && win.maximized) || modelData === "pipBtn" ? "" : modelData === "fsBtn2" && win.fullscreen ? "fsExit" : modelData   // (#148: inward arrows to leave full screen)
                 name: modelData === "maxBtn" && win.maximized ? "restore" : modelData === "pipBtn" ? "pip" : "" }
          Tip { show: a.containsMouse   // #168 (the maximise button: Windows shows its own layouts there)
                text: modelData === "pipBtn" ? qsTr("Picture-in-picture") : modelData === "minBtn" ? qsTr("Minimize") : modelData === "maxBtn" ? (win.maximized ? qsTr("Restore") : qsTr("Maximize"))
                    : modelData === "fsBtn2" ? (win.fullscreen ? qsTr("Exit full screen (F)") : qsTr("Full screen (F)")) : qsTr("Close") }
          MouseArea { id: a; anchors.fill: parent; hoverEnabled: true
            onClicked: modelData === "pipBtn" ? win.togglePip() : modelData === "minBtn" ? win.minimizeWin() : modelData === "maxBtn" ? win.toggleMax()
                     : modelData === "fsBtn2" ? win.toggleFs() : win.quit() }
        }
      }
    }
  }
  property Item maxBtn: null
  // #150: files still being made (Compress or convert): ask first; quitting stops them (their windows then close too)
  property bool quitting: false
  property var quitAsk: null   // (the question, while it shows)
  function showJob(d) { return d.downloads ? downloadDialog(d.url) : convertDialog(d.it); }
  function convertBusy() { return convertJobs.filter(d => d.conv.busy); }
  function askQuit(then) {
    const busy = convertBusy();
    if (!busy.length) return then();
    quitAsk = dialog("dialogs/Ask.qml", { title: "Quit Vela Player?", okLabel: "Quit",
                                text: busy.length === 1 ? qsTr("%1 is still being made. Quitting stops it.").arg(busy[0].fileName)
                                                        : qsTr("%1 files are still being made. Quitting stops them.").arg(busy.length) },
           v => { quitAsk = null; if (v) { busy.forEach(d => d.conv.cancel()); then(); } });
  }
  function quit() { askQuit(() => { quitting = true; pb.savePos(); Qt.quit(); }); }
  function sideToggle() {
    if (focusVideo) { sideOverride = true; return; }   // (#91: only in the player: the library keeps a hidden sidebar hidden)
    if (sideOverride && inPlayer) { sideOverride = false; return; }          // hide it again (#8)
    if (Settings.values.navExpanded) return Settings.set("navExpanded", false);
    sideHidden = !sideHidden;
  }

  Rectangle {   // the start screen
    id: splash
    anchors.fill: parent; z: 200
    color: Theme.bg
    opacity: win.booting ? 1 : 0; visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 350; easing.type: Easing.OutCubic } }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }   // (nothing behind it takes a tap meanwhile)
    Image {
      id: splashLogo
      anchors.centerIn: parent; anchors.verticalCenterOffset: -16
      width: 96; height: 96; sourceSize: Qt.size(288, 288); source: Theme.mobile ? Theme.logo : Theme.accentLogo   // (a phone: carries on from the system's orange splash screen)
      scale: win.booting ? 1 : 1.08
      Behavior on scale { NumberAnimation { duration: 350; easing.type: Easing.OutCubic } }
    }
    T { anchors { horizontalCenter: parent.horizontalCenter; top: splashLogo.bottom; topMargin: 18 } text: "Vela Player"; px: 18; color: Theme.text; font.weight: Font.Light }
    Rectangle {   // a thin bar that runs while it loads
      anchors { horizontalCenter: parent.horizontalCenter; top: splashLogo.bottom; topMargin: 58 }
      width: 120; height: 3; radius: 2; color: Theme.track; clip: true
      Rectangle {
        width: 40; height: 3; radius: 2; color: Theme.accent
        NumberAnimation on x { from: -40; to: 120; duration: 1100; loops: Animation.Infinite; running: splash.visible; easing.type: Easing.InOutQuad }
      }
    }
  }

  // ---------- body ----------
  Item {
    id: body
    anchors { left: parent.left; right: parent.right; top: win.fsMode || win.hideUi ? parent.top : titlebar.bottom
              bottom: win.fsMode || win.hideUi || win.phone ? parent.bottom : controls.top }
    readonly property bool bare: win.fsMode || win.hideUi || win.focusVideo

    Rail {
      id: rail
      ctl: win
      visible: !body.bare && !win.compact
      anchors { left: parent.left; top: parent.top; bottom: parent.bottom; topMargin: expanded ? 6 : 0; bottomMargin: expanded ? 6 : 0 }
    }
    Rail {   // a phone: the views in a bar at the bottom (not while playing)
      id: bottomRail
      ctl: win
      horizontal: true
      bottomInset: win.safeBottom
      visible: !body.bare && win.compact && !win.inPlayer
      anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
    }
    SidePanel {
      id: side
      ctl: win
      width: body.bare || (win.sideHidden && !(win.sideOverride && win.inPlayer)) || win.compact || Settings.values.navExpanded || (nav.view === "tv" && !win.inPlayer && nav.sideMode !== "queue") ? 0 : 250   // (#165: the TV channels have their own column)
      Behavior on width { NumberAnimation { duration: 200 } }
      visible: width > 0
      anchors { left: rail.visible ? rail.right : parent.left; top: parent.top; bottom: parent.bottom }
    }

    PhoneMiniBar {   // a phone: what plays, above the tabs
      id: phoneMini
      ctl: win
      visible: win.phone && !win.inPlayer && !!win.current && !body.bare
      anchors { left: parent.left; right: parent.right; bottom: bottomRail.top; margins: 8 }
      z: 5
    }
    Rectangle {   // main area: library or player
      id: main
      anchors { left: side.visible ? side.right : rail.visible ? rail.right : parent.left; right: parent.right; top: parent.top
                bottom: phoneMini.visible ? phoneMini.top : bottomRail.visible ? bottomRail.top : parent.bottom
                bottomMargin: phoneMini.visible ? 8 : 0 }
      color: Theme.panel

      Browser { id: browser; ctl: win; anchors.fill: parent; visible: !win.inPlayer && nav.view !== "tv" }
      Loader {   // #165: made when it is first opened (reading a big channel list takes a moment)
        id: channels
        anchors.fill: parent; visible: !win.inPlayer && nav.view === "tv"
        property bool wanted: false
        onVisibleChanged: if (visible) wanted = true
        Component.onCompleted: if (visible) wanted = true
        active: wanted
        sourceComponent: ChannelsView { ctl: win }
      }
      PlayerView { id: playerView; ctl: win; anchors.fill: parent; visible: win.inPlayer
                   anchors.rightMargin: queuePanel.open && !win.fsMode && Settings.values.queueBeside ? queuePanel.width + 24 : 0 }   // (#110: the queue lies over the video as in the design, or stands next to it)
      PhoneControls { id: phoneControls; ctl: win; anchors.fill: parent; visible: win.phone && win.inPlayer; z: 3 }
      StatsPanel { id: statsPanel; ctl: win; visible: win.statsOn && win.inPlayer && !!win.current; x: 16; y: 16; z: 4 }   // #171
      MiniPlayer {
        id: mini
        ctl: win
        visible: !win.inPlayer && !!win.current && Settings.values.miniPlayer !== false && !win.phone
        anchors { right: parent.right; bottom: parent.bottom; margins: 16 }
        z: 4
      }

      PixelCat {   // on a holiday: dressed up in the corner of the library while nothing plays; a click opens the player's screen with it
        id: holidayCat
        visible: Holidays.key !== "" && !win.inPlayer && !win.current && !body.bare && win.selectedItems.length === 0 && main.width > 240
        width: win.phone ? 46 : 56
        anchors { right: parent.right; bottom: parent.bottom; rightMargin: 26; bottomMargin: 10 }
        z: 3
        bubble: Holidays.countdown || ""
        Accessible.role: Accessible.Button; Accessible.name: Holidays.greeting
        MouseArea { id: hca; anchors.fill: parent; anchors.topMargin: -20; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: win.showPlayer() }
        Tip { text: Holidays.greeting; show: hca.containsMouse }
      }

      UpdateBanner {
        id: updateBanner
        anchors { right: parent.right; bottom: parent.bottom; margins: 16 }
        z: 8
      }
      QuickPanel {
        id: quick
        ctl: win
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; margins: 12; bottomMargin: win.fsMode ? controls.height + 12 : 12 }   // (#168: full screen: above the bar that slides in)
        z: 7
      }
      QueuePanel {   // #110
        id: queuePanel
        ctl: win
        open: win.queueShown && win.inPlayer && !win.compact && !win.hideUi && !quick.open && !!win.current && (!win.fsMode || win.fsBottom || queueHover.hovered)
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; margins: 12; bottomMargin: win.fsMode ? controls.height + 12 : 12 }
        z: 6
        HoverHandler { id: queueHover }
      }

      Rectangle {   // #osd
        id: osdBox
        anchors.horizontalCenter: parent.horizontalCenter; y: 16
        width: osdText.implicitWidth + 28; height: osdText.implicitHeight + 12; radius: 20; color: "#cc000000"
        opacity: 0; visible: opacity > 0; z: 6
        Behavior on opacity { NumberAnimation { duration: 250 } }
        T { id: osdText; anchors.centerIn: parent; color: "#ffffff" }
        Timer { id: osdTimer; interval: 1500; onTriggered: osdBox.opacity = 0 }
      }
      Rectangle {   // #172: "Moved to the Recycle Bin" with Undo; goes after 10 s
        id: trashBar
        readonly property var t: pb.trashed
        anchors.horizontalCenter: parent.horizontalCenter; y: 16
        width: trashRow.implicitWidth + 24; height: 44; radius: 22; color: "#e6000000"
        visible: !!t; z: 7
        onTChanged: if (t) trashT.restart()
        Timer { id: trashT; interval: 10000; onTriggered: pb.trashed = null }
        Row {
          id: trashRow
          anchors.centerIn: parent; spacing: 10
          T { anchors.verticalCenter: parent.verticalCenter; color: "#ffffff"; width: Math.min(implicitWidth, 420); elide: Text.ElideMiddle
              text: trashBar.t ? qsTr("%1 moved to the %2").arg(trashBar.t.name).arg(pb.trashName) : "" }
          Button { anchors.verticalCenter: parent.verticalCenter; compact: true; kind: "primary"; text: qsTr("Undo"); onClicked: pb.undoTrash() }
          IconButton { anchors.verticalCenter: parent.verticalCenter; name: "x"; tip: qsTr("Close"); onClicked: pb.trashed = null }
        }
      }
      Rectangle {   // #79: "Continue from 12:34?" when Resume is set to Ask (like VLC's own bar); goes after 10 s
        id: resumeBar
        readonly property real at: pb.resumeOffer
        anchors.horizontalCenter: parent.horizontalCenter; y: 16
        width: resumeRow.implicitWidth + 24; height: 44; radius: 22; color: "#e6000000"
        visible: at > 0 && win.inPlayer; z: 6
        onAtChanged: if (at > 0) resumeT.restart()
        Timer { id: resumeT; interval: 10000; onTriggered: pb.resumeOffer = 0 }
        Row {
          id: resumeRow
          anchors.centerIn: parent; spacing: 10
          T { anchors.verticalCenter: parent.verticalCenter; color: "#ffffff"; text: qsTr("Continue from %1?").arg(Lib.shortFmt(resumeBar.at)) }
          Button { anchors.verticalCenter: parent.verticalCenter; compact: true; kind: "primary"; text: qsTr("Resume"); onClicked: pb.acceptResume() }
          IconButton { anchors.verticalCenter: parent.verticalCenter; name: "x"; tip: qsTr("Close"); onClicked: pb.resumeOffer = 0 }
        }
      }
    }
  }

  // ---------- menus of the player (design: right-click menu.png) and of the title bar ----------
  function playerMenu() {
    const it = current, rate = +player.rate.toFixed(2), repeatNames = { off: qsTr("Off"), one: qsTr("Current"), all: qsTr("All") };
    const ab = pb.ab;
    return [
      { label: player.playing ? qsTr("Pause") : qsTr("Play"), icon: player.playing ? "pause" : "play", accent: true, kbd: "Space", action: () => pb.togglePlay() },
      { label: qsTr("Stop"), icon: "stop", accent: true, kbd: "S", action: () => pb.stop(), disabled: !it },
      { label: qsTr("Previous"), icon: "prev", accent: true, kbd: "P", action: () => pb.prev(), disabled: !it },
      { label: qsTr("Next"), icon: "next", accent: true, kbd: "N", action: () => pb.step(1), disabled: !it },
      { label: player.recording ? qsTr("Stop recording") : qsTr("Record"), icon: "record", accent: true, kbd: "R", action: () => en.toggleRecord(), disabled: !it },
      it && it.channel ? { label: Channels.isFavourite(it.src) ? qsTr("Remove from favorites") : qsTr("Add to favorites"), icon: "star", action: () => Channels.toggleFavourite(it) } : null,
      { label: hideUi ? qsTr("Show interface") : qsTr("Hide interface"), icon: "hide", kbd: "Ctrl + \\", action: toggleHideUi },
      { sep: true },
      { label: qsTr("Playback"), icon: "playback", sub: () => [{ header: qsTr("Speed") }].concat(
          [0.25, 0.5, 0.75, 1, 1.25, 1.5, 2, 3].map(r => ({ label: r + "×", checked: rate === r, action: () => pb.setSpeed(r) })), [
          { sep: true },
          { label: qsTr("Repeat: %1").arg(repeatNames[Settings.values.repeat || "off"]), icon: "repeat", action: () => { const n = { off: "one", one: "all", all: "off" }[Settings.values.repeat || "off"]; Settings.set("repeat", n); osd(qsTr("Repeat: %1").arg(repeatNames[n])); } },
          { label: qsTr("Shuffle"), icon: "shuffle", checked: !!Settings.values.shuffle, action: () => Settings.set("shuffle", !Settings.values.shuffle) },
          { label: qsTr("Autoplay next"), checked: !!Settings.values.autoNext, action: () => Settings.set("autoNext", !Settings.values.autoNext) },
          { sep: true },
          { label: qsTr("%1 s forward").arg(Settings.values.jump), kbd: "→", action: () => pb.seekTo(pb.curTime() + Settings.values.jump) },
          { label: qsTr("%1 s back").arg(Settings.values.jump), kbd: "←", action: () => pb.seekTo(pb.curTime() - Settings.values.jump) },
          { sep: true },
          { label: qsTr("Add bookmark"), icon: "bookmark", kbd: "Ctrl + B", action: () => pb.addBookmark(), disabled: !it },
          { label: qsTr("Chapters and bookmarks…"), kbd: "Ctrl + Shift + B", action: () => bookmarksPanel(), disabled: !it },
          { sep: true }, { header: qsTr("A-B repeat") },
          { label: ab.a !== null ? qsTr("Set point A (%1)").arg(pb.fmt(ab.a)) : qsTr("Set point A"), kbd: "A", action: () => pb.abSet("a"), disabled: !it },
          { label: ab.b !== null ? qsTr("Set point B (%1)").arg(pb.fmt(ab.b)) : qsTr("Set point B"), action: () => pb.abSet("b"), disabled: !it },
          { label: qsTr("A-B repeat off"), action: () => pb.abClear(), disabled: ab.a === null },
          { label: qsTr("Next chapter / bookmark"), kbd: "Shift + N", action: () => pb.jumpMark(1), disabled: !it || !pb.markTimes().length },
          { label: qsTr("Previous chapter / bookmark"), kbd: "Shift + P", action: () => pb.jumpMark(-1), disabled: !it || !pb.markTimes().length }
        ], player.isDvd ? [{ sep: true }, { header: qsTr("DVD") }, { label: qsTr("DVD menu"), kbd: "Shift + M", action: () => en.showDvdMenu() }].concat(
          player.titles().map((x, i) => i && !x.menu ? { label: qsTr("Title %1").arg(i) + (x.duration ? "  ·  " + Lib.shortFmt(x.duration / 1000) : ""), checked: player.title === i, action: () => player.setTitle(i) } : null)) : []) },
      { label: qsTr("Video"), icon: "video", sub: () => [
          { label: qsTr("Fullscreen"), icon: "fullscreen", kbd: "F", action: toggleFs },
          { label: qsTr("Sound only"), checked: !!Settings.values.audioOnly, action: () => Settings.set("audioOnly", !Settings.values.audioOnly) },   // #126
          { label: qsTr("Snapshot"), icon: "camera", kbd: "Shift + S", action: () => pb.snapshot(), disabled: !it },
          { label: qsTr("Picture-in-picture"), icon: "pip", action: togglePip, disabled: !it },
          { label: qsTr("Original size (1:1)"), action: () => originalSize(), disabled: !it || !playerView.showVideo || Theme.mobile },   // #99
          { label: qsTr("Sharp upscaling"), checked: playerView.upscale, action: () => { if (!Store.pro) return pro("video"); Settings.set("vf.upscale", !Settings.values.vf.upscale); }, disabled: !it || !playerView.showVideo },
          { label: qsTr("360° video"), checked: playerView.on360, action: () => { if (!Store.pro) return pro("video"); playerView.force360 = !playerView.on360; playerView.reset360(); }, disabled: !it || !playerView.showVideo },
          { label: qsTr("Reset 360° view"), action: () => playerView.reset360(), disabled: !playerView.on360 },
          { sep: true }, { header: qsTr("Aspect ratio") }
        ].concat([["", "Default"], ["fill", "Fill"], ["stretch", "Stretch"]].map(([v, l]) => ({ label: qsTr(l), checked: (Settings.values.aspect || "") === v, action: () => Settings.set("aspect", v) })), [
          { sep: true },
          { label: qsTr("Rotate 90°"), icon: "rotate", action: () => Settings.set("vf.rotate", ((Settings.values.vf.rotate || 0) + 90) % 360) },
          { label: qsTr("Mirror"), checked: !!Settings.values.vf.mirror, action: () => Settings.set("vf.mirror", !Settings.values.vf.mirror) },
          { label: qsTr("Video filters…"), icon: "settings", action: () => quick.toggle("video") }]) },
      { label: qsTr("Audio"), icon: "audio", sub: () => [{ header: qsTr("Audio track") }].concat(
          // (#146: the language first, from FFmpeg's look at the file when there is one, else libVLC's name)
          pb.webSounds.length > 1 ? pb.webSounds.map((s, k) => ({ label: System.trackLabel("", s.lang) + (s.original ? " (" + qsTr("original") + ")" : ""), checked: !!s.current, action: () => pb.pickSound(k) })) :   // (#163: YouTube's dubs)
          player.audioTracks().filter(t => t.id >= 0).map((t, i, all) => { const a = (pb.info || {}).audio || [];
            return { label: a.length === all.length && a[i] ? System.trackLabel(a[i].label, a[i].lang) : System.vlcTrackLabel(t.name), checked: player.audioTrack() === t.id, action: () => player.setAudioTrack(t.id) }; }), [
          { sep: true },
          { label: player.muted ? qsTr("Unmute") : qsTr("Mute"), icon: player.muted ? "volume" : "mute", kbd: "M", action: () => pb.toggleMute() },
          { label: qsTr("Equalizer"), checked: !!Settings.values.eqOn, action: () => Settings.set("eqOn", !Settings.values.eqOn) },
          { label: qsTr("Audio effects…"), icon: "settings", action: () => quick.toggle("audio") }]) },
      { label: qsTr("Subtitle"), icon: "subtitle", sub: subtitleMenu },
      { label: qsTr("More settings"), icon: "settings", sub: () => [
          { label: qsTr("Quick settings"), icon: "settings", action: () => quick.toggle() },
          { label: qsTr("Global settings…"), icon: "general", kbd: "Ctrl + P", action: () => openSettings() },
          { label: qsTr("Media information"), icon: "info", kbd: "Ctrl + I", action: () => mediaInfo(), disabled: !it },
          { label: qsTr("Statistics"), icon: "info", checked: statsOn, action: () => statsOn = !statsOn, disabled: !it },   // #171
          { label: qsTr("Move to the trash after playing"), checked: !!Settings.values.trashAfter, action: () => Settings.set("trashAfter", !Settings.values.trashAfter) },   // #172
          { label: qsTr("Keyboard shortcuts"), icon: "keyboard", kbd: "F1", action: shortcuts }].concat() },
      { label: qsTr("Playlist"), icon: "playlist", sub: () => [
          { label: qsTr("Show queue"), icon: "queue", kbd: "Q", action: toggleQueue },
          { label: qsTr("Add current to playlist…"), icon: "plus", action: () => addToPlaylist([current.src]), disabled: !it },
          { label: qsTr("New playlist…"), icon: "playlist", action: () => doAct("newpl") },
          { sep: true }].concat(library.playlists.map((p, i) => ({ label: p.name, icon: "playlist", action: () => navigate({ view: "playlists", pl: i }) }))) },
      { label: qsTr("Open media"), icon: "open", sub: openMediaItems },
      { sep: true },
      { label: qsTr("Quit"), icon: "quit", kbd: "Ctrl + Q", action: quit }
    ];
  }
  function bookmarksPanel() { if (current) dialog("dialogs/Bookmarks.qml", { pb: pb }); else osd(qsTr("Nothing is playing")); }   // #120
  function mediaInfo() { if (current) dialog("dialogs/MediaInfo.qml", { it: library.item(current.src) }); else osd(qsTr("Nothing is playing")); }
  function titleMenu(x, y) {
    return menu(openMediaItems().concat([{ sep: true },
      { label: qsTr("New playlist…"), icon: "playlist", action: () => doAct("newpl") },
      { label: qsTr("Add current to playlist…"), icon: "plus", action: () => addToPlaylist([current.src]), disabled: !current },
      { sep: true },
      { label: qsTr("Snapshot"), icon: "camera", kbd: "Shift + S", action: () => pb.snapshot(), disabled: !current },
      { label: player.recording ? qsTr("Stop recording") : qsTr("Record"), icon: "record", kbd: "R", action: () => en.toggleRecord(), disabled: !current },
      { label: qsTr("Picture-in-picture"), icon: "pip", action: togglePip, disabled: !current },
      { label: qsTr("Media information"), icon: "info", kbd: "Ctrl + I", action: mediaInfo, disabled: !current },
      { label: qsTr("Statistics"), icon: "info", checked: statsOn, action: () => statsOn = !statsOn, disabled: !current },   // #171
      { label: qsTr("Compress or convert…"), icon: "download", action: () => convertDialog(current), disabled: !current || current.remote },   // #150
      { label: qsTr("Move to the %1").arg(pb.trashName), icon: "trash", danger: true, action: () => pb.trashCurrent(), disabled: !current || !pb.canTrash(current.src) },   // #172
      { sep: true },
      { label: qsTr("Settings…"), icon: "settings", kbd: "Ctrl + P", action: () => openSettings() },
      { label: qsTr("Keyboard shortcuts"), icon: "keyboard", kbd: "F1", action: shortcuts },
      { sep: true },
      { label: qsTr("What's new"), icon: "file", action: () => dialog("dialogs/WhatsNew.qml", { since: "" }) },
      { label: qsTr("About Vela Player %1").arg(System.version), icon: "info", action: () => openSettings("about") },
      { sep: true },
      { label: qsTr("Quit"), icon: "quit", kbd: "Ctrl + Q", action: quit }]), x, y);
  }

  // ---------- control bar (52px); in fullscreen it slides in at the bottom edge ----------
  ControlBar {
    id: controls
    ctl: win
    bottomLeftRadius: win.corner; bottomRightRadius: win.corner
    visible: !win.hideUi && !win.phone   // (a phone: the mini player bar, and the player's own controls)
    anchors { left: parent.left; right: parent.right }
    y: win.fsMode ? (win.fsBottom ? win.height - height : win.height) : win.height - height - win.safeBottom
    opacity: win.fsMode && !win.fsBottom ? 0 : 1
    Behavior on y { enabled: win.fsMode && win.fsSlide; NumberAnimation { duration: 200 } }
    Behavior on opacity { enabled: win.fsMode && win.fsSlide; NumberAnimation { duration: 200 } }
    z: 30
  }

  // In fullscreen the top bar and the controls stay hidden; they slide in while the mouse is near the top or bottom
  // edge. The cursor hides after a moment without movement while a video plays (Settings → Interface).
  // a click outside the quick settings closes them (the click still does what it does)
  PointHandler {
    acceptedButtons: Qt.AllButtons
    onActiveChanged: if (active && quick.open) {
      const p = quick.mapFromItem(null, point.position.x, point.position.y);
      const onBar = point.position.y > win.height - controls.height && point.position.x > win.width - 200;   // its own buttons
      if (!(p.x >= 0 && p.y >= 0 && p.x <= quick.width && p.y <= quick.height) && !onBar && win.dialogs === 0) quick.open = false;
    }
  }
  HoverHandler {
    id: hover
    // #60: Qt Quick repeats the hover with every video frame while the mouse stands still: only real moves count
    property point last: Qt.point(-1, -1)
    onPointChanged: {
      const pos = point.position;
      if (Math.abs(pos.x - last.x) < 1 && Math.abs(pos.y - last.y) < 1) return;
      last = Qt.point(pos.x, pos.y);
      // (#168: while the window grows to the screen, a mouse that stands still seems to move along the edges)
      if (win.fsMode && !win.fsSlide) return;
      const y = pos.y;
      win.fsTop = win.fsMode && y <= 60 && win.dialogs === 0;
      win.fsBottom = win.fsMode && y >= win.height - 90;
      win.cursorHidden = false; hideCursorT.restart();
    }
    onHoveredChanged: if (!hovered && !(last.y >= 0 && (last.y <= 60 || last.y >= win.height - 90))) { win.fsTop = false; win.fsBottom = false; }
  }
  Timer { id: hideCursorT; interval: (Settings.values.hideCursorDelay || 2.5) * 1000
          onTriggered: win.cursorHidden = win.fsMode && Settings.values.hideCursor !== false && player.playing && !win.fsTop && !win.fsBottom && win.dialogs === 0 }
  // #168: the bars slide only once the window fills the screen: before, they slid from where they were in the window, across the picture
  property bool fsSlide: false
  Timer { id: fsSlideT; interval: win.mac ? 1100 : 400; onTriggered: win.fsSlide = win.fsMode }
  onFsModeChanged: { fsSlide = false; fsSlideT.restart(); fsTop = fsBottom = false; cursorHidden = false; if (fsMode) hideCursorT.restart(); }
  // #60: Settings, dialogs and menus take the mouse moves, so the cursor stays visible while one is open
  onDialogsChanged: { if (dialogs > 0) cursorHidden = false; else if (fsMode) hideCursorT.restart(); }
  readonly property int scrollSpeed: Number(Settings.values.scrollSpeed) || 150   // #109
  onScrollSpeedChanged: System.setScrollSpeed(scrollSpeed)
  onCursorHiddenChanged: System.hideCursor(cursorHidden)   // #60: at once, without waiting for the mouse to move
  // #61: while something plays the computer stays awake; with a video the screen stays on too
  readonly property int awake: player.playing ? (current && current.type === "audio" ? 1 : 2) : 0
  onAwakeChanged: System.keepAwake(awake)

  // drop files and folders anywhere to add them (#drop)
  DropArea {
    id: dropArea
    anchors.fill: parent
    keys: ["text/uri-list"]
    enabled: win.dialogs === 0
    onDropped: d => {
      if (!d.hasUrls) return;
      d.accept(Qt.CopyAction);
      const all = library.expandMedia(d.urls.map(u => library.toLocal(u)));
      // only subtitle or lyrics files: for what plays
      if (all.length && all.every(p => /\.(srt|vtt|ass|ssa|sub|lrc)$/i.test(p))) { if (win.current) all.forEach(f => sb.addFile(f, true)); else win.osd(qsTr("Play a video first")); return; }
      win.queueList = null; win.addSources(all, true);
    }
  }
  Rectangle {
    anchors.fill: parent; visible: dropArea.containsDrag; z: 50
    color: Theme.accentSoft; border.width: 3; border.color: Theme.accent
    T { anchors.centerIn: parent; text: qsTr("Drop to add"); px: 20; color: Theme.text }
  }

  // window edges: resize like a normal window (the frame is our own)
  Repeater {
    model: win.fullscreen || win.maximized ? [] : [[Qt.LeftEdge, 0, 0, 5, -1], [Qt.RightEdge, -5, 0, 5, -1], [Qt.BottomEdge, 0, -5, -1, 5], [Qt.TopEdge, 0, 0, -1, 4],
      [Qt.TopEdge | Qt.LeftEdge, 0, 0, 12, 12], [Qt.TopEdge | Qt.RightEdge, -12, 0, 12, 12],
      [Qt.BottomEdge | Qt.LeftEdge, 0, -12, 12, 12], [Qt.BottomEdge | Qt.RightEdge, -12, -12, 12, 12]]
    MouseArea {
      required property var modelData
      z: 40
      x: modelData[1] < 0 ? win.width + modelData[1] : modelData[1]; y: modelData[2] < 0 ? win.height + modelData[2] : modelData[2]
      width: modelData[3] < 0 ? win.width : modelData[3]; height: modelData[4] < 0 ? win.height : modelData[4]
      readonly property int e: modelData[0]
      cursorShape: e === (Qt.TopEdge | Qt.LeftEdge) || e === (Qt.BottomEdge | Qt.RightEdge) ? Qt.SizeFDiagCursor
                 : e === (Qt.TopEdge | Qt.RightEdge) || e === (Qt.BottomEdge | Qt.LeftEdge) ? Qt.SizeBDiagCursor
                 : e === Qt.LeftEdge || e === Qt.RightEdge ? Qt.SizeHorCursor : Qt.SizeVerCursor
      readonly property bool own: Qt.platform.os === "linux"
      property point g0
      property rect r0
      onPressed: m => { if (!own) return win.startSystemResize(e); g0 = mapToGlobal(m.x, m.y); r0 = Qt.rect(win.x, win.y, win.width, win.height); }
      onPositionChanged: m => {
        if (!own || !pressed) return;
        const p = mapToGlobal(m.x, m.y), dx = p.x - g0.x, dy = p.y - g0.y;
        let w = e & Qt.RightEdge ? r0.width + dx : e & Qt.LeftEdge ? r0.width - dx : r0.width;
        let h = e & Qt.BottomEdge ? r0.height + dy : e & Qt.TopEdge ? r0.height - dy : r0.height;
        const s = win.lockedSize(e, Math.max(360, w), Math.max(240, h));
        w = Math.max(360, s.width); h = Math.max(240, s.height);
        win.fitting = true;
        win.x = e & Qt.LeftEdge ? r0.x + r0.width - w : r0.x; win.y = e & Qt.TopEdge ? r0.y + r0.height - h : r0.y;
        win.width = w; win.height = h;
        win.fitting = false;
      }
    }
  }

  // ---------- keyboard (app.js keydown): the library's keys, Ctrl shortcuts, then the player's actions ----------
  KeyFilter {
    id: keys
    enabled: win.active
    handler: (name, repeat, code) => {
      if (win.dialogs > 0) return false;                       // dialogs and menus have their own keys
      const browsing = !win.inPlayer;
      if (browsing && name === "Ctrl+a") { win.selectAll(); return true; }
      if (browsing && win.selectedItems.length) {
        if (name === "Escape") { win.clearSelection(); return true; }
        if (name === "Delete") { const a = win.selActions(win.selectedItems); a[a.length - 1].action(); return true; }
      }
      const custom = name.startsWith("Ctrl+") && pb.keyMap[name];
      if (custom) { pb.runAction(custom); return true; }
      if (name.startsWith("Ctrl+")) {
        const k = name.slice(5), views = ["home", "videos", "music", "network", "playlists", "recent"];
        if (/^[1-6]$/.test(k)) { win.showView(views[+k - 1]); return true; }
        const map = { o: () => win.doAct("files"), f: () => win.doAct("folder"), n: () => win.doAct("url"), i: win.mediaInfo,
                      p: () => win.openSettings(), q: win.quit, "\\": win.toggleHideUi };
        if (map[k.toLowerCase()]) { map[k.toLowerCase()](); return true; }
        return false;
      }
      if (name === "F11") { win.toggleFs(); return true; }
      if (name === "F1") { win.shortcuts(); return true; }
      if (name === "Escape" && quick.open) { quick.open = false; return true; }
      if (win.inPlayer && !name.includes("+") && en.dvdKey(name)) return true;   // the DVD menu's buttons
      if (pb.key(name, repeat, code)) return true;
      if (name === "Escape") {
        if (win.hideUi) win.toggleHideUi();
        else if (win.fullscreen) win.toggleFs();
        else if (win.inPlayer) win.showBrowser();
        return true;
      }
      return false;
    }
    onReleased: code => pb.keyUp(code)
  }
  onActiveChanged: if (!active) pb.fastEnd()
  onClosing: close => { if (!quitting && convertBusy().length) { close.accepted = false; return win.quit(); } quitting = true; pb.savePos(); }

  // testing: frames drawn while a video plays, then a screenshot (VLCR_SHOT)
  property int swaps: 0
  property int f0: 0
  onFrameSwapped: swaps++
  Timer { running: shotPath !== "" && autoPlay !== ""; interval: 4000; onTriggered: { win.swaps = 0; win.f0 = player.framesShown; } }
  Timer { running: shotPath !== "" && autoPlay !== ""; interval: 7000
          onTriggered: player.log("decoded " + ((player.framesShown - win.f0) / 3).toFixed(1) + " fps, drawn " + (win.swaps / 3).toFixed(1) + " fps") }
  // testing: the screenshot (and quit) at VLCR_SHOT_MS, but never before the last test step has run (on a slow build
  // server the steps can take longer than planned)
  property bool stepsDone: !openAtStart
  property bool shotDue: false
  onStepsDoneChanged: if (stepsDone && shotDue) timerAt(300, takeShot)
  Timer { running: shotPath !== ""; interval: shotMs; onTriggered: { if (win.stepsDone) win.takeShot(); else win.shotDue = true; } }
  function takeShot() {   // (once)
          if (shotTaken) return; shotTaken = true;
          player.log("hit test over the maximise button: " + (maxBtn ? frame.hitTestAt(Math.round((maxBtn.mapToItem(null, 22, 18).x) * Screen.devicePixelRatio), Math.round(18 * Screen.devicePixelRatio)) : -1));
                         player.log("items " + library.items.length + ", busy " + library.busy + ", view " + nav.view + ", cards " + pg.cards.length +
                                    ", player " + (current ? current.name : "-") + " t=" + (player.time / 1000).toFixed(1) + " rate=" + player.rate + " vol=" + player.volume + " size=" + player.videoSize.width + "x" + player.videoSize.height + " subs=" + sb.tracks.length + "/" + sb.active + " cues=" + (sb.cues ? sb.cues.length : -1) + " now=" + JSON.stringify(sb.now));
                         frame.grab(shotPath); win.quit();   // like Ctrl+Q: the position is kept
  }
  property bool shotTaken: false
}
