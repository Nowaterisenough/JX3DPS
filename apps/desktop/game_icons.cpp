#include "game_icons.h"

#include <algorithm>
#include <stdexcept>

#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListView>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QScreen>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include "controls/choice_popup.h"
#include "controls/icon_atlas.h"
#include "controls/theme/accent_color.h"

#include "resources.h"

static void InitIconData()
{
    Q_INIT_RESOURCE(desktop_data);
    Resources::InitResources();
}

namespace desktop {
namespace {
QJsonObject ReadCatalog(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error("missing desktop icon catalog");
    return QJsonDocument::fromJson(file.readAll()).object();
}

QJsonObject Entry(Specialization specialization, QString name)
{
    static const auto catalog = [] {
        InitIconData();
        const auto legacy = ReadCatalog(":/desktop/icons.json");
        auto skills = ReadCatalog(":/desktop/skill_icons50.json");
        // Retain descriptions and original skill entries for the two legacy profiles.
        for (auto school : {Specialization::TAI_XU, Specialization::MO_WEN}) {
            const auto code = Text(Info(school).code);
            auto entries = legacy.value(QString::number(int(school))).toObject();
            const auto updates = skills.value(code).toObject();
            for (auto it = updates.begin(); it != updates.end(); ++it) {
                auto entry = entries.value(it.key()).toObject();
                entry.insert("Icon", it.value().toObject().value("Icon"));
                entries.insert(it.key(), entry);
            }
            skills.insert(code, entries);
        }
        return skills;
    }();
    const auto entries = catalog.value(Text(Info(specialization).code)).toObject();
    const auto common = catalog.value("common").toObject();
    name = name.section(QStringLiteral("（"), 0, 0);
    name.replace("(持续伤害)", "(DOT)").replace("(Dot)", "(DOT)");
    // A timed effect may have its own buff artwork, even for the same cast.
    if (entries.contains(name)) return entries.value(name).toObject();
    name.remove("(DOT)").remove("()");
    if (name.endsWith("持续伤害")) name.chop(4);
    name.replace("持续伤害", "Dot");

    // Prefer the most specific variant, then its parent (e.g. 灭·破楼兰·一).
    // Suffixes such as 神兵 are modifiers and must not override the skill.
    while (!name.isEmpty()) {
        if (entries.contains(name)) return entries.value(name).toObject();
        if (common.contains(name)) return common.value(name).toObject();
        const auto separator = name.lastIndexOf(u'·');
        if (separator < 0) break;
        name.truncate(separator);
    }
    return {};
}

QColor IconEdge(const QWidget *owner)
{
    return theme::Blend(QColor("#323943"), theme::AccentColor(owner), .48);
}

void PaintFramedIcon(QPainter &painter, const QRect &bounds, const QIcon &icon, const QPen &edge, bool selected)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF outline = QRectF(bounds).adjusted(.5, .5, -.5, -.5);
    QPainterPath clip;
    clip.addRoundedRect(outline, 5, 5);
    painter.setClipPath(clip, Qt::IntersectClip);
    painter.fillRect(bounds, QColor("#1c232b"));
    const auto opacity = painter.opacity();
    if (!selected) painter.setOpacity(opacity * .55);
    PaintGameIcon(painter, bounds, icon, !selected);
    painter.restore();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(edge);
    painter.drawRoundedRect(outline, 5, 5);
    painter.restore();
}

} // namespace

void PaintChoiceIcon(QPainter &painter, const QRect &bounds, const QIcon &icon, const QWidget *owner, bool selected)
{
    const bool active = owner->hasFocus() || owner->underMouse();
    const auto edge = active ? theme::AccentColor(owner) : (selected ? IconEdge(owner) : QColor("#48515c"));
    PaintFramedIcon(painter, bounds, icon, QPen(edge, owner->hasFocus() ? 1.5 : 1.), selected);
}

