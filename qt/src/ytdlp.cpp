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
QString YtDlp::dir() const {
  return qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + "/yt-dlp";
}
QString YtDlp::program() const {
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

void YtDlp::install() {
  if (!supported() || m_state == "downloading") return;
  m_progress = 0; setState("downloading");
  const auto fail = [this](const QString &e) { setState(e); emit installDone(false, e); };
  // first the checksums, then the program, checked against them
  QNetworkRequest sums(QUrl(QString(kReleases) + "SHA2-256SUMS")); sums.setTransferTimeout(30000);
  QNetworkReply *r = m_net.get(sums);
  connect(r, &QNetworkReply::finished, this, [this, r, fail]() {
    r->deleteLater();
    if (r->error() != QNetworkReply::NoError) return fail(tr("yt-dlp could not be downloaded: %1").arg(r->errorString()));
    QString want;
    for (const QString &line : QString::fromUtf8(r->readAll()).split('\n')) {
      const QStringList f = line.simplified().split(' ');
      if (f.size() == 2 && f[1] == asset()) want = f[0].toLower();
    }
    if (want.size() != 64) return fail(tr("yt-dlp could not be downloaded: no checksum for %1").arg(asset()));
    QNetworkRequest req(QUrl(QString(kReleases) + asset())); req.setTransferTimeout(120000);
    QNetworkReply *b = m_net.get(req);
    connect(b, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) { if (total > 0) { m_progress = double(got) / total; emit changed(); } });
    connect(b, &QNetworkReply::finished, this, [this, b, want, fail]() {
      b->deleteLater();
      if (b->error() != QNetworkReply::NoError) return fail(tr("yt-dlp could not be downloaded: %1").arg(b->errorString()));
      const QByteArray data = b->readAll();
      if (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() != want.toLatin1()) return fail(tr("yt-dlp could not be downloaded: the file was damaged"));
      QDir().mkpath(dir());
      const QString to = dir() + "/" + asset(), tmp = to + ".new";
      QFile f(tmp);
      if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) { f.close(); QFile::remove(tmp); return fail(tr("yt-dlp could not be saved")); }
      f.close();
      f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser | QFileDevice::ExeGroup | QFileDevice::ExeOther);
      QFile::remove(to);
      if (!QFile::rename(tmp, to)) { QFile::remove(tmp); return fail(tr("yt-dlp could not be saved")); }
      QFile stamp(dir() + "/updated"); if (stamp.open(QIODevice::WriteOnly)) stamp.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8());
      m_progress = 1; setState("");
      readVersion();
      emit installDone(true, QString());
    });
  });
}

void YtDlp::update(bool force) {
  if (!installed() || m_update || qEnvironmentVariableIsSet("VLCR_YTDLP")) return;
  const QFileInfo stamp(dir() + "/updated");
  if (!force && stamp.exists() && stamp.lastModified().daysTo(QDateTime::currentDateTime()) < 7) return;
  // yt-dlp updates itself from its own releases (and checks them); sites change often, so an old one stops working
  auto *p = new QProcess(this); m_update = p;
  setState("updating");
  connect(p, &QProcess::finished, this, [this, p]() {
    p->deleteLater();
    QFile s(dir() + "/updated"); if (s.open(QIODevice::WriteOnly)) s.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8());
    setState("");
    readVersion();
  });
  p->start(program(), { "--compat-options", "no-certifi", "-U" });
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
  if (h <= 1080) sort += ",vcodec:h264";
  sort += ",acodec:m4a";
  // (no-certifi: the computer's own certificates, not yt-dlp's list: antivirus that checks HTTPS (AdGuard, Norton, AVG …)
  // signs with a certificate only the system knows, and yt-dlp then failed with CERTIFICATE_VERIFY_FAILED)
  QStringList args = { "-J", "--no-playlist", "--no-warnings", "--no-progress", "--compat-options", "no-certifi", "-f", "bv*+ba/b", "-S", sort };
  // #173: signed in with a browser's cookies (age checks, Twitter/X, Facebook): yt-dlp reads them on this computer itself
  static const QStringList browsers = { "firefox", "chrome", "edge", "brave", "opera", "vivaldi", "chromium", "safari" };
  if (browsers.contains(cookiesFrom)) args << "--cookies-from-browser" << cookiesFrom;
  return args << "--" << url;
}

