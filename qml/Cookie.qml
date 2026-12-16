import QtQuick
import QtQuick.Shapes
import Terminaali

// Material 3 Expressive "cookie" shape: a circle with soft scalloped edges.
Shape {
    id: root
    property color color: Theme.blue
    property int lobes: 9
    property real depth: 0.09
    property real spin: 0
    antialiasing: true
    layer.enabled: true
    layer.samples: 4

    ShapePath {
        fillColor: root.color
        strokeColor: "transparent"
        PathPolyline {
            path: {
                const pts = []
                const cx = root.width / 2, cy = root.height / 2
                const r = Math.min(root.width, root.height) / 2
                const n = 96
                for (let i = 0; i <= n; ++i) {
                    const t = i / n * Math.PI * 2
                    const rr = r * (1 - root.depth + root.depth * Math.cos(root.lobes * t + root.spin))
                    pts.push(Qt.point(cx + rr * Math.cos(t), cy + rr * Math.sin(t)))
                }
                return pts
            }
        }
    }
}
