// #163: YouTube (and the like) gives a stream only in pieces of a few MB: yt-dlp says so (http_chunk_size). libVLC asks for
// the whole rest of the file at once, which YouTube refuses (403: no sound, or a black picture) or slows down to less than
// the video needs (a picture that freezes while the sound goes on). Those streams go through this relay: a small server on
// this computer only (127.0.0.1, with an address that can't be guessed) that libVLC reads from, which asks for the pieces
// one after the other, some MB ahead, and asks again when one fails. It runs on a thread of its own, so a busy interface
// never holds a stream up.
#pragma once
#include <QMutex>
#include <QString>
#include <QThread>
#include <QVariantMap>
#include <atomic>
#include <memory>

class QTcpServer;

struct RelaySource {
  QString url;
  QByteArray text;                           // or: this playlist itself (.m3u8)
  QList<QPair<QByteArray, QByteArray>> headers;
  qint64 chunk = 0, ahead = 0;               // the most one request may ask, and how far to read ahead
  std::atomic<qint64> pos{0}, total{0};      // up to where the newest connection has it, of how much
  std::atomic<int> error{0};                 // the site gave up on it: the HTTP status (403 …), or 1 (no answer)
};

class WebRelay {
public:
  static WebRelay &self();
  // the address on this computer that gives the stream at url (empty: the relay could not start; use url itself)
  QString add(const QString &url, const QVariantMap &headers, qint64 chunk, qint64 ahead);
  QString addList(const QByteArray &m3u8);   // a playlist Vela wrote itself
  double buffered(const QString &local);     // 0…1: up to where the stream is here (0: not known, or not a stream of the relay)
  int error(const QString &local);           // 0: fine
  void stop();
  std::shared_ptr<RelaySource> source(const QByteArray &token);
private:
  bool start();
  QString give(const std::shared_ptr<RelaySource> &s);
  QMutex m_lock;
  QList<QPair<QByteArray, std::shared_ptr<RelaySource>>> m_sources;   // the newest last; old ones go
  QThread m_thread;
  QTcpServer *m_server = nullptr;
  int m_port = 0;
};
