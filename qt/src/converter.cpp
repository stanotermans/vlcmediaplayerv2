#include "converter.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

QString Converter::ffmpeg() {   // (as frames.cpp: VLCR_FFMPEG, or the one next to the program)
  if (qEnvironmentVariableIsSet("VLCR_FFMPEG")) return qEnvironmentVariable("VLCR_FFMPEG");
#ifdef Q_OS_WIN
  const QString own = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
#elif defined(Q_OS_ANDROID)
  const QString own = QCoreApplication::applicationDirPath() + "/libffmpeg.so";
#else
  const QString own = QCoreApplication::applicationDirPath() + "/ffmpeg";
#endif
  return QFileInfo::exists(own) ? own : QStringLiteral("ffmpeg");
}

Converter::Converter(QObject *parent) : QObject(parent) {}
Converter::~Converter() {
  if (m_proc) { m_proc->disconnect(this); m_proc->kill(); m_proc->waitForFinished(2000); if (!m_output.isEmpty()) QFile::remove(m_output); }   // (Vela quits: no half-made file)
  if (m_est) { m_est->kill(); m_est->waitForFinished(2000); }
  if (!m_estFile.isEmpty()) QFile::remove(m_estFile);
}

void Converter::estimate(const QVariantMap &job, const QVariantList &heights) {
  if (m_est) { m_est->disconnect(this); m_est->kill(); m_est->waitForFinished(2000); m_est->deleteLater(); }
  m_estJob = job; m_estHeights.clear();
  for (const QVariant &h : heights) m_estHeights << h.toInt();
  if (m_estFile.isEmpty()) m_estFile = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QString("vela-estimate-%1.mkv").arg(quintptr(this)));
  nextEstimate();
}

void Converter::nextEstimate() {
  const double dur = m_estJob["duration"].toDouble();
  if (m_estHeights.isEmpty() || dur <= 0) { QFile::remove(m_estFile); return; }
  const int h = m_estHeights.takeFirst();
  const QString src = m_estJob["src"].toString();
  const int srcHeight = m_estJob["srcHeight"].toInt();
  const double fps = m_estJob["fps"].toDouble();
  // the picture as "Smaller" makes it (CRF 23), for two bits of 4 s (the whole file when it is short)
  const double bit = qMin(4.0, dur);
  QStringList a = { "-hide_banner", "-nostdin", "-y" }, f;
  const QList<double> at = dur > 12 ? QList<double>{ dur * 0.3, dur * 0.7 } : QList<double>{ 0 };
  for (double s : at) a += { "-ss", QString::number(s, 'f', 2), "-t", QString::number(bit, 'f', 2), "-i", src };
  QString chain;
  for (int i = 0; i < at.size(); ++i) chain += QString("[%1:v:0]").arg(i);
  chain += QString("concat=n=%1:v=1:a=0").arg(at.size());
  if (h > 0 && (srcHeight <= 0 || h < srcHeight)) chain += QString(",scale=-2:%1").arg(h);
  if (fps > 0) chain += QString(",fps=%1").arg(fps);
  a += { "-filter_complex", chain + "[v]", "-map", "[v]", "-c:v", "libx264", "-preset", "medium", "-pix_fmt", "yuv420p", "-crf", "23", "-an", "-f", "matroska", m_estFile };
  auto *p = new QProcess(this); m_est = p;
  connect(p, &QProcess::finished, this, [this, p, h, dur, bit, n = at.size()](int code) {
    p->deleteLater();
    if (m_est != p) return;
    m_est = nullptr;
    const double bytes = QFileInfo(m_estFile).size();
    // the picture for the whole length, the sound (AAC 160 kb/s) and a little for the container
    if (code == 0 && bytes > 0) emit estimated(h, bytes / (bit * n) * dur + 160000.0 / 8 * dur + 20000);
    nextEstimate();
  });
  p->start(ffmpeg(), a);
}

QVariantMap Converter::formats() {
  if (!m_formats.isEmpty()) return m_formats;
  const auto list = [](const char *what) {
    QProcess p; p.start(ffmpeg(), { "-hide_banner", what });
    if (!p.waitForFinished(10000)) { p.kill(); return QString(); }
    return QString::fromUtf8(p.readAllStandardOutput());
  };
  const QString enc = list("-encoders"), mux = list("-muxers");
  const auto has = [](const QString &text, const QString &name) { return QRegularExpression("^\\s*[A-Z.]+\\s+" + QRegularExpression::escape(name) + "\\s", QRegularExpression::MultilineOption).match(text).hasMatch(); };
  const bool h264 = has(enc, "libx264"), aac = has(enc, "aac");
  m_formats = { { "mp4", h264 && aac && has(mux, "mp4") }, { "mkv", h264 && aac && has(mux, "matroska") }, { "mov", h264 && aac && has(mux, "mov") },
                { "mp3", has(enc, "libmp3lame") && has(mux, "mp3") }, { "m4a", aac && (has(mux, "ipod") || has(mux, "mp4")) },
                { "flac", has(enc, "flac") && has(mux, "flac") }, { "wav", has(enc, "pcm_s16le") && has(mux, "wav") } };
  return m_formats;
}

