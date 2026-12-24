#include "talent_panel.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <QApplication>
#include <QCheckBox>
#include <QFile>
#include <QGridLayout>
#include <QHideEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include "controls/choice_popup.h"
#include "controls/theme/accent_color.h"

#include "game_icons.h"

static void InitTalentData()
{
    Q_INIT_RESOURCE(desktop_data);
}

namespace desktop {
namespace {
const QJsonObject &TalentCatalog()
{
    static const auto data = [] {
        InitTalentData();
        QFile file(QStringLiteral(":/desktop/talents50.json"));
        if (!file.open(QIODevice::ReadOnly)) {
            throw std::runtime_error("Missing current talent catalog");
        }
        return QJsonDocument::fromJson(file.readAll()).object();
    }();
    return data;
}

class TalentButton final : public QToolButton
{
public:
    explicit TalentButton(QWidget *parent) : QToolButton(parent)
    {
        setFixedSize(56, 60);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
    }

    QIcon   artwork;
    QString caption;
    int     tier          = 0;
    int     selectedCount = 0;
    bool    candidate     = false;
    bool    compact       = false;

    QSize sizeHint() const override { return { 56, 60 }; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled()) {
            painter.setOpacity(0.35);
        }
        if (underMouse() || isDown()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(isDown() ? "#253e54" : "#333943"));
            painter.drawRoundedRect(rect(), 6, 6);
        }
        if (compact) {
            const int size = std::min(iconSize().width(), height());
            const int side = isDown() ? size - 2 : size;
            const QRect icon(2 + (size - side) / 2, (height() - side) / 2, side, side);
            PaintChoiceIcon(painter, icon, artwork, this, selectedCount != 0);
            painter.setPen(hasFocus() ? theme::AccentColor(this) : QColor("#d9e1eb"));
            auto textFont = painter.font();
            textFont.setPixelSize(12);
            painter.setFont(textFont);
            painter.drawText(rect().adjusted(size + 7, 0, 0, 0), Qt::AlignVCenter | Qt::TextWrapAnywhere, caption);
            return;
        }
        const QRect CIRCLE((width() - 40) / 2, 2, 40, 40);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#181c24"));
        painter.drawEllipse(CIRCLE);
        painter.save();
        QPainterPath clip;
        clip.addEllipse(QRectF(CIRCLE.adjusted(1, 1, -1, -1)));
        painter.setClipPath(clip);
        if (!candidate && (selectedCount == 0)) {
            painter.setOpacity(painter.opacity() * 0.38);
        }
        PaintGameIcon(painter, CIRCLE.adjusted(1, 1, -1, -1), artwork, !candidate && (selectedCount == 0));
        painter.restore();
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen((selectedCount != 0) ? theme::AccentColor(this) : QColor("#56565f"), (selectedCount != 0) ? 1.5 : 1));
        painter.drawEllipse(CIRCLE.adjusted(0, 0, -1, -1));
        if (hasFocus()) {
            painter.setPen(QPen(theme::AccentColor(this).lighter(115), 1));
            painter.drawEllipse(CIRCLE.adjusted(-2, -2, 1, 1));
        }
        auto font = painter.font();
        font.setPixelSize(12);
        painter.setFont(font);
        painter.setPen(QColor((selectedCount != 0) || candidate ? "#f4f5f7" : "#a3a6ad"));
        painter.drawText(QRect(0, 43, width(), 17),
                         Qt::AlignCenter,
                         painter.fontMetrics().elidedText(caption, Qt::ElideRight, width() - 2));
        if (tier != 0) {
            font.setPixelSize(10);
            painter.setFont(font);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor("#20242c"));
            const QRect BADGE(CIRCLE.left() - 7, 1, 16, 16);
            painter.drawEllipse(BADGE);
            painter.setPen(QColor("#b6c3d8"));
            painter.drawText(BADGE, Qt::AlignCenter, QString::number(tier));
        }
        if (selectedCount > 1) {
            painter.setPen(QColor("#ffb23e"));
            painter.drawText(QRect(CIRCLE.right() - 6, 0, 15, 16), Qt::AlignCenter, QString::number(selectedCount));
        }
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            click();
            event->accept();
        } else if (candidate && (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down)) {
            focusNextPrevChild(event->key() == Qt::Key_Down);
            event->accept();
        } else {
            QToolButton::keyPressEvent(event);
        }
    }
};
} // namespace

