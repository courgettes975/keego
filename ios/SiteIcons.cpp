// KEEGO iOS: website icons (see SiteIcons.h).

#include "SiteIcons.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>

namespace
{
    constexpr qint64 MaxIconBytes = 512 * 1024;
    // tried in this order, on the website itself
    const char* const IconPaths[] = {"/apple-touch-icon.png", "/favicon.ico"};
} // namespace

SiteIcons* SiteIcons::instance()
{
    static SiteIcons* icons = new SiteIcons();
    return icons;
}

SiteIcons::SiteIcons(QObject* parent)
    : QObject(parent)
{
    m_enabled = QFile::exists(markerFile());
}

QString SiteIcons::markerFile() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/site-icons.enabled");
}

QString SiteIcons::cacheFile(const QString& host) const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/site-icons");
    return dir + QLatin1Char('/')
           + QString::fromLatin1(QCryptographicHash::hash(host.toUtf8(), QCryptographicHash::Sha256).toHex().left(32))
           + QStringLiteral(".png");
}

bool SiteIcons::enabled() const
{
    return m_enabled;
}

void SiteIcons::setEnabled(bool on)
{
    m_enabled = on;
    if (on) {
        QDir().mkpath(QFileInfo(markerFile()).absolutePath());
        QFile marker(markerFile());
        marker.open(QIODevice::WriteOnly);
    } else {
        QFile::remove(markerFile());
        // the list of cached sites does not stay on the device
        QDir(QFileInfo(cacheFile(QStringLiteral("x"))).absolutePath()).removeRecursively();
        m_memory.clear();
        m_failed.clear();
    }
}

QString SiteIcons::hostOf(const QString& url)
{
    QString text = url.trimmed();
    if (text.isEmpty() || text.startsWith(QLatin1String("{"))) {
        return QString(); // empty, or a placeholder / reference
    }
    if (!text.contains(QLatin1String("://"))) {
        text.prepend(QStringLiteral("https://"));
    }
    const QUrl parsed(text);
    if (!parsed.isValid() || (parsed.scheme() != QLatin1String("https") && parsed.scheme() != QLatin1String("http"))) {
        return QString();
    }
    const QString host = parsed.host().toLower();
    return host.contains(QLatin1Char('.')) ? host : QString();
}

QPixmap SiteIcons::icon(const QString& host)
{
    if (host.isEmpty() || !m_enabled) {
        return QPixmap();
    }
    if (m_memory.contains(host)) {
        return m_memory.value(host);
    }
    QImage cached(cacheFile(host));
    if (!cached.isNull()) {
        m_memory.insert(host, QPixmap::fromImage(cached));
        return m_memory.value(host);
    }
    if (!m_pending.contains(host) && !m_failed.contains(host)) {
        m_pending.insert(host);
        fetch(host, 0);
    }
    return QPixmap();
}

void SiteIcons::fetch(const QString& host, int attempt)
{
    if (attempt >= int(std::size(IconPaths))) {
        m_pending.remove(host);
        m_failed.insert(host); // not asked again in this session
        return;
    }
    if (!m_network) {
        m_network = new QNetworkAccessManager(this);
    }
    QUrl url;
    url.setScheme(QStringLiteral("https")); // HTTPS only, even when the entry says http
    url.setHost(host);
    url.setPath(QString::fromLatin1(IconPaths[attempt]));
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KEEGO"));
    QNetworkReply* reply = m_network->get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > MaxIconBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, host, attempt] {
        reply->deleteLater();
        if (!m_enabled) {
            m_pending.remove(host);
            return;
        }
        QImage image;
        if (reply->error() == QNetworkReply::NoError) {
            image.loadFromData(reply->readAll());
        }
        if (image.isNull() || image.width() < 16) {
            fetch(host, attempt + 1);
            return;
        }
        image = image.scaled(128, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QDir().mkpath(QFileInfo(cacheFile(host)).absolutePath());
        image.save(cacheFile(host), "PNG");
        m_memory.insert(host, QPixmap::fromImage(image));
        m_pending.remove(host);
        emit iconReady(host);
    });
}
