/*
 * SPDX-FileCopyrightText: 2022 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "shellextensionutils.h"
#include <QCalendar>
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

QString jalaliDateTimeText(const QDateTime &dateTime)
{
    if (!dateTime.isValid()) {
        return {};
    }

    const auto localDateTime = dateTime.toLocalTime();
    const auto date = QCalendar(QCalendar::System::Jalali).partsFromDate(localDateTime.date());
    if (!date.isValid()) {
        return {};
    }

    auto text = QStringLiteral("%1/%2/%3 %4")
                    .arg(date.year, 4, 10, QLatin1Char('0'))
                    .arg(date.month, 2, 10, QLatin1Char('0'))
                    .arg(date.day, 2, 10, QLatin1Char('0'))
                    .arg(localDateTime.time().toString(QStringLiteral("HH:mm")));

    static constexpr char16_t persianZero = u'\u06F0';
    for (auto &character : text) {
        if (character >= QLatin1Char('0') && character <= QLatin1Char('9')) {
            character = QChar(persianZero + (character.unicode() - u'0'));
        }
    }
    return text;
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
