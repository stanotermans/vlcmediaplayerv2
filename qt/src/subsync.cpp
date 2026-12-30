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
#include <complex>
#include <cstring>
#include <optional>
#include <vector>
#ifdef VLCR_WHISPER
#include "whisper.h"
#endif

namespace {
struct Span { double s, e; };

// Speech and subtitles as "on" and "off" over time, in bins of 0.05 s: how well the two go together at every shift.
constexpr double BIN = 0.05;
struct Fit { double delay = 0, rate = 1, r = 0, z = 0, other = 0; };

void fft(std::vector<std::complex<float>> &a, bool back) {
  const size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
  std::vector<std::complex<float>> w(n / 2);
  for (size_t i = 0; i < n / 2; i++) { const double x = (back ? 2 : -2) * 3.14159265358979323846 * double(i) / double(n); w[i] = { float(std::cos(x)), float(std::sin(x)) }; }
  for (size_t len = 2; len <= n; len <<= 1)
    for (size_t i = 0, h = len / 2, step = n / len; i < n; i += len)
      for (size_t k = 0; k < h; k++) {
        const std::complex<float> u = a[i + k], q = w[k * step], y = a[i + k + h];
        const std::complex<float> v(y.real() * q.real() - y.imag() * q.imag(), y.real() * q.imag() + y.imag() * q.real());
        a[i + k] = u + v; a[i + k + h] = u - v;
      }
}
// how much of each bin the spans fill
std::vector<float> filled(const std::vector<Span> &spans, double at, size_t n) {
  std::vector<float> v(n, 0.f);
  for (const Span &g : spans) {
    const double a = std::max(0.0, (g.s - at) / BIN), b = std::min(double(n), (g.e - at) / BIN);
    for (size_t i = size_t(a); b > a && i < n && double(i) < b; i++) v[i] = std::min(1.0f, v[i] + float(std::min(b, double(i) + 1) - std::max(a, double(i))));
  }
  return v;
}

// The delay (and the rate: subtitles made for another frame rate drift apart) that lays the cues best over the speech
// between from and to. Ten minutes are often too little to be sure: a film has music and noise that sound like speech, and
// quiet talk that isn't heard. Over a whole film the right place stands out by far, also from the subtitles of another film.
std::optional<Fit> bestFit(const std::vector<Span> &cues, const std::vector<Span> &speech, double from, double to, const std::atomic<bool> *stop) {
  const int n = int((to - from) / BIN);
  if (n < 40) return {};
  const bool whole = to - from >= 1800;                                   // (half an hour or more)
  const int max = whole ? 12000 : 1200;                                   // ten minutes, or one, either way
  const std::vector<float> sp = filled(speech, from, size_t(n));
  double talk = 0, talk2 = 0;
  for (float x : sp) { talk += x; talk2 += double(x) * x; }
  const double va = talk2 - talk * talk / n;
  if (talk * BIN < 5 || va < 1e-6) return {};                             // (too little speech to tell)
  const size_t m = size_t(n + 2 * max); size_t size = 1; while (size < m) size <<= 1;
  std::vector<std::complex<float>> S(size); for (int i = 0; i < n; i++) S[size_t(i)] = sp[size_t(i)];
  fft(S, false);

  auto tryRate = [&](double rate) {
    std::vector<Span> lines = cues; for (Span &c : lines) { c.s *= rate; c.e *= rate; }
    const std::vector<float> cu = filled(lines, from - max * BIN, m);
    std::vector<std::complex<float>> C(size); for (size_t i = 0; i < m; i++) C[i] = cu[i];
    fft(C, false);
    for (size_t i = 0; i < size; i++) C[i] *= std::conj(S[i]);
    fft(C, true);                                                         // (C[j]: the speech against the subtitles from bin j on: shifted max - j)
    std::vector<double> sum(m + 1, 0), sum2(m + 1, 0);
    for (size_t i = 0; i < m; i++) { sum[i + 1] = sum[i] + cu[i]; sum2[i + 1] = sum2[i] + double(cu[i]) * cu[i]; }
    std::vector<double> r(size_t(2 * max + 1), 0.0);
    for (int k = -max; k <= max; k++) {
      const size_t j = size_t(max - k);
      const double w = sum[j + size_t(n)] - sum[j], vb = sum2[j + size_t(n)] - sum2[j] - w * w / n;
      if (w * BIN >= 3 && vb > 1e-6) r[size_t(k + max)] = (double(C[j].real()) / double(size) - talk * w / n) / std::sqrt(va * vb);
    }
    const double best = *std::max_element(r.begin(), r.end());
    // several shifts can be as good (a line shorter than the speech under it): the one where lines start as someone starts to speak
    auto onsets = [&](double d) {
      double cost = 0;
      for (const Span &c : lines) {
        const double a = c.s + d; if (a < from || a >= to) continue;
        const auto g = std::lower_bound(speech.begin(), speech.end(), a, [](const Span &x, double t) { return x.s < t; });
        double near = 2; if (g != speech.end()) near = std::min(near, g->s - a); if (g != speech.begin()) near = std::min(near, a - std::prev(g)->s);
        cost += near;
      }
      return cost;
    };
    int pick = 0; double pickCost = 1e18;
    for (int i = 0; i < int(r.size()); i++) if (r[size_t(i)] >= best - (whole ? 0.002 : 0.01)) { const double c = onsets((i - max) * BIN); if (c < pickCost - 1e-9) { pick = i; pickCost = c; } }
    // how far it stands out from everywhere more than 3 s away
    double other = 0, mean = 0, sq = 0; int cnt = 0;
    for (int i = 0; i < int(r.size()); i++) if (std::abs(i - pick) > int(3 / BIN)) { const double x = r[size_t(i)]; other = std::max(other, x); mean += x; sq += x * x; cnt++; }
    mean /= std::max(1, cnt);
    return Fit{ std::round((pick - max) * BIN * 20) / 20, rate, best, (best - mean) / std::sqrt(std::max(1e-9, sq / std::max(1, cnt) - mean * mean)), other };
  };
  Fit f = tryRate(1);
  if (whole) for (double q : { 1.001, 1 / 1.001, 25 / 23.976, 23.976 / 25, 25.0 / 24, 24.0 / 25 }) {
    if (stop && *stop) return {};
    const Fit g = tryRate(q); if (g.r > f.r * (f.rate == 1 ? 1.03 : 1) && g.z > f.z * 0.9) f = g;
  }
  if (qEnvironmentVariableIsSet("VLCR_WHISPER_LOG")) qInfo() << "Vela Player: subtitle sync: best" << f.r << "at" << f.delay << "s, rate" << f.rate << "stands out" << f.z << "elsewhere" << f.other << "speech" << talk * BIN << "s of" << n * BIN;
  const bool clear = f.r >= 0.25 && f.r >= f.other * 1.25 + 0.02;
  if (!clear && !(whole && f.r >= 0.13 && f.z >= 5.5)) return {};
  return f;
}
std::vector<Span> spans(const QVariantList &l, double speed) {
  std::vector<Span> v; v.reserve(size_t(l.size()));
  for (const QVariant &x : l) { const QVariantMap m = x.toMap(); const double s = m["s"].toDouble() / speed, e = m["e"].toDouble() / speed; if (e > s) v.push_back({ s, e }); }
  return v;
}

#ifdef VLCR_WHISPER
whisper_vad_context *loadDetector() {
  LiveSubs::ensureBackendsLoaded();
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
  const auto f = bestFit(spans(cues, speed > 0 ? speed : 1), spans(speech, 1), from, to, nullptr);
  return f ? QVariant(f->delay) : QVariant::fromValue(nullptr);
}
QVariantMap SubSync::fit(const QVariantList &cues, const QVariantList &speech, double from, double to) const {
  const auto f = bestFit(spans(cues, 1), spans(speech, 1), from, to, nullptr);
  return f ? QVariantMap{ { "delay", f->delay }, { "rate", f->rate } } : QVariantMap();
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
  // a file: all of it, in a few pieces at once. A stream, or a length that isn't known: ten minutes around playback, two
  // before it, the rest after (near the end: more before)
  constexpr double LISTEN = 600;
  const bool file = !src.contains("://") && length > 0;
  double from = file ? 0 : std::max(0.0, at - 120);
  if (!file && length > 0) from = std::max(0.0, std::min(from, length - LISTEN));
  const double want = file ? std::min(length, 6 * 3600.0) : length > 0 ? std::min(LISTEN, length - from) : LISTEN;
  job->thread = QThread::create([this, job, src, from, want, at, lines]() {
    auto tell = [this, job](auto fn) { QMetaObject::invokeMethod(this, [this, job, fn]() { if (m_job == job) fn(); }, Qt::QueuedConnection); };
    auto over = [this, tell](const std::optional<Fit> &f, bool talk, const QString &err) { tell([this, f, talk, err]() {
      m_job.reset(); m_progress = 0; emit changed();
      if (!err.isEmpty()) emit failed(err); else emit done(f ? QVariant(f->delay) : QVariant(), f ? f->rate : 1, talk); }); };
    constexpr int RATE = 16000, WINDOW = 512;
    constexpr double STEP = double(WINDOW) / RATE;
    const int parts = std::clamp(std::min(int(want / 900) + 1, QThread::idealThreadCount() / 4), 1, 4);
    const size_t each = size_t(std::ceil(want / parts / STEP));             // (windows for one part)
    std::vector<std::vector<float>> heard; heard.resize(size_t(parts));
    std::atomic<int> windows{ 0 }; std::atomic<bool> noDetector{ false };
    QElapsedTimer clock; clock.start();
    auto listen = [&](int part) {
      whisper_vad_context *vad = loadDetector();
      if (!vad) { noDetector = true; return; }
      std::vector<float> &probs = heard[size_t(part)], buf;
      QProcess proc;
      proc.start(LiveSubs::ffmpeg(), { "-hide_banner", "-loglevel", "error", "-nostdin", "-ss", QString::number(from + double(part) * double(each) * STEP, 'f', 3), "-i", src,
                                       "-t", QString::number(std::min(double(each) * STEP, want - double(part) * double(each) * STEP), 'f', 3),
                                       "-vn", "-sn", "-dn", "-ac", "1", "-ar", QString::number(RATE), "-f", "s16le", "-" });
      QByteArray pending;
      bool more = proc.waitForStarted(5000);
      while (!job->stop && more) {
        if (proc.bytesAvailable() == 0 && !proc.waitForReadyRead(100) && proc.state() == QProcess::NotRunning && proc.bytesAvailable() == 0) more = false;
        pending += proc.readAll();
        // pieces of five seconds; the last one as it is
        const qsizetype piece = more ? qsizetype(RATE / WINDOW * 5) * WINDOW * 2 : pending.size() / (WINDOW * 2) * (WINDOW * 2);
        qsizetype used = 0;
        while (!job->stop && piece > 0 && pending.size() - used >= piece) {
          const auto *s = reinterpret_cast<const qint16 *>(pending.constData() + used);
          buf.resize(size_t(piece / 2));
          for (size_t i = 0; i < buf.size(); i++) buf[i] = float(s[i]) / 32768.0f;
          used += piece;
          if (!whisper_vad_detect_speech_no_reset(vad, buf.data(), int(buf.size()))) { more = false; break; }
          const float *p = whisper_vad_probs(vad); const int np = std::min(whisper_vad_n_probs(vad), int(buf.size()) / WINDOW);
          probs.insert(probs.end(), p, p + np);
          const double got = double(windows += np) * STEP / want;
          tell([this, got]() { if (got > m_progress) { m_progress = std::min(1.0, got); emit changed(); } });
          if (!more) break;
        }
        pending.remove(0, used);
        if (clock.elapsed() > (from == 0 && want > LISTEN ? 900000 : 180000)) more = false;   // (a slow disk or network: what was heard by then)
      }
      if (proc.state() != QProcess::NotRunning) { proc.kill(); proc.waitForFinished(2000); }
      whisper_vad_free(vad);
    };
    std::vector<std::unique_ptr<QThread>> helpers;
    for (int i = 1; i < parts; i++) { helpers.emplace_back(QThread::create(listen, i)); helpers.back()->start(QThread::LowPriority); }
    listen(0);
    for (auto &t : helpers) t->wait();
    if (job->stop) return;
    if (noDetector) return over({}, false, tr("The speech detector could not be loaded"));
    // speech: likely from here until it is clearly gone, pauses under 0.2 s left out
    std::vector<Span> speech; double end = from, talk = 0; bool any = false;
    for (size_t k = 0; k < heard.size(); k++) {
      const std::vector<float> &probs = heard[k]; const double t0 = from + double(k) * double(each) * STEP; bool on = false; double s0 = 0;
      for (size_t i = 0; i <= probs.size(); i++) {
        const double t = t0 + double(i) * STEP; const float p = i < probs.size() ? probs[i] : 0.f;
        if (!on && p >= 0.5f) { on = true; s0 = t; }
        else if (on && p < 0.35f) { on = false; if (!speech.empty() && s0 - speech.back().e < 0.2) speech.back().e = t; else speech.push_back({ s0, t }); }
      }
      if (!probs.empty()) { any = true; end = t0 + double(probs.size()) * STEP; }
    }
    if (!any) return over({}, false, tr("The sound of this file can't be read"));
    for (const Span &g : speech) talk += g.e - g.s;
    auto f = bestFit(lines, speech, from, end, &job->stop);
    // another cut of the film (scenes more or less): no delay is right everywhere, but one can be right around here
    if (!f && end - from > LISTEN * 1.5) { const double a = std::clamp(at - 120, from, end - LISTEN); f = bestFit(lines, speech, a, a + LISTEN, &job->stop); }
    if (qEnvironmentVariableIsSet("VLCR_WHISPER_LOG")) qInfo() << "Vela Player: subtitle sync:" << clock.elapsed() << "ms," << parts << "parts";
    if (!job->stop) over(f, talk >= 5, {});
  });
  connect(job->thread, &QThread::finished, this, [this, job]() { job->thread->deleteLater(); job->thread = nullptr; m_all.removeAll(job); });
  job->thread->start(QThread::LowPriority);
  emit changed();
#else
  Q_UNUSED(src) Q_UNUSED(at) Q_UNUSED(length) Q_UNUSED(cues) Q_UNUSED(speed)
#endif
}
