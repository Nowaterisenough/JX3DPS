#include "equipment_panel.h"

#include <algorithm>
#include <memory>
#include <utility>

#include <QButtonGroup>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QNetworkReply>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTextBrowser>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include "../choice_popup.h"
#include "../icon_atlas.h"
#include "../theme/text_combo_box.h"

#include "equipment_detail_card.h"

struct EquipmentPanel::Impl
{
    QNetworkAccessManager           network;
    QComboBox                      *level = nullptr;
    QList<QPushButton *>            filters;
    QLabel                         *previewTitle = nullptr;
    QListWidget                    *catalog         = nullptr;
    QListWidget                    *effects         = nullptr;
    QListWidget                    *skills          = nullptr;
    QListWidget                    *talents         = nullptr;
    QListWidget                    *recipes         = nullptr;
    QLabel                         *setSummary      = nullptr;
    QLabel                         *sourceLabel     = nullptr;
    QLabel                         *equippedCount   = nullptr;
    QToolButton                    *effectsToggle   = nullptr;
    QWidget                        *effectsContent  = nullptr;
    desktop::ChoicePopup           *detailsPopup    = nullptr;
    QDialog                        *referenceDialog = nullptr;
    QLabel                         *selectedLabel   = nullptr;
    QToolButton                    *viewDetails     = nullptr;
    QLabel                         *pickerTitle     = nullptr;
    QLabel                         *emptyResults    = nullptr;
    QLineEdit                      *search          = nullptr;
    QPushButton                    *clear           = nullptr;
    desktop::EquipmentDetailCard   *details         = nullptr;
    desktop::EquipmentDetailCard   *preview         = nullptr;
    QString                         activeSlot;
    QHash<QString, QToolButton *>   slotButtons;
    QHash<QString, QJsonObject>     loadout;
    bool                            readOnly = false;
    QHash<QString, QPixmap>         iconCache;
    QHash<QNetworkReply *, QString> replies;
    struct Candidate
    {
        QJsonObject item;
        QStringList tags;
        QString searchText;
    };
    QHash<QString, QList<Candidate>> bySlot;
    QJsonObject pendingReference;
};

namespace {

const QStringList kSlots = {
    QStringLiteral("帽子"),  QStringLiteral("上衣"),  QStringLiteral("腰带"), QStringLiteral("护腕"),
    QStringLiteral("下装"),  QStringLiteral("鞋子"),  QStringLiteral("项链"), QStringLiteral("腰坠"),
    QStringLiteral("戒指1"), QStringLiteral("戒指2"), QStringLiteral("武器"), QStringLiteral("特殊")
};

QString QualityColor(int quality)
{
    return desktop::EquipmentDetailCard::QualityColor(quality);
}

QPixmap PlaceholderIcon(int iconId)
{
    QPixmap pixmap(52, 52);
    pixmap.fill(QColor(48, 53, 62));
    QPainter painter(&pixmap);
    painter.setPen(QColor(160, 170, 185));
    painter.drawRect(1, 1, 50, 50);
    painter.drawText(pixmap.rect(), Qt::AlignCenter, (iconId != 0) ? QStringLiteral("装备") : QStringLiteral("空"));
    return pixmap;
}

QPixmap EmptySlotIcon(const QString &slot)
{
    // The two rings have independent state but share the same artwork.
    static const QHash<QString, QString> icons{
        { "帽子", "hat" }, { "上衣", "jacket" }, { "腰带", "belt" }, { "护腕", "wrist" },
        { "下装", "bottoms" }, { "鞋子", "shoes" }, { "项链", "necklace" }, { "腰坠", "pendant" },
        { "戒指1", "ring" }, { "戒指2", "ring" }, { "武器", "weapon" }, { "特殊", "ranged" }
    };
    return QPixmap(QStringLiteral(":/desktop/equipment/slot_%1.png").arg(icons.value(slot)));
}

QStringList SocketLabels(const QJsonValue &value)
{
    QStringList labels;
    if (value.isString() && !value.toString().isEmpty()) {
        labels << value.toString();
    }
    for (const auto &entry : value.toArray()) {
        const QString LABEL = entry.isObject() ? entry.toObject().value("label").toString() : entry.toString();
        if (!LABEL.isEmpty()) {
            labels << LABEL;
        }
    }
    return labels;
}

QString SlotLabel(const QString &slot)
{
    return slot == QStringLiteral("特殊") ? QStringLiteral("暗器") : slot;
}

QStringList AttributeTags(const QJsonObject &item)
{
    QStringList tags;
    for (const auto &v : item.value("attributes").toArray()) {
        const auto type = v.toObject().value("type").toString();
        if (type.contains("CriticalStrike")) tags << QStringLiteral("会心");
        else if (type.contains("CriticalDamagePower")) tags << QStringLiteral("会效");
        else if (type.contains("Overcome")) tags << QStringLiteral("破防");
        else if (type.contains("Strain")) tags << QStringLiteral("无双");
        else if (type.contains("Haste")) tags << QStringLiteral("加速");
        else if (!v.toObject().value("event").toString().isEmpty()) tags << QStringLiteral("特效");
    }
    if (!item.value("set").toObject().isEmpty()) tags << QStringLiteral("套装");
    if (item.value("school") == QStringLiteral("精简")) tags << QStringLiteral("精简");
    if (!desktop::equipment::ActiveSkill(item).isEmpty()) tags << QStringLiteral("特效");
    if (item.value("legendary").toBool()) tags.prepend(QStringLiteral("橙武"));
    tags.removeDuplicates();
    return tags;
}

constexpr int IconRole = Qt::UserRole + 1;
constexpr int TagsRole = Qt::UserRole + 2;
constexpr int EquippedRole = Qt::UserRole + 3;

void DrawItem(QPainter &p, const QRect &rect, const QWidget *owner, const QIcon &icon,
              const QString &title, const QString &subtitle, int quality, bool selected, bool hovered, bool focused)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const auto accent = desktop::theme::AccentColor(owner);
    const QRect row = rect.adjusted(1, 1, -1, -1);
    p.setPen(focused ? QPen(accent, 1) : Qt::NoPen);
    p.setBrush(selected ? desktop::theme::Blend(QColor(desktop::theme::Surface), accent, .22)
                        : QColor(hovered ? "#33333a" : "#232327"));
    p.drawRoundedRect(row, 6, 6);
    const QRect art(row.x() + 7, row.center().y() - 16, 34, 34);
    p.setPen(QPen(quality ? QColor(QualityColor(quality)) : QColor("#525765"), 1));
    p.setBrush(QColor("#1b202a"));
    p.drawRoundedRect(art, 4, 4);
    icon.paint(&p, art.adjusted(1, 1, -1, -1));
    const int left = art.right() + 10;
    const int width = row.right() - left - 5;
    auto font = owner->font();
    font.setPixelSize(13);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    p.setPen(selected ? accent : QColor(desktop::theme::Text));
    p.drawText(QRect(left, row.center().y() - 18, width, 19), Qt::AlignLeft | Qt::AlignVCenter,
               p.fontMetrics().elidedText(title, Qt::ElideRight, width));
    font.setPixelSize(11);
    font.setWeight(QFont::Normal);
    p.setFont(font);
    p.setPen(QColor("#b1b2bd"));
    p.drawText(QRect(left, row.center().y() + 1, width, 17), Qt::AlignLeft | Qt::AlignVCenter,
               p.fontMetrics().elidedText(subtitle, Qt::ElideRight, width));
    p.restore();
}

