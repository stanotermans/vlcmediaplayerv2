// #176: more than one Vela window (each its own process) can be open, and each writes the same files (settings, library,
// channels). A file is written whole, so the last window to write would wipe what another one kept. Here only what this
// window changed since its last write goes into what the file holds now: merge(base, mine, disk).
#pragma once
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>

namespace JsonMerge {
QJsonObject object(const QJsonObject &base, const QJsonObject &mine, const QJsonObject &disk);

// what an entry of a list is known by; empty: the list is taken as one value
inline QString keyOf(const QJsonValue &v) {
  if (v.isString()) return "s:" + v.toString();
  if (v.isObject()) for (const char *k : { "src", "where", "url", "id", "name" }) if (const QJsonValue x = v[QLatin1String(k)]; x.isString()) return QLatin1String(k) + u':' + x.toString();
  return {};
}
inline bool index(const QJsonArray &a, QHash<QString, QJsonValue> &out) {
  for (const QJsonValue &v : a) { const QString k = keyOf(v); if (k.isEmpty() || out.contains(k)) return false; out.insert(k, v); }
  return true;
}
inline QJsonValue value(const QJsonValue &base, const QJsonValue &mine, const QJsonValue &disk, bool newestFirst = false) {
  if (mine == base || mine == disk) return disk;
  if (disk == base) return mine;
  if (mine.isObject() && disk.isObject()) return object(base.toObject(), mine.toObject(), disk.toObject());
  if (!mine.isArray() || !disk.isArray()) return mine;
  const QJsonArray m = mine.toArray(), d = disk.toArray();
  QHash<QString, QJsonValue> bi, mi, di;
  if (!index(base.toArray(), bi) || !index(m, mi) || !index(d, di)) return mine;
  QJsonArray fresh, rest, others;
  for (const QJsonValue &v : m) {
    const QString k = keyOf(v);
    if (di.contains(k)) (bi.contains(k) ? rest : fresh) << value(bi.value(k), v, di.value(k));
    else if (!bi.contains(k)) fresh << v;
    else if (v != bi.value(k)) rest << v;   // (removed elsewhere, but changed here: it stays)
  }
  for (const QJsonValue &v : d) { const QString k = keyOf(v); if (!mi.contains(k) && !bi.contains(k)) others << v; }
  QJsonArray out;
  if (newestFirst) { out = fresh; for (const QJsonValue &v : others) out << v; for (const QJsonValue &v : rest) out << v; return out; }
  // (the order of this window; the other window's entries after it)
  for (const QJsonValue &v : m) {
    const QString k = keyOf(v);
    for (const QJsonArray *a : { &fresh, &rest }) for (const QJsonValue &x : *a) if (keyOf(x) == k) out << x;
  }
  for (const QJsonValue &v : others) out << v;
  return out;
}
inline QJsonObject object(const QJsonObject &base, const QJsonObject &mine, const QJsonObject &disk) {
  QJsonObject out;
  for (auto it = mine.begin(); it != mine.end(); ++it) {
    const QString k = it.key();
    if (disk.contains(k)) out[k] = value(base.value(k), it.value(), disk.value(k), k == QLatin1String("recent"));
    else if (!base.contains(k) || base.value(k) != it.value()) out[k] = it.value();   // (else: removed by the other window)
  }
  for (auto it = disk.begin(); it != disk.end(); ++it) if (!mine.contains(it.key()) && (!base.contains(it.key()) || base.value(it.key()) != it.value())) out[it.key()] = it.value();
  return out;
}

// one file: what it held when this window last read or wrote it, and what this window had then
class File {
public:
  // what was read from it at the start (its bytes), and the values this window made of it
  void loaded(const QByteArray &raw, const QJsonObject &mine) { m_raw = raw; m_base = mine; }
  // returns true when another window had written it meanwhile (its changes are kept)
  bool write(const QString &path, const QJsonObject &mine, QJsonDocument::JsonFormat fmt) {
    QLockFile lock(path + ".lock"); lock.setStaleLockTime(5000); lock.tryLock(3000);   // (not to be had: written all the same)
    QJsonObject out = mine; bool merged = false;
    { QFile f(path);
      if (f.open(QIODevice::ReadOnly)) {
        const QByteArray now = f.readAll();
        if (now != m_raw) { const QJsonDocument d = QJsonDocument::fromJson(now); if (d.isObject()) { out = object(m_base, mine, d.object()); merged = true; } }
      } }
    const QByteArray raw = QJsonDocument(out).toJson(fmt);
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) { f.write(raw); if (f.commit()) { m_raw = merged ? QByteArray() : raw; m_base = mine; } }   // (merged: the file holds more than this window knows, so the next write merges again)
    return merged;
  }
private:
  QByteArray m_raw;
  QJsonObject m_base;
};
}
