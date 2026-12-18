import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 1100
    height: 760
    minimumWidth: 360
    minimumHeight: 420
    visible: true
    title: "PortaGallery"
    property bool favoritesOnly: false
    property var displayedPhotos: {
        var list = gallery.photos || []
        if (!favoritesOnly) return list
        var result = []
        for (var i = 0; i < list.length; i++) {
            if (list[i] && list[i].isFavorite === true) result.push(list[i])
        }
        return result
    }

    onDisplayedPhotosChanged: {
        if (viewerPopup.opened && (!displayedPhotos || displayedPhotos.length === 0)) {
            viewerPopup.close()
        }
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            spacing: 8
            ToolButton {
                text: "Choose folder"
                enabled: !gallery.busy
                onClicked: folderDialog.open()
            }
            ToolButton {
                text: "Rescan"
                enabled: !gallery.busy && gallery.libraryPath.length > 0
                onClicked: gallery.rescan()
            }
            ToolButton {
                text: window.favoritesOnly ? "Show all" : "Favorites"
                enabled: gallery.photos.length > 0
                onClicked: window.favoritesOnly = !window.favoritesOnly
            }
            Label {
                Layout.fillWidth: true
                text: gallery.libraryPath.length > 0 ? gallery.libraryPath : "No library selected"
                elide: Text.ElideMiddle
                horizontalAlignment: Text.AlignHCenter
            }
            BusyIndicator {
                running: gallery.busy
                visible: running
                implicitWidth: 28
                implicitHeight: 28
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: "Choose photo library folder"
        onAccepted: gallery.chooseLibrary(selectedFolder)
    }

    Popup {
        id: viewerPopup
        parent: Overlay.overlay
        x: 0
        y: 0
        width: parent ? parent.width : window.width
        height: parent ? parent.height : window.height
        modal: true
        focus: true
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: "black" }

        contentItem: Viewer {
            id: viewer
            width: viewerPopup.availableWidth
            height: viewerPopup.availableHeight
            active: false
            photos: window.displayedPhotos
            onCloseRequested: viewerPopup.close()
            onFavoriteToggled: function(photoPath, favorite) {
                gallery.setFavorite(photoPath, favorite)
            }
            onRotateRequested: function(photoPath, delta) {
                gallery.rotate(photoPath, delta)
            }
            onSaveNotesRequested: function(photoPath, tagsText, comment) {
                gallery.saveNotes(photoPath, tagsText, comment)
            }
            onSetDateRequested: function(photoPath, dateText) {
                gallery.setDateOverride(photoPath, dateText)
            }
        }

        onAboutToShow: {
            viewer.active = true
            viewer.forceActiveFocus()
        }
        onOpened: viewer.forceActiveFocus()
        onAboutToHide: viewer.active = false
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Label {
            visible: gallery.errorText.length > 0
            text: gallery.errorText
            color: "#c62828"
            wrapMode: Text.WordWrap
            padding: 8
            Layout.fillWidth: true
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            JustifiedGrid {
                anchors.fill: parent
                visible: window.displayedPhotos.length > 0
                photos: window.displayedPhotos
                onPhotoClicked: function(photo, index) {
                    viewer.currentIndex = index
                    viewer.controlsVisible = true
                    viewerPopup.open()
                    viewer.forceActiveFocus()
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                visible: window.displayedPhotos.length === 0
                width: Math.min(parent.width - 48, 460)
                spacing: 12

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    text: window.favoritesOnly
                          ? "No favorites yet"
                          : (gallery.photos.length === 0 && gallery.busy
                             ? "Scanning library..."
                             : (gallery.libraryPath.length > 0 ? "No photos found" : "Choose your photo library"))
                    font.pixelSize: 20
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    color: "#888888"
                    text: window.favoritesOnly
                          ? "Mark photos as favorite in the viewer to see them here."
                          : (gallery.busy
                             ? "Scanning library..."
                             : (gallery.libraryPath.length > 0
                                ? "This folder has no supported photos or videos."
                                : "Pick a folder on your drive and PortaGallery will scan it."))
                }
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    text: "Choose folder"
                    enabled: !gallery.busy
                    visible: gallery.libraryPath.length === 0
                    onClicked: folderDialog.open()
                }
            }
        }
    }

    footer: ToolBar {
        Label {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 12
            width: parent.width - 24
            text: gallery.statusText
            elide: Text.ElideRight
        }
    }
}