class SlotButton final : public QToolButton
{
public:
    using QToolButton::QToolButton;
    QString summary;
    int quality = 0;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setOpacity(isEnabled() ? 1. : .55);
        DrawItem(painter, rect(), this, icon(), text(), summary, quality, isChecked(), underMouse(), hasFocus());
    }
};

class CandidateDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return { 170, 53 }; }
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto item = index.data(Qt::UserRole).toJsonObject();
        const auto title = (index.data(EquippedRole).toBool() ? QStringLiteral("✓ ") : QString{}) + index.data().toString();
        const auto summary = QStringLiteral("%1 品 · %2").arg(item.value("level").toInt()).arg(index.data(TagsRole).toString());
        DrawItem(*painter, option.rect, option.widget, qvariant_cast<QIcon>(index.data(Qt::DecorationRole)), title, summary,
                 item.value("quality").toInt(), option.state.testFlag(QStyle::State_Selected),
                 option.state.testFlag(QStyle::State_MouseOver), option.state.testFlag(QStyle::State_HasFocus));
    }
};

} // namespace

EquipmentPanel::EquipmentPanel(QWidget *parent) : QWidget(parent), d(std::make_unique<Impl>())
{
    setObjectName(QStringLiteral("equipmentPanel"));
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    BuildUi();
    connect(&d->network, &QNetworkAccessManager::finished, this, &EquipmentPanel::IconDownloaded);
}

EquipmentPanel::~EquipmentPanel() = default;

void EquipmentPanel::hideEvent(QHideEvent *event)
{
    d->detailsPopup->hide();
    d->referenceDialog->hide();
    QWidget::hideEvent(event);
}

