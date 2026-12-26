/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "syncrootitemproperties.h"

#include <QLoggingCategory>

#include <unknwn.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Provider.h>

namespace {
Q_LOGGING_CATEGORY(lcSyncRootItemProperties, "nextcloud.sync.vfs.cfapi.itemproperties", QtInfoMsg)

bool defineProperty(const QString &syncRootId, int propertyId, const QString &displayName)
{
    using namespace winrt::Windows::Storage::Provider;

    const auto info = StorageProviderSyncRootManager::GetSyncRootInformationForId(winrt::hstring(syncRootId.toStdWString()));
    const auto definitions = info.StorageProviderItemPropertyDefinitions();

    for (const auto &definition : definitions) {
        if (definition.Id() == propertyId) {
            qCInfo(lcSyncRootItemProperties) << "Item property" << propertyId << "is already defined for" << syncRootId;
            return true;
        }
    }

    StorageProviderItemPropertyDefinition definition;
    definition.Id(propertyId);
    definition.DisplayNameResource(winrt::hstring(displayName.toStdWString()));
    definitions.Append(definition);

    StorageProviderSyncRootManager::Register(info);
    qCInfo(lcSyncRootItemProperties) << "Defined item property" << propertyId << displayName << "for" << syncRootId
                                     << "- definitions now:" << info.StorageProviderItemPropertyDefinitions().Size();
    return true;
}
}

bool OCC::CfApiWrapper::defineSyncRootItemProperty(const QString &syncRootId, int propertyId, const QString &displayName)
{
    const auto tryDefine = [&] {
        try {
            return defineProperty(syncRootId, propertyId, displayName);
        } catch (const winrt::hresult_error &error) {
            if (error.code() != HRESULT(CO_E_NOTINITIALIZED)) {
                qCWarning(lcSyncRootItemProperties) << "Failed to define item property" << propertyId << "for" << syncRootId << ":"
                                                    << QString::fromWCharArray(error.message().c_str()) << Qt::hex << uint32_t(error.code());
                return false;
            }
        }

        // the calling thread has no COM apartment yet
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            return defineProperty(syncRootId, propertyId, displayName);
        } catch (const winrt::hresult_error &error) {
            qCWarning(lcSyncRootItemProperties) << "Failed to define item property" << propertyId << "for" << syncRootId << ":"
                                                << QString::fromWCharArray(error.message().c_str()) << Qt::hex << uint32_t(error.code());
            return false;
        }
    };

    return tryDefine();
}