QIcon SkillDamageIcon(Specialization school, const QString &name, const QWidget *owner, int size)
{
    if (size <= 0) return {};
    const auto ratio = owner->devicePixelRatioF();
    const auto edge = IconEdge(owner);
    const auto key = QStringLiteral("jx3dps-skill-%1-%2-%3-%4-%5")
                         .arg(int(school)).arg(size).arg(ratio).arg(edge.name(), name);
    QPixmap framed;
    if (!QPixmapCache::find(key, &framed)) {
        const auto artwork = GameIcon(school, name);
        if (artwork.isNull()) return {};
        framed = QPixmap(QSize(size, size) * ratio);
        framed.setDevicePixelRatio(ratio);
        framed.fill(Qt::transparent);
        QPainter painter(&framed);
        PaintFramedIcon(painter, QRect(0, 0, size, size), artwork, QPen(edge, 1.), true);
        painter.end();
        QPixmapCache::insert(key, framed);
    }
    return QIcon(framed);
}

void PaintGameIcon(QPainter &painter, const QRect &bounds, const QIcon &icon, bool grayscale)
{
    auto pixmap = icon.pixmap(QSize(64, 64), painter.device()->devicePixelRatioF());
    if (pixmap.isNull()) {
        return;
    }
    if (grayscale) {
        const auto KEY = QStringLiteral("jx3dps-grayscale-%1").arg(pixmap.cacheKey());
        QPixmap    cached;
        if (!QPixmapCache::find(KEY, &cached)) {
            auto image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
            // Preserve transparency and scaling when desaturating the game artwork.
            for (int y = 0; y < image.height(); ++y) {
                auto *pixels = reinterpret_cast<QRgb *>(image.scanLine(y));
                for (int x = 0; x < image.width(); ++x) {
                    const int GRAY = qGray(pixels[x]);
                    pixels[x]      = qRgba(GRAY, GRAY, GRAY, qAlpha(pixels[x]));
                }
            }
            cached = QPixmap::fromImage(image);
            cached.setDevicePixelRatio(pixmap.devicePixelRatioF());
            QPixmapCache::insert(KEY, cached);
        }
        pixmap = cached;
    }
    QPainterPath clip;
    clip.addRoundedRect(QRectF(bounds), 3, 3);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setClipPath(clip, Qt::IntersectClip);
    painter.drawPixmap(bounds, pixmap, pixmap.rect());
    painter.restore();
}

namespace {
constexpr int ChoiceRowHeight = 44;
constexpr int ChoiceIconSize  = 32;

class IconChoiceDelegate : public QStyledItemDelegate
{
public:
    IconChoiceDelegate(QComboBox *combo, QObject *parent) : QStyledItemDelegate(parent), combo_(combo) { }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return { 0, ChoiceRowHeight }; }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setFont(option.font);
        if (!(option.state & QStyle::State_Enabled) || !(index.flags() & Qt::ItemIsEnabled)) {
            p->setOpacity(.45);
        }
        if (option.state.testAnyFlags(QStyle::State_Selected | QStyle::State_MouseOver)) {
            p->setPen(Qt::NoPen);
            p->setBrush(option.palette.highlight());
            p->drawRoundedRect(option.rect.adjusted(4, 2, -4, -2), 6, 6);
        }
        const QRect ICON_BOUNDS(option.rect.left() + 10, option.rect.top() + ((option.rect.height() - ChoiceIconSize) / 2), ChoiceIconSize, ChoiceIconSize);
        const auto ICON = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        if (!ICON.isNull()) {
            PaintGameIcon(*p, ICON_BOUNDS, ICON);
        } else {
            p->setPen(Qt::NoPen);
            p->setBrush(option.palette.alternateBase());
            p->drawRoundedRect(ICON_BOUNDS, 4, 4);
            p->setPen(QPen(option.palette.placeholderText().color(), 1.5, Qt::SolidLine, Qt::RoundCap));
            p->drawLine(ICON_BOUNDS.center() - QPoint(6, 0), ICON_BOUNDS.center() + QPoint(6, 0));
        }
        const auto TEXT_BOUNDS = option.rect.adjusted(52, 0, -34, 0);
        p->setPen(option.palette.text().color());
        p->drawText(TEXT_BOUNDS,
                    Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                    option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, TEXT_BOUNDS.width()));
        const auto COMMITTED = combo_->model()->index(combo_->currentIndex(), combo_->modelColumn(), combo_->rootModelIndex());
        if (index == COMMITTED) {
            p->setPen(QPen(theme::AccentColor(combo_), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPoint CENTER(option.rect.right() - 18, option.rect.center().y());
            p->drawPolyline(QPolygon{ CENTER + QPoint(-5, 0), CENTER + QPoint(-1, 4), CENTER + QPoint(6, -4) });
        }
        p->restore();
    }

private:
    QComboBox *combo_;
};
} // namespace

