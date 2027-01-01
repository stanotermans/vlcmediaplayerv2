#include "system.h"
#ifdef Q_OS_MACOS
#include <IOKit/pwr_mgt/IOPMLib.h>
#include "mac.h"
#endif
#ifdef Q_OS_ANDROID
#include "android.h"
#endif
#ifdef VLCR_DBUS
#include <QDBusInterface>
#include <QDBusReply>
#endif
#include <QClipboard>
#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>
#include <QDesktopServices>
#include <QDir>
#include <QFileOpenEvent>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QLocalSocket>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QLocale>
#include <QSet>
#include <mutex>
#include <QDateTime>
#include <QElapsedTimer>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>
#include <QWindow>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <QGuiApplication>
#include <QCursor>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QDateTime>
#include <QStyleHints>
#include <QWheelEvent>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#include <wrl.h>
#include <wrl/wrappers/corewrappers.h>
#include <roapi.h>
#include <windows.media.h>
#include <systemmediatransportcontrolsinterop.h>
#include <appmodel.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;
using namespace ABI::Windows::Media;
using namespace ABI::Windows::Foundation;
#endif

static const char *REPO = "stanotermans/vlcmediaplayerv2";
static const char *STORE_ID = "9NZVNDBJ7Q6W";   // Vela Player in the Microsoft Store
System *System::instance = nullptr;
// (testing: VLCR_SERVER gives the tests their own name, away from a Vela that the user has open)
static QString serverName() { if (qEnvironmentVariableIsSet("VLCR_SERVER")) return qEnvironmentVariable("VLCR_SERVER");
                              return "vela-player-" + QString::fromLocal8Bit(qgetenv("USERNAME").isEmpty() ? qgetenv("USER") : qgetenv("USERNAME")); }

