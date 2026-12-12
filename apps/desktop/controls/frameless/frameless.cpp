#include "frameless.h"

#include <QGuiApplication>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#if __has_include(<QWKWidgets/widgetwindowagent.h>)
#    include <QWKCore/qwkconfig.h>
#    include <QWKWidgets/widgetwindowagent.h>
#    if defined(Q_OS_MACOS) && !QWINDOWKIT_CONFIG(FORCE_QT_WINDOW_CONTEXT)
#        define JX3DPS_QWK_COCOA
#    endif
#endif

#include "../theme/workbench_theme.h"
#include "title_bar.h"
#include "title_bar_button.h"

Frameless::Frameless(QWidget *parent) : QWidget(parent), _centralWidget(new QWidget(this))
{
    InstallWindowAgent();
    SetupUI();
}

QWidget *Frameless::ContentWidget()
{
    return _centralWidget;
}

#if __has_include(<QWKWidgets/widgetwindowagent.h>)
void Frameless::InstallWindowAgent()
{
#ifdef JX3DPS_QWK_COCOA
    // The Cocoa backend needs an NSView, which Qt's offscreen plugin does not provide.
    if (QGuiApplication::platformName() != QStringLiteral("cocoa")) {
        return;
    }
#endif
    auto *agent = new QWK::WidgetWindowAgent(this);
    if (!agent->setup(this)) {
        delete agent;
        return;
    }
    _windowAgent = agent;
#ifdef JX3DPS_QWK_COCOA
    // QWK draws into the title area. Do not let Qt reserve it a second time.
    setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
#endif
}

void Frameless::AddIgnoreWidget(QWidget *widget)
{
    if (_windowAgent) {
        _windowAgent->setHitTestVisible(widget);
    }
}

void Frameless::SetupTitleBar(TitleBarSetupFunction setup_func)
{
    if (!_windowAgent || !setup_func) {
        return;
    }

    // 如果已经有 titlebar，先移除
    if (_titleBar != nullptr) {
        auto *layout = qobject_cast<QVBoxLayout *>(this->layout());
        if (layout != nullptr) {
            layout->removeWidget(_titleBar);
            _titleBar->deleteLater();
            _titleBar = nullptr;
        }
    }

    // 调用自定义的 setup 函数创建 titlebar
    _titleBar = setup_func(this, _windowAgent);

    if (_titleBar != nullptr) {
        // 设置到 windowAgent
        _windowAgent->setTitleBar(_titleBar);

        // 添加到布局
        auto *layout = qobject_cast<QVBoxLayout *>(this->layout());
        if (layout != nullptr) {
            layout->setMenuBar(_titleBar);
        }
    }
}

void Frameless::SetupDefaultTitleBar(WindowHeader *header)
{
    if (!_windowAgent) {
        return;
    }
    const auto actions = header->findChildren<QAbstractButton *>();
    SetupTitleBar([header](Frameless *frameless, QWK::WidgetWindowAgent *) -> QWidget * {
        auto *window_bar = new TitleBar(frameless);
        window_bar->SetHostWidget(frameless);
        window_bar->setFixedHeight(header->height());
        window_bar->setObjectName(QStringLiteral("windowTitleBar"));
        header->setParent(window_bar);
        window_bar->AddWidget(TitleBar::CUSTOM, header, 1, {});

#ifdef JX3DPS_QWK_COCOA
        auto *buttons = new QWidget(header);
        buttons->setFixedSize(80, header->height() - 1);
        window_bar->AddWidget(TitleBar::SYSTEM_BUTTONS, buttons, header->left);
        header->left->addSpacing(5);
#else
        header->left->addSpacing(18);
#endif

        auto *icon = new QLabel(header);
        icon->setPixmap(frameless->windowIcon().pixmap(16, 16));
        window_bar->AddWidget(TitleBar::ICON, icon, header->left);
        header->left->addSpacing(8);
        auto *title = new QLabel(frameless->windowTitle(), header);
        title->setStyleSheet(QStringLiteral("color: %1; font-size: 12px;").arg(desktop::theme::Text));
        window_bar->AddWidget(TitleBar::TITLE, title, header->left);
        header->left->addStretch();

#ifndef JX3DPS_QWK_COCOA
        const auto addButton = [header, window_bar](TitleBar::WidgetType id, TitleBarButton::ButtonType type) {
            auto *button = new TitleBarButton(type, header);
            button->setFixedSize(46, header->height() - 1);
            window_bar->AddWidget(id, button, header->right);
            return button;
        };
        auto *minimize_button = addButton(TitleBar::MIN_BUTTON, TitleBarButton::ButtonType::MINIMIZE);
        QObject::connect(minimize_button, &QPushButton::clicked, frameless, &Frameless::showMinimized);

        auto *maximize_button = addButton(TitleBar::MAX_BUTTON, TitleBarButton::ButtonType::MAXIMIZE);
        QObject::connect(maximize_button, &QPushButton::clicked, frameless, [frameless] {
            if (frameless->isMaximized()) {
                frameless->showNormal();
            } else {
                frameless->showMaximized();
            }
        });

        auto *close_button = addButton(TitleBar::CLOSE_BUTTON, TitleBarButton::ButtonType::CLOSE);
        QObject::connect(close_button, &QPushButton::clicked, frameless, &Frameless::close);
#endif

        return window_bar;
    });

    // setTitleBar clears QWK's previous system button bindings.
    const auto *bar = qobject_cast<TitleBar *>(_titleBar);
    if (!bar) {
        return;
    }
    // Only the buttons handle clicks. Empty space between them stays draggable.
    for (auto *action : actions) {
        AddIgnoreWidget(action);
    }
#ifdef JX3DPS_QWK_COCOA
    _windowAgent->setSystemButtonArea(bar->Widget(TitleBar::SYSTEM_BUTTONS));
#else
    using Button = QWK::WidgetWindowAgent::SystemButton;
    _windowAgent->setSystemButton(Button::WindowIcon, bar->Widget(TitleBar::ICON));
    _windowAgent->setSystemButton(Button::Minimize, bar->Widget(TitleBar::MIN_BUTTON));
    _windowAgent->setSystemButton(Button::Maximize, bar->Widget(TitleBar::MAX_BUTTON));
    _windowAgent->setSystemButton(Button::Close, bar->Widget(TitleBar::CLOSE_BUTTON));
#endif
}
#else
// Without the optional QWindowKit submodule, keep the native QWidget frame.
void Frameless::InstallWindowAgent() { }
void Frameless::AddIgnoreWidget(QWidget *) { }
void Frameless::SetupTitleBar(TitleBarSetupFunction) { }
void Frameless::SetupDefaultTitleBar(WindowHeader *) { }
#endif

void Frameless::SetupUI()
{
    // 创建主布局
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(_centralWidget);
}

void Frameless::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
#ifdef JX3DPS_QWK_COCOA
    // AppKit may restore the traffic lights to their native height on activation.
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && _windowAgent) {
        if (auto *buttons = _windowAgent->systemButtonArea()) {
            QTimer::singleShot(0, buttons, [this, buttons] {
                _windowAgent->setSystemButtonArea(nullptr);
                _windowAgent->setSystemButtonArea(buttons);
            });
        }
    }
#endif
}
