#include "subtitles.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QMap>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dpapi.h>
#endif

static const QRegularExpression SUB_EXT(R"(\.(srt|vtt|ass|ssa|sub|lrc)$)", QRegularExpression::CaseInsensitiveOption);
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
static QString dataDir() {
  const QString d = qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
  QDir().mkpath(d); return d;
}

// The session token is kept, encrypted for this Windows user with DPAPI when possible. The password only when you ask for it
// ("Keep me logged in", #174), and only encrypted: so only on Windows
static QByteArray protect(const QByteArray &b, bool encrypt) {
#ifdef Q_OS_WIN
  DATA_BLOB in{ DWORD(b.size()), (BYTE *)b.data() }, out{};
  const BOOL ok = encrypt ? CryptProtectData(&in, L"Vela Player", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
                          : CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
  if (!ok) return {};
  QByteArray r((const char *)out.pbData, int(out.cbData)); LocalFree(out.pbData); return r;
#else
  Q_UNUSED(encrypt); return b;
#endif
}

Subs::Subs(QObject *parent) : QObject(parent) {
  m_pool.setMaxThreadCount(2); m_files.setMaxThreadCount(1);
  // the app's API key: written to keys.json next to the program by the release workflow (a GitHub secret, never
  // committed), or OPENSUBTITLES_API_KEY for development
  m_key = qEnvironmentVariable("OPENSUBTITLES_API_KEY").trimmed();
  if (m_key.isEmpty()) {
    QFile k(QCoreApplication::applicationDirPath() + "/keys.json");
    if (k.open(QIODevice::ReadOnly)) m_key = QJsonDocument::fromJson(k.readAll()).object()["opensubtitles"].toString().trimmed();
  }
  QFile f(dataDir() + "/opensubtitles.json");
  if (f.open(QIODevice::ReadOnly)) {
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    m_token = o.contains("enc") ? QString::fromUtf8(protect(QByteArray::fromBase64(o["enc"].toString().toLatin1()), false)) : o["token"].toString();
    if (canKeep() && o.contains("pw")) { m_login = o["login"].toString(); m_pass = QString::fromUtf8(protect(QByteArray::fromBase64(o["pw"].toString().toLatin1()), false)); }
    m_user = m_token.isEmpty() && m_pass.isEmpty() ? QString() : o["user"].toObject()["name"].toString();
    if (o.contains("base")) m_base = o["base"].toString();
    // #121: the token is a JWT; one that has run out is not offered to OpenSubtitles (it refuses it, and the app would
    // show you as logged in while every download asks you to log in)
    const QList<QString> part = m_token.split('.');
    if (part.size() == 3) {
      const QJsonObject claims = QJsonDocument::fromJson(QByteArray::fromBase64(part[1].toLatin1(), QByteArray::Base64UrlEncoding)).object();
      const qint64 exp = qint64(claims["exp"].toDouble());
      if (exp > 0 && exp <= QDateTime::currentSecsSinceEpoch() + 60) endSession("the saved login expired at " + QDateTime::fromSecsSinceEpoch(exp).toString(Qt::ISODate));
    }
  }
}
bool Subs::canKeep() const {
#ifdef Q_OS_WIN
  return true;
#else
  return false;
#endif
}
// #174: OpenSubtitles ends a login by itself after some time. With the password kept, the next download logs in again
void Subs::endSession(const QString &why) {
  if (m_pass.isEmpty()) return dropSession(why);
  qInfo("OpenSubtitles: %s: logging in again when needed", qUtf8Printable(why));
  m_token.clear(); saveSession();
}
void Subs::relogin(std::function<void(const QVariantMap &)> done) {
  api("POST", "/login", { { "username", m_login }, { "password", m_pass } }, [this, done](int status, const QVariant &j, const QString &msg) {
    const QString token = j.toMap()["token"].toString();
    if (status >= 200 && status < 300 && !token.isEmpty()) { m_token = token; setBase(j.toMap()); saveSession(); return done({}); }
    if (status == 401) { dropSession("the kept login was refused (" + msg + ")"); return done({ { "error", "expired" }, { "message", msg } }); }
    done(error(status, msg, j));
  });
}
void Subs::setBase(const QVariantMap &r) {
  if (!r["base_url"].toString().isEmpty()) m_base = "https://" + r["base_url"].toString().remove(QRegularExpression("^https?://")).remove(QRegularExpression("/+$")) + "/api/v1";
}
void Subs::dropSession(const QString &why) {
  qWarning("OpenSubtitles: %s", qUtf8Printable(why));
  m_token.clear(); m_user.clear(); m_login.clear(); m_pass.clear(); m_expired = true;
  saveSession(); emit userChanged();
}
Subs::~Subs() { m_files.waitForDone(5000); m_pool.waitForDone(5000); }

QStringList Subs::siblings(const QString &src) const {
  QStringList out;
  if (URL_RE.match(src).hasMatch()) return out;
  const QFileInfo fi(src);
  const QString base = fi.completeBaseName().toLower();
  for (const QFileInfo &f : QDir(fi.absolutePath()).entryInfoList(QDir::Files, QDir::Name))
    if (SUB_EXT.match(f.fileName()).hasMatch() && f.fileName().toLower().startsWith(base)) out << QDir::toNativeSeparators(f.absoluteFilePath());
  return out;
}
// #158: subtitles are often saved in an old code page (Spanish, French …: Windows-1252), not UTF-8. FFmpeg reads them as
// UTF-8 and drops every line with an accent (á, ñ). A file that isn't valid UTF-8 is decoded here instead (the system's code
// page, or the one chosen in Settings → Subtitles) and handed on as UTF-8.
static QString cp1252(const QByteArray &b) {
  static const char16_t hi[32] = { 0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F,
                                   0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178 };
  QString s; s.reserve(b.size());
  for (char c : b) { const uchar u = uchar(c); s += u >= 0x80 && u < 0xA0 ? QChar(hi[u - 0x80]) : QChar(u); }
  return s;
}
QString Subs::decodeText(const QByteArray &bytes, const QString &encoding) {
  QByteArray b = bytes;
  // #174: UTF-16 (Notepad's "Unicode"): with its mark, or known by the zero byte of nearly every character
  {
    const int n = int(qMin<qsizetype>(b.size(), 4096)) & ~1; int even = 0, odd = 0;
    for (int i = 0; i < n; i += 2) { even += b[i] == 0; odd += b[i + 1] == 0; }
    const bool le = b.startsWith("\xFF\xFE") || (n >= 8 && odd > n / 4 && even < n / 20), be = b.startsWith("\xFE\xFF") || (n >= 8 && even > n / 4 && odd < n / 20);
    if (le || be) {
      QStringDecoder d(le ? QStringDecoder::Utf16LE : QStringDecoder::Utf16BE, QStringDecoder::Flag::Stateless);
      QString s = d.decode(b); if (s.startsWith(QChar(0xFEFF))) s.remove(0, 1);
      return s;
    }
  }
  while (b.startsWith("\xEF\xBB\xBF")) b.remove(0, 3);
  {   // valid UTF-8 always wins (a code-page file is almost never valid UTF-8 by chance)
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString s = utf8.decode(b);
    if (!utf8.hasError()) return s;
  }
  if (encoding == "utf8") return QString::fromUtf8(b);
  if (encoding == "latin1") return QString::fromLatin1(b);
#ifdef Q_OS_WIN
  const UINT cp = encoding.isEmpty() || encoding == "auto" ? GetACP() : encoding.toUInt();
  if (cp && cp != CP_UTF8) {
    const int n = MultiByteToWideChar(cp, 0, b.constData(), int(b.size()), nullptr, 0);
    if (n > 0) { QString s(n, Qt::Uninitialized); MultiByteToWideChar(cp, 0, b.constData(), int(b.size()), reinterpret_cast<wchar_t *>(s.data()), n); return s; }
  }
#else
  if (!encoding.isEmpty() && encoding != "auto" && encoding != "1252") {
    QStringDecoder d(QByteArray("windows-" + encoding.toLatin1()).constData());
    if (d.isValid()) return d.decode(b);
  }
#endif
  return cp1252(b);
}
QString Subs::testDecode(const QString &file) const { QFile f(file); return f.open(QIODevice::ReadOnly) ? decodeText(f.readAll(), m_encoding) : QString(); }

QString Subs::readLyrics(const QString &file) const {
  QFile f(file);
  static const QRegularExpression ass(R"(\.(ass|ssa)$)", QRegularExpression::CaseInsensitiveOption);   // #178: karaoke
  const bool a = ass.match(file).hasMatch();
  if ((!a && !file.endsWith(".lrc", Qt::CaseInsensitive)) || f.size() > (a ? 8 << 20 : 1 << 20) || !f.open(QIODevice::ReadOnly)) return {};
  return decodeText(f.readAll(), m_encoding);   // #158
}
// #174: an .srt is read here, not by FFmpeg: also with doubled line ends, without numbers or without empty lines between
QString Subs::srtToVtt(const QString &srt) {
  static const QRegularExpression ends("\r+\n|\r"), number(R"(^\s*\d+\s*$)"),
    times(R"(^\s*(?:(\d+):)?(\d{1,2}):(\d{1,2})[,.:](\d{1,3})\s*-->\s*(?:(\d+):)?(\d{1,2}):(\d{1,2})[,.:](\d{1,3}))");
  QString t = srt; t.remove(QChar(0)); t.replace(ends, "\n");
  auto stamp = [](const QRegularExpressionMatch &m, int i) {
    return QString("%1:%2:%3.%4").arg(m.captured(i).toInt(), 2, 10, QChar('0')).arg(m.captured(i + 1).toInt(), 2, 10, QChar('0'))
      .arg(m.captured(i + 2).toInt(), 2, 10, QChar('0')).arg(m.captured(i + 3).leftJustified(3, '0'));
  };
  const QStringList lines = t.split('\n');
  QString out, head; QStringList body; bool numbered = false; int cues = 0;
  auto flush = [&]() { if (!head.isEmpty() && !body.isEmpty()) { out += head + "\n" + body.join("\n") + "\n\n"; cues++; } body.clear(); };
  for (int i = 0; i < lines.size(); i++) {
    const auto m = times.match(lines[i]);
    if (!m.hasMatch()) { if (!head.isEmpty() && !lines[i].trimmed().isEmpty()) body << lines[i].trimmed(); continue; }
    const bool num = i > 0 && number.match(lines[i - 1]).hasMatch();
    if (head.isEmpty()) numbered = num;
    else if (numbered && num && !body.isEmpty()) body.removeLast();   // (this line's number)
    flush();
    head = stamp(m, 1) + " --> " + stamp(m, 5);
  }
  flush();
  return cues ? "WEBVTT\n\n" + out : QString();
}
// Any text subtitle (srt/ass/vtt or a track inside the video) → WebVTT
void Subs::load(int req, const QString &src, int stream) {
  const QString enc = m_encoding;
  (stream < 0 ? m_files : m_pool).start([=]() {
    QString text;
    // #158: a local subtitle file that isn't UTF-8 goes to FFmpeg as a UTF-8 copy
    QString input = src; QString tmp;
    if (stream < 0 && !src.startsWith("http", Qt::CaseInsensitive)) {
      QFile f(src);
      if (f.size() < (32 << 20) && f.open(QIODevice::ReadOnly)) {
        const QByteArray raw = f.readAll(); const QString t = decodeText(raw, enc);
        if (src.endsWith(".vtt", Qt::CaseInsensitive)) text = t;
        else if (src.endsWith(".srt", Qt::CaseInsensitive)) text = srtToVtt(t);
        if (!text.isEmpty()) {}
        else if (t.toUtf8() != (raw.startsWith("\xEF\xBB\xBF") ? raw.mid(3) : raw)) {
          tmp = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QString("vela-sub-%1.%2").arg(req).arg(QFileInfo(src).suffix()));
          QFile o(tmp); if (o.open(QIODevice::WriteOnly)) { o.write(t.toUtf8()); input = tmp; }
        }
      }
    }
    if (stream < 0 && (!text.isEmpty() || src.endsWith(".vtt", Qt::CaseInsensitive))) {}
    else {
      QStringList args{ "-hide_banner", "-loglevel", "error", "-nostdin" };
      if (src.startsWith("http", Qt::CaseInsensitive)) args << "-reconnect" << "1";
      args << "-i" << input;
      if (stream >= 0) args << "-map" << QString("0:s:%1").arg(stream);
      args << "-f" << "webvtt" << "pipe:1";
      QProcess p; p.start(ffmpeg(), args);
      if (p.waitForStarted(5000)) { if (!p.waitForFinished(60000)) p.kill(); text = QString::fromUtf8(p.readAllStandardOutput()); }
    }
    if (!tmp.isEmpty()) QFile::remove(tmp);
    QMetaObject::invokeMethod(this, [=]() { emit loaded(req, text); }, Qt::QueuedConnection);
  });
}