void EquipmentPanel::BuildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(6);

    auto *title_row = new QHBoxLayout();
    auto *heading = new QLabel(tr("配装总览"), this);
    heading->setProperty("cardTitle", true);
    title_row->addWidget(heading);
    auto *title = new QLabel(this);
    title->setObjectName("equipmentSchool");
    title->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: 600; color: #c4d9d2;"));
    d->equippedCount = new QLabel(QStringLiteral("0 / 12"), this);
    d->equippedCount->setObjectName(QStringLiteral("equippedCount"));
    d->equippedCount->setStyleSheet(QStringLiteral("color: #84979e; font-size: 11px;"));
    d->sourceLabel = new QLabel(this);
    d->sourceLabel->setStyleSheet(QStringLiteral("font-size: 10px; color: #8d99a8;"));
    title_row->addWidget(title);
    title_row->addWidget(d->equippedCount);
    title_row->addStretch();
    title_row->addWidget(d->sourceLabel);
    auto *references = new QToolButton(this);
    references->setObjectName(QStringLiteral("equipmentReferences"));
    references->setText(QStringLiteral("资料"));
    references->setAutoRaise(true);
    references->setToolTip(QStringLiteral("查看太虚剑意的技能、奇穴与秘籍资料"));
    title_row->addWidget(references);
    root->addLayout(title_row);

    d->referenceDialog = new QDialog(this);
    d->referenceDialog->setObjectName(QStringLiteral("equipmentReferenceDialog"));
    d->referenceDialog->setWindowTitle(QStringLiteral("太虚剑意 · 魔盒资料"));
    d->referenceDialog->resize(640, 640);
    auto *reference_layout = new QVBoxLayout(d->referenceDialog);
    auto *tabs             = new QTabWidget(d->referenceDialog);
    reference_layout->addWidget(tabs);
    connect(references, &QToolButton::clicked, this, [this] {
        PopulateReferences();
        d->referenceDialog->show();
        d->referenceDialog->raise();
        d->referenceDialog->activateWindow();
    });
    auto *columns = new QHBoxLayout;
    columns->setSpacing(12);
    root->addLayout(columns, 1);
    auto *rail = new QScrollArea(this);
    rail->setObjectName("equipmentSlotsScroll");
    rail->setWidgetResizable(true);
    rail->setFrameShape(QFrame::NoFrame);
    rail->setFixedWidth(196);
    rail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *slotList = new QWidget;
    slotList->setObjectName("equipmentSlots");
    auto *rows = new QVBoxLayout(slotList);
    rows->setContentsMargins(0, 0, 5, 0);
    rows->setSpacing(2);
    auto *slotSelection = new QButtonGroup(this);
    // Keep existing slot IDs and saved loadouts. The UI follows the armour, jewellery, ranged, weapon order.
    for (int i : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 10}) {
        const auto &slot = kSlots.at(i);
        auto *button = new SlotButton(slotList);
        button->setObjectName(QStringLiteral("equipmentSlot%1").arg(i));
        button->setProperty("equipmentSlot", slot);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(44);
        button->setMaximumHeight(60);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        slotSelection->addButton(button);
        rows->addWidget(button, 1);
        d->slotButtons.insert(slot, button);
        UpdateSlotButton(slot);
        connect(button, &QToolButton::clicked, this, [this, slot] { OpenSlot(slot); });
    }
    rail->setWidget(slotList);
    columns->addWidget(rail);

    auto *workspace = new QVBoxLayout;
    workspace->setSpacing(10);
    columns->addLayout(workspace, 1);
    auto *current = new QHBoxLayout;
    d->selectedLabel = new QLabel(tr("未装备"), this);
    d->selectedLabel->setObjectName("selectedEquipment");
    d->selectedLabel->setTextFormat(Qt::PlainText);
    d->selectedLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    d->selectedLabel->setProperty("cardTitle", true);
    current->addWidget(d->selectedLabel, 1);
    d->viewDetails = new QToolButton(this);
    d->viewDetails->setObjectName("viewEquipmentDetails");
    d->viewDetails->setText(tr("已选详情"));
    d->viewDetails->setEnabled(false);
    current->addWidget(d->viewDetails);
    d->clear = new QPushButton(tr("卸下"), this);
    d->clear->setObjectName("clearEquipment");
    d->clear->setAutoDefault(false);
    d->clear->setEnabled(false);
    current->addWidget(d->clear);
    workspace->addLayout(current);
    connect(d->clear, &QPushButton::clicked, this, [this] { SetSlotItem(d->activeSlot, {}); });

    auto *searchRow = new QHBoxLayout;
    d->search = new QLineEdit(this);
    d->search->setObjectName("equipmentSearch");
    d->search->setPlaceholderText(tr("搜索装备名称、品级或属性"));
    d->search->setAccessibleName(tr("搜索候选装备"));
    d->search->setClearButtonEnabled(true);
    d->level = new desktop::TextComboBox(this);
    d->level->setObjectName("equipmentLevel");
    d->level->setAccessibleName(tr("筛选装备品级"));
    d->level->setMinimumWidth(116);
    searchRow->addWidget(d->search, 1);
    searchRow->addWidget(d->level);
    workspace->addLayout(searchRow);
    auto *tags = new QHBoxLayout;
    tags->setSpacing(5);
    for (const auto &name : {tr("会心"), tr("会效"), tr("破防"), tr("无双"), tr("加速"), tr("套装"), tr("精简")}) {
        auto *button = new QPushButton(name, this);
        button->setObjectName("equipmentFilter/" + name);
        button->setAutoDefault(false);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setToolTip(tr("筛选含“%1”的装备，所选条件需同时满足").arg(name));
        tags->addWidget(button, 1);
        d->filters.push_back(button);
        connect(button, &QPushButton::toggled, this, &EquipmentPanel::FilterCandidates);
    }
    auto *reset = new QToolButton(this);
    reset->setObjectName("resetEquipmentFilters");
    reset->setText(tr("重置"));
    reset->setToolTip(tr("清空所有筛选，保留已选装备"));
    tags->addWidget(reset);
    workspace->addLayout(tags);
    connect(reset, &QToolButton::clicked, this, &EquipmentPanel::ResetFilters);
    connect(d->search, &QLineEdit::textChanged, this, &EquipmentPanel::FilterCandidates);
    connect(d->level, &QComboBox::currentIndexChanged, this, &EquipmentPanel::FilterCandidates);

    auto *content = new QHBoxLayout;
    content->setSpacing(12);
    workspace->addLayout(content, 1);
    auto *detailColumn = new QVBoxLayout;
    auto *listColumn = new QVBoxLayout;
    content->addLayout(detailColumn, 11);
    content->addLayout(listColumn, 10);
    d->previewTitle = new QLabel(tr("候选详情"), this);
    d->previewTitle->setProperty("muted", true);
    detailColumn->addWidget(d->previewTitle);
    d->preview = new desktop::EquipmentDetailCard(this, true);
    d->preview->setObjectName("equipmentCandidateDetails");
    d->preview->setMinimumSize(0, 0);
    d->preview->icon = [this](int id) { return RequestIcon(id).pixmap(24, 24); };
    detailColumn->addWidget(d->preview, 1);
    d->pickerTitle = new QLabel(this);
    d->pickerTitle->setObjectName("equipmentChoiceCount");
    d->pickerTitle->setProperty("muted", true);
    listColumn->addWidget(d->pickerTitle);
    d->catalog = new QListWidget(this);
    d->catalog->setObjectName("equipmentChoices");
    d->catalog->setAccessibleName(tr("候选装备"));
    d->catalog->setIconSize({36, 36});
    d->catalog->setItemDelegate(new CandidateDelegate(d->catalog));
    d->catalog->setMouseTracking(true);
    d->catalog->setUniformItemSizes(true);
    d->catalog->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    d->catalog->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    d->catalog->setMinimumSize(0, 0);
    d->catalog->setCursor(Qt::PointingHandCursor);
    listColumn->addWidget(d->catalog, 1);
    d->emptyResults = new QLabel(tr("没有匹配的装备\n请调整筛选条件或点击重置"), this);
    d->emptyResults->setAlignment(Qt::AlignCenter);
    d->emptyResults->setProperty("muted", true);
    listColumn->addWidget(d->emptyResults, 1);
    d->emptyResults->hide();
    connect(d->catalog, &QListWidget::itemClicked, this, &EquipmentPanel::EquipCandidate);
    connect(d->catalog, &QListWidget::currentItemChanged, this, &EquipmentPanel::PreviewCandidate);
    connect(d->catalog, &QListWidget::itemEntered, this, [this](QListWidgetItem *item) {
        d->catalog->setCurrentItem(item);
    });
    connect(d->catalog, &QListWidget::itemActivated, this, &EquipmentPanel::EquipCandidate);
    connect(d->search, &QLineEdit::returnPressed, this, [this] { EquipCandidate(d->catalog->currentItem()); });
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto *accept = new QShortcut(QKeySequence(key), d->catalog);
        accept->setContext(Qt::WidgetShortcut);
        connect(accept, &QShortcut::activated, this, [this] { EquipCandidate(d->catalog->currentItem()); });
    }
    auto *hint = new QLabel(tr("单击选择 · 方向键预览 · 回车确认"), this);
    hint->setProperty("muted", true);
    listColumn->addWidget(hint);

    d->detailsPopup = new desktop::ChoicePopup(this);
    d->detailsPopup->setObjectName("equipmentDetailsPopup");
    auto *detailsLayout = new QVBoxLayout(d->detailsPopup);
    detailsLayout->setContentsMargins(1, 1, 1, 1);
    d->details = new desktop::EquipmentDetailCard(d->detailsPopup);
    d->details->icon = d->preview->icon;
    d->details->enhance = d->preview->enhance = [this](const QJsonObject &item) {
        SetSlotItem(d->activeSlot, item);
    };
    d->details->setObjectName("equipmentDetails");
    detailsLayout->addWidget(d->details);
    d->detailsPopup->Watch(d->details);
    connect(d->viewDetails, &QToolButton::clicked, this, [this] {
        d->detailsPopup->Open(d->viewDetails, { 750, 900 }, d->details, desktop::ChoicePopup::BESIDE);
    });

    d->effectsToggle = new QToolButton(this);
    d->effectsToggle->setObjectName(QStringLiteral("equipmentEffectsToggle"));
    d->effectsToggle->setCheckable(true);
    d->effectsToggle->setAutoRaise(true);
    d->effectsToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    d->effectsToggle->setArrowType(Qt::RightArrow);
    detailColumn->addWidget(d->effectsToggle);
    d->effectsContent   = new QWidget(this);
    auto *effect_layout = new QVBoxLayout(d->effectsContent);
    effect_layout->setContentsMargins(0, 0, 0, 0);
    effect_layout->setSpacing(4);
    detailColumn->addWidget(d->effectsContent);
    d->effectsContent->hide();
    connect(d->effectsToggle, &QToolButton::toggled, this, [this](bool expanded) {
        d->effectsToggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        d->effectsContent->setVisible(expanded);
    });
    d->setSummary = new QLabel(QStringLiteral("尚未装备套装"), this);
    d->setSummary->setWordWrap(true);
    d->setSummary->setStyleSheet(QStringLiteral("color: #9ca8b8; font-size: 11px;"));
    effect_layout->addWidget(d->setSummary);
    d->effects = new QListWidget(this);
    d->effects->setViewMode(QListView::IconMode);
    d->effects->setIconSize(QSize(36, 36));
    d->effects->setObjectName(QStringLiteral("equipmentEffects"));
    d->effects->setGridSize(QSize(76, 58));
    d->effects->setResizeMode(QListView::Adjust);
    d->effects->setMovement(QListView::Static);
    d->effects->setMaximumHeight(68);
    d->effects->setStyleSheet(QStringLiteral("QListWidget { background: #1a2029; border: 1px solid #303a49; }"
                                             "QListWidget::item { color: #cbd5e1; padding: 1px; }"));
    effect_layout->addWidget(d->effects);
    d->sourceLabel->setToolTip(QStringLiteral("装备选择用于预览；模拟属性以「属性」页为准。"));

    const auto CREATE_ICON_LIST = [tabs](const QString &title) {
        auto *list = new QListWidget(tabs);
        list->setViewMode(QListView::IconMode);
        list->setIconSize(QSize(48, 48));
        list->setGridSize(QSize(112, 82));
        list->setResizeMode(QListView::Adjust);
        list->setMovement(QListView::Static);
        list->setSpacing(2);
        list->setStyleSheet(QStringLiteral("QListWidget { background: #1a2029; border: 1px solid #303a49; }"
                                           "QListWidget::item { color: #cbd5e1; padding: 2px; }"
                                           "QListWidget::item:selected { background: #3b4657; }"));
        tabs->addTab(list, title);
        return list;
    };
    d->skills  = CREATE_ICON_LIST(QStringLiteral("技能"));
    d->talents = CREATE_ICON_LIST(QStringLiteral("奇穴"));
    d->recipes = CREATE_ICON_LIST(QStringLiteral("秘籍"));
}