// the passes' arguments (a target size: two passes, the first only measures)
QList<QStringList> Converter::passes(const QVariantMap &job, const QString &out) const {
  const QString src = job["src"].toString(), mode = job["mode"].toString(), fmt = job["format"].toString();
  const double dur = job["duration"].toDouble();
  double fps = job["fps"].toDouble();
  int height = job["height"].toInt();
  const int srcHeight = job["srcHeight"].toInt();
  const QStringList head = { "-hide_banner", "-nostats", "-y", "-i", src, "-progress", "pipe:1" };
  const bool audioFmt = fmt == "mp3" || fmt == "m4a" || fmt == "flac" || fmt == "wav";
  if (mode == "audio" || (mode == "size" && audioFmt)) {
    QStringList a = head + QStringList{ "-vn", "-sn", "-map", "0:a:0" };
    // #150: a target size for sound: the bit rate that fits it (a little under), within what MP3/AAC can do
    int akbps = 0;
    if (mode == "size" && dur > 0) akbps = qBound(32, int(job["sizeMB"].toDouble() * 8.0 * 1024 * 1024 * 0.96 / dur / 1000.0), 320);
    if (fmt == "mp3") a += akbps ? QStringList{ "-c:a", "libmp3lame", "-b:a", QString("%1k").arg(akbps), "-f", "mp3" } : QStringList{ "-c:a", "libmp3lame", "-q:a", "2", "-f", "mp3" };
    else if (fmt == "m4a") a += { "-c:a", "aac", "-b:a", QString("%1k").arg(akbps ? qMin(akbps, 256) : 192), "-f", "ipod" };
    else if (fmt == "flac") a += { "-c:a", "flac", "-f", "flac" };
    else a += { "-c:a", "pcm_s16le", "-f", "wav" };
    return { a << out };
  }
  // video: H.264 + AAC; the frame rate and height when chosen (never larger than the source)
  QStringList v = { "-map", "0:v:0", "-map", "0:a:0?", "-sn", "-c:v", "libx264", "-preset", "medium", "-pix_fmt", "yuv420p" };
  QStringList filters;
  int kbps = 0, audioKbps = 160;
  if (mode == "size" && dur > 0) {
    // the target in bits (MiB, a little under it so the file stays below); the sound takes less when the room is small
    const double total = job["sizeMB"].toDouble() * 8.0 * 1024 * 1024 * 0.94 / dur / 1000.0;
    audioKbps = total < 200 ? 32 : total < 450 ? 64 : 96;   // (32: mono)
    kbps = qMax(50, int(total) - audioKbps);
    // #150: the picture keeps its resolution while the bit rate allows it, else at most 720p, and with very little room
    // 15 frames a second instead of fewer lines. Text in a screen recording stays readable that way: the earlier 240p or
    // 360p for a small size made it a blur (the way NoobNo3's script does it). No peak limit: two passes keep the size.
    if (height <= 0 && kbps < 800) height = 720;
    if (fps <= 0 && kbps < 300 && height == 720) fps = 15;
  }
  if (height > 0 && (srcHeight <= 0 || height < srcHeight)) filters << QString("scale=-2:%1").arg(height);
  if (fps > 0) filters << QString("fps=%1").arg(fps);
  if (!filters.isEmpty()) v += { "-vf", filters.join(',') };
  v += { "-c:a", "aac", "-b:a", QString("%1k").arg(audioKbps) };
  if (audioKbps < 64) v += { "-ac", "1" };
  const QString muxer = fmt == "mkv" ? "matroska" : fmt == "mov" ? "mov" : "mp4";
  QStringList tail = { "-f", muxer };
  if (muxer != "matroska") tail = QStringList{ "-movflags", "+faststart" } + tail;
  if (mode == "size" && kbps > 0) {
    const QString log = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QString("vela-2pass-%1").arg(quintptr(this)));   // (a log per job: two can run at once)
    const QStringList rate = { "-b:v", QString("%1k").arg(kbps), "-passlogfile", log };
#ifdef Q_OS_WIN
    const QString nul = "NUL";
#else
    const QString nul = "/dev/null";
#endif
    QStringList p1 = head + v + rate + QStringList{ "-pass", "1", "-an", "-f", "null", nul };
    { const int a = p1.indexOf("0:a:0?"); if (a > 0) p1.remove(a - 1, 2); }   // (the first pass: picture only, without "-map 0:a:0?")
    return { p1, head + v + rate + QStringList{ "-pass", "2" } + tail + QStringList{ out } };
  }
  return { head + v + QStringList{ "-crf", mode == "video" ? "20" : "23" } + tail + QStringList{ out } };
}

