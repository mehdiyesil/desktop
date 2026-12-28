/*
 * SPDX-FileCopyrightText: 2022 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "customstateprovider.h"
#include "common/shellextensionutils.h"
#include "customstateprovideripc.h"
#include <Shlguid.h>

extern long dllObjectsCount;

namespace winrt::CfApiShellExtensions::implementation {

CustomStateProvider::CustomStateProvider()
{
    InterlockedIncrement(&dllObjectsCount);
}

CustomStateProvider::~CustomStateProvider()
{
    InterlockedDecrement(&dllObjectsCount);
}

winrt::Windows::Foundation::Collections::IIterable<winrt::Windows::Storage::Provider::StorageProviderItemProperty>
CustomStateProvider::GetItemProperties(hstring const &itemPath)
{
    std::vector<winrt::Windows::Storage::Provider::StorageProviderItemProperty> properties;

    if (_dllFilePath.isEmpty()) {
        return winrt::single_threaded_vector(std::move(properties));
    }

    const auto itemPathString = QString::fromStdString(winrt::to_string(itemPath));

    const auto isItemPathValid = [&itemPathString]() {
        if (itemPathString.isEmpty()) {
            return false;
        }

        const auto itemPathSplit = itemPathString.split(QStringLiteral("\\"), Qt::SkipEmptyParts);

        if (itemPathSplit.size() > 0) {
            const auto itemName = itemPathSplit.last();
            return !itemName.startsWith(QStringLiteral(".sync_")) && !itemName.startsWith(QStringLiteral(".owncloudsync.log"));
        }

        return true;
    }();

    if (!isItemPathValid) {
        return winrt::single_threaded_vector(std::move(properties));
    }

    VfsShellExtensions::CustomStateProviderIpc customStateProviderIpc;

    VfsShellExtensions::CustomStateFileDetails details;
    const auto states = customStateProviderIpc.fetchCustomStatesForFile(itemPathString, &details);

    const auto appendItemProperty = [this, &properties](int stateValue, const QString &value) {
        auto foundAvalability = _stateIconsAvailibility.constFind(stateValue);
        if (foundAvalability == std::cend(_stateIconsAvailibility)) {
            const auto hIcon = ExtractIcon(NULL, _dllFilePath.toStdWString().c_str(), stateValue);
            _stateIconsAvailibility[stateValue] = hIcon != NULL;
            if (hIcon) {
                DestroyIcon(hIcon);
            }
            foundAvalability = _stateIconsAvailibility.constFind(stateValue);
        }

        if (!foundAvalability.value()) {
            return;
        }

        winrt::Windows::Storage::Provider::StorageProviderItemProperty itemProperty;
        itemProperty.Id(stateValue);
        itemProperty.Value(value.toStdWString());
        itemProperty.IconResource(QString(_dllFilePath + QStringLiteral(",%1").arg(QString::number(stateValue))).toStdWString());
        properties.push_back(std::move(itemProperty));
    };

    const auto appendColumnProperty = [&properties](int propertyId, const QString &value) {
        winrt::Windows::Storage::Provider::StorageProviderItemProperty itemProperty;
        itemProperty.Id(propertyId);
        itemProperty.Value(value.toStdWString());
        properties.push_back(std::move(itemProperty));
    };

    for (const auto &state : states) {
        const auto stateValue = state.canConvert<int>() ? state.toInt() : -1;

        if (stateValue >= 0) {
            appendItemProperty(stateValue, QStringLiteral("Value%1").arg(stateValue));
        }
    }

    if (!details.tags.isEmpty()) {
        appendColumnProperty(VfsShellExtensions::TagsItemPropertyId, details.tags.join(QStringLiteral(" - ")));
    }

    if (details.modTime > 0) {
        appendColumnProperty(VfsShellExtensions::ModifiedJalaliItemPropertyId, VfsShellExtensions::jalaliDateTimeText(QDateTime::fromSecsSinceEpoch(details.modTime)));
    }

    if (details.uploadTime > 0) {
        appendColumnProperty(VfsShellExtensions::UploadedJalaliItemPropertyId, VfsShellExtensions::jalaliDateTimeText(QDateTime::fromSecsSinceEpoch(details.uploadTime)));
    }

    return winrt::single_threaded_vector(std::move(properties));
}
void CustomStateProvider::setDllFilePath(LPCTSTR dllFilePath)
{
    _dllFilePath = QString::fromWCharArray(dllFilePath);
    if (!_dllFilePath.endsWith(QStringLiteral(".dll"))) {
        _dllFilePath.clear();
    }
}

QString CustomStateProvider::_dllFilePath;
}