namespace {
struct EquipmentCatalog
{
    QJsonArray all;
    QHash<QString, QJsonObject> byId;

    EquipmentCatalog()
    {
        QFile file(":/desktop/equipment50.z");
        if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error("missing 50-level equipment");
        all = QJsonDocument::fromJson(qUncompress(file.readAll())).array();
        for (const auto &value : all) {
            const auto item = value.toObject();
            byId.insert(item.value("id").toString(), item);
        }
    }
};

const EquipmentCatalog &Catalog()
{
    static const EquipmentCatalog catalog;
    return catalog;
}

bool Eligible(const QJsonObject &item, const QString &faction, const QString &major, const QString &kind)
{
    const auto school = item.value("school").toString();
    const auto stat = item.value("kind").toString();
    return (school == faction || school == "精简" || school == "通用") && (stat == major || stat == kind);
}
} // namespace

QJsonObject EquipmentPanel::Selection(const QJsonObject &items)
{
    QJsonObject result;
    for (auto it = items.begin(); it != items.end(); ++it) {
        const auto item = it.value().toObject();
        QJsonObject selected{{"id", item.value("id")}, {"refine_level", item.value("refine_level")},
                             {"stone_levels", item.value("stone_levels")}};
        if (item.contains("attached_enchant")) selected.insert("attached_enchant", item.value("attached_enchant"));
        result.insert(it.key(), selected);
    }
    return result;
}

