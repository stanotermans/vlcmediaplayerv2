#include "livesubs.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QNetworkReply>
#include <QTimer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <thread>
#include <vector>
#ifdef VLCR_WHISPER
#include "ggml-backend.h"
#include "whisper.h"
#endif
#if defined(__x86_64__) || defined(_M_X64)
#ifdef _MSC_VER
#include <intrin.h>
#include <immintrin.h>
#else
#include <cpuid.h>
#endif
#endif

namespace {
struct Model { const char *id, *label; int mb; const char *sha1; };
// whisper.cpp's models (models/README.md of whisper.cpp 1.9.5: sizes and SHA-1); all of them know ~100 languages
const Model kModels[] = {
  { "tiny", "Tiny (fastest)", 75, "bd577a113a864445d4c299885e0cb97d4ba92b5f" },
  { "base", "Base (recommended)", 142, "465707469ff3a37a2b9b8d8f89f2f99de7299dac" },
  { "small", "Small (better, slower)", 466, "55356645c2b361a969dfd0ef2c5a50d530afd8d5" },
  { "large-v3-turbo-q5_0", "Large v3 Turbo (best, needs a fast computer)", 547, "e050f7970618a659205450ad97eb95a18d69c9ee" },
};
const Model *findModel(const QString &id) { for (const Model &m : kModels) if (id == QLatin1String(m.id)) return &m; return nullptr; }

QString ffmpegPath() {
  if (qEnvironmentVariableIsSet("VLCR_FFMPEG")) return qEnvironmentVariable("VLCR_FFMPEG");
#ifdef Q_OS_WIN
  const QString own = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
#else
  const QString own = QCoreApplication::applicationDirPath() + "/ffmpeg";
#endif
  return QFileInfo::exists(own) ? own : QStringLiteral("ffmpeg");
}
QString dataDir() { return qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)); }

// Whisper is built for processors with AVX2 (most PCs since 2013); without it, it would crash, so it is not offered
bool cpuOk() {
#if defined(__x86_64__) || defined(_M_X64)
  unsigned a = 0, b = 0, c = 0, d = 0;
  auto cpuid = [&](unsigned leaf, unsigned sub) {
#ifdef _MSC_VER
    int r[4]; __cpuidex(r, int(leaf), int(sub)); a = unsigned(r[0]); b = unsigned(r[1]); c = unsigned(r[2]); d = unsigned(r[3]);
#else
    __cpuid_count(leaf, sub, a, b, c, d);
#endif
  };
  cpuid(1, 0);
  const bool fma = c & (1u << 12), osxsave = c & (1u << 27), avx = c & (1u << 28), f16c = c & (1u << 29);
  if (!(fma && osxsave && avx && f16c)) return false;
#ifdef _MSC_VER
  const unsigned long long xcr = _xgetbv(0);
#else
  unsigned lo, hi; __asm__("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0)); const unsigned long long xcr = (unsigned long long)hi << 32 | lo;
#endif
  if ((xcr & 6) != 6) return false;   // the system saves the AVX registers
  cpuid(7, 0);
  return b & (1u << 5);               // AVX2
#else
  return true;                        // Apple Silicon and other ARM: NEON
#endif
}

#ifdef VLCR_WHISPER
std::atomic<int> g_gpuInitState{ 0 };
void quiet(enum ggml_log_level, const char *text, void *) {
  if (text) {
    if (std::strstr(text, "whisper_backend_init_gpu: failed to initialize ") || std::strstr(text, "whisper_backend_init_gpu: no GPU found"))
      g_gpuInitState.store(-1);
    else if (std::strstr(text, "whisper_backend_init_gpu: using ")) {
      int expected = 0;
      g_gpuInitState.compare_exchange_strong(expected, 1);
    }
  }
  if (qEnvironmentVariableIsSet("VLCR_WHISPER_LOG")) fputs(text, stderr);   // (testing: Whisper's own messages)
}

struct BackendInfo { QString label; bool gpu = false; int gpuDevice = 0; };
BackendInfo detectBackend(bool allowGpu, int preferredDevice = -1) {
  LiveSubs::ensureBackendsLoaded();
  if (allowGpu) {
    int gpuCnt = 0;
    BackendInfo firstIgpu;
    for (size_t i = 0; i < ggml_backend_dev_count(); ++i) {
      ggml_backend_dev_t dev = ggml_backend_dev_get(i);
      const enum ggml_backend_dev_type t = ggml_backend_dev_type(dev);
      if (t == GGML_BACKEND_DEVICE_TYPE_GPU || t == GGML_BACKEND_DEVICE_TYPE_IGPU) {
        const QString name = QString::fromUtf8(ggml_backend_dev_name(dev));
        const QString desc = QString::fromUtf8(ggml_backend_dev_description(dev));
        const QString label = (!desc.isEmpty() && desc != name) ? QStringLiteral("%1 (%2)").arg(name, desc) : name;
        const BackendInfo info{ label, true, gpuCnt };
        if (preferredDevice >= 0) {
          if (gpuCnt == preferredDevice) return info;
        } else if (t == GGML_BACKEND_DEVICE_TYPE_GPU) {
          return info;   // prefer discrete GPU over integrated GPU on hybrid-graphics systems
        } else if (!firstIgpu.gpu) {
          firstIgpu = info;
        }
        ++gpuCnt;
      }
    }
    if (firstIgpu.gpu) return firstIgpu;
  }
  return { QStringLiteral("CPU"), false, 0 };
}
#endif
}

