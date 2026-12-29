/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QString>
#include <QStringList>

namespace VfsShellExtensions {

/**
 * @brief What the main application knows about a file besides its custom state icons.
 * Times are seconds since the Unix epoch, 0 means unknown.
 */
struct CustomStateFileDetails {
    QStringList tags;
    qint64 uploadTime = 0;
    qint64 modTime = 0;
    QString lockOwner;
    qint64 lockTime = 0;
};

}
