import QtQuick
import QtQuick.Controls

Item {
    id: root
    property var photos: []
    property real targetRowHeight: 160
    readonly property real gap: 4
    readonly property real hPadding: 4
    property var rows: []
    signal photoClicked(var photo, int index)

    function rebuild() {
        var list = photos
        if (!list || list.length === 0) {
            rows = []
            return
        }
        var available = width - 2 * hPadding
        if (!(available > 20)) {
            rows = []
            return
        }
        var rowHeight = targetRowHeight
        var result = []
        var current = []
        var currentWidth = 0

        for (var i = 0; i < list.length; i++) {
            var photo = list[i]
            var rawRatio = photo && photo.aspectRatio > 0 ? photo.aspectRatio : 1.0
            var ratio = (isFinite(rawRatio) && rawRatio > 0) ? rawRatio : 1.0
            var turns = photo && photo.rotation ? photo.rotation : 0
            if (turns % 2 !== 0) ratio = 1.0 / ratio
            var tileWidth = Math.max(1, Math.min(rowHeight * ratio, available))
            var spacing = current.length > 0 ? gap : 0

            if (current.length > 0 && currentWidth + spacing + tileWidth > available) {
                result.push({ items: current, height: rowHeight })
                current = []
                currentWidth = 0
                spacing = 0
            }
            current.push({ photo: photo, width: tileWidth, index: i })
            currentWidth += spacing + tileWidth
        }
        if (current.length > 0) {
            result.push({ items: current, height: rowHeight })
        }
        rows = result
    }

    onPhotosChanged: rebuild()
    onWidthChanged: rebuild()
    onTargetRowHeightChanged: rebuild()
    Component.onCompleted: rebuild()

    ListView {
        id: listView
        anchors.fill: parent
        anchors.margins: root.hPadding
        clip: true
        spacing: root.gap
        model: root.rows
        cacheBuffer: 800

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        delegate: Item {
            id: rowItem
            required property var modelData
            width: listView.width
            height: modelData.height

            Row {
                spacing: root.gap

                Repeater {
                    model: rowItem.modelData.items

                    delegate: PhotoTile {
                        id: tile
                        required property var modelData
                        photo: modelData.photo
                        photoIndex: modelData.index
                        tileWidth: modelData.width
                        tileHeight: rowItem.modelData.height
                        onClicked: root.photoClicked(modelData.photo, modelData.index)
                    }
                }
            }
        }
    }
}
