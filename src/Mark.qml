import QtQuick

// The mark of the app: three lines of writing, the last one short. The
// window draws this file, and the app icon (pkgbuild/notebook.svg) repeats
// its lines.
Item {
    id: mark

    property real size: 24
    property color color: "white"

    width: size
    height: size

    Repeater {
        model: [0.72, 0.72, 0.44]
        Rectangle {
            required property real modelData
            required property int index
            x: mark.size * 0.14
            y: mark.size * (0.27 + index * 0.23) - height / 2
            width: mark.size * modelData
            height: Math.max(1.5, mark.size * 0.1)
            color: mark.color
        }
    }
}