// Subtitle languages as two-letter codes. Accepts codes, 3-letter codes (eng, dut/nld, ger/deu …) and language names
// in English or in the language itself.
QStringList Subs::langCodes(const QString &text) const {
  static const QStringList SUB_LANGS = { "en", "nl", "de", "fr", "es", "it", "pt", "pt-BR", "pt-PT", "ar", "bg", "ca", "cs", "da", "el", "et", "fa", "fi", "he", "hi", "hr",
    "hu", "id", "is", "ja", "ko", "lt", "lv", "ms", "no", "pl", "ro", "ru", "sk", "sl", "sr", "sv", "th", "tr", "uk", "vi", "zh-CN", "zh-TW" };
  static const QHash<QString, QString> ISO3 = { { "eng", "en" }, { "dut", "nl" }, { "nld", "nl" }, { "ger", "de" }, { "deu", "de" }, { "fre", "fr" }, { "fra", "fr" },
    { "spa", "es" }, { "ita", "it" }, { "por", "pt" }, { "ara", "ar" }, { "chi", "zh-CN" }, { "zho", "zh-CN" }, { "jpn", "ja" }, { "kor", "ko" }, { "rus", "ru" },
    { "pol", "pl" }, { "tur", "tr" }, { "swe", "sv" }, { "dan", "da" }, { "nor", "no" }, { "fin", "fi" }, { "gre", "el" }, { "ell", "el" }, { "heb", "he" },
    { "hin", "hi" }, { "cze", "cs" }, { "ces", "cs" }, { "hun", "hu" }, { "rum", "ro" }, { "ron", "ro" }, { "ukr", "uk" }, { "vie", "vi" }, { "tha", "th" },
    { "ind", "id" }, { "may", "ms" }, { "msa", "ms" }, { "bul", "bg" }, { "hrv", "hr" }, { "srp", "sr" }, { "slo", "sk" }, { "slk", "sk" } };
  static QHash<QString, QString> names;
  if (names.isEmpty()) {
    for (const QString &c : SUB_LANGS) {
      const QLocale l(QString(c).replace('-', '_'));
      const QString en = QLocale::languageToString(l.language()).toLower(), own = l.nativeLanguageName().toLower();
      if (!names.contains(en)) names[en] = c;
      if (!own.isEmpty() && !names.contains(own)) names[own] = c;
    }
    names.insert("dutch", "nl"); names.insert("flemish", "nl"); names.insert("vlaams", "nl"); names.insert("brazilian", "pt-BR");
    names.insert("brazilian portuguese", "pt-BR"); names.insert("chinese", "zh-CN"); names.insert("farsi", "fa"); names.insert("persian", "fa");
    names.insert("engels", "en"); names.insert("nederlands", "nl"); names.insert("duits", "de"); names.insert("frans", "fr"); names.insert("spaans", "es");
    names.insert("italiaans", "it"); names.insert("portugees", "pt"); names.insert("pools", "pl");
  }
  QStringList out;
  for (const QString &raw : text.split(QRegularExpression("[,;/]+"))) {
    const QString w = raw.trimmed().toLower(); if (w.isEmpty()) continue;
    QString code;
    if (QRegularExpression("^[a-z]{2}(-[a-z]{2})?$").match(w).hasMatch()) code = w.size() > 2 ? w.left(2) + "-" + w.mid(3).toUpper() : w;
    else code = ISO3.value(w, names.value(w));
    if (!code.isEmpty() && !out.contains(code)) out << code;
  }
  return out;
}
QString Subs::query(const QString &name) const {
  QString q = name;
  q.remove(QRegularExpression(R"(\.[a-z0-9]{2,4}$)", QRegularExpression::CaseInsensitiveOption));
  q.replace(QRegularExpression(R"([\[(][^\])]*[\])])"), " ").replace(QRegularExpression("[._]+"), " ");
  const auto cut = QRegularExpression(R"(\b(2160p|1080p|720p|480p|4k|uhd|web[ -]?dl|webrip|blu[ -]?ray|bdrip|brrip|hdtv|dvdrip|x26[45]|h ?26[45]|hevc|aac|ac3|ddp?5 ?1|proper|repack)\b)",
                                      QRegularExpression::CaseInsensitiveOption).match(q);
  if (cut.hasMatch() && cut.capturedStart() > 0) q = q.left(cut.capturedStart());
  return q.simplified();
}

