// SPDX-FileCopyrightText: 2026 huggymann
//
// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.0

// Stands in for the account manager's "nextcloud-cameraupload" service in the account pages.
//
// The pages get the translated name and description of a service from AccountsUtil, which only knows
// the services listed there. For others it shows service.displayName, the untranslated name in the
// .service file, and no description. This object has a translated name, and sets the description
// on the service's switch.
QtObject {
    id: root

    // Same properties as the service objects of the account manager
    readonly property string name: "nextcloud-cameraupload"
    readonly property string serviceType: "sync"
    readonly property string iconName: "image://theme/icon-m-camera"
    //: Name of the service that uploads photos and videos taken with the camera to Nextcloud
    //% "Camera upload"
    readonly property string displayName: qsTrId("settings_accounts_nextcloud-la-camera_upload")

    //: Describes the effect of enabling the "Camera upload" service for a Nextcloud account
    //% "Automatically upload new photos and videos taken with the camera to Nextcloud."
    readonly property string description: qsTrId("settings_accounts_nextcloud-la-camera_upload_description")

    property var _repeaters: []

    // Finds the service switches below the item, including those that are created later.
    function describeSwitches(item) {
        if (!item) {
            return
        }
        if (item.itemAt !== undefined && item.itemAdded !== undefined) {
            if (_repeaters.indexOf(item) < 0) {
                _repeaters.push(item)
                item.itemAdded.connect(function(index, child) { _describe(child) })
                for (var i = 0; i < item.count; ++i) {
                    _describe(item.itemAt(i))
                }
            }
            return
        }
        var children = item.children
        for (var j = 0; children && j < children.length; ++j) {
            describeSwitches(children[j])
        }
    }

    function _describe(item) {
        if (item && item.text === displayName && item.description === "") {
            item.description = description
        }
    }
}