System::System(QObject *parent) : QObject(parent) {
  instance = this;
#ifdef Q_OS_WIN
  // #122: the installer that an update downloaded into the temp folder is removed once the new version runs (a few
  // seconds later, when the installer has let go of it; one still in use is tried again at the next start)
  QTimer::singleShot(10000, this, []() {
    QDir t(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
    for (const QString &f : t.entryList({ "Vela-Player-Setup-*.exe", "Vela-Player-Setup-*.exe.part" }, QDir::Files)) QFile::remove(t.filePath(f));
  });
#endif
}
System::~System() {
#ifdef Q_OS_WIN
  if (m_smtc) static_cast<ISystemMediaTransportControls *>(m_smtc)->Release();
#endif
  if (instance == this) instance = nullptr;
}

// ---------- one running app ----------
// #128: VLC's own command line, as browser extensions ("Open in VLC") send it:
//   --http-referrer <page> --http-user-agent <browser> <stream> :meta-title=<episode>
// An option with a value (--name value, --name=value) goes with every source as ":name=value"; ":name=value" after a
// source goes with that source only (as in VLC). Before, the value of --http-referrer (the web page) was queued as a
// source and the stream was asked for without the referrer that such sites require.
QVariantList System::sourcesFromArgs(const QStringList &args) {
  static const QSet<QString> valued = { "http-referrer", "http-user-agent", "user-agent", "meta-title", "meta-artist", "meta-author",
    "meta-description", "meta-url", "sub-file", "input-slave", "start-time", "stop-time", "run-time", "network-caching", "file-caching",
    "live-caching", "disc-caching", "audio-track", "sub-track", "audio-language", "sub-language", "http-proxy", "http-proxy-pwd",
    "input-repeat", "video-title", "adaptive-maxheight", "adaptive-maxwidth", "adaptive-logic", "preferred-resolution", "rate" };
  static const QRegularExpression url("^[a-z][a-z0-9+.-]*://", QRegularExpression::CaseInsensitiveOption);
  QStringList common; QList<QPair<QString, QStringList>> items;
  for (int i = 1; i < args.size(); i++) {
    const QString a = args[i];
    if (a.startsWith("-psn_")) continue;
    if (a.startsWith("--")) {
      QString name = a.mid(2), value; const int eq = name.indexOf('=');
      if (eq > 0) { value = name.mid(eq + 1); name = name.left(eq); }
      else if (valued.contains(name) && i + 1 < args.size()) value = args[++i];
      else continue;   // a switch (--fullscreen, --one-instance, Vela's --maximized): not for the source
      common << ":" + name + "=" + value;
    } else if (a.startsWith(':') && a.size() > 1) {
      if (items.isEmpty()) common << a; else items.last().second << a;
    } else if (url.match(a).hasMatch()) items.append({ a, {} });
    else if (QFileInfo::exists(a)) items.append({ QDir::toNativeSeparators(QFileInfo(a).absoluteFilePath()), {} });
  }
  QVariantList out;
  for (const auto &it : items) {
    const QStringList opts = common + it.second;
    QString title;
    for (const QString &o : opts) if (o.startsWith(":meta-title=")) title = o.mid(12);
    out << QVariantMap{ { "src", it.first }, { "opts", opts }, { "title", title } };
  }
  return out;
}
QStringList System::pathsFromArgs(const QStringList &args) {
  QStringList out;
  for (const QVariant &v : sourcesFromArgs(args)) out << v.toMap()["src"].toString();
  return out;
}
// what goes with the sources: { src: { opts: [":http-referrer=..."], title } }, only for those that have something
QVariantMap System::optionsFromArgs(const QStringList &args) {
  QVariantMap out;
  for (const QVariant &v : sourcesFromArgs(args)) { const QVariantMap m = v.toMap(); if (!m["opts"].toStringList().isEmpty()) out[m["src"].toString()] = m; }
  return out;
}
// "ok": taken; "new": it runs, but wants a window of its own for this (#176); "": none runs, or no answer
static QByteArray handTo(const QString &name, const QStringList &paths, const QVariantMap &opts, bool window, int wait) {
  QLocalSocket s;
  s.connectToServer(name);
  if (!s.waitForConnected(500)) return {};
  // (#128: with the options, as an object; a plain list of paths still works)
  QJsonObject o{ { "paths", QJsonArray::fromStringList(paths) }, { "opts", QJsonObject::fromVariantMap(opts) } };
  if (window) o["window"] = true;
  const QJsonDocument d = opts.isEmpty() && !window ? QJsonDocument(QJsonArray::fromStringList(paths)) : QJsonDocument(o);
  s.write(d.toJson(QJsonDocument::Compact) + "\n");
  s.waitForBytesWritten(1000);
  // #131: only handed over when the running Vela answers. One that is closing (or hangs) took the files and did nothing
  // with them, so the new start ended at once and Vela seemed to take ages to open; now this start goes on by itself.
  const QByteArray r = s.waitForReadyRead(wait) ? s.readAll().trimmed() : QByteArray();
  s.disconnectFromServer();
  System::mark(r == "ok" ? "handed to the running Vela" : r == "new" ? "a window of its own" : "running Vela did not answer");
  return r;
}
bool System::forwardToRunning(const QStringList &paths, const QVariantMap &opts) { return handTo(serverName(), paths, opts, false, 3000) == "ok"; }

// ---------- #176: files in a new window ----------
static QString dataFolder() { return qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)); }
bool System::opensNewWindow() {
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
  return false;
#else
  QFile f(dataFolder() + "/settings.json");   // (read from the file: this runs before QML, and another window may have changed it)
  return f.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(f.readAll()).object()["newWindow"].toBool();
#endif
}
QString System::enter(const QStringList &paths, const QVariantMap &opts) {
  if (handTo(serverName() + "-new", paths, opts, true, 6000) == "ok") return {};
  const QByteArray r = handTo(serverName(), paths, opts, true, 6000);
  return r == "ok" ? QString() : r == "new" ? "extra" : "main";
}
void System::testFileOpen(const QStringList &files) { for (const QString &f : files) { QFileOpenEvent e(f); QCoreApplication::sendEvent(qApp, &e); } }
// #105: on macOS a file opened from Finder arrives as a FileOpen event (also the file the app was started with)
bool System::eventFilter(QObject *o, QEvent *e) {
  if (e->type() == QEvent::FileOpen) {
    auto *f = static_cast<QFileOpenEvent *>(e);
    const QString p = !f->file().isEmpty() ? QDir::toNativeSeparators(f->file()) : f->url().toString();
    if (p.isEmpty()) return true;
    if (opensNewWindow()) {   // #176: macOS gives them all to the app that runs; the ones chosen together come right after each other
      if (!m_isYoung) { m_asked << p; m_askedTimer.start(); return true; }
      m_young.start();
      if (m_gotFile) { QMetaObject::invokeMethod(this, [this, p]() { emit openMore({ p }, {}); }, Qt::QueuedConnection); return true; }
    }
    m_gotFile = true;
    QMetaObject::invokeMethod(this, [this, p]() { emit openPaths({ p }, {}); }, Qt::QueuedConnection);
    return true;
  }
  return QObject::eventFilter(o, e);
}
bool System::playInNewWindow(const QStringList &files, const QVariantMap &opts) const {
  QStringList args{ "--new-window" };
  for (const QString &f : files) if (f.contains("://") || QFileInfo::exists(f)) { args << f; for (const QString &o : opts[f].toStringList()) if (o.startsWith(':')) args << o; }
  if (args.size() < 2) return false;
  if (qEnvironmentVariableIsSet("VLCR_TEST_START")) { testLog("started=" + args.join('|')); return true; }   // (testing: not really)
  // (an AppImage starts itself: the program inside is only there while that one runs)
  return QProcess::startDetached(qEnvironmentVariable("APPIMAGE", QCoreApplication::applicationFilePath()), args);
}
void System::listenAlone() { serve(&m_server); m_gotFile = true; m_isYoung = false; linkToMain(); }
void System::listen(bool extra, bool withFiles) {
  serve(&m_server); serve(&m_extra);
  m_askedTimer.setSingleShot(true); m_askedTimer.setInterval(300);
  connect(&m_askedTimer, &QTimer::timeout, this, [this]() {
    const QStringList files = std::exchange(m_asked, {});
    if (qEnvironmentVariableIsSet("VLCR_TEST_START")) { testLog("started=" + files.join('|')); return; }   // (testing: not really)
    QProcess::startDetached(QCoreApplication::applicationFilePath(), files);
  });
  m_gotFile = withFiles;
#ifdef Q_OS_MACOS
  m_isYoung = true;   // (the file it is started with comes as an event)
#else
  m_isYoung = withFiles;
#endif
  // (counted from the moment the window is there: what waited until then is still taken in)
  m_young.setSingleShot(true); m_young.setInterval(1500);
  connect(&m_young, &QTimer::timeout, this, [this]() { m_isYoung = false; m_extra.close(); });
  if (m_isYoung) QTimer::singleShot(0, this, [this]() { m_young.start(); });
  const QString name = serverName() + (extra ? "-new" : "");
  QLocalServer::removeServer(name);   // a crashed run may have left it
  (extra ? m_extra : m_server).listen(name);
  if (extra) linkToMain();
}
void System::serve(QLocalServer *server) {
  connect(server, &QLocalServer::newConnection, this, [this, server]() {
    while (QLocalSocket *c = server->nextPendingConnection()) {
      // read the whole message once it is complete (up to its newline), and answer "ok" (#131)
      auto take = [this, c](bool closing) {
        if (c->property("link").toBool()) { if (c->readAll().contains("quit")) quitAll(); return; }   // #176
        if (c->property("done").toBool()) return;
        QByteArray data = c->property("buf").toByteArray() + c->readAll();
        if (!data.contains('\n') && !closing) { c->setProperty("buf", data); return; }
        const QJsonDocument d = QJsonDocument::fromJson(data.trimmed());
        if (d.isObject() && d.object()["link"].toBool()) { c->setProperty("link", true); m_links << c; return; }
        c->setProperty("done", true);
        const bool window = d.isObject() && d.object()["window"].toBool(), refuse = window && !m_isYoung;
        if (!closing && !qEnvironmentVariableIsSet("VLCR_TEST_NO_ACK")) { c->write(refuse ? "new\n" : "ok\n"); c->flush(); }   // (testing: a Vela that hangs)
        if (refuse) return;
        const QJsonArray a = d.isObject() ? d.object()["paths"].toArray() : d.array();
        QStringList paths; for (const auto &v : a) paths << v.toString();
        const QVariantMap opts = d.isObject() ? d.object()["opts"].toObject().toVariantMap() : QVariantMap();
        if (window) { m_young.start(); emit openMore(paths, opts); } else emit openPaths(paths, opts);
      };
      connect(c, &QLocalSocket::readyRead, this, [take]() { take(false); });
      connect(c, &QLocalSocket::disconnected, this, [this, take, c]() { take(true); m_links.removeAll(c); c->deleteLater(); });
      if (c->bytesAvailable()) take(false);
    }
  });
}
// an extra window: when the main one closes, this one (or another extra window) takes its place, so that starting Vela
// still brings up a window that is there
void System::linkToMain() {
  if (m_server.isListening()) return;
  auto *s = m_link = new QLocalSocket(this);
  const auto again = [this, s]() {
    if (m_link != s) return;
    m_link = nullptr; s->deleteLater();
    QTimer::singleShot(100 + QCoreApplication::applicationPid() % 16 * 60, this, &System::linkToMain);
  };
  connect(s, &QLocalSocket::connected, s, [s]() { s->write("{\"link\":true}\n"); s->flush(); });
  connect(s, &QLocalSocket::readyRead, this, [s]() { if (s->readAll().contains("quit")) QCoreApplication::quit(); });
  connect(s, &QLocalSocket::disconnected, this, again);
  connect(s, &QLocalSocket::errorOccurred, this, [this, s](QLocalSocket::LocalSocketError e) {
    if (m_link != s || e == QLocalSocket::PeerClosedError) return;   // (that one: disconnected follows)
    m_link = nullptr; s->deleteLater();
    QLocalServer::removeServer(serverName());
    m_server.listen(serverName());
    mark("now the main window");
  });
  s->connectToServer(serverName());
}
// before an update every window closes: the installer can't replace files that are in use
void System::quitAll() {
  if (m_link) { m_link->write("quit\n"); m_link->flush(); }
  for (QLocalSocket *c : std::as_const(m_links)) { c->write("quit\n"); c->flush(); }
  QTimer::singleShot(400, qApp, &QCoreApplication::quit);
}