struct TalentPanel::Impl
{
    struct Slot
    {
        TalentButton *button;
        int           group;
        QString       selected;
    };

    TalentPanel       *panel;
    QStringList        defaults, supported;
    bool               supportProfile = false;
    int                specialization = -1;
    QJsonArray         groups;
    std::vector<Slot>  talentSlots;
    ChoicePopup       *popup;
    QScrollArea       *scroll;
    QWidget           *choices;
    QVBoxLayout       *choiceLayout;
    QWidget           *headerWidget;
    QGridLayout       *slotsLayout;
    int                activeTier = -1;

    Impl(TalentPanel *host, const QJsonObject &PROFILE, int index) : panel(host), supportProfile(index<0), specialization(index)
    {
        if(!supportProfile){
            auto &book=School(static_cast<Specialization>(index));
            for(auto n:book.default_talents) defaults<<Text(n);
            for(auto n:book.talents) supported<<Text(n);
        }
        groups       = PROFILE.value("groups").toArray();
        auto *layout = new QVBoxLayout(panel);
        layout->setContentsMargins(4, 4, 4, 4);
        layout->setSpacing(4);
        headerWidget = new QWidget(panel);
        headerWidget->setObjectName(QStringLiteral("talentHeader%1").arg(index));
        auto *header = new QHBoxLayout(headerWidget);
        header->setContentsMargins(0, 0, 0, 0);
        auto *title = new QLabel(QStringLiteral("50级 · 九重奇穴"), panel);
        title->setStyleSheet(QStringLiteral("font-size: 11px; color: #a3a6ad;"));
        title->setToolTip(TalentCatalog().value("title").toString() + " / " + TalentPanel::DataVersion());
        header->addWidget(title, 1);
        title->hide();
        auto *clear = new QToolButton(panel);
        clear->setObjectName(QStringLiteral("clearTalentPreview"));
        clear->setText(QStringLiteral("清空"));
        clear->setToolTip(QStringLiteral("清空新版奇穴配装"));
        QObject::connect(clear, &QToolButton::clicked, panel, [host] { host->ClearSelection(); });
        header->addWidget(clear);
        layout->addWidget(headerWidget);
        auto *grid = slotsLayout = new QGridLayout;
        grid->setSpacing(4);
        grid->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        layout->addLayout(grid);
        const auto SLOT_GROUPS = PROFILE.value("slot_groups").toArray();
        for (int index = 0; index < SLOT_GROUPS.size(); ++index) {
            auto *button = new TalentButton(panel);
            button->tier = index + 1;
            button->setObjectName(QStringLiteral("talentTier%1").arg(index + 1));
            talentSlots.push_back({ button, SLOT_GROUPS[index].toInt(), {} });
            grid->addWidget(button, index / 3, index % 3);
            QObject::connect(button, &QToolButton::clicked, panel, [this, index] { Open(index); });
        }
        popup = new ChoicePopup(panel);
        popup->setObjectName(QStringLiteral("talentPopup"));
        popup->setStyleSheet(QStringLiteral(
            "QFrame#talentPopup { background: #232327; border: 1px solid #333339; border-radius: 8px; }"
            "QScrollArea { background: transparent; border: 0; }"
            "QWidget#talentChoices { background: #232327; }"));
        auto *popup_layout = new QVBoxLayout(popup);
        popup_layout->setContentsMargins(4, 4, 4, 4);
        scroll = new QScrollArea(popup);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setFocusPolicy(Qt::NoFocus);
        choices = new QWidget(scroll);
        choices->setObjectName(QStringLiteral("talentChoices"));
        choiceLayout = new QVBoxLayout(choices);
        choiceLayout->setContentsMargins(4, 4, 4, 4);
        choiceLayout->setSpacing(4);
        choiceLayout->setAlignment(Qt::AlignTop);
        scroll->setWidget(choices);
        popup_layout->addWidget(scroll);
        popup->acceptChoice = [this] {
            auto *button = qobject_cast<QToolButton *>(QApplication::focusWidget());
            if (button && popup->isAncestorOf(button)) {
                button->click();
            }
        };
        Refresh();
    }

