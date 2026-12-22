#pragma once

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>

#include "workbench_theme.h"

namespace desktop::card {

enum class Symbol { Character, Activity, Pie, Terminal, Edit, Reset, Copy, Expand, Collapse, Check, More, Help, Arrow };

inline void Draw(QPainter &p, Symbol symbol, const QColor &color)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const auto line = [&p](QPolygonF points) { p.drawPolyline(points); };
    switch (symbol) {
    case Symbol::Character:
        p.drawEllipse(QPointF(10, 6.5), 4, 4);
        p.drawArc(QRectF(3, 11, 14, 13), 0, 180 * 16);
        break;
    case Symbol::Activity:
        line({{1, 10}, {5, 10}, {8, 2}, {12, 18}, {15, 10}, {19, 10}});
        break;
    case Symbol::Pie:
        p.drawArc(QRectF(2, 2, 16, 16), 103 * 16, 254 * 16);
        p.drawArc(QRectF(2, 2, 16, 16), 19 * 16, 61 * 16);
        line({{10, 2}, {10, 10}, {18, 10}});
        break;
    case Symbol::Terminal:
        p.drawRoundedRect(QRectF(2, 2, 16, 16), 2, 2);
        line({{5, 6}, {8, 9}, {5, 12}});
        p.drawLine(10, 12, 14, 12);
        break;
    case Symbol::Edit:
        line({{3, 13}, {14, 2}, {18, 6}, {7, 17}, {2, 18}, {3, 13}});
        p.drawLine(12, 4, 16, 8);
        break;
    case Symbol::Reset:
        p.drawArc(QRectF(3, 3, 14, 14), 212 * 16, 295 * 16);
        line({{2, 2}, {2, 7}, {7, 7}});
        break;
    case Symbol::Copy:
        p.drawRoundedRect(QRectF(7, 7, 11, 11), 2, 2);
        line({{4, 13}, {2, 13}, {2, 2}, {13, 2}, {13, 4}});
        break;
    case Symbol::Expand:
    case Symbol::Collapse:
        for (int i = 0; i < 2; ++i) {
            p.drawLine(11, 9, 18, 2);
            if (symbol == Symbol::Expand) line({{13, 2}, {18, 2}, {18, 7}});
            else line({{11, 4}, {11, 9}, {16, 9}});
            p.translate(20, 20);
            p.rotate(180);
        }
        break;
    case Symbol::Check:
        p.drawEllipse(QPointF(10, 10), 8, 8);
        line({{7, 10}, {9, 12}, {13, 8}});
        break;
    case Symbol::More:
        for (int x : {4, 10, 16}) p.drawEllipse(QPointF(x, 10), .8, .8);
        break;
    case Symbol::Help:
        p.drawEllipse(QPointF(10, 10), 8, 8);
        p.drawArc(QRectF(7.5, 5, 5, 5), 0, 180 * 16);
        line({{12.5, 7.5}, {12, 9}, {10, 11}});
        p.drawPoint(10, 14);
        break;
    case Symbol::Arrow:
        line({{5, 4}, {16, 4}, {16, 15}});
        p.drawLine(16, 4, 4, 16);
        break;
    }
}

inline QIcon Icon(Symbol symbol, const QColor &color = QColor(theme::Muted))
{
    QPixmap pixmap(40, 40);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    Draw(painter, symbol, color);
    painter.end();
    return QIcon(pixmap);
}

class Glyph final : public QWidget
{
public:
    explicit Glyph(Symbol symbol, int side = 18) : symbol_(symbol) { setFixedSize(side, side); }

private:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.scale(width() / 20., height() / 20.);
        Draw(p, symbol_, theme::AccentColor(this));
    }
    Symbol symbol_;
};

inline QLabel *Title(QHBoxLayout *row, Symbol symbol, const QString &text)
{
    row->addWidget(new Glyph(symbol));
    row->addSpacing(9);
    auto *title = new QLabel(text);
    title->setProperty("cardTitle", true);
    row->addWidget(title);
    row->addStretch();
    return title;
}

inline void SetFont(QWidget *panel)
{
    static const int inter = QFontDatabase::addApplicationFont(":/desktop/InterLatin.ttf");
    Q_UNUSED(inter);
    auto font = panel->font();
    font.setFamilies({"Inter", "Arial", "PingFang SC", "Microsoft YaHei", font.family()});
    font.setPixelSize(13);
    font.setWeight(QFont::Normal);
    font.setHintingPreference(QFont::PreferNoHinting);
    panel->setFont(font);
}
} // namespace desktop::card