// ---------- OpenSubtitles.com REST API ----------
// #174: a connection that is refused or broken off now and then is tried again, up to three times, each time as a new
// connection (not one that was kept open). Also when the server's own front door says it can't reach the server.
void Subs::send(const QNetworkRequest &r, const QByteArray &method, const QByteArray &data, std::function<void(QNetworkReply *)> done, int attempt) {
  QNetworkAccessManager *net = attempt ? new QNetworkAccessManager(this) : &m_net;
  QNetworkReply *rep = net->sendCustomRequest(r, method, data);
  connect(rep, &QNetworkReply::finished, this, [=]() {
    rep->deleteLater(); if (net != &m_net) net->deleteLater();
    const int status = rep->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    bool again = status == 502 || status == 503 || status == 504 || (status >= 520 && status <= 524);
    if (!status) switch (rep->error()) {
      case QNetworkReply::ConnectionRefusedError: case QNetworkReply::RemoteHostClosedError: case QNetworkReply::HostNotFoundError: case QNetworkReply::SslHandshakeFailedError:
      case QNetworkReply::TemporaryNetworkFailureError: case QNetworkReply::NetworkSessionFailedError: case QNetworkReply::UnknownNetworkError: again = true; break;
      default: break;
    }
    if (again && attempt < 3) {
      qWarning("OpenSubtitles: %s: HTTP %d, %s: trying again (%d)", qUtf8Printable(rep->url().host()), status, qUtf8Printable(rep->errorString()), attempt + 1);
      QTimer::singleShot(attempt == 0 ? 400 : attempt == 1 ? 1200 : 3000, this, [=]() { send(r, method, data, done, attempt + 1); });
      return;
    }
    done(rep);
  });
}
void Subs::api(const QByteArray &method, const QString &route, const QVariantMap &body, Done done) {
  if (m_key.isEmpty()) { done(-1, {}, "nokey"); return; }
  QNetworkRequest r(QUrl(m_base + route));
  r.setRawHeader("Api-Key", m_key.toUtf8());
  r.setRawHeader("User-Agent", "Vela Player v" + QCoreApplication::applicationVersion().toUtf8());
  r.setRawHeader("Accept", "application/json");
  if (!m_token.isEmpty() && route != "/login") r.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
  QByteArray data;
  if (!body.isEmpty()) { r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"); data = QJsonDocument(QJsonObject::fromVariantMap(body)).toJson(QJsonDocument::Compact); }
  r.setTransferTimeout(20000);
  send(r, method, data, [done](QNetworkReply *rep) {
    const int status = rep->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QVariant j = QJsonDocument::fromJson(rep->readAll()).toVariant();
    QString msg = j.toMap().value("message").toString();
    if (msg.isEmpty() && j.toMap().contains("errors")) msg = j.toMap()["errors"].toStringList().join(", ");
    if (!status && rep->error() != QNetworkReply::NoError) msg = networkReason(rep->error(), rep->errorString());
    else if (msg.isEmpty() && rep->error() != QNetworkReply::NoError) msg = rep->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
    if (rep->error() != QNetworkReply::NoError) qWarning("OpenSubtitles: %s: HTTP %d, %s", qUtf8Printable(rep->url().host()), status, qUtf8Printable(rep->errorString()));
    done(status ? status : -2, j, msg);
  });
}
// #174: why OpenSubtitles could not be reached, in words
QString Subs::networkReason(int code, const QString &text) {
  switch (code) {
    case QNetworkReply::HostNotFoundError: return tr("The address api.opensubtitles.com was not found. Some internet providers block it: another DNS server (such as 1.1.1.1) or a VPN can help.");
    case QNetworkReply::RemoteHostClosedError: return tr("The connection was broken off each time. Try again in a moment.");
    case QNetworkReply::ConnectionRefusedError: return tr("The connection was refused. A firewall, or your internet provider, may block api.opensubtitles.com.");
    case QNetworkReply::TimeoutError: case QNetworkReply::OperationCanceledError: return tr("OpenSubtitles did not answer in time.");
    case QNetworkReply::SslHandshakeFailedError: return tr("No secure connection was possible. A virus scanner, or your internet provider, may be in between.") + " (" + text + ")";
    default: return text;
  }
}
QVariantMap Subs::error(int status, const QString &message, const QVariant &json) const {
  const QString e = message == "nokey" ? "nokey" : status == 401 ? (message.contains("token", Qt::CaseInsensitive) ? "login" : "auth")
                  : status == 406 ? "limit" : status == 429 ? "busy" : status > 0 ? "server" : "network";
  const QVariantMap j = json.toMap();
  return { { "error", e }, { "message", message }, { "status", status }, { "reset", j.value("reset_time_utc", j.value("reset_time")) } };
}
QString Subs::errorText(const QVariantMap &r, const QVariantMap &texts) const {
  const QString e = r["error"].toString(), msg = r["message"].toString().trimmed();
  QString t = texts.value(e).toString();
  if (t.isEmpty()) return msg.isEmpty() ? texts.value("network").toString() : msg;
  if (e == "server") return t + " (HTTP " + r["status"].toString() + (msg.isEmpty() ? QString() : ": " + msg) + ")";
  return e == "network" && !msg.isEmpty() ? t + " " + msg : t;
}
static bool ok(int status) { return status >= 200 && status < 300; }

void Subs::search(const QString &query, const QString &langs, const QString &src) {
  QMap<QString, QString> p;   // (sorted, lower case and with + for spaces: OpenSubtitles redirects every other form)
  // OpenSubtitles file hash: size + the 64-bit sums of the first and last 64 KB (subtitles synced to this exact file)
  if (!src.isEmpty() && !URL_RE.match(src).hasMatch()) {
    QFile f(src); const qint64 size = f.size(), chunk = 65536;
    if (size >= chunk && f.open(QIODevice::ReadOnly)) {
      QByteArray buf = f.read(chunk); f.seek(size - chunk); buf += f.read(chunk);
      quint64 h = quint64(size);
      for (int i = 0; i + 8 <= buf.size(); i += 8) { quint64 v; memcpy(&v, buf.constData() + i, 8); h += v; }
      p["moviehash"] = QString("%1").arg(h, 16, 16, QChar('0'));
    }
  }
  if (!query.isEmpty()) p["query"] = query.left(200).toLower();
  if (!langs.isEmpty()) { QStringList l = langs.toLower().split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts); l.sort(); p["languages"] = l.join(","); }
  p["order_by"] = "download_count";
  QStringList q; for (auto i = p.cbegin(); i != p.cend(); ++i) q << i.key() + "=" + QString::fromLatin1(QUrl::toPercentEncoding(i.value(), ", ")).replace(' ', '+');
  api("GET", "/subtitles?" + q.join("&"), {}, [=](int status, const QVariant &j, const QString &msg) {
    if (status == 401 && !m_token.isEmpty()) { endSession("the login was refused (" + msg + ")"); return search(query, langs, src); }   // (searching works without a login)
    if (!ok(status)) return emit searched(error(status, msg, j));
    QVariantList out;
    for (const QVariant &d : j.toMap()["data"].toList()) {
      const QVariantMap a = d.toMap()["attributes"].toMap();
      const QVariantList files = a["files"].toList(); if (files.isEmpty()) continue;
      const QVariantMap f = files[0].toMap(), fd = a["feature_details"].toMap();
      out << QVariantMap{ { "fileId", f["file_id"] }, { "name", a["release"].toString().isEmpty() ? f["file_name"] : a["release"] }, { "file", f["file_name"] },
                          { "lang", a["language"] }, { "downloads", a["download_count"] }, { "hi", a["hearing_impaired"].toBool() },
                          { "match", a["moviehash_match"].toBool() }, { "title", fd["title"].toString().isEmpty() ? fd["movie_name"] : fd["title"] }, { "year", fd["year"] } };
      if (out.size() >= 60) break;
    }
    emit searched({ { "results", out } });
  });
}