QString System::version() const { return QCoreApplication::applicationVersion(); }
QString System::languageName(const QString &code) const {
  const QString c = code.trimmed().section('-', 0, 0).section('_', 0, 0);
  if (c.isEmpty() || c.compare("und", Qt::CaseInsensitive) == 0) return {};
  const QLocale::Language l = QLocale::codeToLanguage(c, QLocale::AnyLanguageCode);
  return l == QLocale::AnyLanguage || l == QLocale::C ? QString() : QLocale::languageToString(l);
}
QString System::trackLabel(const QString &label, const QString &lang) const {
  const QString name = languageName(lang), t = label.trimmed();
  if (name.isEmpty()) return t;
  if (t.isEmpty() || t.compare(lang, Qt::CaseInsensitive) == 0 || t.compare(name, Qt::CaseInsensitive) == 0) return name;
  if (t.contains(name, Qt::CaseInsensitive)) return t;   // ("English (SDH)" already says it)
  return name + QStringLiteral(" — ") + t;
}
#ifdef Q_OS_WIN
static const wchar_t *const GPU_KEY = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
static std::wstring gpuExe(const QString &exe) { return QDir::toNativeSeparators(exe.isEmpty() ? QCoreApplication::applicationFilePath() : exe).toStdWString(); }
#endif
bool System::setGpuPreference(int pref, const QString &exe) const {
#ifdef Q_OS_WIN
  const std::wstring name = gpuExe(exe);
  if (pref <= 0) { const LSTATUS r = RegDeleteKeyValueW(HKEY_CURRENT_USER, GPU_KEY, name.c_str()); return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND; }
  const std::wstring data = L"GpuPreference=" + std::to_wstring(qMin(pref, 2)) + L";";
  return RegSetKeyValueW(HKEY_CURRENT_USER, GPU_KEY, name.c_str(), REG_SZ, data.c_str(), DWORD((data.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
#else
  Q_UNUSED(pref); Q_UNUSED(exe); return false;
#endif
}
int System::gpuPreference(const QString &exe) const {
#ifdef Q_OS_WIN
  wchar_t buf[128] = {}; DWORD size = sizeof buf;
  if (RegGetValueW(HKEY_CURRENT_USER, GPU_KEY, gpuExe(exe).c_str(), RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return 0;
  const QString v = QString::fromWCharArray(buf);
  const auto m = QRegularExpression("GpuPreference=(\\d)").match(v);
  return m.hasMatch() ? m.captured(1).toInt() : 0;
#else
  Q_UNUSED(exe); return 0;
#endif
}
void System::testLog(const QString &line) {
  QFile f(qEnvironmentVariable("VLCR_LOG")); if (f.fileName().isEmpty() || !f.open(QIODevice::Append | QIODevice::Text)) return;
  f.write((line + QLatin1Char(10)).toUtf8());
}
// (in the background: a sleeping disk or a network folder can take seconds to answer)
void System::fileFacts(const QString &path) {
  QPointer<System> self(this);
  QThreadPool::globalInstance()->start([self, path]() {
    const QFileInfo f(path); const bool ok = f.isFile();
    const double size = ok ? double(f.size()) : 0, at = ok ? double(f.lastModified().toMSecsSinceEpoch()) : 0;
    QMetaObject::invokeMethod(qApp, [self, path, size, at]() { if (self) emit self->factsRead(path, size, at); }, Qt::QueuedConnection);
  });
}
QString System::withoutPassword(const QString &link) const {
  static const QRegularExpression password("^([a-z][a-z0-9+.-]*://[^/?#:@]*):[^/?#]*@", QRegularExpression::CaseInsensitiveOption);
  return QString(link).replace(password, "\\1@");
}
bool System::isLink(const QString &text) const {
  static const QRegularExpression link("^(https?|rtsp|rtmp|mms|ftp|ftps|ftpes|sftp|smb)://\\S+$", QRegularExpression::CaseInsensitiveOption);   // (#177: files on a server)
  return link.match(text).hasMatch();
}
QString System::clipboardLinks() const {
  const QString text = qEnvironmentVariableIsSet("VLCR_CLIPBOARD") ? qEnvironmentVariable("VLCR_CLIPBOARD")   // (testing)
                     : QGuiApplication::clipboard() ? QGuiApplication::clipboard()->text().left(20000) : QString();
  QStringList out;
  for (const QString &l : text.split('\n')) { const QString t = l.trimmed(); if (t.isEmpty()) continue; if (!isLink(t)) return {}; out << t; }
  return out.size() <= 50 ? out.join('\n') : QString();
}
double System::fileSize(const QString &path) const { const QFileInfo f(path); return f.isFile() ? double(f.size()) : 0; }
QString System::moveToTrash(const QString &path) const {
  if (!QFileInfo(path).isFile()) return QString();
  if (qEnvironmentVariableIsSet("VLCR_TRASH_DIR")) {   // testing: a folder of its own, not the computer's trash
    const QString to = qEnvironmentVariable("VLCR_TRASH_DIR") + "/" + QFileInfo(path).fileName();
    QFile::remove(to);
    return QFile::rename(path, to) ? to : QString();
  }
  QString where;
  return QFile::moveToTrash(path, &where) ? (where.isEmpty() ? QStringLiteral("?") : where) : QString();
}
bool System::restoreFromTrash(const QString &inTrash, const QString &path) const {
  if (inTrash.isEmpty() || inTrash == QLatin1String("?") || QFileInfo::exists(path)) return false;
  return QFile::rename(inTrash, path);
}
QString System::fileTrackLabel(const QString &path) const {
  const QString file = QFileInfo(path).fileName();
  const QStringList parts = QFileInfo(path).completeBaseName().split('.');
  // the language is one of the last parts of the name, after the film's own (film.en.srt, film.eng.forced.srt, film.English.srt)
  for (int i = parts.size() - 1; i >= 1 && i >= parts.size() - 3; --i) {
    const QString p = parts[i].trimmed();
    QString name;
    static const QRegularExpression code(R"(^[A-Za-z]{2,3}([-_][A-Za-z0-9]{2,4})?$)");   // (en, eng, pt-BR, zh_TW)
    if (code.match(p).hasMatch()) name = languageName(p);
    else if (p.size() > 3) { const QLocale::Language l = QLocale::codeToLanguage(p, QLocale::AnyLanguageCode);   // (en-US, pt-BR)
      if (l != QLocale::AnyLanguage && l != QLocale::C) name = QLocale::languageToString(l);
      else for (int k = QLocale::Abkhazian; k <= QLocale::LastLanguage; ++k)   // a name: English, French …
        if (QLocale::languageToString(QLocale::Language(k)).compare(p, Qt::CaseInsensitive) == 0) { name = QLocale::languageToString(QLocale::Language(k)); break; } }
    if (!name.isEmpty()) return name + QStringLiteral(" — ") + file;
  }
  return file;
}
QString System::vlcTrackLabel(const QString &name) const {
  static const QRegularExpression re(R"(^(.*) - \[(.+)\]$)");
  const auto m = re.match(name);
  if (!m.hasMatch()) return name;
  const QString title = m.captured(1).trimmed(), lang = m.captured(2).trimmed();
  if (title.isEmpty() || title.contains(lang, Qt::CaseInsensitive)) return title.isEmpty() ? lang : title;
  return lang + QStringLiteral(" — ") + title;
}
QString System::changelog() const { QFile f(":/qt/qml/VLCR/CHANGELOG.md"); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }
// the portable Windows version has a file "portable" next to the program (and keeps its data there)
bool System::portable() const { return QFile::exists(QCoreApplication::applicationDirPath() + "/portable"); }
// the Microsoft Store version runs as an MSIX package: Windows installs and updates it (VLCR_STORE=1: acts as one, for the tests)
bool System::store() const {
  if (qEnvironmentVariableIsSet("VLCR_STORE")) return qEnvironmentVariableIntValue("VLCR_STORE") != 0;
#ifdef Q_OS_WIN
  static const bool packaged = [] { UINT32 n = 0; return GetCurrentPackageFullName(&n, nullptr) != APPMODEL_ERROR_NO_PACKAGE; }();
  return packaged;
#else
  return false;
#endif
}

// ---------- "Set as default player" ----------
// Windows: apps may not make themselves the default, so open Settings → Default apps, right on Vela Player when the
// installer registered it. Linux: set it with xdg-mime for every type the app's menu entry lists. macOS: no API.
QString System::setDefaultPlayer() {
#ifdef Q_OS_WIN
  // (the Store version: Settings opens right on its package, by its app id)
  wchar_t aumid[APPLICATION_USER_MODEL_ID_MAX_LENGTH] = {}; UINT32 len = APPLICATION_USER_MODEL_ID_MAX_LENGTH;
  if (store() && GetCurrentApplicationUserModelId(&len, aumid) == ERROR_SUCCESS) {
    QDesktopServices::openUrl(QUrl("ms-settings:defaultapps?registeredAUMID=" + QString(QUrl::toPercentEncoding(QString::fromWCharArray(aumid)))));
    return tr("Windows Settings is open. Choose “Set default” at the top (Windows 11), or pick Vela Player for each file type you want.");
  }
  auto has = [](const char *root) { return QSettings(QString(root) + "\\Software\\RegisteredApplications", QSettings::NativeFormat).contains("Vela Player"); };
  const QString where = has("HKEY_CURRENT_USER") ? "registeredAppUser" : has("HKEY_LOCAL_MACHINE") ? "registeredAppMachine" : "";
  QDesktopServices::openUrl(QUrl("ms-settings:defaultapps" + (where.isEmpty() ? QString() : "?" + where + "=VLC%20Redesign")));
  return where.isEmpty()
    ? tr("Windows Settings is open on Default apps. Search for a file type such as .mp4 and choose Vela Player. (The portable version does not appear there; use the installer for that.)")
    : tr("Windows Settings is open. Choose “Set default” at the top (Windows 11), or pick Vela Player for each file type you want.");
#elif defined(Q_OS_MACOS)
  return tr("In Finder, select a video or song, press ⌘I (Get Info), choose Vela Player under “Open with” and click “Change All…”. Do this once for each file type, for example .mp4, .mkv and .mp3.");
#else
  QString desktop;
  for (const QString &d : { QDir::homePath() + "/.local/share/applications", QString("/usr/local/share/applications"), QString("/usr/share/applications") }) {
    const QStringList names = QDir(d).entryList({ "*.desktop" });
    for (const QString &n : names) if (n.contains("vela-player", Qt::CaseInsensitive)) { desktop = d + "/" + n; break; }
    if (!desktop.isEmpty()) break;
  }
  if (desktop.isEmpty()) return tr("Vela Player is not in your app menu yet. Install the .deb, .rpm or Arch package, or add the AppImage to your app menu first (for example with Gear Lever or AppImageLauncher).");
  QFile f(desktop); f.open(QIODevice::ReadOnly);
  const auto m = QRegularExpression("^MimeType=(.*)$", QRegularExpression::MultilineOption).match(QString::fromUtf8(f.readAll()));
  const QStringList types = m.hasMatch() ? m.captured(1).split(';', Qt::SkipEmptyParts) : QStringList();
  if (types.isEmpty()) return tr("Vela Player is not in your app menu yet. Install the .deb, .rpm or Arch package, or add the AppImage to your app menu first (for example with Gear Lever or AppImageLauncher).");
  const int r = QProcess::execute("xdg-mime", QStringList{ "default", QFileInfo(desktop).fileName() } + types);
  return r == 0 ? tr("Done: Vela Player now opens %1 kinds of video and audio files.").arg(types.size())
                : tr("That did not work here (xdg-mime is missing). Choose Vela Player under Default applications in your system settings.");
#endif
}

// ---------- updates (GitHub releases) ----------
static int cmpVer(const QString &a, const QString &b) {
  const QStringList x = QString(a).remove(QRegularExpression("^v")).split('.'), y = QString(b).remove(QRegularExpression("^v")).split('.');
  for (int i = 0; i < 3; i++) { const int p = x.value(i).toInt(), q = y.value(i).toInt(); if (p != q) return p > q ? 1 : -1; }
  return 0;
}
void System::setUpdate(const QString &state, const QString &error) { m_update["state"] = state; m_update["error"] = error; emit updateChanged(); }
void System::checkUpdates(bool manual) {
  const QString st = m_update["state"].toString();
  if (st == "checking" || st == "downloading") return;
  m_update["manual"] = manual;
  setUpdate("checking");
  QNetworkRequest r(QUrl(QString("https://api.github.com/repos/%1/releases/latest").arg(REPO)));
  r.setRawHeader("User-Agent", "vela-player"); r.setRawHeader("Accept", "application/vnd.github+json"); r.setTransferTimeout(20000);
  QNetworkReply *rep = m_net.get(r);
  connect(rep, &QNetworkReply::finished, this, [this, rep]() {
    rep->deleteLater();
    if (rep->error() != QNetworkReply::NoError) return setUpdate("error", rep->errorString());
    const QJsonObject j = QJsonDocument::fromJson(rep->readAll()).object();
    const QString latest = j["tag_name"].toString().remove(QRegularExpression("^v"));
    // the download for this system (the update replaces itself where it can)
    auto find = [&](const QRegularExpression &re) { for (const auto &a : j["assets"].toArray()) if (re.match(a.toObject()["name"].toString()).hasMatch()) return a.toObject(); return QJsonObject(); };
    QJsonObject asset; QString mode = "page";
#ifdef Q_OS_WIN
    if (store()) mode = "store";   // (the Store updates it: the button opens its page there)
    else { asset = portable() ? find(QRegularExpression("Portable-.*\\.(exe|zip)$")) : find(QRegularExpression("Setup-.*x64\\.exe$")); mode = portable() ? "download" : "install"; }
#elif defined(Q_OS_MACOS)
    asset = find(QRegularExpression(QString("mac-%1\\.dmg$").arg(QSysInfo::currentCpuArchitecture() == "arm64" ? "arm64" : "x64"))); mode = "download";
#else
    if (qEnvironmentVariableIsSet("APPIMAGE")) { asset = find(QRegularExpression("\\.AppImage$")); mode = "install"; }
#endif
    if (asset.isEmpty() && mode != "store") mode = "page";
    QVariantMap info{ { "current", version() }, { "latest", latest }, { "newer", cmpVer(latest, version()) > 0 }, { "url", j["html_url"].toString() }, { "mode", mode } };
    if (!asset.isEmpty()) info["asset"] = QVariantMap{ { "name", asset["name"].toString() }, { "url", asset["browser_download_url"].toString() }, { "size", asset["size"].toDouble() } };
    m_update["info"] = info;
    setUpdate(info["newer"].toBool() ? "available" : "latest");
  });
}
void System::installUpdate() {
  const QVariantMap info = m_update["info"].toMap();
  const QVariantMap asset = info["asset"].toMap();
  if (info["mode"].toString() == "store") { QDesktopServices::openUrl(QUrl(QString("ms-windows-store://pdp/?productid=%1").arg(STORE_ID))); setUpdate("page"); return; }
  if (asset.isEmpty()) { QDesktopServices::openUrl(QUrl(info["url"].toString())); setUpdate("page"); return; }
  const QUrl u(asset["url"].toString());
  if (u.scheme() != "https" || u.host() != "github.com" || !u.path().startsWith(QString("/%1/releases/download/").arg(REPO))) { setUpdate("error", "Unexpected download URL"); return; }
  const QString mode = info["mode"].toString();
  const QString dir = mode == "install" ?
#ifdef Q_OS_WIN
    QStandardPaths::writableLocation(QStandardPaths::TempLocation)
#else
    QFileInfo(qEnvironmentVariable("APPIMAGE")).absolutePath()
#endif
    : QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
  const QString file = dir + "/" + QFileInfo(u.path()).fileName();
  auto *out = new QFile(file + ".part");
  if (!out->open(QIODevice::WriteOnly)) { delete out; setUpdate("error", "Cannot write " + file); return; }
  m_update["progress"] = 0.0; setUpdate("downloading");
  QNetworkRequest r(u); r.setRawHeader("User-Agent", "vela-player");
  r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  QNetworkReply *rep = m_net.get(r);
  connect(rep, &QNetworkReply::readyRead, this, [rep, out]() { out->write(rep->readAll()); });
  connect(rep, &QNetworkReply::downloadProgress, this, [this, asset](qint64 got, qint64 total) {
    if (total <= 0) total = qint64(asset["size"].toDouble());
    m_update["progress"] = total > 0 ? double(got) / total : 0.0; emit updateChanged();
  });
  connect(rep, &QNetworkReply::finished, this, [this, rep, out, file, mode]() {
    rep->deleteLater(); out->write(rep->readAll()); out->close();
    if (rep->error() != QNetworkReply::NoError) { out->remove(); delete out; return setUpdate("error", rep->errorString()); }
    QFile::remove(file); out->rename(file); delete out;
    m_update["progress"] = 1.0;
#ifdef Q_OS_WIN
    if (mode == "install") {   // the installer, silent; it starts the new version when it is done
      QProcess::startDetached(file, { "/S", "--force-run" });
      setUpdate("installing"); quitAll(); return;
    }
#else
    if (mode == "install" && qEnvironmentVariableIsSet("APPIMAGE")) {
      QFile(file).setPermissions(QFile(file).permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
      const QString old = qEnvironmentVariable("APPIMAGE"); if (QFileInfo(old).absoluteFilePath() != QFileInfo(file).absoluteFilePath()) QFile::remove(old);
      QProcess::startDetached(file, {}); setUpdate("installing"); quitAll(); return;
    }
#endif
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath()));
    setUpdate("downloaded");
  });
}

// ---------- media keys and the media overlay ----------
void System::mediaAttach(QWindow *w) {
#ifdef Q_OS_WIN
  if (m_smtc || !w) return;
  ComPtr<ISystemMediaTransportControlsInterop> interop;
  if (FAILED(RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Media_SystemMediaTransportControls).Get(), IID_PPV_ARGS(&interop)))) return;
  ISystemMediaTransportControls *smtc = nullptr;
  if (FAILED(interop->GetForWindow(reinterpret_cast<HWND>(w->winId()), IID_PPV_ARGS(&smtc))) || !smtc) return;
  m_smtc = smtc;
  smtc->put_IsEnabled(true); smtc->put_IsPlayEnabled(true); smtc->put_IsPauseEnabled(true);
  smtc->put_IsNextEnabled(true); smtc->put_IsPreviousEnabled(true); smtc->put_IsStopEnabled(true);
  EventRegistrationToken token;
  auto handler = Callback<ITypedEventHandler<SystemMediaTransportControls *, SystemMediaTransportControlsButtonPressedEventArgs *>>(
    [this](ISystemMediaTransportControls *, ISystemMediaTransportControlsButtonPressedEventArgs *args) -> HRESULT {
      SystemMediaTransportControlsButton b;
      if (FAILED(args->get_Button(&b))) return S_OK;
      const char *n = b == SystemMediaTransportControlsButton_Play ? "play" : b == SystemMediaTransportControlsButton_Pause ? "pause"
                    : b == SystemMediaTransportControlsButton_Next ? "next" : b == SystemMediaTransportControlsButton_Previous ? "previous"
                    : b == SystemMediaTransportControlsButton_Stop ? "stop" : nullptr;
      if (n) { const QString s = n; QMetaObject::invokeMethod(this, [this, s]() { emit mediaButton(s); }, Qt::QueuedConnection); }
      return S_OK;
    });
  smtc->add_ButtonPressed(handler.Get(), &token);
  m_token = token.value;
  mediaState("closed");
#elif defined(Q_OS_MACOS)
  Q_UNUSED(w);
  Mac::mediaAttach([this](const QString &b) { QMetaObject::invokeMethod(this, [this, b]() { emit mediaButton(b); }, Qt::QueuedConnection); });
#else
  Q_UNUSED(w);
#endif
}
void System::styleWindow(QWindow *w, const QString &kind) {
#ifdef Q_OS_MACOS
  if (kind == "pip") Mac::pipWindow(w); else Mac::styleWindow(w);
#elif defined(Q_OS_WIN)
  // #143: Windows 11 rounds the corners of a window without a frame only when asked (Windows 10 ignores it)
  if (kind != "pip" || !w || !w->handle()) return;
  const DWORD round = 2;   // DWMWCP_ROUND
  DwmSetWindowAttribute(reinterpret_cast<HWND>(w->winId()), 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof round);
#else
  Q_UNUSED(w); Q_UNUSED(kind);
#endif
}
int System::macFullScreen(QWindow *w) const {
#ifdef Q_OS_MACOS
  return Mac::fullScreen(w);
#else
  return w && w->visibility() == QWindow::FullScreen ? 1 : 0;
#endif
}
void System::mediaState(const QString &state, double position, double duration) {
#ifdef Q_OS_MACOS
  Mac::mediaState(state, position, duration);
#else
  Q_UNUSED(position); Q_UNUSED(duration);
#endif
#ifdef Q_OS_WIN
  if (!m_smtc) return;
  auto *smtc = static_cast<ISystemMediaTransportControls *>(m_smtc);
  smtc->put_PlaybackStatus(state == "playing" ? MediaPlaybackStatus_Playing : state == "paused" ? MediaPlaybackStatus_Paused
                         : state == "stopped" ? MediaPlaybackStatus_Stopped : MediaPlaybackStatus_Closed);
#else
  Q_UNUSED(state);
#endif
}
void System::mediaInfo(const QString &title, const QString &artist, const QString &album, bool music) {
#ifdef Q_OS_WIN
  if (!m_smtc) return;
  ComPtr<ISystemMediaTransportControlsDisplayUpdater> du;
  if (FAILED(static_cast<ISystemMediaTransportControls *>(m_smtc)->get_DisplayUpdater(&du))) return;
  du->ClearAll();
  if (music) {
    du->put_Type(MediaPlaybackType_Music);
    ComPtr<IMusicDisplayProperties> mp;
    if (SUCCEEDED(du->get_MusicProperties(&mp))) {
      mp->put_Title(HStringReference(reinterpret_cast<const wchar_t *>(title.utf16())).Get());
      mp->put_Artist(HStringReference(reinterpret_cast<const wchar_t *>(artist.utf16())).Get());
      ComPtr<IMusicDisplayProperties2> mp2;
      if (SUCCEEDED(mp.As(&mp2))) mp2->put_AlbumTitle(HStringReference(reinterpret_cast<const wchar_t *>(album.utf16())).Get());
    }
  } else {
    du->put_Type(MediaPlaybackType_Video);
    ComPtr<IVideoDisplayProperties> vp;
    if (SUCCEEDED(du->get_VideoProperties(&vp))) vp->put_Title(HStringReference(reinterpret_cast<const wchar_t *>(title.utf16())).Get());
  }
  du->Update();
#elif defined(Q_OS_MACOS)
  Mac::mediaInfo(title, artist, album, music);
#else
  Q_UNUSED(title); Q_UNUSED(artist); Q_UNUSED(album); Q_UNUSED(music);
#endif
}

void System::keepAwake(int level) {
  if (level == m_awake) return;
  m_awake = level;
#ifdef Q_OS_WIN
  SetThreadExecutionState(ES_CONTINUOUS | (level >= 1 ? ES_SYSTEM_REQUIRED : 0) | (level >= 2 ? ES_DISPLAY_REQUIRED : 0));
#elif defined(Q_OS_MACOS)
  if (m_awakeId) { IOPMAssertionRelease(m_awakeId); m_awakeId = 0; }
  if (level) {
    IOPMAssertionID id = 0;
    if (IOPMAssertionCreateWithName(level >= 2 ? kIOPMAssertionTypePreventUserIdleDisplaySleep : kIOPMAssertionTypePreventUserIdleSystemSleep,
                                    kIOPMAssertionLevelOn, CFSTR("Vela Player is playing"), &id) == kIOReturnSuccess) m_awakeId = id;
  }
#elif defined(Q_OS_ANDROID)
  Android::keepScreenOn(level >= 2);   // (music plays on with the screen off)
#elif defined(VLCR_DBUS)
  // the desktop's screensaver / idle inhibition (GNOME, KDE, …; in a Flatpak through org.freedesktop.ScreenSaver)
  QDBusInterface ss("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver");
  if (m_awakeId) { ss.call("UnInhibit", m_awakeId); m_awakeId = 0; }
  if (level && ss.isValid()) {
    const QDBusReply<quint32> r = ss.call("Inhibit", QStringLiteral("Vela Player"), QStringLiteral("Playing media"));
    if (r.isValid()) m_awakeId = r.value();
  }
#endif
}

bool System::mediaAccess() const {
#ifdef Q_OS_ANDROID
  return Android::mediaAccess();
#else
  return true;
#endif
}
// Android answers in its own dialog (or settings page): watch for the change for a minute
void System::askMediaAccess() {
#ifdef Q_OS_ANDROID
  m_access = Android::mediaAccess();
  Android::askMediaAccess();
  auto *t = new QTimer(this); t->setInterval(700); int *n = new int(0);
  connect(t, &QTimer::timeout, this, [this, t, n]() {
    const bool now = Android::mediaAccess();
    if (now != m_access) { m_access = now; emit mediaAccessChanged(); }
    if (now || ++*n > 90) { t->deleteLater(); delete n; }
  });
  t->start();
#endif
}
bool System::allFilesAccess() const {
#ifdef Q_OS_ANDROID
  return Android::allFilesAccess();
#else
  return true;
#endif
}
void System::askAllFilesAccess() {
#ifdef Q_OS_ANDROID
  Android::askAllFilesAccess();
  askMediaAccess();   // (watches for the change)
#endif
}
void System::setBrightness(double v) {
#ifdef Q_OS_ANDROID
  Android::setBrightness(v);
#else
  Q_UNUSED(v)
#endif
}

void System::readInsets(qreal dpr) {
#ifdef Q_OS_ANDROID
  if (dpr <= 0) return;
  Android::readInsets(this, [this, dpr](const QVariantMap &px) {
    if (px.isEmpty()) return;
    QVariantMap m; for (auto i = px.cbegin(); i != px.cend(); ++i) m[i.key()] = qRound(i.value().toDouble() / dpr);
    if (m != m_insets) { m_insets = m; emit insetsChanged(); }
  });
#else
  Q_UNUSED(dpr);
#endif
}
QStringList System::mobileFolders() const {
#ifdef Q_OS_ANDROID
  const QString s = Android::storage();
  return { s + "/Movies", s + "/Music", s + "/Download", s + "/DCIM" };
#else
  return {};
#endif
}

void System::hideCursor(bool on) {
  if (on == m_cursorHidden) return;
  m_cursorHidden = on;
  if (on) QGuiApplication::setOverrideCursor(QCursor(Qt::BlankCursor));
  else QGuiApplication::restoreOverrideCursor();
}

void System::setScrollSpeed(int percent) {
  // Qt Quick scrolls a list by the system's "lines per notch" times 24 pixels (72 on Windows): slow next to other apps (#109)
  static const int base = qMax(1, QGuiApplication::styleHints()->wheelScrollLines());
  QGuiApplication::styleHints()->setWheelScrollLines(qMax(1, qRound(base * qBound(25, percent, 500) / 100.0)));
}

void System::testWheel(QWindow *w, qreal x, qreal y, int notches, bool ctrl) {
  if (!w) return;
  const QPointF local(x, y);
  QWheelEvent e(local, w->mapToGlobal(local), QPoint(), QPoint(0, notches * 120), Qt::NoButton, ctrl ? Qt::ControlModifier : Qt::NoModifier, Qt::NoScrollPhase, false);
  e.setTimestamp(quint64(QDateTime::currentMSecsSinceEpoch()));   // (a list ignores wheel events without a time)
  QCoreApplication::sendEvent(w, &e);
}

// #129: Qt minimises this frameless window by its own state (with "maximised" or "full screen" in it), and on a restore
// from the taskbar Qt and Windows could disagree: the window came back normal, or even minimised again. Windows' own
// minimise leaves it to Windows; the window's own code maximises it again (Main.qml, onVisibilityChanged).
// #134: Qt's own maximise only gives this frameless window the size of the screen; Windows didn't know about it (round
// corners and a gap around it, and minimising forgot it: #129). Asked the way the title bar's button does it.
void System::maximize(QWindow *w) {
  if (!w) return;
#ifdef Q_OS_WIN
  if (w->isVisible() && w->handle()) { PostMessageW(reinterpret_cast<HWND>(w->winId()), WM_SYSCOMMAND, SC_MAXIMIZE, 0); return; }
#endif
  w->showMaximized();
}
// #168: for full screen Qt makes the screen's size the window's own ("normal") one. Maximised again after it, Restore then
// went to a window as large as the screen: it looked as if the buttons did nothing
#ifdef Q_OS_WIN
static RECT g_normalPlace {};
#endif
void System::keepNormalPlace(QWindow *w) {
#ifdef Q_OS_WIN
  g_normalPlace = {};
  WINDOWPLACEMENT p { sizeof p }; if (!w || !w->handle()) return;
  const HWND h = reinterpret_cast<HWND>(w->winId());
  if (!IsZoomed(h) || !GetWindowPlacement(h, &p)) return;
  MONITORINFO m { sizeof m }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m);
  const RECT &r = p.rcNormalPosition;
  if (r.right - r.left >= m.rcMonitor.right - m.rcMonitor.left && r.bottom - r.top >= m.rcMonitor.bottom - m.rcMonitor.top) return;   // (not a place worth keeping)
  g_normalPlace = r;
#else
  Q_UNUSED(w)
#endif
}
void System::maximizeAgain(QWindow *w) {
#ifdef Q_OS_WIN
  WINDOWPLACEMENT p { sizeof p };
  if (w && w->isVisible() && w->handle() && !IsRectEmpty(&g_normalPlace) && GetWindowPlacement(reinterpret_cast<HWND>(w->winId()), &p)) {
    p.rcNormalPosition = g_normalPlace; p.showCmd = SW_SHOWMAXIMIZED; p.flags = 0; g_normalPlace = {};
    SetWindowPlacement(reinterpret_cast<HWND>(w->winId()), &p);
    return;
  }
#endif
  maximize(w);
}
void System::restoreNormal(QWindow *w) {
  if (!w) return;
#ifdef Q_OS_WIN
  if (w->handle() && IsZoomed(reinterpret_cast<HWND>(w->winId()))) { ShowWindow(reinterpret_cast<HWND>(w->winId()), SW_RESTORE); return; }
#endif
  w->showNormal();
}
void System::setIcon(QWindow *w, const QString &svg) {
  if (!w) return;
  QSvgRenderer r(svg.toUtf8());
  if (!r.isValid()) return;
  QIcon icon;
  for (int px : { 16, 20, 24, 32, 40, 48, 64, 128, 256 }) {
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    r.render(&p);
    p.end();
    icon.addPixmap(pm);
  }
  w->setIcon(icon);   // (Windows: the taskbar button and Alt+Tab; a pinned shortcut keeps the program's own icon)
}
QString System::testIconColor(QWindow *w) const {
  if (!w || w->icon().isNull()) return {};
  const QImage img = w->icon().pixmap(64, 64).toImage();
  return img.pixelColor(img.width() / 2, img.height() * 17 / 64).name();   // (inside the circle, above the sail)
}
void System::minimize(QWindow *w) {
  if (!w) return;
#ifdef Q_OS_WIN
  ShowWindow(reinterpret_cast<HWND>(w->winId()), SW_MINIMIZE);
#else
  w->showMinimized();
#endif
}
// ---------- #131: the start's timings ----------
// "before main" is the time from the process's creation to main() (loading the program's DLLs, a virus scanner
// checking them); the others are milliseconds since main() began.
namespace {
QElapsedTimer g_startClock;
qint64 beforeMain = -1;
QList<QPair<QString, qint64>> stages;
bool startupWritten = false;
std::mutex startLock;   // (marks also come from libVLC's start on its worker thread)
}
void System::startClock() {
  g_startClock.start();
#ifdef Q_OS_WIN
  FILETIME created, exited, kernel, user, now;
  if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
    GetSystemTimeAsFileTime(&now);
    auto ms = [](const FILETIME &f) { return ((qint64(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000; };
    beforeMain = ms(now) - ms(created);
  }
#endif
}
void System::mark(const QString &stage) {
  std::lock_guard<std::mutex> g(startLock);
  if (!g_startClock.isValid() || startupWritten) return;
  for (const auto &st : stages) if (st.first == stage) return;   // the first time only
  stages.append({ stage, g_startClock.elapsed() });
}
bool System::hasMark(const QString &stage) {
  std::lock_guard<std::mutex> g(startLock);
  for (const auto &st : stages) if (st.first == stage) return true;
  return false;
}
QString System::startupLine() {
  std::lock_guard<std::mutex> g(startLock);
  QStringList parts;
  if (beforeMain >= 0) parts << QString("before main %1").arg(beforeMain);
  for (const auto &st : stages) parts << QString("%1 %2").arg(st.first).arg(st.second);
  return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") + "  " + QCoreApplication::applicationVersion() + "  " + parts.join(" \u00b7 ") + " (ms)";
}
void System::writeStartup() {
  if (startupWritten || !g_startClock.isValid()) return;
  const QString line = startupLine();
  { std::lock_guard<std::mutex> g(startLock); startupWritten = true; }
  qInfo().noquote() << "Vela Player: start:" << line;
  const QString dir = qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
  QDir().mkpath(dir);
  QFile old(dir + "/startup.log");
  QStringList lines;
  if (old.open(QIODevice::ReadOnly | QIODevice::Text)) lines = QString::fromUtf8(old.readAll()).split('\n', Qt::SkipEmptyParts);
  old.close();
  lines << line;
  while (lines.size() > 30) lines.removeFirst();
  QSaveFile f(dir + "/startup.log");
  if (f.open(QIODevice::WriteOnly | QIODevice::Text)) { f.write((lines.join('\n') + '\n').toUtf8()); f.commit(); }
}

// testing (#129): what a click on the taskbar button does to a minimised window
void System::setGeometry(QWindow *w, int x, int y, int width, int height) {
  if (!w) return;
  const QSize old = w->size(); w->setGeometry(x, y, width, height);
  // #143: a hidden window hears nothing of its new size, also not when it is shown: picture-in-picture opened in the shape
  // of the new video, with what is in it still laid out for the one before
  if (!w->isVisible() && w->size() != old) { QResizeEvent e(w->size(), old); QCoreApplication::sendEvent(w, &e); }
}
QPointF System::cursorPos() const { return QCursor::pos(); }
void System::testKey(QWindow *w, int key, const QString &text) {
  if (!w) return;
  QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier, text), up(QEvent::KeyRelease, key, Qt::NoModifier, text);
  QCoreApplication::sendEvent(w, &down); QCoreApplication::sendEvent(w, &up);
}
bool System::testShown(QWindow *w) const {
  if (!w) return false;
#ifdef Q_OS_WIN
  const HWND h = reinterpret_cast<HWND>(w->winId());
  return IsWindowVisible(h) && !IsIconic(h);
#else
  return w->isVisible() && w->visibility() != QWindow::Minimized;
#endif
}
bool System::testZoomed(QWindow *w) const {
#ifdef Q_OS_WIN
  return w && IsZoomed(reinterpret_cast<HWND>(w->winId()));
#else
  return w && (w->windowStates() & Qt::WindowMaximized);
#endif
}
void System::testRestore(QWindow *w) {
  if (!w) return;
#ifdef Q_OS_WIN
  SendMessageW(reinterpret_cast<HWND>(w->winId()), WM_SYSCOMMAND, SC_RESTORE, 0);
#else
  w->setWindowStates(w->windowStates() & ~Qt::WindowMinimized);
#endif
}
bool System::playWav(const QString &file, qreal volume) {
#ifdef Q_OS_WIN
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly)) return false;
  QByteArray wav = f.readAll();
  const int data = wav.indexOf("data") + 8;
  if (data < 44 || data >= wav.size()) return false;
  auto *s = reinterpret_cast<qint16 *>(wav.data() + data);
  for (qsizetype i = 0, n = (wav.size() - data) / 2; i < n; ++i) s[i] = qint16(s[i] * qBound(0.0, volume, 1.0));
  static QByteArray playing;   // (Windows reads it while it plays)
  PlaySoundW(nullptr, nullptr, 0);
  playing = wav;
  return PlaySoundW(reinterpret_cast<LPCWSTR>(playing.constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#else
  Q_UNUSED(file) Q_UNUSED(volume)
  return false;
#endif
}
int System::testSoundStreams() const {
#ifdef Q_OS_WIN
  ComPtr<IMMDeviceEnumerator> e; ComPtr<IMMDeviceCollection> all; UINT devices = 0;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e))) || FAILED(e->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all))
      || FAILED(all->GetCount(&devices)) || !devices) return -1;
  int running = 0;
  for (UINT i = 0; i < devices; ++i) {
    ComPtr<IMMDevice> d; ComPtr<IAudioSessionManager2> m; ComPtr<IAudioSessionEnumerator> list; int n = 0;
    if (FAILED(all->Item(i, &d)) || FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &m)) || FAILED(m->GetSessionEnumerator(&list)) || FAILED(list->GetCount(&n))) continue;
    for (int j = 0; j < n; ++j) {
      ComPtr<IAudioSessionControl> c; ComPtr<IAudioSessionControl2> c2; DWORD pid = 0; AudioSessionState st;
      if (SUCCEEDED(list->GetSession(j, &c)) && SUCCEEDED(c.As(&c2)) && SUCCEEDED(c2->GetProcessId(&pid)) && pid == GetCurrentProcessId() && SUCCEEDED(c->GetState(&st)) && st == AudioSessionStateActive) ++running;
    }
  }
  return running;
