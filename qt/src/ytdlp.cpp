#include "ytdlp.h"
#include "webrelay.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

// yt-dlp's own builds: one file each, no Python needed
static QString asset() {
#if defined(Q_OS_WIN)
  return "yt-dlp.exe";
#elif defined(Q_OS_MACOS)
  return "yt-dlp_macos";
#elif defined(Q_PROCESSOR_ARM_64)
  return "yt-dlp_linux_aarch64";
#else
  return "yt-dlp_linux";
#endif
}
static const char *kReleases = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/";

YtDlp::YtDlp(QObject *parent) : QObject(parent) { if (installed()) readVersion(); }

bool YtDlp::supported() const {
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
  return false;
#else
  return true;
#endif
}
QString YtDlp::dir() {
  return qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + "/yt-dlp";
}
QString YtDlp::programPath() {
  if (qEnvironmentVariableIsSet("VLCR_YTDLP")) return qEnvironmentVariable("VLCR_YTDLP");   // (testing: a stand-in)
  return dir() + "/" + asset();
}
bool YtDlp::installed() const { return supported() && QFileInfo(program()).isFile(); }

bool YtDlp::wants(const QString &link, const QString &mode) const {
  if (!supported() || mode == "off") return false;
  const QUrl u(link);
  if (u.scheme() != "http" && u.scheme() != "https") return false;
  // a media file or a stream libVLC reads itself: never
  static const QRegularExpression media("\\.(mp4|m4v|mkv|webm|mov|avi|wmv|flv|ts|m2ts|mpg|mpeg|mp3|m4a|aac|flac|ogg|oga|opus|wav|wma|"
                                        "m3u8?|mpd|pls|xspf|asx|srt|vtt)$", QRegularExpression::CaseInsensitiveOption);
  if (media.match(u.path()).hasMatch()) return false;
  if (mode == "any") return true;
  QString host = u.host().toLower();
  static const QStringList known = {
    "youtube.com", "youtu.be", "youtube-nocookie.com", "vimeo.com", "twitch.tv", "dailymotion.com", "dai.ly", "soundcloud.com",
    "bandcamp.com", "x.com", "twitter.com", "tiktok.com", "instagram.com", "facebook.com", "fb.watch", "reddit.com", "v.redd.it",
    "bilibili.com", "b23.tv", "nicovideo.jp", "rumble.com", "kick.com", "streamable.com", "odysee.com", "bitchute.com",
    "mixcloud.com", "archive.org", "ted.com", "peertube.tv", "nebula.tv", "vk.com", "ok.ru", "my.mail.ru", "pornhub.com", "xvideos.com" };
  for (const QString &k : known) if (host == k || host.endsWith("." + k)) return true;
  return false;
}

void YtDlp::readVersion() {
  auto *p = new QProcess(this);
  connect(p, &QProcess::finished, this, [this, p]() {
    p->deleteLater();
    const QString v = QString::fromUtf8(p->readAllStandardOutput()).trimmed().split('\n').value(0).trimmed();
    if (v != m_version) { m_version = v; emit changed(); }
  });
  p->start(program(), { "--version" });
}

int YtDlp::age() const {
  const QDate d = QDate::fromString(m_version.left(10), "yyyy.MM.dd");
  return d.isValid() ? int(d.daysTo(QDate::currentDate())) : -1;
}

void YtDlp::install() { if (supported() && !busy()) fetch(false, false); }

// #163: Vela gets the new one itself, the way it got the first. yt-dlp's own update (-U) failed without a word for some
// (and Vela did not say so): it stayed at a version from months ago, which YouTube no longer gives whole videos
void YtDlp::update(bool force) {
  if (!installed() || busy()) return;
  if (qEnvironmentVariableIsSet("VLCR_YTDLP")) { if (force) QTimer::singleShot(0, this, [this]() { emit updateDone(false, {}); }); return; }   // (testing: a stand-in)
  const QFileInfo stamp(dir() + "/updated");
  if (!force && stamp.exists() && age() < 60 && stamp.lastModified().daysTo(QDateTime::currentDateTime()) < 7) return;
  fetch(true, !force);
}

