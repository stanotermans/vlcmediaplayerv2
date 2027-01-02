#include <QImage>
#include <QColor>
#include "library.h"
#include <QPointer>
#include <QGuiApplication>
#include "system.h"
#include <QCollator>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QProcess>
#include <QThread>
#include <atomic>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QRunnable>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

// the same lists as v2.x (main.js MEDIA_EXT / NOT_MEDIA, app.js AUDIO_RE / SUB_RE / PLAYLIST_RE / DVD_RE)
static const QRegularExpression MEDIA_EXT(R"(\.(mp4|m4v|mkv|webm|mov|qt|avi|wmv|asf|flv|f4v|mpg|mpeg|m2v|m2p|ts|m2ts|mts|tod|mod|3gp|3g2|ogv|ogm|vob|divx|xvid|mxf|nut|rm|rmvb|dv|amv|y4m|ivf|evo|wtv|tgv|bik|bk2|smk|roq|vqa|thp|mve|xmv|iso|mp3|mp2|mpa|m4a|m4b|aac|flac|wav|w64|ogg|oga|opus|spx|wma|ac3|dts|mka|ape|aiff?|wv|tta|mpc|tak|shn|amr|au|snd|caf|dsf|dff|ra|voc|mid|midi|kar|rmi)$)", QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression NOT_MEDIA(R"(\.d\.[cm]?ts$|[\\/]node_modules[\\/]|\.(spec|test|config|module|service|component|types?)\.ts$)", QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression AUDIO_RE(R"(\.(mp3|mp2|mpa|m4a|m4b|aac|flac|wav|w64|ogg|oga|opus|spx|wma|ac3|dts|mka|ape|aiff?|wv|tta|mpc|tak|shn|amr|au|snd|caf|dsf|dff|ra|voc|mid|midi|kar|rmi|smf)$)", QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression SUB_RE(R"(\.(srt|vtt|ass|ssa|sub|lrc)$)", QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression PLAYLIST_RE(R"(\.(m3u8?|xspf|pls)$)", QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression MIDI_RE(R"(\.(mid|midi|kar|rmi|smf)$)", QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression URL_RE(R"(^[a-z][a-z0-9+.-]*://)", QRegularExpression::CaseInsensitiveOption);

static QString ffmpeg() {
  if (qEnvironmentVariableIsSet("VLCR_FFMPEG")) return qEnvironmentVariable("VLCR_FFMPEG");
#ifdef Q_OS_WIN
  const QString own = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
#elif defined(Q_OS_ANDROID)
  const QString own = QCoreApplication::applicationDirPath() + "/libffmpeg.so";   // (lib/<abi>/ of the APK: unpacked as a program)
#else
  const QString own = QCoreApplication::applicationDirPath() + "/ffmpeg";
#endif
  return QFileInfo::exists(own) ? own : QStringLiteral("ffmpeg");
}
static bool isRemote(const QString &s) { return URL_RE.match(s).hasMatch(); }
static QString baseName(const QString &s) {
  QString b = s.section(QRegularExpression("[\\\\/]"), -1).section('?', 0, 0);
  if (isRemote(s)) b = QUrl::fromPercentEncoding(b.toUtf8());
  return b.isEmpty() ? s : b;
}

// "My DVD" for …/My DVD/VIDEO_TS/VIDEO_TS.IFO, the file name for everything else
// #153: a title instead of a release file name. The extension, website names, [group] and (1080p) tags go; dots and
// underscores become spaces; an episode becomes "Show S01E02 Title"; anything else ends before
// the first release tag (1080p, WEB-DL, x265 …), the year kept as "(2023)". When nothing is left, the file name stays.
static std::atomic<bool> g_cleanNames{ true };
bool Library::cleanNames() const { return g_cleanNames; }
QString Library::cleanTitle(const QString &fileName) {
  QString t = QFileInfo(fileName).completeBaseName();
  if (t.isEmpty()) return fileName;
  static const QRegularExpression brackets(R"(\[[^\]]*\]|\{[^}]*\}|\((?:[^)]*(?:\d{3,4}p|x26[45]|hevc|web|blu|hdr|aac|10bit)[^)]*)\))", QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression site(R"((?:www\.)?[a-z0-9-]{2,}\.(?:com|net|org|tv|tw|ag|in|io|me|cc|to|ws|xyz|site|online|lol|vip|club|info|biz|co|ru|uk|nl|cx|mx|pw|top|win)(?![a-z]))", QRegularExpression::CaseInsensitiveOption);
  t.remove(brackets); t.remove(site);
  t.replace(QRegularExpression(R"([._]+)"), " ");
  static const QRegularExpression tag(R"(\b(?:\d{3,4}p|4k|uhd|web[- ]?dl|webrip|web|bluray|blu[- ]?ray|brrip|bdrip|hdrip|dvdrip|hdtv|remux|x26[45]|h ?26[45]|hevc|avc|aac\d?|ac3|eac3|ddp?\d?|dts(?:-hd)?|atmos|truehd|10 ?bit|8 ?bit|hdr10\+?|hdr|dv|sdr|proper|repack|extended|unrated|imax|nf|amzn|dsnp|hmax|atvp|multi|dual|subbed|dubbed|esub)\b)", QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression ep(R"(\b[Ss](\d{1,2})[ ]?[Ee](\d{1,3})\b|\b(\d{1,2})x(\d{2,3})\b)");
  const auto e = ep.match(t);
  if (e.hasMatch()) {
    const QString code = e.captured(1).isEmpty() ? QString("S%1E%2").arg(e.captured(3).toInt(), 2, 10, QChar('0')).arg(e.captured(4).toInt(), 2, 10, QChar('0'))
                                                 : QString("S%1E%2").arg(e.captured(1).toInt(), 2, 10, QChar('0')).arg(e.captured(2).toInt(), 2, 10, QChar('0'));
    QString rest = t.mid(e.capturedEnd());
    const auto r = tag.match(rest); if (r.hasMatch()) rest = rest.left(r.capturedStart());
    rest = rest.simplified(); while (rest.startsWith('-') || rest.startsWith(' ')) rest = rest.mid(1).trimmed();
    while (rest.endsWith('-')) rest.chop(1);
    // the show's name before it ("Show Name - ", "Show Name (2019) ")
    QString show = t.left(e.capturedStart()).simplified();
    while (show.endsWith('-') || show.endsWith(' ')) show.chop(1);
    while (show.startsWith('-') || show.startsWith(' ')) show = show.mid(1);
    return (show + " " + code + " " + rest.trimmed()).trimmed();
  }
  const auto r = tag.match(t); if (r.hasMatch() && r.capturedStart() > 0) t = t.left(r.capturedStart());
  t = t.simplified();
  static const QRegularExpression year(R"(^(.+?)[ (\[]*((?:19|20)\d{2})[ )\]]*$)");
  const auto y = year.match(t);
  if (y.hasMatch() && !y.captured(1).trimmed().isEmpty()) t = y.captured(1).trimmed() + " (" + y.captured(2) + ")";
  while (t.endsWith('-') || t.endsWith(' ')) t.chop(1);
  while (t.startsWith('-') || t.startsWith(' ')) t = t.mid(1);
  return t.trimmed().isEmpty() ? QFileInfo(fileName).completeBaseName() : t.trimmed();
}
QString Library::itemName(const QString &src) {
  static const QRegularExpression ifo(R"([\\/]VIDEO_TS[\\/]VIDEO_TS\.IFO$)", QRegularExpression::CaseInsensitiveOption);
  if (ifo.match(src).hasMatch()) { const QStringList p = src.split(QRegularExpression("[\\\\/]")); return p.size() >= 3 ? p[p.size() - 3] : QStringLiteral("DVD"); }
  return g_cleanNames && !isRemote(src) && !src.startsWith("dvd", Qt::CaseInsensitive) ? cleanTitle(baseName(src)) : baseName(src);
}
void Library::setCleanNames(bool on) {
  if (on == g_cleanNames) return;
  g_cleanNames = on;
  for (int i = 0; i < m_items.size(); ++i) { QVariantMap it = m_items[i].toMap(); const QString src = it["src"].toString(); it["name"] = m_names.value(src, itemName(src)); m_items[i] = it; }
  emit optionsChanged(); changed();
}

// ---------- reading a file: `ffmpeg -i` (main.js probe) and a 320px JPEG (main.js thumbnail) ----------
// #154: HDR from FFmpeg's description of the video stream ("yuv420p10le(tv, bt2020nc/bt2020/smpte2084)"): "pq" (HDR10,
// Dolby Vision's base layer), "hlg", or "" (not HDR)
static QString hdrOf(const QString &videoDesc) {
  if (videoDesc.contains("smpte2084")) return QStringLiteral("pq");
  if (videoDesc.contains("arib-std-b67")) return QStringLiteral("hlg");
  return {};
}
static std::atomic<bool> g_quitting{ false };   // the app closes: running FFmpeg reads stop at once

class ProbeJob : public QRunnable {
public:
  ProbeJob(Library *lib, QString src, bool thumbs, QString thumbDir) : lib(lib), src(std::move(src)), thumbs(thumbs), thumbDir(std::move(thumbDir)) { setAutoDelete(false); }   // (deleted in Library::probed)
  Library *lib; QString src; bool thumbs; QString thumbDir;
  QString pre; bool hasPre = false;        // what FFmpeg said about this file when it was read together with others (BatchJob)
  std::atomic<bool> claimed{ false };      // run once: by its batch, or on its own when it has to hurry
  static QByteArray run(const QStringList &args, int ms, QByteArray *err = nullptr) {
    QProcess p; p.start(ffmpeg(), args);
    if (!p.waitForStarted(5000)) return {};
    QElapsedTimer t; t.start();
    while (!p.waitForFinished(100))
      if (g_quitting || t.elapsed() > ms || p.state() == QProcess::NotRunning) { if (p.state() != QProcess::NotRunning) { p.kill(); p.waitForFinished(1000); } break; }
    if (g_quitting) return {};
    if (err) *err = p.readAllStandardError();
    return p.readAllStandardOutput();
  }
  static QVariantMap parse(const QString &txt) {
    static const QRegularExpression head(R"(Input #0, (.+?), from )");
    const auto h = head.match(txt);
    if (!h.hasMatch()) return {};
    QVariantMap info; info["format"] = h.captured(1);
    static const QRegularExpression dur(R"(Duration: (\d+):(\d+):([\d.]+))");
    const auto d = dur.match(txt);
    info["duration"] = d.hasMatch() ? d.captured(1).toInt() * 3600 + d.captured(2).toInt() * 60 + d.captured(3).toDouble() : 0.0;
    static const QRegularExpression stream(R"(^\s*Stream #(\d+):\d+(?:\[[^\]]*\])?(?:\(([^)]*)\))?: (Video|Audio|Subtitle|Data|Attachment): ([^\s,]+)(.*)$)");
    static const QRegularExpression tag(R"(^\s{4}(album|artist|album_artist)\s*:\s*(.+)$)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression title(R"(^\s+title\s*:\s*(.+)$)");
    static const QRegularExpression chap(R"(^\s*Chapter #\d+:\d+: start (-?[\d.]+), end (-?[\d.]+))");
    QVariantList audio, subs; QList<QVariantMap> chapters; QVariantMap tags; bool inStreams = false, cover = false; QVariantMap *cur = nullptr;
    QList<QVariantMap> streams;
    for (const QString &line : txt.split(QRegularExpression("\r?\n"))) {
      const auto t = tag.match(line);
      if (!inStreams && t.hasMatch() && !tags.contains(t.captured(1).toLower())) tags[t.captured(1).toLower()] = t.captured(2).trimmed();
      const auto m = stream.match(line);
      if (m.hasMatch()) {
        inStreams = true;
        if (m.captured(1) != "0") { cur = nullptr; continue; }
        const QString lang = m.captured(2) == "und" ? QString() : m.captured(2);
        streams.append({ { "type", m.captured(3).toLower() }, { "codec", m.captured(4).toLower() }, { "rest", m.captured(5) }, { "lang", lang }, { "title", QString() } });
        cur = &streams.last(); continue;
      }
      const auto c = chap.match(line);
      if (c.hasMatch()) { chapters.append(QVariantMap{ { "start", qMax(0.0, c.captured(1).toDouble()) }, { "end", c.captured(2).toDouble() }, { "title", QString() } }); cur = &chapters.last(); continue; }   // its title follows
      if (QRegularExpression(R"(^\s*(Input|Output) #)").match(line).hasMatch()) { cur = nullptr; continue; }
      const auto ti = title.match(line);
      if (ti.hasMatch() && cur && cur->value("title").toString().isEmpty()) (*cur)["title"] = ti.captured(1).trimmed();
    }
    QVariantMap video;
    for (const QVariantMap &s : streams) {
      const QString type = s["type"].toString(), rest = s["rest"].toString();
      const bool pic = rest.contains("attached pic");
      if (type == "video" && pic) cover = true;
      if (type == "video" && !pic && video.isEmpty()) video = s;
      const QString label = !s["title"].toString().isEmpty() ? s["title"].toString() : s["lang"].toString();
      if (type == "audio") {
        static const QRegularExpression ch(R"(Hz, ([^,]+))");
        static const QHash<QString, int> CH = { { "mono", 1 }, { "stereo", 2 }, { "2.1", 3 }, { "3.0", 3 }, { "quad", 4 }, { "4.0", 4 }, { "4.1", 5 }, { "5.0", 5 }, { "5.1", 6 }, { "6.0", 6 }, { "6.1", 7 }, { "7.0", 7 }, { "7.1", 8 } };
        const auto cm = ch.match(rest); const QString k = cm.hasMatch() ? cm.captured(1).remove(QRegularExpression(R"(\(.*\))")).trimmed() : QString();
        audio.append(QVariantMap{ { "i", audio.size() }, { "codec", s["codec"] }, { "label", label.isEmpty() ? QString("Track %1").arg(audio.size() + 1) : label }, { "lang", s["lang"] }, { "ch", CH.value(k, k.toInt()) } });
      } else if (type == "subtitle")
        subs.append(QVariantMap{ { "i", subs.size() }, { "codec", s["codec"] }, { "label", label.isEmpty() ? QString("Subtitle %1").arg(subs.size() + 1) : label }, { "lang", s["lang"] } });
    }
    info["vcodec"] = video.isEmpty() ? QVariant() : video["codec"];
    static const QRegularExpression size(R"((\d{2,5})x(\d{2,5}))");
    const auto sz = size.match(video.value("rest").toString());
    info["width"] = sz.hasMatch() ? sz.captured(1).toInt() : 0; info["height"] = sz.hasMatch() ? sz.captured(2).toInt() : 0;
    info["hdr"] = hdrOf(video.value("rest").toString());   // #154
    info["audio"] = audio; info["subs"] = subs; info["cover"] = cover;
    info["album"] = tags.value("album"); info["artist"] = tags.contains("artist") ? tags["artist"] : tags.value("album_artist");
    if (chapters.size() > 1) { QVariantList l; for (const QVariantMap &c : chapters) l << c; info["chapters"] = l; }
    return info;
  }
  void run() override {
    QVariantMap info;
    if (MIDI_RE.match(src).hasMatch()) info = { { "format", "midi" }, { "duration", 0.0 }, { "audio", QVariantList{ QVariantMap{ { "label", "MIDI" }, { "codec", "midi" } } } } };
    else {
      if (hasPre) info = parse(pre);
      if (info.isEmpty()) {
        QByteArray err;
        const QStringList net = isRemote(src) ? QStringList{ "-rw_timeout", "15000000" } : QStringList();
        run(QStringList{ "-hide_banner", "-nostdin" } + net + QStringList{ "-i", src }, isRemote(src) ? 20000 : 15000, &err);
        info = parse(QString::fromUtf8(err));
      }
    }
    if (!info.isEmpty() && thumbs && (!info["vcodec"].isNull() || info["cover"].toBool())) {
      // cached per file and modification time, like v2.x
      QString key = src; const QFileInfo fi(src); if (fi.exists()) key += QString::number(fi.lastModified().toMSecsSinceEpoch());
      key += "/3";   // (3.2.2: music covers in their own size, videos' own pictures: made again once)
      const QString base = thumbDir + "/" + QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Md5).toHex();
      QString file = QFileInfo::exists(base + ".png") ? base + ".png" : base + ".jpg";
      if (!QFileInfo::exists(file) && info["vcodec"].isNull()) {
        // #83: a music file's cover as it is in the file (JPEG or PNG, its own size, not re-encoded): sharp on big screens
        const QByteArray img = run(QStringList{ "-hide_banner", "-loglevel", "error", "-nostdin", "-i", src, "-map", "0:v:0",
                                                "-frames:v", "1", "-c:v", "copy", "-f", "image2pipe", "pipe:1" }, 20000);
        if (img.size() > 64) { file = img.startsWith(QByteArray::fromHex("89504e47")) ? base + ".png" : base + ".jpg"; QFile f(file); if (f.open(QIODevice::WriteOnly)) f.write(img); }
      }
      if (!QFileInfo::exists(file)) {
        // at <= 0: the cover art of a music file (seeking drops the attached picture)
        const double dur = info["duration"].toDouble(), at = info["vcodec"].isNull() ? 0 : qMin(dur * 0.2, 120.0);
        // #94: a video's own picture ("V": not an attached cover/thumbnail); #83: music covers kept large enough for
        // the player (up to 1000 px), video thumbnails small
        QStringList in = at > 0 ? QStringList{ "-ss", QString::number(at, 'f', 2), "-i", src, "-map", "0:V:0?" } : QStringList{ "-i", src, "-map", "0:v:0" };
        const QString scale = at > 0 ? "scale='min(320,iw)':-2" : "scale='min(1000,iw)':-2";
        const QByteArray jpg = run(QStringList{ "-hide_banner", "-loglevel", "error", "-nostdin" } + in +
          QStringList{ "-frames:v", "1", "-vf", scale, "-f", "image2pipe", "-c:v", "mjpeg", "-q:v", at > 0 ? "5" : "3", "pipe:1" }, 20000);
        if (!jpg.isEmpty()) { QFile f(file); if (f.open(QIODevice::WriteOnly)) f.write(jpg); }
      }
      if (QFileInfo(file).size() > 0) info["thumb"] = QUrl::fromLocalFile(file).toString();
    }
    QMetaObject::invokeMethod(lib, [lib = lib, src = src, info, job = this]() { lib->probed(src, info, job); }, Qt::QueuedConnection);
  }
};

// Many files at once (a folder scan): one FFmpeg start reads a group of them (`ffmpeg -i a -i b …` describes every
// input). Starting a program per file was what a big library waited for: 10 000 files took minutes. FFmpeg stops at
// the first input it cannot open; that file and the ones after it are then read on their own, as before.
class BatchJob : public QRunnable {
public:
  QList<ProbeJob *> jobs;
  void run() override {
    QStringList args{ "-hide_banner", "-nostdin" };
    for (ProbeJob *j : jobs) args << "-i" << j->src;
    QByteArray err;
    ProbeJob::run(args, 15000 + 2000 * int(jobs.size()), &err);
    const QString txt = QString::fromUtf8(err);
    static const QRegularExpression head(R"(^Input #(\d+), )", QRegularExpression::MultilineOption);
    static const QRegularExpression stream(R"(^(\s*Stream )#\d+:)", QRegularExpression::MultilineOption);
    QHash<int, QString> said;
    QList<QPair<int, qsizetype>> starts;
    for (auto it = head.globalMatch(txt); it.hasNext();) { const auto m = it.next(); starts.append({ m.captured(1).toInt(), m.capturedStart() }); }
    for (int i = 0; i < starts.size(); i++) {
      QString block = txt.mid(starts[i].second, (i + 1 < starts.size() ? starts[i + 1].second : txt.size()) - starts[i].second);
      block.replace(0, block.indexOf(','), "Input #0");   // as if it was read alone
      block.replace(stream, "\\1#0:");
      said[starts[i].first] = block;
    }
    for (int i = 0; i < jobs.size(); i++) {
      ProbeJob *j = jobs[i];
      if (g_quitting) return;
      if (j->claimed.exchange(true)) { delete j; continue; }   // it had to hurry: a job of its own reads it (Library::hurry); this one is ours to drop
      if (said.contains(i)) { j->pre = said[i]; j->hasPre = true; }
      j->run();
    }
  }
};

Library::Library(QObject *parent) : QObject(parent) {
  m_groupTimer.setSingleShot(true); m_groupTimer.setInterval(0);
  connect(&m_groupTimer, &QTimer::timeout, this, &Library::startGroups);
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
  m_pool.setMaxThreadCount(2);                     // a phone: two files at a time, like v2.x
#else
  m_pool.setMaxThreadCount(qBound(2, QThread::idealThreadCount() / 2, 6));   // a big library took minutes with two
#endif
  m_notify.setSingleShot(true); m_notify.setInterval(250);
  connect(&m_notify, &QTimer::timeout, this, &Library::itemsChanged);
  m_saveTimer.setSingleShot(true); m_saveTimer.setInterval(400);
  connect(&m_saveTimer, &QTimer::timeout, this, &Library::save);
}
Library::~Library() { g_quitting = true; m_pool.clear(); m_pool.waitForDone(5000); if (m_saveTimer.isActive()) save(); }

QString Library::dataDir() const {
  const QString d = qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
  QDir().mkpath(d); return d;
}
// While files are still being read, QML hears about a big library less often: every notification hands it the whole
// list again, and with 10 000 files four of those a second kept a core busy for the whole scan.
void Library::changed() {
  if (!m_notify.isActive()) m_notify.start(m_busy > 0 ? qBound(250, int(m_items.size()) / 4, 3000) : 250);
  if (!m_loading) m_saveTimer.start();
}

// ---------- persistence: library.json ----------
QString Library::cacheKey(const QString &src) {
  const QFileInfo fi(src);
  // ("v3": 3.2.2 made covers anew, #83 #94)
  return fi.isFile() ? "v3:" + QString::number(fi.size()) + ":" + QString::number(fi.lastModified().toMSecsSinceEpoch()) : QString();
}
void Library::load() {
  { QFile c(dataDir() + "/probe-cache.json");
    if (c.open(QIODevice::ReadOnly)) { const QJsonObject o = QJsonDocument::fromJson(c.readAll()).object();
      for (auto it = o.begin(); it != o.end(); ++it) m_probeCache[it.key()] = it.value().toObject().toVariantMap(); } }
  QFile f(dataDir() + "/library.json");
  if (!f.open(QIODevice::ReadOnly)) {   // first start: v2.x's two example playlists
    m_playlists = { QVariantMap{ { "name", "Cool Songs" }, { "srcs", QStringList() }, { "cover", QString() } },
                    QVariantMap{ { "name", "Anime to Watch" }, { "srcs", QStringList() }, { "cover", QString() } } };
    emit playlistsChanged(); System::mark("library read"); return;
  }
  const QByteArray raw = f.readAll(); f.close();
  const QJsonObject o = QJsonDocument::fromJson(raw).object();
  m_store.loaded(raw, o);
  m_playlists = o["playlists"].toArray().toVariantList();
  m_recent = o["recent"].toVariant().toStringList();
  for (const auto &w : o["watched"].toArray()) m_watched[w.toString()] = true;
  m_positions = o["positions"].toObject().toVariantMap();
  m_bookmarks = o["bookmarks"].toObject().toVariantMap();
  m_names = o["names"].toObject().toVariantMap();
  m_loading = true;
  for (const auto &e : o["library"].toArray()) { const QJsonObject it = e.toObject(); bool n; addOne(it["src"].toString(), true, (qint64)it["added"].toDouble(), &n); }
  m_loading = false;
  emit playlistsChanged(); emit recentChanged(); emit watchedChanged(); emit positionsChanged(); emit bookmarksChanged(); changed();
  System::mark("library read");   // #131
}
void Library::save() {
  QJsonArray lib;
  if (m_remember) for (const QVariant &v : m_items) { const QVariantMap it = v.toMap(); if (it["manual"].toBool()) lib.append(QJsonObject{ { "src", it["src"].toString() }, { "added", it["added"].toDouble() } }); }
  QJsonObject o;
  o["library"] = lib;
  o["playlists"] = QJsonArray::fromVariantList(m_playlists);
  o["recent"] = m_remember ? QJsonArray::fromStringList(m_recent.mid(0, 50)) : QJsonArray();
  o["watched"] = m_remember ? QJsonArray::fromStringList(m_watched.keys()) : QJsonArray();
  o["positions"] = QJsonObject::fromVariantMap(m_positions);
  o["bookmarks"] = QJsonObject::fromVariantMap(m_bookmarks);
  o["names"] = QJsonObject::fromVariantMap(m_names);
  const bool others = m_store.write(dataDir() + "/library.json", o, QJsonDocument::Compact);
  QJsonObject cache;   // only the files that are still in the library
  for (auto it = m_probeCache.cbegin(); it != m_probeCache.cend(); ++it) if (m_index.contains(it.key())) cache[it.key()] = QJsonObject::fromVariantMap(it.value());
  if (others) {   // #176: what another window read of its own files stays too
    QFile r(dataDir() + "/probe-cache.json");
    if (r.open(QIODevice::ReadOnly)) { const QJsonObject d = QJsonDocument::fromJson(r.readAll()).object(); for (auto it = d.begin(); it != d.end(); ++it) if (!cache.contains(it.key())) cache[it.key()] = it.value(); }
  }
  QSaveFile c(dataDir() + "/probe-cache.json");
  if (c.open(QIODevice::WriteOnly)) { c.write(QJsonDocument(cache).toJson(QJsonDocument::Compact)); c.commit(); }
}

// ---------- adding media ----------
QStringList Library::expand(const QStringList &paths, int depth) const {
  QStringList out;
  QCollator col; col.setNumericMode(true); col.setCaseSensitivity(Qt::CaseInsensitive);
  for (const QString &p : paths) {
    const QFileInfo fi(p);
    if (!fi.exists()) continue;
    if (fi.isDir()) {
      // a DVD folder: one item instead of loose VOB files
      const bool isTs = fi.fileName().compare("VIDEO_TS", Qt::CaseInsensitive) == 0;
      for (const QString &n : { QStringLiteral("VIDEO_TS.IFO"), QStringLiteral("video_ts.ifo") }) {
        const QString ifo = isTs ? QDir(p).filePath(n) : QDir(p).filePath("VIDEO_TS/" + n);
        if (QFileInfo::exists(ifo)) { out << QDir::toNativeSeparators(ifo); goto next; }
      }
      if (depth < 6) {
        QStringList entries = QDir(p).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
        std::sort(entries.begin(), entries.end(), [&](const QString &a, const QString &b) { return col.compare(a, b) < 0; });
        entries.removeIf([](const QString &e) { return e.startsWith(".vela-download-"); });   // #183: a download that is not finished
        for (QString &e : entries) e = QDir::toNativeSeparators(QDir(p).filePath(e));
        out << expand(entries, depth + 1);
      }
    } else if (fi.isFile() && !NOT_MEDIA.match(p).hasMatch() && (MEDIA_EXT.match(p).hasMatch() || depth == 0)) out << QDir::toNativeSeparators(fi.absoluteFilePath());   // depth 0 = opened/dropped by you
    next:;
  }
  return out;
}

// .m3u/.m3u8 (one entry per line), .pls (FileN=…) and .xspf (<location>…</location>); relative entries against the
// playlist's folder, missing local files skipped. A .m3u8 with #EXT-X-… tags is an HLS stream: { hls: true }.
QVariantMap Library::readPlaylist(const QString &file) const {
  QFile f(file);
  if (f.size() > (5 << 20) || !f.open(QIODevice::ReadOnly)) return {};
  const QByteArray raw = f.readAll();
  QString text = QString::fromUtf8(raw); if (text.startsWith(QChar(0xFEFF))) text.remove(0, 1);
  if (text.contains(QChar(0xFFFD))) text = QString::fromLatin1(raw);   // (#106: an old .m3u in Latin-1 / Windows-1252)
  const QFileInfo fi(file); const QString ext = fi.suffix().toLower();
  if (ext.startsWith("m3u") && QRegularExpression("#EXT-X-(TARGETDURATION|STREAM-INF|MEDIA-SEQUENCE)").match(text).hasMatch()) return { { "hls", true } };
  auto xml = [](QString s) { return s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&amp;", "&"); };
  QStringList entries; QString name;
  if (ext == "xspf") {
    const auto t = QRegularExpression(R"(<playlist[\s\S]*?<title>([\s\S]*?)</title>[\s\S]*?<trackList)", QRegularExpression::CaseInsensitiveOption).match(text);
    if (t.hasMatch()) name = xml(t.captured(1)).trimmed();
    auto it = QRegularExpression(R"(<location>([\s\S]*?)</location>)", QRegularExpression::CaseInsensitiveOption).globalMatch(text);
    while (it.hasNext()) entries << xml(it.next().captured(1)).trimmed();
  } else if (ext == "pls") {
    auto it = QRegularExpression(R"(^\s*File\d+\s*=\s*(.+?)\s*$)", QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption).globalMatch(text);
    while (it.hasNext()) entries << it.next().captured(1);
  } else {
    const auto pl = QRegularExpression(R"(^#PLAYLIST:\s*(.+)$)", QRegularExpression::MultilineOption).match(text);
    if (pl.hasMatch()) name = pl.captured(1).trimmed();
    for (const QString &l : text.split(QRegularExpression("\r?\n"))) if (!l.trimmed().isEmpty() && !l.trimmed().startsWith('#')) entries << l.trimmed();
  }
  QStringList srcs;
  for (const QString &e : entries) {
    QString p = e;
    if (p.startsWith("file:", Qt::CaseInsensitive)) p = QUrl(p).toLocalFile();
    else if (isRemote(p)) { if (!srcs.contains(p)) srcs << p; continue; }
    else p = QDir(fi.absolutePath()).absoluteFilePath(QString(p).replace('\\', '/'));
    if (QFileInfo::exists(p)) for (const QString &x : expand({ p })) if (MEDIA_EXT.match(x).hasMatch() && !srcs.contains(x)) srcs << x;
  }
  return { { "name", name.isEmpty() ? fi.completeBaseName() : name }, { "srcs", srcs } };
}

void Library::addOne(const QString &src, bool manual, qint64 added, bool *isNew) {
  *isNew = false;
  const int i = indexOf(src);
  if (i >= 0) {
    // opened yourself while it was found in a media folder: kept when the folder goes
    if (manual) { QVariantMap it = m_items[i].toMap(); if (!it["manual"].toBool()) {
      bool inFolder = false; for (const QString &f : m_folders) if (src.startsWith(QDir::toNativeSeparators(QDir::cleanPath(f)) + QDir::separator(), Qt::CaseInsensitive)) inFolder = true;
      if (!inFolder) { it["manual"] = true; m_items[i] = it; } } }
    return;
  }
  const bool remote = isRemote(src);
  // #174: a file in a media folder is as new as it is there. (It got the time of this start, each start: all the same, so
  // "Recently added" showed the first ones by name)
  if (!manual && !added && !remote) {
    const QFileInfo fi(src); QDateTime t = fi.birthTime(); if (!t.isValid()) t = fi.lastModified();
    if (t.isValid()) added = qMin(t.toMSecsSinceEpoch(), QDateTime::currentMSecsSinceEpoch());
  }
  m_items << QVariantMap{ { "src", src }, { "name", m_names.value(src, itemName(src)).toString() }, { "remote", remote }, { "type", AUDIO_RE.match(src).hasMatch() ? "audio" : "video" },
                          { "thumb", QString() }, { "duration", 0.0 }, { "added", (double)(added ? added : m_batch ? m_batch : QDateTime::currentMSecsSinceEpoch()) }, { "manual", manual }, { "ready", false } };
  m_index[src] = m_items.size() - 1;
  *isNew = true;
  probe(src);
}

QStringList Library::addSources(const QStringList &given, bool manual, bool keepLists) {
  // everything added at once gets the same time (like v2.x): "Recently added" then lists it by name
  const qint64 was = m_batch; if (!was) m_batch = QDateTime::currentMSecsSinceEpoch();
  struct Reset { qint64 &b; qint64 v; ~Reset() { b = v; } } reset{ m_batch, was };
  QStringList srcs, out;
  bool lists = false;
  for (QString s : given) {
    if (s.startsWith("file:", Qt::CaseInsensitive)) s = QUrl(s).toLocalFile();
    if (NOT_MEDIA.match(s).hasMatch()) continue;
    if (isRemote(s)) { srcs << s; continue; }
    if (PLAYLIST_RE.match(s).hasMatch() && QFileInfo(s).isFile()) {
      const QVariantMap pl = readPlaylist(s);
      if (pl.isEmpty()) { emit message(tr("Could not read playlist: %1").arg(baseName(s))); continue; }
      if (pl["hls"].toBool()) { srcs << QDir::toNativeSeparators(s); continue; }
      const QStringList entries = pl["srcs"].toStringList();
      if (entries.isEmpty()) { emit message(tr("No playable files in %1").arg(baseName(s))); continue; }
      if (keepLists) {
        bool have = false;
        for (const QVariant &p : m_playlists) if (p.toMap()["name"] == pl["name"] && p.toMap()["srcs"].toStringList() == entries) have = true;
        if (!have) { m_playlists << QVariantMap{ { "name", pl["name"] }, { "srcs", entries }, { "cover", QString() } }; lists = true;
                     emit message(tr("Playlist \"%1\" imported").arg(pl["name"].toString())); }
      }
      srcs << entries; continue;
    }
    srcs << expand({ s });
  }
  int fresh = 0;
  for (const QString &s : srcs) {
    if (SUB_RE.match(s).hasMatch()) continue;   // subtitles: phase 4
    bool n; addOne(s, manual, 0, &n); if (n) fresh++;
    if (!out.contains(s)) out << s;
  }
  if (lists) { emit playlistsChanged(); m_saveTimer.start(); }
  if (fresh || manual) changed();
  return out;
}

void Library::scanFolders(const QStringList &folders) {
  const qint64 was = m_batch; if (!was) m_batch = QDateTime::currentMSecsSinceEpoch();
  struct Reset { qint64 &b; qint64 v; ~Reset() { b = v; } } reset{ m_batch, was };
  m_folders = folders;
  QSet<QString> found;
  for (const QString &f : folders) {
    const QStringList paths = expand({ QDir::toNativeSeparators(f) });
    for (const QString &p : paths) if (!SUB_RE.match(p).hasMatch()) { found.insert(p); bool n; addOne(p, false, 0, &n); }
  }
  // drop folder items whose folder was removed or whose file is gone
  QStringList gone;
  for (const QVariant &v : m_items) { const QVariantMap it = v.toMap(); const QString s = it["src"].toString();
    if (!it["manual"].toBool() && !it["remote"].toBool() && s != m_playing && !found.contains(s)) gone << s; }
  if (!gone.isEmpty()) remove(gone); else changed();
}

void Library::remove(const QStringList &srcs) {
  const QSet<QString> drop(srcs.begin(), srcs.end());
  QVariantList keep;
  for (const QVariant &v : m_items) if (!drop.contains(v.toMap()["src"].toString())) keep << v;
  m_items = keep; m_index.clear();
  for (int i = 0; i < m_items.size(); i++) m_index[m_items[i].toMap()["src"].toString()] = i;
  changed();
}

void Library::probe(const QString &src) {
  const QVariantMap cached = m_probeCache.value(src);
  if (!cached.isEmpty() && !isRemote(src) && cached["key"].toString() == cacheKey(src)) {
    QVariantMap info = cached["info"].toMap();
    const QString thumb = info["thumb"].toString();
    if (thumb.isEmpty() || (m_thumbs && QFileInfo::exists(QUrl(thumb).toLocalFile()))) {
      if (!m_thumbs) info.remove("thumb");
      // read before: filled in at once (a queued call per file made the start of a big library slow)
      const int i = indexOf(src);
      if (i >= 0) {
        QVariantMap it = m_items[i].toMap();
        for (auto k = info.cbegin(); k != info.cend(); ++k) it[k.key()] = k.value();
        it["type"] = info["vcodec"].isNull() ? "audio" : "video";
        it["ready"] = true;
        m_items[i] = it;
        if (!m_notify.isActive()) m_notify.start(250);
      }
      return;
    }
  }
  auto *job = new ProbeJob(this, src, m_thumbs, dataDir() + "/thumbs");
  QDir().mkpath(job->thumbDir);
  m_waiting[src] = job;
  m_busy++; emit busyChanged();
  if (isRemote(src) || MIDI_RE.match(src).hasMatch()) { job->claimed = true; m_pool.start(job); return; }
  m_group << job; m_groupTimer.start();   // (what is added together is read together)
}
void Library::startGroups() {
  QList<ProbeJob *> jobs;
  for (ProbeJob *j : std::as_const(m_group)) if (!j->claimed) jobs << j;
  m_group.clear();
  if (jobs.size() == 1) { jobs[0]->claimed = true; m_pool.start(jobs[0]); return; }
  BatchJob *b = nullptr; qsizetype chars = 0;
  for (ProbeJob *j : std::as_const(jobs)) {
    if (!b || b->jobs.size() >= 24 || chars + j->src.size() > 12000) { if (b) m_pool.start(b); b = new BatchJob; chars = 0; }   // (a command line has its limits)
    b->jobs << j; chars += j->src.size() + 6;
  }
  if (b) m_pool.start(b);
}
// The file you want to play now skips the line (#36: a file opened from Explorer at startup would otherwise wait
// until the whole library has been read).
void Library::hurry(const QString &src) {
  ProbeJob *job = m_waiting.value(src);
  if (!job) return;
  if (m_pool.tryTake(job)) { m_pool.start(job, 10); return; }
  if (m_group.removeOne(job)) { job->claimed = true; m_pool.start(job, 10); return; }   // not in a group yet
  if (job->claimed.exchange(true)) return;   // being read already
  // Waiting in a group: that group keeps (and drops) its job, a new one reads the file now. The old job is never
  // touched from here again: its group may be dropping it at this moment.
  auto *now = new ProbeJob(this, src, m_thumbs, dataDir() + "/thumbs");
  now->claimed = true;
  m_waiting[src] = now;
  m_pool.start(now, 10);
}
void Library::probed(const QString &src, const QVariantMap &info, ProbeJob *job) {
  if (m_waiting.value(src) == job) m_waiting.remove(src);   // (removed and added again meanwhile: the newer job stays)
  m_group.removeOne(job);
  delete job;
  m_busy--; emit busyChanged();
  if (!m_busy) System::mark("library scanned");   // #131
  if (m_busy == 0 && m_notify.isActive() && m_notify.remainingTime() > 250) m_notify.start(250);   // the last file: show it now
  const int i = indexOf(src);
  if (i < 0) return;
  QVariantMap it = m_items[i].toMap();
  if (info.isEmpty()) {
    // FFmpeg could not open it (not media, or an unsupported/encrypted format): out of the library again. Files you
    // opened yourself get a message; files found while scanning a folder disappear quietly. Without FFmpeg at all
    // nothing can be checked: then everything with a media extension stays (libVLC plays it).
    static const bool haveFfmpeg = QFileInfo::exists(ffmpeg()) || !QStandardPaths::findExecutable(ffmpeg()).isEmpty();
    if (!it["remote"].toBool() && haveFfmpeg) {
      if (it["manual"].toBool()) emit message(tr("Cannot play this file: %1").arg(it["name"].toString()));
      if (src != m_playing) { remove({ src }); return; }
    }
    it["ready"] = true; m_items[i] = it; changed(); return;
  }
  for (auto k = info.cbegin(); k != info.cend(); ++k) it[k.key()] = k.value();
  it["type"] = info["vcodec"].isNull() ? "audio" : "video";
  if (!it["remote"].toBool()) { const QString key = cacheKey(src); if (!key.isEmpty() && m_probeCache.value(src)["key"] != key) { m_probeCache[src] = QVariantMap{ { "key", key }, { "info", info } }; m_saveTimer.start(); } }
  it["ready"] = true;
  m_items[i] = it;
  changed();
}

// #154: files read before 3.2.35 don't know HDR yet: when one plays, only its video stream is looked at again
void Library::checkHdr(const QString &src) {
  if (m_hdrAsked.contains(src)) return;
  m_hdrAsked.insert(src);
  QPointer<Library> self(this);
  QThreadPool::globalInstance()->start([self, src]() {
    QByteArray err; ProbeJob::run({ "-hide_banner", "-i", src }, 15000, &err);
    QString desc; for (const QString &l : QString::fromUtf8(err).split(QLatin1Char(10))) if (l.contains("Stream #") && l.contains("Video:") && !l.contains("attached pic")) { desc = l; break; }
    const QString hdr = hdrOf(desc);
    QMetaObject::invokeMethod(qApp, [self, src, hdr]() {
      if (!self) return;
      const int i = self->indexOf(src);
      if (i >= 0) { QVariantMap it = self->m_items[i].toMap(); it["hdr"] = hdr; self->m_items[i] = it; self->changed(); }
      if (self->m_probeCache.contains(src)) { QVariantMap c = self->m_probeCache[src]; QVariantMap info = c["info"].toMap(); info["hdr"] = hdr; c["info"] = info; self->m_probeCache[src] = c; self->m_saveTimer.start(); }
    }, Qt::QueuedConnection);
  });
}

// ---------- watched, positions, recent ----------
void Library::setWatched(const QStringList &srcs, bool on) {
  for (const QString &s : srcs) { if (on) m_watched[s] = true; else m_watched.remove(s); }
  emit watchedChanged(); m_saveTimer.start();
}
void Library::setPosition(const QString &src, double secs) {
  if (secs > 0) m_positions[src] = secs; else m_positions.remove(src);
  emit positionsChanged(); m_saveTimer.start();
}
void Library::setName(const QString &src, const QString &name) {
  if (name.isEmpty() || name == itemName(src)) m_names.remove(src); else m_names[src] = name;
  const int i = indexOf(src);
  if (i >= 0) { QVariantMap it = m_items[i].toMap(); it["name"] = m_names.value(src, itemName(src)); m_items[i] = it; }
}
int Library::removeFromNames(const QStringList &srcs, const QString &text) {
  if (text.isEmpty()) return 0;
  static const QRegularExpression edge(R"(^[\s\-_.,:;|\x{00B7}\x{2013}\x{2014}]+|[\s\-_.,:;|\x{00B7}\x{2013}\x{2014}]+$)");
  int n = 0;
  for (const QString &src : srcs) {
    const int i = indexOf(src); if (i < 0) continue;
    const QString was = m_items[i].toMap()["name"].toString();
    QString now = QString(was).replace(text, " ").simplified().remove(edge);
    if (now.isEmpty() || now == was) continue;
    setName(src, now); n++;
  }
  if (n) { changed(); m_saveTimer.start(); }
  return n;
}
void Library::rename(const QString &src, const QString &name) {
  if (name.trimmed().isEmpty()) return;
  setName(src, name.trimmed()); changed(); m_saveTimer.start();
}
void Library::resetNames(const QStringList &srcs) {
  bool any = false;
  for (const QString &src : srcs) if (m_names.contains(src)) { setName(src, QString()); any = true; }
  if (any) { changed(); m_saveTimer.start(); }
}

// sorted by time, rounded to milliseconds; an empty list removes the file's bookmarks
void Library::setBookmarks(const QString &src, const QVariantList &given) {
  QVariantList list;
  for (const QVariant &v : given) { const QVariantMap b = v.toMap(); const double t = b["t"].toDouble();
    if (t >= 0) list << QVariantMap{ { "t", qRound64(t * 1000) / 1000.0 }, { "name", b["name"].toString().trimmed() } }; }
  std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) { return a.toMap()["t"].toDouble() < b.toMap()["t"].toDouble(); });
  if (list.isEmpty()) m_bookmarks.remove(src); else m_bookmarks[src] = list;
  emit bookmarksChanged(); m_saveTimer.start();
}
void Library::addRecent(const QString &src) {
  m_recent.removeAll(src); m_recent.prepend(src);
  while (m_recent.size() > 50) m_recent.removeLast();
  emit recentChanged(); m_saveTimer.start();
}

// ---------- playlists ----------
static QVariantMap pl(const QVariantList &l, int i) { return i >= 0 && i < l.size() ? l[i].toMap() : QVariantMap(); }
int Library::createPlaylist(const QString &name, const QStringList &srcs, const QString &cover) {
  QStringList unique; for (const QString &s : srcs) if (!unique.contains(s)) unique << s;
  m_playlists << QVariantMap{ { "name", name }, { "srcs", unique }, { "cover", cover } };
  if (!unique.isEmpty()) addSources(unique, true);
  emit playlistsChanged(); m_saveTimer.start();
  emit message(tr("Playlist \"%1\" created").arg(name));
  return m_playlists.size() - 1;
}
void Library::renamePlaylist(int i, const QString &name) { QVariantMap p = pl(m_playlists, i); if (p.isEmpty()) return; p["name"] = name; m_playlists[i] = p; emit playlistsChanged(); m_saveTimer.start(); }
void Library::setPlaylistCover(int i, const QString &cover) { QVariantMap p = pl(m_playlists, i); if (p.isEmpty()) return; p["cover"] = cover; m_playlists[i] = p; emit playlistsChanged(); m_saveTimer.start(); }
void Library::deletePlaylist(int i) { if (i < 0 || i >= m_playlists.size()) return; m_playlists.removeAt(i); emit playlistsChanged(); m_saveTimer.start(); }
void Library::addToPlaylist(int i, const QStringList &srcs) {
  QVariantMap p = pl(m_playlists, i); if (p.isEmpty()) return;
  QStringList l = p["srcs"].toStringList(); for (const QString &s : srcs) if (!l.contains(s)) l << s;
  p["srcs"] = l; m_playlists[i] = p; emit playlistsChanged(); m_saveTimer.start();
  emit message(tr("Added to %1").arg(p["name"].toString()));
}
void Library::removeFromPlaylist(int i, const QStringList &srcs) {
  QVariantMap p = pl(m_playlists, i); if (p.isEmpty()) return;
  QStringList l = p["srcs"].toStringList(); for (const QString &s : srcs) l.removeAll(s);
  p["srcs"] = l; m_playlists[i] = p; emit playlistsChanged(); m_saveTimer.start();
}
// your own playlists: change the order (#50); target "" = to the end
void Library::movePlaylistItem(int i, const QString &src, const QString &target, bool after) {
  QVariantMap p = pl(m_playlists, i); if (p.isEmpty() || src == target) return;
  QStringList l = p["srcs"].toStringList();
  if (!l.removeOne(src)) return;
  int to = target.isEmpty() ? l.size() : l.indexOf(target) + (after ? 1 : 0);
  if (to < 0 || to > l.size()) to = l.size();
  l.insert(to, src);
  p["srcs"] = l; m_playlists[i] = p; emit playlistsChanged(); m_saveTimer.start();
}
// .xspf or .m3u8 for other players (main.js exportPlaylist)
bool Library::exportPlaylist(const QString &name, const QStringList &srcs, const QString &file) {
  const QString path = toLocal(file);
  QString out;
  auto esc = [](QString s) { return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;"); };
  auto loc = [](const QString &s) { return isRemote(s) ? s : QUrl::fromLocalFile(s).toString(QUrl::FullyEncoded); };
  if (path.endsWith(".xspf", Qt::CaseInsensitive)) {
    out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<playlist version=\"1\" xmlns=\"http://xspf.org/ns/0/\">\n  <title>" + esc(name) + "</title>\n  <trackList>\n";
    for (const QString &s : srcs) { const QVariantMap it = item(s);
      out += "    <track><location>" + esc(loc(s)) + "</location><title>" + esc(it.value("name", itemName(s)).toString()) + "</title>" +
             (it.value("duration").toDouble() > 0 ? "<duration>" + QString::number(qRound64(it["duration"].toDouble() * 1000)) + "</duration>" : QString()) + "</track>\n"; }
    out += "  </trackList>\n</playlist>\n";
  } else {
    out = "#EXTM3U\n#PLAYLIST:" + name + "\n";
    for (const QString &s : srcs) { const QVariantMap it = item(s);
      out += "#EXTINF:" + QString::number(it.value("duration").toDouble() > 0 ? qRound(it["duration"].toDouble()) : -1) + "," + it.value("name", itemName(s)).toString() + "\n" + s + "\n"; }
  }
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly)) return false;
  f.write(out.toUtf8());
  return f.commit();
}

// ---------- files ----------
QString Library::readImage(const QString &file) const {
  QFile f(toLocal(file));
  if (f.size() > (8 << 20) || !f.open(QIODevice::ReadOnly)) return {};
  return "data:" + QMimeDatabase().mimeTypeForFile(f.fileName()).name() + ";base64," + QString::fromLatin1(f.readAll().toBase64());
}
QStringList Library::coverColors(const QString &art) const {
  // like v2.x: the cover at 8×8, the average of the top-left and the bottom-right 4×4
  QImage img;
  if (art.startsWith("data:")) img.loadFromData(QByteArray::fromBase64(art.section(',', 1).toLatin1()));
  else img.load(toLocal(art));
  if (img.isNull()) return {};
  img = img.convertToFormat(QImage::Format_RGB32).scaled(8, 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  auto avg = [&](int x0, int y0) { int r = 0, g = 0, b = 0;
    for (int y = y0; y < y0 + 4; y++) for (int x = x0; x < x0 + 4; x++) { const QRgb c = img.pixel(x, y); r += qRed(c); g += qGreen(c); b += qBlue(c); }
    return QColor(r / 16, g / 16, b / 16).name(); };
  return { avg(0, 0), avg(4, 4) };
}
void Library::reveal(const QString &path) const {
#if defined(Q_OS_WIN)
  QProcess::startDetached("explorer.exe", { "/select,", QDir::toNativeSeparators(path) });
#elif defined(Q_OS_MACOS)
  QProcess::startDetached("open", { "-R", path });
#else
  QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}
QString Library::videosDir() const { return QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)); }
QString Library::snapshotsDir() const { return QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Vela Player"); }
QString Library::recordingsDir() const { return QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + "/Vela Player"); }
QString Library::downloadsDir() const { return QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)); }
bool Library::makeDir(const QString &dir) const { return QDir().mkpath(dir); }

// v2.x's data folder: "VLC Redesign" (Linux packages: "vlc-redesign") in the system's app data folder
QVariantMap Library::v2Export() const {
  if (qEnvironmentVariable("VLCR_NO_IMPORT") == "1") return {};   // testing
  QStringList dirs;
  const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);   // Linux ~/.config
#if defined(Q_OS_WIN)
  dirs << qEnvironmentVariable("APPDATA") + "/VLC Redesign";
#elif defined(Q_OS_MACOS)
  dirs << QDir::homePath() + "/Library/Application Support/VLC Redesign";
#else
  dirs << base + "/vlc-redesign" << base + "/VLC Redesign";
  // in a Flatpak the config folder above is the sandbox's own: v2.x's is in the home folder's
  dirs << QDir::homePath() + "/.config/vlc-redesign" << QDir::homePath() + "/.config/VLC Redesign";
#endif
  if (qEnvironmentVariableIsSet("VLCR_V2_DATA")) dirs.prepend(qEnvironmentVariable("VLCR_V2_DATA"));
  for (const QString &d : dirs) {
    QFile f(d + "/export-for-v3.json");
    if (!f.open(QIODevice::ReadOnly)) continue;
    const QJsonObject data = QJsonDocument::fromJson(f.readAll()).object()["data"].toObject();
    QVariantMap out;   // localStorage keeps JSON text per key
    for (auto it = data.begin(); it != data.end(); ++it) out[it.key().mid(5)] = QJsonDocument::fromJson(("[" + it.value().toString() + "]").toUtf8()).array().first().toVariant();
    if (!out.isEmpty()) { out["_from"] = d; return out; }
  }
  return {};
}
void Library::importV2(const QVariantMap &d) {
  for (const QVariant &v : d.value("library").toList()) { const QVariantMap it = v.toMap(); bool n; addOne(it["src"].toString(), true, qint64(it["added"].toDouble()), &n); }
  const QVariantList pls = d.value("playlists3", d.value("playlists2")).toList();
  if (!pls.isEmpty()) {
    m_playlists.clear();
    for (const QVariant &v : pls) { const QVariantMap p = v.toMap(); m_playlists << QVariantMap{ { "name", p["name"] }, { "srcs", p["srcs"].toStringList() }, { "cover", p["cover"].toString() } }; }
  }
  m_recent = d.value("recent2").toStringList();
  for (const QVariant &w : d.value("watched").toList()) m_watched[w.toString()] = true;
  m_positions = d.value("pos").toMap();
  m_bookmarks = d.value("bookmarks").toMap();
  emit playlistsChanged(); emit recentChanged(); emit watchedChanged(); emit positionsChanged(); emit bookmarksChanged();
  changed(); m_saveTimer.start();
}
QString Library::builtinSoundfont() const {
  if (qEnvironmentVariableIsSet("VLCR_SOUNDFONT")) return qEnvironmentVariable("VLCR_SOUNDFONT");
  return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/assets/FluidR3Mono_GM.sf3");
}
void Library::clearRecent() { m_recent.clear(); emit recentChanged(); m_saveTimer.start(); }
void Library::clearPositions() { m_positions.clear(); m_watched.clear(); emit positionsChanged(); emit watchedChanged(); m_saveTimer.start(); }
void Library::clearThumbs() {
  QDir(dataDir() + "/thumbs").removeRecursively(); QDir(dataDir() + "/frames").removeRecursively();
  m_probeCache.clear(); m_saveTimer.start();
  for (int i = 0; i < m_items.size(); i++) { QVariantMap it = m_items[i].toMap(); it["thumb"] = QString(); m_items[i] = it; }
  changed();
}
QString Library::picturesDir() const { return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation); }
void Library::openPath(const QString &path) const { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); }
QString Library::toLocal(const QVariant &url) const {
  const QString s = url.toString();
  if (s.startsWith("file:", Qt::CaseInsensitive)) return QDir::toNativeSeparators(QUrl(s).toLocalFile());
  return s;
}
