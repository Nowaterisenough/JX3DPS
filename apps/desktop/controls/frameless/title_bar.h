#ifndef TFA_UI_WINDOW_BAR_H
#define TFA_UI_WINDOW_BAR_H

#include <QFrame>
#include <QHBoxLayout>

#include "../export.h"

class QMenu;
class QToolButton;

class CONTROLS_PRIVATE TitleBarPrivate;

// Equal side columns keep the middle widget centered on the window even
// when one side contains more controls. Also works without a window agent.
class WindowHeader final : public QFrame
{
public:
    explicit WindowHeader(QWidget *parent = nullptr) : QFrame(parent)
    {
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(0);
        row->addWidget(left->parentWidget(), 1);
        row->addLayout(center);
        row->addWidget(right->parentWidget(), 1);
    }

    QHBoxLayout *const left   = Side();
    QHBoxLayout *const center = new QHBoxLayout;
    QHBoxLayout *const right  = Side();

private:
    QHBoxLayout *Side()
    {
        auto *layout = new QHBoxLayout(new QWidget(this));
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        return layout;
    }
};

class CONTROLS_API TitleBar : public QFrame
{
    Q_OBJECT

public:
    enum WidgetType
    {
        TITLE,
        ICON,
        MIN_BUTTON,
        MAX_BUTTON,
        CLOSE_BUTTON,
        MENU_BAR,
        TOOL_BAR,
        SPACER_ITEM,
        CUSTOM,
        SYSTEM_BUTTONS,
    };

    explicit TitleBar(QWidget *parent = nullptr);
    ~TitleBar() override;

    void     AddWidget(int id, QWidget *widget, int stretch = 0, Qt::Alignment alignment = Qt::AlignLeft);
    void     AddWidget(int id, QWidget *widget, QBoxLayout *row);
    QWidget *TakeWidget(int id);
    QWidget *Widget(int id) const;

    void SetMenu(int id, QMenu *menu);
    void SetToolButton(int id, QToolButton *button);

    void     SetHostWidget(QWidget *w);
    QWidget *HostWidget() const;

    bool TitleFollowWindow() const;
    void SetTitleFollowWindow(bool value);

    bool IconFollowWindow() const;
    void SetIconFollowWindow(bool value);

    void UpdateLayout(const std::vector<int> &ids);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    Q_DECLARE_PRIVATE(TitleBar)
    QScopedPointer<TitleBarPrivate> d_ptr;
};

#endif // TFA_UI_WINDOW_BAR_H
