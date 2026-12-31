// Holidays: which one it is today (by this computer's clock only), and the pixel drawings for it: what the cat wears
// (PixelCat.qml) and what is on the empty player screen (HolidayStage.qml). Settings → Interface turns it off.
pragma Singleton
import QtQuick
import VLCR

QtObject {
  id: root
  property real shift: 0                    // testing: how far another date is from now (ms)
  property date now: new Date()
  function tick() { now = new Date(Date.now() + shift); }
  function testDate(s) { shift = new Date(s).getTime() - Date.now(); tick(); }
  Component.onCompleted: { const t = System.testDate(); if (t) testDate(t); }
  readonly property bool enabled: Settings.values.holidays !== false
  // a look at the clock twice a minute; every fifth of a second for the last two minutes of the year
  readonly property bool eve: now.getMonth() === 11 && now.getDate() === 31
  readonly property bool close: eve && now.getHours() === 23 && now.getMinutes() >= 58
  property Timer clock: Timer { interval: root.close ? 200 : 30000; repeat: true; running: root.enabled; onTriggered: root.tick() }

  // Easter Sunday (the Gregorian calendar; Meeus/Jones/Butcher)
  function easter(y) {
    const a = y % 19, b = Math.floor(y / 100), c = y % 100, d = Math.floor(b / 4), e = b % 4, f = Math.floor((b + 8) / 25), g = Math.floor((b - f + 1) / 3),
          h = (19 * a + b - d - g + 15) % 30, i = Math.floor(c / 4), k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7, m = Math.floor((a + 11 * h + 22 * l) / 451);
    return new Date(y, Math.floor((h + l - 7 * m + 114) / 31) - 1, (h + l - 7 * m + 114) % 31 + 1);
  }
  function at(d, dutch) {
    const m = d.getMonth() + 1, n = d.getDate(), y = d.getFullYear();
    if ((m === 12 && n === 31) || (m === 1 && n === 1)) return "newyear";
    if (m === 2 && n === 14) return "valentine";
    const e = easter(y), e2 = new Date(y, e.getMonth(), e.getDate() + 1);   // (Easter Monday)
    if ([e, e2].some(x => x.getMonth() + 1 === m && x.getDate() === n)) return "easter";
    if (dutch && m === 4 && n === (new Date(y, 3, 27).getDay() === 0 ? 26 : 27)) return "kingsday";   // (not on a Sunday)
    if (m === 10 && n >= 25) return "halloween";
    if (dutch && m === 12 && n === 5) return "sinterklaas";
    if (m === 12 && n >= 18 && n <= 26) return "christmas";
    return "";
  }
  readonly property string key: enabled ? at(now, I18n.language === "nl") : ""
  // the last minute of the year: 60 … 1 (0: not now)
  readonly property int countdown: key === "newyear" && close && now.getMinutes() === 59 ? 60 - now.getSeconds() : 0
  readonly property string greeting: ({
    newyear: eve ? qsTr("Almost the new year!") : qsTr("Happy New Year!"), valentine: qsTr("Happy Valentine's Day!"), easter: qsTr("Happy Easter!"),
    kingsday: qsTr("Happy King's Day!"), halloween: qsTr("Happy Halloween!"), sinterklaas: qsTr("Happy Sinterklaas!"), christmas: qsTr("Merry Christmas!") })[key] || ""

  // ---------- pixel drawings: a letter is a colour, a dot is nothing ----------
  readonly property var colors: ({ K: "#111111", W: "#ffffff", w: "#cfd8e6", R: "#d8332f", r: "#a01f22", G: "#3fa34d", g: "#2b7a3a", Y: "#ffd23f", y: "#d9a514", O: "#ff8a1f", o: "#d96a08",
                                   B: "#2f6fd6", C: "#38c6d9", M: "#e84a9c", P: "#f6b8c4", V: "#6b4bb0", v: "#4a3185", N: "#9a5f2e", n: "#6f4220" })
  readonly property var hats: ({   // x, y: where on the cat (18 × 17 pixels); above it is less than 0
    newyear: { x: 5, y: -6, rows: ["..YY..", "..YY..", "..MM..", "..CC..", ".CCCC.", ".MMMM.", "MMMMMM", "YYYYYY", "CCCCCC"] },
    valentine: { x: 5, y: 9, rows: ["RR...RR", "RRRrRRR", "RR...RR"] },
    easter: { x: 4, y: -7, rows: [".WW..WW.", "WWW..WWW", "WPW..WPW", "WPW..WPW", "WPW..WPW", "WPW..WPW", "WPW..WPW", "WPW..WPW", "WWW..WWW", "PPPPPPPP", "MPMPMPMP"] },
    kingsday: { x: 4, y: -2, rows: ["O..OO..O", "OO.OO.OO", "OOOOOOOO", "ORoWWoBO", "oooooooo"] },
    halloween: { x: 1, y: -6, rows: ["........VV....", ".......VV.....", "......VVV.....", "......VVVV....", ".....VVVVV....", ".....VVVVVV...", "....VVVVVVV...", "....OOOYYOO...", "VVVVVVVVVVVVVV", ".vvvvvvvvvvvv."] },
    sinterklaas: { x: 4, y: -6, rows: ["...RR...", "..RYYR..", ".RRYYRR.", ".RRYYRR.", "RYYYYYYR", "RYYYYYYR", "RRRYYRRR", "RRRYYRRR", "YYYYYYYY", "yyyyyyyy"] },
    christmas: { x: 3, y: -4, rows: [".....RRRR...", "...RRRRRRR..", "..RRRRRRRRR.", "..RRRRRRRrRR", ".RRRRRRR.WWW", ".RRRRRRRRWWW", "WWWWWWWWWwWw", "wWwwWwwWww.."] }
  })
  readonly property var art: ({
    heart: [".RR.RR.", "RPRRRRR", "RRRRRRR", ".RRRRR.", "..RRR..", "...R..."],
    egg1: ["..MM..", ".MMMM.", ".YYYY.", "MMMMMM", "MYMYMY", ".MMMM."], egg2: ["..CC..", ".CCCC.", "WCWCWC", "CCCCCC", "WCWCWC", ".CCCC."], egg3: ["..GG..", ".GGGG.", ".GYGG.", "GGGGYG", "GYGGGG", ".GGGG."],
    egg4: ["..OO..", ".OOOO.", ".WWWW.", "OOOOOO", "WWWWWW", ".OOOO."], grass: ["G..G.G", "GG.GGG", "gGgGgG"],
    eggTop: ["..CC..", ".CCCC.", "WCWCWC", "C.CC.C"], eggLow: [".C..C.", "WCWCWC", ".CCCC."], chick: [".YYYY.", "YKYYKY", "YYOOYY", "YYYYYY", ".YYYY."],
    bat1: ["V..K.K..V", "VVVVVVVVV", ".V.VVV.V.", "....V...."], bat2: ["...K.K...", ".VVVVVVV.", "VV.VVV.VV", "V...V...V"],
    pumpkin: [".....GG.....", "..OOOGGOOO..", ".OOoOOOOoOO.", "OOYYOOOOYYOO", "OOYYYOOYYYOO", "OOOOOYYOOOOO", "OYOOOOOOOOYO", "OYYYOYYOYYYO", ".OOYYYYYYOO.", "..OOOOOOOO.."],
    pumpkin0: [".....GG.....", "..OOOGGOOO..", ".OOoOOOOoOO.", "OOKKOOOOKKOO", "OOKKKOOKKKOO", "OOOOOKKOOOOO", "OKOOOOOOOOKO", "OKKKOKKOKKKO", ".OOKKKKKKOO.", "..OOOOOOOO.."],
    nut: [".NN.", "NNNn", "NNnn", ".nn."], gift: ["..YY.YY..", "...YYY...", "RRRRYRRRR", "RRRRYRRRR", "YYYYYYYYY", "RRRRYRRRR", "RRRRYRRRR"], gift2: ["..WW.WW..", "...WWW...", "BBBBWBBBB", "BBBBWBBBB", "WWWWWWWWW", "BBBBWBBBB", "BBBBWBBBB"],
    tree: [".....YY.....", "....YYYY....", ".....GG.....", "....GGGG....", "...GRGGGG...", "..GGGGGYGG..", "....GGGG....", "...GGGGRG...", "..GYGGGGGG..", ".GGGGGRGGGG.", "...GGGGGG...", "..GGRGGGYG..", ".GGGGGGGGGG.", "GGYGGGRGGGGG", ".....NN.....", ".....nn....."],
    ball: [".WW.", "WWWw", "WWww", ".ww."]
  })
  property var made: ({})
  function picture(name, rows) {
    if (made[name]) return made[name];
    let r = "";
    rows.forEach((row, y) => [...row].forEach((c, x) => { if (colors[c]) r += '<rect x="' + x + '" y="' + y + '" width="1.02" height="1.02" fill="' + colors[c] + '"/>'; }));
    return made[name] = "data:image/svg+xml;utf8," + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ' + rows[0].length + " " + rows.length + '" shape-rendering="crispEdges">' + r + "</svg>");
  }
}