void Subs::download(int fileId, const QString &src, const QString &lang) {
  if (m_token.isEmpty() && !m_pass.isEmpty())
    return relogin([=](const QVariantMap &e) { if (e.isEmpty()) download(fileId, src, lang); else { m_again = false; emit downloaded(e); } });
  if (m_token.isEmpty()) return emit downloaded({ { "error", "login" } });   // OpenSubtitles only allows downloads with a (free) account
  api("POST", "/download", { { "file_id", fileId } }, [=](int status, const QVariant &j, const QString &msg) {
    // #121: OpenSubtitles no longer accepts the saved login: you are logged out, with a message to log in again
    if (status == 401 && !m_token.isEmpty() && !m_pass.isEmpty() && !m_again) {
      m_again = true; endSession("the login was refused (" + msg + ")");
      return download(fileId, src, lang);
    }
    m_again = false;
    if (status == 401 && !m_token.isEmpty()) {
      dropSession("the login was refused (" + msg + ")");
      return emit downloaded({ { "error", "expired" }, { "message", msg } });
    }
    if (!ok(status)) return emit downloaded(error(status, msg, j));
    const QVariantMap r = j.toMap();
    if (r["link"].toString().isEmpty()) return emit downloaded({ { "error", "network" }, { "message", msg } });
    QNetworkRequest req{ QUrl(r["link"].toString()) }; req.setTransferTimeout(30000);
    send(req, "GET", {}, [=](QNetworkReply *rep) {
      if (rep->error() != QNetworkReply::NoError) return emit downloaded({ { "error", "network" }, { "message", networkReason(rep->error(), rep->errorString()) } });
      const QByteArray data = rep->readAll();
      const auto em = QRegularExpression(R"(\.(srt|vtt|ass|ssa|sub)$)", QRegularExpression::CaseInsensitiveOption).match(r["file_name"].toString());
      const QString ext = em.hasMatch() ? em.captured(1).toLower() : "srt";
      const bool local = !src.isEmpty() && !URL_RE.match(src).hasMatch();
      const QString name = (local ? QFileInfo(src).completeBaseName() : QString("subtitle")) + "." + (lang.isEmpty() ? "xx" : lang.toLower()) + "." + ext;
      // next to the video when possible (picked up automatically next time), otherwise in the app's data folder
      QStringList dirs; if (local) dirs << QFileInfo(src).absolutePath(); dirs << dataDir() + "/subtitles";
      for (const QString &dir : dirs) {
        QDir().mkpath(dir);
        QString out = dir + "/" + name; int n = 1;
        while (QFileInfo::exists(out)) out = dir + "/" + QString(name).replace(QRegularExpression("(\\.[^.]+)$"), QString("-%1\\1").arg(n++));
        QFile f(out);
        if (f.open(QIODevice::WriteOnly) && f.write(data) == data.size()) return emit downloaded({ { "file", QDir::toNativeSeparators(out) }, { "remaining", r["remaining"] } });
      }
      emit downloaded({ { "error", "write" } });
    });
  });
}