    QJsonArray Candidates(int index) const
    {
        return groups[talentSlots[index].group].toObject().value("choices").toArray();
    }

    bool Mixed(int index) const
    {
        return groups[talentSlots[index].group].toObject().value("kind") == QJsonValue("mixed");
    }

    QJsonObject Entry(int index, const QString &id) const
    {
        for (const auto &value : Candidates(index)) {
            const auto ENTRY = value.toObject();
            if (ENTRY.value("id").toString() == id) {
                return ENTRY;
            }
        }
        return {};
    }

    bool UsedElsewhere(int index, const QString &id) const
    {
        for (int other = 0; std::cmp_less(other, talentSlots.size()); ++other) {
            if (other != index && talentSlots[other].group == talentSlots[index].group && talentSlots[other].selected == id)
            {
                return true;
            }
        }
        return false;
    }

    void Refresh()
    {
        for (int index = 0; std::cmp_less(index, talentSlots.size()); ++index) {
            auto      &slot       = talentSlots[index];
            const auto SELECTED   = Entry(index, slot.selected);
            const auto PREVIEW    = SELECTED.isEmpty() ? Candidates(index)[0].toObject() : SELECTED;
            auto      *button     = slot.button;
            button->artwork       = GameIcon(PREVIEW.value("icon").toInt());
            button->selectedCount = slot.selected.isEmpty() ? 0 : 1;
            button->caption = slot.selected.isEmpty() ? QStringLiteral("未选择") : SELECTED.value("name").toString();
            button->setAccessibleName(QStringLiteral("第 %1 重奇穴：%2").arg(index + 1).arg(button->caption));
            button->setToolTip(button->accessibleName() + '\n' + SELECTED.value("desc").toString() +
                               (Mixed(index) ? QStringLiteral("\n混选池：12选3，不可重复") : QString{}));
            button->update();
        }
    }

    void Select(int index, const QString &id)
    {
        if (!id.isEmpty() && (Entry(index, id).isEmpty() || UsedElsewhere(index, id))) {
            return;
        }
        talentSlots[index].selected = id;
        emit panel->SelectionChanged();
        popup->hide();
        Refresh();
    }