void LiveSubs::ensureBackendsLoaded() {
#if defined(VLCR_WHISPER) && defined(GGML_BACKEND_DL)
  static std::once_flag once;
  std::call_once(once, []() {
    const QString appDir = QCoreApplication::applicationDirPath();
    for (const QString &dir : { appDir, QDir::cleanPath(appDir + "/../lib"), QDir::cleanPath(appDir + "/bin") }) {
      if (ggml_backend_dev_count() > 0) break;
      if (QDir(dir).exists()) ggml_backend_load_all_from_path(dir.toUtf8().constData());
    }
  });
#endif
}

LiveSubs::LiveSubs(QObject *parent) : QObject(parent) {
#ifdef VLCR_WHISPER
  whisper_log_set(quiet, nullptr);
#endif
}
LiveSubs::~LiveSubs() {
  stop();
  cancelDownload();
  if (m_probeThread) { m_probeThread->wait(); delete m_probeThread; m_probeThread = nullptr; }
}
static std::atomic<int> g_workers{ 0 };
static std::mutex g_one;   // one Whisper at a time: a new run waits for the piece the last one still finishes (memory, and the processor)
bool LiveSubs::pending() { return g_workers > 0; }

bool LiveSubs::available() const {
#ifdef VLCR_WHISPER
  return cpuOk();
#else
  return false;
#endif
}
QString LiveSubs::unavailableReason() const {
#ifdef VLCR_WHISPER
  return cpuOk() ? QString() : tr("This processor is too old for live subtitles (it needs AVX2).");
#else
  return tr("Live subtitles are not available in this version.");
#endif
}

QString LiveSubs::modelPath(const QString &id) const {
  if (qEnvironmentVariableIsSet("VLCR_WHISPER_MODELS")) return qEnvironmentVariable("VLCR_WHISPER_MODELS") + "/ggml-" + id + ".bin";   // (testing)
  return dataDir() + "/whisper/ggml-" + id + ".bin";
}
bool LiveSubs::hasModel(const QString &id) const { return findModel(id) && QFileInfo::exists(modelPath(id)); }
QVariantList LiveSubs::models() const {
  QVariantList out;
  for (const Model &m : kModels)
    out << QVariantMap{ { "id", QString::fromLatin1(m.id) }, { "label", tr(m.label) }, { "size", m.mb }, { "have", hasModel(QString::fromLatin1(m.id)) } };
  return out;
}

