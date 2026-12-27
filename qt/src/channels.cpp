#include "channels.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

static const qint64 MAX_LIST = 64ll << 20, DAY = 24ll * 3600 * 1000;
// what a list may point to: streams, never a file on this computer
static const QStringList STREAMS = { "http", "https", "rtsp", "rtmp", "rtmps", "mms", "mmsh", "udp", "rtp", "srt" };

static bool isWeb(const QString &s) { return s.startsWith("http://", Qt::CaseInsensitive) || s.startsWith("https://", Qt::CaseInsensitive); }
static QString idOf(const QString &where) { return QString::fromLatin1(QCryptographicHash::hash(where.toUtf8(), QCryptographicHash::Sha1).toHex().left(16)); }

Channels::Channels(QObject *parent) : QAbstractListModel(parent) {
  QFile f(root() + "/lists.json");
  if (!f.open(QIODevice::ReadOnly)) return;
  const QByteArray raw = f.readAll(); f.close();
  const QJsonObject o = QJsonDocument::fromJson(raw).object();
  m_store.loaded(raw, o);
  for (const QJsonValue &v : o["lists"].toArray()) {
    List l; l.where = v["where"].toString(); l.id = idOf(l.where); l.name = v["name"].toString(); l.ext = v["ext"].toString(); l.updated = qint64(v["updated"].toDouble());
    if (!l.where.isEmpty() && indexOf(l.id) < 0) m_lists << l;
  }
  for (const QJsonValue &v : o["favourites"].toArray()) {
    Channel c; c.name = v["name"].toString(); c.url = v["url"].toString(); c.logo = v["logo"].toString(); c.tvgId = v["tvgId"].toString();
    c.userAgent = v["userAgent"].toString(); c.referrer = v["referrer"].toString(); c.radio = v["radio"].toBool();
    for (const QJsonValue &g : v["groups"].toArray()) c.groups << g.toString();
    if (!c.url.isEmpty() && !m_favUrls.contains(c.url)) { m_favs << c; m_favUrls << c.url; }
  }
  m_list = o["list"].toString();   // (read when the page asks for it: setList)
  const QJsonObject gs = o["groups"].toObject();
  for (auto it = gs.begin(); it != gs.end(); ++it) m_chosen[it.key()] = it.value().toString();
  takeGroup();
}

QString Channels::root() const {
  const QString d = qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + "/channels";
  QDir().mkpath(d); return d;
}
int Channels::indexOf(const QString &id) const {
  for (int i = 0; i < m_lists.size(); i++) if (m_lists[i].id == id) return i;
  return -1;
}
void Channels::save() const {
  QJsonArray ls, fs; QJsonObject gs;
  for (auto it = m_chosen.begin(); it != m_chosen.end(); ++it) if (it.key() == "fav" || indexOf(it.key()) >= 0) gs[it.key()] = it.value();
  for (const List &l : m_lists) if (!l.fresh) ls << QJsonObject{ { "where", l.where }, { "name", l.name }, { "ext", l.ext }, { "updated", double(l.updated) } };
  for (const Channel &c : m_favs)
    fs << QJsonObject{ { "name", c.name }, { "url", c.url }, { "logo", c.logo }, { "tvgId", c.tvgId }, { "userAgent", c.userAgent }, { "referrer", c.referrer },
                       { "radio", c.radio }, { "groups", QJsonArray::fromStringList(c.groups) } };
  m_store.write(root() + "/lists.json", QJsonObject{ { "lists", ls }, { "favourites", fs }, { "list", m_list }, { "groups", gs } }, QJsonDocument::Indented);
}

