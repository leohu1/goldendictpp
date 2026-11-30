import QtQuick

// AquaIcon — 24×24 grid, 1.8px round-cap strokes, drawn on a Canvas so the
// colour follows the theme without shipping raster assets or a QtSvg plugin.
Item {
    id: root

    property string name: ""
    property color color: Theme.label
    property real stroke: 1.8
    property real iconSize: 17

    implicitWidth: iconSize
    implicitHeight: iconSize

    onNameChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onStrokeChanged: canvas.requestPaint()
    onIconSizeChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true

        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d");
            ctx.setTransform(1, 0, 0, 1, 0, 0);
            ctx.clearRect(0, 0, width, height);

            const s = Math.min(width, height) / 24;
            ctx.setTransform(s, 0, 0, s, 0, 0);
            ctx.strokeStyle = root.color;
            ctx.fillStyle = root.color;
            ctx.lineWidth = root.stroke / s;
            ctx.lineCap = "round";
            ctx.lineJoin = "round";

            function ln(x1, y1, x2, y2) {
                ctx.beginPath();
                ctx.moveTo(x1, y1);
                ctx.lineTo(x2, y2);
                ctx.stroke();
            }
            function poly(pts, fill) {
                ctx.beginPath();
                ctx.moveTo(pts[0][0], pts[0][1]);
                for (let i = 1; i < pts.length; ++i)
                    ctx.lineTo(pts[i][0], pts[i][1]);
                ctx.closePath();
                fill ? ctx.fill() : ctx.stroke();
            }
            function rr(x, y, w, h, r) {
                ctx.beginPath();
                ctx.moveTo(x + r, y);
                ctx.lineTo(x + w - r, y);
                ctx.quadraticCurveTo(x + w, y, x + w, y + r);
                ctx.lineTo(x + w, y + h - r);
                ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h);
                ctx.lineTo(x + r, y + h);
                ctx.quadraticCurveTo(x, y + h, x, y + h - r);
                ctx.lineTo(x, y + r);
                ctx.quadraticCurveTo(x, y, x + r, y);
                ctx.closePath();
            }
            function star(fill) {
                poly([[12, 4.2], [14.4, 9.1], [19.8, 9.9], [15.9, 13.7], [16.8, 19.1],
                      [12, 16.6], [7.2, 19.1], [8.1, 13.7], [4.2, 9.9], [9.6, 9.1]], fill);
            }

            switch (root.name) {
            case "back":
                ctx.beginPath(); ctx.moveTo(14.5, 5.5); ctx.lineTo(8, 12); ctx.lineTo(14.5, 18.5); ctx.stroke();
                break;
            case "forward":
                ctx.beginPath(); ctx.moveTo(9.5, 5.5); ctx.lineTo(16, 12); ctx.lineTo(9.5, 18.5); ctx.stroke();
                break;
            case "search":
                ctx.beginPath(); ctx.arc(11, 11, 6.5, 0, Math.PI * 2); ctx.stroke();
                ln(16, 16, 20.6, 20.6);
                break;
            case "chevronDown":
                ctx.beginPath(); ctx.moveTo(7, 10); ctx.lineTo(12, 15); ctx.lineTo(17, 10); ctx.stroke();
                break;
            case "plus":
                ln(12, 5.5, 12, 18.5);
                ln(5.5, 12, 18.5, 12);
                break;
            case "close":
                ln(6.5, 6.5, 17.5, 17.5);
                ln(17.5, 6.5, 6.5, 17.5);
                break;
            case "check":
                ctx.beginPath(); ctx.moveTo(5, 12.5); ctx.lineTo(9.5, 17.5); ctx.lineTo(19, 6.5); ctx.stroke();
                break;
            case "star":
                star(false);
                break;
            case "starFill":
                star(true);
                break;
            case "speaker":
                poly([[4.5, 9.5], [7.5, 9.5], [11.5, 6], [11.5, 18], [7.5, 14.5], [4.5, 14.5]], false);
                ctx.beginPath(); ctx.arc(13, 12, 3.4, -0.87, 0.87); ctx.stroke();
                ctx.beginPath(); ctx.arc(13, 12, 6.4, -0.95, 0.95); ctx.stroke();
                break;
            case "sliders":
                ln(5, 7, 19, 7);
                ln(5, 12, 19, 12);
                ln(5, 17, 19, 17);
                ctx.beginPath(); ctx.arc(9.5, 7, 2.2, 0, Math.PI * 2); ctx.fill();
                ctx.beginPath(); ctx.arc(15, 12, 2.2, 0, Math.PI * 2); ctx.fill();
                ctx.beginPath(); ctx.arc(8.5, 17, 2.2, 0, Math.PI * 2); ctx.fill();
                break;
            case "contrast":
                ctx.beginPath();
                ctx.arc(12, 12, 7.4, -Math.PI / 2, Math.PI / 2, false);
                ctx.closePath();
                ctx.fill();
                ctx.beginPath(); ctx.arc(12, 12, 7.4, 0, Math.PI * 2); ctx.stroke();
                break;
            case "sidebar":
                rr(3.5, 4.5, 17, 15, 3.5); ctx.stroke();
                ln(9.5, 4.5, 9.5, 19.5);
                break;
            case "clock":
                ctx.beginPath(); ctx.arc(12, 12, 8, 0, Math.PI * 2); ctx.stroke();
                ctx.beginPath(); ctx.moveTo(12, 7.6); ctx.lineTo(12, 12); ctx.lineTo(15, 13.8); ctx.stroke();
                break;
            case "book":
                ctx.beginPath();
                ctx.moveTo(5.5, 4.5);
                ctx.lineTo(15.5, 4.5);
                ctx.quadraticCurveTo(18, 4.5, 18, 7);
                ctx.lineTo(18, 19.5);
                ctx.lineTo(7.5, 19.5);
                ctx.quadraticCurveTo(5.5, 19.5, 5.5, 17.5);
                ctx.closePath();
                ctx.stroke();
                ln(5.5, 17, 18, 17);
                break;
            case "copy":
                rr(8, 8, 11, 11, 2.5); ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(15.5, 8);
                ctx.lineTo(15.5, 5.5);
                ctx.quadraticCurveTo(15.5, 4, 14, 4);
                ctx.lineTo(5.5, 4);
                ctx.quadraticCurveTo(4, 4, 4, 5.5);
                ctx.lineTo(4, 14);
                ctx.quadraticCurveTo(4, 15.5, 5.5, 15.5);
                ctx.lineTo(8, 15.5);
                ctx.stroke();
                break;
            case "list":
                ln(8.5, 6.5, 18.5, 6.5);
                ln(8.5, 12, 18.5, 12);
                ln(8.5, 17.5, 18.5, 17.5);
                ctx.beginPath(); ctx.arc(4.9, 6.5, 1.15, 0, Math.PI * 2); ctx.fill();
                ctx.beginPath(); ctx.arc(4.9, 12, 1.15, 0, Math.PI * 2); ctx.fill();
                ctx.beginPath(); ctx.arc(4.9, 17.5, 1.15, 0, Math.PI * 2); ctx.fill();
                break;
            default:
                break;
            }
        }
    }
}