    void Open(int index)
    {
        if (!panel->isEnabled()) {
            return;
        }
        if (popup->isVisible() && activeTier == index) {
            popup->hide();
            return;
        }
        popup->hide();
        activeTier = index;
        while (auto *item = choiceLayout->takeAt(0)) {
            if (item->widget() != nullptr) {
                delete item->widget();
            } else if (item->layout() != nullptr) {
                while (const auto *child = item->layout()->takeAt(0)) {
                    delete child->widget();
                    delete child;
                }
            }
            delete item;
        }
        auto *heading =
            new QLabel(Mixed(index) ? QStringLiteral("混选奇穴 · 12选3") : QStringLiteral("第 %1 重").arg(index + 1), choices);
        heading->setAlignment(Qt::AlignCenter);
        choiceLayout->addWidget(heading);
        auto *grid = new QGridLayout;
        grid->setSpacing(4);
        choiceLayout->addLayout(grid);
        const int COLUMNS  = Mixed(index) ? 3 : 1;
        int       position = 0;
        QWidget  *focus    = nullptr;
        for (const auto &value : Candidates(index)) {
            const auto ENTRY  = value.toObject();
            const auto ID     = ENTRY.value("id").toString();
            auto      *button = new TalentButton(choices);
            button->setFixedWidth(56);
            button->candidate     = true;
            button->artwork       = GameIcon(ENTRY.value("icon").toInt());
            button->caption       = ENTRY.value("name").toString();
            button->selectedCount = talentSlots[index].selected == ID ? 1 : 0;
            button->setObjectName(QStringLiteral("chooseTalent") + ID);
            button->setAccessibleName(button->caption);
            button->setToolTip(button->caption + '\n' + ENTRY.value("desc").toString());
            const bool active = supportProfile || supported.contains(button->caption);
            if(supportProfile && !ENTRY.value("modeled").toBool())
                button->setToolTip(button->toolTip()+tr("\n仅保存选择，当前未计入输出。"));
            button->setEnabled(active && !UsedElsewhere(index, ID));
            if (!active) {
                button->setToolTip(button->toolTip() + QStringLiteral("\n当前模拟尚未实现"));
            } else if (!button->isEnabled()) {
                button->setToolTip(button->toolTip() + QStringLiteral("\n已在其他混选槽选择"));
            }
            grid->addWidget(button, position / COLUMNS, position % COLUMNS, Qt::AlignHCenter);
            ++position;
            QObject::connect(button, &QToolButton::clicked, panel, [this, index, ID] { Select(index, ID); });
            popup->Watch(button);
            if (button->isEnabled() && ((focus == nullptr) || (button->selectedCount != 0))) {
                focus = button;
            }
        }
        auto *clear = new QToolButton(choices);
        clear->setFocusPolicy(Qt::StrongFocus);
        clear->setText(QStringLiteral("清空本重"));
        clear->setObjectName(QStringLiteral("clearTalentTier"));
        choiceLayout->addWidget(clear);
        QObject::connect(clear, &QToolButton::clicked, panel, [this, index] { Select(index, {}); });
        popup->Watch(clear);
        const auto SIZE = choiceLayout->sizeHint() + QSize(24, 20);
        popup->Open(talentSlots[index].button,
                    { std::max(Mixed(index) ? 210 : 100, SIZE.width()), SIZE.height() },
                    (focus != nullptr) ? focus : clear,
                    ChoicePopup::BELOW,
                    ChoicePopup::EXPAND);
        if (focus != nullptr) {
            scroll->ensureWidgetVisible(focus);
        }
    }
};

TalentPanel::TalentPanel(Specialization specialization, QWidget *parent) :
    QWidget(parent), d(std::make_unique<Impl>(this, Profile(specialization),static_cast<int>(specialization)))
{
}

TalentPanel::TalentPanel(const QJsonObject &profile, QWidget *parent) :
    QWidget(parent),d(std::make_unique<Impl>(this,profile,-1)) {}

TalentPanel::~TalentPanel() = default;

void TalentPanel::SetColumns(int columns)
{
    columns = std::max(1, columns);
    for (const auto &slot : d->talentSlots) {
        d->slotsLayout->removeWidget(slot.button);
    }
    d->slotsLayout->setAlignment(columns == 3 ? Qt::Alignment{} : Qt::AlignTop);
    for (int column = 0; column < std::max(columns, d->slotsLayout->columnCount()); ++column) {
        d->slotsLayout->setColumnStretch(column, column < columns ? 1 : 0);
    }
    for (int index = 0; std::cmp_less(index, d->talentSlots.size()); ++index) {
        auto *button = d->talentSlots[index].button;
        button->compact = columns == 3;
        if (button->compact) {
            button->setIconSize({MinimumLoadoutIcon, MinimumLoadoutIcon});
            button->setMinimumSize(62, MinimumLoadoutIcon);
            button->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        } else button->setFixedSize(56, 60);
        d->slotsLayout->addWidget(button, index / columns, index % columns, button->compact ? Qt::Alignment{} : Qt::AlignHCenter);
    }
    updateGeometry();
}