// ---------- reading a list ----------
// #EXTINF:-1 tvg-id="…" tvg-logo="…" group-title="News;Public",Name — then maybe #EXTGRP / #EXTVLCOPT — then the address
QList<Channels::Channel> Channels::parse(const QByteArray &raw, QString *error) {
  QList<Channel> out;
  QString text = QString::fromUtf8(raw);
  if (text.contains(QChar(0xFFFD))) text = QString::fromLatin1(raw);
  if (text.startsWith(QChar(0xFEFF))) text.remove(0, 1);
  const QStringView head = QStringView(text).left(4000).trimmed();
  if (head.startsWith(u'<') || head.startsWith(u'{')) { *error = tr("This is a web page, not a channel list. Use the link to the .m3u file itself"); return out; }
  if (text.contains("#EXT-X-TARGETDURATION") || text.contains("#EXT-X-STREAM-INF")) { *error = tr("This is a single stream, not a channel list. Open it with “Open network stream”"); return out; }
  Channel c; QSet<QString> seen;
  for (QStringView line : QStringView(text).split(u'\n')) {
    line = line.trimmed();
    if (line.isEmpty()) continue;
    if (line.startsWith(u"#EXTINF:", Qt::CaseInsensitive)) {
      c = Channel();
      qsizetype i = 8; const qsizetype n = line.size();
      QString logo, group;
      while (i < n && line[i] != u',') {   // key="value" (a comma inside quotes belongs to the value), up to the comma before the name
        if (line[i] != u'"') { i++; continue; }
        const qsizetype end = line.indexOf(u'"', i + 1);
        if (end < 0) { i++; continue; }
        qsizetype k = i - 1; if (k >= 0 && line[k] == u'=') k--;
        const qsizetype stop = k + 1; while (k >= 0 && !line[k].isSpace()) k--;
        const QStringView key = line.mid(k + 1, stop - k - 1), val = line.mid(i + 1, end - i - 1).trimmed();
        const auto is = [&](const char16_t *s) { return key.compare(QStringView(s), Qt::CaseInsensitive) == 0; };
        if (is(u"tvg-logo") || is(u"logo")) c.logo = val.toString();
        else if (is(u"group-title")) group = val.toString();
        else if (is(u"tvg-id")) c.tvgId = val.toString();
        else if (is(u"tvg-name") && c.name.isEmpty()) c.name = val.toString();
        else if (is(u"http-user-agent") || is(u"user-agent")) c.userAgent = val.toString();
        else if (is(u"http-referrer")) c.referrer = val.toString();
        else if (is(u"radio")) c.radio = val.compare(u"true", Qt::CaseInsensitive) == 0;
        i = end + 1;
      }
      const QString name = i < n ? line.mid(i + 1).trimmed().toString() : QString();
      if (!name.isEmpty()) c.name = name;
      if (!isWeb(c.logo)) c.logo.clear();
      for (const QString &g : group.split(';', Qt::SkipEmptyParts)) if (!g.trimmed().isEmpty() && !c.groups.contains(g.trimmed())) c.groups << g.trimmed();
    } else if (line.startsWith(u"#EXTGRP:", Qt::CaseInsensitive)) {
      const QString g = line.mid(8).trimmed().toString(); if (c.groups.isEmpty() && !g.isEmpty()) c.groups << g;
    } else if (line.startsWith(u"#EXTVLCOPT:", Qt::CaseInsensitive)) {
      // (only these two: a list must not set other options of libVLC)
      const QStringView o = line.mid(11).trimmed();
      if (o.startsWith(u"http-user-agent=")) c.userAgent = o.mid(16).toString();
      else if (o.startsWith(u"http-referrer=")) c.referrer = o.mid(14).toString();
    } else if (!line.startsWith(u'#')) {
      QString url = line.toString();
      const qsizetype bar = url.indexOf('|');   // (Kodi's way: address|User-Agent=…&Referer=…)
      if (bar > 0) {
        for (const QString &p : url.mid(bar + 1).split('&')) {
          const QString v = QUrl::fromPercentEncoding(p.section('=', 1).toUtf8());
          if (p.startsWith("user-agent=", Qt::CaseInsensitive)) c.userAgent = v;
          else if (p.startsWith("referer=", Qt::CaseInsensitive) || p.startsWith("referrer=", Qt::CaseInsensitive)) c.referrer = v;
        }
        url.truncate(bar);
      }
      const qsizetype colon = url.indexOf("://");
      if (colon > 0 && STREAMS.contains(url.left(colon).toLower()) && !seen.contains(url)) {
        seen << url; c.url = url;
        if (c.name.isEmpty()) c.name = QUrl(url).host();
        out << c;
      }
      c = Channel();
    }
  }
  if (out.isEmpty()) *error = tr("No channels found in this list");
  return out;
}