static QIcon Artwork(const QString &key)
{
    static const int initialized = Resources::InitResources();
    Q_UNUSED(initialized);
    static const IconAtlas atlas(":/desktop/season50_icons");
    const QString cacheKey = QStringLiteral("jx3dps-artwork-") + key;
    QPixmap image;
    if (!QPixmapCache::find(cacheKey, &image)) {
        if (!image.load(QStringLiteral(":/resources/images/JX3/Icons/%1.png").arg(key)) &&
            !image.load(QStringLiteral(":/desktop/team/%1.png").arg(key))) {
            image = atlas.Lookup(key);
            if (image.isNull()) image = EquipmentIconAtlas().Lookup(key);
            if (image.isNull()) {
                static const IconAtlas support(":/desktop/raid_icons");
                image = support.Lookup(key);
            }
        }
        if (image.isNull()) return {};
        image = IconArtwork(image);
        QPixmapCache::insert(cacheKey, image);
    }
    return QIcon(image);
}

QIcon GameIcon(int id)
{
    return Artwork(QString::number(id));
}

QIcon GameIcon(Specialization specialization, const QString &name)
{
    const auto ENTRY = Entry(specialization, name);
    if (name == ClassName(specialization) && static_cast<int>(specialization) >= 0) {
        return Artwork(Text(School(specialization).code));
    }
    return ENTRY.isEmpty() ? QIcon{} : GameIcon(ENTRY.value("Icon").toInt());
}

QString GameDescription(Specialization specialization, const QString &name)
{
    return Entry(specialization, name).value("Description").toString();
}

IconCheckBox::IconCheckBox(const QString &name, Specialization specialization, QWidget *parent) :
    QCheckBox(name, parent)
{
    setIcon(GameIcon(specialization, name));
    setAccessibleName(name);
    setToolTip(name + '\n' + GameDescription(specialization, name));
    setFixedSize(IconCheckBox::sizeHint());
    setCursor(Qt::PointingHandCursor);
}

void IconCheckBox::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    if (!isEnabled()) {
        painter.setOpacity(0.4);
    }
    PaintChoiceIcon(painter, rect().adjusted(4, 4, -4, -4), icon(), this, isChecked());
    if (isChecked()) {
        painter.fillRect(QRect(width() - 13, height() - 13, 11, 11), theme::AccentColor(this));
        painter.setPen(QPen(theme::AccentText(), 2));
        painter.drawPolyline(QPolygon{{width() - 11, height() - 8}, {width() - 8, height() - 5}, {width() - 4, height() - 11}});
    }
}

IconComboBox::IconComboBox(const QString &category, QWidget *parent, bool has_empty_choice) :
    QComboBox(parent), m_hasEmptyChoice(has_empty_choice)
{
    setAccessibleName(category);
    setFixedSize(IconComboBox::sizeHint());
    // Host combo-box styles must not shrink the icon in a tab corner.
    if (!has_empty_choice) {
        setStyleSheet(QStringLiteral("QComboBox { min-height: 38px; max-height: 38px; padding: 0; border: 0; }"));
    }
    setCursor(Qt::PointingHandCursor);
    m_popup      = new ChoicePopup(this);
    auto *layout = new QVBoxLayout(m_popup);
    layout->setContentsMargins(2, 2, 2, 2);
    auto *choices = m_choices = new QListView(m_popup);
    choices->setObjectName(QStringLiteral("iconChoices"));
    choices->setViewMode(QListView::ListMode);
    choices->setFlow(QListView::TopToBottom);
    choices->setWrapping(false);
    choices->setMovement(QListView::Static);
    choices->setResizeMode(QListView::Adjust);
    choices->setSpacing(0);
    choices->setWordWrap(false);
    choices->setUniformItemSizes(true);
    choices->setFrameShape(QFrame::NoFrame);
    choices->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    choices->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    choices->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    choices->setMouseTracking(true);
    choices->setAccessibleName(category + QStringLiteral("选项"));
    choices->setStyleSheet(
        QStringLiteral("QListView#iconChoices { background: transparent; border: 0; padding: 0; outline: 0; }"));
    // Keep QComboBox::view() compatible for keyboard/configuration callers;
    // the view itself is still hosted by our pre-laid-out popup.
    setView(choices);
    choices->setParent(m_popup);
    choices->setItemDelegate(new IconChoiceDelegate(this, choices));
    layout->addWidget(choices);
    m_popup->Watch(choices);
    m_popup->acceptChoice = [this] {
        AcceptChoice();
    };
    connect(choices, &QListView::clicked, this, [this] { AcceptChoice(); });
    connect(this, &QComboBox::currentIndexChanged, this, [this, category] {
        const auto DESCRIPTION = currentData(Qt::ToolTipRole).toString();
        setToolTip(category + QStringLiteral("：") +
                   (DESCRIPTION.startsWith(currentText()) ? DESCRIPTION : currentText() + '\n' + DESCRIPTION));
    });
}