void LiveSubs::download(const QString &id) {
  const Model *m = findModel(id);
  if (!m || !m_downloading.isEmpty()) return;
  QDir().mkpath(QFileInfo(modelPath(id)).absolutePath());
  m_file = std::make_unique<QFile>(modelPath(id) + ".part");
  if (!m_file->open(QIODevice::WriteOnly)) { emit error(tr("Cannot write to %1").arg(m_file->fileName())); m_file.reset(); return; }
  m_hash = std::make_unique<QCryptographicHash>(QCryptographicHash::Sha1);
  m_downloading = id; m_progress = 0; m_got = 0; m_total = qint64(m->mb) * 1024 * 1024; m_speed = 0; m_state = "connect";
  m_samples.clear(); m_clock.start(); m_told = 0; m_tries = 0; m_cancel = false;
  emit downloadChanged();
  fetch();
}
// #174: a dropped or silent connection goes on from where it was (a few times), instead of starting over
void LiveSubs::fetch() {
  static const QString base = qEnvironmentVariable("VLCR_WHISPER_URL", "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/");   // (testing)
  QNetworkRequest req(QUrl(base + "ggml-" + m_downloading + ".bin"));
  req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  req.setHeader(QNetworkRequest::UserAgentHeader, "Vela Player");
  req.setRawHeader("Accept-Encoding", "identity");
  req.setTransferTimeout(30000);
  if (m_got > 0) req.setRawHeader("Range", "bytes=" + QByteArray::number(m_got) + "-");
  QNetworkReply *r = m_reply = m_net.get(req);
  auto take = [this, r]() {
    const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (!m_file || (status != 200 && status != 206)) return true;   // (an error page is not the model)
    if (m_state != "load") {
      if (status == 200 && m_got > 0) { m_file->resize(0); m_file->seek(0); m_hash->reset(); m_got = 0; m_samples.clear(); }   // (the server starts over)
      const qint64 len = r->header(QNetworkRequest::ContentLengthHeader).toLongLong(); if (len > 0) m_total = m_got + len;
      m_state = "load";
    }
    const QByteArray b = r->readAll(); if (b.isEmpty()) return true;
    m_hash->addData(b); if (m_file->write(b) != b.size()) return false;
    m_got += b.size(); m_tries = 0;
    const qint64 now = m_clock.elapsed();
    if (now - m_told < 200) return true;
    m_told = now; m_samples << std::pair(now, m_got);
    while (m_samples.size() > 2 && now - m_samples.first().first > 3000) m_samples.removeFirst();
    const auto &f = m_samples.first(); if (now > f.first) m_speed = double(m_got - f.second) * 1000 / double(now - f.first);
    m_progress = std::min(1.0, double(m_got) / double(std::max<qint64>(1, m_total))); emit downloadChanged();
    return true;
  };
  connect(r, &QNetworkReply::readyRead, this, [this, r, take]() { if (!take()) { m_state = "full"; r->abort(); } });
  connect(r, &QNetworkReply::finished, this, [this, r, take]() {
    r->deleteLater(); m_reply = nullptr;
    if (m_cancel) return endDownload({}, false);
    if (m_state == "full" || !take()) return endDownload(tr("Cannot write to %1").arg(m_file->fileName()), false);
    const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (r->error() == QNetworkReply::NoError && m_got >= m_total)
      return m_hash->result().toHex() == QByteArray(findModel(m_downloading)->sha1) ? endDownload({}, true) : endDownload(tr("The download was damaged (checksum)"), false);
    if ((status >= 400 && status < 500) || ++m_tries > 5)
      return endDownload(r->error() == QNetworkReply::OperationCanceledError ? tr("The server did not answer in time") : r->error() == QNetworkReply::NoError ? tr("The connection was lost") : r->errorString(), false);
    m_state = "retry"; m_speed = 0; m_samples.clear(); emit downloadChanged();
    QTimer::singleShot(1000 * m_tries, this, [this]() { if (m_cancel) endDownload({}, false); else fetch(); });
  });
}
void LiveSubs::endDownload(const QString &err, bool done) {
  if (!m_file) return;
  const QString part = m_file->fileName(), to = modelPath(m_downloading); m_file->close(); m_file.reset();
  QString e = err;
  if (done) { QFile::remove(to); if (!QFile::rename(part, to)) e = tr("Cannot write to %1").arg(to); }
  if (!done || !e.isEmpty()) QFile::remove(part);
  m_downloading.clear(); m_state.clear(); m_progress = 0; m_speed = 0; m_got = 0; m_total = 0; emit downloadChanged();
  m_modelsVersion++; emit modelsChanged();
  if (!e.isEmpty()) emit error(tr("Download failed: %1").arg(e));
}
void LiveSubs::cancelDownload() {
  if (m_downloading.isEmpty()) return;
  m_cancel = true;
  if (m_reply) m_reply->abort(); else endDownload({}, false);
}
void LiveSubs::removeModel(const QString &id) { if (findModel(id)) { QFile::remove(modelPath(id)); m_modelsVersion++; emit modelsChanged(); } }

