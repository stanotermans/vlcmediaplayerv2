// #183: a video, or only its sound, from a link to a file on this computer, with yt-dlp (see ytdlp.h) and Vela's own FFmpeg
// (joins picture and sound, makes the M4A or MP3). First look() tells what there is; then start() gets it. One job each.
// Not in the Microsoft Store version and not on a phone: available() is false there, and nothing starts.
#pragma once
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTemporaryDir>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>

class WebDownload : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool available READ available CONSTANT)
  Q_PROPERTY(bool looking READ looking NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(bool finishing READ finishing NOTIFY changed)       // all is in: joining, converting
  Q_PROPERTY(double progress READ progress NOTIFY changed)       // 0…1
  Q_PROPERTY(double speed READ speed NOTIFY changed)             // bytes a second (0: not known)
public:
  explicit WebDownload(QObject *parent = nullptr) : QObject(parent) {}
  ~WebDownload() override;
  static bool available();
  bool looking() const { return m_proc && !m_busy; }
  bool busy() const { return m_busy; }
  bool finishing() const { return m_finishing; }
  double progress() const { return m_progress; }
  double speed() const { return m_speed; }
  // → looked({ ok, error, title, by, duration, thumb, heights: [{ h, bytes }], soundBytes, langs: [{ lang, original }] })
  Q_INVOKABLE void look(const QString &url, const QString &cookiesFrom = QString());
  // job: { url, mode: "video" | "audio", height (0: the best), lang ("": the site's choice), format ("m4a", "mp3"), dir, bytes
  // (about how much it is, for the progress), cookies } → finished(ok, file, error)
  Q_INVOKABLE void start(const QVariantMap &job);
  Q_INVOKABLE void cancel();
  Q_INVOKABLE QStringList args(const QVariantMap &job, const QString &temp) const;   // (testing too)
signals:
  void changed();
  void looked(const QVariantMap &info);
  void finished(bool ok, const QString &file, const QString &error);
private:
  QProcess *run(const QStringList &args);
  void kill();
  void line(const QByteArray &l);
  QPointer<QProcess> m_proc;
  std::unique_ptr<QTemporaryDir> m_temp;
  void *m_job = nullptr;   // (Windows)
  QByteArray m_out, m_part;
  QString m_file;
  double m_progress = 0, m_speed = 0, m_bytes = 0, m_before = 0, m_now = 0, m_nowTotal = 0;
  bool m_busy = false, m_finishing = false, m_cancelled = false;
};
