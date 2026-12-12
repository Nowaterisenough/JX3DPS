#include "dark_style.h"

#include <QApplication>
#include <QFont>
#include <QPainter>
#include <QPalette>
#include <QStyleOption>
#include <QWidget>

#include "workbench_theme.h"

DarkStyle::DarkStyle(QStyle *style) : QProxyStyle(style) { }

void DarkStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    if (element == PE_IndicatorCheckBox) {
        const bool checked = option->state.testFlag(State_On);
        const bool partial = option->state.testFlag(State_NoChange);
        const bool active  = option->state.testFlag(State_Enabled);
        const auto accent  = desktop::theme::AccentColor(widget);
        const auto center  = QRectF(option->rect).center();
        const auto frame   = QRectF(center.x() - 6, center.y() - 6, 12, 12);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (!active) painter->setOpacity(.5);
        painter->setPen(checked || partial || option->state.testAnyFlags(State_MouseOver | State_HasFocus)
                            ? accent : QColor(desktop::theme::Muted));
        painter->setBrush(checked || partial ? accent : QColor(desktop::theme::Field));
        painter->drawRoundedRect(frame, 3, 3);
        painter->setPen(QPen(desktop::theme::AccentText(), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (checked) painter->drawPolyline(QPolygonF{center + QPointF(-3.5, 0), center + QPointF(-1, 2.5), center + QPointF(3.5, -2.5)});
        if (partial) painter->drawLine(center - QPointF(3, 0), center + QPointF(3, 0));
        painter->restore();
        return;
    }
    const bool UP   = element == PE_IndicatorArrowUp || element == PE_IndicatorSpinUp;
    const bool DOWN = element == PE_IndicatorArrowDown || element == PE_IndicatorSpinDown;
    if (!UP && !DOWN) {
        QProxyStyle::drawPrimitive(element, option, painter, widget);
        return;
    }
    const auto  CENTER    = QRectF(option->rect).center();
    const auto  COLOR     = option->state.testFlag(State_Enabled) ? QColor(desktop::theme::Muted) : QColor("#777e8d");
    const qreal DIRECTION = UP ? -1.0 : 1.0;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(COLOR, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawPolyline(QPolygonF{ QPointF(CENTER.x() - 2.5, CENTER.y() - DIRECTION),
                                     QPointF(CENTER.x(), CENTER.y() + (DIRECTION * 1.5)),
                                     QPointF(CENTER.x() + 2.5, CENTER.y() - DIRECTION) });
    painter->restore();
}

void DarkStyle::polish(QPalette &palette)
{
    namespace theme = desktop::theme;
    palette.setColor(QPalette::Window, QColor(theme::Canvas));
    palette.setColor(QPalette::WindowText, QColor(theme::Text));
    palette.setColor(QPalette::Base, QColor(theme::Field));
    palette.setColor(QPalette::AlternateBase, QColor(theme::Surface));
    palette.setColor(QPalette::ToolTipBase, QColor(theme::Raised));
    palette.setColor(QPalette::ToolTipText, QColor(theme::Text));
    palette.setColor(QPalette::Text, QColor(theme::Text));
    palette.setColor(QPalette::PlaceholderText, QColor(theme::Muted));
    palette.setColor(QPalette::Button, QColor(theme::Raised));
    palette.setColor(QPalette::ButtonText, QColor(theme::Text));
    palette.setColor(QPalette::BrightText, QColor("#ffffff"));
    palette.setColor(QPalette::Link, theme::DefaultAccent());
    palette.setColor(QPalette::Accent, theme::DefaultAccent());
    palette.setColor(QPalette::Highlight, QColor(theme::Selection));
    palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    for (const auto ROLE : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText }) {
        palette.setColor(QPalette::Disabled, ROLE, QColor("#8a909e"));
    }

    QProxyStyle::polish(palette);
}

void DarkStyle::polish(QWidget *widget)
{
    QProxyStyle::polish(widget);
}

void DarkStyle::polish(QApplication *app)
{
    QProxyStyle::polish(app);

    auto font = QApplication::font();
    font.setFamily(QStringLiteral("Microsoft YaHei UI"));
    font.setWeight(QFont::Normal);
    font.setPixelSize(14);
    QApplication::setFont(font);

    // 设置全局样式表，包括 ToolTip 样式
    app->setStyleSheet(app->styleSheet() + R"(
        QToolTip {
            border: 1px solid #333339;
            border-radius: 6px;
            background-color: #232327;
            color: #ededf1;
            padding: 7px 9px;
            font-size: 12px;
        }
    )");
}