// ---------- the lists ----------
QVariantList Channels::lists() const {
  QVariantList out;
  for (const List &l : m_lists) {
    if (l.fresh) continue;   // (being read for the first time)
    // (only the host is shown: the link of a paid service holds the user name and password)
    out << QVariantMap{ { "id", l.id }, { "name", l.name }, { "host", isWeb(l.where) ? QUrl(l.where).host() : QFileInfo(l.where).fileName() },
                        { "ext", l.ext }, { "updated", double(l.updated) }, { "busy", l.busy }, { "error", l.error } };
  }
  return out;
}

QString Channels::add(const QString &given, const QString &name) {
  QString where = given.trimmed();
  if (where.startsWith("file:", Qt::CaseInsensitive)) where = QUrl(where).toLocalFile();
  if (!isWeb(where)) { where = QDir::cleanPath(where); if (where.isEmpty() || !QFileInfo(where).isFile()) return QString(); }
  else if (QUrl(where).host().isEmpty()) return QString();
  const QString id = idOf(where);
  if (const int i = indexOf(id); i >= 0) {   // (there already)
    if (m_lists[i].fresh) return id;
    if (!name.trimmed().isEmpty()) rename(id, name);
    setList(id); refresh(id); return id;
  }
  List l; l.id = id; l.where = where; l.fresh = true;
  l.name = !name.trimmed().isEmpty() ? name.trimmed() : isWeb(where) ? QUrl(where).host() : QFileInfo(where).completeBaseName();
  m_lists << l;
  refresh(id);
  return id;
}
void Channels::remove(const QString &id) {
  const int i = indexOf(id); if (i < 0) return;
  m_lists.removeAt(i); QFile::remove(cacheFile(id)); QFile::remove(cacheFile(id) + ".urls");
  if (m_list == id) { m_list = m_lists.isEmpty() ? QString() : m_lists.first().id; takeGroup(); emit listChanged(); show(); }
  save(); emit listsChanged();
}
void Channels::rename(const QString &id, const QString &name) {
  const int i = indexOf(id); if (i < 0 || name.trimmed().isEmpty()) return;
  m_lists[i].name = name.trimmed(); save(); emit listsChanged();
}
void Channels::refresh(const QString &id) {
  const int i = indexOf(id); if (i < 0 || m_lists[i].busy) return;
  m_lists[i].busy = true; m_lists[i].error.clear(); emit listsChanged();
  const QString where = m_lists[i].where;
  if (!isWeb(where)) {
    QMetaObject::invokeMethod(this, [this, id, where]() {
      QFile f(where);
      if (f.size() > MAX_LIST) received(id, {}, tr("The channel list is too big"));
      else if (!f.open(QIODevice::ReadOnly)) received(id, {}, tr("File not found"));
      else received(id, f.readAll(), {});
    }, Qt::QueuedConnection);
    return;
  }
  QNetworkRequest req{ QUrl(where) }; req.setTransferTimeout(30000);
  req.setHeader(QNetworkRequest::UserAgentHeader, "VLC/3.0.24 LibVLC/3.0.24");   // (what fetches the streams too; some services refuse browsers)
  QNetworkReply *r = m_net.get(req);
  connect(r, &QNetworkReply::downloadProgress, r, [r](qint64 got, qint64) { if (got > MAX_LIST) { r->setProperty("big", true); r->abort(); } });
  connect(r, &QNetworkReply::finished, this, [this, r, id]() {
    r->deleteLater();
    if (r->error() == QNetworkReply::NoError) return received(id, r->readAll(), {});
    // (not errorString: it holds the whole link, with the user name and password of a paid service)
    const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    received(id, {}, r->property("big").toBool() ? tr("The channel list is too big")
                   : code ? tr("The channel list could not be loaded (the server answered %1)").arg(code)
                          : tr("The channel list could not be loaded. Check the link and your connection"));
  });
}

