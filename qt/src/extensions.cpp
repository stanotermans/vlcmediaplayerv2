#include "extensions.h"
#include <QColor>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QRawFont>
#include <QUrl>
#include <QtCore/private/qzipreader_p.h>

// what an extension may hold (no code: only data), and how much
static const QStringList ALLOWED = { "json", "md", "txt", "png", "svg", "jpg", "sf2", "sf3", "ttf", "otf", "woff", "woff2", "m3u", "m3u8" };
static const qint64 MAX_TOTAL = 400ll << 20, MAX_FILE = 300ll << 20;
static const QStringList THEME_COLORS = { "bg", "bg2", "panel", "panel2", "panel3", "line", "track", "text", "text2", "muted", "dim", "edge", "stage", "floor" };

Extensions::Extensions(QObject *parent) : QObject(parent) { load(); }

QString Extensions::root() const {
  const QString d = qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + "/extensions";
  QDir().mkpath(d); return d;
}
QString Extensions::catalogUrl() const {
  return qEnvironmentVariable("VLCR_EXT_CATALOG", "https://raw.githubusercontent.com/stanotermans/vlcmediaplayerv2/main/extensions/index.json");
}
int Extensions::compareVersions(const QString &a, const QString &b) {
  const QStringList x = a.split('.'), y = b.split('.');
  for (int i = 0; i < qMax(x.size(), y.size()); i++) {
    const int p = i < x.size() ? x[i].toInt() : 0, q = i < y.size() ? y[i].toInt() : 0;
    if (p != q) return p < q ? -1 : 1;
  }
  return 0;
}
static bool safePath(const QString &p) {
  if (p.isEmpty() || p.startsWith('/') || p.startsWith('\\') || p.contains(':') || p.contains('\\')) return false;
  for (const QString &part : p.split('/')) if (part == "..") return false;
  return true;
}

void Extensions::load() {
  m_installed.clear();
  { QFile f(root() + "/state.json"); if (f.open(QIODevice::ReadOnly)) m_off = QJsonDocument::fromJson(f.readAll()).object()["off"].toObject().toVariantMap(); }
  for (const QFileInfo &d : QDir(root()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
    if (d.fileName().startsWith('.')) continue;
    QFile f(d.absoluteFilePath() + "/extension.json");
    if (!f.open(QIODevice::ReadOnly)) continue;
    QVariantMap m = check(QJsonDocument::fromJson(f.readAll()).object().toVariantMap(), d.absoluteFilePath());
    if (m.contains("error") || m["id"].toString() != d.fileName()) continue;
    m["enabled"] = !m_off.contains(m["id"].toString());
    m_installed << m;
  }
  emit changed();
}
void Extensions::saveState() const {
  QSaveFile f(root() + "/state.json");
  if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject{ { "off", QJsonObject::fromVariantMap(m_off) } }).toJson()); f.commit(); }
}

