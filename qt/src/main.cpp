// Vela Player (Qt/QML + libVLC). The interface is QML (qml/), playback is libVLC (vlcplayer.cpp).
#include <QFont>
#include <thread>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "vlcplayer.h"
#include "livesubs.h"
#include <cstdio>
#ifdef _WIN32
#include <process.h>
#include <windows.h>
#else
#include <unistd.h>
#endif
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QEventLoop>
#include <QThread>
#include <QDebug>
#include <QScreen>
#include <QTimer>

#include <QFile>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLockFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QQmlEngine>
#include "system.h"
#include "crashlog.h"
#ifdef Q_OS_ANDROID
#include "android.h"
#endif

// Vela Player was called VLC Redesign up to 3.0.7: on the first start under the new name its data folder (settings,
// library, playlists, positions, bookmarks) is copied over. Copied, not moved: an older version still finds its own.
void pacingHook(QQuickWindow *w);   // (vlcplayer.cpp)
#include "vsync.h"
#include "webrelay.h"
static void copyDir(const QString &from, const QString &to) {
  QDir().mkpath(to);
  for (const QFileInfo &f : QDir(from).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
    if (f.isDir()) copyDir(f.absoluteFilePath(), to + "/" + f.fileName());
    else QFile::copy(f.absoluteFilePath(), to + "/" + f.fileName());
  }
}
static void takeOverOldName() {
  if (qEnvironmentVariableIsSet("VLCR_USER_DATA")) return;
  QCoreApplication::setApplicationName("VLC Redesign 3"); QCoreApplication::setOrganizationName("VLC Redesign");
  QString old = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  // the Flatpak had another ID then: its data is in that app's own folder (reachable through --filesystem=host)
  if (qEnvironmentVariableIsSet("FLATPAK_ID") && !QFileInfo::exists(old + "/settings.json"))
    old = QDir::homePath() + "/.var/app/io.github.stanotermans.VLCRedesign/data/VLC Redesign/VLC Redesign 3";
  QCoreApplication::setApplicationName("Vela Player"); QCoreApplication::setOrganizationName("Vela Player");
  const QString now = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  if (!QFileInfo::exists(now) && QFileInfo::exists(old + "/settings.json")) copyDir(old, now);
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
// #88: GNOME keeps the cursor theme in its own settings; X11 programs read XCURSOR_THEME / XCURSOR_SIZE
static QByteArray gsetting(const char *key) {
  QByteArray out;
  if (FILE *f = popen((QByteArray("gsettings get org.gnome.desktop.interface ") + key + " 2>/dev/null").constData(), "r")) {
    char buf[256]; while (fgets(buf, sizeof buf, f)) out += buf;
    pclose(f);
  }
  return out.trimmed().replace('\'', "");
}
static void gnomeCursor() {
  if (!qgetenv("XDG_CURRENT_DESKTOP").toLower().contains("gnome")) return;
  if (!qEnvironmentVariableIsSet("XCURSOR_THEME")) { const QByteArray t = gsetting("cursor-theme"); if (!t.isEmpty()) qputenv("XCURSOR_THEME", t); }
  if (!qEnvironmentVariableIsSet("XCURSOR_SIZE")) { const QByteArray s = gsetting("cursor-size"); if (s.toInt() > 0) qputenv("XCURSOR_SIZE", s); }
}
#endif

// Settings → General → Interface size: the whole interface is scaled by Qt, so it is read before the app starts
static void applyInterfaceSize() {
  QCoreApplication::setApplicationName("Vela Player"); QCoreApplication::setOrganizationName("Vela Player");
  const QString dir = qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
  QFile f(dir + "/settings.json");
  if (!f.open(QIODevice::ReadOnly)) return;
  const double s = QJsonDocument::fromJson(f.readAll()).object()["uiScale"].toDouble(100);
  if (s >= 75 && s <= 150 && s != 100 && !qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) qputenv("QT_SCALE_FACTOR", QByteArray::number(s / 100));
}

int main(int argc, char *argv[]) {
  System::startClock();   // #131
  // the portable Windows version (a file "portable" next to the program) keeps its data in "data" next to it
  {
    const QString exe = QString::fromLocal8Bit(argv[0]);
    const QString dir = exe.contains('\\') || exe.contains('/') ? QFileInfo(exe).absolutePath() : QDir::currentPath();
    if (QFile::exists(dir + "/portable") && !qEnvironmentVariableIsSet("VLCR_USER_DATA")) qputenv("VLCR_USER_DATA", QString(dir + "/data").toUtf8());
  }
  takeOverOldName();
  applyInterfaceSize();
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
  gnomeCursor();
#endif
  QGuiApplication app(argc, argv);
  System::mark("app");
#ifdef Q_OS_ANDROID
  Android::loadTestEnv();
#endif
  app.setApplicationVersion(VLCR_VERSION);
  app.setApplicationName("Vela Player");
  app.setOrganizationName("Vela Player");
  installCrashLog(qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + "/crash.log");
  QQuickStyle::setStyle("Basic");
// (#96: no see-through window on Linux: with some drivers everything came out transparent; WindowFrame.corner rounds
// the corners with a window mask instead)
#ifdef Q_OS_WIN
  QFont f("Segoe UI Variable Text"); f.setPixelSize(13); app.setFont(f);   // v2.x: 13px "Segoe UI Variable Text"
#endif
  // one running app: files opened while it runs ("Open with", a double-click) go to it
  System sys;
  const QStringList paths = System::pathsFromArgs(app.arguments());
  const QVariantMap argOpts = System::optionsFromArgs(app.arguments());   // #128
  const bool testing = qEnvironmentVariableIsSet("VLCR_SHOT") && !qEnvironmentVariableIsSet("VLCR_SERVER");   // (#131: the tests of the hand-over set VLCR_SERVER)
  // #150: --convert <file> (the Explorer's "Compress or convert with Vela Player"): only that dialog, in a window of its own
  const int convertAt = app.arguments().indexOf("--convert");
  const QString convertFile = convertAt > 0 && convertAt + 1 < app.arguments().size() ? QDir::toNativeSeparators(QFileInfo(app.arguments()[convertAt + 1]).absoluteFilePath()) : QString();
  bool extraWindow = false;   // #176: a window beside the one that runs
  if (!testing && convertFile.isEmpty()) {
    if (!paths.isEmpty() && app.arguments().contains("--new-window")) {   // "Play in a new window", whatever the setting says
      extraWindow = true;
      sys.listenAlone();
    } else if (!paths.isEmpty() && System::opensNewWindow()) {
      // (files opened together start at the same moment: one after another, so that the first makes the window and the rest join it)
      QLockFile turn(qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + "/window.lock");
      turn.tryLock(15000);
      const QString as = System::enter(paths, argOpts);
      if (as.isEmpty()) return 0;
      extraWindow = as == "extra";
      sys.listen(extraWindow, true);
    } else {
      if (System::forwardToRunning(paths, argOpts)) return 0;
      sys.listen(false, !paths.isEmpty());
    }
  }
#ifdef Q_OS_WIN
  if (convertFile.isEmpty())   // (the convert window needs neither)
  // #142: libVLC's DLLs (and the plugins nearly every film needs) are read from disk while Qt builds the window, instead
  // of after it. Right after a boot that reading took 1–3 seconds (nothing in memory yet, a virus scanner checking each
  // file), and it came on top of the window's own start. The player loads the same DLLs later and finds them loaded.
  {
    // (and Qt's own files that building the window loads one by one: its QML modules, controls, plugins. Right after a boot
    // that took 5 of the 6 seconds before the window; read here in parallel, the window finds them in memory, #142)
    std::thread([]() {
      const QString app = QCoreApplication::applicationDirPath();
      QByteArray buf(1 << 20, Qt::Uninitialized);
      const auto readAll = [&](const QString &path) { QFile f(path); if (f.open(QIODevice::ReadOnly)) while (f.read(buf.data(), buf.size()) > 0) {} };
      for (const char *d : { "qml/QtQuick", "qml/QtQml", "qml/QtMultimedia", "qml/Qt", "qml/QML", "platforms", "styles", "imageformats", "iconengines",
                             "multimedia", "generic", "networkinformation", "tls", "texttospeech", "qml" }) {
        QDirIterator it(app + "/" + d, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) readAll(it.next());
      }
      QDirIterator it(app, { "*.dll" }, QDir::Files);
      while (it.hasNext()) readAll(it.next());
      System::mark("Qt files read");
    }).detach();
    const QString vlc = qEnvironmentVariable("VLCR_VLC", QCoreApplication::applicationDirPath() + "/vlc");
    std::thread([vlc]() {
      for (const char *dll : { "libvlccore.dll", "libvlc.dll" }) {
        const QString n = QDir::toNativeSeparators(vlc + "/" + dll);
        LoadLibraryExW(reinterpret_cast<const wchar_t *>(n.utf16()), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
      }
      System::mark("libVLC preloaded");
      static const char *const warm[] = { "codec/libd3d11va_plugin.dll", "codec/libdxva2_plugin.dll", "video_chroma/libi420_nv12_plugin.dll", "codec/libavcodec_plugin.dll", "demux/libmkv_plugin.dll", "demux/libmp4_plugin.dll", "demux/libes_plugin.dll",
        "packetizer/libpacketizer_h264_plugin.dll", "packetizer/libpacketizer_hevc_plugin.dll", "audio_output/libmmdevice_plugin.dll",
        "video_output/libvmem_plugin.dll", "video_chroma/libswscale_plugin.dll", "access/libfilesystem_plugin.dll", "codec/libsubsdec_plugin.dll",
        "audio_filter/libscaletempo_plugin.dll" };
      QByteArray buf(1 << 20, Qt::Uninitialized);
      for (const char *w : warm) {   // (read once: the system keeps them in memory for the moment libVLC loads them)
        QFile f(vlc + "/plugins/" + w);
        if (f.open(QIODevice::ReadOnly)) while (f.read(buf.data(), buf.size()) > 0) {}
      }
      // (and Qt's own FFmpeg, which its video output loads when the first picture comes)
      for (const char *w : { "avcodec-61.dll", "avformat-61.dll", "avutil-59.dll", "swscale-8.dll", "swresample-5.dll" }) {
        QFile f(QCoreApplication::applicationDirPath() + "/" + w);
        if (f.open(QIODevice::ReadOnly)) while (f.read(buf.data(), buf.size()) > 0) {}
      }
    }).detach();
  }
#endif
  QObject::connect(&app, &QCoreApplication::aboutToQuit, &sys, &System::stopListening);   // #131
  app.installEventFilter(&sys);   // (#105: files from Finder)
  sys.setStartPaths(paths);
  sys.setStartOptions(argOpts);
  // #104: a shortcut set to "Run: Maximized" (Windows passes that along), or --maximized: the window starts maximised
  bool startMax = app.arguments().contains("--maximized");
#ifdef Q_OS_WIN
  { STARTUPINFOW si{}; si.cb = sizeof si; GetStartupInfoW(&si);
    if ((si.dwFlags & STARTF_USESHOWWINDOW) && si.wShowWindow == SW_SHOWMAXIMIZED) startMax = true; }
#endif


  // testing: VLCR_SCREEN must be there (Windows sometimes knows a screen's name a moment later): never on another screen
  if (const QString want = qEnvironmentVariable("VLCR_SCREEN"); !want.isEmpty()) {
    auto there = [&want]() { for (QScreen *sc : QGuiApplication::screens()) if (sc->name() == want) return true; return false; };
    for (int i = 0; i < 50 && !there(); i++) { QCoreApplication::processEvents(QEventLoop::AllEvents, 50); QThread::msleep(50); }
    if (!there()) {
      QStringList names; for (QScreen *sc : QGuiApplication::screens()) names << sc->name();
      qCritical().noquote() << "VLCR_SCREEN" << want << "not found, only:" << names.join(", ");
      return 3;
    }
  }
  auto *engine = new QQmlApplicationEngine;
  engine->rootContext()->setContextProperty("qtVersion", QString(qVersion()));
  engine->rootContext()->setContextProperty("System", &sys);
  engine->rootContext()->setContextProperty("startMaximized", startMax);
  auto *ctx = engine->rootContext();
  ctx->setContextProperty("extraWindow", extraWindow);
  ctx->setContextProperty("startFolder", qEnvironmentVariable("VLCR_FOLDER"));
  ctx->setContextProperty("autoPlay", qEnvironmentVariable("VLCR_PLAY"));
  // testing: VLCR_OPEN=settings[:<page>] opens a window at start; VLCR_SHOT=<file.png> saves the window after
  // VLCR_SHOT_MS (default 6000) and quits; VLCR_LOG=<file> receives measurements
  ctx->setContextProperty("openAtStart", qEnvironmentVariable("VLCR_OPEN"));
  ctx->setContextProperty("shotPath", qEnvironmentVariable("VLCR_SHOT"));
  ctx->setContextProperty("shotMs", qEnvironmentVariableIsSet("VLCR_SHOT_MS") ? qEnvironmentVariableIntValue("VLCR_SHOT_MS") : 6000);
  // testing: VLCR_SCREEN=<name, e.g. \.\DISPLAY3> opens the window on that screen (tests away from the main screen)
  ctx->setContextProperty("testScreen", qEnvironmentVariable("VLCR_SCREEN"));
  ctx->setContextProperty("ttsEngine", qEnvironmentVariable("VLCR_TTS_ENGINE"));   // testing (#138): "mock" speaks without sound
  QObject::connect(engine, &QQmlApplicationEngine::objectCreationFailed, &app, []() { QCoreApplication::exit(1); }, Qt::QueuedConnection);
  ctx->setContextProperty("convertFile", convertFile);
  engine->loadFromModule("VLCR", convertFile.isEmpty() ? "Main" : "ConvertApp");
  System::mark("interface loaded");
  // #131: the first picture of the window, and the start written down a few seconds later (libVLC and the library come in between)
  if (!engine->rootObjects().isEmpty())
    if (auto *w = qobject_cast<QQuickWindow *>(engine->rootObjects().first())) {
      pacingHook(w);   // (testing, #140)
      const bool withFiles = !paths.isEmpty();
      QObject::connect(w, &QQuickWindow::frameSwapped, &app, [withFiles]() {
        static bool once = false; if (once) return; once = true;
        System::mark("window shown");
        // (written once libVLC has started too, which can take long on a slow start: at most 90 seconds)
        auto *t = new QTimer(qApp); t->setInterval(1000);
        // (#142: started with a file, also once its first frame shows, at most 20 seconds: the time until it plays counts too)
        QObject::connect(t, &QTimer::timeout, qApp, [t, withFiles, n = 0]() mutable {
          if (++n < 4 || (!System::hasMark("libVLC started") && n < 90)) return;
          if (withFiles && !System::hasMark("first frame") && n < 20) return;
          System::writeStartup(); t->deleteLater();
        });
        t->start();
      }, Qt::QueuedConnection);
    }
  const int code = app.exec();
  VSync::stop();   // (#140)
  WebRelay::self().stop();   // (#163)
  delete engine;   // the library and the settings are saved here
  // a network stream that stalls can keep libVLC's stop busy: end now instead of unloading libVLC under it
  if (VlcPlayer::stopsPending() || LiveSubs::pending()) { fflush(nullptr); _exit(code); }
  return code;
}