QVariantList Converter::testArgs(const QVariantMap &job, const QString &out) const {
  QVariantList l; for (const QStringList &p : passes(job, out)) l << p; return l;
}

QVariantMap Converter::probe(const QString &file) const {
  const QFileInfo fi(file);
  QVariantMap m{ { "src", QDir::toNativeSeparators(fi.absoluteFilePath()) }, { "name", fi.fileName() }, { "type", "video" }, { "duration", 0 }, { "height", 0 } };
  QProcess p; p.start(ffmpeg(), { "-hide_banner", "-nostdin", "-i", fi.absoluteFilePath() });
  if (!p.waitForFinished(15000)) { p.kill(); return m; }
  const QString info = QString::fromUtf8(p.readAllStandardError());
  const auto d = QRegularExpression("Duration: (\\d+):(\\d+):(\\d+(?:\\.\\d+)?)").match(info);
  if (d.hasMatch()) m["duration"] = d.captured(1).toInt() * 3600 + d.captured(2).toInt() * 60 + d.captured(3).toDouble();
  // the first real picture (a cover in a song is an "attached pic", not a video)
  bool video = false;
  for (const QString &line : info.split('\n')) {
    if (!line.contains("Video:") || line.contains("attached pic")) continue;
    const auto s = QRegularExpression(", (\\d{2,5})x(\\d{2,5})").match(line);
    if (s.hasMatch()) m["height"] = s.captured(2).toInt();
    video = true; break;
  }
  if (!video && info.contains("Audio:")) m["type"] = "audio";
  return m;
}

QString Converter::start(const QVariantMap &job) {
  if (m_proc) return {};
  const QString src = job["src"].toString(), fmt = job["format"].toString(), mode = job["mode"].toString();
  if (!formats().value(fmt).toBool()) { m_error = tr("This format can't be made here"); emit changed(); return {}; }
  // next to the source, never over a file: "Film (compressed).mp4", "Film (2).mp3"
  const QFileInfo fi(src);
  const QString ext = fmt, base = fi.completeBaseName() + (mode == "resolution" || mode == "size" ? " (compressed)" : "");
  QString out = fi.dir().filePath(base + "." + ext);
  for (int n = 2; QFile::exists(out) || QFileInfo(out) == fi; ++n) out = fi.dir().filePath(QString("%1 (%2).%3").arg(base).arg(n).arg(ext));
  m_passes = passes(job, out); m_pass = 0;
  m_duration = job["duration"].toDouble(); m_progress = 0; m_output = out; m_error.clear(); m_log.clear(); m_cancelled = false;
  runPass();
  return out;
}

void Converter::runPass() {
  auto *p = new QProcess(this);
  m_proc = p;
  p->setProcessChannelMode(QProcess::SeparateChannels);
  connect(p, &QProcess::readyReadStandardOutput, this, [this, p]() {
    // "-progress pipe:1": key=value lines; out_time_us is how far it is
    for (const QByteArray &line : p->readAllStandardOutput().split('\n')) {
      if (!line.startsWith("out_time_us=") || m_duration <= 0) continue;
      const double t = line.mid(12).toDouble() / 1e6, part = qBound(0.0, t / m_duration, 1.0);
      m_progress = (m_pass + part) / m_passes.size(); emit changed();
    }
  });
  connect(p, &QProcess::readyReadStandardError, this, [this, p]() { m_log = (m_log + QString::fromUtf8(p->readAllStandardError())).right(4000); });
  connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus st) {
    p->deleteLater(); m_proc = nullptr;
    if (m_cancelled) { QFile::remove(m_output); m_error = tr("Cancelled"); emit changed(); emit finished(false, m_output, m_error); return; }
    if (st != QProcess::NormalExit || code != 0) {
      QFile::remove(m_output);
      const QStringList lines = m_log.split('\n', Qt::SkipEmptyParts);
      m_error = lines.isEmpty() ? tr("FFmpeg stopped") : lines.last().trimmed();
      emit changed(); emit finished(false, m_output, m_error); return;
    }
    if (++m_pass < m_passes.size()) { runPass(); return; }
    m_progress = 1; emit changed(); emit finished(true, m_output, QString());
  });
  p->start(ffmpeg(), m_passes[m_pass]);
  emit changed();
}

void Converter::cancel() {
  if (!m_proc) return;
  m_cancelled = true; m_proc->kill();
}