#else
  return -1;
#endif
}
void System::testClick(QWindow *w, qreal x, qreal y) {
  if (!w) return;
  const QPointF local(x, y);
  QMouseEvent p(QEvent::MouseButtonPress, local, local, w->mapToGlobal(local), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(w, &p);
  QMouseEvent r(QEvent::MouseButtonRelease, local, local, w->mapToGlobal(local), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
  QCoreApplication::sendEvent(w, &r);
}

void System::testDrag(QWindow *w, qreal x0, qreal y0, qreal x1, qreal y1) {
  if (!w) return;
  auto send = [w](QEvent::Type t, QPointF p, Qt::MouseButtons b) {
    QMouseEvent e(t, p, p, w->mapToGlobal(p), Qt::LeftButton, b, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &e);
  };
  send(QEvent::MouseButtonPress, QPointF(x0, y0), Qt::LeftButton);
  for (int i = 1; i <= 10; ++i) send(QEvent::MouseMove, QPointF(x0 + (x1 - x0) * i / 10, y0 + (y1 - y0) * i / 10), Qt::LeftButton);
  QMouseEvent r(QEvent::MouseButtonRelease, QPointF(x1, y1), QPointF(x1, y1), w->mapToGlobal(QPointF(x1, y1)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
  QCoreApplication::sendEvent(w, &r);
}

void System::testMouseMove(QWindow *w, qreal x, qreal y) {
  if (!w) return;
  const QPointF local(x, y);
  QMouseEvent e(QEvent::MouseMove, local, local, w->mapToGlobal(local), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
  QCoreApplication::sendEvent(w, &e);
}
