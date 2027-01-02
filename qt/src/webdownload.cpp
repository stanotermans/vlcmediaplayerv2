#include "webdownload.h"
#include "converter.h"
#include "system.h"
#include "ytdlp.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <signal.h>
#endif

bool WebDownload::available() {
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
  return false;
#else
  return !System::store();
#endif
}
WebDownload::~WebDownload() { if (m_proc) { m_proc->disconnect(this); kill(); m_proc->waitForFinished(3000); } }

// yt-dlp is one file that unpacks and starts itself again, and it starts FFmpeg: stopping it means all of them
QProcess *WebDownload::run(const QStringList &a) {
  auto *p = new QProcess(this);
  m_proc = p; m_out.clear();
#ifdef Q_OS_UNIX
  p->setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
#endif
  p->start(YtDlp::programPath(), a);
#ifdef Q_OS_WIN
  if (p->processId()) {   // (a job ends with everything in it, also when Vela itself is gone)
    m_job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    if (HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(p->processId()))) { AssignProcessToJobObject(m_job, h); CloseHandle(h); }
  }
#endif
  return p;
}
void WebDownload::kill() {
  if (!m_proc) return;
#ifdef Q_OS_WIN
  if (m_job) { TerminateJobObject(m_job, 1); CloseHandle(m_job); m_job = nullptr; }
#else
  if (const qint64 pid = m_proc->processId(); pid > 0) ::kill(pid_t(-pid), SIGKILL);
#endif
  m_proc->kill();
}
static void closeJob(void *&j) {
#ifdef Q_OS_WIN
  if (j) CloseHandle(j);
#endif
  j = nullptr;
}

static double sizeOf(const QJsonObject &f, double duration) {
  for (const char *k : { "filesize", "filesize_approx" }) if (const double v = f[QLatin1String(k)].toDouble(); v > 0) return v;
  return f["tbr"].toDouble() * 1000 / 8 * duration;
}

