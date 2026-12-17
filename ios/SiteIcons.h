// KEEGO iOS: website icons (logos) for the entries.
//
// Off by default. When the user turns it on, the icon is downloaded directly from the website of the entry, over
// HTTPS only (no third-party icon service): the website learns that its icon was requested, nothing else. Nothing
// from the database is sent. Icons are cached in the app's cache folder; turning the option off deletes the cache.
#pragma once

#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QSet>

class QNetworkAccessManager;

class SiteIcons : public QObject
{
    Q_OBJECT

public:
    static SiteIcons* instance();

    bool enabled() const;
    void setEnabled(bool on);

    // host of an entry URL ("github.com"), empty when the URL has none
    static QString hostOf(const QString& url);

    // the cached icon of a host, or a null pixmap; when allowed, starts a download and emits iconReady later
    QPixmap icon(const QString& host);

signals:
    void iconReady(const QString& host);

private:
    explicit SiteIcons(QObject* parent = nullptr);
    void fetch(const QString& host, int attempt);
    QString cacheFile(const QString& host) const;
    QString markerFile() const;

    QNetworkAccessManager* m_network = nullptr;
    QHash<QString, QPixmap> m_memory;
    QSet<QString> m_pending;
    QSet<QString> m_failed;
    bool m_enabled = false;
};