// the manifest checked against its folder: what it adds is well formed and its files are there
QVariantMap Extensions::check(const QVariantMap &in, const QString &dir) const {
  const auto fail = [](const QString &e) { return QVariantMap{ { "error", e } }; };
  QVariantMap m = in;
  const QString id = m["id"].toString();
  if (!QRegularExpression("^[a-z0-9][a-z0-9._-]{1,63}$").match(id).hasMatch()) return fail(tr("The extension has no valid id"));
  if (m["name"].toString().trimmed().isEmpty()) return fail(tr("The extension has no name"));
  if (m["version"].toString().isEmpty()) m["version"] = "1.0";
  if (!m["minVela"].toString().isEmpty() && compareVersions(QCoreApplication::applicationVersion(), m["minVela"].toString()) < 0)
    return fail(tr("This extension needs Vela Player %1 or newer").arg(m["minVela"].toString()));
  const QVariantMap c = m["contributes"].toMap();
  QStringList types; QVariantMap out;
  const auto file = [&](const QVariant &v, const QStringList &exts, QString *abs) {
    const QString p = v.toString();
    if (!safePath(p) || !exts.contains(QFileInfo(p).suffix().toLower())) return false;
    *abs = QDir(dir).absoluteFilePath(p);
    return QFileInfo(*abs).isFile();
  };
  QVariantList themes;
  for (const QVariant &v : c["themes"].toList()) {
    QVariantMap t = v.toMap(), colors;
    const QString tid = t["id"].toString().isEmpty() ? t["name"].toString() : t["id"].toString();
    if (tid.isEmpty() || t["name"].toString().isEmpty()) return fail(tr("A theme has no name"));
    const QString base = t["base"].toString();
    if (!base.isEmpty() && base != "dark" && base != "light" && base != "black") return fail(tr("A theme's base must be dark, light or black"));
    const QVariantMap cs = t["colors"].toMap();
    for (auto it = cs.begin(); it != cs.end(); ++it) {
      if (!THEME_COLORS.contains(it.key())) continue;
      if (!QColor::isValidColorName(it.value().toString()) || !it.value().toString().startsWith('#')) return fail(tr("Theme %1: %2 is not a colour").arg(t["name"].toString(), it.key()));
      colors[it.key()] = it.value().toString();
    }
    if (!t["accent"].toString().isEmpty() && !QColor::isValidColorName(t["accent"].toString())) return fail(tr("Theme %1: the accent is not a colour").arg(t["name"].toString()));
    themes << QVariantMap{ { "key", id + "/" + tid }, { "name", t["name"].toString() }, { "base", base.isEmpty() ? "dark" : base }, { "accent", t["accent"].toString() }, { "colors", colors } };
  }
  if (!themes.isEmpty()) { out["themes"] = themes; types << "themes"; }
  QVariantList sfs;
  for (const QVariant &v : c["soundfonts"].toList()) {
    const QVariantMap s = v.toMap(); QString abs;
    if (!file(s["file"], { "sf2", "sf3" }, &abs)) return fail(tr("A SoundFont file is missing: %1").arg(s["file"].toString()));
    sfs << QVariantMap{ { "name", s["name"].toString().isEmpty() ? QFileInfo(abs).completeBaseName() : s["name"].toString() }, { "file", QDir::toNativeSeparators(abs) } };
  }
  if (!sfs.isEmpty()) { out["soundfonts"] = sfs; types << "soundfonts"; }
  QVariantList fonts;
  for (const QVariant &v : c["fonts"].toList()) {
    const QVariantMap s = v.toMap(); QString abs;
    if (!file(s["file"], { "ttf", "otf", "woff", "woff2" }, &abs)) return fail(tr("A font file is missing: %1").arg(s["file"].toString()));
    QString name = s["name"].toString();
    if (name.isEmpty()) name = QRawFont(abs, 12).familyName();   // (the font's own family name)
    if (name.isEmpty()) name = QFileInfo(abs).completeBaseName();
    fonts << QVariantMap{ { "name", name }, { "file", QDir::toNativeSeparators(abs) } };
  }
  if (!fonts.isEmpty()) { out["fonts"] = fonts; types << "fonts"; }
  QVariantList stations;
  for (const QVariant &v : c["stations"].toList()) {
    const QVariantMap s = v.toMap();
    const QUrl u(s["url"].toString());
    if (!u.isValid() || !QStringList{ "http", "https", "rtsp", "rtmp", "mms" }.contains(u.scheme().toLower()) || s["name"].toString().isEmpty())
      return fail(tr("A station needs a name and an http(s) address"));
    stations << QVariantMap{ { "name", s["name"].toString() }, { "url", u.toString() }, { "group", s["group"].toString() } };
  }
  if (!stations.isEmpty()) { out["stations"] = stations; types << "stations"; }
  QVariantList channels;   // #165: links to channel lists (.m3u); the channels themselves are not in the extension
  for (const QVariant &v : c["channels"].toList()) {
    const QVariantMap s = v.toMap();
    const QUrl u(s["url"].toString());
    if (!u.isValid() || u.host().isEmpty() || !QStringList{ "http", "https" }.contains(u.scheme().toLower()) || s["name"].toString().isEmpty())
      return fail(tr("A channel list needs a name and an http(s) address"));
    channels << QVariantMap{ { "name", s["name"].toString() }, { "url", u.toString() } };
  }
  if (!channels.isEmpty()) { out["channels"] = channels; types << "channels"; }
  if (types.isEmpty()) return fail(tr("The extension adds nothing Vela knows"));
  m["contributes"] = out; m["types"] = types; m["dir"] = QDir::toNativeSeparators(dir);
  return m;
}

