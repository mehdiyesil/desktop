/*
 * SPDX-FileCopyrightText: 2022 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "shellextensionutils.h"
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QRegularExpression>

namespace VfsShellExtensions {

Q_LOGGING_CATEGORY(lcShellExtensionUtils, "nextcloud.gui.shellextensionutils", QtInfoMsg)

QString VfsShellExtensions::serverNameForApplicationName(const QString &applicationName)
{
    return applicationName + QStringLiteral(":VfsShellExtensionsServer");
}

QString VfsShellExtensions::serverNameForApplicationNameDefault()
{
    return serverNameForApplicationName(APPLICATION_NAME);
}

QStringList tagsFromSystemTagsProperty(const QString &systemTagsProperty)
{
    static const QRegularExpression tagElementRegex(QStringLiteral("<system-tag>(.*?)</system-tag>"), QRegularExpression::DotMatchesEverythingOption);

    QStringList tags;
    auto matches = tagElementRegex.globalMatch(systemTagsProperty);
    while (matches.hasNext()) {
        const auto tag = matches.next().captured(1).trimmed();
        if (!tag.isEmpty() && !tags.contains(tag)) {
            tags.push_back(tag);
        }
    }

    tags.sort(Qt::CaseInsensitive);
    return tags;
}

namespace Protocol {
    QByteArray createJsonMessage(const QVariantMap &message)
    {
        QVariantMap messageCopy = message;
        messageCopy[QStringLiteral("version")] = Version;
        return QJsonDocument::fromVariant((messageCopy)).toJson(QJsonDocument::Compact);
    }

    bool validateProtocolVersion(const QVariantMap &message)
    {
        const auto valid = message.value(QStringLiteral("version")) == Version;
        if (!valid) {
            qCWarning(lcShellExtensionUtils) << "Invalid shell extensions IPC protocol: " << message.value(QStringLiteral("version")) << " vs " << Version;
        }
        return valid;
    }
}
}
