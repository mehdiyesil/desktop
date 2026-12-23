/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QString>

namespace OCC::CfApiWrapper {

/**
 * @brief Makes Explorer offer a column for the item property with the given id on an already registered sync root.
 *
 * The column is listed under "More..." in the header context menu of the Details view and shows the value that
 * the custom state provider returns for that property id.
 * Does nothing if the sync root already defines the property.
 * @param syncRootId Id of the sync root in the form "provider!SID!account!folderAlias".
 * @return true if the property is defined on the sync root afterwards, false if the system refused the registration.
 */
[[nodiscard]] bool defineSyncRootItemProperty(const QString &syncRootId, int propertyId, const QString &displayName);

}
