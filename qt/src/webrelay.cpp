// WebRelay (#163): see webrelay.h
#include "webrelay.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace {
// one request of libVLC: the pieces of the stream from where it asked, until it hangs up (a seek is a new request)
class Conn : public QObject {
public:
  Conn(QTcpSocket *s, QNetworkAccessManager *net) : QObject(s), m_s(s), m_net(net) {
    connect(s, &QTcpSocket::readyRead, this, [this]() { request(); });
    connect(s, &QTcpSocket::bytesWritten, this, [this]() { next(); });
    connect(s, &QTcpSocket::disconnected, this, [this]() { drop(); m_s->deleteLater(); });
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this]() { next(); });
  }
  ~Conn() override {
    drop();
    // (nothing reads it any more: what it kept goes after a while, unless libVLC comes back for it)
    if (m_counted && --m_src->conns == 0 && m_net) {
      std::weak_ptr<RelaySource> w = m_src;
      QTimer::singleShot(30000, m_net, [w]() { if (const auto s = w.lock(); s && s->conns == 0) s->store.clear(); });
    }
  }
private:
  void drop() { m_done = true; m_retry.stop(); if (m_r) { QNetworkReply *r = m_r; m_r = nullptr; r->disconnect(this); r->abort(); r->deleteLater(); } }
  void refuse(int code) {
    m_done = true;
    m_s->write("HTTP/1.1 " + QByteArray::number(code) + " Error\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    m_s->disconnectFromHost();
  }
  void request() {
    if (m_src || m_done) { m_s->readAll(); return; }
    m_in += m_s->readAll();
    if (m_in.size() > 65536) return refuse(400);
    const qsizetype e = m_in.indexOf("\r\n\r\n"); if (e < 0) return;
    static const QRegularExpression first("^(GET|HEAD) /([0-9a-f]+)[^ ]* HTTP/1\\.[01]\\r?$", QRegularExpression::MultilineOption);
    static const QRegularExpression range("^Range:\\s*bytes=(\\d+)-(\\d*)\\s*$", QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    const QString head = QString::fromLatin1(m_in.left(e));
    const auto m = first.match(head);
    if (!m.hasMatch()) return refuse(400);
    m_src = WebRelay::self().source(m.captured(2).toLatin1());
    if (!m_src) return refuse(404);
    m_headOnly = m.captured(1) == "HEAD";
    if (!m_src->text.isEmpty()) {
      m_done = true;
      m_s->write("HTTP/1.1 200 OK\r\nContent-Type: application/vnd.apple.mpegurl\r\nContent-Length: " + QByteArray::number(m_src->text.size()) + "\r\nConnection: close\r\n\r\n");
      if (!m_headOnly) m_s->write(m_src->text);
      m_s->disconnectFromHost(); return;
    }
    if (const auto g = range.match(head); g.hasMatch()) { m_ranged = true; m_pos = g.captured(1).toLongLong(); if (!g.captured(2).isEmpty()) m_end = g.captured(2).toLongLong() + 1; }
    m_counted = true; m_src->conns++;
    m_src->pos = m_src->store.loadedTo(m_pos);
    next();
  }
  // what is here already (a jump inside the loaded part)
  void fromStore() {
    if (!m_answered) {
      if (m_src->total <= 0 || m_pos >= m_src->total || m_src->store.at(m_pos).isEmpty()) return;
      m_end = m_end < 0 ? m_src->total.load() : qMin(m_end, m_src->total.load());
      head();
    }
    while (m_pos < m_end && m_s->bytesToWrite() <= m_src->ahead) {
      QByteArray b = m_src->store.at(m_pos); if (b.isEmpty()) break;
      if (m_pos + b.size() > m_end) b.truncate(m_end - m_pos);
      m_s->write(b); m_pos += b.size();
    }
  }
  // the next piece, once there is room for it
  void next() {
    if (m_done || !m_src || m_r || m_retry.isActive() || m_storing) return;
    m_storing = true; fromStore(); m_storing = false;   // (a write can call this again)
    if (m_answered && m_end >= 0 && m_pos >= m_end) { m_done = true; m_s->disconnectFromHost(); return; }   // (all given: what is still in the socket goes out first)
    if (m_s->bytesToWrite() > m_src->ahead) return;
    // (the first piece is small, so the picture is there sooner)
    qint64 to = m_pos + (m_answered ? m_src->chunk : qMin<qint64>(m_src->chunk, 1 << 20));
    if (m_end >= 0) to = qMin(to, m_end);
    if (const qint64 n = m_src->store.nextAfter(m_pos); n > m_pos) to = qMin(to, n);   // (from there on it is here)
    QNetworkRequest q{QUrl(m_src->url)};
    for (const auto &h : std::as_const(m_src->headers)) q.setRawHeader(h.first, h.second);
    q.setRawHeader("Accept-Encoding", "identity");
    q.setRawHeader("Range", "bytes=" + QByteArray::number(m_pos) + "-" + QByteArray::number(to - 1));
    q.setTransferTimeout(10000);
    m_r = m_net->get(q);
    connect(m_r, &QNetworkReply::readyRead, this, [this]() { data(); });
    connect(m_r, &QNetworkReply::finished, this, [this]() { finished(); });
  }
  bool answer() {   // the first piece came: what libVLC gets to hear
    const int st = m_r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (st == 206) {
      static const QRegularExpression cr("bytes (\\d+)-\\d+/(\\d+)");
      const auto m = cr.match(QString::fromLatin1(m_r->rawHeader("Content-Range")));
      if (!m.hasMatch() || m.captured(1).toLongLong() != m_pos) return false;
      if (m_answered) return true;
      const qint64 total = m.captured(2).toLongLong();
      m_src->total = total;
      m_end = m_end < 0 ? total : qMin(m_end, total);
    } else return false;
    m_src->type = m_r->rawHeader("Content-Type");
    head();
    return true;
  }
  void head() {
    const QByteArray type = m_src->type.isEmpty() ? QByteArray("application/octet-stream") : m_src->type;
    QByteArray h = m_ranged ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n";
    h += "Content-Type: " + type + "\r\nAccept-Ranges: bytes\r\nContent-Length: " + QByteArray::number(m_end - m_pos) + "\r\n";
    if (m_ranged) h += "Content-Range: bytes " + QByteArray::number(m_pos) + "-" + QByteArray::number(m_end - 1) + "/" + QByteArray::number(m_src->total.load()) + "\r\n";
    m_s->write(h + "Connection: close\r\n\r\n");
    m_answered = true;
    if (m_headOnly) m_end = m_pos;
  }
  void data() {
    if (m_done || !m_r) return;
    if (!m_ok) { if (!answer()) return; m_ok = true; }
    QByteArray b = m_r->readAll();
    if (m_headOnly) return;
    if (m_pos + b.size() > m_end) b.truncate(m_end - m_pos);
    if (b.isEmpty()) return;
    m_src->store.put(m_pos, b, m_src->keep);
    m_s->write(b); m_pos += b.size(); m_fails = 0;
    m_src->pos = m_src->store.loadedTo(m_pos);
  }
  void finished() {
    if (m_done || !m_r) return;
    data();
    QNetworkReply *r = m_r; m_r = nullptr; r->deleteLater();
    const bool ok = m_ok && r->error() == QNetworkReply::NoError; m_ok = false;
    const int st = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (ok) return next();
    // (refused, 403 or 410, is final: the address has expired, or yt-dlp is too old for the site. Playback asks a new one)
    if (st == 416 || ++m_fails > (st == 403 || st == 410 ? 1 : 5)) {   // (past the end, or it does not come back)
      if (st != 416) m_src->error = st >= 400 ? st : 1;
      if (!m_answered) return refuse(st >= 400 ? st : 502);
      m_done = true; m_s->disconnectFromHost(); return;
    }
    m_retry.start(200 << m_fails);   // 0.4, 0.8 … 6.4 s: from where it was
  }

  QTcpSocket *m_s; QPointer<QNetworkAccessManager> m_net;
  QPointer<QNetworkReply> m_r;
  std::shared_ptr<RelaySource> m_src;
  QByteArray m_in;
  QTimer m_retry;
  qint64 m_pos = 0, m_end = -1;              // m_end: one past the last byte to give (-1: not known yet)
  int m_fails = 0;
  bool m_ranged = false, m_headOnly = false, m_answered = false, m_ok = false, m_done = false, m_counted = false, m_storing = false;
};
}