void TalentPanel::SetSlotIconSize(int side)
{
    for (const auto &slot : d->talentSlots) slot.button->setIconSize({side, side});
}

QWidget *TalentPanel::HeaderWidget() const
{
    return d->headerWidget;
}

QWidget *TalentPanel::TakeHeader()
{
    layout()->removeWidget(d->headerWidget);
    return d->headerWidget;
}

QJsonObject TalentPanel::Profile(Specialization spec)
{
    const auto &book = School(spec);
    auto profile = TalentCatalog().value("profiles").toObject().value(Text(book.code)).toObject();
    if (!profile.isEmpty()) return profile;

    QJsonArray groups, slotGroups;
    for (auto talent : book.talents) {
        const auto name = Text(talent);
        const QJsonObject choice{{"id", name}, {"name", name}};
        slotGroups.append(groups.size());
        groups.append(QJsonObject{{"choices", QJsonArray{choice}}});
    }
    return {{"groups", groups}, {"slot_groups", slotGroups}};
}

QJsonArray TalentPanel::DefaultSelection() const
{
    return SelectionFor(d->defaults);
}

QJsonArray TalentPanel::SelectionFor(const QStringList &names) const
{
    QJsonArray result;
    auto       remaining = names;
    for (int i = 0; i < int(d->talentSlots.size()); ++i) {
        QString selected;
        auto    choices = d->Candidates(i);
        for (const auto entry : choices) {
            const auto candidate = entry.toObject();
            const auto id        = candidate["id"].toString();
            if (!result.contains(id) && remaining.contains(candidate["name"].toString())) {
                selected = id;
                break;
            }
        }
        if (!selected.isEmpty()) {
            remaining.removeAll(d->Entry(i, selected)["name"].toString());
        }
        result.append(selected);
    }
    return result;
}

QStringList TalentPanel::SelectedNames() const
{
    QStringList names;
    for (int i = 0; i < int(d->talentSlots.size()); ++i) {
        const auto &id = d->talentSlots[i].selected;
        if (!id.isEmpty()) {
            names << d->Entry(i, id)["name"].toString();
        }
    }
    return names;
}

QStringList TalentPanel::Names(Specialization spec, const QJsonArray &selected)
{
    const auto  profile = Profile(spec);
    const auto  groups = profile.value("groups").toArray(), slotsMap = profile.value("slot_groups").toArray();
    QStringList names;
    for (int i = 0; i < selected.size() && i < slotsMap.size(); ++i) {
        for (const auto &entry : groups[slotsMap[i].toInt()].toObject().value("choices").toArray()) {
            if (entry.toObject().value("id") == selected[i]) {
                names.append(entry.toObject().value("name").toString());
            }
        }
    }
    return names;
}

QString TalentPanel::DataVersion()
{
    return TalentCatalog().value("version").toString();
}

QJsonArray TalentPanel::Selection() const
{
    QJsonArray result;
    for (const auto &slot : d->talentSlots) {
        result.append(slot.selected);
    }
    return result;
}

bool TalentPanel::HasSelection() const
{
    return std::any_of(d->talentSlots.begin(), d->talentSlots.end(), [](const auto &slot) {
        return !slot.selected.isEmpty();
    });
}