bool EquipmentPanel::ResolveSelection(const QJsonObject &selection, const QString &faction, const QString &major,
                                      const QString &kind, QJsonObject &items, QString &error)
{
    // Save only IDs and upgrades. Never trust stats or item descriptions supplied by an imported profile.
    QJsonObject resolved;
    for (auto it = selection.begin(); it != selection.end(); ++it) {
        const auto slot = it.key();
        const auto spec = it.value().toObject();
        auto item = Catalog().byId.value(spec.value("id").toString());
        const auto level = spec.value("refine_level").toInt(-1);
        const auto stones = spec.value("stone_levels").toArray();
        const auto enchant = spec.value("attached_enchant");
        if (!enchant.isUndefined()) {
            if (!desktop::equipment::Enchants(slot).contains(enchant.toString())) {
                error = tr("%1的大附魔与部位不匹配。").arg(SlotLabel(slot));
                return false;
            }
            item.insert("attached_enchant", enchant);
        }
        if (!kSlots.contains(slot) || item.isEmpty() || !Eligible(item, faction, major, kind) ||
            SlotForItem(item) != (slot == "戒指2" ? QStringLiteral("戒指1") : slot) || spec.size() != (enchant.isUndefined() ? 3 : 4) ||
            level < 0 || level > item.value("max_refine").toInt() || !spec.value("stone_levels").isArray() ||
            stones.size() != item.value("diamonds").toArray().size() ||
            std::any_of(stones.cbegin(), stones.cend(), [](const QJsonValue &stone) {
                return stone.toInt(-1) < 0 || stone.toInt() > desktop::equipment::MaxStoneLevel;
            })) {
            error = tr("%1的装备、精炼等级或五行石与当前心法不符。").arg(SlotLabel(slot));
            return false;
        }
        item.insert("refine_level", level);
        item.insert("stone_levels", stones);
        resolved.insert(slot, item);
    }
    items = resolved;
    return true;
}

void EquipmentPanel::SetReadOnly(bool readOnly)
{
    d->readOnly = readOnly;
    d->clear->setEnabled(!readOnly && d->loadout.contains(d->activeSlot));
    for (auto *card : {d->details, d->preview}) {
        card->setTextInteractionFlags(readOnly ? Qt::TextSelectableByMouse : Qt::TextBrowserInteraction);
    }
    PreviewCandidate(d->catalog->currentItem());
}

void EquipmentPanel::SetSeasonSchool(const QString &name, const QString &faction, const QString &major, const QString &kind,
                                     const QJsonObject &reference, const QJsonObject &items)
{
    const bool changed = property("seasonSchool").toString() != name;
    if (!changed && Loadout().value("items") == items) return;
    d->detailsPopup->hide();
    if (changed) {
        setProperty("seasonSchool", name);
        QJsonArray candidates;
        for (const auto &value : Catalog().all) {
            if (Eligible(value.toObject(), faction, major, kind)) candidates.append(value);
        }
        IndexCatalog(candidates);
        d->sourceLabel->setText(tr("苍生铸世 · %1 件候选").arg(candidates.size()));
        d->pendingReference = reference;
        if (d->referenceDialog->isVisible()) PopulateReferences();
    }
    d->loadout.clear();
    for (auto it = items.begin(); it != items.end(); ++it) d->loadout.insert(it.key(), it.value().toObject());
    for (const auto &slot : kSlots) {
        UpdateSlotButton(slot);
    }
    UpdateEffects();
    findChild<QLabel *>("equipmentSchool")->setText(name);
    d->referenceDialog->setWindowTitle(name + " · 技能资料");
    findChild<QToolButton *>("equipmentReferences")->setToolTip(name + " · 技能、奇穴与秘籍");
    OpenSlot(d->activeSlot.isEmpty() ? kSlots.first() : d->activeSlot);
}
QString EquipmentPanel::SlotForItem(const QJsonObject &item)
{
    QString type = item.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("戒指")) {
        return QStringLiteral("戒指1");
    }
    if (type == QStringLiteral("腰坠") || type == QStringLiteral("项链")) {
        return type;
    }
    if (type == QStringLiteral("投掷")) {
        return QStringLiteral("特殊");
    }
    if (type.contains(QStringLiteral("短兵")) || type == QStringLiteral("武器")) {
        return QStringLiteral("武器");
    }
    if (!type.isEmpty()) {
        return type;
    }
    const QString NAME = item.value(QStringLiteral("name")).toString();
    if (NAME.contains(QStringLiteral("腰坠"))) {
        return QStringLiteral("腰坠");
    }
    if (NAME.contains(QStringLiteral("链"))) {
        return QStringLiteral("项链");
    }
    if (NAME.contains(QStringLiteral("戒"))) {
        return QStringLiteral("戒指1");
    }
    return QStringLiteral("特殊");
}

