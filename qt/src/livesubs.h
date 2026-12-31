// #132: live subtitles. Whisper (whisper.cpp, on this computer: nothing leaves it) listens to what is playing and
// writes what is said as subtitles. FFmpeg reads the sound from where playback is (16 kHz mono), a worker thread
// transcribes it a little ahead of playback, piece by piece; a seek outside what is done starts it there. The models
// are downloaded once, from whisper.cpp's page on Hugging Face (checked against their SHA-1), into the data folder.
#pragma once
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

class QNetworkReply;
class QThread;
class QFile;

class LiveSubs : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool available READ available CONSTANT)                      // built with Whisper, and the processor can run it
  Q_PROPERTY(QString unavailableReason READ unavailableReason CONSTANT)
  Q_PROPERTY(QString downloading READ downloading NOTIFY downloadChanged) // the model being downloaded ("" none)
  Q_PROPERTY(double progress READ progress NOTIFY downloadChanged)        // 0…1
  // #174: the bytes so far and in all, bytes per second, and what it does: "connect", "load", "retry" (the connection dropped)
  Q_PROPERTY(double gotBytes READ gotBytes NOTIFY downloadChanged)
  Q_PROPERTY(double totalBytes READ totalBytes NOTIFY downloadChanged)
  Q_PROPERTY(double speed READ speed NOTIFY downloadChanged)
  Q_PROPERTY(QString downloadState READ downloadState NOTIFY downloadChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)
  Q_PROPERTY(double doneUntil READ doneUntil NOTIFY progressChanged)      // seconds of the file transcribed (from where it started)
  Q_PROPERTY(int modelsVersion READ modelsVersion NOTIFY modelsChanged)   // changes when a model was added or removed
  Q_PROPERTY(QString backend READ backend NOTIFY backendChanged)          // active or detected compute backend (e.g. "Vulkan1 (...)" or "CPU")
  Q_PROPERTY(bool usingGpu READ usingGpu NOTIFY backendChanged)
public:
  explicit LiveSubs(QObject *parent = nullptr);
  ~LiveSubs() override;
  static QString ffmpeg();                               // (SubSync too)
  static void ensureBackendsLoaded();                    // (SubSync too: dynamic ggml backends)
  bool available() const;
  QString unavailableReason() const;
  QString downloading() const { return m_downloading; }
  double progress() const { return m_progress; }
  double gotBytes() const { return double(m_got); }
  double totalBytes() const { return double(m_total); }
  double speed() const { return m_speed; }
  QString downloadState() const { return m_state; }
  bool running() const { return m_running; }
  double doneUntil() const { return m_job ? m_job->doneUntil.load() : 0; }
  static bool pending();                                 // #174: Whisper still finishes a piece after a stop (at the end of Vela: don't wait for it)
  int modelsVersion() const { return m_modelsVersion; }
  QString backend() const { return m_backend; }
  bool usingGpu() const { return m_usingGpu; }

  Q_INVOKABLE QVariantList models() const;               // [{ id, label, size (MB), have }]
  Q_INVOKABLE bool hasModel(const QString &id) const;
  Q_INVOKABLE void download(const QString &id);          // → downloadChanged, modelsChanged; error(text) if it fails
  Q_INVOKABLE void cancelDownload();
  Q_INVOKABLE void removeModel(const QString &id);
  // start transcribing src from `from` seconds; lang: "auto" or a code ("en", "nl"…); translate: into English
  Q_INVOKABLE void start(const QString &src, double from, const QString &model, const QString &lang, bool translate);
  Q_INVOKABLE void stop();
  Q_INVOKABLE void setPosition(double sec);              // where playback is: keeps the work a little ahead; a jump far away starts there
  Q_INVOKABLE bool saveSrt(const QString &file, const QVariantList &cues) const;   // [{ s, e, h }] → .srt
  Q_INVOKABLE void probeBackend();                       // detect compute backend off the UI thread (called lazily)
signals:
  void segments(const QVariantList &list);               // [{ s, e, text }] seconds in the file
  void downloadChanged();
  void modelsChanged();
  void runningChanged();
  void progressChanged();
  void backendChanged();
  void error(const QString &text);
  void tooSlow();                                        // #174: this model can't keep up with what plays
  void cleared();                                        // started again somewhere else: earlier text stays valid, this only tells the interface
private:
  // #174: one run of the worker. It stands on its own: Whisper only stops between pieces, with a large model after many
  // seconds, and nothing waits for that. What a stopped run still says is not heard
  struct Job {
    std::atomic<bool> stop{ false };
    std::atomic<double> position{ 0 };   // playback, seconds
    std::atomic<double> jump{ -1 };      // a seek outside what is done: start again here
    std::atomic<double> doneUntil{ 0 };  // (written by the worker)
    std::atomic<double> runStart{ 0 };   // where this run began
    std::mutex lock;
    LiveSubs *owner = nullptr;           // (under the lock: null once LiveSubs is gone)
  };
  static void worker(std::shared_ptr<Job> job, QString src, double from, QString modelPath, QString lang, bool translate);
  static void post(const std::shared_ptr<Job> &job, std::function<void(LiveSubs *)> fn);   // fn in the interface's thread, if this run is still the one
  void setRunning(bool on);
  void setBackend(const QString &name, bool gpu);
  void fetch();                          // the download, from where the .part file ends
  void endDownload(const QString &err, bool done);
  QString modelPath(const QString &id) const;
  QNetworkAccessManager m_net;
  QPointer<QNetworkReply> m_reply;
  std::unique_ptr<QFile> m_file;
  QString m_downloading;
  double m_progress = 0, m_speed = 0;
  qint64 m_got = 0, m_total = 0;
  QString m_state;
  std::unique_ptr<QCryptographicHash> m_hash;
  QList<std::pair<qint64, qint64>> m_samples;   // (ms, bytes) of the last seconds, for the speed
  QElapsedTimer m_clock;
  qint64 m_told = 0;
  int m_tries = 0;
  bool m_cancel = false;
  int m_modelsVersion = 0;
  bool m_running = false;
  QString m_backend;
  bool m_usingGpu = false;
  QThread *m_probeThread = nullptr;     // lazy off-thread backend probe for Settings UI
  std::shared_ptr<Job> m_job;
  double m_lastPos = 0;                 // #174: the last place playback told, and when: a leap is a seek, going on is not
  QElapsedTimer m_lastAt;
};