void LiveSubs::setRunning(bool on) { if (m_running != on) { m_running = on; emit runningChanged(); } }
void LiveSubs::setBackend(const QString &name, bool gpu) {
  if (m_backend != name || m_usingGpu != gpu) { m_backend = name; m_usingGpu = gpu; emit backendChanged(); }
}
void LiveSubs::probeBackend() {
#ifdef VLCR_WHISPER
  if (!available() || !m_backend.isEmpty() || m_probeThread) return;
  const bool allowGpu = !qEnvironmentVariableIsSet("VLCR_WHISPER_CPU");
  m_probeThread = QThread::create([this, allowGpu]() {
    const BackendInfo bi = detectBackend(allowGpu);
    QMetaObject::invokeMethod(this, [this, bi]() {
      if (m_backend.isEmpty()) setBackend(bi.label, bi.gpu);
    }, Qt::QueuedConnection);
  });
  m_probeThread->start();
#endif
}

void LiveSubs::start(const QString &src, double from, const QString &model, const QString &lang, bool translate) {
  stop();
  if (!available()) { emit error(unavailableReason()); return; }
  if (!hasModel(model)) { emit error(tr("Download a model first (Settings → Subtitles → Live subtitles)")); return; }
  auto job = m_job = std::make_shared<Job>();
  job->owner = this; job->position = from; job->doneUntil = from; m_lastPos = from; m_lastAt.start(); emit progressChanged();
  setRunning(true);
  const QString mp = modelPath(model), lg = lang.isEmpty() ? QStringLiteral("auto") : lang; const double at = std::max(0.0, from);
  g_workers++;
  // (a QThread: QProcess needs Qt's own thread there, on macOS it hung in a bare std::thread)
  QThread *t = QThread::create([job, src, at, mp, lg, translate]() { worker(job, src, at, mp, lg, translate); g_workers--; });
  connect(t, &QThread::finished, t, &QObject::deleteLater);
  t->start();
}
QString LiveSubs::ffmpeg() { return ffmpegPath(); }
void LiveSubs::stop() {
  if (m_running && qEnvironmentVariableIsSet("VLCR_WHISPER_LOG")) qInfo().noquote() << "Vela Player: live subtitles: stop";
  if (m_job) { std::lock_guard<std::mutex> g(m_job->lock); m_job->stop = true; m_job->owner = nullptr; }
  m_job.reset();
  setRunning(false);
}
void LiveSubs::post(const std::shared_ptr<Job> &job, std::function<void(LiveSubs *)> fn) {
  std::lock_guard<std::mutex> g(job->lock);   // (LiveSubs can't go away meanwhile; Qt drops what still waits for it when it does)
  if (LiveSubs *o = job->owner) QMetaObject::invokeMethod(o, [o, job, fn]() { if (o->m_job == job) fn(o); }, Qt::QueuedConnection);
}
void LiveSubs::setPosition(double sec) {
  // #174: a place further than playing can have come (up to 4x) is a seek. Playback that runs away from a slow model is
  // not: that was taken for one, and every piece was given up for a new one before it was done
  const double went = sec - m_lastPos, could = double(m_lastAt.isValid() ? m_lastAt.restart() : 0) / 1000 * 4.2 + 1.5;
  m_lastPos = sec;
  if (!m_job) return;
  m_job->position = sec;
  // a jump backwards before where this run began, or forwards past what is done (with some room): start there
  if ((went < -0.5 && sec < m_job->runStart - 1) || (went > could && sec > m_job->doneUntil + 8)) m_job->jump = sec;
}

bool LiveSubs::saveSrt(const QString &file, const QVariantList &cues) const {
  auto ts = [](double s) { const qint64 ms = qRound64(std::max(0.0, s) * 1000);
    return QString::asprintf("%02lld:%02lld:%02lld,%03lld", ms / 3600000, ms / 60000 % 60, ms / 1000 % 60, ms % 1000); };
  static const QRegularExpression tags("<[^>]*>");
  QString out; int n = 0;
  for (const QVariant &v : cues) {
    const QVariantMap c = v.toMap();
    QString text = c["h"].toString(); text.remove(tags);
    text.replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&");
    if (text.trimmed().isEmpty()) continue;
    out += QString::number(++n) + "\n" + ts(c["s"].toDouble()) + " --> " + ts(c["e"].toDouble()) + "\n" + text.trimmed() + "\n\n";
  }
  QSaveFile f(file);
  if (!f.open(QIODevice::WriteOnly)) return false;
  f.write(out.toUtf8());
  return f.commit();
}