void Subs::saveSession() const {
  QJsonObject o{ { "base", m_base } };
  if (!m_user.isEmpty()) o["user"] = QJsonObject{ { "name", m_user } };
  if (!m_token.isEmpty()) {
    const QByteArray enc = protect(m_token.toUtf8(), true);
#ifdef Q_OS_WIN
    if (!enc.isEmpty()) o["enc"] = QString::fromLatin1(enc.toBase64()); else o["token"] = m_token;
#else
    o["token"] = m_token;
#endif
  }
  if (canKeep() && !m_pass.isEmpty()) {
    const QByteArray enc = protect(m_pass.toUtf8(), true);
    if (!enc.isEmpty()) { o["login"] = m_login; o["pw"] = QString::fromLatin1(enc.toBase64()); }   // (never as it is)
  }
  QSaveFile f(dataDir() + "/opensubtitles.json");   // (whole or not at all: the app can be closed for an update meanwhile)
  if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(o).toJson(QJsonDocument::Compact)); f.commit(); }
}
void Subs::login(const QString &username, const QString &password, bool keep) {
  api("POST", "/login", { { "username", username }, { "password", password } }, [=](int status, const QVariant &j, const QString &msg) {
    if (!ok(status)) return emit loggedIn(error(status, msg, j));
    const QVariantMap r = j.toMap();
    m_token = r["token"].toString(); m_expired = false;
    const bool kept = keep && canKeep(); m_login = kept ? username : QString(); m_pass = kept ? password : QString();
    m_user = r["user"].toMap().value("username", username).toString();
    setBase(r); saveSession(); emit userChanged();
    emit loggedIn({ { "user", m_user } });
  });
}
void Subs::logout() {
  if (!m_token.isEmpty()) api("DELETE", "/logout", {}, [](int, const QVariant &, const QString &) {});
  m_token.clear(); m_user.clear(); m_login.clear(); m_pass.clear(); m_expired = false; m_base = "https://api.opensubtitles.com/api/v1";
  QFile::remove(dataDir() + "/opensubtitles.json");
  emit userChanged();
}