void WebDownload::look(const QString &url, const QString &cookiesFrom) {
  if (m_proc) return;
  const QUrl u(url);
  if (!available() || (u.scheme() != "http" && u.scheme() != "https")) { emit looked({ { "ok", false }, { "error", tr("This link can't be downloaded") } }); return; }
  m_cancelled = false;
  QStringList a{ "-J", "--no-playlist", "--flat-playlist", "--playlist-items", "1", "--no-warnings", "--no-progress", "--compat-options", "no-certifi" };
  QProcess *p = run(a + YtDlp::cookieArgs(cookiesFrom) + QStringList{ "--", url });
  auto *timer = new QTimer(p); timer->setSingleShot(true);
  connect(timer, &QTimer::timeout, this, [this]() { kill(); });
  timer->start(60000);
  const auto end = [this, p](const QVariantMap &m) {
    if (m_proc != p) return;
    p->deleteLater(); m_proc = nullptr; closeJob(m_job); emit changed();
    if (!m_cancelled) emit looked(m);
  };
  connect(p, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end({ { "ok", false }, { "error", tr("yt-dlp could not be started") } }); });
  connect(p, &QProcess::finished, this, [p, end, cookiesFrom](int code, QProcess::ExitStatus st) {
    const QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
    if (st != QProcess::NormalExit || code != 0 || o.isEmpty()) {
      end({ { "ok", false }, { "error", st != QProcess::NormalExit ? tr("yt-dlp took too long") : YtDlp::plainError(p->readAllStandardError(), cookiesFrom) } }); return;
    }
    const auto no = [&end](const QString &why) { end({ { "ok", false }, { "error", why } }); };
    if (o["_type"].toString() == "playlist") return no(tr("This is a list. Open one video of it and use that link."));
    if (o["is_live"].toBool()) return no(tr("A live stream can't be downloaded. Use Record while it plays."));
    const double dur = o["duration"].toDouble();
    // the picture's heights (of a tall video its width, as sites name them), each with about its size: H.264 first up to
    // 1080p, as start() asks for it
    struct Pick { double rank = -1, bytes = 0; bool sound = false; };
    QMap<int, Pick> by; double sound = 0, soundRank = -1; QStringList order; QString original; bool anySound = false, anyPicture = false;
    QJsonArray fs = o["formats"].toArray(); if (fs.isEmpty()) fs << o;
    for (const QJsonValue &v : std::as_const(fs)) {
      const QJsonObject f = v.toObject();
      if (f["has_drm"].toBool() || f["ext"].toString() == "mhtml") continue;
      const int w = f["width"].toInt(), h = f["height"].toInt(), side = w > 0 && h > 0 ? qMin(w, h) : qMax(w, h);
      // ("none": it has none; nothing said: a stream in pieces has its sounds like that, and a plain file holds both)
      const QString vc = f["vcodec"].toString(), ac = f["acodec"].toString();
      const bool pic = vc != "none" && (side > 0 || !vc.isEmpty() || ac.isEmpty()), snd = ac != "none" && (!ac.isEmpty() || vc == "none" || side == 0);
      anyPicture |= pic; anySound |= snd;
      if (pic && side > 0) {
        const double rank = (side <= 1080 && f["vcodec"].toString().startsWith("avc") ? 1e6 : 0) + (f["protocol"].toString().startsWith("http") ? 1e5 : 0) + f["tbr"].toDouble();
        if (rank > by[side].rank) by[side] = { rank, sizeOf(f, dur), snd };
      } else if (snd && !pic) {
        const double rank = (f["ext"].toString() == "m4a" ? 10000 : 0) + f["abr"].toDouble();
        if (rank > soundRank) { soundRank = rank; sound = sizeOf(f, dur); }
        const QString l = f["language"].toString();
        if (!l.isEmpty() && !order.contains(l)) order << l;
        if (!l.isEmpty() && (f["language_preference"].toInt() >= 10 || f["format_note"].toString().contains("original"))) original = l;
      }
    }
    QVariantList heights, langs;
    const QList<int> keys = by.keys();
    for (auto it = keys.crbegin(); it != keys.crend(); ++it) heights << QVariantMap{ { "h", *it }, { "bytes", by[*it].bytes > 0 ? by[*it].bytes + (by[*it].sound ? 0 : sound) : 0 } };
    if (order.size() > 1) for (const QString &l : std::as_const(order)) langs << QVariantMap{ { "lang", l }, { "original", l == original } };
    if (!anyPicture && !anySound) return no(tr("There is nothing here that can be downloaded. The video may be protected."));
    end({ { "ok", true }, { "title", o["title"].toString() }, { "by", o["uploader"].toString(o["extractor_key"].toString()) }, { "site", o["extractor_key"].toString() }, { "duration", dur },
          { "thumb", o["thumbnail"].toString() }, { "picture", anyPicture }, { "sound", anySound }, { "heights", heights }, { "soundBytes", sound }, { "langs", langs } });
  });
  emit changed();
}

QStringList WebDownload::args(const QVariantMap &job, const QString &temp) const {
  const bool audio = job["mode"].toString() == "audio";
  const int h = job["height"].toInt();
  static const QRegularExpression code("^[A-Za-z0-9-]{1,20}$");
  const QString lang = code.match(job["lang"].toString()).hasMatch() ? job["lang"].toString() : QString(), ofLang = lang.isEmpty() ? QString() : "[language=" + lang + "]";
  QStringList a{ "--no-playlist", "--no-warnings", "--no-simulate", "--newline", "--progress", "--no-mtime", "--encoding", "utf-8", "--compat-options", "no-certifi",
                 "--ffmpeg-location", Converter::ffmpeg(),
                 "--progress-template", "download:VELA %(progress.status)s %(progress.downloaded_bytes)s %(progress.total_bytes)s %(progress.total_bytes_estimate)s %(progress.speed)s",
                 "--progress-template", "postprocess:VELAEND", "--print", "after_move:VELAFILE %(filepath)s",
                 "-P", "home:" + job["dir"].toString(), "-P", "temp:" + temp };
  QString name = "%(title).120B [%(id).40B]";
  if (audio) {
    const QString f = job["format"].toString() == "mp3" ? "mp3" : "m4a";
    a << "-f" << (lang.isEmpty() ? QString("ba/b") : "ba" + ofLang + "/ba/b") << "-S" << "acodec:m4a" << "-x" << "--audio-format" << f << "--embed-metadata";
    if (f == "mp3") a << "--audio-quality" << "0";
  } else {
    QString sort = h > 0 ? QString("res:%1").arg(h) : "res";
    sort += ",proto"; if (h > 0 && h <= 1080) sort += ",vcodec:h264";
    a << "-f" << (lang.isEmpty() ? QString("bv*+ba/b") : "bv*+ba" + ofLang + "/bv*+ba/b") << "-S" << sort + ",acodec:m4a" << "--merge-output-format" << "mp4/mkv";
    if (h > 0) name += QString(" %1p").arg(h);
  }
  if (!lang.isEmpty()) name += " " + lang;
  return a << "-o" << name + ".%(ext)s" << YtDlp::cookieArgs(job["cookies"].toString()) << "--" << job["url"].toString();
}