// ---------- what came in ----------
void RelayStore::put(qint64 pos, const QByteArray &b, qint64 max) {
  QMutexLocker g(&m_lock);
  for (qint64 done = 0; done < b.size();) {
    const qint64 key = (pos + done) / BLOCK; const int from = int((pos + done) % BLOCK);
    const int n = int(qMin<qint64>(b.size() - done, BLOCK - from));
    Block &k = m_blocks[key];
    const int end = k.from + int(k.d.size());
    if (k.d.isEmpty() || from > end || from < k.from) {   // (a part apart from what is here: the newest stays)
      m_size += n - k.d.size(); k.from = from; k.d = b.mid(done, n);
    } else if (from + n > end) { const int more = from + n - end; k.d += b.mid(done + n - more, more); m_size += more; }
    done += n;
  }
  const qint64 here = pos / BLOCK;
  while (m_size > max && m_blocks.size() > 1) {
    const qint64 a = m_blocks.firstKey(), z = m_blocks.lastKey();
    const auto it = m_blocks.find(here - a >= z - here ? a : z);
    m_size -= it->d.size(); m_blocks.erase(it);
  }
}
QByteArray RelayStore::at(qint64 pos) const {
  QMutexLocker g(&m_lock);
  const auto it = m_blocks.constFind(pos / BLOCK); if (it == m_blocks.constEnd()) return {};
  const int o = int(pos % BLOCK) - it->from;
  return o < 0 || o >= it->d.size() ? QByteArray() : it->d.mid(o);
}
qint64 RelayStore::loadedTo(qint64 pos) const {
  QMutexLocker g(&m_lock);
  for (auto it = m_blocks.constFind(pos / BLOCK); it != m_blocks.constEnd(); ++it) {
    const qint64 a = it.key() * BLOCK + it->from, z = a + it->d.size();
    if (a > pos || z <= pos) break;
    pos = z;
    if (z % BLOCK) break;
  }
  return pos;
}
qint64 RelayStore::nextAfter(qint64 pos) const {
  QMutexLocker g(&m_lock);
  for (auto it = m_blocks.lowerBound(pos / BLOCK); it != m_blocks.constEnd(); ++it) if (const qint64 a = it.key() * BLOCK + it->from; a > pos) return a;
  return -1;
}
void RelayStore::clear() { QMutexLocker g(&m_lock); m_blocks.clear(); m_size = 0; }