// ---------- subtitle fonts ----------
QVariantList Subs::addFonts(const QVariantList &files) {
  QVariantList out;
  const QString dir = dataDir() + "/fonts"; QDir().mkpath(dir);
  for (const QVariant &v : files) {
    QString src = v.toString(); if (src.startsWith("file:")) src = QUrl(src).toLocalFile();
    QString dst = dir + "/" + QFileInfo(src).fileName(); int n = 1;
    while (QFileInfo::exists(dst)) dst = dir + "/" + QFileInfo(src).completeBaseName() + QString("-%1.").arg(n++) + QFileInfo(src).suffix();
    if (!QFile::copy(src, dst)) continue;
    const int id = QFontDatabase::addApplicationFont(dst);
    const QStringList fam = id < 0 ? QStringList() : QFontDatabase::applicationFontFamilies(id);
    if (fam.isEmpty()) { QFile::remove(dst); continue; }
    out << QVariantMap{ { "name", fam.first() }, { "file", QDir::toNativeSeparators(dst) } };
  }
  return out;
}
void Subs::loadFonts(const QVariantList &fonts) { for (const QVariant &f : fonts) QFontDatabase::addApplicationFont(f.toMap()["file"].toString()); }
void Subs::removeFont(const QString &file) { QFile::remove(file); }
QStringList Subs::systemFonts() const { return QFontDatabase::families(); }
