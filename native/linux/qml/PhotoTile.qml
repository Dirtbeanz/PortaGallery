import QtQuick
import QtQuick.Controls

Rectangle {
    id: tile
    property var photo
    property int photoIndex: -1
    property real tileWidth: 160
    property real tileHeight: 160
    property string thumbUrl: ""
    readonly property int rotationTurns: photo && photo.rotation ? photo.rotation : 0
    readonly property bool rotatedOdd: rotationTurns % 2 !== 0
    signal clicked()

    width: tileWidth
    height: tileHeight
    radius: 4
    color: "#2a2a2e"
    clip: true

    function requestThumbnail() {
        if (!photo) return
        var url = thumbnails.requestThumbnail(
            photo.path, photo.sizeBytes, photo.modifiedAt, photo.isVideo)
        if (url.length > 0) thumbUrl = url
    }

    Component.onCompleted: requestThumbnail()

    TapHandler {
        acceptedButtons: Qt.LeftButton
        onTapped: tile.clicked()
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    onPhotoChanged: {
        thumbUrl = ""
        requestThumbnail()
    }

    Connections {
        target: thumbnails
        function onThumbnailReady(photoPath, fileUrl) {
            if (tile.photo && photoPath === tile.photo.path) {
                tile.thumbUrl = fileUrl
            }
        }
    }

    Image {
        id: preview
        anchors.centerIn: parent
        width: tile.rotatedOdd ? tile.tileHeight : tile.tileWidth
        height: tile.rotatedOdd ? tile.tileWidth : tile.tileHeight
        rotation: tile.rotationTurns * 90
        source: tile.thumbUrl
        asynchronous: true
        cache: true
        fillMode: Image.PreserveAspectFit
        visible: status === Image.Ready
    }

    Label {
        anchors.centerIn: parent
        visible: !preview.visible
        text: tile.photo && tile.photo.isVideo ? "Video" : "No preview"
        color: "#a0a0a8"
        font.pixelSize: 12
    }

    Rectangle {
        visible: tile.photo && tile.photo.isFavorite
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 4
        width: 20
        height: 20
        radius: 10
        color: "#99000000"

        Label {
            anchors.centerIn: parent
            text: "♥"
            color: "#ff5252"
            font.pixelSize: 12
        }
    }

    Rectangle {
        visible: tile.photo && tile.photo.isVideo
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 4
        radius: 3
        color: "#a6000000"
        implicitWidth: videoLabel.implicitWidth + 8
        implicitHeight: videoLabel.implicitHeight + 2

        Label {
            id: videoLabel
            anchors.centerIn: parent
            text: "VIDEO"
            color: "white"
            font.pixelSize: 9
            font.bold: true
        }
    }
}