// ---------- the worker thread ----------
void LiveSubs::worker(std::shared_ptr<Job> job, QString src, double from, QString modelPath, QString lang, bool translate) {
#ifdef VLCR_WHISPER
  std::unique_lock<std::mutex> one(g_one, std::defer_lock);
  while (!one.try_lock()) { if (job->stop) return; std::this_thread::sleep_for(std::chrono::milliseconds(30)); }
  ensureBackendsLoaded();
  const BackendInfo preferred = detectBackend(!qEnvironmentVariableIsSet("VLCR_WHISPER_CPU"));
  whisper_context_params cp = whisper_context_default_params();
  cp.use_gpu = preferred.gpu;
  cp.gpu_device = preferred.gpuDevice;
  g_gpuInitState.store(0);
  whisper_context *ctx = whisper_init_from_file_with_params(modelPath.toUtf8().constData(), cp);
  if (!ctx && cp.use_gpu) { cp.use_gpu = false; g_gpuInitState.store(0); ctx = whisper_init_from_file_with_params(modelPath.toUtf8().constData(), cp); }   // (no usable GPU: fall back to CPU)
  if (!ctx) { post(job, [](LiveSubs *o) { emit o->error(tr("The model could not be loaded")); o->setRunning(false); }); return; }
  const bool gpuActive = cp.use_gpu && g_gpuInitState.load() == 1;
  const BackendInfo active = detectBackend(gpuActive, gpuActive ? cp.gpu_device : -1);
  if (qEnvironmentVariableIsSet("VLCR_WHISPER_LOG")) qInfo().noquote() << "Vela Player: live subtitles: backend" << active.label;
  post(job, [active](LiveSubs *o) { o->setBackend(active.label, active.gpu); });

  constexpr int RATE = 16000;
  const bool trace = qEnvironmentVariableIsSet("VLCR_WHISPER_LOG");   // (testing)
  qint64 readTotal = 0;
  // (seconds) #174: Whisper takes about as long for 8 seconds as for 28 (it always looks at 30): a model that is slow here
  // gets long pieces, and then often keeps up after all
  const double longest = 28, ahead = 75, slow = 3;
  static QHash<QString, double> known;   // how long a piece took, per model (only used under g_one)
  double took = known.value(modelPath, QFileInfo(modelPath).size() > (400 << 20) ? slow + 1 : 0);
  const auto first = [&] { return took > slow ? longest : 8.0; };
  int late = 0;
  QProcess proc;
  std::vector<float> buf;
  double bufStart = from;
  const double testSlow = qEnvironmentVariable("VLCR_TEST_WHISPER_SLOW").toDouble();   // (testing: every piece takes this many seconds longer)
  bool eof = false;
  // #174: FFmpeg reads a file much faster than it plays, and QProcess takes in all of it: five minutes at a time, not the film
  constexpr int part = 300;
  double partAt = from; qint64 partRead = 0;
  auto read = [&](double at) {
    if (proc.state() != QProcess::NotRunning) { proc.kill(); proc.waitForFinished(2000); }
    partAt = at; partRead = 0;
    proc.start(ffmpegPath(), { "-hide_banner", "-loglevel", "error", "-nostdin", "-ss", QString::number(at, 'f', 3), "-i", src, "-t", QString::number(part),
                           "-vn", "-sn", "-dn", "-ac", "1", "-ar", QString::number(RATE), "-f", "s16le", "-" });
    if (!proc.waitForStarted(5000)) qWarning().noquote() << "Vela Player: live subtitles: FFmpeg did not start:" << proc.errorString();
    else if (trace) qInfo().noquote() << "Vela Player: live subtitles: FFmpeg" << ffmpegPath() << "from" << at << "s";
  };
  auto open = [&](double at) { buf.clear(); bufStart = at; eof = false; job->runStart = at; job->doneUntil = at; read(at); };
  open(from);
  QByteArray pending;   // half a sample left over
  double want = first();

  whisper_full_params p = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
  const QByteArray langUtf8 = lang.toUtf8();
  p.language = langUtf8.constData();
  p.translate = translate;
  p.n_threads = qEnvironmentVariableIsSet("VLCR_WHISPER_THREADS") ? qEnvironmentVariableIntValue("VLCR_WHISPER_THREADS")   // (testing)
                                                                       : std::max(2, std::min(8, QThread::idealThreadCount() / 2));
  p.no_context = true;
  p.print_progress = p.print_realtime = p.print_timestamps = p.print_special = false;
  p.suppress_blank = true;
  p.token_timestamps = true;   // (the time of each word: long sentences become lines of subtitle length, below)
  p.abort_callback = [](void *data) { auto *j = static_cast<Job *>(data); return j->stop.load() || j->jump.load() >= 0; };
  p.abort_callback_user_data = job.get();

  qint64 lastTrace = 0;
  if (trace) qInfo().noquote() << "Vela Player: live subtitles: worker loop, stop" << job->stop.load();
  while (!job->stop) {
    if (trace && QDateTime::currentMSecsSinceEpoch() - lastTrace > 1000) {
      lastTrace = QDateTime::currentMSecsSinceEpoch();
      qInfo().noquote() << "Vela Player: live subtitles: read" << readTotal << "bytes, buffer" << buf.size() << "eof" << eof << "FFmpeg state" << proc.state()
                        << "available" << proc.bytesAvailable() << "position" << job->position.load() << "start" << bufStart;
    }
    const double j = job->jump.exchange(-1);
    if (j >= 0) { open(j); pending.clear(); want = first(); post(job, [](LiveSubs *o) { emit o->progressChanged(); }); continue; }
    // read what FFmpeg has
    if (!eof && double(buf.size()) / RATE < std::max(want, longest)) {
      if (proc.bytesAvailable() == 0 && !proc.waitForReadyRead(100)) {
        if (proc.state() == QProcess::NotRunning && proc.bytesAvailable() == 0) {
          if (partRead >= qint64(part - 1) * RATE * 2) { pending.clear(); read(partAt + double(partRead / 2) / RATE); continue; }   // (the next part)
          eof = true;
          if (trace) qInfo().noquote() << "Vela Player: live subtitles: FFmpeg ended after" << readTotal << "bytes, exit" << proc.exitCode() << proc.readAllStandardError().left(400);
        }
      }
      const QByteArray got = proc.read(qint64(longest) * RATE * 2); readTotal += got.size(); partRead += got.size();
      QByteArray b = pending + got;
      const int n = int(b.size() / 2);
      buf.reserve(buf.size() + size_t(n));
      const qint16 *s = reinterpret_cast<const qint16 *>(b.constData());
      for (int i = 0; i < n; i++) buf.push_back(float(s[i]) / 32768.0f);
      pending = b.mid(n * 2);
    }
    // #174: a piece at a time, also when there is much more: Whisper got minutes of sound at once, and said nothing until
    // it had done them all
    const double have = double(buf.size()) / RATE, len = std::min(have, want);
    const bool last = eof && have <= want;
    if (have < want && !(eof && have > 0.5)) {
      if (eof) std::this_thread::sleep_for(std::chrono::milliseconds(150));   // the end: wait for a seek or a stop
      continue;
    }
    // far enough ahead of playback: wait (FFmpeg pauses itself once its pipe is full)
    if (bufStart > job->position.load() + ahead) { std::this_thread::sleep_for(std::chrono::milliseconds(200)); continue; }

    if (trace) qInfo().noquote() << "Vela Player: live subtitles: Whisper on" << len << "s";
    const auto t0 = std::chrono::steady_clock::now();
    if (whisper_full(ctx, p, buf.data(), int(std::min(buf.size(), size_t(len * RATE)))) != 0) continue;   // (aborted: a seek or a stop)
    if (testSlow > 0) for (int i = 0; i < testSlow * 20 && !job->stop && job->jump < 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    took = known[modelPath] = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (job->stop) break;
    const int ns = whisper_full_n_segments(ctx);
    if (qEnvironmentVariableIsSet("VLCR_WHISPER_LOG")) qInfo().noquote() << "Vela Player: live subtitles:" << len << "s of sound from" << bufStart << "s:" << ns << "segments";
    struct Seg { double s, e; QString text; };
    std::vector<Seg> segs;
    for (int i = 0; i < ns; i++) {
      const QString t = QString::fromUtf8(whisper_full_get_segment_text(ctx, i)).trimmed();
      if (t.isEmpty() || whisper_full_get_segment_no_speech_prob(ctx, i) > 0.6f) continue;   // (music, silence: Whisper imagines words)
      if (t.startsWith('[') || t.startsWith('(')) continue;                                   // "[Music]", "(applause)"
      const double s0 = whisper_full_get_segment_t0(ctx, i) / 100.0, e0 = whisper_full_get_segment_t1(ctx, i) / 100.0;
      if (t.size() <= 42) { segs.push_back({ s0, e0, t }); continue; }
      // a long sentence: lines of at most ~42 characters, split between words, each timed by its words. (Whisper's own
      // max_len splitting lost and repeated words.) The bytes are joined before they become text: a character can
      // span two tokens.
      const whisper_token eot = whisper_token_eot(ctx);
      QByteArray line; double ls = -1, le = s0;
      auto flush = [&]() {
        const QString txt = QString::fromUtf8(line).trimmed();
        if (!txt.isEmpty()) segs.push_back({ std::clamp(ls < 0 ? le : ls, s0, e0), std::clamp(le, s0, e0), txt });
        line.clear(); ls = -1;
      };
      const int nt = whisper_full_n_tokens(ctx, i);
      for (int k = 0; k < nt; k++) {
        if (whisper_full_get_token_id(ctx, i, k) >= eot) continue;   // (timestamps and other special tokens)
        const QByteArray tok = whisper_full_get_token_text(ctx, i, k);
        const whisper_token_data td = whisper_full_get_token_data(ctx, i, k);
        if (tok.startsWith(' ') && QString::fromUtf8(line + tok).trimmed().size() > 42) flush();
        if (ls < 0) ls = std::max(td.t0 / 100.0, segs.empty() ? s0 : segs.back().e);
        line += tok; le = std::max(le, td.t1 / 100.0);
      }
      flush();
      if (!segs.empty()) segs.back().e = std::max(segs.back().e, e0);
    }
    // keep what ends a second before the end of the piece; the rest (a sentence cut off) is done again with what follows
    double cut = len;
    size_t keep = segs.size();
    if (!last && (len < longest || segs.size() > 1)) {
      keep = 0;
      for (size_t i = 0; i < segs.size(); i++) if (segs[i].e <= len - 1.0) keep = i + 1;
      if (keep < segs.size()) {
        if (keep == 0 && len < longest) { want = std::min(longest, len + 5); continue; }   // one long sentence so far: read more first
        if (keep == 0) keep = segs.size(); else cut = segs[keep - 1].e;
      }
    }
    QVariantList out;
    for (size_t i = 0; i < keep; i++)
      out << QVariantMap{ { "s", bufStart + segs[i].s }, { "e", bufStart + std::min(segs[i].e, cut) }, { "text", segs[i].text } };
    const size_t drop = std::min(buf.size(), size_t(cut * RATE));
    buf.erase(buf.begin(), buf.begin() + std::ptrdiff_t(drop));
    bufStart += double(drop) / RATE;
    job->doneUntil = bufStart;
    want = took > slow ? longest : 15;
    post(job, [out](LiveSubs *o) { if (!out.isEmpty()) emit o->segments(out); emit o->progressChanged(); });
    // #174: playback is past what is done: go on where it will be when the next piece is ready. (Once is no wonder with a
    // slow model: it only just began.) Again and again: it can't keep up
    if (const double pos = job->position; !eof && pos > bufStart + 1) {
      if (++late == 3) post(job, [](LiveSubs *o) { emit o->tooSlow(); });
      open(pos + std::min(took * 1.1, 60.0)); pending.clear(); want = longest;
      if (trace) qInfo().noquote() << "Vela Player: live subtitles: behind, a piece takes" << took << "s: on from" << bufStart;
    }
  }
  if (trace) qInfo().noquote() << "Vela Player: live subtitles: worker done";
  if (proc.state() != QProcess::NotRunning) { proc.kill(); proc.waitForFinished(2000); }
  whisper_free(ctx);
#else
  Q_UNUSED(job) Q_UNUSED(src) Q_UNUSED(from) Q_UNUSED(modelPath) Q_UNUSED(lang) Q_UNUSED(translate)
#endif
}