// quiet: a failure is not shown (the weekly look; it is tried again with the next link)
void YtDlp::fetch(bool updating, bool quiet) {
  const QString base = qEnvironmentVariable("VLCR_YTDLP_URL", kReleases);   // (testing)
  m_progress = 0; m_latest = false; setState(updating ? "updating" : "downloading");
  const auto end = [this, updating, quiet](const QString &e) {
    if (e.isEmpty()) { QFile s(dir() + "/updated"); if (s.open(QIODevice::WriteOnly)) s.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8()); }
    else qInfo().noquote() << "Vela Player:" << e;
    setState(quiet ? QString() : e);
    if (updating) emit updateDone(e.isEmpty(), e); else emit installDone(e.isEmpty(), e);
  };
  // first the checksums, then the program, checked against them
  QNetworkRequest sums(QUrl(base + "SHA2-256SUMS")); sums.setTransferTimeout(30000);
  QNetworkReply *r = m_net.get(sums);
  connect(r, &QNetworkReply::finished, this, [this, r, base, updating, end]() {
    r->deleteLater();
    if (r->error() != QNetworkReply::NoError) return end(tr("yt-dlp could not be downloaded: %1").arg(r->errorString()));
    QString want;
    for (const QString &line : QString::fromUtf8(r->readAll()).split('\n')) {
      const QStringList f = line.simplified().split(' ');
      if (f.size() == 2 && f[1] == asset()) want = f[0].toLower();
    }
    if (want.size() != 64) return end(tr("yt-dlp could not be downloaded: no checksum for %1").arg(asset()));
    if (updating) {   // the same one: nothing newer
      QFile f(program()); QCryptographicHash h(QCryptographicHash::Sha256);
      if (f.open(QIODevice::ReadOnly) && h.addData(&f) && h.result().toHex() == want.toLatin1()) { m_latest = true; readVersion(); return end({}); }
    }
    QNetworkRequest req(QUrl(base + asset())); req.setTransferTimeout(120000);
    QNetworkReply *b = m_net.get(req);
    connect(b, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) { if (total > 0) { m_progress = double(got) / total; emit changed(); } });
    connect(b, &QNetworkReply::finished, this, [this, b, want, updating, end]() {
      b->deleteLater();
      if (b->error() != QNetworkReply::NoError) return end(tr("yt-dlp could not be downloaded: %1").arg(b->errorString()));
      const QByteArray data = b->readAll();
      if (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() != want.toLatin1()) return end(tr("yt-dlp could not be downloaded: the file was damaged"));
      QDir().mkpath(dir());
      const QString to = dir() + "/" + asset(), tmp = to + ".new", old = to + ".old";
      QFile f(tmp);
      if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) { f.close(); QFile::remove(tmp); return end(tr("yt-dlp could not be saved")); }
      f.close();
      f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser | QFileDevice::ExeGroup | QFileDevice::ExeOther);
      // (the old one can be at work, reading a link: Windows lets it be renamed then, not removed)
      QFile::remove(old);
      const bool had = QFile::exists(to);
      if ((had && !QFile::rename(to, old)) || !QFile::rename(tmp, to)) { if (had && !QFile::exists(to)) QFile::rename(old, to); QFile::remove(tmp); return end(tr("yt-dlp could not be saved")); }
      QFile::remove(old);
      m_progress = 1; m_latest = updating;
      readVersion();
      end({});
    });
  });
}

bool YtDlp::remove() {
  if (qEnvironmentVariableIsSet("VLCR_YTDLP")) return false;
  const bool ok = QDir(dir()).removeRecursively();
  m_version.clear(); emit changed();
  return ok;
}

