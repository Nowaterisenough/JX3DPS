#include "overview.h"

#include <algorithm>
#include <cmath>

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include "controls/theme/magpie_motion.h"
#include "controls/theme/segmented_tabs.h"
#include "controls/theme/workbench_card.h"

#include "game_icons.h"

namespace desktop {
namespace {
QString Number(double n)
{
    return QLocale(QLocale::English).toString(qRound64(n));
}

QRectF Plot(const QWidget &w)
{
    return QRectF(w.rect()).adjusted(50, 12, -16, -24);
}

QString Time(double seconds)
{
    return QStringLiteral("%1:%2").arg(int(seconds) / 60).arg(int(seconds) % 60, 2, 10, QChar('0'));
}
} // namespace

DpsPlot::DpsPlot(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setObjectName("dpsPlot");
    card::SetFont(this);
    setMinimumHeight(82);
    connect(&reveal_, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

void DpsPlot::SetResult(const SimulationResult &r)
{
    series_    = r.dpsSeries;
    histogram_ = r.histogram;
    seconds_   = r.FightSeconds();
    low_       = seconds_ > 0 ? r.stats.min_damage / seconds_ : 0.;
    high_      = seconds_ > 0 ? r.stats.max_damage / seconds_ : 0.;
    ShowDistribution(distribution_ && !histogram_.empty());
}

void DpsPlot::ShowDistribution(bool enabled)
{
    hovered_      = -1;
    distribution_ = enabled;
    motion::Animate(reveal_, 0., 1., motion::SlideMs);
    update();
}

void DpsPlot::leaveEvent(QEvent *)
{
    hovered_ = -1;
    QToolTip::hideText();
    update();
}

void DpsPlot::mouseMoveEvent(QMouseEvent *event)
{
    const auto box   = Plot(*this);
    const auto count = int(distribution_ ? histogram_.size() : series_.size());
    if (!count || !box.contains(event->position())) {
        return leaveEvent(nullptr);
    }
    const double fraction = (event->position().x() - box.left()) / box.width();
    hovered_ = std::clamp(distribution_ ? int(fraction * count) : qRound(fraction * (count - 1)), 0, count - 1);
    const auto bucket = (high_ - low_) / count;
    const auto step   = std::ceil(seconds_ * 16 / 120) / 16;
    const auto tip =
        distribution_
            ? tr("%1 – %2 秒伤 · %3 场").arg(Number(low_ + hovered_ * bucket), Number(low_ + (hovered_ + 1) * bucket)).arg(histogram_[hovered_])
            : tr("%1 · %2 秒伤").arg(Time(hovered_ * std::max(1., step)), Number(series_[hovered_]));
    QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    update();
}

void DpsPlot::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    auto font = painter.font();
    font.setPixelSize(11);
    painter.setFont(font);
    const auto   area = Plot(*this);
    const auto   ink  = theme::AccentColor(this);
    const QColor muted("#929faf");
    const int    count = int(distribution_ ? histogram_.size() : series_.size());
    if (count == 0) {
        painter.setPen(muted);
        painter.drawText(rect(), Qt::AlignCenter, tr("全量运行后显示秒伤曲线"));
        return;
    }
    const double peak = std::max(1., distribution_ ? double(std::ranges::max(histogram_)) : std::ranges::max(series_));
    const double floor = distribution_ ? 0. : std::ranges::min(series_);
    const int ticks = std::clamp(qRound(area.height() / 26.), 2, 6);
    const double range = std::max(1., peak - floor);
    const double magnitude = std::pow(10., std::floor(std::log10(range / ticks)));
    const double raw = range / ticks / magnitude;
    const double interval = raw < 1.5 ? 1. : raw < 2.5 ? 2. : raw < 4. ? 3. : raw < 7.5 ? 5. : 10.;
    const double step = std::max(1., interval * magnitude);
    const double bottom = std::floor(floor / step) * step;
    const double top = std::max(bottom + step, std::ceil(peak / step) * step);
    const auto position = [&](double value) {
        return area.bottom() - area.height() * (value - bottom) / (top - bottom);
    };
    QPen grid(QColor("#2a323d"));
    grid.setDashPattern({2, 4});
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (double tick = bottom; tick <= top + .01; tick += step) {
        const double y = position(tick);
        painter.setPen(grid);
        painter.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        painter.setPen(muted);
        painter.drawText(QRectF(0, y - 9, area.left() - 4, 18), Qt::AlignLeft | Qt::AlignVCenter, Number(tick));
    }
    painter.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i <= 4; ++i) {
        const auto   value = distribution_ ? Number(low_ + (high_ - low_) * i / 4) : Time(seconds_ * i / 4);
        const double x     = std::min(width() - (distribution_ ? 26. : 16.), area.left() + area.width() * i / 4);
        painter.drawText(QRectF(x - 27, area.bottom() + 4, 54, 18), Qt::AlignCenter, value);
    }
    if (reveal_.state() == QAbstractAnimation::Running) {
        const double progress = reveal_.currentValue().toDouble();
        painter.setOpacity(.4 + .6 * progress);
        painter.translate(0, area.bottom() * (1. - progress) * .15);
        painter.scale(1., .85 + progress * .15);
    }
    const double w = area.width() / count;
    if (distribution_) {
        for (int i = 0; i < count; ++i) {
            const double h = area.height() * histogram_[i] / top;
            painter.fillRect(QRectF(area.left() + w * i, area.bottom() - h, w * .8, h), hovered_ == i ? ink.lighter() : ink);
        }
        return;
    }
    const auto point = [&](int i) {
        const double t = count == 1 ? .5 : double(i) / (count - 1);
        return QPointF(area.left() + area.width() * t, position(series_[i]));
    };
    QPainterPath line(point(0));
    for (int i = 1; i < count; ++i) {
        const auto prev = point(i - 1), next = point(i);
        const double dx = (next.x() - prev.x()) * .36;
        line.cubicTo(prev + QPointF(dx, 0), next - QPointF(dx, 0), next);
    }
    painter.setPen(QPen(ink, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(line);
    line.lineTo(point(count - 1).x(), area.bottom());
    line.lineTo(point(0).x(), area.bottom());
    QLinearGradient shade(area.topLeft(), area.bottomLeft());
    shade.setColorAt(0, QColor(ink.red(), ink.green(), ink.blue(), 82));
    shade.setColorAt(1, Qt::transparent);
    painter.fillPath(line, shade);
    const auto active = point(hovered_ >= 0 ? hovered_ : count - 1);
    auto halo = ink;
    halo.setAlpha(65);
    painter.setPen(Qt::NoPen);
    painter.setBrush(halo);
    painter.drawEllipse(active, 7., 7.);
    painter.setBrush(ink);
    painter.drawEllipse(active, 3.5, 3.5);
}

ResultOverview::ResultOverview(QWidget *parent) : QFrame(parent)
{
    setObjectName("outputPanel");
    card::SetFont(this);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 0, 18, 10);
    layout->setSpacing(0);
    auto *header = new QHBoxLayout;
    header->setSpacing(0);
    title_ = card::Title(header, card::Symbol::Activity, tr("模拟结果"));
    chartMode_ = new SegmentedTabBar;
    chartMode_->setObjectName("chartMode");
    chartMode_->SetCardStyle(34, 31);
    chartMode_->addTab(tr("秒伤曲线"));
    chartMode_->addTab(tr("秒伤分布"));
    chartMode_->setTabToolTip(1, tr("至少运行 2 场可查看秒伤分布"));
    header->addWidget(chartMode_);
    header->addStrut(53);
    layout->addLayout(header);

    auto *metric = new QHBoxLayout;
    metric->setSpacing(9);
    auto *caption = new QLabel(tr("平均秒伤"));
    caption->setProperty("cardHint", true);
    metric->addWidget(caption);
    mean_ = new QLabel;
    mean_->setObjectName("meanDps");
    mean_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    metric->addWidget(mean_);
    delta_ = new QLabel;
    delta_->setObjectName("dpsChange");
    delta_->setFixedHeight(23);
    metric->addWidget(delta_);
    details_ = new QLabel;
    details_->setObjectName("outputDetails");
    details_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    details_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    metric->addWidget(details_, 1);
    layout->addLayout(metric);

    layout->addSpacing(8);
    auto *columns = new QHBoxLayout;
    columns->setSpacing(0);
    const auto summary = [columns](const QString &label, const char *key, int stretch, bool first = false) {
        auto *box = new QWidget;
        auto *column = new QVBoxLayout(box);
        column->setContentsMargins(first ? 0 : 18, 0, 0, 0);
        column->setSpacing(2);
        if (!first) {
            auto *rule = new QFrame;
            rule->setFixedWidth(1);
            rule->setStyleSheet("background:#2a3039;");
            columns->addWidget(rule);
        }
        auto *caption = new QLabel(label);
        caption->setProperty("cardHint", true);
        column->addWidget(caption);
        auto *value = new QLabel;
        value->setObjectName(key);
        value->setAccessibleName(label);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        column->addWidget(value);
        columns->addWidget(box, stretch);
        return value;
    };
    high_ = summary(tr("最高秒伤"), "highestDps", 10, true);
    low_ = summary(tr("最低秒伤"), "lowestDps", 10);
    damage_ = summary(tr("场均伤害"), "averageDamage", 12);
    layout->addLayout(columns);
    layout->addSpacing(10);
    plot_ = new DpsPlot(this);
    layout->addWidget(plot_, 1);
    connect(chartMode_, &QTabBar::currentChanged, plot_, [this](int index) { plot_->ShowDistribution(index == 1); });
    Clear();
}

void ResultOverview::Clear()
{
    previous_ = 0;
    summary_.clear();
    SetStale(false);
    for (auto *label : {mean_, high_, low_, damage_}) {
        label->setText("--");
        label->setToolTip({});
    }
    delta_->hide();
    UpdateSize();
    chartMode_->setCurrentIndex(0);
    chartMode_->setTabEnabled(1, false);
    details_->setToolTip({});
    plot_->SetResult({});
}

void ResultOverview::SetStale(bool stale)
{
    title_->setText(summary_.isEmpty() ? tr("模拟结果") : tr("上次结果"));
    details_->setStyleSheet(stale ? "color:#e6bc74;font-size:11px;" : "color:#8c97a5;font-size:11px;");
    details_->setText(stale ? tr("输入已修改") : summary_);
}

void ResultOverview::SetResult(const SimulationResult &r, Specialization school, const QString &elapsed)
{
    const auto count = r.stats.count;
    if (!count) {
        Clear();
        details_->setText(tr("没有已完成的战斗"));
        return;
    }
    const double mean = r.MeanDps();
    mean_->setText(Number(mean));
    mean_->setToolTip(QString::number(mean, 'f', 2));
    high_->setText(Number(r.stats.max_damage / r.FightSeconds()));
    low_->setText(Number(r.stats.min_damage / r.FightSeconds()));
    damage_->setText(Number(r.stats.mean_damage));
    damage_->setToolTip(damage_->text());
    summary_ = (r.Complete() ? QString{} : tr("已取消 · ")) + tr("%1 场 · %2 秒").arg(Number(count)).arg(r.FightSeconds());
    SetStale(false);
    details_->setToolTip(tr("%1 · %2 · 耗时 %3\n%4")
        .arg(ClassName(school), summary_, elapsed, r.options.random_seed ? tr("每场随机种子") : tr("固定种子 %1").arg(r.options.seed)));
    delta_->setVisible(previous_ > 0 && r.Complete());
    if (previous_ > 0) {
        const double change = (mean / previous_ - 1.) * 100.;
        const auto color = change <= -.005 ? QColor("#ef978f") : theme::AccentColor(this);
        delta_->setStyleSheet(QStringLiteral("font-size:11px; color:%1; background:%2; border-radius:5px; padding:0 6px;")
            .arg(color.name(), theme::Blend(QColor(theme::Surface), color, .12).name()));
        trend_ = std::abs(change) < .005 ? tr("持平")
                 : QStringLiteral("%1 %2%").arg(change < 0 ? "↘" : "↗").arg(std::abs(change), 0, 'f', 2);
        delta_->setToolTip(tr("上次平均秒伤 %1").arg(Number(previous_)));
    }
    UpdateSize();
    if (r.Complete()) previous_ = mean;
    if (r.histogram.empty()) chartMode_->setCurrentIndex(0);
    chartMode_->setTabEnabled(1, !r.histogram.empty());
    plot_->SetResult(r);
}

void ResultOverview::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);
    UpdateSize();
}

