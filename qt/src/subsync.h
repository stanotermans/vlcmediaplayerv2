// #163 / #174: subtitles in sync with one click. Only when there is speech matters, not what is said, so no Whisper model
// is needed: a small speech detector (Silero, in whisper.cpp; built into the app) goes through the whole file (of a
// stream: ten minutes around playback) in some seconds, and the subtitles are laid over it. All on a thread of its own: stopping never waits.
#pragma once
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <memory>

class QThread;

class SubSync : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool available READ available CONSTANT)
  Q_PROPERTY(bool running READ running NOTIFY changed)
  Q_PROPERTY(double progress READ progress NOTIFY changed)      // 0…1
public:
  explicit SubSync(QObject *parent = nullptr) : QObject(parent) {}
  ~SubSync() override;
  bool available() const;
  bool running() const { return bool(m_job); }
  double progress() const { return m_progress; }
  // src: a file, or a stream's address. at: where playback is; length: the file's (0: not known), both in seconds.
  // cues: [{ s, e }], shown at s / speed + the delay asked for
  Q_INVOKABLE void start(const QString &src, double at, double length, const QVariantList &cues, double speed);
  Q_INVOKABLE void stop();
  // the delay (s) that lays the cues best over the speech between from and to, up to a minute either way
  // (ten minutes, when it is half an hour or more); null: nothing stands out
  Q_INVOKABLE QVariant offset(const QVariantList &cues, const QVariantList &speech, double from, double to, double speed = 1) const;
  Q_INVOKABLE QVariantMap fit(const QVariantList &cues, const QVariantList &speech, double from, double to) const;   // { delay, rate } or empty
signals:
  void changed();
  // null: not found. rate: the subtitles' times are to be multiplied by it first (made for another frame rate). talk: there was speech
  void done(const QVariant &delay, double rate, bool talk);
  void failed(const QString &error);
private:
  struct Job { std::atomic<bool> stop{ false }; QThread *thread = nullptr; };
  std::shared_ptr<Job> m_job;                                   // the one whose answer counts
  QList<std::shared_ptr<Job>> m_all;                            // (also those told to stop, until their thread ends)
  double m_progress = 0;
};
