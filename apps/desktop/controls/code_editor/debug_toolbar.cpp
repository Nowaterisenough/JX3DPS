#include "debug_toolbar.h"

#include <optional>

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QStackedWidget>

namespace {
constexpr int Shadow = 7;
constexpr int ButtonSize = 28;

enum class Glyph { Play, Pause, Over, Into, Out, Restart, Stop };

// Draw in logical pixels so the controls stay legible without an icon font.
class DebugButton final : public QToolButton
{
public:
    DebugButton(Glyph glyph, const char *name, const QString &label, const QString &key, QWidget *parent) :
        QToolButton(parent), glyph_(glyph)
    {
        setObjectName(QString::fromLatin1(name));
        setAccessibleName(label);
        setToolTip(label + "  (" + key + ')');
        setFixedSize(ButtonSize, ButtonSize);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        if (isEnabled() && (underMouse() || isDown())) {
            p.setBrush(isDown() ? QColor("#51515a") : QColor("#414149"));
            p.drawRoundedRect(rect(), 5, 5);
        }
        p.translate(width() / 2., height() / 2.);
        QColor color("#82c8ff");
        if (glyph_ == Glyph::Play || glyph_ == Glyph::Restart) color = QColor("#8dd9a8");
        if (glyph_ == Glyph::Stop) color = QColor("#f48783");
        if (!isEnabled()) color = QColor("#666675");
        p.setPen(QPen(color, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        switch (glyph_) {
            case Glyph::Play:
                p.drawPolygon(QPolygonF{{-4.5, -6.5}, {6, 0}, {-4.5, 6.5}});
                break;
            case Glyph::Pause:
                p.setPen(QPen(color, 2.6, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(-3, -5.5), QPointF(-3, 5.5));
                p.drawLine(QPointF(3, -5.5), QPointF(3, 5.5));
                break;
            case Glyph::Over: {
                QPainterPath arc;
                arc.moveTo(-7, 0);
                arc.cubicTo(-6, -7, 4, -7, 6.5, 0);
                p.drawPath(arc);
                p.drawPolyline(QPolygonF{{2, 0}, {6.5, 0}, {6.5, -4.5}});
                p.setBrush(color);
                p.drawEllipse(QPointF(0, 5), 1.35, 1.35);
                break;
            }
            case Glyph::Into:
            case Glyph::Out:
                if (glyph_ == Glyph::Out) p.scale(1., -1.);
                p.drawLine(QPointF(0, -7), QPointF(0, 1.5));
                p.drawPolyline(QPolygonF{{-4, -2.5}, {0, 1.5}, {4, -2.5}});
                p.setBrush(color);
                p.drawEllipse(QPointF(0, 6), 1.25, 1.25);
                break;
            case Glyph::Restart:
                p.drawArc(QRectF(-6, -6, 12, 12), 90 * 16, -300 * 16);
                p.drawPolyline(QPolygonF{{-5.5, -6.5}, {-5.5, -2.5}, {-1.5, -2.5}});
                break;
            case Glyph::Stop:
                p.setBrush(color);
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(QRectF(-5.5, -5.5, 11, 11), 1.5, 1.5);
                break;
        }
    }

private:
    Glyph glyph_;
};
} // namespace

class DebugToolbarPrivate
{
public:
    DebugToolbar::DebugState state = DebugToolbar::STOPPED;
    QStackedWidget *playPause{};
    QToolButton *play{}, *pause{}, *over{}, *into{}, *out{}, *restart{}, *stop{};
    QWidget *grip{};
    QPointer<QWidget> anchor;
    std::optional<QPoint> relativePosition;
    QPoint grabOffset;
    bool requested = false;
    bool dragging = false;
};

DebugToolbar::DebugToolbar(QWidget *parent) :
    QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint),
    d_ptr(new DebugToolbarPrivate)
{
    setWindowTitle(tr("调试控制"));
    setAccessibleName(windowTitle());
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    if (parent) parent->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this] { UpdateFloatingPosition(); });
    SetupUI();
}

DebugToolbar::~DebugToolbar() = default;