QStringList YtDlp::resolveArgs(const QString &url, int maxHeight, const QString &cookiesFrom) const {
  // a picture and a sound stream (or one stream with both), never above the chosen height; H.264 and AAC first, which
  // every computer decodes on its graphics card (VP9 and AV1 4K can be too much for an older one)
  const int h = maxHeight > 0 ? maxHeight : 2160;
  QString sort = QString("res:%1").arg(h);
  // (#163: at the same height a stream over https, not one in HLS pieces (.m3u8): with its sound apart, libVLC lands in the
  // wrong place there after a seek, and the picture stands still)
  sort += ",proto";
  if (h <= 1080) sort += ",vcodec:h264";
  sort += ",acodec:m4a";
  // (no-certifi: the computer's own certificates, not yt-dlp's list: antivirus that checks HTTPS (AdGuard, Norton, AVG …)
  // signs with a certificate only the system knows, and yt-dlp then failed with CERTIFICATE_VERIFY_FAILED)
  QStringList args = { "-J", "--no-playlist", "--no-warnings", "--no-progress", "--compat-options", "no-certifi", "-f", "bv*+ba/b", "-S", sort };
  return args << cookieArgs(cookiesFrom) << "--" << url;
}
// #173: signed in with a browser's cookies (age checks, Twitter/X, Facebook): yt-dlp reads them on this computer itself
QStringList YtDlp::cookieArgs(const QString &cookiesFrom) {
  static const QStringList browsers = { "firefox", "chrome", "edge", "brave", "opera", "vivaldi", "chromium", "safari" };
  return browsers.contains(cookiesFrom) ? QStringList{ "--cookies-from-browser", cookiesFrom } : QStringList();
}
// yt-dlp's own words ("ERROR: [youtube] …: Video unavailable"), without the prefix
QString YtDlp::plainError(const QByteArray &said, const QString &cookiesFrom) {
  QString err = QString::fromUtf8(said).trimmed().split('\n').filter("ERROR").value(0);
  if (!cookieArgs(cookiesFrom).isEmpty() && err.contains("cookie", Qt::CaseInsensitive)) {   // #173: the browser's cookies could not be read (locked or encrypted)
    QString b = cookiesFrom; b[0] = b[0].toUpper();
    return tr("yt-dlp could not read the cookies of %1. Close %1 and try again, or choose Firefox (Settings → Network).").arg(b);
  }
  err.remove(QRegularExpression("^ERROR:\\s*(\\[[^\\]]*\\]\\s*)?([\\w-]+:\\s*)?"));
  err.remove(QRegularExpression("\\s*\\(caused by .*$|;\\s*please report this issue.*$"));   // (only what went wrong)
  if (err.size() > 160) err = err.left(157) + "…";
  return err.isEmpty() ? tr("yt-dlp could not read this link") : err;
}

int YtDlp::streamError(const QString &local) const { return WebRelay::self().error(local); }
// a stream that is given in pieces only (YouTube): through Vela's relay, which asks for them (see webrelay.h)
static QString relayed(const QString &u, const QVariantMap &headers, qint64 chunk, bool sound) {
  if (chunk <= 0 || !u.startsWith("http")) return u;
  const QString l = WebRelay::self().add(u, headers, chunk, sound ? 2 << 20 : 24 << 20);
  return l.isEmpty() ? u : l;
}
QString YtDlp::address(const QVariantMap &s) const { return relayed(s["url"].toString(), s["headers"].toMap(), s["chunk"].toLongLong(), true); }
// #163: a video dubbed in more languages: the best sound of each, m4a before others (like the one yt-dlp chose)
static QVariantList soundsOf(const QJsonArray &formats, const QString &current) {
  struct Best { QJsonObject f; double rank = -1; };
  QMap<QString, Best> by; QStringList order;
  for (const QJsonValue &v : formats) {
    const QJsonObject f = v.toObject(); const QString lang = f["language"].toString();
    if (lang.isEmpty() || f["vcodec"].toString() != "none" || f["acodec"].toString("none") == "none" || !f["protocol"].toString().startsWith("http")) continue;
    if (f["format_note"].toString().contains("DRC")) continue;   // (the same, with its loudness evened out)
    const double rank = (f["ext"].toString() == "m4a" ? 10000 : 0) + f["abr"].toDouble();
    if (!by.contains(lang)) order << lang;
    if (rank > by[lang].rank) by[lang] = { f, rank };
  }
  QVariantList out; if (order.size() < 2) return out;
  for (const QString &lang : std::as_const(order)) {
    const QJsonObject f = by[lang].f;
    out << QVariantMap{ { "lang", lang }, { "original", f["language_preference"].toInt() >= 10 || f["format_note"].toString().contains("original") }, { "current", lang == current },
                        { "url", f["url"].toString() }, { "chunk", f["downloader_options"].toObject()["http_chunk_size"].toInteger() }, { "headers", f["http_headers"].toObject().toVariantMap() } };
  }
  return out;
}
double YtDlp::buffered(const QString &local) const { return WebRelay::self().buffered(local); }

