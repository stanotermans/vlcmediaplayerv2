// #150: Compress and Convert with Vela's own FFmpeg: a video to a smaller resolution or under a target size (two
// passes), to another video format, or its sound to an audio file. Runs in the background with progress and cancel.
#pragma once
#include <QObject>
#include <QProcess>
#include <QPointer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class Converter : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(double progress READ progress NOTIFY changed)        // 0…1
  Q_PROPERTY(QString output READ output NOTIFY changed)           // the file being made (or made)
  Q_PROPERTY(QString error READ error NOTIFY changed)
public:
  static QString ffmpeg();   // the program
  explicit Converter(QObject *parent = nullptr);
  ~Converter() override;
  bool busy() const { return m_proc != nullptr; }
  double progress() const { return m_progress; }
  QString output() const { return m_output; }
  QString error() const { return m_error; }
  // what this FFmpeg can make: { mp4, mkv, mov, mp3, m4a, flac, wav } → true / false
  Q_INVOKABLE QVariantMap formats();
  // job: { src, mode: "resolution" | "size" | "video" | "audio", height (0 = as it is), sizeMB, format ("mp4", "mkv", "mov",
  // "mp3", "m4a", "flac", "wav"), fps (0 = as it is), duration (seconds), srcHeight }. Returns the output file, or "" (error).
  Q_INVOKABLE QString start(const QVariantMap &job);
  Q_INVOKABLE void cancel();
  // #150: what a file is, for a file outside the library (the Explorer's menu): { src, name, type: video | audio, duration, height }
  Q_INVOKABLE QVariantMap probe(const QString &file) const;
  // (testing, #150) the FFmpeg arguments a job gives, for each pass
  Q_INVOKABLE QVariantList testArgs(const QVariantMap &job, const QString &out) const;
  // #150: about how large each height of "Smaller" makes the file: a short trial (two bits of 4 s) with the same settings,
  // one height after another in the background; estimated(height, bytes) for each. A new call stops the one before.
  Q_INVOKABLE void estimate(const QVariantMap &job, const QVariantList &heights);
signals:
  void estimated(int height, double bytes);
  void changed();
  void finished(bool ok, const QString &output, const QString &error);
private:
  QList<QStringList> passes(const QVariantMap &job, const QString &out) const;
  void runPass();
  void nextEstimate();
  QPointer<QProcess> m_est;
  QVariantMap m_estJob;
  QList<int> m_estHeights;
  QString m_estFile;
  QPointer<QProcess> m_proc;
  QList<QStringList> m_passes;
  int m_pass = 0;
  double m_duration = 0, m_progress = 0;
  QString m_output, m_error, m_log;
  QVariantMap m_formats;
  bool m_cancelled = false;
};
