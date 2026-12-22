#ifndef DESKTOP_ICON_ATLAS_H
#define DESKTOP_ICON_ATLAS_H

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace desktop {

// Crop once at the source resolution, including for plain QIcon consumers
// (item delegates, menus, rich text and the replay hover view).
inline QPixmap IconArtwork(const QPixmap &source)
{
    if (source.isNull()) return {};
    const auto w = source.width(), h = source.height();
    const auto dx = qRound(w * .105), dy = qRound(h * .105);
    QPixmap result(source.size());
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(result.rect()), w * .14, h * .14);
    painter.setClipPath(shape);
    painter.drawPixmap(result.rect(), source, source.rect().adjusted(dx, dy, -dx, -dy));
    painter.end();
    result.setDevicePixelRatio(source.devicePixelRatio());
    return result;
}


// The skill and equipment atlases both store unscaled, 48-pixel game icons.
// Each JSON entry maps a game icon ID to a row-major cell in its PNG.
class IconAtlas final
{
public:
    explicit IconAtlas(const QString &path) : sheet_(path + ".png")
    {
        QFile index(path + ".json");
        if (index.open(QIODevice::ReadOnly)) index_ = QJsonDocument::fromJson(index.readAll()).object();
    }

    QPixmap Lookup(const QString &id) const
    {
        constexpr int size = 48;
        const int columns = sheet_.width() / size;
        const int cell = index_.value(id).toInt(-1);
        if (cell < 0 || !columns || cell / columns >= sheet_.height() / size) return {};
        return sheet_.copy((cell % columns) * size, (cell / columns) * size, size, size);
    }

private:
    QPixmap sheet_;
    QJsonObject index_;
};

inline const IconAtlas &EquipmentIconAtlas()
{
    static const IconAtlas atlas(":/desktop/equipment50_icons");
    return atlas;
}

} // namespace desktop

#endif