void YtDlp::resolve(const QString &url, int maxHeight, const QString &cookiesFrom) {
  if (!installed()) { emit resolved(url, { { "ok", false }, { "error", tr("yt-dlp is not installed") } }); return; }
  const QStringList args = resolveArgs(url, maxHeight, cookiesFrom);
  auto *p = new QProcess(this);
  auto *timer = new QTimer(p); timer->setSingleShot(true);
  connect(timer, &QTimer::timeout, p, [p]() { p->kill(); });
  connect(p, &QProcess::errorOccurred, this, [this, p, url](QProcess::ProcessError e) {
    if (e != QProcess::FailedToStart) return;
    p->deleteLater();
    emit resolved(url, { { "ok", false }, { "error", tr("yt-dlp could not be started") } });
  });
  connect(p, &QProcess::finished, this, [this, p, url, cookiesFrom](int code, QProcess::ExitStatus st) {
    p->deleteLater();
    QVariantMap m{ { "ok", false } };
    const QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
    if (st != QProcess::NormalExit || code != 0 || o.isEmpty()) {
      m["error"] = st != QProcess::NormalExit ? tr("yt-dlp took too long") : plainError(p->readAllStandardError(), cookiesFrom);
      emit resolved(url, m); return;
    }
    QJsonObject headers = o["http_headers"].toObject();
    const auto address = [](const QJsonObject &f, bool sound) {
      return relayed(f["url"].toString(), f["http_headers"].toObject().toVariantMap(), f["downloader_options"].toObject()["http_chunk_size"].toInteger(), sound);
    };
    QString soundLang;
    const QJsonArray parts = o["requested_formats"].toArray();
    if (!parts.isEmpty()) {
      for (const QJsonValue &v : parts) {
        const QJsonObject f = v.toObject();
        const bool video = f["vcodec"].toString() != "none";
        if (video && !m.contains("url")) { m["url"] = address(f, false); if (f.contains("http_headers")) headers = f["http_headers"].toObject(); }
        else if (!video && !m.contains("audio")) { m["audio"] = address(f, true); soundLang = f["language"].toString(); }
      }
      if (!m.contains("url") && m.contains("audio")) { m["url"] = m["audio"]; m.remove("audio"); }   // (sound only: SoundCloud)
    } else m["url"] = address(o, false);
    // #163: only in HLS pieces, with the sound apart: as one list with both (YouTube's own has all qualities, and libVLC does
    // not see that it is one: it looks for the marks in the first lines only)
    if (parts.size() == 2) {
      const QJsonObject v = parts[0].toObject(), a = parts[1].toObject();
      const auto hls = [](const QJsonObject &f) { return f["protocol"].toString().startsWith("m3u8"); };
      if (hls(v) && hls(a) && v["vcodec"].toString("none") != "none" && a["vcodec"].toString("none") == "none") {
        QString l = "#EXTM3U\n#EXT-X-VERSION:6\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"a\",NAME=\"a\",DEFAULT=YES,AUTOSELECT=YES,URI=\"" + a["url"].toString() + "\"\n#EXT-X-STREAM-INF:BANDWIDTH="
                    + QString::number(qMax<qint64>(1, qint64(v["tbr"].toDouble() * 1000)));
        if (v["width"].toInt() > 0) l += QString(",RESOLUTION=%1x%2").arg(v["width"].toInt()).arg(v["height"].toInt());
        l += ",AUDIO=\"a\"\n" + v["url"].toString() + "\n";
        if (const QString u = WebRelay::self().addList(l.toUtf8()); !u.isEmpty()) { m["url"] = u; m.remove("audio"); }
      }
    }
    if (m.contains("audio")) m["sounds"] = soundsOf(o["formats"].toArray(), soundLang);
    m["title"] = o["title"].toString();
    m["duration"] = o["duration"].toDouble();
    m["live"] = o["is_live"].toBool();
    m["userAgent"] = headers["User-Agent"].toString();
    m["referrer"] = headers["Referer"].toString();
    m["ok"] = !m["url"].toString().isEmpty();
    if (!m["ok"].toBool()) m["error"] = tr("yt-dlp found no stream in this link");
    emit resolved(url, m);
  });
  timer->start(60000);
  p->start(program(), args);
}
