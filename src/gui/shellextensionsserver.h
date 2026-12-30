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

    // Folders have no upload time on the server itself: it is taken once from the oldest file directly inside
    // the folder and then kept (saved in the client settings, so it stays the same after a restart).
    void fetchFolderUploadTimes(const AccountPtr &account, const QString &folderAlias, const QHash<qint64, QString> &folders);

    [[nodiscard]] qint64 storedFolderUploadTime(const QString &folderAlias, qint64 folderId) const;
    void storeFolderUploadTime(const QString &folderAlias, qint64 folderId, qint64 uploadTime);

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
    QHash<QString, qint64> _folderUploadTimesLastAsked;
};
} // namespace OCC
