// System: what the app does with the operating system (v2.x main.js): one running app (files opened while it runs
// go to it), "Set as default player", updates from GitHub releases, and the media keys and media overlay
// (Windows: System Media Transport Controls; MPRIS on Linux and Now Playing on macOS come with their packages).
#pragma once
#include <QLocalServer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QPointF>
#include <QtQml/qqmlregistration.h>

class QWindow;
class QLocalSocket;

class System : public QObject {
  Q_OBJECT
  // one object, made in main() before QML (the context property "System")
  Q_PROPERTY(QString version READ version CONSTANT)
  Q_PROPERTY(bool portable READ portable CONSTANT)
  Q_PROPERTY(bool store READ store CONSTANT)   // the Microsoft Store version (an MSIX package: the Store updates it)
  Q_PROPERTY(QVariantMap update READ update NOTIFY updateChanged)   // { state, info, error, progress }
  // Android (#53): allowed to read the videos and music (elsewhere always); the folders the library starts with there
  Q_PROPERTY(bool mediaAccess READ mediaAccess NOTIFY mediaAccessChanged)
  Q_PROPERTY(QStringList mobileFolders READ mobileFolders CONSTANT)
  Q_PROPERTY(QVariantMap insets READ insets NOTIFY insetsChanged)   // the phone's status / navigation bars over the app (device-independent px)
public:
  explicit System(QObject *parent = nullptr);
  ~System() override;
  static System *instance;
  // at startup: true when another copy runs (the paths were handed to it and this one should quit)
  static bool forwardToRunning(const QStringList &paths, const QVariantMap &opts = {});
  // #176: Settings → Interface → "Open files in a new window". enter() is what a start does then: "" handed over (quit),
  // "main" this is the only Vela, "extra" a window beside the one that runs
  static bool opensNewWindow();
  static QString enter(const QStringList &paths, const QVariantMap &opts);
  Q_INVOKABLE void testFileOpen(const QStringList &files);   // testing (#176): macOS' "open this file"
  static QStringList pathsFromArgs(const QStringList &args);
  static QVariantList sourcesFromArgs(const QStringList &args);   // #128: VLC's command line: [{ src, opts, title }]
  static QVariantMap optionsFromArgs(const QStringList &args);
  void listen(bool extra = false, bool withFiles = false);
  void listenAlone();                                    // "Play in a new window": beside the one that runs, and nothing joins it
  Q_INVOKABLE bool playInNewWindow(const QStringList &files, const QVariantMap &opts = {}) const;   // opts: { src: [":http-referrer=..."] }; false: nothing to play

  QString version() const;
  Q_INVOKABLE QString changelog() const;                 // CHANGELOG.md, built in (#71)
  // #146: a track's name with its language first ("Hindi — 1.targamovies.tw"), from its title and language code (hin, en …)
  Q_INVOKABLE QString languageName(const QString &code) const;
  Q_INVOKABLE QString trackLabel(const QString &label, const QString &lang) const;
  // #159: which graphics card Windows gives Vela (its own per-app setting, Settings → System → Display → Graphics):
  // 0 let Windows decide, 1 power saving, 2 high performance. exe: another program's path (testing)
  Q_INVOKABLE bool setGpuPreference(int pref, const QString &exe = QString()) const;
  Q_INVOKABLE int gpuPreference(const QString &exe = QString()) const;
  Q_INVOKABLE QString testDate() const { return qEnvironmentVariable("VLCR_TEST_DATE"); }   // testing: the date for the holidays
  Q_INVOKABLE static void testLog(const QString &line);   // testing: a line in VLCR_LOG
  Q_INVOKABLE void fileFacts(const QString &path);          // its size and date, read in the background → factsRead (#168)
  Q_INVOKABLE QString withoutPassword(const QString &link) const;   // #177: ftp://name:password@server/… → ftp://name@server/…
  Q_INVOKABLE bool isLink(const QString &text) const;       // a link "Open network stream" takes
  Q_INVOKABLE QString clipboardLinks() const;               // the links on the clipboard, one per line ("": something else) (#170)
  Q_INVOKABLE double fileSize(const QString &path) const;   // bytes (0: none) (#150)
  Q_INVOKABLE QString moveToTrash(const QString &path) const;   // #172: into the Recycle Bin / Trash; where it is now ("": it could not)
  Q_INVOKABLE bool restoreFromTrash(const QString &inTrash, const QString &path) const;   // #172: back where it was (Undo)
  Q_INVOKABLE QString fileTrackLabel(const QString &path) const;   // a subtitle file: the language its name gives (film.en.srt, film.English.forced.srt)
  Q_INVOKABLE QString vlcTrackLabel(const QString &name) const;   // libVLC's "Title - [Language]" the same way
  bool portable() const;
  static bool store();
  QVariantMap update() const { return m_update; }