QString EquipmentPanel::IconUrl(int icon_id)
{
    return QStringLiteral("https://icon.jx3box.com/icon/%1.png").arg(icon_id);
}

void EquipmentPanel::IndexCatalog(const QJsonArray &items)
{
    // Index the school once. Filtering shouldn't build and parse a rich tooltip for every item on every key.
    d->bySlot.clear();
    for (const auto &value : items) {
        const auto item = value.toObject();
        const auto tags = AttributeTags(item);
        QStringList words = tags;
        for (const auto *key : {"name", "school", "kind", "type", "magic_type"})
            words << item.value(key).toString();
        words << QString::number(item.value("level").toInt()) << item.value("set").toObject().value("name").toString();
        words << SocketLabels(item.value("diamonds"));
        words << desktop::equipment::ActiveSkill(item);
        const auto swords = item.value("swords").toObject();
        if (!swords.isEmpty()) {
            words << QStringLiteral("轻剑 重剑") << swords["light"].toObject()["name"].toString()
                  << swords["heavy"].toObject()["name"].toString();
        }
        for (const auto &attribute : item.value("attributes").toArray())
            words << desktop::EquipmentDetailCard::PlainDescription(attribute.toObject().value("label").toString());
        d->bySlot[SlotForItem(item)].append({item, tags, words.join(' ')});
    }
}

void EquipmentPanel::PopulateReferences()
{
    // Defer skill and talent icons until the reference window is opened.
    if (d->pendingReference.isEmpty()) return;
    const auto snapshot = std::exchange(d->pendingReference, QJsonObject{});
    d->skills->clear();
    d->talents->clear();
    d->recipes->clear();
    const auto SKILL   = snapshot.value(QStringLiteral("skill")).toObject();
    const auto REMARKS = SKILL.value(QStringLiteral("remarks")).toArray();
    for (const auto &remark_value : REMARKS) {
        const auto REMARK = remark_value.toObject();
        for (const auto &skill_value : REMARK.value(QStringLiteral("forceSkills")).toArray()) {
            const auto ITEM = skill_value.toObject();
            AddIconItem(d->skills,
                        ITEM.value(QStringLiteral("skillName")).toString(),
                        ITEM.value(QStringLiteral("desc")).toString(),
                        ITEM.value(QStringLiteral("icon"))
                            .toObject()
                            .value(QStringLiteral("FileName"))
                            .toString()
                            .split('/')
                            .last()
                            .remove(".png")
                            .toInt());
        }
    }
    const auto talent = snapshot.value(QStringLiteral("talent")).toObject();
    for (const auto &level_value : talent.value(QStringLiteral("kungfuLevel")).toArray()) {
        for (const auto &talent_value : level_value.toObject().value(QStringLiteral("kungfuSkills")).toArray()) {
            const auto ITEM = talent_value.toObject();
            AddIconItem(d->talents,
                        QStringLiteral("%1\n第%2层")
                            .arg(ITEM.value(QStringLiteral("name")).toString())
                            .arg(ITEM.value(QStringLiteral("level")).toInt()),
                        ITEM.value(QStringLiteral("desc")).toString(),
                        ITEM.value(QStringLiteral("icon"))
                            .toObject()
                            .value(QStringLiteral("FileName"))
                            .toString()
                            .split('/')
                            .last()
                            .remove(".png")
                            .toInt());
        }
    }
    for (const auto &recipe_value : snapshot.value(QStringLiteral("recipe_catalog")).toArray()) {
        const auto ITEM = recipe_value.toObject();
        AddIconItem(d->recipes,
                    ITEM.value(QStringLiteral("name")).toString(),
                    ITEM.value(QStringLiteral("description")).toString(),
                    ITEM.value(QStringLiteral("icon_id")).toInt());
    }
}

void EquipmentPanel::EquipCandidate(QListWidgetItem *item)
{
    if (item) {
        SetSlotItem(d->activeSlot, desktop::equipment::Candidate(item->data(Qt::UserRole).toJsonObject(), d->loadout.value(d->activeSlot)));
    }
}

void EquipmentPanel::SetSlotItem(const QString &slot, const QJsonObject &item)
{
    if (d->readOnly || !d->slotButtons.contains(slot) || d->loadout.value(slot) == item) return;
    if (item.isEmpty()) d->loadout.remove(slot);
    else d->loadout.insert(slot, item);
    UpdateSlotButton(slot);
    UpdateEffects();
    for (int i = 0; i < d->catalog->count(); ++i) {
        auto *entry = d->catalog->item(i);
        const bool equipped = entry->data(Qt::UserRole).toJsonObject().value("id") == item.value("id");
        if (entry->data(EquippedRole).toBool() != equipped) entry->setData(EquippedRole, equipped);
    }
    PreviewCandidate(d->catalog->currentItem());
    emit LoadoutChanged(Loadout());
}

