/*
 * SPDX-FileCopyrightText: 2022 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once
#include "config.h"
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace VfsShellExtensions {
/**
 * @brief Ids of the item properties shown as Explorer columns of their own. The ids must differ from the icon indexes of the custom states.
 */
static constexpr int TagsItemPropertyId = 2;
static constexpr int ModifiedJalaliItemPropertyId = 3;
static constexpr int UploadedJalaliItemPropertyId = 4;

QString serverNameForApplicationName(const QString &applicationName);
QString serverNameForApplicationNameDefault();

/**
 * @brief Extracts the tag names from the raw value of the "system-tags" WebDAV property as delivered by LsColJob.
 *
 * LsColJob flattens nested property elements into markup without attributes, e.g.
 * "<system-tag>Invoice</system-tag><system-tag>Paid</system-tag>".
 * Empty names and duplicates are dropped and the result is sorted case-insensitively.
 */
QStringList tagsFromSystemTagsProperty(const QString &systemTagsProperty);

/**
 * @brief Formats a point in time as a Jalali (Solar Hijri) date and time with Persian digits, e.g. "۱۴۰۵/۱۰/۰۶ ۱۴:۵۰".
 * The time is shown in the local time zone. Returns an empty string for an invalid date and time.
 */
QString jalaliDateTimeText(const QDateTime &dateTime);

namespace Protocol {
    static constexpr auto CustomStateProviderRequestKey = "customStateProviderRequest";
    static constexpr auto CustomStateDataKey = "customStateData";
    static constexpr auto CustomStateStatesKey = "states";
    static constexpr auto CustomStateTagsKey = "tags";
    static constexpr auto CustomStateUploadTimeKey = "uploadTime";
    static constexpr auto CustomStateModTimeKey = "modTime";
    static constexpr auto CustomStateLockOwnerKey = "lockOwner";
    static constexpr auto CustomStateLockTimeKey = "lockTime";
    static constexpr auto FilePathKey = "filePath";
    static constexpr auto ThumbnailProviderRequestKey = "thumbnailProviderRequest";
    static constexpr auto ThumbnailProviderRequestFileSizeKey = "fileSize";
    static constexpr auto ThumnailProviderDataKey = "thumbnailData";
    static constexpr auto Version = "2.0";

    QByteArray createJsonMessage(const QVariantMap &message);
    bool validateProtocolVersion(const QVariantMap &message);
}
}
