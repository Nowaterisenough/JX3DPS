#ifndef TFA_UI_FRAMELESS_WIDGET_H
#define TFA_UI_FRAMELESS_WIDGET_H

#include <functional>

#include <QPushButton>
#include <QWidget>

#include "../export.h"

namespace QWK {
class WidgetWindowAgent;
} // namespace QWK

class CONTROLS_PRIVATE FramelessPrivate;
class WindowHeader;

class CONTROLS_API Frameless : public QWidget
{
    Q_OBJECT

public:
    // TitleBar 设置函数类型：接收 Frameless* 和 QWK::WidgetWindowAgent*，返回创建的 titlebar widget
    using TitleBarSetupFunction = std::function<QWidget *(Frameless *, QWK::WidgetWindowAgent *)>;

    explicit Frameless(QWidget *parent = nullptr);
    ~Frameless() override = default;

    // 设置 titlebar（如果不调用，则不创建 titlebar）
    void SetupTitleBar(TitleBarSetupFunction setup_func);

    // QWK 可用时，将工作台顶栏与系统窗口控件放在同一行。
    void SetupDefaultTitleBar(WindowHeader *header);

    QWidget *ContentWidget();
    void     AddIgnoreWidget(QWidget *widget);

    // 使用原生标题栏时没有 WindowAgent，返回 nullptr。
    QWK::WidgetWindowAgent *GetWindowAgent() const { return _windowAgent; }

protected:
    void changeEvent(QEvent *event) override;

private:
    void InstallWindowAgent();
    void SetupUI();

    QWK::WidgetWindowAgent *_windowAgent   = nullptr;
    QWidget                *_centralWidget = nullptr;
    QWidget                *_titleBar      = nullptr;
};

#endif // TFA_UI_FRAMELESS_WIDGET_H
