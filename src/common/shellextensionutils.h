/*
 * SPDX-FileCopyrightText: 2022 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once
#include "config.h"
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace VfsShellExtensions {
/**
 * @brief Id of the item property that carries a file's tags. It is also the index of the tags icon in the shell extension library.
 */
static constexpr int TagsItemPropertyId = 2;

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

namespace Protocol {
    static constexpr auto CustomStateProviderRequestKey = "customStateProviderRequest";
    static constexpr auto CustomStateDataKey = "customStateData";
    static constexpr auto CustomStateStatesKey = "states";
    static constexpr auto CustomStateTagsKey = "tags";
    static constexpr auto FilePathKey = "filePath";
    static constexpr auto ThumbnailProviderRequestKey = "thumbnailProviderRequest";
    static constexpr auto ThumbnailProviderRequestFileSizeKey = "fileSize";
    static constexpr auto ThumnailProviderDataKey = "thumbnailData";
    static constexpr auto Version = "2.0";

    QByteArray createJsonMessage(const QVariantMap &message);
    bool validateProtocolVersion(const QVariantMap &message);
}
}