void EquipmentPanel::UpdateSlotButton(const QString &slot)
{
    auto *button = static_cast<SlotButton *>(d->slotButtons.value(slot));
    const auto item = d->loadout.value(slot);
    const auto name = item.value("name").toString();
    const auto label = SlotLabel(slot);
    button->summary = item.isEmpty() ? tr("未装备") : name;
    button->quality = item.value("quality").toInt();
    button->setText(item.isEmpty() ? label : tr("%1   %2 品").arg(label).arg(item.value("level").toInt()));
    const int refine = item.value("refine_level").toInt();
    const auto stones = item.value("stone_levels").toArray();
    const auto filled = std::count_if(stones.cbegin(), stones.cend(), [](const QJsonValue &v) { return v.toInt() > 0; });
    QStringList upgrades;
    if (refine) upgrades << tr("精炼 %1").arg(refine);
    if (filled) upgrades << tr("镶嵌 %1/%2").arg(filled).arg(stones.size());
    const auto status = upgrades.isEmpty() ? QString() : "  ·  " + upgrades.join("  ·  ");
    button->setAccessibleName(label + " · " + button->summary + status);
    button->setIcon(item.isEmpty() ? QIcon(EmptySlotIcon(slot)) : RequestIcon(item.value("icon_id").toInt(), slot));
    if (d->activeSlot == slot) {
        d->selectedLabel->setText(label + "  ·  " + button->summary + status);
        d->selectedLabel->setToolTip(d->selectedLabel->text());
        d->viewDetails->setEnabled(!item.isEmpty());
        d->clear->setEnabled(!d->readOnly && !item.isEmpty());
        d->details->SetItem(item, Loadout().value("items").toObject(), slot);
    }
}

void EquipmentPanel::OpenSlot(const QString &slot)
{
    d->detailsPopup->hide();
    d->activeSlot = slot;
    d->slotButtons.value(slot)->setChecked(true);
    UpdateSlotButton(slot);
    const auto type = slot == "戒指2" ? QStringLiteral("戒指1") : slot;
    const QSignalBlocker blocker(d->level);
    d->level->clear();
    d->level->addItem(tr("全部品级"), 0);
    QSet<int> levels;
    for (const auto &candidate : std::as_const(d->bySlot)[type]) levels.insert(candidate.item.value("level").toInt());
    auto sorted = levels.values();
    std::ranges::sort(sorted, std::greater<>{});
    for (int level : sorted) d->level->addItem(tr("%1 品").arg(level), level);
    ResetFilters();
}

void EquipmentPanel::ResetFilters()
{
    const QSignalBlocker level(d->level);
    d->level->setCurrentIndex(0);
    for (auto *button : d->filters) {
        const QSignalBlocker blocker(button);
        button->setChecked(false);
    }
    // Let QLineEdit update its own clear button and refresh the list exactly once.
    if (d->search->text().isEmpty()) FilterCandidates();
    else d->search->clear();
}

void EquipmentPanel::FilterCandidates()
{
    const QSignalBlocker blocker(d->catalog);
    d->catalog->clear();
    const auto filter = d->search->text().trimmed();
    const auto type = d->activeSlot == "戒指2" ? QStringLiteral("戒指1") : d->activeSlot;
    const int level = d->level->currentData().toInt();
    const auto equipped = d->loadout.value(d->activeSlot);
    QListWidgetItem *selected = nullptr;
    for (const auto &candidate : std::as_const(d->bySlot)[type]) {
        const auto &item = candidate.item;
        if (level && item.value("level").toInt() != level) continue;
        if (!filter.isEmpty() && !candidate.searchText.contains(filter, Qt::CaseInsensitive)) continue;
        if (std::ranges::any_of(d->filters, [&](const QPushButton *button) {
            return button->isChecked() && !candidate.tags.contains(button->text());
        })) continue;
        const auto tags = candidate.tags.isEmpty() ? item.value("kind").toString() : candidate.tags.join("  ");
        const auto name = item.value("name").toString();
        AddIconItem(d->catalog, name, tr("%1 · %2 品 · %3").arg(name).arg(item.value("level").toInt()).arg(tags),
                    item.value("icon_id").toInt());
        auto *entry = d->catalog->item(d->catalog->count() - 1);
        entry->setData(Qt::UserRole, item);
        entry->setData(TagsRole, tags);
        const bool isEquipped = item.value("id") == equipped.value("id");
        entry->setData(EquippedRole, isEquipped);
        if (isEquipped) selected = entry;
    }
    const bool empty = d->catalog->count() == 0;
    d->pickerTitle->setText(tr("%1 · %2 件候选").arg(SlotLabel(d->activeSlot)).arg(d->catalog->count()));
    d->emptyResults->setVisible(empty);
    d->catalog->setVisible(!empty);
    if (!selected) selected = d->catalog->item(0);
    d->catalog->setCurrentItem(selected);
    if (selected) d->catalog->scrollToItem(selected);
    PreviewCandidate(selected);
}

void EquipmentPanel::PreviewCandidate(QListWidgetItem *item)
{
    const auto equipped = d->loadout.value(d->activeSlot);
    const auto selected = item ? desktop::equipment::Candidate(item->data(Qt::UserRole).toJsonObject(), equipped) : equipped;
    const bool isEquipped = !selected.isEmpty() && selected.value("id") == equipped.value("id");
    d->previewTitle->setText(d->readOnly ? tr("模拟或调试中 · 仅查看")
                             : isEquipped ? tr("已选装备 · 点星精炼，点孔镶嵌")
                             : selected.isEmpty() ? tr("候选详情") : tr("候选详情 · 强化将同时装备"));
    d->preview->SetItem(selected, Loadout().value("items").toObject(), d->activeSlot);
}

