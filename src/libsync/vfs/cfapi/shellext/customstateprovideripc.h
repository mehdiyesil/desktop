/*
 * SPDX-FileCopyrightText: 2022 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QtNetwork/QLocalSocket>
#include <QString>
#include <QVariant>

namespace VfsShellExtensions {
class CustomStateProviderIpc
{
public:
    CustomStateProviderIpc() = default;
    ~CustomStateProviderIpc();

    /**
     * @brief Fetches the custom state icon indexes of a file from the main application.
     * @param tags if not null, receives the names of the file's tags from the same reply.
     */
    QVariantList fetchCustomStatesForFile(const QString &filePath, QStringList *tags = nullptr);

private:
    bool connectSocketToServer(const QString &serverName);
    bool disconnectSocketFromServer();

    static QString getServerNameForPath(const QString &filePath);

public:
    // for unit tests (as Registry does not work on a CI VM)
    static QString overrideServerName;

private:
    QLocalSocket _localSocket;
};
}
