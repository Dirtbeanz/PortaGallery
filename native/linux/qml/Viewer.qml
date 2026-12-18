import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

Rectangle {
    id: root
    color: "black"
    focus: true

    property var photos: []
    property int currentIndex: 0
    property bool active: false
    property bool controlsVisible: true
    property real zoomScale: 1.0
    property real pinchStartZoom: 1.0
    property string videoError: ""

    readonly property var currentPhoto: {
        if (!photos || currentIndex < 0 || currentIndex >= photos.length) {
            return null
        }
        return photos[currentIndex]
    }
    readonly property bool isVideo: currentPhoto ? currentPhoto.isVideo === true : false
    readonly property bool zoomed: zoomScale > 1.01
    readonly property int rotationTurns: currentPhoto && currentPhoto.rotation
                                         ? currentPhoto.rotation : 0
    readonly property bool rotatedOdd: rotationTurns % 2 !== 0
    readonly property real zoomedWidth: flick.width * zoomScale
    readonly property real zoomedHeight: flick.height * zoomScale

    signal closeRequested()
    signal favoriteToggled(string path, bool favorite)
    signal rotateRequested(string path, int delta)
    signal saveNotesRequested(string path, string tagsText, string comment)
    signal setDateRequested(string path, string dateText)

    function clampZoom(value) {
        return Math.max(1.0, Math.min(5.0, value))
    }

    function goTo(index) {
        if (!photos || index < 0 || index >= photos.length) return
        currentIndex = index
        controlsVisible = true
        resetView()
    }

    function resetView() {
        zoomScale = 1.0
        videoError = ""
        Qt.callLater(function() {
            if (typeof flick !== "undefined" && flick) {
                flick.contentX = 0
                flick.contentY = 0
            }
        })
    }

    function setZoom(value) {
        const next = clampZoom(value)
        if (Math.abs(next - zoomScale) < 0.001) return
        const oldWidth = Math.max(1, flick.contentWidth)
        const oldHeight = Math.max(1, flick.contentHeight)
        const relX = (flick.contentX + flick.width / 2) / oldWidth
        const relY = (flick.contentY + flick.height / 2) / oldHeight
        zoomScale = next
        Qt.callLater(function() {
            flick.contentX = relX * flick.contentWidth - flick.width / 2
            flick.contentY = relY * flick.contentHeight - flick.height / 2
        })
    }

    function toggleZoom() {
        if (zoomed) {
            setZoom(1.0)
        } else {
            setZoom(2.0)
        }
    }

    function openNotesDialog() {
        if (root.currentPhoto) notesDialog.open()
    }

    function openDateDialog() {
        if (root.currentPhoto) dateDialog.open()
    }

    onCurrentIndexChanged: resetView()
    onCurrentPhotoChanged: resetView()
    onPhotosChanged: {
        if (!photos || photos.length === 0) {
            currentIndex = 0
        } else if (currentIndex >= photos.length) {
            currentIndex = photos.length - 1
        } else if (currentIndex < 0) {
            currentIndex = 0
        }
        resetView()
    }
    onActiveChanged: if (!active) resetView()

    Keys.onEscapePressed: {
        if (notesDialog.opened) {
            notesDialog.close()
        } else if (dateDialog.opened) {
            dateDialog.close()
        } else {
            root.closeRequested()
        }
    }
    Keys.onLeftPressed: root.goTo(root.currentIndex - 1)
    Keys.onRightPressed: root.goTo(root.currentIndex + 1)

    // Image page: Flickable pan + PinchArea + wheel zoom.
    Item {
        id: imagePage
        anchors.fill: parent
        visible: root.currentPhoto !== null && !root.isVideo

        Flickable {
            id: flick
            anchors.fill: parent
            clip: true
            interactive: root.zoomed
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: Math.max(width, root.zoomedWidth)
            contentHeight: Math.max(height, root.zoomedHeight)

            Image {
                id: image
                width: root.rotatedOdd ? root.zoomedHeight : root.zoomedWidth
                height: root.rotatedOdd ? root.zoomedWidth : root.zoomedHeight
                x: (flick.contentWidth - width) / 2
                y: (flick.contentHeight - height) / 2
                rotation: root.rotationTurns * 90
                source: root.active && root.currentPhoto && !root.isVideo
                        ? "file://" + root.currentPhoto.path
                        : ""
                asynchronous: true
                cache: false
                smooth: true
                fillMode: Image.PreserveAspectFit
            }

            PinchArea {
                anchors.fill: parent
                onPinchStarted: root.pinchStartZoom = root.zoomScale
                onPinchUpdated: function(pinch) {
                    root.setZoom(root.pinchStartZoom * pinch.scale)
                }
            }

            TapHandler {
                acceptedButtons: Qt.LeftButton
                onDoubleTapped: root.toggleZoom()
                onTapped: root.controlsVisible = !root.controlsVisible
            }

            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: function(event) {
                    if (event.angleDelta.y === 0) return
                    const factor = event.angleDelta.y > 0 ? 1.15 : 1.0 / 1.15
                    root.setZoom(root.zoomScale * factor)
                    event.accepted = true
                }
            }
        }

        BusyIndicator {
            anchors.centerIn: parent
            running: image.status === Image.Loading
            visible: running
        }

        Label {
            anchors.centerIn: parent
            visible: image.status === Image.Error
            text: "Could not load this image"
            color: "#c0c0c8"
        }
    }

    // Video page: Qt Multimedia playback.
    Loader {
        id: videoLoader
        anchors.fill: parent
        active: root.active && root.currentPhoto !== null && root.isVideo
        visible: active

        sourceComponent: Component {
            Item {
                anchors.fill: parent

                MediaPlayer {
                    id: player
                    source: root.currentPhoto ? "file://" + root.currentPhoto.path : ""
                    autoPlay: true
                    audioOutput: AudioOutput {
                        volume: 1.0
                    }
                    onErrorOccurred: function(error, errorString) {
                        root.videoError = errorString && errorString.length > 0
                                ? errorString
                                : "Could not play this video"
                    }
                }

                VideoOutput {
                    id: videoOutput
                    anchors.fill: parent
                    anchors.bottomMargin: 64
                    source: player
                    fillMode: VideoOutput.PreserveAspectFit
                }

                Label {
                    anchors.centerIn: parent
                    visible: root.videoError.length > 0
                    text: root.videoError
                    color: "#ffb4a8"
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    width: Math.min(parent.width - 64, 480)
                }

                Rectangle {
                    visible: root.controlsVisible
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 64
                    color: "#99000000"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 8

                        ToolButton {
                            text: player.playbackState === MediaPlayer.PlayingState
                                  ? "Pause" : "Play"
                            onClicked: {
                                if (player.playbackState === MediaPlayer.PlayingState) {
                                    player.pause()
                                } else {
                                    player.play()
                                }
                            }
                        }

                        Label {
                            text: formatTime(player.position)
                            color: "white"
                            font.pixelSize: 12
                        }

                        Slider {
                            id: seekSlider
                            Layout.fillWidth: true
                            from: 0
                            to: Math.max(1, player.duration)
                            value: player.position
                            enabled: player.seekable && player.duration > 0
                            onMoved: player.setPosition(Math.round(value))
                        }

                        Label {
                            text: formatTime(player.duration)
                            color: "white"
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }
    }

    function formatTime(ms) {
        const totalSeconds = Math.max(0, Math.floor((ms || 0) / 1000))
        const seconds = totalSeconds % 60
        const minutes = Math.floor(totalSeconds / 60) % 60
        const hours = Math.floor(totalSeconds / 3600)
        const two = function(n) { return n < 10 ? "0" + n : "" + n }
        if (hours > 0) return hours + ":" + two(minutes) + ":" + two(seconds)
        return two(minutes) + ":" + two(seconds)
    }

    // Top bar (and tap target backdrop).
    Rectangle {
        visible: root.controlsVisible
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 56
        color: "#99000000"
        z: 20

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 4

            ToolButton {
                text: "Back"
                onClicked: root.closeRequested()
            }

            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: root.currentPhoto ? root.currentPhoto.name : ""
                color: "white"
                elide: Text.ElideMiddle
            }

            Label {
                text: root.photos && root.photos.length > 0
                      ? (root.currentIndex + 1) + " / " + root.photos.length
                      : "0 / 0"
                color: "white"
            }

            ToolButton {
                visible: root.currentPhoto !== null
                text: root.currentPhoto && root.currentPhoto.isFavorite === true
                      ? "Unfav" : "Fav"
                onClicked: {
                    if (root.currentPhoto) {
                        root.favoriteToggled(root.currentPhoto.path,
                                             !(root.currentPhoto.isFavorite === true))
                    }
                }
            }

            ToolButton {
                visible: root.currentPhoto !== null && !root.isVideo
                enabled: root.currentPhoto !== null && !root.isVideo
                text: "RotL"
                onClicked: {
                    if (root.currentPhoto) root.rotateRequested(root.currentPhoto.path, -1)
                }
            }

            ToolButton {
                visible: root.currentPhoto !== null && !root.isVideo
                enabled: root.currentPhoto !== null && !root.isVideo
                text: "RotR"
                onClicked: {
                    if (root.currentPhoto) root.rotateRequested(root.currentPhoto.path, 1)
                }
            }

            ToolButton {
                visible: root.currentPhoto !== null
                text: "Notes"
                onClicked: root.openNotesDialog()
            }

            ToolButton {
                visible: root.currentPhoto !== null
                text: "Date"
                onClicked: root.openDateDialog()
            }

            ToolButton {
                visible: !root.zoomed || root.isVideo
                enabled: root.currentIndex > 0
                text: "Previous"
                onClicked: root.goTo(root.currentIndex - 1)
            }

            ToolButton {
                visible: !root.zoomed || root.isVideo
                enabled: root.photos && root.currentIndex < root.photos.length - 1
                text: "Next"
                onClicked: root.goTo(root.currentIndex + 1)
            }
        }
    }

    Dialog {
        id: notesDialog
        title: "Tags and comment"
        modal: true
        width: Math.min(root.width - 48, 480)
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        standardButtons: Dialog.Save | Dialog.Cancel

        onAboutToShow: {
            const photo = root.currentPhoto
            tagsField.text = photo && photo.tags ? photo.tags.join(", ") : ""
            commentField.text = photo && photo.comment ? photo.comment : ""
        }
        onAccepted: {
            if (root.currentPhoto) {
                root.saveNotesRequested(root.currentPhoto.path,
                                        tagsField.text, commentField.text)
            }
        }

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "Tags (comma separated)"
                color: "#c0c0c8"
            }
            TextField {
                id: tagsField
                Layout.fillWidth: true
                placeholderText: "beach, family, 2024"
            }
            Label {
                text: "Comment"
                color: "#c0c0c8"
            }
            TextField {
                id: commentField
                Layout.fillWidth: true
                placeholderText: "Add a note about this photo..."
            }
        }
    }

    Dialog {
        id: dateDialog
        title: "Date taken"
        modal: true
        width: Math.min(root.width - 48, 420)
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        standardButtons: Dialog.Save | Dialog.Cancel

        onAboutToShow: {
            const photo = root.currentPhoto
            dateField.text = photo && photo.dateTaken > 0
                    ? Qt.formatDate(new Date(photo.dateTaken), "yyyy-MM-dd")
                    : ""
        }
        onAccepted: {
            if (root.currentPhoto) {
                root.setDateRequested(root.currentPhoto.path, dateField.text)
            }
        }

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "Date (YYYY-MM-DD). Leave empty to clear the override."
                color: "#c0c0c8"
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            TextField {
                id: dateField
                Layout.fillWidth: true
                placeholderText: "2024-06-15"
            }
        }
    }
}
