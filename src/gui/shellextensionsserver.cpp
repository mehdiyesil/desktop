/*
 * SPDX-FileCopyrightText: 2022 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "shellextensionsserver.h"
#include "account.h"
#include "accountstate.h"
#include "common/shellextensionutils.h"
#include <libsync/vfs/cfapi/shellext/configvfscfapishellext.h>
#include "folder.h"
#include "folderman.h"
#include "common/utility.h"
#include <QDir>
#include <QSharedPointer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QLocalSocket>

namespace {
constexpr auto isSharedInvalidationInterval = 2 * 60 * 1000; // 2 minutes, so we don't make fetch sharees requests too often
}

namespace OCC {

Q_LOGGING_CATEGORY(lcShellExtServer, "nextcloud.gui.shellextensions.server", QtInfoMsg)

ShellExtensionsServer::ShellExtensionsServer(QObject *parent)
    : QObject(parent)
{
    _isSharedInvalidationInterval = isSharedInvalidationInterval;
    _localServer.listen(VfsShellExtensions::serverNameForApplicationNameDefault());
    connect(&_localServer, &QLocalServer::newConnection, this, &ShellExtensionsServer::slotNewConnection);
}

ShellExtensionsServer::~ShellExtensionsServer()
{
    for (const auto &connection : _customStateSocketConnections) {
        if (connection) {
            QObject::disconnect(connection);
        }
    }
    _customStateSocketConnections.clear();

    if (!_localServer.isListening()) {
        return;
    }
    _localServer.close();
}

QString ShellExtensionsServer::getFetchThumbnailPath()
{
    return QStringLiteral("/index.php/core/preview");
}

void ShellExtensionsServer::setIsSharedInvalidationInterval(qint64 interval)
{
    _isSharedInvalidationInterval = interval;
}

void ShellExtensionsServer::sendJsonMessageWithVersion(QLocalSocket *socket, const QVariantMap &message)
{
    socket->write(VfsShellExtensions::Protocol::createJsonMessage(message));
    socket->waitForBytesWritten();
}

void ShellExtensionsServer::sendEmptyDataAndCloseSession(QLocalSocket *socket)
{
    sendJsonMessageWithVersion(socket, QVariantMap{});
    closeSession(socket);
}

void ShellExtensionsServer::closeSession(QLocalSocket *socket)
{
    connect(socket, &QLocalSocket::disconnected, this, [socket] {
        socket->close();
        socket->deleteLater();
    });
    socket->disconnectFromServer();
}

void ShellExtensionsServer::processCustomStateRequest(QLocalSocket *socket, const CustomStateRequestInfo &customStateRequestInfo)
{
    if (!customStateRequestInfo.isValid()) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    const auto folder = FolderMan::instance()->folder(customStateRequestInfo.folderAlias);

    if (!folder) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    const auto filePathRelative = QString(customStateRequestInfo.path).remove(folder->path());

    SyncJournalFileRecord record;
    if (!folder->journalDb()->getFileRecord(filePathRelative, &record) || !record.isValid() || record.path().isEmpty()) {
        qCWarning(lcShellExtServer) << "Record not found in SyncJournal for: " << filePathRelative;
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    const auto composeMessageReplyFromRecord = [this, folderAlias = customStateRequestInfo.folderAlias](const SyncJournalFileRecord &record) {
        QVariantList states;
        if (record._lockstate._locked) {
            states.push_back(QString(CUSTOM_STATE_ICON_LOCKED_INDEX).toInt() - QString(CUSTOM_STATE_ICON_INDEX_OFFSET).toInt());
        }
        if (record._isShared) {
            states.push_back(QString(CUSTOM_STATE_ICON_SHARED_INDEX).toInt() - QString(CUSTOM_STATE_ICON_INDEX_OFFSET).toInt());
        }
        return QVariantMap{{VfsShellExtensions::Protocol::CustomStateDataKey,
            QVariantMap{{VfsShellExtensions::Protocol::CustomStateStatesKey, states},
                        {VfsShellExtensions::Protocol::CustomStateTagsKey, fileTags(folderAlias, record.path())},
                        {VfsShellExtensions::Protocol::CustomStateUploadTimeKey, fileUploadTime(folderAlias, record.path())},
                        {VfsShellExtensions::Protocol::CustomStateModTimeKey, record._modtime},
                        {VfsShellExtensions::Protocol::CustomStateLockOwnerKey, record._lockstate._locked ? record._lockstate._lockOwnerDisplayName : QString()},
                        {VfsShellExtensions::Protocol::CustomStateLockTimeKey, record._lockstate._locked ? record._lockstate._lockTime : 0}}}};
    };

    if (hasFileTags(customStateRequestInfo.folderAlias, record.path())
        && QDateTime::currentMSecsSinceEpoch() - record._lastShareStateFetchedTimestamp < _isSharedInvalidationInterval) {
        qCInfo(lcShellExtServer) << record.path() << " record._lastShareStateFetchedTimestamp has less than " << _isSharedInvalidationInterval << " ms difference with QDateTime::currentMSecsSinceEpoch(). Returning data from SyncJournal.";
        sendJsonMessageWithVersion(socket, composeMessageReplyFromRecord(record));
        closeSession(socket);
        return;
    }

    const auto lsColJobPath = [folder, &filePathRelative]() {
        const auto filePathRelativeRemote = QDir(folder->remotePath()).filePath(filePathRelative);
        // either get parent's path, or, return '/' if we are in the root folder
        auto recordPathSplit = filePathRelativeRemote.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (recordPathSplit.size() > 1) {
            recordPathSplit.removeLast();
            return recordPathSplit.join(QLatin1Char('/'));
        }
        return QStringLiteral("/");
    }();

    if (_runningLsColJobsForPaths.contains(lsColJobPath)) {
        qCInfo(lcShellExtServer) << "LsColJob is already running for path: " << lsColJobPath;
        sendJsonMessageWithVersion(socket, composeMessageReplyFromRecord(record));
        closeSession(socket);
        return;
    }

    _customStateSocketConnections.insert(socket->socketDescriptor(), QObject::connect(this, &ShellExtensionsServer::directoryListingIterationFinished, [this, socket, filePathRelative, composeMessageReplyFromRecord](const QString &folderAlias) {
        {
            const auto connection = _customStateSocketConnections[socket->socketDescriptor()];
            if (connection) {
                QObject::disconnect(connection);
            }
            _customStateSocketConnections.remove(socket->socketDescriptor());
        }

        const auto folder = FolderMan::instance()->folder(folderAlias);
        SyncJournalFileRecord record;
        if (!folder || !folder->journalDb()->getFileRecord(filePathRelative, &record) || !record.isValid()) {
            qCWarning(lcShellExtServer) << "Record not found in SyncJournal for: " << filePathRelative;
            sendEmptyDataAndCloseSession(socket);
            return;
        }
        qCInfo(lcShellExtServer) << "Sending reply from LsColJob for socket: " << socket->socketDescriptor() << " and record: " << record.path();
        sendJsonMessageWithVersion(socket, composeMessageReplyFromRecord(record));
        closeSession(socket);
    }));

    auto *const lsColJob = new LsColJob(folder->accountState()->account(), QDir::cleanPath(folder->remotePath() + lsColJobPath));
    lsColJob->setProperties({QByteArrayLiteral("http://owncloud.org/ns:share-types"), QByteArrayLiteral("http://owncloud.org/ns:permissions"), QByteArrayLiteral("http://nextcloud.org/ns:is-mount-root"), QByteArrayLiteral("http://nextcloud.org/ns:system-tags"), QByteArrayLiteral("http://nextcloud.org/ns:upload_time"), QByteArrayLiteral("http://owncloud.org/ns:fileid")});

    const auto folderAlias = customStateRequestInfo.folderAlias;
    // folders of this listing that still need an upload time: file id -> path relative to the sync folder
    const auto foldersWithoutUploadTime = QSharedPointer<QHash<qint64, QString>>::create();

    QObject::connect(lsColJob, &LsColJob::directoryListingIterated, this, [this, folderAlias, lsColJobPath, foldersWithoutUploadTime](const QString &name, const QMap<QString, QString> &properties) {
        const auto folder = FolderMan::instance()->folder(folderAlias);

        if (!folder) {
            qCWarning(lcShellExtServer) << "No folder found for folderAlias: " << folderAlias;
            return;
        }

        SyncJournalFileRecord record;
        const auto filePathWithoutDavPath = QString(name).remove(folder->accountState()->account()->davPathRoot());
        const auto filePathAdjusted = (filePathWithoutDavPath.size() > 1 && filePathWithoutDavPath.startsWith(QLatin1Char('/'))) ? filePathWithoutDavPath.mid(1) : filePathWithoutDavPath;
        if (filePathAdjusted.isEmpty() || filePathAdjusted == lsColJobPath) {
            // we are skipping the first item as it is the current path, but we are interested in nested items
            return;
        }
        if (!folder || !folder->journalDb()->getFileRecord(filePathAdjusted, &record) || !record.isValid()) {
            return;
        }

        setFileTags(folderAlias, record.path(), VfsShellExtensions::tagsFromSystemTagsProperty(properties.value(QStringLiteral("system-tags"))));
        setFileUploadTime(folderAlias, record.path(), properties.value(QStringLiteral("upload_time")).toLongLong());
        if (record.isDirectory() && fileUploadTime(folderAlias, record.path()) <= 0) {
            const auto folderId = properties.value(QStringLiteral("fileid")).toLongLong();
            if (folderId > 0) {
                const auto stored = storedFolderUploadTime(folderAlias, folderId);
                if (stored > 0) {
                    setFileUploadTime(folderAlias, record.path(), stored);
                } else {
                    foldersWithoutUploadTime->insert(folderId, record.path());
                }
            }
        }

        const auto isIncomingShare = properties.contains(QStringLiteral("permissions")) && RemotePermissions::fromServerString(properties.value(QStringLiteral("permissions"))).hasPermission(OCC::RemotePermissions::IsShared);

        const auto sharedByMe = !properties.value(QStringLiteral("share-types")).isEmpty();

        record._sharedByMe = sharedByMe;

        record._isShared = isIncomingShare || sharedByMe;
        record._lastShareStateFetchedTimestamp = QDateTime::currentMSecsSinceEpoch();

        if (!folder->journalDb()->setFileRecord(record)) {
            qCWarning(lcShellExtServer) << "Could not set file record for path: " << record._path;
            Q_EMIT directoryListingIterationFinished(folderAlias);
            return;
        }
    });

    QObject::connect(lsColJob, &LsColJob::finishedWithError, this, [this, folderAlias, lsColJobPath](QNetworkReply *reply) {
        _runningLsColJobsForPaths.removeOne(lsColJobPath);
        const auto httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        qCWarning(lcShellExtServer) << "LSCOL job error" << reply->errorString() << httpCode << reply->error();
        Q_EMIT directoryListingIterationFinished(folderAlias);
    });

    QObject::connect(lsColJob, &LsColJob::finishedWithoutError, this, [this, folderAlias, lsColJobPath, foldersWithoutUploadTime]() {
        _runningLsColJobsForPaths.removeOne(lsColJobPath);
        const auto folder = FolderMan::instance()->folder(folderAlias);
        if (folder && !foldersWithoutUploadTime->isEmpty()) {
            fetchFolderUploadTimes(folder->accountState()->account(), folderAlias, *foldersWithoutUploadTime);
            return;
        }
        Q_EMIT directoryListingIterationFinished(folderAlias);
    });

    _runningLsColJobsForPaths.push_back(lsColJobPath);
    lsColJob->start();
}

void ShellExtensionsServer::fetchFolderUploadTimes(const AccountPtr &account, const QString &folderAlias, const QHash<qint64, QString> &folders)
{
    constexpr auto maxFoldersPerListing = 20;
    constexpr qint64 retryEmptyFolderAfterMs = 20 * 1000;
    const auto now = QDateTime::currentMSecsSinceEpoch();
    const auto folder = FolderMan::instance()->folder(folderAlias);

    // one request per folder, answering with its direct children; the oldest upload time among them is the folder's
    QList<QPair<qint64, QString>> toAsk;
    for (auto it = folders.cbegin(); it != folders.cend() && toAsk.size() < maxFoldersPerListing; ++it) {
        const auto key = folderAlias + QLatin1Char('\n') + it.value();
        if (now - _folderUploadTimesLastAsked.value(key, 0) < retryEmptyFolderAfterMs) {
            continue;
        }
        _folderUploadTimesLastAsked.insert(key, now);
        toAsk.push_back({it.key(), it.value()});
    }

    if (!folder || toAsk.isEmpty()) {
        Q_EMIT directoryListingIterationFinished(folderAlias);
        return;
    }

    const auto pending = QSharedPointer<int>::create(static_cast<int>(toAsk.size()));
    const auto oneFinished = [this, pending, folderAlias] {
        if (--(*pending) == 0) {
            Q_EMIT directoryListingIterationFinished(folderAlias);
        }
    };

    for (const auto &entry : std::as_const(toAsk)) {
        const auto folderId = entry.first;
        const auto path = entry.second;
        const auto oldest = QSharedPointer<qint64>::create(0);
        auto *const job = new LsColJob(account, QDir::cleanPath(QDir(folder->remotePath()).filePath(path)));
        job->setProperties({QByteArrayLiteral("http://nextcloud.org/ns:upload_time")});
        QObject::connect(job, &LsColJob::directoryListingIterated, this, [oldest](const QString &, const QMap<QString, QString> &properties) {
            const auto uploadTime = properties.value(QStringLiteral("upload_time")).toLongLong();
            if (uploadTime > 0 && (*oldest == 0 || uploadTime < *oldest)) {
                *oldest = uploadTime;
            }
        });
        QObject::connect(job, &LsColJob::finishedWithoutError, this, [this, folderAlias, folderId, path, oldest, oneFinished] {
            if (*oldest > 0) {
                setFileUploadTime(folderAlias, path, *oldest);
                storeFolderUploadTime(folderAlias, folderId, *oldest);
            }
            oneFinished();
        });
        QObject::connect(job, &LsColJob::finishedWithError, this, [oneFinished](QNetworkReply *) {
            oneFinished();
        });
        job->start();
    }
}

namespace {
QString folderUploadTimeKey(const QString &folderAlias, qint64 folderId)
{
    return QStringLiteral("%1/%2").arg(QString::fromLatin1(QUrl::toPercentEncoding(folderAlias)), QString::number(folderId));
}
}

qint64 ShellExtensionsServer::storedFolderUploadTime(const QString &folderAlias, qint64 folderId) const
{
    const auto settings = Utility::settingsWithGroup(QStringLiteral("FolderUploadTimes"));
    return settings->value(folderUploadTimeKey(folderAlias, folderId)).toLongLong();
}

void ShellExtensionsServer::storeFolderUploadTime(const QString &folderAlias, qint64 folderId, qint64 uploadTime)
{
    const auto settings = Utility::settingsWithGroup(QStringLiteral("FolderUploadTimes"));
    const auto key = folderUploadTimeKey(folderAlias, folderId);
    if (settings->value(key).toLongLong() <= 0) { // taken once, then it stays
        settings->setValue(key, uploadTime);
    }
}

void ShellExtensionsServer::setFileTags(const QString &folderAlias, const QString &filePathRelative, const QStringList &tags)
{
    _fileTags.insert(folderAlias + QLatin1Char('\n') + filePathRelative, tags);
}

void ShellExtensionsServer::setFileUploadTime(const QString &folderAlias, const QString &filePathRelative, qint64 uploadTime)
{
    _fileUploadTimes.insert(folderAlias + QLatin1Char('\n') + filePathRelative, uploadTime);
}

qint64 ShellExtensionsServer::fileUploadTime(const QString &folderAlias, const QString &filePathRelative) const
{
    return _fileUploadTimes.value(folderAlias + QLatin1Char('\n') + filePathRelative);
}

bool ShellExtensionsServer::hasFileTags(const QString &folderAlias, const QString &filePathRelative) const
{
    return _fileTags.contains(folderAlias + QLatin1Char('\n') + filePathRelative);
}

QStringList ShellExtensionsServer::fileTags(const QString &folderAlias, const QString &filePathRelative) const
{
    return _fileTags.value(folderAlias + QLatin1Char('\n') + filePathRelative);
}

void ShellExtensionsServer::processThumbnailRequest(QLocalSocket *socket, const ThumbnailRequestInfo &thumbnailRequestInfo)
{
    if (!thumbnailRequestInfo.isValid()) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    const auto folder = FolderMan::instance()->folder(thumbnailRequestInfo.folderAlias);

    if (!folder) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    const auto fileInfo = QFileInfo(thumbnailRequestInfo.path);
    const auto filePathRelative = QFileInfo(thumbnailRequestInfo.path).canonicalFilePath().remove(folder->path());

    SyncJournalFileRecord record;
    if (!folder->journalDb()->getFileRecord(filePathRelative, &record) || !record.isValid()) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    QUrlQuery queryItems;
    queryItems.addQueryItem(QStringLiteral("fileId"), record._fileId);
    queryItems.addQueryItem(QStringLiteral("x"), QString::number(thumbnailRequestInfo.size.width()));
    queryItems.addQueryItem(QStringLiteral("y"), QString::number(thumbnailRequestInfo.size.height()));
    queryItems.addQueryItem(QStringLiteral("a"), QStringLiteral("true")); // Keep aspect ratio
    const QUrl jobUrl = Utility::concatUrlPath(folder->accountState()->account()->url(), getFetchThumbnailPath(), queryItems);
    const auto job = new SimpleNetworkJob(folder->accountState()->account());
    job->startRequest(QByteArrayLiteral("GET"), jobUrl);
    connect(job, &SimpleNetworkJob::finishedSignal, this, [socket, this](QNetworkReply *reply) {
        const auto contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
        if (!contentType.startsWith(QByteArrayLiteral("image/"))) {
            sendEmptyDataAndCloseSession(socket);
            return;
        }

        auto messageReplyWithThumbnail = QVariantMap {
            {VfsShellExtensions::Protocol::ThumnailProviderDataKey, reply->readAll().toBase64()}
        };
        sendJsonMessageWithVersion(socket, messageReplyWithThumbnail);
        closeSession(socket);
    });
}

void ShellExtensionsServer::slotNewConnection()
{
    const auto socket = _localServer.nextPendingConnection();

    if (!socket) {
        return;
    }

    socket->waitForReadyRead();
    const auto message = QJsonDocument::fromJson(socket->readAll()).toVariant().toMap();

    if (!VfsShellExtensions::Protocol::validateProtocolVersion(message)) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    if (message.contains(VfsShellExtensions::Protocol::ThumbnailProviderRequestKey)) {
        parseThumbnailRequest(socket, message);
        return;
    } else if (message.contains(VfsShellExtensions::Protocol::CustomStateProviderRequestKey)) {
        parseCustomStateRequest(socket, message);
        return;
    }
    qCWarning(lcShellExtServer) << "Invalid message received from shell extension: " << message;
    sendEmptyDataAndCloseSession(socket);
    return;
}

void ShellExtensionsServer::parseCustomStateRequest(QLocalSocket *socket, const QVariantMap &message)
{
    const auto customStateRequestMessage = message.value(VfsShellExtensions::Protocol::CustomStateProviderRequestKey).toMap();
    const auto itemFilePath = QDir::fromNativeSeparators(customStateRequestMessage.value(VfsShellExtensions::Protocol::FilePathKey).toString());

    if (itemFilePath.isEmpty()) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    QString foundFolderAlias;
    for (const auto folder : FolderMan::instance()->map()) {
        if (itemFilePath.startsWith(folder->path())) {
            foundFolderAlias = folder->alias();
            break;
        }
    }

    if (foundFolderAlias.isEmpty()) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    const auto customStateRequestInfo = CustomStateRequestInfo {
        itemFilePath,
        foundFolderAlias
    };

    processCustomStateRequest(socket, customStateRequestInfo);
}

void ShellExtensionsServer::parseThumbnailRequest(QLocalSocket *socket, const QVariantMap &message)
{
    const auto thumbnailRequestMessage = message.value(VfsShellExtensions::Protocol::ThumbnailProviderRequestKey).toMap();
    const auto thumbnailFilePath = QDir::fromNativeSeparators(thumbnailRequestMessage.value(VfsShellExtensions::Protocol::FilePathKey).toString());
    const auto thumbnailFileSize = thumbnailRequestMessage.value(VfsShellExtensions::Protocol::ThumbnailProviderRequestFileSizeKey).toMap();

    if (thumbnailFilePath.isEmpty() || thumbnailFileSize.isEmpty()) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    QString foundFolderAlias;
    for (const auto folder : FolderMan::instance()->map()) {
        if (thumbnailFilePath.startsWith(folder->path())) {
            foundFolderAlias = folder->alias();
            break;
        }
    }

    if (foundFolderAlias.isEmpty()) {
        sendEmptyDataAndCloseSession(socket);
        return;
    }

    const auto thumbnailRequestInfo = ThumbnailRequestInfo {
        thumbnailFilePath,
        QSize(thumbnailFileSize.value("width").toInt(), thumbnailFileSize.value("height").toInt()),
        foundFolderAlias
    };

    processThumbnailRequest(socket, thumbnailRequestInfo);
}

} // namespace OCC
