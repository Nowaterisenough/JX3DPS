#pragma once

#include <QComboBox>
#include <QStyleOptionComboBox>
#include <QStylePainter>
#include <QWheelEvent>

#include "workbench_theme.h"

namespace desktop {
// A closed selector should not consume scrolling intended for its containing page.
class TextComboBox final : public QComboBox
{
public:
    using QComboBox::QComboBox;

protected:
    void wheelEvent(QWheelEvent *event) override { event->ignore(); }

    void paintEvent(QPaintEvent *) override
    {
        QStyleOptionComboBox option;
        initStyleOption(&option);
        // The native arrow disappears on some styles when the drop-down has no border.
        option.subControls &= ~QStyle::SC_ComboBoxArrow;
        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ComboBox, option);
        painter.drawControl(QStyle::CE_ComboBoxLabel, option);
        const auto center = QStyle::visualPos(layoutDirection(), rect(), QPoint(width() - 14, height() / 2));
        painter.translate(center);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(theme::Muted), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(QPolygonF{{-4., -2.}, {0., 2.}, {4., -2.}});
    }
};
} // namespace desktop