void DebugToolbar::SetupUI()
{
    Q_D(DebugToolbar);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(Shadow + 3, Shadow + 4, Shadow + 5, Shadow + 4);
    layout->setSpacing(1);
    layout->setSizeConstraint(QLayout::SetFixedSize);

    d->grip = new QWidget(this);
    d->grip->setObjectName("dragHandle");
    d->grip->setFixedSize(20, ButtonSize);
    d->grip->setCursor(Qt::OpenHandCursor);
    d->grip->setToolTip(tr("拖动调试浮窗 · 双击恢复顶部居中"));
    d->grip->setAccessibleName(tr("拖动调试浮窗"));
    layout->addWidget(d->grip);

    d->playPause = new QStackedWidget(this);
    d->playPause->setFixedSize(ButtonSize, ButtonSize);
    d->play = new DebugButton(Glyph::Play, "debugContinueButton", tr("开始调试"), "F5", d->playPause);
    d->pause = new DebugButton(Glyph::Pause, "debugPauseButton", tr("暂停"), "F6", d->playPause);
    d->playPause->addWidget(d->play);
    d->playPause->addWidget(d->pause);
    layout->addWidget(d->playPause);
    connect(d->play, &QToolButton::clicked, this, &DebugToolbar::ContinueClicked);
    connect(d->pause, &QToolButton::clicked, this, &DebugToolbar::PauseClicked);

    const auto add = [&](Glyph glyph, const char *name, const QString &label, const QString &key, auto signal) {
        auto *button = new DebugButton(glyph, name, label, key, this);
        connect(button, &QToolButton::clicked, this, signal);
        layout->addWidget(button);
        return button;
    };
    d->over = add(Glyph::Over, "debugStepOverButton", tr("单步跳过 · 执行一行"), "F10", &DebugToolbar::StepOverClicked);
    d->into = add(Glyph::Into, "debugStepIntoButton", tr("单步进入 · 执行一个条件或动作"), "F11", &DebugToolbar::StepIntoClicked);
    d->out = add(Glyph::Out, "debugStepOutButton", tr("单步跳出 · 执行本轮宏"), "Shift+F11", &DebugToolbar::StepOutClicked);
    layout->addSpacing(8);
    d->restart = add(Glyph::Restart, "debugRestartButton", tr("重新调试 · 在首条宏前暂停"),
                     QKeySequence(RestartKey).toString(QKeySequence::NativeText), &DebugToolbar::RestartClicked);
    d->stop = add(Glyph::Stop, "debugStopButton", tr("停止调试"), "Shift+F5", &DebugToolbar::StopClicked);
    UpdateButtonStates();
    layout->activate();
}

void DebugToolbar::SetDebugState(DebugState state)
{
    Q_D(DebugToolbar);
    if (d->state == state) return;
    d->state = state;
    UpdateButtonStates();
}

DebugToolbar::DebugState DebugToolbar::GetDebugState() const
{
    return d_ptr->state;
}

void DebugToolbar::UpdateButtonStates()
{
    Q_D(DebugToolbar);
    const bool running = d->state == RUNNING;
    const bool canStep = d->state == STOPPED || d->state == PAUSED;
    d->playPause->setCurrentWidget(running ? d->pause : d->play);
    const auto label = d->state == STOPPED ? tr("开始调试") : d->state == FINISHED ? tr("从头运行") : tr("继续");
    d->play->setAccessibleName(label);
    d->play->setToolTip(label + "  (F5)");
    d->over->setEnabled(canStep);
    d->into->setEnabled(canStep);
    d->out->setEnabled(canStep);
    d->restart->setEnabled(d->state != STOPPED);
}

void DebugToolbar::SetAnchorWidget(QWidget *anchor)
{
    Q_D(DebugToolbar);
    if (d->anchor) d->anchor->removeEventFilter(this);
    d->anchor = anchor;
    d->relativePosition.reset();
    if (anchor) anchor->installEventFilter(this);
    UpdateFloatingPosition();
}

QPoint DebugToolbar::OnScreen(QPoint position) const
{
    // The anchor supplies a default location, never a drag boundary.
    auto *target = QGuiApplication::screenAt(position + rect().center());
    if (!target) target = parentWidget() ? parentWidget()->screen() : screen();
    if (!target) return position;
    const auto bounds = target->availableGeometry();
    position.setX(qBound(bounds.left(), position.x(), qMax(bounds.left(), bounds.right() + 1 - width())));
    position.setY(qBound(bounds.top(), position.y(), qMax(bounds.top(), bounds.bottom() + 1 - height())));
    return position;
}