void IconComboBox::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    if (!isEnabled()) {
        painter.setOpacity(0.4);
    }
    const bool empty = m_hasEmptyChoice && currentIndex() == 0 && itemIcon(0).isNull();
    const int side = m_hasEmptyChoice ? std::min(width(), height()) : width() - 4;
    const QRect bounds((width() - side) / 2, (height() - side) / 2, side, side);
    PaintChoiceIcon(painter, bounds, itemIcon(empty ? 1 : currentIndex()), this, !empty);
}

void IconComboBox::showPopup()
{
    if (!isEnabled() || count() == 0 || m_popup->isVisible()) {
        return;
    }
    m_choices->setModel(model());
    m_choices->setRootIndex(rootModelIndex());
    m_choices->setModelColumn(modelColumn());
    const auto SELECTED = model()->index(currentIndex(), modelColumn(), rootModelIndex());
    m_choices->setCurrentIndex(SELECTED);
    m_popup->ensurePolished();
    m_choices->ensurePolished();
    int text_width = 0;
    for (int index = 0; index < count(); ++index) {
        text_width = std::max(text_width, m_choices->fontMetrics().horizontalAdvance(itemText(index)));
    }
    const int  WIDTH   = std::clamp(text_width + 108, 220, 360);
    const auto MARGINS = m_popup->layout()->contentsMargins();
    const int  CHROME  = (2 * (m_popup->frameWidth() + m_choices->frameWidth())) + MARGINS.top() + MARGINS.bottom();
    m_popup->Open(this, { WIDTH, (std::min(8, count()) * ChoiceRowHeight) + CHROME }, m_choices, ChoicePopup::BELOW, ChoicePopup::EXPAND);
    m_choices->scrollTo(SELECTED);
}

void IconComboBox::hidePopup()
{
    m_popup->hide();
}

void IconComboBox::AcceptChoice()
{
    const auto INDEX = m_choices->currentIndex();
    if (!INDEX.isValid() || !(INDEX.flags() & Qt::ItemIsEnabled) || !(INDEX.flags() & Qt::ItemIsSelectable)) {
        return;
    }
    setCurrentIndex(INDEX.row());
    hidePopup();
    emit activated(currentIndex());
    emit textActivated(currentText());
}

void IconComboBox::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        setFocus(Qt::MouseFocusReason);
        if (m_popup->isVisible()) {
            hidePopup();
        } else {
            showPopup();
        }
        event->accept();
    } else {
        QComboBox::mousePressEvent(event);
    }
}

void IconComboBox::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        event->accept();
    } else {
        QComboBox::mouseReleaseEvent(event);
    }
}

void IconComboBox::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space || event->key() == Qt::Key_F4 ||
        (((event->modifiers() & Qt::AltModifier) != 0u) && (event->key() == Qt::Key_Down || event->key() == Qt::Key_Up)))
    {
        if (m_popup->isVisible()) {
            hidePopup();
        } else {
            showPopup();
        }
        event->accept();
    } else {
        QComboBox::keyPressEvent(event);
    }
}
} // namespace desktop