QVariantMap Extensions::installFile(const QString &path) {
  const auto fail = [](const QString &e) { return QVariantMap{ { "ok", false }, { "error", e } }; };
  const QFileInfo fi(path);
  if (!fi.isFile()) return fail(tr("File not found"));
  const QString tmp = root() + "/.new";
  QDir(tmp).removeRecursively(); QDir().mkpath(tmp);
  if (fi.fileName().compare("extension.json", Qt::CaseInsensitive) == 0) {
    // a folder that is being made: its files as they are (the same rules)
    qint64 total = 0;
    QDirIterator it(fi.absolutePath(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
      const QFileInfo f(it.next());
      const QString rel = QDir(fi.absolutePath()).relativeFilePath(f.absoluteFilePath());
      if (rel.startsWith('.') || !ALLOWED.contains(f.suffix().toLower())) continue;
      if ((total += f.size()) > MAX_TOTAL) { QDir(tmp).removeRecursively(); return fail(tr("The extension is too big")); }
      QDir().mkpath(QFileInfo(tmp + "/" + rel).absolutePath());
      QFile::copy(f.absoluteFilePath(), tmp + "/" + rel);
    }
  } else {
    QZipReader zip(fi.absoluteFilePath());
    if (!zip.isReadable() || zip.status() != QZipReader::NoError) { QDir(tmp).removeRecursively(); return fail(tr("Not a Vela Player extension (.velaext)")); }
    qint64 total = 0;
    for (const QZipReader::FileInfo &e : zip.fileInfoList()) {
      if (e.isDir) continue;
      if (!safePath(e.filePath) || e.isSymLink) { QDir(tmp).removeRecursively(); return fail(tr("The extension holds a file outside its folder")); }
      if (!ALLOWED.contains(QFileInfo(e.filePath).suffix().toLower())) continue;   // (anything else is left out)
      if (e.size > MAX_FILE || (total += e.size) > MAX_TOTAL) { QDir(tmp).removeRecursively(); return fail(tr("The extension is too big")); }
      const QByteArray data = zip.fileData(e.filePath);
      QDir().mkpath(QFileInfo(tmp + "/" + e.filePath).absolutePath());
      QFile o(tmp + "/" + e.filePath);
      if (!o.open(QIODevice::WriteOnly) || o.write(data) != data.size()) { QDir(tmp).removeRecursively(); return fail(tr("Could not write the extension")); }
    }
  }
  QFile mf(tmp + "/extension.json");
  if (!mf.open(QIODevice::ReadOnly)) { QDir(tmp).removeRecursively(); return fail(tr("Not a Vela Player extension: extension.json is missing")); }
  QJsonParseError pe;
  const QJsonDocument doc = QJsonDocument::fromJson(mf.readAll(), &pe); mf.close();
  if (pe.error != QJsonParseError::NoError || !doc.isObject()) { QDir(tmp).removeRecursively(); return fail(tr("extension.json is not valid JSON: %1").arg(pe.errorString())); }
  const QVariantMap m = check(doc.object().toVariantMap(), tmp);
  if (m.contains("error")) { QDir(tmp).removeRecursively(); return fail(m["error"].toString()); }
  const QString id = m["id"].toString(), dest = root() + "/" + id;
  const bool updated = QFileInfo::exists(dest);
  QDir(dest).removeRecursively();
  if (!QDir().rename(tmp, dest)) { QDir(tmp).removeRecursively(); return fail(tr("Could not install the extension")); }
  m_off.remove(id); saveState();
  load();
  return { { "ok", true }, { "id", id }, { "name", m["name"] }, { "version", m["version"] }, { "updated", updated } };
}

bool Extensions::remove(const QString &id) {
  if (id.isEmpty() || id.startsWith('.') || id.contains('/') || id.contains('\\')) return false;
  const bool ok = QDir(root() + "/" + id).removeRecursively();
  m_off.remove(id); saveState(); load();
  return ok;
}
void Extensions::setEnabled(const QString &id, bool on) {
  if (on) m_off.remove(id); else m_off[id] = true;
  saveState();
  for (QVariant &v : m_installed) { QVariantMap m = v.toMap(); if (m["id"] == id) { m["enabled"] = on; v = m; } }
  emit changed();
}

QVariantList Extensions::collect(const QString &kind) const {
  QVariantList out;
  for (const QVariant &v : m_installed) {
    const QVariantMap m = v.toMap();
    if (!m["enabled"].toBool()) continue;
    for (const QVariant &x : m["contributes"].toMap()[kind].toList()) { QVariantMap e = x.toMap(); e["ext"] = m["id"]; out << e; }
  }
  return out;
}
QVariantList Extensions::themes() const { return collect("themes"); }
QVariantList Extensions::stations() const { return collect("stations"); }

void Extensions::fetchCatalog() {
  m_catalogState = "loading"; emit catalogChanged();
  const QUrl u(catalogUrl());
  if (u.isLocalFile() || u.scheme().isEmpty() || QFileInfo::exists(catalogUrl())) {   // (testing: a local index.json)
    QFile f(u.isLocalFile() ? u.toLocalFile() : catalogUrl());
    if (!f.open(QIODevice::ReadOnly)) { m_catalogState = tr("The list of extensions could not be loaded"); emit catalogChanged(); return; }
    m_catalog = QJsonDocument::fromJson(f.readAll()).object()["extensions"].toArray().toVariantList(); m_catalogState = "ok"; emit catalogChanged(); return;
  }
  QNetworkRequest req(u); req.setTransferTimeout(20000);
  QNetworkReply *r = m_net.get(req);
  connect(r, &QNetworkReply::finished, this, [this, r]() {
    r->deleteLater();
    if (r->error() != QNetworkReply::NoError) { m_catalogState = tr("The list of extensions could not be loaded: %1").arg(r->errorString()); emit catalogChanged(); return; }
    const QJsonDocument d = QJsonDocument::fromJson(r->readAll());
    m_catalog = d.object()["extensions"].toArray().toVariantList();
    m_catalogState = "ok"; emit catalogChanged();
  });
}

void Extensions::installFromCatalog(const QString &id) {
  QVariantMap e;
  for (const QVariant &v : m_catalog) if (v.toMap()["id"].toString() == id) e = v.toMap();
  const QUrl u(e["download"].toString());
  if (e.isEmpty() || !(u.scheme() == "https" || u.isLocalFile())) { emit done(false, id, tr("This extension can't be downloaded")); return; }
  m_downloading = id; emit catalogChanged();
  const QString sha = e["sha256"].toString().toLower();
  const auto finish = [this, id, sha](const QByteArray &data, const QString &err) {
    m_downloading.clear(); emit catalogChanged();
    if (!err.isEmpty()) { emit done(false, id, err); return; }
    if (!sha.isEmpty() && QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() != sha.toLatin1()) { emit done(false, id, tr("The download is damaged (its checksum doesn't match)")); return; }
    const QString file = root() + "/.download.velaext";
    { QFile f(file); if (!f.open(QIODevice::WriteOnly)) { emit done(false, id, tr("Could not write the extension")); return; } f.write(data); }
    const QVariantMap r = installFile(file);
    QFile::remove(file);
    emit done(r["ok"].toBool(), id, r["error"].toString());
  };
  if (u.isLocalFile()) {
    QFile f(u.toLocalFile());
    if (!f.open(QIODevice::ReadOnly)) finish({}, tr("File not found")); else finish(f.readAll(), QString());
    return;
  }
  QNetworkRequest req(u); req.setTransferTimeout(60000);
  QNetworkReply *r = m_net.get(req);
  connect(r, &QNetworkReply::finished, this, [r, finish]() {
    r->deleteLater();
    if (r->error() != QNetworkReply::NoError) finish({}, r->errorString()); else finish(r->readAll(), QString());
  });
}
