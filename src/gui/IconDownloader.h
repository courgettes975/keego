/*
 *  Copyright (C) 2019 KeePassXC Team <team@keepassxc.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef KEEPASSXC_ICONDOWNLOADER_H
#define KEEPASSXC_ICONDOWNLOADER_H

#include <QHash>
#include <QImage>
#include <QTimer>
#include <QUrl>

class QNetworkReply;

class IconDownloader : public QObject
{
    Q_OBJECT

public:
    explicit IconDownloader(QObject* parent = nullptr);
    ~IconDownloader() override;

    // KEEGO: when the entry URL gives no icon (or there is no URL), the websites guessed from the entry title are
    // tried after it, if Config::Security_IconTitleFallback is on. The title is only used on an explicit request.
    void setUrl(const QString& entryUrl, const QString& title = QString());
    void download();

    // websites an entry title may point to (see core/TitleHosts.h)
    static QStringList hostsFromTitle(const QString& title);
    // false when neither the URL nor the title gives anything to try
    bool hasUrlsToTry() const;
    // after finished(): the website guessed from the title that gave the icon, empty when it came from the URL
    QString titleHostFound() const;
    bool iconFoundFromTitle() const;

signals:
    void finished(const QString& entryUrl, const QImage& image);

public slots:
    void abortDownload();

private slots:
    void fetchFinished();
    void fetchReadyRead();

private:
    void addUrlCandidates(const QString& entryUrl);
    void addTitleCandidates(const QString& title);
    void fetchNext();
    void fetchFavicon(const QUrl& url);
    QImage parseImage(QByteArray& imageBytes) const;

    QString m_url;
    QUrl m_fetchUrl;
    QList<QUrl> m_urlsToTry;
    QHash<QUrl, QString> m_titleHosts; // candidate URL -> website guessed from the title
    QString m_currentTitleHost;
    QString m_titleHostFound;
    QByteArray m_bytesReceived;
    QNetworkReply* m_reply;
    QTimer m_timeout;
    int m_redirects;

    friend class TestIconDownloader;
};

#endif // KEEPASSXC_ICONDOWNLOADER_H