double YtDlp::buffered(const QString &local) const { return WebRelay::self().buffered(local); }

void YtDlp::resolve(const QString &url, int maxHeight, const QString &cookiesFrom) {
  if (!installed()) { emit resolved(url, { { "ok", false }, { "error", tr("yt-dlp is not installed") } }); return; }
  const QStringList args = resolveArgs(url, maxHeight, cookiesFrom);
  const bool cookies = args.contains("--cookies-from-browser");
  auto *p = new QProcess(this);
  auto *timer = new QTimer(p); timer->setSingleShot(true);
  connect(timer, &QTimer::timeout, p, [p]() { p->kill(); });
  connect(p, &QProcess::errorOccurred, this, [this, p, url](QProcess::ProcessError e) {
    if (e != QProcess::FailedToStart) return;
    p->deleteLater();
    emit resolved(url, { { "ok", false }, { "error", tr("yt-dlp could not be started") } });
  });
  connect(p, &QProcess::finished, this, [this, p, url, cookies, cookiesFrom](int code, QProcess::ExitStatus st) {
    p->deleteLater();
    QVariantMap m{ { "ok", false } };
    const QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
    if (st != QProcess::NormalExit || code != 0 || o.isEmpty()) {
      // yt-dlp's own words ("ERROR: [youtube] …: Video unavailable"), without the prefix
      QString err = QString::fromUtf8(p->readAllStandardError()).trimmed().split('\n').filter("ERROR").value(0);
      if (cookies && err.contains("cookie", Qt::CaseInsensitive)) {   // #173: the browser's cookies could not be read (locked or encrypted)
        QString b = cookiesFrom; b[0] = b[0].toUpper();
        emit resolved(url, { { "ok", false }, { "error", tr("yt-dlp could not read the cookies of %1. Close %1 and try again, or choose Firefox (Settings → Network).").arg(b) } });
        return;
      }
      err.remove(QRegularExpression("^ERROR:\\s*(\\[[^\\]]*\\]\\s*)?([\\w-]+:\\s*)?"));
      err.remove(QRegularExpression("\\s*\\(caused by .*$|;\\s*please report this issue.*$"));   // (only what went wrong)
      if (err.size() > 160) err = err.left(157) + "…";
      m["error"] = st != QProcess::NormalExit ? tr("yt-dlp took too long") : err.isEmpty() ? tr("yt-dlp could not read this link") : err;
      emit resolved(url, m); return;
    }
    QJsonObject headers = o["http_headers"].toObject();
    // #163: a stream that is given in pieces only (YouTube): through Vela's relay, which asks for them (see webrelay.h)
    const auto address = [](const QJsonObject &f, bool sound) {
      const QString u = f["url"].toString();
      const qint64 chunk = f["downloader_options"].toObject()["http_chunk_size"].toInteger();
      if (chunk <= 0 || !u.startsWith("http")) return u;
      const QString l = WebRelay::self().add(u, f["http_headers"].toObject().toVariantMap(), chunk, sound ? 2 << 20 : 24 << 20);
      return l.isEmpty() ? u : l;
    };
    const QJsonArray parts = o["requested_formats"].toArray();
    if (!parts.isEmpty()) {
      for (const QJsonValue &v : parts) {
        const QJsonObject f = v.toObject();
        const bool video = f["vcodec"].toString() != "none";
        if (video && !m.contains("url")) { m["url"] = address(f, false); if (f.contains("http_headers")) headers = f["http_headers"].toObject(); }
        else if (!video && !m.contains("audio")) m["audio"] = address(f, true);
      }
      if (!m.contains("url") && m.contains("audio")) { m["url"] = m["audio"]; m.remove("audio"); }   // (sound only: SoundCloud)
    } else m["url"] = address(o, false);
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
