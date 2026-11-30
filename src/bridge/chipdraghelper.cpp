#include "chipdraghelper.h"

#include <QCursor>
#include <QDebug>
#include <QQuickItem>
#include <QQuickWindow>
#include <algorithm>

ChipDragHelper::ChipDragHelper(QObject *parent)
    : QObject(parent)
{
}

void ChipDragHelper::setFlowItem(QQuickItem *flow)
{
    m_flow = flow;
}

void ChipDragHelper::beginDrag(int sourceIndex)
{
    m_source = sourceIndex;
    m_target = -1;
    m_moved = false;
    m_marker = QPointF();
    m_pressGlobal = QCursor::pos();
    m_rects.clear();

    if (!m_flow)
        return;

    const auto children = m_flow->childItems();
    int order = 0;
    for (QQuickItem *child : children) {
        if (!child || !child->isVisible())
            continue;
        const QVariant indexProperty = child->property("index");
        if (!indexProperty.isValid())
            continue; // not a chip delegate
        const int index = indexProperty.toInt();
        const QPointF scene = child->mapToScene(QPointF(0, 0));
        m_rects.append({index, QRectF(scene, QSizeF(child->width(), child->height()))});
        ++order;
    }
    std::sort(m_rects.begin(), m_rects.end(),
              [](const ChipRect &a, const ChipRect &b) { return a.index < b.index; });

    if (qEnvironmentVariableIsSet("AQUA_DRAG_DEBUG")) {
        for (const ChipRect &r : m_rects)
            fprintf(stderr, "[chipdrag] chip %d scene=%.0f,%.0f %.0fx%.0f\n", r.index,
                    r.scene.x(), r.scene.y(), r.scene.width(), r.scene.height());
        fprintf(stderr, "[chipdrag] begin source=%d chips=%d flowScene=%.0f,%.0f\n",
                m_source, int(m_rects.size()), m_flow->mapToScene(QPointF(0, 0)).x(),
                m_flow->mapToScene(QPointF(0, 0)).y());
    }
}

QPointF ChipDragHelper::localPointer() const
{
    if (!m_flow)
        return QPointF();
    QQuickWindow *window = m_flow->window();
    if (!window)
        return QPointF();
    const QPointF scene = window->mapFromGlobal(QCursor::pos());
    return scene - m_flow->mapToScene(QPointF(0, 0));
}

int ChipDragHelper::updateDrag()
{
    if (!m_flow || m_rects.isEmpty() || m_source < 0)
        return -1;

    const QPoint current = QCursor::pos();
    if (!m_moved) {
        const int dx = current.x() - m_pressGlobal.x();
        const int dy = current.y() - m_pressGlobal.y();
        if (dx * dx + dy * dy < 64) // 8 px
            return -2;
        m_moved = true;
    }

    QQuickWindow *window = m_flow->window();
    if (!window)
        return -1;
    const QPointF scene = window->mapFromGlobal(current);
    m_target = computeTarget(scene);

    // Marker position: centre of the chip that currently occupies the target slot
    // (or the end of the last row when dropping after everything).
    const QPointF flowOrigin = m_flow->mapToScene(QPointF(0, 0));
    if (m_target >= 0 && m_target < m_rects.size()) {
        for (const ChipRect &r : m_rects) {
            if (r.index == m_target) {
                m_marker = QPointF(r.scene.x() - flowOrigin.x() + r.scene.width() / 2.0,
                                   r.scene.y() - flowOrigin.y());
                break;
            }
        }
    }

    if (qEnvironmentVariableIsSet("AQUA_DRAG_DEBUG")) {
        fprintf(stderr, "[chipdrag] cursor=%d,%d scene=%.0f,%.0f winPos=%d,%d dpr=%.2f\n",
                current.x(), current.y(), scene.x(), scene.y(),
                window->position().x(), window->position().y(),
                window->screen() ? window->screen()->devicePixelRatio() : 1.0);
        fprintf(stderr, "[chipdrag] move scene=%.0f,%.0f local=%.0f,%.0f target=%d src=%d\n",
                scene.x(), scene.y(), scene.x() - flowOrigin.x(),
                scene.y() - flowOrigin.y(), m_target, m_source);
    }
    return m_target;
}

int ChipDragHelper::computeTarget(const QPointF &scenePos) const
{
    // Group chips into rows (same y), rows sorted top→bottom, chips left→right.
    QVector<QVector<ChipRect>> rows;
    for (const ChipRect &r : m_rects) {
        bool placed = false;
        for (auto &row : rows) {
            if (std::abs(row.first().scene.y() - r.scene.y()) < 2.0) {
                row.append(r);
                placed = true;
                break;
            }
        }
        if (!placed)
            rows.append(QVector<ChipRect>{r});
    }
    std::sort(rows.begin(), rows.end(), [](const QVector<ChipRect> &a,
                                           const QVector<ChipRect> &b) {
        return a.first().scene.y() < b.first().scene.y();
    });
    for (auto &row : rows) {
        std::sort(row.begin(), row.end(), [](const ChipRect &a, const ChipRect &b) {
            return a.scene.x() < b.scene.x();
        });
    }
    if (rows.isEmpty())
        return -1;

    const int total = int(m_rects.size());

    // Above the first row → insert at the very beginning.
    if (scenePos.y() < rows.first().first().scene.y())
        return (m_source > 0) ? 0 : 0;
    // Below the last row → append at the end.
    if (scenePos.y() > rows.last().first().scene.y() + rows.last().first().scene.height() + 4.0)
        return (m_source < total - 1) ? total - 1 : m_source;

    // Pick the row containing the pointer, else the nearest row by vertical centre.
    int rowIndex = 0;
    double bestDistance = 1e18;
    for (int i = 0; i < rows.size(); ++i) {
        const double top = rows[i].first().scene.y();
        const double bottom = top + rows[i].first().scene.height();
        if (scenePos.y() >= top && scenePos.y() <= bottom) {
            rowIndex = i;
            bestDistance = 0.0;
            break;
        }
        const double centre = (top + bottom) / 2.0;
        const double distance = std::abs(scenePos.y() - centre);
        if (distance < bestDistance) {
            bestDistance = distance;
            rowIndex = i;
        }
    }

    int gap = 0;
    for (int i = 0; i < rowIndex; ++i)
        gap += int(rows[i].size());
    for (const ChipRect &r : rows[rowIndex]) {
        if (scenePos.x() > r.scene.x() + r.scene.width() / 2.0)
            ++gap;
        else
            break;
    }

    // gap is an insertion slot in reading order; convert to the final model index.
    int target = gap;
    if (target > m_source)
        --target;
    target = qBound(0, target, total - 1);
    return target;
}

void ChipDragHelper::endDrag()
{
    m_source = -1;
    m_target = -1;
    m_moved = false;
    m_marker = QPointF();
    m_rects.clear();
}