bool TalentPanel::ValidateSelection(const QJsonArray &selection, QString &error) const
{
    if (selection.size() != static_cast<int>(d->talentSlots.size())) {
        error = QStringLiteral("奇穴配装必须为 %1 重").arg(d->talentSlots.size());
        return false;
    }
    for (int index = 0; index < selection.size(); ++index) {
        if (!selection[index].isString() ||
            (!selection[index].toString().isEmpty() && d->Entry(index, selection[index].toString()).isEmpty()))
        {
            error = QStringLiteral("第 %1 重奇穴无效").arg(index + 1);
            return false;
        }
        if (selection[index].toString().isEmpty()) {
            continue;
        }
        const auto chosen = d->Entry(index, selection[index].toString()).value("name").toString();
        if (!d->supportProfile && !d->supported.contains(chosen)) {
            error = QStringLiteral("当前模拟尚未实现该奇穴：") + chosen;
            return false;
        }
        for (int previous = 0; previous < index; ++previous) {
            if (d->talentSlots[previous].group == d->talentSlots[index].group && selection[previous] == selection[index])
            {
                error = QStringLiteral("混选奇穴不能重复选择");
                return false;
            }
        }
    }
    if (!d->supportProfile) {
        const auto selected = SelectedNames();
        const std::vector<std::pair<QString, QString>> dependencies{
            {QStringLiteral("抟空"), QStringLiteral("梦悠")}, {QStringLiteral("风驰"), QStringLiteral("梦悠")},
            {QStringLiteral("日月耀临"), QStringLiteral("日月同辉")}, {QStringLiteral("双曜转辉"), QStringLiteral("日月同辉")},
            {QStringLiteral("日月齐光"), QStringLiteral("日月同辉")}, {QStringLiteral("明焰续夜"), QStringLiteral("日月同辉")},
            {QStringLiteral("崇光斩恶"), QStringLiteral("日月同辉")}, {QStringLiteral("箭穿七札"), QStringLiteral("百里追魂")},
            {QStringLiteral("辟易"), QStringLiteral("横断山河")}, {QStringLiteral("登锋"), QStringLiteral("崩血")},
            {QStringLiteral("迸甲"), QStringLiteral("阵云结晦")}, {QStringLiteral("朔荒"), QStringLiteral("阵云结晦")},
            {QStringLiteral("知微"), QStringLiteral("踏斗")}, {QStringLiteral("连极阵"), QStringLiteral("踏斗")},
            {QStringLiteral("涣衍"), QStringLiteral("裂海横天")}, {QStringLiteral("洄涛"), QStringLiteral("裂海横天")},
            {QStringLiteral("滔天"), QStringLiteral("裂海横天")}, {QStringLiteral("连珠"), QStringLiteral("聚势摧霆")},
            {QStringLiteral("众嗔"), QStringLiteral("业因")}, {QStringLiteral("一彻"), QStringLiteral("玄门")},
            {QStringLiteral("风逝"), QStringLiteral("玄门")}, {QStringLiteral("夜征"), QStringLiteral("龙驭")},
            {QStringLiteral("同尘"), QStringLiteral("浮生")}
        };
        for (const auto &[child, core] : dependencies) {
            if (selected.contains(child) && !selected.contains(core)) {
                error = QStringLiteral("奇穴依赖缺失：") + child + QStringLiteral(" 需要 ") + core;
                return false;
            }
        }
    }
    return true;
}

void TalentPanel::RestoreSelection(const QJsonArray &selection)
{
    QString error;
    if (!ValidateSelection(selection, error)) {
        throw std::invalid_argument(error.toStdString());
    }
    d->popup->hide();
    for (int index = 0; index < selection.size(); ++index) {
        d->talentSlots[index].selected = selection[index].toString();
    }
    d->Refresh();
    emit SelectionChanged();
}

void TalentPanel::ClearSelection()
{
    d->popup->hide();
    for (auto &slot : d->talentSlots) {
        slot.selected.clear();
    }
    d->Refresh();
    emit SelectionChanged();
}

void TalentPanel::hideEvent(QHideEvent *event)
{
    d->popup->hide();
    QWidget::hideEvent(event);
}

void TalentPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::EnabledChange && !isEnabled()) {
        d->popup->hide();
    }
    QWidget::changeEvent(event);
}
} // namespace desktop
