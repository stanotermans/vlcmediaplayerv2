// SubSync: see subsync.h
#include "subsync.h"
#include "livesubs.h"
#include <QElapsedTimer>
#include <QFile>
#include <QPointer>
#include <QProcess>
#include <QThread>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <vector>
#ifdef VLCR_WHISPER
#include "whisper.h"
#endif

namespace {
struct Span { double s, e; };

// Speech and subtitles as "on" and "off" over time: the correlation of the two at every shift of 0.05 s. Where several
// shifts are as good (a line shorter than the speech under it), the one where lines start as someone starts to speak.
std::optional<double> bestOffset(const std::vector<Span> &cues, const std::vector<Span> &speech, double from, double to, const std::atomic<bool> *stop) {
  constexpr double BIN = 0.05; constexpr int MAX = 1200;                  // a minute either way
  const int n = int((to - from) / BIN);
  if (n < 40) return {};
  // how much of each bin is speech / subtitle
  auto fill = [BIN](std::vector<float> &v, const std::vector<Span> &spans, double at) {
    for (const Span &g : spans) {
      const double a = std::max(0.0, (g.s - at) / BIN), b = std::min(double(v.size()), (g.e - at) / BIN);
      if (b <= a) continue;
      for (int i = int(a); i < int(v.size()) && i < b; i++) v[size_t(i)] = std::min(1.0f, v[size_t(i)] + float(std::min(b, i + 1.0) - std::max(a, double(i))));
    }
  };
  std::vector<float> sp(size_t(n), 0.f), cu(size_t(n + 2 * MAX), 0.f);
  fill(sp, speech, from); fill(cu, cues, from - MAX * BIN);
  double talk = 0, talk2 = 0;
  for (float x : sp) { talk += x; talk2 += double(x) * x; }
  if (talk * BIN < 5) return {};                                          // (too little speech to tell)
  std::vector<double> r(size_t(2 * MAX + 1), 0.0);
  for (int k = -MAX; k <= MAX; k++) {
    if (stop && *stop) return {};
    const float *c = cu.data() + (MAX - k);                               // the subtitles k bins later
    double sum = 0, sum2 = 0, both = 0;
    for (int i = 0; i < n; i++) { const float x = c[i]; sum += x; sum2 += double(x) * x; both += double(x) * sp[size_t(i)]; }
    const double va = talk2 - talk * talk / n, vb = sum2 - sum * sum / n;
    if (sum * BIN >= 3 && va > 1e-6 && vb > 1e-6) r[size_t(k + MAX)] = (both - talk * sum / n) / std::sqrt(va * vb);
  }
  const double best = *std::max_element(r.begin(), r.end());
  auto onsets = [&](double d) {                                           // how far the lines' starts are from where speech starts
    double cost = 0;
    for (const Span &c : cues) {
      const double a = c.s + d; if (a < from || a >= to) continue;
      double m = 2; for (const Span &g : speech) m = std::min(m, std::abs(a - g.s));
      cost += m;
    }
    return cost;
  };
  int pick = -1; double pickCost = 1e18;
  for (int i = 0; i < int(r.size()); i++) if (r[size_t(i)] >= best - 0.01) { const double c = onsets((i - MAX) * BIN); if (c < pickCost - 1e-9) { pick = i; pickCost = c; } }
  // it must stand out: clearly related, and better than anywhere more than 3 s away
  double other = 0;
  for (int i = 0; i < int(r.size()); i++) if (std::abs(i - pick) > int(3 / BIN)) other = std::max(other, r[size_t(i)]);
  if (qEnvironmentVariableIsSet("VLCR_WHISPER_LOG")) qInfo() << "Vela Player: subtitle sync: best" << best << "at" << (pick - MAX) * BIN << "s, elsewhere" << other << "speech" << talk * BIN << "s of" << n * BIN;
  if (best < 0.25 || best < other * 1.25 + 0.02) return {};
  return std::round((pick - MAX) * BIN * 20) / 20;
}
std::vector<Span> spans(const QVariantList &l, double speed) {
  std::vector<Span> v; v.reserve(size_t(l.size()));
  for (const QVariant &x : l) { const QVariantMap m = x.toMap(); const double s = m["s"].toDouble() / speed, e = m["e"].toDouble() / speed; if (e > s) v.push_back({ s, e }); }
  return v;
}

#ifdef VLCR_WHISPER
whisper_vad_context *loadDetector() {
  static const QByteArray model = [] { QFile f(":/vad/silero.bin"); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
  if (model.isEmpty()) return nullptr;
  struct At { const QByteArray *b; size_t pos; } at{ &model, 0 };
  whisper_model_loader l{};
  l.context = &at;
  l.read = [](void *c, void *out, size_t n) -> size_t { auto *a = static_cast<At *>(c); n = std::min(n, size_t(a->b->size()) - a->pos); std::memcpy(out, a->b->constData() + a->pos, n); a->pos += n; return n; };
  l.eof = [](void *c) { auto *a = static_cast<At *>(c); return a->pos >= size_t(a->b->size()); };
  l.close = [](void *) {};
  whisper_vad_context_params p = whisper_vad_default_context_params();
  p.use_gpu = false; p.n_threads = std::clamp(QThread::idealThreadCount() / 4, 1, 2);
  whisper_vad_context *v = whisper_vad_init_with_params(&l, p);
  if (v) whisper_vad_reset_state(v);   // (its memory of what came before starts as whatever was there: now and then it heard nothing)
  return v;
}
#endif
}

bool SubSync::available() const { return LiveSubs().available(); }   // (whisper.cpp's code: the same processors)

QVariant SubSync::offset(const QVariantList &cues, const QVariantList &speech, double from, double to, double speed) const {
  const auto d = bestOffset(spans(cues, speed > 0 ? speed : 1), spans(speech, 1), from, to, nullptr);
  return d ? QVariant(*d) : QVariant::fromValue(nullptr);
}

SubSync::~SubSync() {
  for (const auto &j : std::as_const(m_all)) j->stop = true;
  for (const auto &j : std::as_const(m_all)) if (j->thread) { j->thread->wait(); delete j->thread; }
}

void SubSync::stop() {
  if (!m_job) return;
  m_job->stop = true; m_job.reset(); m_progress = 0;   // (its thread ends by itself, a moment later)
  emit changed();
}

void SubSync::start(const QString &src, double at, double length, const QVariantList &cues, double speed) {
  stop();
#ifdef VLCR_WHISPER
  auto job = std::make_shared<Job>();
  m_job = job; m_all << job; m_progress = 0;
  const std::vector<Span> lines = spans(cues, speed > 0 ? speed : 1);
  // ten minutes around playback: two before it, the rest after (near the end: more before)
  constexpr double LISTEN = 600;
  double from = std::max(0.0, at - 120);
  if (length > 0) from = std::max(0.0, std::min(from, length - LISTEN));
  const double want = length > 0 ? std::min(LISTEN, length - from) : LISTEN;
  job->thread = QThread::create([this, job, src, from, want, lines]() {
    auto tell = [this, job](auto fn) { QMetaObject::invokeMethod(this, [this, job, fn]() { if (m_job == job) fn(); }, Qt::QueuedConnection); };
    auto over = [this, tell](const QVariant &d, const QString &err) { tell([this, d, err]() { m_job.reset(); m_progress = 0; emit changed(); if (err.isEmpty()) emit done(d); else emit failed(err); }); };
    whisper_vad_context *vad = loadDetector();
    if (!vad) return over({}, tr("The speech detector could not be loaded"));
    constexpr int RATE = 16000, WINDOW = 512;
    QProcess proc;
    proc.start(LiveSubs::ffmpeg(), { "-hide_banner", "-loglevel", "error", "-nostdin", "-ss", QString::number(from, 'f', 3), "-i", src, "-t", QString::number(want, 'f', 3),
                                     "-vn", "-sn", "-dn", "-ac", "1", "-ar", QString::number(RATE), "-f", "s16le", "-" });
    std::vector<float> probs, buf;
    QByteArray pending; QElapsedTimer clock; clock.start();
    bool more = proc.waitForStarted(5000);
    while (!job->stop && more) {
      if (proc.bytesAvailable() == 0 && !proc.waitForReadyRead(100) && proc.state() == QProcess::NotRunning && proc.bytesAvailable() == 0) more = false;
      pending += proc.readAll();
      // pieces of five seconds; the last one as it is
      const qsizetype piece = more ? qsizetype(RATE / WINDOW * 5) * WINDOW * 2 : pending.size() / (WINDOW * 2) * (WINDOW * 2);
      while (!job->stop && piece > 0 && pending.size() >= piece) {
        const auto *s = reinterpret_cast<const qint16 *>(pending.constData());
        buf.resize(size_t(piece / 2));
        for (size_t i = 0; i < buf.size(); i++) buf[i] = float(s[i]) / 32768.0f;
        pending.remove(0, piece);
        if (!whisper_vad_detect_speech_no_reset(vad, buf.data(), int(buf.size()))) { more = false; break; }
        const float *p = whisper_vad_probs(vad); const int np = whisper_vad_n_probs(vad);
        probs.insert(probs.end(), p, p + std::min(np, int(buf.size()) / WINDOW));
        const double got = double(probs.size()) * WINDOW / RATE / want;
        tell([this, got]() { m_progress = std::min(1.0, got); emit changed(); });
        if (!more) break;
      }
      if (clock.elapsed() > 180000) more = false;                          // (a slow disk or network: what was heard by then)
    }
    if (proc.state() != QProcess::NotRunning) { proc.kill(); proc.waitForFinished(2000); }
    whisper_vad_free(vad);
    if (job->stop) return;
    // speech: likely from here until it is clearly gone, pauses under 0.2 s left out
    std::vector<Span> speech; bool on = false; double s0 = 0;
    for (size_t i = 0; i <= probs.size(); i++) {
      const double t = from + double(i) * WINDOW / RATE; const float p = i < probs.size() ? probs[i] : 0.f;
      if (!on && p >= 0.5f) { on = true; s0 = t; }
      else if (on && p < 0.35f) { on = false; if (!speech.empty() && s0 - speech.back().e < 0.2) speech.back().e = t; else speech.push_back({ s0, t }); }
    }
    if (probs.empty()) return over({}, tr("The sound of this file can't be read"));
    const auto d = bestOffset(lines, speech, from, from + double(probs.size()) * WINDOW / RATE, &job->stop);
    if (qEnvironmentVariableIsSet("VLCR_WHISPER_LOG")) qInfo() << "Vela Player: subtitle sync:" << clock.elapsed() << "ms";
    over(d ? QVariant(*d) : QVariant(), {});
  });
  connect(job->thread, &QThread::finished, this, [this, job]() { job->thread->deleteLater(); job->thread = nullptr; m_all.removeAll(job); });
  job->thread->start();
  emit changed();
#else
  Q_UNUSED(src) Q_UNUSED(at) Q_UNUSED(length) Q_UNUSED(cues) Q_UNUSED(speed)
#endif
}
