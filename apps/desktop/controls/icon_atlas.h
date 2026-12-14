#ifndef DESKTOP_ICON_ATLAS_H
#define DESKTOP_ICON_ATLAS_H

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>

namespace desktop {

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

} // namespace desktop

#endif