void DebugToolbar::UpdateFloatingPosition()
{
    Q_D(DebugToolbar);
    auto *owner = parentWidget();
    auto *anchor = d->anchor ? d->anchor.data() : owner;
    if (!d->requested || !anchor || !anchor->isVisible() || (owner && owner->isMinimized())) {
        d->dragging = false;
        d->grip->setCursor(Qt::OpenHandCursor);
        hide();
        return;
    }
    if (d->dragging) return;
    const auto position = d->relativePosition && owner
        ? owner->mapToGlobal(*d->relativePosition)
        : anchor->mapToGlobal(anchor->rect().center()) - rect().center();
    move(OnScreen(position));
    if (!isVisible()) {
        show();
        raise();
    }
}

void DebugToolbar::ShowFloating()
{
    d_ptr->requested = true;
    UpdateFloatingPosition();
}

void DebugToolbar::HideFloating()
{
    d_ptr->requested = false;
    UpdateFloatingPosition();
}

void DebugToolbar::paintEvent(QPaintEvent *)
{
    Q_D(DebugToolbar);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    const QRectF body = QRectF(rect()).adjusted(Shadow, Shadow, -Shadow, -Shadow);
    p.setPen(Qt::NoPen);
    for (int i = Shadow; i > 0; --i) {
        p.setBrush(QColor(0, 0, 4, 4 + (Shadow - i) * 2));
        p.drawRoundedRect(body.adjusted(-i, -i + 1, i, i + 1), 7 + i, 7 + i);
    }
    p.setPen(QPen(QColor("#55555f"), 1));
    p.setBrush(QColor("#2c2c32"));
    p.drawRoundedRect(body, 7, 7);
    const auto center = d->grip->geometry().center();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#9898a3"));
    for (int y : {-5, 0, 5})
        for (int x : {-2, 2}) p.drawEllipse(QPointF(center + QPoint(x, y)), 1.1, 1.1);
    p.setPen(QColor("#50505a"));
    const int divider = d->restart->x() - 5;
    p.drawLine(divider, center.y() - 8, divider, center.y() + 9);
}

void DebugToolbar::mousePressEvent(QMouseEvent *event)
{
    Q_D(DebugToolbar);
    if (event->button() != Qt::LeftButton || !d->grip->geometry().contains(event->pos())) {
        event->ignore();
        return;
    }
    d->dragging = true;
    d->grabOffset = event->globalPosition().toPoint() - pos();
    d->grip->setCursor(Qt::ClosedHandCursor);
    event->accept();
}

void DebugToolbar::mouseMoveEvent(QMouseEvent *event)
{
    Q_D(DebugToolbar);
    if (!d->dragging || !event->buttons().testFlag(Qt::LeftButton)) {
        event->ignore();
        return;
    }
    const auto position = OnScreen(event->globalPosition().toPoint() - d->grabOffset);
    if (parentWidget()) d->relativePosition = parentWidget()->mapFromGlobal(position);
    move(position);
    event->accept();
}

void DebugToolbar::mouseReleaseEvent(QMouseEvent *event)
{
    Q_D(DebugToolbar);
    if (event->button() == Qt::LeftButton && d->dragging) {
        d->dragging = false;
        d->grip->setCursor(Qt::OpenHandCursor);
        event->accept();
    }
}

void DebugToolbar::mouseDoubleClickEvent(QMouseEvent *event)
{
    Q_D(DebugToolbar);
    if (event->button() == Qt::LeftButton && d->grip->geometry().contains(event->pos())) {
        d->dragging = false;
        d->grip->setCursor(Qt::OpenHandCursor);
        d->relativePosition.reset();
        UpdateFloatingPosition();
        event->accept();
    }
}

bool DebugToolbar::eventFilter(QObject *watched, QEvent *event)
{
    Q_D(DebugToolbar);
    if (d->requested && (watched == parentWidget() || watched == d->anchor)) {
        switch (event->type()) {
            case QEvent::Hide:
            case QEvent::Show:
            case QEvent::WindowStateChange:
            case QEvent::Move:
            case QEvent::Resize:
                UpdateFloatingPosition();
                break;
            default: break;
        }
    }
    return QWidget::eventFilter(watched, event);
}