void ResultOverview::UpdateSize()
{
    const int meanSize = std::clamp(width() / 16, 22, 31);
    const int valueSize = std::clamp(width() / 27, 14, 18);
    const auto text = [&](QLabel *label, int size, int weight) {
        const auto style = QStringLiteral("font-size:%1px;font-weight:%2;color:#edf1f6;").arg(size).arg(weight);
        if (label->styleSheet() != style) label->setStyleSheet(style);
    };
    text(mean_, meanSize, 650);
    for (auto *value : {high_, low_, damage_}) text(value, valueSize, 550);
    const bool compact = width() < 392 || mean_->text().size() > 7;
    delta_->setText(compact ? trend_ : tr("较上次 %1").arg(trend_));
}

void ResultOverview::AppendDetails(const QString &text)
{
    details_->setToolTip(details_->toolTip() + '\n' + text);
}

SkillBreakdown::SkillBreakdown(QWidget *parent) : QWidget(parent)
{
    setObjectName("skillBreakdown");
    card::SetFont(this);
    setMouseTracking(true);
    connect(&reveal_, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

void SkillBreakdown::SetResult(const SimulationResult &r, Specialization school)
{
    skills_ = r.skills;
    std::ranges::stable_sort(skills_, std::greater{}, &SkillStatistics::damage);
    school_ = school;
    duration_ = r.stats.count * r.FightSeconds();
    total_ = r.stats.mean_damage * r.stats.count;
    hovered_ = -1;
    motion::Animate(reveal_, 0., 1., motion::SlideMs);
    update();
}

namespace {
constexpr int SkillHeader = 27;
constexpr int VisibleSkills = 5;
}

void SkillBreakdown::mouseMoveEvent(QMouseEvent *event)
{
    if (height() <= SkillHeader || !total_ || !duration_) return;
    const int offset = event->pos().y() - SkillHeader;
    const int index = offset < 0 ? -1 : offset * VisibleSkills / (height() - SkillHeader);
    if (index == hovered_) return;
    hovered_ = index;
    if (index >= 0 && index < skills_.size()) {
        const auto &skill = skills_[index];
        QToolTip::showText(event->globalPosition().toPoint(), tr("%1 · %2 秒伤").arg(skill.name, Number(skill.damage / duration_)), this);
    } else {
        QToolTip::hideText();
    }
    update();
}

void SkillBreakdown::leaveEvent(QEvent *)
{
    hovered_ = -1;
    QToolTip::hideText();
    update();
}

void SkillBreakdown::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor muted("#8c97a5");
    p.setPen(muted);
    if (skills_.isEmpty() || !duration_ || !total_) {
        p.drawText(rect(), Qt::AlignCenter, tr("运行后显示技能占比"));
        return;
    }
    const int bar = std::max(125, qRound(width() * .33));
    const int percentEnd = width() - std::max(67, qRound(width() * .214));
    const int trackEnd = percentEnd - 56;
    const auto accent = theme::AccentColor(this);
    auto font = p.font();
    font.setWeight(QFont::Normal);
    font.setPixelSize(12);
    p.setFont(font);
    p.drawText(0, 0, bar, SkillHeader, Qt::AlignVCenter, tr("技能"));
    p.drawText(bar, 0, width() - bar, SkillHeader, Qt::AlignVCenter, tr("伤害占比"));
    p.drawText(0, 0, width(), SkillHeader, Qt::AlignRight | Qt::AlignVCenter, tr("秒伤"));
    const int count = std::min(VisibleSkills, int(skills_.size()));
    const double step = double(height() - SkillHeader) / VisibleSkills;
    const double progress = reveal_.state() == QAbstractAnimation::Running ? reveal_.currentValue().toDouble() : 1.;
    font.setPixelSize(width() < 360 ? 12 : 13);
    p.setFont(font);
    const int size = std::clamp(qRound(step * .74), 20, width() < 360 ? 28 : 34);
    for (int i = 0; i < count; ++i) {
        const auto &skill = skills_[i];
        const int y = SkillHeader + qRound(i * step);
        const int row = qRound((i + 1) * step) - qRound(i * step);
        p.fillRect(0, y, width(), 1, QColor(255, 255, 255, 11));
        if (hovered_ == i) {
            auto wash = accent;
            wash.setAlpha(20);
            p.fillRect(0, y, width(), row, wash);
        }
        const QRect icon(0, y + (row - size) / 2, size, size);
        SkillDamageIcon(school_, skill.name, this, size).paint(&p, icon);
        p.setPen(QColor("#edf1f6"));
        const int span = bar - size - 12;
        p.drawText(size + 8, y, span, row, Qt::AlignVCenter, p.fontMetrics().elidedText(skill.name, Qt::ElideRight, span));
        p.drawText(percentEnd + 3, y, width() - percentEnd - 3, row, Qt::AlignVCenter | Qt::AlignRight, Number(skill.damage / duration_));
        p.drawText(percentEnd - 55, y, 55, row, Qt::AlignVCenter | Qt::AlignRight, QString::number(skill.damage * 100. / total_, 'f', 2) + '%');
        QRectF track(bar, y + row / 2 - 3, std::max(8, trackEnd - bar), 6);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#282f38"));
        p.drawRoundedRect(track, 2, 2);
        // Keep a common scale for all rows, with headroom up to one third of total damage.
        track.setWidth(track.width() * progress * skill.damage / std::max(total_ / 3., double(skills_.first().damage)));
        p.setBrush(theme::Blend(accent, muted, i * .09));
        p.drawRoundedRect(track, 2, 2);
    }
}
} // namespace desktop
