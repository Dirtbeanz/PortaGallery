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
            onCloseRequested: viewerPopup.close()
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
                visible: gallery.photos.length > 0
                photos: gallery.photos
                onPhotoClicked: function(photo, index) {
                    viewer.photos = gallery.photos
                    viewer.currentIndex = index
                    viewer.controlsVisible = true
                    viewerPopup.open()
                    viewer.forceActiveFocus()
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                visible: gallery.photos.length === 0
                width: Math.min(parent.width - 48, 460)
                spacing: 12

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    text: gallery.photos.length === 0 && gallery.busy
                          ? "Scanning library..."
                          : (gallery.libraryPath.length > 0 ? "No photos found" : "Choose your photo library")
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
                    text: gallery.busy
                          ? "Scanning library..."
                          : (gallery.libraryPath.length > 0
                             ? "This folder has no supported photos or videos."
                             : "Pick a folder on your drive and PortaGallery will scan it.")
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
