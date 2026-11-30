#pragma once

#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QVector>

class QQuickItem;

// ChipDragHelper — performs dictionary-chip drag hit-testing on the C++ side.
//
// QML used to compute the drop target itself, but a Flow nested inside the glass
// bar made MouseArea coordinates unreliable (local coordinates switch to
// scene-like values once the pointer leaves the chip), so drops landed in the
// wrong row/slot. Here the pointer comes from QCursor::pos() and the chips'
// rectangles are taken from the real QQuickItem geometry, which is unambiguous.
class ChipDragHelper : public QObject
{
    Q_OBJECT

public:
    explicit ChipDragHelper(QObject *parent = nullptr);

    // The Flow that holds the chips (called once from QML on completion).
    Q_INVOKABLE void setFlowItem(QQuickItem *flow);

    // Snapshot chip rectangles and remember the pressed chip.
    Q_INVOKABLE void beginDrag(int sourceIndex);

    // -2 = pointer has not moved beyond the drag threshold yet
    // -1 = no chips / no valid target
    // >=0 = target model index (row-aware insertion), or the source index
    Q_INVOKABLE int updateDrag();

    // Centre of the target chip in Flow-local coordinates (for the marker).
    Q_INVOKABLE QPointF markerPoint() const { return m_marker; }
    Q_INVOKABLE bool moved() const { return m_moved; }
    Q_INVOKABLE int targetIndex() const { return m_target; }
    Q_INVOKABLE int sourceIndex() const { return m_source; }
    Q_INVOKABLE void endDrag();

private:
    struct ChipRect
    {
        int index = -1;
        QRectF scene;
    };

    QPointF localPointer() const;
    int computeTarget(const QPointF &scenePos) const;

    QPointer<QQuickItem> m_flow;
    QVector<ChipRect> m_rects;
    QPoint m_pressGlobal;
    int m_source = -1;
    int m_target = -1;
    bool m_moved = false;
    QPointF m_marker;
};