void WebDownload::start(const QVariantMap &job) {
  if (m_proc) return;
  const QString dir = job["dir"].toString(); const QUrl u(job["url"].toString());
  if (!available() || (u.scheme() != "http" && u.scheme() != "https")) { emit finished(false, {}, tr("This link can't be downloaded")); return; }
  // what is not finished yet lives in a folder of its own beside the result, and goes with it
  if (dir.isEmpty() || !QDir().mkpath(dir) || !(m_temp = std::make_unique<QTemporaryDir>(dir + "/.vela-download-XXXXXX"))->isValid()) {
    m_temp.reset(); emit finished(false, {}, tr("Vela can't write in this folder: %1").arg(QDir::toNativeSeparators(dir))); return;
  }
  m_progress = m_speed = m_before = m_now = m_nowTotal = 0; m_bytes = job["bytes"].toDouble(); m_part.clear(); m_file.clear();
  m_cancelled = m_finishing = false; m_busy = true;
  QProcess *p = run(args(job, m_temp->path()));
  const QString cookies = job["cookies"].toString();
  const auto end = [this, p](bool ok, const QString &error) {
    if (m_proc != p) return;
    p->deleteLater(); m_proc = nullptr; closeJob(m_job);
    m_temp.reset(); m_busy = m_finishing = false; if (ok) m_progress = 1;
    emit changed();
    emit finished(ok, ok ? QDir::toNativeSeparators(m_file) : QString(), m_cancelled ? tr("Cancelled") : error);
  };
  connect(p, &QProcess::readyReadStandardOutput, this, [this, p]() {
    m_part += p->readAllStandardOutput();
    for (int i; (i = m_part.indexOf('\n')) >= 0; m_part.remove(0, i + 1)) line(m_part.left(i).trimmed());
  });
  connect(p, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end(false, tr("yt-dlp could not be started")); });
  connect(p, &QProcess::finished, this, [this, p, end, cookies](int code, QProcess::ExitStatus st) {
    if (!m_part.isEmpty()) line(m_part.trimmed());
    const bool ok = !m_cancelled && st == QProcess::NormalExit && code == 0 && QFileInfo(m_file).isFile();
    end(ok, ok ? QString() : YtDlp::plainError(p->readAllStandardError(), cookies));
  });
  emit changed();
}
// VELA status got total about speed (the picture first, then the sound: two files), VELAEND: joining; VELAFILE the file
void WebDownload::line(const QByteArray &l) {
  if (l.startsWith("VELAFILE ")) { m_file = QString::fromUtf8(l.mid(9)); return; }
  if (l.startsWith("VELAEND")) { if (!m_finishing) { m_finishing = true; m_speed = 0; emit changed(); } return; }
  if (!l.startsWith("VELA ")) return;
  const QList<QByteArray> f = l.split(' '); if (f.size() < 6) return;
  const double got = f[2].toDouble(), total = f[3].toDouble() > 0 ? f[3].toDouble() : f[4].toDouble();   // ("NA": 0)
  if (got < m_now) { m_before += m_now; m_nowTotal = 0; }   // (the next file)
  m_now = got; m_nowTotal = total; m_speed = f[5].toDouble();
  const double all = qMax(m_bytes, m_before + qMax(total, got));
  if (all > 0) m_progress = qBound(m_progress, (m_before + got) / all, 0.99);
  emit changed();
}
void WebDownload::cancel() { if (!m_proc) return; m_cancelled = true; kill(); }