void Channels::received(const QString &id, const QByteArray &data, const QString &err) {
  const int i = indexOf(id); if (i < 0) return;   // (removed meanwhile)
  List &l = m_lists[i];
  QString error = err; QList<Channel> got;
  if (error.isEmpty()) got = parse(data, &error);
  const bool fresh = l.fresh; l.busy = false; l.fresh = false;
  if (!error.isEmpty()) {
    if (fresh) m_lists.removeAt(i); else l.error = error;   // (the last good copy stays)
    emit listsChanged(); if (fresh) emit added(id, false, error);
    return;
  }
  { QSaveFile f(cacheFile(id)); if (f.open(QIODevice::WriteOnly)) { f.write(data); f.commit(); } }
  l.updated = QDateTime::currentMSecsSinceEpoch();
  // a favourite whose address changed follows its channel (the same id and name in the new copy)
  QSet<QString> urls; QHash<QString, int> byName;
  for (int k = 0; k < got.size(); k++) { urls << got[k].url; byName.insert(got[k].tvgId + "\n" + got[k].name, k); }
  QSet<QString> old;
  if (!m_favs.isEmpty()) { QFile f(cacheFile(id) + ".urls"); if (f.open(QIODevice::ReadOnly)) for (const QByteArray &u : f.readAll().split('\n')) old << QString::fromUtf8(u); }
  bool moved = false;
  for (Channel &c : m_favs) {
    if (urls.contains(c.url) || !old.contains(c.url) || c.tvgId.isEmpty()) continue;
    const auto it = byName.constFind(c.tvgId + "\n" + c.name);
    if (it != byName.constEnd() && !m_favUrls.contains(got[*it].url)) { m_favUrls.remove(c.url); c = got[*it]; m_favUrls << c.url; moved = true; }
  }
  { QSaveFile f(cacheFile(id) + ".urls"); if (f.open(QIODevice::WriteOnly)) { for (const QString &u : std::as_const(urls)) f.write(u.toUtf8() + '\n'); f.commit(); } }
  if (fresh || m_list.isEmpty()) { m_list = id; m_group.clear(); m_query.clear(); emit listChanged(); }
  save(); emit listsChanged();
  if (moved) emit favouritesChanged();
  if (m_list == id) { m_all = got; filter(); } else if (moved && m_list == "fav") show();
  if (fresh) emit added(id, true, {});
}

// the lists of the extensions that are on; those of one that was switched off or removed go again
void Channels::syncExtensions(const QVariantList &want) {
  QSet<QString> ids; bool changed = false;
  for (const QVariant &v : want) {
    const QVariantMap m = v.toMap(); const QString where = m["url"].toString(), id = idOf(where);
    ids << id;
    const int i = indexOf(id);
    if (i >= 0) continue;   // (there, or you added it yourself)
    List l; l.id = id; l.where = where; l.name = m["name"].toString(); l.ext = m["ext"].toString();
    m_lists << l; changed = true;
  }
  for (int i = int(m_lists.size()) - 1; i >= 0; i--) if (!m_lists[i].ext.isEmpty() && !ids.contains(m_lists[i].id)) { remove(m_lists[i].id); changed = true; }
  if (changed) { save(); emit listsChanged(); }
}

