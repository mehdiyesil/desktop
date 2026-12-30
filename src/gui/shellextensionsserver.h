/*
 * SPDX-FileCopyrightText: 2022 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "accountfwd.h"

#include <QHash>
#include <QObject>
#include <QLocalServer>
#include <QMutex>
#include <QSize>
#include <QVariant>

class QJsonDocument;
class QLocalSocket;
class QNetworkReply;

namespace OCC {
class ShellExtensionsServer : public QObject
{
    struct ThumbnailRequestInfo
    {
        QString path;
        QSize size;
        QString folderAlias;

        [[nodiscard]] bool isValid() const { return !path.isEmpty() && !size.isEmpty() && !folderAlias.isEmpty(); }
    };

    struct CustomStateRequestInfo
    {
        QString path;
        QString folderAlias;

        bool isValid() const { return !path.isEmpty() && !folderAlias.isEmpty(); }
    };

    Q_OBJECT
public:
    ShellExtensionsServer(QObject *parent = nullptr);
    ~ShellExtensionsServer() override;

    static QString getFetchThumbnailPath();

    void setIsSharedInvalidationInterval(qint64 interval);

Q_SIGNALS:
    void directoryListingIterationFinished(const QString &folderAlias);

private:
    void sendJsonMessageWithVersion(QLocalSocket *socket, const QVariantMap &message);
    void sendEmptyDataAndCloseSession(QLocalSocket *socket);
    void closeSession(QLocalSocket *socket);
    void processCustomStateRequest(QLocalSocket *socket, const CustomStateRequestInfo &customStateRequestInfo);
    void processThumbnailRequest(QLocalSocket *socket, const ThumbnailRequestInfo &thumbnailRequestInfo);

    void setFileTags(const QString &folderAlias, const QString &filePathRelative, const QStringList &tags);
    void setFileUploadTime(const QString &folderAlias, const QString &filePathRelative, qint64 uploadTime);
    [[nodiscard]] qint64 fileUploadTime(const QString &folderAlias, const QString &filePathRelative) const;
    [[nodiscard]] bool hasFileTags(const QString &folderAlias, const QString &filePathRelative) const;
    [[nodiscard]] QStringList fileTags(const QString &folderAlias, const QString &filePathRelative) const;

    // Folders have no upload time on the server itself. The optional "grouptags" server app can tell it,
    // taken once from the files inside a folder; without that app the folder keeps an empty upload time.
    void fetchFolderUploadTimes(const AccountPtr &account, const QString &folderAlias, const QHash<qint64, QString> &folders);

    void parseCustomStateRequest(QLocalSocket *socket, const QVariantMap &message);
    void parseThumbnailRequest(QLocalSocket *socket, const QVariantMap &message);

private Q_SLOTS:
    void slotNewConnection();

private:
    QLocalServer _localServer;
    QStringList _runningLsColJobsForPaths;
    QMap<qintptr, QMetaObject::Connection> _customStateSocketConnections;
    // keyed by folder alias and relative file path; only files that have tags are stored
    QHash<QString, QStringList> _fileTags;
    QHash<QString, qint64> _fileUploadTimes;
    qint64 _isSharedInvalidationInterval = 0;
    qint64 _folderUploadTimesRetryAfterMs = 0;
};
} // namespace OCC