void EquipmentPanel::UpdateEffects()
{
    d->effects->clear();
    QMap<QString, QList<QString>> sets;
    int                           sockets_count = 0;
    int                           filled_count = 0;
    for (const auto &slot : kSlots) {
        const auto ITEM = d->loadout.value(slot);
        const auto NAME = desktop::equipment::SetKey(ITEM.value("set").toObject());
        if (!NAME.isEmpty()) {
            sets[NAME].append(slot);
        }
        const auto holes = ITEM.value("diamonds").toArray();
        const auto levels = ITEM.value("stone_levels").toArray();
        if (!holes.isEmpty()) {
            QStringList labels;
            int filled = 0;
            for (int i = 0; i < holes.size(); ++i) {
                const int level = levels.at(i).toInt();
                labels << desktop::equipment::SocketLabel(holes.at(i), level);
                if (level) ++filled;
            }
            sockets_count += holes.size();
            filled_count += filled;
            AddIconItem(d->effects, tr("%1镶嵌 %2/%3").arg(SlotLabel(slot)).arg(filled).arg(holes.size()),
                        labels.join('\n'), ITEM.value("icon_id").toInt());
        }
    }
    QStringList summary;
    for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
        const auto  ITEM    = d->loadout.value(it.value().first());
        const auto  BONUSES = ITEM.value("set").toObject().value("attributes").toObject();
        const auto name = ITEM.value("set").toObject().value("name").toString();
        QStringList lines{ QStringLiteral("%1 · 已装备 %2 件").arg(name).arg(it.value().size()) };
        for (auto bonus = BONUSES.begin(); bonus != BONUSES.end(); ++bonus) {
            lines << QStringLiteral("%1件：%2（%3）")
                         .arg(bonus.key(),
                              bonus.value().toString(),
                              bonus.key().toInt() > 0 && it.value().size() >= bonus.key().toInt()
                                  ? QStringLiteral("已激活")
                                  : QStringLiteral("未激活"));
        }
        summary << lines.first();
        AddIconItem(d->effects,
                    QStringLiteral("套装 %1 件").arg(it.value().size()),
                    lines.join('\n'),
                    ITEM.value("icon_id").toInt());
    }
    d->setSummary->setText(summary.isEmpty() ? QStringLiteral("尚未装备套装") : summary.join(QStringLiteral("；")));
    d->equippedCount->setText(tr("已选 %1 / 12").arg(d->loadout.size()));
    d->effectsToggle->setText(tr("套装 %1 · 镶嵌 %2/%3").arg(sets.size()).arg(filled_count).arg(sockets_count));
    d->effectsToggle->setVisible(d->effects->count() > 0);
    d->effectsContent->setVisible(d->effects->count() > 0 && d->effectsToggle->isChecked());
    d->effects->setVisible(d->effects->count() > 0);
    const auto items = Loadout().value("items").toObject();
    for (const auto &slot : kSlots) {
        const auto item = d->loadout.value(slot);
        d->slotButtons.value(slot)->setToolTip(item.isEmpty() ? tr("选择%1").arg(SlotLabel(slot))
                                                              : desktop::EquipmentDetailCard::Html(item, items, slot));
    }
}

void EquipmentPanel::AddIconItem(QListWidget *list, const QString &name, const QString &description, int icon_id)
{
    auto *entry = new QListWidgetItem(name, list);
    entry->setToolTip(description);
    entry->setData(IconRole, icon_id);
    entry->setIcon(RequestIcon(icon_id, list == d->catalog ? d->activeSlot : QString{}));
}

QJsonObject EquipmentPanel::Loadout() const
{
    QJsonObject result;
    QJsonObject items;
    for (auto it = d->loadout.cbegin(); it != d->loadout.cend(); ++it) {
        items.insert(it.key(), it.value());
    }
    result.insert(QStringLiteral("items"), items);
    return result;
}

QIcon EquipmentPanel::RequestIcon(int icon_id, const QString &slot)
{
    if (icon_id <= 0) {
        return QIcon(PlaceholderIcon(0));
    }
    const QString KEY = QString::number(icon_id);
    if (d->iconCache.contains(KEY)) {
        return QIcon(d->iconCache.value(KEY));
    }
    static const desktop::IconAtlas equipmentAtlas(":/desktop/equipment50_icons");
    auto local = equipmentAtlas.Lookup(KEY);
    if (local.isNull()) local.load(QStringLiteral(":/resources/images/JX3/Icons/%1.png").arg(icon_id));
    if (!local.isNull()) {
        d->iconCache.insert(KEY, local);
        return QIcon(local);
    }
    if (!d->replies.key(KEY)) {
        QNetworkRequest request(QUrl(IconUrl(icon_id)));
        request.setTransferTimeout(15000);
        auto *reply = d->network.get(request);
        d->replies.insert(reply, KEY);
    }
    return QIcon(slot.isEmpty() ? PlaceholderIcon(icon_id) : EmptySlotIcon(slot));
}

void EquipmentPanel::IconDownloaded(QNetworkReply *reply)
{
    const QString KEY    = d->replies.take(reply);
    const QPixmap PIXMAP = QPixmap::fromImage(QImage::fromData(reply->readAll()));
    reply->deleteLater();
    if (PIXMAP.isNull()) {
        return;
    }
    d->iconCache.insert(KEY, PIXMAP);
    // Refresh only live entries: filtering or reloading may have deleted the original item.
    for (const auto *list : { d->catalog, d->effects, d->skills, d->talents, d->recipes }) {
        for (int row = 0; row < list->count(); ++row) {
            if (list->item(row)->data(IconRole).toInt() == KEY.toInt()) {
                list->item(row)->setIcon(QIcon(PIXMAP));
            }
        }
    }
    for (auto it = d->slotButtons.cbegin(); it != d->slotButtons.cend(); ++it) {
        if (d->loadout.value(it.key()).value("icon_id").toInt() == KEY.toInt()) {
            it.value()->setIcon(QIcon(PIXMAP));
        }
    }
    d->details->RefreshIcon(KEY.toInt(), PIXMAP);
    d->preview->RefreshIcon(KEY.toInt(), PIXMAP);
}