// ---------- what shows ----------
void Channels::setList(const QString &given) {
  QString id = given;
  if (id != "fav" && indexOf(id) < 0) id = !m_lists.isEmpty() ? m_lists.first().id : m_favs.isEmpty() ? QString() : QString("fav");
  if (id != m_list) { m_list = id; takeGroup(); emit listChanged(); save(); }
  show();
  const int i = indexOf(id);
  if (i >= 0 && (m_all.isEmpty() || QDateTime::currentMSecsSinceEpoch() - m_lists[i].updated > DAY)) refresh(id);   // (the last copy shows meanwhile)
}
void Channels::show() {
  m_all.clear();
  if (m_list == "fav") m_all = m_favs;
  else if (!m_list.isEmpty()) { QFile f(cacheFile(m_list)); QString e; if (f.open(QIODevice::ReadOnly)) m_all = parse(f.readAll(), &e); }
  filter();
}
void Channels::setGroup(const QString &g) {
  if (g == m_group) return;
  m_group = g; if (g.isEmpty()) m_chosen.remove(m_list); else m_chosen[m_list] = g;
  save(); filter();
}
void Channels::setQuery(const QString &q) { const QString t = q.trimmed(); if (t == m_query) return; m_query = t; filter(); }
void Channels::filter() {
  QHash<QString, int> n;
  for (const Channel &c : std::as_const(m_all)) for (const QString &g : c.groups) n[g]++;
  if (!m_all.isEmpty() && !m_group.isEmpty() && !n.contains(m_group)) m_group.clear();   // (gone from the list)
  QStringList names = n.keys();
  std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return QString::localeAwareCompare(a, b) < 0; });
  QVariantList groups;
  for (const QString &g : std::as_const(names)) groups << QVariantMap{ { "name", g }, { "count", n[g] } };
  const QStringList words = m_query.split(' ', Qt::SkipEmptyParts);
  beginResetModel();
  m_rows.clear();
  for (int i = 0; i < m_all.size(); i++) {
    const Channel &c = m_all[i];
    if (!m_group.isEmpty() && !c.groups.contains(m_group)) continue;
    if (std::all_of(words.begin(), words.end(), [&](const QString &w) { return c.name.contains(w, Qt::CaseInsensitive); })) m_rows << i;
  }
  endResetModel();
  // (only when they changed: the column of groups keeps its place while you choose and search)
  if (groups != m_groups || m_shown != m_all.size()) { m_groups = groups; m_shown = m_all.size(); emit groupsChanged(); }
  emit filterChanged();
}

QHash<int, QByteArray> Channels::roleNames() const { return { { NameRole, "name" }, { UrlRole, "url" }, { LogoRole, "logo" }, { GroupRole, "group" }, { FavRole, "fav" } }; }
QVariant Channels::data(const QModelIndex &i, int role) const {
  if (i.row() < 0 || i.row() >= m_rows.size()) return {};
  const Channel &c = m_all[m_rows[i.row()]];
  switch (role) {
    case NameRole: return c.name;
    case UrlRole: return c.url;
    case LogoRole: return c.logo;
    case GroupRole: return c.groups.join(" · ");
    case FavRole: return m_favUrls.contains(c.url);
  }
  return {};
}
QVariantMap Channels::item(int row) const {
  if (row < 0 || row >= m_rows.size()) return {};
  const Channel &c = m_all[m_rows[row]];
  QStringList opts;
  if (!c.userAgent.isEmpty()) opts << ":http-user-agent=" + c.userAgent;
  if (!c.referrer.isEmpty()) opts << ":http-referrer=" + c.referrer;
  return { { "src", c.url }, { "name", c.name }, { "remote", true }, { "type", c.radio ? "audio" : "video" }, { "channel", true }, { "opts", opts }, { "logo", c.logo },
           { "tvgId", c.tvgId }, { "userAgent", c.userAgent }, { "referrer", c.referrer }, { "groups", c.groups }, { "thumb", QString() }, { "duration", 0.0 } };
}
QVariantList Channels::around(int row, int n) const {
  QVariantList out;
  const int from = qMax(0, qMin(row - n / 2, int(m_rows.size()) - n)), to = qMin(int(m_rows.size()), from + n);
  for (int i = from; i < to; i++) out << item(i);
  return out;
}
int Channels::rowOf(const QString &url) const {
  if (!url.isEmpty()) for (int i = 0; i < m_rows.size(); i++) if (m_all[m_rows[i]].url == url) return i;
  return -1;
}
void Channels::toggleFavourite(const QVariantMap &it) {
  const QString url = it["src"].toString(); if (url.isEmpty()) return;
  if (m_favUrls.remove(url)) m_favs.removeIf([&](const Channel &c) { return c.url == url; });
  else {
    Channel c; c.url = url; c.name = it["name"].toString(); c.logo = it["logo"].toString(); c.tvgId = it["tvgId"].toString(); c.userAgent = it["userAgent"].toString();
    c.referrer = it["referrer"].toString(); c.groups = it["groups"].toStringList(); c.radio = it["type"].toString() == "audio";
    m_favs << c; m_favUrls << url;
  }
  save(); emit favouritesChanged();
  if (m_list == "fav") show();
  else if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1), { FavRole });
}