  Q_INVOKABLE QStringList startPaths() const { return m_startPaths; }
  void setStartPaths(const QStringList &p) { m_startPaths = p; }
  Q_INVOKABLE QVariantMap startOptions() const { return m_startOptions; }   // #128
  void setStartOptions(const QVariantMap &o) { m_startOptions = o; }
  Q_INVOKABLE QVariantList testArgs(const QStringList &args) const { return sourcesFromArgs(QStringList{ "vela" } + args); }   // testing (#128)
  Q_INVOKABLE QString setDefaultPlayer();                // what happened, for the user (already translated keys)
  Q_INVOKABLE void checkUpdates(bool manual);
  Q_INVOKABLE void installUpdate();

  // media keys and the system's media overlay
  Q_INVOKABLE void mediaAttach(QWindow *w);
  Q_INVOKABLE void mediaState(const QString &state, double position = 0, double duration = 0);   // "playing", "paused", "stopped", "closed"; seconds (macOS shows them)
  Q_INVOKABLE void styleWindow(QWindow *w, const QString &kind);   // macOS (#108): "main": the system's window buttons; "pip": over full-screen apps
  Q_INVOKABLE int macFullScreen(QWindow *w) const;   // macOS: 0 no, 1 yes, 2 on its way in or out (the animation)
  Q_INVOKABLE void mediaInfo(const QString &title, const QString &artist, const QString &album, bool music);
  // #61: 0 nothing, 1 keep the computer awake (music), 2 also keep the screen on (video)
  Q_INVOKABLE void keepAwake(int level);
  // #60: the blank cursor at once (a cursor shape changes only when the mouse moves again)
  Q_INVOKABLE void hideCursor(bool on);
  // testing: a mouse move inside a window (Qt event only, the real cursor stays where it is)
  Q_INVOKABLE void testMouseMove(QWindow *w, qreal x, qreal y);
  Q_INVOKABLE void setScrollSpeed(int percent);          // #109: how far a notch of the mouse wheel scrolls a list, against the system's own
  Q_INVOKABLE void testWheel(QWindow *w, qreal x, qreal y, int notches, bool ctrl = false);   // testing: the mouse wheel at this window point
  Q_INVOKABLE void maximize(QWindow *w);   // #134: Windows' own maximise (Qt only gives this frameless window the size of the screen)
  Q_INVOKABLE void keepNormalPlace(QWindow *w);        // #168: a maximised window goes full screen: where it is when it isn't maximised
  Q_INVOKABLE void maximizeAgain(QWindow *w);          // … and back from full screen: maximised, with that place as its normal one
  Q_INVOKABLE void restoreNormal(QWindow *w);   // #134: back from Windows' own maximise (Qt's showNormal left it maximised)
  Q_INVOKABLE void minimize(QWindow *w);   // #129: Windows' own minimise (Qt's kept its own state and could fight the restore)
  // #143: a window's place and size in one step (four separate ones made a resized window tremble), and the cursor on the screen
  Q_INVOKABLE void setGeometry(QWindow *w, int x, int y, int width, int height);
  Q_INVOKABLE QPointF cursorPos() const;
  Q_INVOKABLE void testKey(QWindow *w, int key, const QString &text);   // testing (#143): a key pressed in this window
  Q_INVOKABLE bool testShown(QWindow *w) const;   // testing (#143): whether the system itself shows the window (visible, not minimised)
  Q_INVOKABLE bool testZoomed(QWindow *w) const;   // testing: whether Windows itself has the window maximised (elsewhere: Qt's state)
  Q_INVOKABLE void testRestore(QWindow *w);
  Q_INVOKABLE void setIcon(QWindow *w, const QString &svg);   // the window's icon (the taskbar) from an SVG: the logo in the accent colour
  Q_INVOKABLE QString testIconColor(QWindow *w) const;   // testing: the colour of the icon's circle
  // #131: how long each part of the start took, kept in startup.log in the data folder (the last 30 starts)
  static void startClock();                      // first thing in main()
  Q_INVOKABLE static void mark(const QString &stage);
  Q_INVOKABLE static void writeStartup();        // once the window shows and the start has settled
  Q_INVOKABLE static QString startupLine();
  static bool hasMark(const QString &stage);
  void stopListening() { m_server.close(); m_extra.close(); }    // #131: while closing, a new start no longer hands its files to this one   // testing (#129): what a click on the taskbar button does to a minimised window
  Q_INVOKABLE bool playWav(const QString &file, qreal volume);   // #180: a short 16-bit WAV, through a stream that closes after it; false: not on this system
  Q_INVOKABLE int testSoundStreams() const;   // testing (#180): how many sound streams of this app run in Windows (-1: no sound device, or another system)
  Q_INVOKABLE void testClick(QWindow *w, qreal x, qreal y);   // testing: a left click at this window point
  Q_INVOKABLE void testDrag(QWindow *w, qreal x0, qreal y0, qreal x1, qreal y1);   // testing: press, move in steps, release
  bool mediaAccess() const;
  Q_INVOKABLE void askMediaAccess();                     // Android's question; mediaAccessChanged once answered
  Q_INVOKABLE bool allFilesAccess() const;               // Android 11+: also subtitles and lyrics next to the media
  Q_INVOKABLE void askAllFilesAccess();
  QStringList mobileFolders() const;
  QVariantMap insets() const { return m_insets; }
  Q_INVOKABLE void readInsets(qreal dpr);
  Q_INVOKABLE void setBrightness(double v);   // a phone's player (#53): the screen's brightness 0…1, below 0 the system's               // again after the window changed (rotation)
  bool eventFilter(QObject *o, QEvent *e) override;      // macOS: QFileOpenEvent
signals:
  void factsRead(const QString &path, double size, double modified);   // bytes, ms since 1970 (0: not known)
  void insetsChanged();
  void openMore(const QStringList &paths, const QVariantMap &opts);   // #176: chosen together with the file this window started with
  void openPaths(const QStringList &paths, const QVariantMap &opts);   // from "Open with" / a second start (#128: with VLC options)
  void mediaButton(const QString &button);               // "play", "pause", "next", "previous", "stop"
  void updateChanged();
  void mediaAccessChanged();
private:
  bool m_access = true;
  QVariantMap m_insets{ { "top", 0 }, { "bottom", 0 }, { "left", 0 }, { "right", 0 } };
  void setUpdate(const QString &state, const QString &error = {});
  QLocalServer m_server;
  // #176: several files opened at once in the Explorer come as a start each: the first makes the window, and for a moment
  // it takes the others in (m_young). m_extra: the name an extra window listens on meanwhile. m_link: from an extra window
  // to the main one, to take its place when it closes, and to close together for an update.
  QLocalServer m_extra;
  QTimer m_young;
  bool m_isYoung = false, m_gotFile = false;
  QLocalSocket *m_link = nullptr;
  QList<QLocalSocket *> m_links;
  QStringList m_asked; QTimer m_askedTimer;   // (macOS)
  void serve(QLocalServer *s);
  void linkToMain();
  void quitAll();
  QStringList m_startPaths;
  QVariantMap m_startOptions;
  QNetworkAccessManager m_net;
  QVariantMap m_update{ { "state", "idle" } };
  void *m_smtc = nullptr;                                // ISystemMediaTransportControls
  qint64 m_token = 0;
  int m_awake = 0;
  quint32 m_awakeId = 0;                                 // macOS power assertion / Linux inhibit cookie
  bool m_cursorHidden = false;
};