WebRelay &WebRelay::self() { static WebRelay r; return r; }

bool WebRelay::start() {
  if (m_port) return true;
  if (!m_thread.isRunning()) m_thread.start();
  m_server = new QTcpServer;
  m_server->moveToThread(&m_thread);
  QMetaObject::invokeMethod(m_server, [this]() {
    auto *net = new QNetworkAccessManager(m_server);
    QObject::connect(m_server, &QTcpServer::newConnection, m_server, [this, net]() {
      while (QTcpSocket *s = m_server->nextPendingConnection()) new Conn(s, net);
    });
    if (m_server->listen(QHostAddress::LocalHost)) m_port = m_server->serverPort();
  }, Qt::BlockingQueuedConnection);
  if (!m_port) { m_server->deleteLater(); m_server = nullptr; }
  return m_port != 0;
}

QString WebRelay::add(const QString &url, const QVariantMap &headers, qint64 chunk, qint64 ahead) {
  if (!start()) return {};
  auto s = std::make_shared<RelaySource>();
  s->url = url; s->ahead = ahead; s->keep = ahead * 8;   // (picture: 192 MB, about five minutes at 1080p; sound: 16 MB)
  s->chunk = qMax(qint64(256 << 10), qMin(chunk, qint64(4 << 20)));   // (4 MB at most, also where more is allowed: a failed one costs less)
  static const QList<QByteArray> own = { "range", "host", "accept-encoding", "connection", "content-length" };
  for (auto it = headers.begin(); it != headers.end(); ++it)
    if (!own.contains(it.key().toLatin1().toLower())) s->headers << qMakePair(it.key().toLatin1(), it.value().toString().toUtf8());
  return give(s);
}

QString WebRelay::addList(const QByteArray &m3u8) {
  if (m3u8.isEmpty() || !start()) return {};
  auto s = std::make_shared<RelaySource>(); s->text = m3u8;
  return give(s);
}

QString WebRelay::give(const std::shared_ptr<RelaySource> &s) {
  quint32 r[4]; QRandomGenerator::system()->fillRange(r);
  const QByteArray token = QByteArray(reinterpret_cast<const char *>(r), sizeof r).toHex();
  QMutexLocker g(&m_lock);
  m_sources << qMakePair(token, s);
  while (m_sources.size() > 16) m_sources.removeFirst();   // (a connection keeps its own)
  for (qsizetype i = 0; i + 3 < m_sources.size(); i++) m_sources[i].second->store.clear();   // (only what plays now keeps its data)
  return QString("http://127.0.0.1:%1/%2").arg(m_port).arg(QString::fromLatin1(token));
}

std::shared_ptr<RelaySource> WebRelay::source(const QByteArray &token) {
  QMutexLocker g(&m_lock);
  for (const auto &p : std::as_const(m_sources)) if (p.first == token) return p.second;
  return {};
}

int WebRelay::error(const QString &local) {
  if (!m_port || !local.startsWith(QString("http://127.0.0.1:%1/").arg(m_port))) return 0;
  const auto s = source(local.section('/', -1).toLatin1());
  return s ? s->error.load() : 0;
}

double WebRelay::buffered(const QString &local) {
  if (!m_port || !local.startsWith(QString("http://127.0.0.1:%1/").arg(m_port))) return 0;
  const auto s = source(local.section('/', -1).toLatin1());
  const qint64 t = s ? s->total.load() : 0;
  return t > 0 ? qMin(1.0, double(s->pos.load()) / double(t)) : 0;
}

void WebRelay::stop() {
  if (!m_thread.isRunning()) return;
  if (m_server) { m_server->deleteLater(); m_server = nullptr; }   // (with its connections)
  m_port = 0;
  m_thread.quit(); m_thread.wait(3000);
}
