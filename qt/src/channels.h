// #165: TV and radio channels from channel lists (.m3u, "IPTV"): a link, a file, or a list an extension points to. They
// stay out of the library: a list can hold over ten thousand channels. Nothing is read before the TV channels page opens.
// The model holds the channels of the chosen list (or the favourites) that match the group and the search.
// Kept in <data>/channels: lists.json (the lists, the favourites) and each list's last copy, refreshed once a day.
#pragma once
#include <QAbstractListModel>
#include <QHash>
#include "jsonmerge.h"
#include <QNetworkAccessManager>
#include <QSet>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class Channels : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(QVariantList lists READ lists NOTIFY listsChanged)   // [{ id, name, host, ext, updated, busy, error }]
  Q_PROPERTY(QString list READ list WRITE setList NOTIFY listChanged)   // the chosen one; "fav": the favourites
  Q_PROPERTY(QVariantList groups READ groups NOTIFY groupsChanged)      // [{ name, count }] of the chosen list
  Q_PROPERTY(QString group READ group WRITE setGroup NOTIFY filterChanged)   // "": all
  Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY filterChanged)
  Q_PROPERTY(int count READ count NOTIFY filterChanged)
  Q_PROPERTY(int total READ total NOTIFY groupsChanged)
  Q_PROPERTY(int favourites READ favourites NOTIFY favouritesChanged)
public:
  struct Channel { QString name, url, logo, tvgId, userAgent, referrer; QStringList groups; bool radio = false; };
  enum Role { NameRole = Qt::UserRole + 1, UrlRole, LogoRole, GroupRole, FavRole };

  explicit Channels(QObject *parent = nullptr);
  int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
  QVariant data(const QModelIndex &i, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  QVariantList lists() const;
  QString list() const { return m_list; }
  Q_INVOKABLE void setList(const QString &id);   // (invokable: also reads the chosen one, the first time)
  QVariantList groups() const { return m_groups; }
  QString group() const { return m_group; }
  void setGroup(const QString &g);
  QString query() const { return m_query; }
  void setQuery(const QString &q);
  int count() const { return int(m_rows.size()); }
  int total() const { return int(m_all.size()); }
  int favourites() const { return int(m_favs.size()); }

  Q_INVOKABLE QString add(const QString &where, const QString &name);   // a link or a file; its id, or "" (not one). → added()
  Q_INVOKABLE void remove(const QString &id);
  Q_INVOKABLE void rename(const QString &id, const QString &name);
  Q_INVOKABLE void refresh(const QString &id);
  Q_INVOKABLE void syncExtensions(const QVariantList &lists);   // what the extensions add now: [{ name, url, ext }]
  Q_INVOKABLE QVariantMap item(int row) const;                  // as the player takes it: { src, name, remote, type, channel, opts, … }
  Q_INVOKABLE QVariantList around(int row, int n) const;        // at most n channels around it (what Next and Previous walk)
  Q_INVOKABLE int rowOf(const QString &url) const;              // where a channel is in what shows now (-1: not there) (#167)
  Q_INVOKABLE bool isFavourite(const QString &url) const { return m_favUrls.contains(url); }
  Q_INVOKABLE void toggleFavourite(const QVariantMap &item);

  static QList<Channel> parse(const QByteArray &raw, QString *error);
signals:
  void listsChanged();
  void listChanged();
  void groupsChanged();
  void filterChanged();
  void favouritesChanged();
  void added(const QString &id, bool ok, const QString &error);   // a new list was read, or could not be (it is not kept then)
private:
  struct List { QString id, name, where, ext, error; qint64 updated = 0; bool busy = false, fresh = false; };
  QString root() const;
  QString cacheFile(const QString &id) const { return root() + "/" + id + ".m3u"; }
  int indexOf(const QString &id) const;
  void save() const;
  mutable JsonMerge::File m_store;   // #176
  void show();                         // the chosen list's channels into the model
  void filter();
  void received(const QString &id, const QByteArray &data, const QString &error);
  QList<List> m_lists;
  QList<Channel> m_all, m_favs;
  QSet<QString> m_favUrls;
  QList<int> m_rows;                   // what matches, as places in m_all
  QVariantList m_groups;
  qsizetype m_shown = 0;               // how many channels the groups were last counted over
  QString m_list, m_group, m_query;
  QHash<QString, QString> m_chosen;    // #167: the group you chose last in each list, kept for the next start
  void takeGroup() { m_group = m_chosen.value(m_list); }
  QNetworkAccessManager m_net;
};
