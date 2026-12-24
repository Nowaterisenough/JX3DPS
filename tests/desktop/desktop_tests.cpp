#include <bit>
#include <cstdlib>
#include <map>
#include <utility>
#include <variant>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSettings>
#include <QSpinBox>
#include <QStyleOptionGroupBox>
#include <QTableView>
#include <QTableWidget>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QtTest>

#if __has_include(<QWKWidgets/widgetwindowagent.h>)
#    include <QWKCore/qwkconfig.h>
#    include <QWKWidgets/widgetwindowagent.h>
#endif

#include "apps/desktop/batch_worker.h"
#include "apps/desktop/buff_panel.h"
#include "apps/desktop/controls/choice_popup.h"
#include "apps/desktop/controls/code_editor/code_editor.h"
#include "apps/desktop/controls/code_editor/debug_toolbar.h"
#include "apps/desktop/controls/code_editor/simulation_toolbar.h"
#include "apps/desktop/controls/equipment_panel/equipment_detail_card.h"
#include "apps/desktop/controls/equipment_panel/equipment_panel.h"
#include "apps/desktop/controls/frameless/title_bar.h"
#include "apps/desktop/controls/icon_atlas.h"
#include "apps/desktop/controls/theme/dark_style.h"
#include "apps/desktop/controls/theme/history_chart.h"
#include "apps/desktop/controls/theme/magpie_shell.h"
#include "apps/desktop/controls/theme/segmented_tabs.h"
#include "apps/desktop/controls/timeline/timeline.h"
#include "apps/desktop/debug_session.h"
#include "apps/desktop/debug_simulator.h"
#include "apps/desktop/flow_macro.h"
#include "apps/desktop/flow_timeline_editor.h"
#include "apps/desktop/game_attributes.h"
#include "apps/desktop/equipment_attributes.h"
#include "apps/desktop/game_icons.h"
#include "apps/desktop/history_panel.h"
#include "apps/desktop/macro_editor.h"
#include "apps/desktop/macro_search_bar.h"
#include "apps/desktop/macro_trace_panel.h"
#include "apps/desktop/results_panel.h"
#include "apps/desktop/release_updater.h"
#include "apps/desktop/simulation_options.h"
#include "apps/desktop/talent_panel.h"
#include "apps/desktop/traced_rules.h"
#include "apps/desktop/workbench.h"
#include "apps/desktop/raid/raid_page.h"

#include "resources.h"

namespace rt = JX3DPS::runtime;

class DesktopTests : public QObject
{
    Q_OBJECT
    QTemporaryDir settingsDirectory;

    static bool Wear(EquipmentPanel *panel, int slot, const QString &id)
    {
        panel->findChild<QToolButton *>("equipmentSlot" + QString::number(slot))->click();
        auto *list = panel->findChild<QListWidget *>("equipmentChoices");
        for (int row = 0; row < list->count(); ++row) {
            auto *candidate = list->item(row);
            if (candidate->data(Qt::UserRole).toJsonObject().value("id") != id) continue;
            list->setCurrentItem(candidate);
            emit list->itemClicked(candidate);
            return true;
        }
        return false;
    }

    static void Unequip(EquipmentPanel *panel, int slot)
    {
        panel->findChild<QToolButton *>("equipmentSlot" + QString::number(slot))->click();
        panel->findChild<QPushButton *>("clearEquipment")->click();
    }

private slots:

    void initTestCase()
    {
        QVERIFY(settingsDirectory.isValid());
        QApplication::setQuitOnLastWindowClosed(false);
        QCoreApplication::setOrganizationName(QStringLiteral("JX3DPS-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("Workbench"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
        Resources::InitResources();
        QApplication::setFont(Resources::Font());
        QApplication::setStyle(new DarkStyle());
    }

    void init() { QSettings().clear(); }

    void releasesUseNumericTagsAndMatchTheDesktopPackage()
    {
        using Updater = desktop::ReleaseUpdater;
        QVERIFY(Updater::NumericVersion("v5.42.261123.100") > Updater::NumericVersion("5.42.261123.99"));
        QVERIFY(Updater::NumericVersion("5.42.261123.100-rc1").isNull());
        const QString tag = "5.42.261123.100";
        auto asset = [&](const QString &name) {
            return QJsonObject{{"name", name}, {"digest", "sha256:" + QString(64, 'a')}, {"size", 100},
                               {"browser_download_url", "https://github.com/Nowaterisenough/JX3DPS/releases/download/" + tag + '/' + name}};
        };
        auto gcc = asset("JX3DPS-windows-x86_64-gcc-16.3.0.zip");
        auto msvc = asset("JX3DPS-windows-x86_64-msvc-19.5.zip");
        QJsonObject release{{"tag_name", tag}, {"body", "修复木桩模拟"}, {"assets", QJsonArray{msvc, gcc}}};
        auto selected = Updater::ReadRelease(release, "windows-x86_64-gcc");
        QCOMPARE(selected.package.fileName(), gcc["name"].toString());
        QCOMPARE(selected.notes, QStringLiteral("修复木桩模拟"));
        release["body"] = "修复木桩模拟\n## 各心法批跑耗时\n\n![图表](https://example.org/chart.png)";
        QCOMPARE(Updater::ReadRelease(release, "windows-x86_64-gcc").notes, QStringLiteral("修复木桩模拟"));
        gcc.remove("digest");
        release["assets"] = QJsonArray{msvc, gcc};
        QVERIFY(Updater::ReadRelease(release, "windows-x86_64-gcc").package.isEmpty());
        release["prerelease"] = true;
        QVERIFY(Updater::ReadRelease(release, "windows-x86_64-msvc").tag.isEmpty());
    }

    void releasePreferences()
    {
        Workbench window;
        window.show();
        window.findChild<QPushButton *>("nav_settings")->click();
        window.findChild<QPushButton *>("nav_about")->click();
        auto *check = window.findChild<QAbstractButton *>("autoCheckUpdates");
        auto *interval = window.findChild<QComboBox *>("checkInterval");
        auto *autoDownload = window.findChild<QAbstractButton *>("autoDownloadUpdate");
        auto *channel = window.findChild<QComboBox *>("updateChannel");
        auto *when = window.findChild<QComboBox *>("showNotesWhen");
        auto *badge = window.findChild<QToolButton *>("updateBadge");
        QVERIFY(check && interval && autoDownload && channel && when && badge);
        QVERIFY(!badge->isVisible() && check->isChecked() && !autoDownload->isChecked());
        QVERIFY(window.findChild<QToolButton *>("showReleaseNotes")->isVisible());
        QCOMPARE(interval->currentData().toString(), QStringLiteral("360"));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QTest::qWait(180);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-updates.png"));
        }
        interval->setCurrentIndex(0);
        when->setCurrentIndex(1);
        check->click();
        channel->setCurrentIndex(2);
        QVERIFY(!interval->isEnabled() && !autoDownload->isEnabled());
        QCOMPARE(QSettings().value("updates/interval").toInt(), 30);
        QCOMPARE(QSettings().value("updates/when").toString(), QStringLiteral("after"));
        QCOMPARE(QSettings().value("updates/channel").toString(), QStringLiteral("stable"));
        QVERIFY(!QSettings().value("updates/autoCheck").toBool());
    }

    void skillIconsForAllSchools()
    {
        for (const auto &book : rt::season50::Books()) {
            const auto school = desktop::SchoolFromId(desktop::Text(book.code));
            const auto emblem = desktop::GameIcon(school, desktop::ClassName(school)).pixmap(32).toImage();
            QVERIFY(!emblem.isNull());
            const auto catalog = book.Catalog();
            for (std::size_t i = 0; i < catalog.skills.size(); ++i) {
                const auto name = desktop::DisplayName(catalog.ActionName(i));
                const auto icon = desktop::GameIcon(school, name).pixmap(32).toImage();
                const auto label = desktop::ClassName(school) + " / " + name;
                QVERIFY2(!icon.isNull() && icon != emblem, qPrintable(label));
            }
        }
        const auto verify = [](const char *code, const char *name, int id) {
            const auto school = desktop::SchoolFromId(QString::fromUtf8(code));
            QCOMPARE(desktop::GameIcon(school, QString::fromUtf8(name)).pixmap(32).toImage(),
                     desktop::GameIcon(id).pixmap(32).toImage());
        };
        verify("axzy", "流血(持续伤害)", 647);
        verify("fsj", "流血(DOT)", 6323);
        verify("hjy", "临源·一", 21978);
        verify("tx", "一彻", 28307);
        verify("mw", "神兵·羽", 7180);
        QWidget owner;
        QVERIFY(desktop::SkillDamageIcon(desktop::Specialization::TAI_XU, "未收录技能", &owner, 28).isNull());
    }

    void season50Fight()
    {
        Workbench window;
        auto     *options = window.findChild<SimulationOptions *>();
        auto     *school  = options->findChild<QComboBox *>("specialization");
        QVERIFY(school);
        QCOMPARE(school->count(), static_cast<int>(rt::season50::Books().size()));
        QVERIFY(!window.findChild<QToolButton *>("openSeason50"));
        for (int i = 0; i < school->count(); ++i) {
            school->setCurrentIndex(i);
            const auto cfg = options->Config();
            QCOMPARE(desktop::Text(cfg.book->code), school->currentData().toString());
            QCOMPARE(cfg.target.level, 54);
            QVERIFY(!school->itemText(i).contains(QStringLiteral("悟")));
            auto *editor = window.findChild<MacroEditor *>("macroEditor");
            QCOMPARE(editor->toPlainText(), desktop::DefaultMacro(options->Specialization()));
            QVERIFY(!editor->toPlainText().startsWith("# https://"));
            const auto compiled =
                rt::MacroCompiler::Compile(editor->toPlainText().toStdString(), desktop::MacroOptions(options->Specialization()));
            QVERIFY(compiled.second.empty());
            auto                            rules = desktop::MakeRules(cfg);
            rt::Simulation<decltype(rules)> sim(compiled.first.program, rules);
            sim.Start(320, rt::IterationSeed(42, 0));
            sim.Run();
            QVERIFY(sim.TotalDamage() > 0);
            const rt::BatchOptions options{ 1, 42, 320, 1, 4096, 8192 };
            auto                   handle = JX3DPS::engine::Create();
            auto batch = JX3DPS::engine::Batch(handle.get(), cfg, cfg.book->default_macro, options, true);
            QCOMPARE(batch.primary.mean_damage, double(sim.TotalDamage()));
            struct Reference {
                std::string_view code, skill;
                int              frames, hits;
            };

            constexpr Reference rotations[] = {
                { "lhj", "振翅图南",  4782, 1023 }, // 驾鸾默认宏，298.875 秒的对照木桩
                { "axzy", "龙牙", 4806, 81 },
                { "axzy", "战八方·一", 4806, 13 }, // 四战意骑御时优先于穿云，后两段各一次。
                { "axzy", "战八方·二三", 4806, 26 },
                { "baj", "破釜沉舟", 4809, 85 },
                { "wf",  "无方中和",  4813, 407 },
                { "xcj", "灼烧(DOT)", 2955, 100 },
                { "yjj", "果报",      4813, 71  },
                { "dj",  "蝎心",      4378, 146 },
                { "bxj", "玳弦急曲",  4791, 371 }
            };
            for (const auto &reference : rotations) {
                if (cfg.book->code != reference.code) {
                    continue;
                }
                sim.Start(reference.frames, rt::IterationSeed(42, 0));
                sim.Run();
                const auto count = std::ranges::count_if(sim.Log().Intents(), [&](const auto &h) {
                    return cfg.book->skills[h.skill].name == reference.skill;
                });
                QCOMPARE(count, reference.hits);
            }
        }
        school->setCurrentIndex(school->findData("mw"));
        QCOMPARE(options->Config().book->code, std::string_view("mw"));
    }

    void iconAccentExtraction()
    {
        namespace theme = desktop::theme;
        QCOMPARE(theme::IconAccent(QImage{}), theme::DefaultAccent());
        QImage gray(64, 64, QImage::Format_ARGB32);
        gray.fill(QColor("#999999"));
        QCOMPARE(theme::IconAccent(gray), theme::DefaultAccent());
        for (const QColor SOURCE : { QColor("#ed3020"), QColor("#20b060"), QColor("#244add"), QColor("#e4b020") }) {
            QImage image(64, 64, QImage::Format_ARGB32);
            image.fill(qRgba(255, 0, 255, 0));
            QPainter painter(&image);
            painter.fillRect(QRect(4, 4, 56, 56), QColor("#080808"));
            painter.fillRect(QRect(8, 8, 48, 48), SOURCE);
            painter.fillRect(QRect(24, 24, 16, 16), Qt::white);
            painter.end();
            const auto accent   = theme::IconAccent(image);
            const auto DISTANCE = std::abs(accent.hslHueF() - SOURCE.hslHueF());
            QVERIFY(std::min(DISTANCE, 1 - DISTANCE) < .02);
            QCOMPARE(theme::IconAccent(image), accent);
            QVERIFY(theme::Contrast(accent, QColor(theme::Surface)) >= 3);
            const auto COLORS = theme::MakeAccentColors(accent);
            for (const auto &background : { COLORS.normal, COLORS.hover, COLORS.pressed }) {
                QVERIFY(theme::Contrast(background, COLORS.text) >= 4.5);
            }
        }
        const auto TAI_XU = theme::IconAccent(desktop::GameIcon(8484).pixmap(QSize(64, 64), 1.0).toImage());
        const auto MO_WEN = theme::IconAccent(desktop::GameIcon(8501).pixmap(QSize(64, 64), 1.0).toImage());
        QVERIFY(TAI_XU != MO_WEN);
        QVERIFY(TAI_XU != theme::DefaultAccent() && MO_WEN != theme::DefaultAccent());
        qInfo().noquote() << "Icon-derived accents:" << TAI_XU.name() << MO_WEN.name();
    }

    void specializationThemeTracksIcon()
    {
        namespace theme = desktop::theme;
        Workbench window;
        window.resize(1206, 860);
        window.show();
        auto       *choice  = window.findChild<QComboBox *>("specialization");
        const auto *options = window.findChild<SimulationOptions *>();
        auto       *start   = window.findChild<QToolButton *>("startButton");
        auto       *editor  = window.findChild<MacroEditor *>("macroEditor");
        editor->appendPlainText(QStringLiteral("\n# 保留主题切换前的宏"));
        editor->SetBreakpoint(1, true);
        const auto SOURCE   = editor->toPlainText();
        const auto snapshot = options->Snapshot();
        const auto EXPECTED = [&](int index) {
            return theme::IconAccent(choice->itemIcon(index).pixmap(QSize(64, 64), 1.0).toImage());
        };
        const auto PIXEL = [](QWidget *widget, QPoint point) {
            const auto IMAGE = widget->grab().toImage();
            return IMAGE.pixelColor(qRound(point.x() * IMAGE.devicePixelRatio()), qRound(point.y() * IMAGE.devicePixelRatio()));
        };
        for (const int INDEX : { 0, 1, 0 }) {
            choice->setCurrentIndex(INDEX);
            QTest::qWait(100);
            const auto accent = EXPECTED(INDEX);
            QCOMPARE(theme::AccentColor(&window), accent);
            QCOMPARE(theme::AccentColor(start), accent);
            QCOMPARE(start->palette().color(QPalette::Accent), accent);
            QVERIFY(!window.styleSheet().contains("#a8b3ff"));
            start->setAttribute(Qt::WA_UnderMouse, false);
            QCOMPARE(PIXEL(start, QPoint(10, start->height() / 2)), QColor(accent.name()));
            choice->clearFocus();
            choice->setAttribute(Qt::WA_UnderMouse, false);
            QVERIFY(PIXEL(choice, QPoint(1, choice->height() / 2)) != QColor(accent.name()));
            auto *field = window.findChild<QLineEdit *>("seed");
            field->setFocus();
            QCoreApplication::processEvents();
            if (field->hasFocus()) QCOMPARE(PIXEL(field, QPoint(0, field->height() / 2)), QColor(accent.name()));
            auto *progress = window.findChild<QProgressBar *>("batchProgress");
            progress->setValue(750);
            QCOMPARE(PIXEL(progress, QPoint(10, progress->height() / 2)), QColor(accent.name()));
            const auto STABLE = options->Snapshot();
            window.findChild<QToolButton *>("openEquipment")->click();
            auto *equipment = window.findChild<QDialog *>("equipmentDialog");
            QTRY_VERIFY(equipment->isVisible());
            QCOMPARE(theme::AccentColor(equipment), accent);
            QCOMPARE(equipment->palette().color(QPalette::Accent), accent);
            equipment->close();
            choice->showPopup();
            QTRY_VERIFY(choice->view()->isVisible());
            QCOMPARE(theme::AccentColor(choice->view()), accent);
            QCOMPARE(choice->view()->palette().color(QPalette::Accent), accent);
            choice->hidePopup();
            QCOMPARE(options->Snapshot(), STABLE);
            QCOMPARE(QColor(theme::Success), QColor("#6fd99b"));
            QCOMPARE(QColor(theme::Error), QColor("#f08078"));
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                QTest::qWait(desktop::motion::SlideMs + 40);
                QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                           QStringLiteral("-theme-class%1.png").arg(INDEX)));
            }
        }
        QCOMPARE(editor->toPlainText(), SOURCE);
        QVERIFY(editor->GetBreakpoints().contains(1));
        QCOMPARE(options->Snapshot(), snapshot);

        // Follow the artwork actually displayed by the selector, not a hard-coded class/color mapping.
        const auto ORIGINAL = choice->itemIcon(0);
        QPixmap    changed(64, 64);
        changed.fill(QColor("#e15f27"));
        choice->setItemIcon(0, QIcon(changed));
        choice->setCurrentIndex(1);
        choice->setCurrentIndex(0);
        QCOMPARE(theme::AccentColor(&window), theme::IconAccent(changed.toImage()));
        choice->setItemIcon(0, ORIGINAL);
        choice->setCurrentIndex(1);
        choice->setCurrentIndex(0);

        const auto FIRST_ACCENT = theme::AccentColor(&window);
        choice->setCurrentIndex(1);
        options->SaveSettings();
        choice->setCurrentIndex(0);
        Workbench restored;
        QCOMPARE(restored.findChild<QComboBox *>("specialization")->currentIndex(), 1);
        QCOMPARE(theme::AccentColor(&restored), EXPECTED(1));
        QCOMPARE(theme::AccentColor(&window), FIRST_ACCENT);
        QCOMPARE(theme::AccentColor(start), FIRST_ACCENT);
    }

    void gameAttributeOrderAndEquipmentTalents()
    {
        Workbench window;
        QVERIFY(!window.findChild<QSpinBox *>("surplus"));
        QVERIFY(!window.findChild<QWidget *>("gameAttributeRow_surplus"));
        QVERIFY(!window.findChild<QWidget *>("gameAttributeGainRow_surplus"));
        window.resize(1206, 860);
        window.show();
        QTest::qWait(100);
        auto *options         = window.findChild<SimulationOptions *>();
        auto *attribute_panel = window.findChild<QWidget *>("gameAttributePanel");
        auto *gains_panel     = window.findChild<QWidget *>("attributeGainsModule");
        QVERIFY(attribute_panel && gains_panel);
        QVERIFY(std::abs(attribute_panel->width() * 48 - gains_panel->width() * 52) <= 100);
        for (const auto *panel : { attribute_panel, gains_panel }) {
            const auto *title  = panel->findChild<QLabel *>("attributeModuleTitle");
            const auto *header = panel->findChild<QWidget *>("attributeModuleHeader");
            const auto *body   = panel->findChild<QWidget *>("attributeModuleBody");
            QVERIFY(title && header && body);
            QVERIFY(!panel->findChild<QWidget *>("attributeModuleDivider"));
            QVERIFY(!body->isAncestorOf(title));
            QVERIFY(header->geometry().bottom() < body->geometry().top());
            QVERIFY(body->property("statModule").toBool());
            QVERIFY(!panel->property("statModule").toBool());
            QVERIFY(title->font().pixelSize() > window.findChild<QLabel *>("gameAttributeValue_attack")->font().pixelSize());
            QVERIFY(title->font().weight() >= QFont::DemiBold);
            const auto *first_row =
                panel->findChild<QWidget *>(panel == attribute_panel ? "gameAttributeRow_major" : "gameAttributeGainRow_major");
            QVERIFY(body->isAncestorOf(first_row));
            QVERIFY(first_row->mapTo(body, QPoint()).y() >= 6);
        }
        for (const auto *name : { "runSettings", "permanentPanel" }) {
            const auto *box = window.findChild<QGroupBox *>(QString::fromLatin1(name));
            QVERIFY(box);
            QStyleOptionGroupBox option;
            option.initFrom(box);
            option.text          = box->title();
            option.textAlignment = Qt::AlignLeft;
            option.subControls   = QStyle::SC_GroupBoxFrame | QStyle::SC_GroupBoxLabel;
            const auto TITLE = box->style()->subControlRect(QStyle::CC_GroupBox, &option, QStyle::SC_GroupBoxLabel, box);
            const auto FRAME = box->style()->subControlRect(QStyle::CC_GroupBox, &option, QStyle::SC_GroupBoxFrame, box);
            QVERIFY2(TITLE.bottom() < FRAME.top(), name);
        }
        QVERIFY(!window.findChild<QTabWidget *>("attributeTabs"));
        QVERIFY(gains_panel->mapTo(&window, QPoint()).x() >
                attribute_panel->mapTo(&window, attribute_panel->rect().topRight()).x());
        const auto CAPTURE_PAIR = [&](const QString &suffix) {
            if (!qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                return;
            }
            const QRect left(attribute_panel->mapTo(&window, QPoint()), attribute_panel->size());
            const QRect right(gains_panel->mapTo(&window, QPoint()), gains_panel->size());
            QVERIFY(window.grab(left.united(right)).save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + suffix));
        };
        int previous_y = -1;
        for (int i = 0; std::cmp_less(i, desktop::GameAttributeRows.size()); ++i) {
            const auto  KEY      = QString::fromLatin1(desktop::GameAttributeRows[i].key);
            const auto *row      = window.findChild<QWidget *>("gameAttributeRow_" + KEY);
            const auto *value    = window.findChild<QLabel *>("gameAttributeValue_" + KEY);
            const auto *gain_row = window.findChild<QWidget *>("gameAttributeGainRow_" + KEY);
            QVERIFY(row && value && gain_row);
            auto *label = gain_row->findChild<QLabel *>("gameAttributeGainName_" + KEY);
            QVERIFY(label && label->isVisible());
            QVERIFY(label->text().isEmpty());
            QCOMPARE(gain_row->accessibleName(), desktop::GameAttributeName(i, desktop::Specialization::TAI_XU) + "收益");
            QCOMPARE(row->property("attributeKey"), gain_row->property("attributeKey"));
            QCOMPARE(row->mapTo(&window, row->rect().center()).y(), gain_row->mapTo(&window, gain_row->rect().center()).y());
            QCOMPARE(row->height(), gain_row->height());
            QVERIFY(row->y() > previous_y);
            previous_y = row->y();
            QCOMPARE(row->findChildren<QLabel *>().first()->text(), desktop::GameAttributeName(i, desktop::Specialization::TAI_XU));
            QVERIFY(value->alignment().testFlag(Qt::AlignRight));
            const auto *base = row->findChild<QLabel *>("gameAttributeBase_" + KEY);
            QVERIFY(base && base->isVisible());
            QVERIFY(base->geometry().right() < value->x());
            QVERIFY(value->width() >= value->fontMetrics().horizontalAdvance(value->text()) + value->contentsMargins().right());
            QCOMPARE(value->geometry().right(), row->rect().right());
        }
        const auto *import           = window.findChild<QPushButton *>("importAttributes");
        const auto *calculate_button = window.findChild<QToolButton *>("calculateInlineGains");
        auto *editDialog = window.findChild<QDialog *>("attributeValueEditor");
        QVERIFY(editDialog->isAncestorOf(import));
        QVERIFY(editDialog->findChild<QToolButton *>("openEquipment"));
        QCOMPARE(calculate_button->defaultAction(), options->GainsAction());
        QVERIFY(import->property("moduleAction").toBool());
        QVERIFY(calculate_button->property("magpieCheckable").toBool());
        QVERIFY(calculate_button->isCheckable());
        QCOMPARE(window.findChild<QLabel *>("gameAttributeGain_major")->text(), QStringLiteral("—"));
        QCOMPARE(window.findChild<QLabel *>("gameAttributeGain_hit")->text(), QStringLiteral("—"));
        QVERIFY(window.findChild<QLabel *>("gameAttributeGainChange_attack")->text().isEmpty());
        auto       *attribute_row = window.findChild<QWidget *>("gameAttributeRow_critical");
        auto       *gain_row      = window.findChild<QWidget *>("gameAttributeGainRow_critical");
        QEnterEvent enter(QPointF(3, 3), QPointF(3, 3), QPointF(attribute_row->mapToGlobal(QPoint(3, 3))));
        QCoreApplication::sendEvent(attribute_row, &enter);
        QVERIFY(attribute_row->property("comparisonHighlighted").toBool());
        QVERIFY(gain_row->property("comparisonHighlighted").toBool());
        CAPTURE_PAIR(QStringLiteral("-attribute-hover.png"));
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(attribute_row, &leave);
        QVERIFY(!attribute_row->property("comparisonHighlighted").toBool());
        QVERIFY(!gain_row->property("comparisonHighlighted").toBool());
        QCoreApplication::sendEvent(gain_row, &enter);
        QVERIFY(attribute_row->property("comparisonHighlighted").toBool());
        QVERIFY(gain_row->property("comparisonHighlighted").toBool());
        window.findChild<QToolButton *>("focusMacro")->click();
        QVERIFY(!attribute_row->property("comparisonHighlighted").toBool());
        QVERIFY(!gain_row->property("comparisonHighlighted").toBool());
        window.findChild<QToolButton *>("focusMacro")->click();
        QCoreApplication::processEvents();
        const auto &base = options->Config().attributes;
        QCOMPARE(window.findChild<QLabel *>("gameAttributeValue_attack")->text(), QLocale(QLocale::English).toString(base.attack_base + base.attack_by_class));
        QCOMPARE(window.findChild<QLabel *>("gameAttributeValue_hit")->text(), QStringLiteral("100.00%"));
        CAPTURE_PAIR(QStringLiteral("-attribute-layout.png"));
        window.findChild<QPushButton *>("editGameAttributes")->click();
        auto *editor = window.findChild<QDialog *>("attributeValueEditor");
        QTRY_VERIFY(editor->isVisible());
        QVERIFY(import->isVisible());
        QVERIFY(editor->findChild<QToolButton *>("openEquipment")->isVisible());
        auto *attack = window.findChild<QSpinBox *>("attackBase");
        QVERIFY(attack->isVisible());
        attack->setValue(20000);
        QTRY_COMPARE(window.findChild<QLabel *>("gameAttributeValue_attack")->text(), QLocale(QLocale::English).toString(20000 + base.attack_by_class));
        editor->close();
        for (const QSize SIZE : { QSize(1206, 860), QSize(1120, 820) }) {
            window.resize(SIZE);
            for (const int specialization : { 0, 1 }) {
                window.findChild<QComboBox *>("specialization")->setCurrentIndex(specialization);
                const auto BEFORE = options->Snapshot();
                window.findChild<QToolButton *>("openEquipment")->click();
                auto *equipment = window.findChild<QDialog *>("equipmentDialog");
                QTRY_VERIFY(equipment->isVisible());
                QVERIFY(equipment->isWindow());
                QVERIFY(!equipment->isModal());
                QTest::qWait(100);
                QVERIFY(attribute_panel->isVisible());
                QVERIFY(gains_panel->isVisible());
                QVERIFY(window.findChild<QWidget *>("configurationTabs")->isVisible());
                const auto *talents = window.findChild<QWidget *>(QStringLiteral("talents%1").arg(specialization));
                for (int tier = 1; tier <= 9; ++tier) {
                    const auto *button = talents->findChild<QToolButton *>(QStringLiteral("talentTier%1").arg(tier));
                    QVERIFY(button->isVisible());
                    QVERIFY(button->visibleRegion().contains(button->rect()));
                }
                QCOMPARE(options->Snapshot(), BEFORE);
                if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                    QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                               QStringLiteral("-equipment-talents-%1-class%2.png").arg(SIZE.width()).arg(specialization)));
                }
                if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                    QVERIFY(equipment->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                                   QStringLiteral("-equipment-window-class%1.png").arg(specialization)));
                }
                equipment->close();
            }
        }
        SimulationResult fixture;
        fixture.options.duration   = 16;
        fixture.options.iterations = 1;
        fixture.stats.Add(1000, 0);
        fixture.gainsRequested = true;
        for (int i = 7; i >= 0; --i) {
            rt::BatchStats stats;
            stats.Add(1000 + ((i + 1) * 100), 0);
            fixture.gains.push_back({ desktop::AttributeGainName(i), 100, stats });
        }
        QTableWidget gains(0, 3);
        desktop::FillGameGainTable(&gains, fixture, desktop::Specialization::MO_WEN, false);
        QCOMPARE(gains.rowCount(), 9);
        QCOMPARE(fixture.ActiveGainsCompleted(), 7);
        QVERIFY(fixture.Complete());
        for (int i = 0; i < gains.rowCount(); ++i) {
            QCOMPARE(gains.item(i, 0)->text(), desktop::GameAttributeName(i, desktop::Specialization::MO_WEN));
            QCOMPARE(gains.item(i, 0)->data(Qt::UserRole).toString(), QString::fromLatin1(desktop::GameAttributeRows[i].key));
        }
        QCOMPARE(gains.item(0, 2)->text(), QStringLiteral("暂未支持"));
        QCOMPARE(gains.item(2, 2)->text(), QStringLiteral("固定命中"));
        QCOMPARE(gains.item(5, 1)->text(), QStringLiteral("7.00"));
        QCOMPARE(gains.item(6, 1)->text(), QStringLiteral("4.00"));
        QCOMPARE(gains.item(8, 1)->text(), QStringLiteral("8.00"));
        options->SetAttributeGainResult(fixture);
        QVERIFY(window.findChild<QLabel *>("gameAttributeGainName_major")->text().isEmpty());
        QCOMPARE(window.findChild<QLabel *>("gameAttributeGainName_haste")->text(), QStringLiteral("+100"));
        QVERIFY(window.findChild<QLabel *>("gameAttributeGainName_haste")->isVisible());
        QVERIFY(window.findChild<QLabel *>("gameAttributeGain_haste")->isVisible());
        attack->setValue(21000);
        QTRY_COMPARE(window.findChild<QLabel *>("gameAttributeGain_haste")->text(), QStringLiteral("—"));
        QVERIFY(window.findChild<QLabel *>("gameAttributeGain_haste")->isVisible());
        window.findChild<QSpinBox *>("iterations")->setValue(8);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(10);
        const auto *calculate = window.findChild<QToolButton *>("calculateInlineGains");
        window.findChild<QToolButton *>("calculateInlineGains")->click();
        window.findChild<QToolButton *>("startButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(calculate->isEnabled(), 10000);
        QVERIFY(window.findChild<QLabel *>("gameAttributeGain_haste")->text() != QStringLiteral("—"));
        QTest::qWait(320);
        QVERIFY(window.findChild<QLabel *>("gameAttributeGain_haste")->isVisible());
        CAPTURE_PAIR(QStringLiteral("-attribute-gains.png"));
        window.findChild<QToolButton *>("openEquipment")->click();
        QVERIFY(window.close());
        QVERIFY(!window.findChild<QDialog *>("equipmentDialog")->isVisible());
    }

    void permanentPanelPreview()
    {
        Workbench window;
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *school  = options->findChild<QComboBox *>("specialization");
        for (auto code : { "tx", "mw", "tlgd" }) {
            school->setCurrentIndex(school->findData(code));
            auto  spec  = options->Specialization();
            auto *combo = options->findChild<QComboBox *>(
                "permanent/" +
                QString(code == std::string_view("tx")   ? "外功"
                        : code == std::string_view("mw") ? "内功"
                                                         : "天罗诡道") +
                "/食品增强");
            QVERIFY(combo && combo->isVisible());
            int crit = 0;
            for (int i = 1; i < combo->count(); ++i) {
                if (combo->itemData(i).toJsonObject().contains("crit")) {
                    crit = i;
                    break;
                }
            }
            QVERIFY(crit);
            combo->setCurrentIndex(crit);
            const auto baseCrit = desktop::School(spec).default_attributes.crit;
            QCOMPARE(options->Config().attributes.crit, baseCrit + combo->itemData(crit).toJsonObject()["crit"].toInt());
            auto *panel = window.findChild<QWidget *>("gameAttributePanel");
            auto *mode = panel->findChild<QTabBar *>("permanentsInPanel");
            QVERIFY(mode && mode->isVisible());
            QCOMPARE(mode->tabText(0), QStringLiteral("增益前"));
            QCOMPARE(mode->tabText(1), QStringLiteral("增益后"));
            mode->setCurrentIndex(0);
            QCoreApplication::processEvents();
            const auto baseText = QString::number(100. * baseCrit / (9.609 * 990), 'f', 2) + "%";
            QCOMPARE(window.findChild<QLabel *>("gameAttributeValue_critical")->text(), baseText);
            mode->setCurrentIndex(1);
            QCoreApplication::processEvents();
            QVERIFY(window.findChild<QLabel *>("gameAttributeValue_critical")->text() != baseText);
        }
    }

    void newSchoolWorkbench()
    {
        Workbench window;
        window.resize(1206, 860);
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *school = options->findChild<QComboBox *>("specialization");
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *panel = options->findChild<EquipmentPanel *>();
        auto *dialog = options->findChild<QDialog *>("equipmentDialog");
        const auto snapshot = options->Snapshot();
        QCOMPARE(school->count(), 23);
        struct Sample {
            const char *code;
            const char *school;
            int weapon;
            const char *active;
            const char *attack;
        };
        for (auto [code, name, weapon, active, attack] : {
                 Sample{"wsj", "问水诀", 47879, "京江北誓", "云飞玉皇"},
                 Sample{"jyj", "惊羽诀", 47877, "烛钧", "追命箭"},
                 Sample{"ylj", "隐龙诀", 47889, "绝翳曜明", "寂洪荒"}}) {
            const int index = school->findData(code);
            QVERIFY(index >= 0);
            school->setCurrentIndex(index);
            QCoreApplication::processEvents();
            const auto spec = options->Specialization();
            QVERIFY(!school->itemIcon(index).pixmap(32).isNull());
            QCOMPARE(desktop::ClassName(spec), QString::fromUtf8(name));
            QVERIFY(editor->toPlainText().contains(QString::fromUtf8(attack)));
            QVERIFY(!desktop::GameIcon(spec, QString::fromUtf8(attack)).isNull());
            QCOMPARE(options->Config().talents.size(), 9u);
            QVERIFY(!options->Config().recipes.empty());
            options->ShowEquipment();
            QVERIFY(Wear(panel, 10, "weapons_" + QString::number(weapon)));
            QVERIFY(options->IsItemEnabled(QString::fromUtf8(active)));
            const auto cfg = options->Config();
            if (cfg.book->code == "wsj") {
                for (auto attack : {"莺鸣柳", "啸日", "云栖松", "峰插云景", "四季剑法", "九皋鹤野·落剑"})
                    QVERIFY2(!desktop::GameIcon(spec, QString::fromUtf8(attack)).isNull(), attack);
                QVERIFY(options->IsItemEnabled("霜塞南还"));
                QCOMPARE(cfg.attributes.weapon, 357);
                QCOMPARE(cfg.attributes.light_weapon_gap, 125);
                const auto *details = panel->findChild<QTextBrowser *>("equipmentCandidateDetails");
                QVERIFY(details->toPlainText().contains("重剑") && details->toPlainText().contains("轻剑"));
                if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT"))
                    QVERIFY(dialog->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-swords.png"));
            }
            const auto program = rt::MacroCompiler::Compile(cfg.book->default_macro, desktop::MacroOptions(spec));
            QVERIFY(program.second.empty());
            const rt::BatchOptions batch{8, 42, 4800, 2, 65536, 131072};
            auto handle = JX3DPS::engine::Create();
            const auto result = JX3DPS::engine::Batch(handle.get(), cfg, cfg.book->default_macro, batch, true);
            const auto direct = rt::RunBatch(program.first.program, batch, desktop::MakeRules(cfg));
            QCOMPARE(result.primary.checksum, direct.checksum);
            QVERIFY(direct.mean_damage > 0);
            Unequip(panel, 10);
            QVERIFY(!options->IsItemEnabled(QString::fromUtf8(active)));
            dialog->close();
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                QCoreApplication::processEvents();
                QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-" + code + ".png"));
            }
        }

        auto old = snapshot;
        auto talents = old["talents"].toObject();
        auto values = old["values"].toObject();
        for (const auto &code : {QStringLiteral("wsj"), QStringLiteral("jyj"), QStringLiteral("ylj")}) {
            talents.remove(code);
            for (const auto &key : values.keys())
                if (key.startsWith("recipe/" + code + "/")) values.remove(key);
        }
        old["talents"] = talents;
        old["values"] = values;
        QString error;
        QVERIFY2(options->RestoreSnapshot(old, error), qPrintable(error));
        QCOMPARE(options->Snapshot(), snapshot);
    }

    void schoolPresetsFollowSelection()
    {
        SimulationOptions options;
        auto *school = options.findChild<QComboBox *>("specialization");
        auto *attack = options.findChild<QSpinBox *>("attackBase");
        for (int i = 0; i < school->count(); ++i) {
            school->setCurrentIndex(i);
            const auto cfg = options.Config();
            const auto &book = *cfg.book;
            QCOMPARE(cfg.attributes.attack_base, book.default_attributes.attack_base);
            QCOMPARE(cfg.attributes.attack_by_class, book.default_attributes.attack_by_class);
            QCOMPARE(cfg.attributes.crit, book.default_attributes.crit);
            QCOMPARE(cfg.attributes.strain, book.default_attributes.strain);
            QVERIFY(std::ranges::is_permutation(cfg.recipes, book.default_recipes));
            QVERIFY(std::ranges::is_permutation(cfg.talents, book.default_talents));
            QVERIFY(cfg.equipment.empty()); // Empty slots never inherit an equipment proc.
        }
        school->setCurrentIndex(school->findData("mw"));
        attack->setValue(12345);
        const auto saved = options.Snapshot();
        school->setCurrentIndex(school->findData("tx"));
        QCOMPARE(attack->value(), 8784);
        QString error;
        QVERIFY2(options.RestoreSnapshot(saved, error), qPrintable(error));
        QCOMPARE(attack->value(), 12345);
        school->setCurrentIndex(school->findData("tx"));
        school->setCurrentIndex(school->findData("mw"));
        QCOMPARE(attack->value(), 12345);
    }

    void snapshotsTrackEditsBeforeRepaint()
    {
        SimulationOptions options;
        const auto original = options.Snapshot();
        auto *attack = options.findChild<QSpinBox *>("attackBase");
        auto *seed = options.findChild<QLineEdit *>("seed");
        auto *flow = options.findChild<CodeEditor *>("flowMacroEditor");
        auto *food = options.findChild<QComboBox *>("permanent/外功/食品增强");
        QVERIFY(attack && seed && flow && food);
        attack->setValue(9017);
        seed->setText(QStringLiteral("18446744073709551615"));
        food->setCurrentIndex(1);
        flow->setPlainText(QStringLiteral("/set_target distance=9"));
        QCheckBox *recipe = nullptr;
        for (auto *box : options.findChildren<QCheckBox *>()) {
            if (box->objectName().startsWith("recipe/tx/") && box->isChecked()) recipe = box;
        }
        QVERIFY(recipe);
        recipe->setChecked(false);
        QVERIFY(!options.IsItemEnabled("风·灭虚"));
        const auto edited = options.Snapshot();
        const auto values = edited["values"].toObject();
        QCOMPARE(values["attackBase"].toInt(), 9017);
        QCOMPARE(values["seed"].toString(), seed->text());
        QCOMPARE(values["distance"].toDouble(), 9.);
        QCOMPARE(values[food->objectName()].toInt(), 1);
        QCOMPARE(values[recipe->objectName()], QJsonValue(false));
        QVERIFY(std::ranges::none_of(values.keys(), [](const auto &key) { return key.startsWith("equipment/"); }));
        QCOMPARE(edited["flowMacro"].toString(), flow->toPlainText());
        QString error;
        QVERIFY2(options.RestoreSnapshot(original, error), qPrintable(error));
        QCOMPARE(options.Snapshot(), original);
        QVERIFY(!options.IsItemEnabled("风·灭虚"));
        QVERIFY2(options.RestoreSnapshot(edited, error), qPrintable(error));
        QCOMPARE(options.Snapshot(), edited);
        QVERIFY(!options.IsItemEnabled("风·灭虚"));
        options.findChild<QAction *>("resetConfiguration")->trigger();
        QCOMPARE(options.Snapshot(), original);
        QCoreApplication::processEvents();
        QCOMPARE(options.Snapshot(), original);
    }

    void attributeGainComparisonModes()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        window.findChild<QSpinBox *>("iterations")->setValue(4);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(10);
        QTest::qWait(100);
        auto       *options   = window.findChild<SimulationOptions *>();
        auto       *modes     = window.findChild<QTabBar *>("attributeGainMode");
        const auto *gain      = window.findChild<QLabel *>("gameAttributeGain_attack");
        auto       *calculate = window.findChild<QToolButton *>("calculateInlineGains");
        QCOMPARE(modes->count(), 2);
        QCOMPARE(modes->tabText(0), QStringLiteral("同数值"));
        QCOMPARE(modes->tabText(1), QStringLiteral("同费用"));
        QVERIFY(modes->tabToolTip(1).contains(QStringLiteral("同属性费用")));
        QVERIFY(modes->visibleRegion().contains(modes->rect()));
        for (int i = 0; i < modes->count(); ++i) {
            QVERIFY(modes->tabRect(i).width() - 18 >= QFontMetrics(modes->font()).horizontalAdvance(modes->tabText(i)));
        }
        const auto snapshot = options->Snapshot();
        const auto select   = [&](int index) {
            QTest::mouseClick(modes, Qt::LeftButton, Qt::NoModifier, modes->tabRect(index).center());
            QCOMPARE(modes->currentIndex(), index);
            QCOMPARE(options->Snapshot(), snapshot);
        };
        const auto CAPTURE = [&](const QString &suffix) {
            if (!qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                return;
            }
            QTest::qWait(desktop::motion::SlideMs + 40);
            const auto *attributes = window.findChild<QWidget *>("gameAttributePanel");
            const auto *gains      = window.findChild<QWidget *>("attributeGainsModule");
            const QRect left(attributes->mapTo(&window, QPoint()), attributes->size());
            const QRect right(gains->mapTo(&window, QPoint()), gains->size());
            QVERIFY(window.grab(left.united(right)).save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + suffix));
        };
        select(1);
        QCOMPARE(options->GainMode(), desktop::GainComparisonMode::SAME_COST);
        QCOMPARE(gain->text(), QStringLiteral("—"));
        calculate->click();
        QVERIFY(calculate->isChecked());
        QVERIFY(options->AutoCalculateGains());
        QVERIFY(calculate->isEnabled());
        QVERIFY(!window.findChild<BatchWorker *>());
        QCOMPARE(window.findChild<QTableWidget *>("resultHistory")->rowCount(), 0);
        QCOMPARE(options->Snapshot(), snapshot);
        window.findChild<QToolButton *>("startButton")->click();
        QVERIFY(!calculate->isEnabled());
        select(0); // A finishing job must not replace the newly selected comparison mode.
        QTRY_VERIFY_WITH_TIMEOUT(calculate->isEnabled(), 10000);
        QCOMPARE(gain->text(), QStringLiteral("—"));
        select(1);
        QVERIFY(gain->text() != QStringLiteral("—"));
        QVERIFY(gain->toolTip().contains(QStringLiteral("208")));
        const auto COST_VALUE = gain->text();
        CAPTURE(QStringLiteral("-same-cost.png"));
        const QTemporaryDir DIRECTORY;
        QString             error;
        const auto          PATH = DIRECTORY.filePath(QStringLiteral("cost-result.json"));
        QVERIFY(window.findChild<ResultsPanel *>()->ExportSelected(PATH, error));
        QFile report(PATH);
        QVERIFY(report.open(QIODevice::ReadOnly));
        const auto DATA = QJsonDocument::fromJson(report.readAll()).object();
        QCOMPARE(DATA.value("result").toObject().value("gainComparisonMode").toString(), QStringLiteral("same_cost"));
        QCOMPARE(DATA.value("gains").toArray()[0].toObject().value("increment").toInt(), 208);
        QCOMPARE(DATA.value("gains").toArray()[6].toObject().value("increment").toInt(), 208);
        select(0);
        QVERIFY(calculate->isChecked());
        window.findChild<QToolButton *>("startButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(calculate->isEnabled(), 10000);
        QVERIFY(gain->text() != QStringLiteral("—"));
        QVERIFY(gain->toolTip().contains(QStringLiteral("增加 100 点")));
        const auto value = gain->text();
        CAPTURE(QStringLiteral("-same-value.png"));
        select(1);
        QCOMPARE(gain->text(), COST_VALUE);
        select(0);
        QCOMPARE(gain->text(), value);
        window.findChild<MacroEditor *>("macroEditor")->appendPlainText(QStringLiteral("\n# 清除两种收益缓存"));
        QCOMPARE(gain->text(), QStringLiteral("—"));
        select(1);
        QCOMPARE(gain->text(), QStringLiteral("—"));
        QCOMPARE(QSettings().value("interface/gainComparisonMode").toInt(), 1);
        const desktop::AttributeGainsPanel RESTORED;
        QCOMPARE(RESTORED.Mode(), desktop::GainComparisonMode::SAME_COST);
        QVERIFY(RESTORED.calculate->isChecked());
    }

    void automaticGainsFollowSimulation()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        const auto *options   = window.findChild<SimulationOptions *>();
        auto       *calculate = window.findChild<QToolButton *>("calculateInlineGains");
        auto       *start     = window.findChild<QToolButton *>("startButton");
        const auto *history   = window.findChild<QTableWidget *>("resultHistory");
        window.findChild<QSpinBox *>("iterations")->setValue(4);
        window.findChild<QSpinBox *>("workers")->setValue(2);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(5);
        QTest::qWait(100);
        QVERIFY(calculate->isCheckable() && !calculate->isChecked());
        QVERIFY(!options->AutoCalculateGains());
        QTemporaryDir directory;
        const auto    report = [&]() -> QJsonObject {
            QString    error;
            const auto PATH = directory.filePath(QStringLiteral("auto-gains.json"));
            if (!window.findChild<ResultsPanel *>()->ExportSelected(PATH, error)) {
                return {};
            }
            QFile file(PATH);
            if (!file.open(QIODevice::ReadOnly)) {
                return {};
            }
            return QJsonDocument::fromJson(file.readAll()).object();
        };
        const auto RUN = [&](auto launch, quint64 requested) {
            launch();
            const auto *worker = window.findChild<BatchWorker *>();
            QVERIFY(worker);
            QCOMPARE(worker->Requested(), requested);
            QVERIFY(!calculate->isEnabled());
            QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
            QTRY_VERIFY(window.findChildren<BatchWorker *>().isEmpty());
        };
        RUN([&] { start->click(); }, 4);
        auto data = report();
        QVERIFY(!data.isEmpty());
        QVERIFY(!data.value("result").toObject().value("gainsRequested").toBool());
        QVERIFY(data.value("gains").toArray().isEmpty());
        const auto snapshot = options->Snapshot();
        const int  count    = history->rowCount();
        calculate->click();
        QTest::qWait(200);
        QVERIFY(calculate->isChecked() && options->AutoCalculateGains());
        QCOMPARE(history->rowCount(), count);
        QVERIFY(window.findChildren<BatchWorker *>().isEmpty());
        QCOMPARE(options->Snapshot(), snapshot);
        const auto EXPECTED = desktop::theme::Blend(QColor(desktop::theme::Surface), desktop::theme::AccentColor(calculate), .16);
        QVERIFY(calculate->isEnabled());
        QColor     checked_fill;
        const auto CHECKED_FILL_SETTLED = [&] {
            const auto IMAGE  = calculate->grab().toImage();
            const auto ACTUAL = checked_fill =
                IMAGE.pixelColor(qRound(3 * IMAGE.devicePixelRatio()), qRound(13 * IMAGE.devicePixelRatio()));
            return std::abs(ACTUAL.red() - EXPECTED.red()) <= 1 && std::abs(ACTUAL.green() - EXPECTED.green()) <= 1 &&
                   std::abs(ACTUAL.blue() - EXPECTED.blue()) <= 1;
        };
        QTRY_VERIFY2_WITH_TIMEOUT(
            CHECKED_FILL_SETTLED(),
            qPrintable(QStringLiteral("checked fill %1, expected %2").arg(checked_fill.name(), EXPECTED.name())),
            2000);
        RUN([&] { start->click(); }, 12);
        data = report();
        QVERIFY(data.value("result").toObject().value("gainsRequested").toBool());
        QCOMPARE(data.value("gains").toArray().size(), 8);
        QCOMPARE(data.value("gains").toArray()[0].toObject().value("increment").toInt(), 100);

        window.findChild<QTabBar *>("attributeGainMode")->setCurrentIndex(1);
        window.findChild<QToolButton *>("focusMacro")->click();
        QCoreApplication::processEvents();
        RUN([&] { window.findChild<QToolButton *>("startButton")->click(); }, 12);
        data = report();
        QCOMPARE(data.value("result").toObject().value("gainComparisonMode").toString(), QStringLiteral("same_cost"));
        QCOMPARE(data.value("gains").toArray()[0].toObject().value("increment").toInt(), 208);
        RUN([&] { window.findChild<QAction *>("singleTrace")->trigger(); }, 1);
        data = report();
        QVERIFY(data.value("result").toObject().value("trace").toBool());
        QVERIFY(!data.value("result").toObject().value("gainsRequested").toBool());
        QVERIFY(calculate->isChecked());

        window.findChild<QToolButton *>("debugButton")->setChecked(true);
        window.findChild<QAction *>("debugStart")->trigger();
        QTRY_COMPARE(window.findChild<DebugSession *>()->GetState(), DebugSession::PAUSED);
        QVERIFY(window.findChildren<BatchWorker *>().isEmpty());
        QVERIFY(calculate->isChecked() && !calculate->isEnabled());
        window.findChild<QAction *>("debugStop")->trigger();
        window.findChild<QToolButton *>("debugButton")->setChecked(false);
        window.findChild<QSpinBox *>("iterations")->setValue(1000000);
        start->click();
        QVERIFY(window.findChild<BatchWorker *>());
        QCOMPARE(window.findChild<BatchWorker *>()->Requested(), quint64(3000000));
        QVERIFY(window.findChild<QLabel *>("simulationResult")->text().contains("3000000"));
        QVERIFY(window.findChild<QProgressBar *>("batchProgress")->toolTip().contains("3000000"));
        window.findChild<QPushButton *>("cancelBatch")->click();
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
        QVERIFY(calculate->isChecked());
        data = report();
        QVERIFY(!data.value("result").toObject().value("complete").toBool());
        QVERIFY(data.value("result").toObject().value("gainsRequested").toBool());
        QVERIFY(QSettings().value("interface/autoCalculateGains").toBool());
        calculate->click();
        QVERIFY(!calculate->isChecked() && !options->AutoCalculateGains());
    }

    void magpiePressAndReleaseMotion()
    {
        QCOMPARE(desktop::motion::SlideMs, 280);
        QCOMPARE(desktop::motion::TextMs, 180);
        QCOMPARE(desktop::motion::PressMs, 140);
        desktop::SegmentedTabs tabs;
        for (const auto *name : { "Attributes", "Equipment", "Gains" }) {
            tabs.addTab(new QWidget, QString::fromLatin1(name));
        }
        tabs.resize(460, 240);
        tabs.show();
        QCoreApplication::processEvents();
        auto      *bar   = static_cast<desktop::SegmentedTabBar *>(tabs.tabBar());
        const auto first = bar->IndicatorRect();
        QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier, bar->tabRect(1).center());
        QTest::qWait(70);
        QCOMPARE(tabs.currentIndex(), 0);
        QCOMPARE(bar->IndicatorRect(), first);
        QVERIFY(bar->PressScale(1) < 1 && bar->PressScale(1) >= .96);
        QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier, QPoint(-5, -5));
        QCOMPARE(tabs.currentIndex(), 0);
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, bar->tabRect(1).center());
        QCOMPARE(tabs.currentIndex(), 1);
        QVERIFY(bar->SelectionAnimating());
        QVERIFY(!bar->KeyboardFocusVisible());
        QTest::qWait(90);
        const auto MID = bar->IndicatorRect();
        QVERIFY(MID.left() > first.left());
        tabs.setCurrentIndex(2);
        QVERIFY(std::abs(bar->IndicatorRect().left() - MID.left()) < 2);
        QTRY_VERIFY(!bar->SelectionAnimating());
        QTest::keyClick(bar, Qt::Key_Left);
        QVERIFY(bar->KeyboardFocusVisible());

        Workbench window;
        window.show();
        QTest::qWait(100);
        const auto *nav    = static_cast<desktop::NavigationStrip *>(window.findChild<QWidget *>("centeredNavigation"));
        auto       *button = static_cast<desktop::NavigationButton *>(window.findChild<QPushButton *>("nav_analysis"));
        const auto  ORIGIN = nav->IndicatorRect();
        QTest::mousePress(button, Qt::LeftButton);
        QTest::qWait(70);
        QVERIFY(button->PressScale() < 1);
        QVERIFY(window.findChild<QPushButton *>("nav_simulation")->isChecked());
        QTest::mouseRelease(button, Qt::LeftButton);
        QVERIFY(button->isChecked());
        QVERIFY(nav->SelectionAnimating());
        QVERIFY(!button->KeyboardFocusVisible());
        QTest::qWait(90);
        QVERIFY(nav->IndicatorRect().left() > ORIGIN.left());
        QTRY_VERIFY(!nav->SelectionAnimating());
    }

    void gainsStayBoundToCurrentInputs()
    {
        Workbench window;
        window.show();
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        window.findChild<QSpinBox *>("iterations")->setValue(100);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(30);
        auto *calculate = window.findChild<QToolButton *>("calculateInlineGains");
        calculate->click();
        window.findChild<QToolButton *>("startButton")->click();
        editor->appendPlainText(QStringLiteral("# 已编辑，不把上次运行的收益标成当前结果"));
        QTRY_VERIFY_WITH_TIMEOUT(calculate->isEnabled(), 10000);
        QCOMPARE(window.findChild<QLabel *>("gameAttributeGain_attack")->text(), QStringLiteral("—"));
        QCOMPARE(window.findChild<QTableWidget *>("attributeGainsTable")->rowCount(), 9);
        QVERIFY(editor->toPlainText().contains(QStringLiteral("已编辑")));
    }

    void gainsReturnOnlyForTheOriginalInputs()
    {
        Workbench window;
        window.show();
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *attack = window.findChild<QSpinBox *>("attackBase");
        auto *mode = window.findChild<QTabBar *>("attributeGainMode");
        auto *gain = window.findChild<QLabel *>("gameAttributeGain_attack");
        auto *start = window.findChild<QToolButton *>("startButton");
        auto *mean = window.findChild<QLabel *>("meanDps");
        auto *history = window.findChild<QTableWidget *>("resultHistory");
        window.findChild<QSpinBox *>("iterations")->setValue(8);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(30);
        window.findChild<QToolButton *>("calculateInlineGains")->setChecked(true);
        std::array<QString, 2> amounts;
        for (int i : {0, 1}) {
            mode->setCurrentIndex(i);
            start->click();
            QTRY_VERIFY(start->isEnabled());
            QVERIFY(gain->text() != "—");
            amounts[i] = gain->text();
        }
        const auto dps = mean->text();
        const auto base = attack->value();
        editor->appendPlainText("# 改动");
        QCOMPARE(gain->text(), QStringLiteral("—"));
        mode->setCurrentIndex(0);
        QCOMPARE(gain->text(), QStringLiteral("—"));
        editor->undo();
        QCOMPARE(gain->text(), amounts[0]);
        attack->setValue(base + 15);
        QTRY_COMPARE(gain->text(), QStringLiteral("—"));
        mode->setCurrentIndex(1);
        QCOMPARE(gain->text(), QStringLiteral("—"));
        attack->setValue(base);
        QTRY_COMPARE(gain->text(), amounts[1]);
        QCOMPARE(history->rowCount(), 2);
        window.findChild<QToolButton *>("singleTraceButton")->click();
        QTRY_VERIFY(start->isEnabled());
        QCOMPARE(history->rowCount(), 3);
        QCOMPARE(mean->text(), dps);
        QCOMPARE(gain->text(), amounts[1]);
        window.findChild<QPushButton *>("nav_simulation")->click();
        editor->appendPlainText("# 新输入");
        start->click();
        QTRY_VERIFY(start->isEnabled());
        mode->setCurrentIndex(0);
        QCOMPARE(gain->text(), QStringLiteral("—"));
    }

    void completeConfigurationAndCenteredNavigation()
    {
        Workbench window;
        window.show();
        const auto check_module_alignment = [&] {
            auto       *attributes  = window.findChild<QWidget *>("gameAttributePanel");
            auto       *gains       = window.findChild<QWidget *>("attributeGainsModule");
            const auto *modes       = gains->findChild<QTabBar *>("attributeGainMode");
            const auto *gain_header = gains->findChild<QWidget *>("attributeModuleHeader");
            const auto *calculate   = window.findChild<QToolButton *>("calculateInlineGains");
            const auto *talents     = window.findChild<QTabWidget *>("configurationTabs");
            const auto *flow        = window.findChild<QFrame *>("encounter");
            const auto *tabs        = talents->tabBar();
            QVERIFY(gain_header->isAncestorOf(modes));
            QVERIFY(modes->visibleRegion().contains(modes->rect()));
            QVERIFY(!gain_header->isAncestorOf(calculate));
            const auto *bar = window.findChild<QWidget *>("runBar");
            QVERIFY(qobject_cast<QMenu *>(calculate->parentWidget()));
            for (auto *button : bar->findChildren<QAbstractButton *>()) {
                if (button->isVisible()) {
                    QVERIFY2(bar->rect().contains(QRect(button->mapTo(bar, QPoint()), button->size())),
                             qPrintable(button->objectName()));
                }
            }
            QCOMPARE(tabs->height(), desktop::AttributeHeaderHeight);
            const auto TALENT_BODY_TOP = talents->currentWidget()->mapTo(&window, QPoint()).y();
            const auto GAIN_BODY_TOP = gains->findChild<QWidget *>("attributeModuleBody")->mapTo(&window, QPoint()).y();
            const auto GAIN_GAP = GAIN_BODY_TOP - gain_header->mapTo(&window, QPoint(0, gain_header->height())).y();
            QCOMPARE(GAIN_GAP, desktop::AttributeHeaderSpacing);
            QCOMPARE(TALENT_BODY_TOP - tabs->mapTo(&window, QPoint(0, tabs->height())).y(), desktop::AttributeHeaderSpacing);
            const auto *output = window.findChild<QWidget *>("outputPanel");
            QVERIFY(flow->mapTo(&window,flow->rect().bottomLeft()).y() < gains->mapTo(&window,QPoint()).y());
            const auto *options = window.findChild<SimulationOptions *>();
            const auto *active = options->findChild<QWidget *>(QStringLiteral("talents%1").arg(int(options->Specialization())));
            const auto first = active->findChild<QToolButton *>("talentTier1");
            const auto last = active->findChild<QToolButton *>("talentTier7");
            QVERIFY(first && last);
            const int talentPitch = (last->mapTo(&window, last->rect().center()).y() -
                                     first->mapTo(&window, first->rect().center()).y()) / 2;
            QSet<int> rows;
            for (const auto *buff : options->findChildren<QComboBox *>()) {
                if (buff->isVisible() && buff->objectName().startsWith("permanent/")) {
                    QCOMPARE(buff->size(), first->iconSize());
                    QVERIFY(first->height() >= first->iconSize().height());
                    rows.insert(buff->mapTo(&window, buff->rect().center()).y());
                }
            }
            QCOMPARE(rows.size(), 5);
            const int buffPitch = (std::ranges::max(rows) - std::ranges::min(rows)) / 4;
            QVERIFY2(qAbs(buffPitch - talentPitch) <= 5,
                     qPrintable(QStringLiteral("Buff pitch %1, talent pitch %2").arg(buffPitch).arg(talentPitch)));
            QVERIFY(talents->mapTo(&window,talents->rect().topRight()).x() < attributes->mapTo(&window,QPoint()).x());
            QVERIFY(gains->mapTo(&window,gains->rect().topRight()).x() < output->mapTo(&window,QPoint()).x());
            auto *permanents = window.findChild<QGroupBox *>("permanentPanel");
            QVERIFY(permanents->mapTo(&window,permanents->rect().bottomLeft()).y() < talents->mapTo(&window,QPoint()).y());
            for (const auto *panel : { attributes, gains }) {
                const auto *body = panel->findChild<QWidget *>("attributeModuleBody");
                QCOMPARE(body->mapTo(&window, QPoint()).y(), GAIN_BODY_TOP);
                QCOMPARE(panel->height(), gains->height());
                QCOMPARE(panel->mapTo(&window, panel->rect().bottomLeft()).y(),
                         gains->mapTo(&window, gains->rect().bottomLeft()).y());
                QVERIFY(panel->mapTo(&window, QPoint()).y() > flow->mapTo(&window, flow->rect().bottomLeft()).y());
            }
        };
        for (const QSize size : {QSize(1280, 768), QSize(1440, 900)}) {
            window.resize(size);
            QTest::qWait(100);
            check_module_alignment();
            QCOMPARE(window.findChild<QScrollArea *>("permanentsScroll")->verticalScrollBar()->maximum(), 0);
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                QVERIFY(window.findChild<QWidget *>("simulationSettingsRow")->grab().save(
                    qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + QStringLiteral("-spacing-%1.png").arg(size.height())));
            }
        }
        for (const QSize SIZE : { QSize(1206, 860), QSize(1280, 840), QSize(1120, 820) }) {
            window.resize(SIZE);
            window.findChild<QPushButton *>("nav_simulation")->click();
            for (const int specialization : { 0, 1 }) {
                window.findChild<QComboBox *>("specialization")->setCurrentIndex(specialization);
                QTest::qWait(100);
                QCOMPARE(window.size(), SIZE);
                check_module_alignment();
                const auto *navigation = window.findChild<QWidget *>("topNavigation");
                const auto *items      = window.findChild<QWidget *>("centeredNavigation");
                const qreal CENTER     = items->mapTo(navigation, QPoint()).x() + (items->width() / 2.0);
                QVERIFY(std::abs(CENTER - navigation->width() / 2.0) <= 1);
                if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                    QVERIFY(window.grab().save(
                        qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                        QStringLiteral("-complete-%1x%2-class%3.png").arg(SIZE.width()).arg(SIZE.height()).arg(specialization)));
                    QVERIFY(window.findChild<QWidget *>("simulationSettingsRow")
                                ->grab()
                                .save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                      QStringLiteral("-upper-%1x%2-class%3.png").arg(SIZE.width()).arg(SIZE.height()).arg(specialization)));
                    const auto *attributes = window.findChild<QWidget *>("gameAttributePanel");
                    const auto *talents    = window.findChild<QWidget *>("configurationTabs");
                    const QRect left(attributes->mapTo(&window, QPoint()), attributes->size());
                    const QRect right(talents->mapTo(&window, QPoint()), talents->size());
                    QVERIFY(window.grab(left.united(right))
                                .save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                      QStringLiteral("-modules-%1x%2-class%3.png").arg(SIZE.width()).arg(SIZE.height()).arg(specialization)));
                }
                for (const auto &name : { QStringLiteral("attributesScroll"),
                                          QStringLiteral("talentsScroll%1").arg(specialization),
                                          QStringLiteral("configurationScroll") })
                {
                    const auto *scroll = window.findChild<QScrollArea *>(name);
                    QVERIFY(scroll);
                    QVERIFY2(scroll->verticalScrollBar()->maximum() == 0,
                             qPrintable(QStringLiteral("%1 at %2x%3: viewport %4x%5, content %6x%7, vertical range %8")
                                            .arg(name)
                                            .arg(SIZE.width())
                                            .arg(SIZE.height())
                                            .arg(scroll->viewport()->width())
                                            .arg(scroll->viewport()->height())
                                            .arg(scroll->widget()->width())
                                            .arg(scroll->widget()->height())
                                            .arg(scroll->verticalScrollBar()->maximum())));
                    QVERIFY2(scroll->horizontalScrollBar()->maximum()==0,qPrintable(name+" "+QString::number(scroll->horizontalScrollBar()->maximum())));
                }
                for (const auto &row : desktop::GameAttributeRows) {
                    const auto *value =
                        window.findChild<QLabel *>(QStringLiteral("gameAttributeValue_%1").arg(QString::fromLatin1(row.key)));
                    QVERIFY2(value->isVisible() && value->visibleRegion().contains(value->rect()), row.key);
                    const auto *gain_row =
                        window.findChild<QWidget *>(QStringLiteral("gameAttributeGainRow_%1").arg(QString::fromLatin1(row.key)));
                    QVERIFY2(gain_row->isVisible() && gain_row->visibleRegion().contains(gain_row->rect()), row.key);
                    QCOMPARE(value->mapTo(&window, value->rect().center()).y(),
                             gain_row->mapTo(&window, gain_row->rect().center()).y());
                }
                int talent_y   = -1;
                int previous_x = -1;
                for (int tier = 1; tier <= 9; ++tier) {
                    const auto *button = window.findChild<QWidget *>(QStringLiteral("talents%1").arg(specialization))
                                             ->findChild<QToolButton *>(QStringLiteral("talentTier%1").arg(tier));
                    QVERIFY2(button->isVisible() && button->visibleRegion().contains(button->rect()),
                             qPrintable(button->objectName()));
                    const auto POSITION = button->mapTo(&window, QPoint());
                    if (tier % 3 == 1) {
                        QVERIFY(POSITION.y() > talent_y);
                    } else {
                        QCOMPARE(POSITION.y(), talent_y);
                        QVERIFY(POSITION.x() > previous_x);
                    }
                    talent_y   = POSITION.y();
                    previous_x = POSITION.x();
                }
                const auto *run = window.findChild<QWidget *>("runSettings");
                QVERIFY(run->findChildren<QScrollArea *>().isEmpty());
                QVERIFY(!window.findChild<QTabWidget *>("runTabs"));
                for (const auto *key : { "iterations", "workers", "seconds", "seed", "delay" }) {
                    const auto *input = window.findChild<QWidget *>(QString::fromLatin1(key));
                    QVERIFY2(input->visibleRegion().contains(input->rect()), key);
                }
                auto *focus = window.findChild<QToolButton *>("focusMacro");
                focus->click();
                QVERIFY(!window.findChild<QWidget *>("configurationScroll")->isVisible());
                QVERIFY(window.findChild<QToolButton *>("startButton")->isVisible());
                focus->click();
                QCoreApplication::processEvents();
                {
                    check_module_alignment();
                    const auto *attributes = window.findChild<QWidget *>("gameAttributePanel");
                    const auto *gains      = window.findChild<QWidget *>("attributeGainsModule");
                    QVERIFY(std::abs(attributes->width() * 48 - gains->width() * 52) <= 100);
                    QVERIFY(attributes->height() > 270 && attributes->height() <= 368);
                    QCOMPARE(gains->height(), attributes->height());
                    const auto *first = gains->findChild<QWidget *>("gameAttributeGainRow_attack");
                    QVERIFY(first->height() > desktop::AttributeRowHeight);
                    QVERIFY(first->height() <= 32);
                    const auto *modes = gains->findChild<QTabBar *>("attributeGainMode");
                    QVERIFY(modes->visibleRegion().contains(modes->rect()));
                    for (int i = 0; i < modes->count(); ++i) {
                        QVERIFY(modes->tabRect(i).width() - 18 >=
                                QFontMetrics(modes->font()).horizontalAdvance(modes->tabText(i)));
                    }
                    const auto *edit = window.findChild<QPushButton *>("editGameAttributes");
                    QCOMPARE(edit->mapTo(&window, edit->rect().center()).y(), modes->mapTo(&window, modes->rect().center()).y());
                    QCOMPARE(window.findChild<QScrollArea *>("attributesScroll")->horizontalScrollBar()->maximum(), 0);
                    for (const auto &row : desktop::GameAttributeRows) {
                        const auto  KEY   = QString::fromLatin1(row.key);
                        const auto *value = window.findChild<QLabel *>("gameAttributeValue_" + KEY);
                        const auto *gain  = window.findChild<QWidget *>("gameAttributeGainRow_" + KEY);
                        QCOMPARE(value->mapTo(&window, value->rect().center()).y(),
                                 gain->mapTo(&window, gain->rect().center()).y());
                    }
                }
                window.findChild<QPushButton *>("nav_simulation")->click();
            }
        }
    }

    void compactSimulationSettings()
    {
        Workbench window;
        window.show();
        auto       *options    = window.findChild<SimulationOptions *>();
        auto       *run        = window.findChild<QWidget *>("runSettings");
        const auto *content    = window.findChild<QWidget *>("runParameters");
        const auto *form       = qobject_cast<QGridLayout *>(content->layout());
        const auto *permanents = window.findChild<QWidget *>("permanentPanel");
        auto       *upper      = window.findChild<QWidget *>("simulationSettingsRow");
        auto       *seed       = window.findChild<QLineEdit *>("seed");
        const auto  MAX_SEED   = QStringLiteral("18446744073709551615");
        seed->setText(MAX_SEED);
        for (const auto *key : { "iterations", "workers", "delay" }) {
            auto *input = window.findChild<QSpinBox *>(QString::fromLatin1(key));
            input->setValue(input->maximum());
        }
        auto *seconds = window.findChild<QDoubleSpinBox *>("seconds");
        seconds->setValue(seconds->maximum());
        QVERIFY(!window.findChild<QTabWidget *>("runTabs"));
        QVERIFY(run->findChildren<QScrollArea *>().isEmpty());
        QCOMPARE(form->rowCount(), 6);
        for (const QSize SIZE : { QSize(1206, 860), QSize(1280, 840), QSize(1120, 820) }) {
            window.resize(SIZE);
            for (const int specialization : { 0, 1 }) {
                window.findChild<QComboBox *>("specialization")->setCurrentIndex(specialization);
                QTest::qWait(100);
                const auto snapshot = options->Snapshot();
                QCOMPARE(window.size(), SIZE);
                QCOMPARE(run->width(), upper->width());
                QCOMPARE(run->parentWidget(), upper);
                QCOMPARE(permanents->parentWidget(), upper);
                QCOMPARE(run->x(), 0);
                QVERIFY(permanents->y() > run->geometry().bottom());
                QCOMPARE(permanents->geometry().right(), upper->rect().right());
                for (int row : {0, 2, 4}) {
                    for (int col = 0; col < (row == 4 ? 1 : 2); ++col) {
                        auto *caption = form->itemAtPosition(row, col)->widget();
                        auto *field = form->itemAtPosition(row+1, col)->widget();
                        QVERIFY(caption->width() >= caption->sizeHint().width());
                        QVERIFY(field->geometry().top() > caption->geometry().bottom());
                        QCOMPARE(field->x(),caption->x());
                        QVERIFY(field->visibleRegion().contains(field->rect()));
                        QVERIFY(run->rect().contains(QRect(field->mapTo(run,QPoint()), field->size())));
                    }
                }
                QCOMPARE(options->Snapshot(), snapshot);
                QSet<int> columns;
                QSet<int> rows;
                int       permanent_count = 0;
                for (const auto *choice : options->findChildren<QComboBox *>()) {
                    if (!choice->objectName().startsWith(
                            QStringLiteral("permanent/%1/").arg(specialization ? QStringLiteral("内功") : QStringLiteral("外功"))))
                    {
                        continue;
                    }
                    ++permanent_count;
                    QVERIFY(choice->width() >= desktop::MinimumLoadoutIcon && choice->width() <= desktop::MaximumLoadoutIcon);
                    QCOMPARE(choice->height(), choice->width());
                    QVERIFY(choice->visibleRegion().contains(choice->rect()));
                    const auto *caption =
                        options->findChild<QLabel *>(choice->objectName() + QStringLiteral("Caption"));
                    QVERIFY(caption && caption->visibleRegion().contains(caption->rect()));
                    QVERIFY(caption->width() >= caption->fontMetrics().horizontalAdvance(caption->text()));
                    QCOMPARE(caption->font().pixelSize(), 11);
                    const auto ICON_POSITION = choice->mapTo(permanents, QPoint());
                    const auto TEXT_POSITION = caption->mapTo(permanents, QPoint());
                    QCOMPARE(TEXT_POSITION.x() - ICON_POSITION.x() - choice->width(), 4);
                    columns.insert(ICON_POSITION.x());
                    rows.insert(ICON_POSITION.y());
                }
                QCOMPARE(permanent_count, 10);
                QCOMPARE(columns.size(), 2);
                QCOMPARE(rows.size(), 5);
                const auto *permanent_scroll = options->findChild<QScrollArea *>("permanentsScroll");
                QCOMPARE(permanent_scroll->horizontalScrollBar()->maximum(), 0);
                QCOMPARE(permanent_scroll->verticalScrollBar()->maximum(), 0);
                QCOMPARE(options->Batch().seed, std::numeric_limits<std::uint64_t>::max());
                QVERIFY(seed->toolTip().contains(MAX_SEED));
                seed->setFocus();
                QTest::keyClick(seed, Qt::Key_Home);
                QCOMPARE(seed->cursorPosition(), 0);
                QTest::keyClick(seed, Qt::Key_End);
                QCOMPARE(seed->cursorPosition(), MAX_SEED.size());
                QCOMPARE(seed->text(), MAX_SEED);
                if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                    QVERIFY(run->grab().save(
                        qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                        QStringLiteral("-settings-%1x%2-class%3.png").arg(SIZE.width()).arg(SIZE.height()).arg(specialization)));
                }
                window.findChild<QPushButton *>("nav_settings")->click();
                QVERIFY(!upper->isVisible());
                window.findChild<QPushButton *>("nav_simulation")->click();
                QCoreApplication::processEvents();
                QVERIFY(permanents->isVisible());
                QCOMPARE(permanents->parentWidget(), upper);
                QCOMPARE(run->width(), upper->width());
                QCOMPARE(options->Snapshot(), snapshot);
            }
        }
    }

    void invalidSeedBringsTheFieldIntoView()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        auto *seed = window.findChild<QLineEdit *>("seed");
        auto *focus = window.findChild<QToolButton *>("focusMacro");
        auto *status = window.findChild<QLabel *>("simulationResult");
        auto *start = window.findChild<QToolButton *>("startButton");
        seed->setText("18446744073709551616");
        focus->click();
        QVERIFY(!seed->isVisible());
        start->click();
        QVERIFY(!focus->isChecked() && seed->isVisible());
        QTRY_VERIFY(seed->hasFocus());
        QCOMPARE(seed->selectedText(), seed->text());
        QVERIFY(status->text().contains("固定种子"));
        QVERIFY(!window.findChild<BatchWorker *>());
        seed->setText("18446744073709551615");
        QTRY_VERIFY(status->text().isEmpty());
        QTest::keyClick(seed, Qt::Key_Home);
        QTest::keyClick(seed, Qt::Key_End, Qt::ShiftModifier);
        QCOMPARE(seed->selectedText(), seed->text());
        seed->clear();
        window.findChild<QAction *>("singleTrace")->trigger();
        QVERIFY(!window.findChild<BatchWorker *>());
        QVERIFY(status->text().contains("固定种子"));
        window.findChild<QComboBox *>("seedMode")->setCurrentIndex(1);
        QTRY_VERIFY(status->text().isEmpty());
        window.findChild<QSpinBox *>("iterations")->setValue(1);
        start->click();
        QTRY_VERIFY(start->isEnabled());
        QCOMPARE(window.findChild<QTableWidget *>("resultHistory")->rowCount(), 1);
    }

    void simulationSecondsUseMutedUnit()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        auto       *seconds = window.findChild<QDoubleSpinBox *>("seconds");
        auto       *edit    = seconds->findChild<QLineEdit *>();
        const auto *unit    = seconds->findChild<QLabel *>("spinBoxUnit");
        auto       *seed    = window.findChild<QLineEdit *>("seed");
        QVERIFY(edit && unit);
        QVERIFY(seconds->suffix().isEmpty());
        QCOMPARE(unit->text(), QStringLiteral("秒"));
        QCOMPARE(unit->focusPolicy(), Qt::NoFocus);
        QCOMPARE(unit->textInteractionFlags(), Qt::NoTextInteraction);
        QVERIFY(unit->testAttribute(Qt::WA_TransparentForMouseEvents));
        QVERIFY(seconds->accessibleDescription().contains(QStringLiteral("秒")));
        QCOMPARE(seconds->decimals(), 4);
        QCOMPARE(seconds->singleStep(), 0.0625);
        const auto COUNT_COLOR = [](const QImage &image, const QColor &color) {
            int count = 0;
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    const auto PIXEL = image.pixelColor(x, y);
                    if (qAbs(PIXEL.red() - color.red()) <= 2 && qAbs(PIXEL.green() - color.green()) <= 2 &&
                        qAbs(PIXEL.blue() - color.blue()) <= 2)
                    {
                        ++count;
                    }
                }
            }
            return count;
        };
        const QColor MUTED(desktop::theme::Muted);
        const QColor text(desktop::theme::Text);
        for (const double value : { 0.0625, 300.0 }) {
            seconds->setValue(value);
            seed->setFocus();
            QTest::qWait(40);
            QCOMPARE(seconds->value(), value);
            QVERIFY(!edit->text().contains(QStringLiteral("秒")));
            const auto IMAGE = edit->grab().toImage();
            QVERIFY(COUNT_COLOR(IMAGE, MUTED) > 2);
            QVERIFY(COUNT_COLOR(IMAGE, text) > 2);
            QVERIFY(seconds->visibleRegion().contains(seconds->rect()));
            QVERIFY(unit->visibleRegion().contains(unit->rect()));
            QVERIFY(edit->textMargins().right() >= unit->width() + 6);
        }
        seconds->setValue(86400);
        QCOMPARE(seconds->value(), 86400.0);
        QCOMPARE(edit->text(), QStringLiteral("86400.0000"));
        seconds->setFocus();
        QTest::keyClick(edit, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(edit->selectedText(), QStringLiteral("86400.0000"));
        QTest::keyClick(edit, Qt::Key_Backspace);
        QVERIFY(edit->text().isEmpty());
        const auto FIXED_UNIT_BOUNDS = unit->geometry();
        QVERIFY(unit->isVisible());
        QVERIFY(COUNT_COLOR(edit->grab().toImage(), MUTED) > 2);
        QTest::keyClicks(edit, "abc");
        QVERIFY(edit->text().isEmpty());
        QInputMethodEvent unit_input;
        unit_input.setCommitString(QStringLiteral("秒"));
        QApplication::sendEvent(edit, &unit_input);
        QVERIFY(edit->text().isEmpty());
        QTest::keyClicks(edit, "12.1875");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(seconds->value(), 12.1875);
        seconds->stepUp();
        QCOMPARE(seconds->value(), 12.25);
        QCOMPARE(window.findChild<SimulationOptions *>()->Batch().duration, 196);
        QTest::keyClick(edit, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(edit->selectedText(), QStringLiteral("12.2500"));
        QVERIFY(COUNT_COLOR(edit->grab().toImage(), MUTED) > 2);
        QVERIFY(!unit->hasSelectedText());
        QTest::keyClick(edit, Qt::Key_Delete);
        QVERIFY(edit->text().isEmpty());
        QCOMPARE(unit->geometry(), FIXED_UNIT_BOUNDS);
        QVERIFY(unit->isVisible());
        QTest::keyClicks(edit, "10.05");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(seconds->value(), 10.0625);
        QTest::mouseClick(edit, Qt::LeftButton, {}, unit->geometry().center());
        QVERIFY(!edit->selectedText().contains(QStringLiteral("秒")));
        QCOMPARE(seconds->value(), 10.0625);
        seconds->setEnabled(false);
        QVERIFY(unit->isVisible());
        QVERIFY(COUNT_COLOR(edit->grab().toImage(), MUTED.darker(140)) > 2);
        seconds->setEnabled(true);
        for (const auto *page : { "nav_analysis", "nav_settings" }) {
            window.findChild<QPushButton *>(QString::fromLatin1(page))->click();
            window.findChild<QPushButton *>("nav_simulation")->click();
            QCoreApplication::processEvents();
            QCOMPARE(unit->font().pixelSize(), edit->font().pixelSize());
            QVERIFY(unit->visibleRegion().contains(unit->rect()));
            QVERIFY(edit->textMargins().right() >= unit->width() + 6);
        }
        seconds->setValue(300);
        edit->deselect();
        seed->setFocus();
        QTest::qWait(40);
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(window.findChild<QWidget *>("runSettings")->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-seconds-unit.png"));
        }
    }

    void stableWorkbenchDuringSimulation()
    {
        Workbench window;
        window.show();
        auto *school = window.findChild<QComboBox *>("specialization");
        school->setCurrentIndex(school->findData("dj"));
        auto *start = window.findChild<QToolButton *>("startButton");
        auto *cancel = window.findChild<QPushButton *>("cancelBatch");
        auto *tabs = window.findChild<QTabWidget *>("configurationTabs");
        auto *scroll = window.findChild<QScrollArea *>("configurationScroll");
        auto *status = window.findChild<QWidget *>("workspaceStatus");
        auto *toolbar = window.findChild<QWidget *>("runBar");
        auto *iterations = window.findChild<QSpinBox *>("iterations");
        const auto rect = [&](const QWidget *w) { return QRect(w->mapTo(&window, QPoint()), w->size()); };
        const auto geometry = [&] {
            QList<QRect> areas;
            for (auto name : {"simulationSettingsRow", "gameAttributePanel", "attributeGainsModule",
                              "encounter", "permanentPanel", "configurationTabs", "macroPanel", "macroEditor", "outputPanel"})
                areas << rect(window.findChild<QWidget *>(name));
            return areas;
        };
        for (auto size : {QSize(1120, 820), QSize(1206, 860), QSize(1440, 950)}) {
            window.resize(size);
            tabs->setCurrentIndex(0);
            iterations->setValue(1000000);
            window.findChild<QSpinBox *>("workers")->setValue(1);
            QTest::qWait(50);
            const auto initial = geometry();
            tabs->setCurrentIndex(1);
            QCoreApplication::processEvents();
            QCOMPARE(geometry(), initial);
            QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
            auto *picker = window.findChild<QComboBox *>("recipeSkill/dj");
            QVERIFY(picker && picker->count() > 1);
            picker->setCurrentIndex(1);
            QCoreApplication::processEvents();
            QCOMPARE(geometry(), initial);
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT") && size.width() == 1206)
                QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-recipes.png"));

            start->click();
            QTRY_VERIFY(status->isVisible() && cancel->isVisible());
            QTest::qWait(280);
            QCOMPARE(geometry(), initial);
            QCOMPARE(rect(status), rect(toolbar));
            QVERIFY(rect(status).contains(rect(cancel)));
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT") && size.width() == 1206)
                QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-running.png"));
            window.findChild<QPushButton *>("nav_settings")->click();
            QCoreApplication::processEvents();
            QVERIFY(cancel->isVisible());
            window.findChild<QPushButton *>("nav_simulation")->click();
            QCoreApplication::processEvents();
            QCOMPARE(rect(status), rect(toolbar));
            QTest::mouseClick(cancel, Qt::LeftButton);
            QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
            QCoreApplication::processEvents();
            QCOMPARE(geometry(), initial);
            iterations->setValue(4);
            start->click();
            QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
            QCoreApplication::processEvents();
            QCOMPARE(geometry(), initial);
        }
    }

    void horizontalMacroScrollKeepsLineNumbers()
    {
        QSettings().setValue("interface/wrapMacro", true);
        Workbench window;
        window.resize(1120, 820);
        window.show();
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *bar = editor->horizontalScrollBar();
        const auto source = QStringLiteral("macro 起手\n# ") + QStringLiteral("长注释测试").repeated(24) +
                            QStringLiteral("\n/cast 三环套月\n/switch 常规\nmacro 常规\n/cast 三环套月");
        editor->setPlainText(source);
        editor->SetBreakpoint(3, true);
        QCOMPARE(editor->lineWrapMode(), QPlainTextEdit::NoWrap);
        QTRY_VERIFY(bar->isVisible() && bar->maximum() > 0);
        QTRY_VERIFY(bar->height() >= 10);
        const auto line = editor->document()->findBlockByNumber(1);
        QCOMPARE(line.layout()->lineCount(), 1);
        const int y = editor->cursorRect(QTextCursor(line)).top();
        const auto begin = QPoint(17, bar->height() / 2);
        QTest::mousePress(bar, Qt::LeftButton, {}, begin);
        QTest::mouseMove(bar, bar->rect().center());
        QTest::mouseRelease(bar, Qt::LeftButton, {}, bar->rect().center());
        QVERIFY(bar->value() > 0);
        QCOMPARE(editor->cursorRect(QTextCursor(line)).top(), y);
        QVERIFY(editor->HasBreakpoint(3));
        QCOMPARE(editor->toPlainText(), source);
        editor->ToggleFold(1);
        editor->ToggleFold(1);
        QTRY_VERIFY(bar->maximum() > 0);
        editor->setPlainText("/cast 三环套月");
        QTRY_COMPARE(bar->maximum(), 0);
    }

    void talentAndRecipeTabsKeepTheirSize()
    {
        Workbench window;
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *tabs    = options->findChild<QTabWidget *>("configurationTabs");
        QVERIFY(tabs);
        auto *school = options->findChild<QComboBox *>("specialization");
        for (int index = 0; index < school->count(); ++index) {
            school->setCurrentIndex(index);
            const auto code = school->currentData().toString();
            tabs->setCurrentIndex(0);
            QVERIFY(tabs->height() >= 150);
            auto *active = options->findChild<desktop::TalentPanel *>("talents" + QString::number(school->currentIndex()));
            QVERIFY(active);
            QCOMPARE(active->Selection().size(), 9);
            QVERIFY(active->isVisible());
            QVERIFY(!active->HeaderWidget()->findChild<QToolButton *>("legacyTalentToggle"));
            QCoreApplication::processEvents();
            const auto *attributes = window.findChild<QWidget *>("gameAttributePanel");
            const auto *flow = options->findChild<QWidget *>("flowMacroPanel");
            const auto panelGeometry = attributes->geometry();
            const auto flowGeometry = flow->geometry();
            const auto footer = tabs->geometry();
            const auto tabPosition = tabs->tabBar()->geometry();
            const auto saved = options->Snapshot();
            tabs->setCurrentIndex(1);
            QCoreApplication::processEvents();
            QCOMPARE(tabs->geometry(), footer);
            QCOMPARE(tabs->tabBar()->geometry(), tabPosition);
            QCOMPARE(attributes->geometry(), panelGeometry);
            QCOMPARE(flow->geometry(), flowGeometry);
            auto *picker = options->findChild<QComboBox *>("recipeSkill/" + code);
            QVERIFY(picker);
            if (desktop::School(options->Specialization()).recipes.empty()) {
                QVERIFY(!picker->isVisible());
                continue;
            }
            QVERIFY(picker->isVisible() && picker->count() > 0);
            const auto *page = options->findChild<QWidget *>("recipes/" + code);
            for (int i = 0; i < picker->count(); ++i) {
                picker->setCurrentIndex(i);
                QVERIFY(picker->currentText().contains("/4"));
                QCoreApplication::processEvents();
                int visible = 0;
                for (auto *box : page->findChildren<QCheckBox *>()) {
                    if (!box->isVisible()) continue;
                    ++visible;
                    const auto top = box->mapTo(tabs, QPoint()).y();
                    QVERIFY2(top >= 0 && top + box->height() <= tabs->height(), qPrintable(box->objectName()));
                }
                QVERIFY(visible > 0);
            }
            QCOMPARE(options->Snapshot(), saved);
        }
    }

    void flowMacroCompiler()
    {
        const auto DEFAULTS = desktop::FlowDefaults();
        const auto SOURCE   = desktop::FlowMacroFromValues(DEFAULTS);
        const auto COMPILED = desktop::CompileFlowMacro(SOURCE);
        QVERIFY(COMPILED.errors.isEmpty());
        QCOMPARE(COMPILED.values, DEFAULTS);
        QCOMPARE(desktop::CompileFlowMacro(QString{}).values, DEFAULTS);
        const auto ORDERED = desktop::CompileFlowMacro(QStringLiteral(
            "# opening\r\n00:00.00 /set_target id=1 level=53 life=25% vulnerable=5%\n"
            "/set_target level=54 distance=3 // last assignment wins\n"
            "/set_player qidian=3"));
        QVERIFY2(ORDERED.errors.isEmpty(), qPrintable(ORDERED.ErrorText()));
        QCOMPARE(ORDERED.values.value("targetLevel").toInt(), 54);
        QCOMPARE(ORDERED.values.value("targetLife").toDouble(), 25.);
        QCOMPARE(ORDERED.values.value("vulnerable").toDouble(), 5.);
        QCOMPARE(ORDERED.values.value("qidian").toInt(), 3);
        QCOMPARE(desktop::CompileFlowMacro("/set_target life=0.25 vulnerable=0.05").values.value("targetLife").toDouble(), 25.);
        for (const auto &field : desktop::FlowFields) {
            for (const double BOUND : { field.minimum, field.maximum }) {
                if (field.combat_only) {
                    const auto hit = desktop::CompileFlowMacro("00:01 /set_player hit=" + desktop::FlowValueText(field, BOUND));
                    QVERIFY(hit.errors.isEmpty());
                    QCOMPARE(hit.TargetEvents().at(0).incoming_damage_basis_points.value(), qRound(BOUND * 100));
                    continue;
                }
                auto values = DEFAULTS;
                values.insert(QString::fromLatin1(field.key), BOUND);
                const auto PARSED = desktop::CompileFlowMacro(desktop::FlowMacroFromValues(values));
                QVERIFY2(PARSED.errors.isEmpty(), qPrintable(PARSED.ErrorText()));
                QCOMPARE(PARSED.values, values);
            }
        }
        for (const auto &bad :
             { QStringLiteral("/set_target"),
               QStringLiteral("/cast 三柴剑法"),
               QStringLiteral("/set_target typo=1"),
               QStringLiteral("/set_target level=52 level=53"),
               QStringLiteral("/set_target id=2"),
               QStringLiteral("00:01 /set_target level=53"),
               QStringLiteral("/set_target level=52.1"),
               QStringLiteral("/set_target life=0%"),
               QStringLiteral("/set_target life=100"),
               QStringLiteral("/set_target level=NaN"),
               QStringLiteral("/set_target shield=1e999"),
               QStringLiteral("/set_target distance=-1"),
               QStringLiteral("/set_target shield=30%"),
               QStringLiteral("/set_player style=2"),
               QStringLiteral("/set_player shadows=7"),
               QStringLiteral("/set_player qidian=11"),
               QStringLiteral("/set_target life=50.001%"),
               QStringLiteral("/set_target level = 124") })
        {
            const auto PARSED = desktop::CompileFlowMacro("# first line\n  " + bad);
            QVERIFY2(!PARSED.errors.isEmpty(), qPrintable(bad));
            QCOMPARE(PARSED.errors.front().line, 2);
            QVERIFY(PARSED.errors.front().column >= 2);
            QVERIFY(PARSED.errors.front().length > 0);
        }
        QVERIFY(!desktop::CompileFlowMacro(QString(65537, ' ')).errors.isEmpty());
    }

    void flowTimelineCompiler()
    {
        for (const int FRAME : { 0, 1, 8, 15, 16, 161, 959, 960, 1382400 }) {
            int parsed = -1;
            QVERIFY(desktop::ParseFlowTime(desktop::FlowTimeText(FRAME), parsed));
            QCOMPARE(parsed, FRAME);
        }
        for (const auto &time : { "00:00.1", "00:60", "-1:00", "1440:00.0625", "999999999999999999999:00", "00:00.06250" })
        {
            int parsed = 0;
            QVERIFY2(!desktop::ParseFlowTime(time, parsed), time);
        }
        const auto SOURCE = QStringLiteral("# phase test\n/set_target life=100%\n"
                                           "  00:10.0625 /set_target id=1 life=20% distance=3  // retained\n"
                                           "00:05.5 /set_target life=50%\n00:05.5 /set_target life=40%");
        const auto PARSED = desktop::CompileFlowMacro(SOURCE);
        QVERIFY2(PARSED.errors.isEmpty(), qPrintable(PARSED.ErrorText()));
        QCOMPARE(PARSED.values.value("targetLife").toDouble(), 100.);
        const auto EVENTS = PARSED.TargetEvents();
        QCOMPARE(EVENTS.size(), size_t(3));
        QCOMPARE(EVENTS[0].frame, 88);
        QCOMPARE(*EVENTS[0].life_basis_points, 5000);
        QCOMPARE(*EVENTS[1].life_basis_points, 4000);
        QCOMPARE(EVENTS[2].frame, 161);
        QCOMPARE(*EVENTS[2].distance_hundredths, 300);
        const auto &node = PARSED.nodes[1];
        QVERIFY(node.CanMove());
        QCOMPARE(node.WithTime(240), QStringLiteral("  00:15 /set_target id=1 life=20% distance=3  // retained"));
        QCOMPARE(node.WithValues(0,
                                 "/set_target",
                                 {
                                     { "targetLife", 30 }
        }),
                 QStringLiteral("  00:00 /set_target id=1 life=30%  // retained"));
        for (const auto &bad :
             { "/set_player hit=30%", "00:01 /set_player hit=0%", "00:01 /set_player qidian=5", "00:01 /set_target vulnerable=5%", "00:01 /set_target shield=100", "00:01 /set_target id=1", "00:00.1 /set_target life=50%" })
        {
            QVERIFY2(!desktop::CompileFlowMacro(bad).errors.isEmpty(), bad);
        }
        QStringList lines;
        for (int i = 0; i < 256; ++i) {
            lines << "00:01 /set_target distance=3";
        }
        QVERIFY(desktop::CompileFlowMacro(lines.join('\n')).errors.isEmpty());
        lines << "/set_player qidian=5";
        QVERIFY(!desktop::CompileFlowMacro(lines.join('\n')).errors.isEmpty());
    }

    void flowTimelineEditing()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *script  = window.findChild<CodeEditor *>("flowMacroEditor");
        auto *editor  = static_cast<desktop::FlowTimelineEditor *>(window.findChild<QWidget *>("flowTimelineEditor"));
        auto *tabs    = window.findChild<QTabBar *>("flowViewMode");
        QVERIFY(editor && tabs);
        const auto SOURCE =
            QStringLiteral("# opening\n/set_target level=54 life=100% distance=4\n"
                           "  00:30 /set_target life=50%  // phase two\n00:45 /set_target distance=3\n");
        script->setPlainText(SOURCE);
        const auto snapshot = options->Snapshot();
        tabs->setCurrentIndex(0);
        tabs->setCurrentIndex(1);
        QCOMPARE(options->Snapshot(), snapshot);
        window.findChild<QToolButton *>("openFlowTimeline")->click();
        auto *dialog = window.findChild<QDialog *>("flowTimelineDialog");
        auto *canvas = static_cast<desktop::FlowTimelineCanvas *>(window.findChild<QWidget *>("flowTimelineCanvas"));
        const auto *table = window.findChild<QTableWidget *>("flowEventTable");
        QTRY_VERIFY(dialog && dialog->isVisible());
        QCOMPARE(table->rowCount(), 3);
        const auto OVERVIEW_POINT = canvas->NodePoint(3, 2);
        canvas->Zoom(2, 0);
        QVERIFY(canvas->NodePoint(3, 2).x() > OVERVIEW_POINT.x());
        canvas->FitAll();
        QCOMPARE(canvas->NodePoint(3, 2), OVERVIEW_POINT);
        QVERIFY(!editor->MoveNode(2, 16));
        QVERIFY(editor->MoveNode(3, 640));
        QVERIFY(script->toPlainText().contains("  00:40 /set_target life=50%  // phase two"));
        script->undo();
        QCOMPARE(options->Snapshot(), snapshot);
        script->redo();
        QCOMPARE(editor->Model().nodes[1].frame, 640);
        script->undo();
        QTest::qWait(60);
        const auto start = canvas->NodePoint(3, 2);
        QVERIFY(start.x() >= canvas->PlotRect().left());
        const auto FINISH   = start + QPoint(60, 0);
        const auto EXPECTED = canvas->FrameAt(FINISH.x());
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(canvas, FINISH, 30);
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, FINISH);
        QCOMPARE(editor->Model().nodes[1].frame, EXPECTED);
        QTest::keyClick(canvas, Qt::Key_Right);
        QCOMPARE(editor->Model().nodes[1].frame, EXPECTED + 1);
        QTest::keyClick(canvas, Qt::Key_Delete);
        QCOMPARE(editor->Model().nodes.size(), 2);
        script->undo();
        script->undo();
        script->undo();
        QCOMPARE(options->Snapshot(), snapshot);

        editor->AddNode(80, 2);
        auto *node_dialog = window.findChild<QDialog *>("flowNodeDialog");
        QTRY_VERIFY(node_dialog && node_dialog->isVisible());
        auto *time  = node_dialog->findChild<QDoubleSpinBox *>("flowNodeTime");
        auto *life  = node_dialog->findChild<QDoubleSpinBox *>("flowNodeValue_targetLife");
        auto *apply = node_dialog->findChild<QPushButton *>("applyFlowNode");
        QVERIFY(time && life && apply);
        life->setValue(25);
        time->setValue(5.5);
        QCOMPARE(options->Snapshot(), snapshot); // Proxy inputs must never leak into configuration.
        apply->click();
        QTRY_VERIFY(!node_dialog->isVisible());
        QVERIFY(script->toPlainText().endsWith("00:05.5 /set_target life=25%"));
        QCOMPARE(editor->Model().TargetEvents().front().frame, 88);
        script->undo();
        QCOMPARE(options->Snapshot(), snapshot);
        editor->EditNode(2);
        QTRY_VERIFY(node_dialog->isVisible());
        QVERIFY(!time->isEnabled());
        node_dialog->reject();
        QCOMPARE(options->Snapshot(), snapshot);
        editor->EditNode(3);
        life->setValue(35);
        node_dialog->reject();
        QCOMPARE(options->Snapshot(), snapshot);
        editor->EditNode(3);
        life->setValue(35);
        apply->click();
        QVERIFY(script->toPlainText().contains("  00:30 /set_target life=35%  // phase two"));
        script->undo();
        QCOMPARE(options->Snapshot(), snapshot);

        QTest::mouseDClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->NodePoint(3, 2));
        QTRY_VERIFY(node_dialog->isVisible());
        QCOMPARE(life->value(), 50.);
        node_dialog->reject();
        const auto EMPTY = canvas->NodePoint(3, 2) + QPoint(120, 0);
        QTest::mouseDClick(canvas, Qt::LeftButton, Qt::NoModifier, EMPTY);
        QTRY_VERIFY(node_dialog->isVisible());
        QCOMPARE(time->value(), canvas->FrameAt(EMPTY.x()) / 16.);
        QCOMPARE(life->value(), 50.);
        node_dialog->reject();
        QCOMPARE(options->Snapshot(), snapshot);

        editor->EditNode(3);
        script->appendPlainText("# concurrent edit");
        const auto CHANGED = script->toPlainText();
        apply->click();
        QVERIFY(node_dialog->isVisible() && !apply->isEnabled());
        QCOMPARE(script->toPlainText(), CHANGED);
        node_dialog->reject();
        script->undo();
        QCOMPARE(options->Snapshot(), snapshot);
        editor->EditNode(3);
        options->SetInputsEnabled(false);
        QVERIFY(!node_dialog->isVisible());
        QVERIFY(!editor->MoveNode(3, 80) && !editor->RemoveNode(3));
        QVERIFY(!window.findChild<QToolButton *>("addFlowNode")->isEnabled());
        options->SetInputsEnabled(true);
        script->appendPlainText("bad instruction");
        QVERIFY(!editor->MoveNode(3, 80));
        QVERIFY(!window.findChild<QToolButton *>("addFlowNode")->isEnabled());
        QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(options->Snapshot(), snapshot);
        options->findChild<QDoubleSpinBox *>("seconds")->setValue(30);
        QVERIFY(window.findChild<QLabel *>("flowTimelineNotice")->text().contains(QStringLiteral("2 个超出")));
        QCOMPARE(table->item(1, 0)->foreground().color(), QColor(desktop::theme::Muted));
        options->findChild<QDoubleSpinBox *>("seconds")->setValue(300);
        QCOMPARE(table->item(1, 0)->foreground().color(), QColor(desktop::theme::Text));
        QCOMPARE(options->Snapshot(), snapshot);
        QString error;
        QVERIFY2(options->RestoreSnapshot(snapshot, error), qPrintable(error));
        auto legacy = snapshot;
        legacy.insert("version", 3);
        legacy["specialization"] = 0;
        QVERIFY2(options->RestoreSnapshot(legacy, error), qPrintable(error));
        QCOMPARE(options->Config().target_events.size(), std::size_t(2));
        QVERIFY2(options->RestoreSnapshot(snapshot, error), qPrintable(error));
        dialog->close();
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            script->setPlainText(desktop::FlowMacroFromValues(desktop::FlowDefaults()) +
                                 QStringLiteral("\n00:30 /set_target life=70%\n01:00 /set_target distance=20\n01:15 "
                                                "/set_target distance=3\n02:00 /set_target life=30%"));
            QTest::qWait(200);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-flow-preview.png"));
            editor->OpenEditor();
            QTest::qWait(100);
            QVERIFY(dialog->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-flow-timeline.png"));
            editor->EditNode(9);
            QTest::qWait(100);
            QVERIFY(node_dialog->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-flow-node.png"));
            node_dialog->reject();
            dialog->close();
        }
        window.close();
    }

    void encounterTargetSwitches()
    {
        Workbench window;
        window.resize(1410, 900);
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *school = options->findChild<QComboBox *>("specialization");
        school->setCurrentIndex(school->findData("hjy"));
        options->findChild<QSpinBox *>("iterations")->setValue(100);
        options->findChild<QCheckBox *>("raidFull")->setChecked(true);
        options->GainsAction()->setChecked(true);
        QTimer::singleShot(50, &window, [&window] {
            auto *dialog = window.findChild<QDialog *>("encounterDialog");
            if (!dialog) return;
            dialog->findChild<QToolButton *>("addTarget")->click();
            dialog->findChild<QDoubleSpinBox *>("defense")->setValue(13000);
            dialog->findChild<QDoubleSpinBox *>("openingLife")->setValue(60);
            dialog->findChild<QToolButton *>("addHealth")->click();
            dialog->findChild<QToolButton *>("addSwitch")->click();
            auto *table = dialog->findChild<QTableWidget *>("targetSwitches");
            qobject_cast<QDoubleSpinBox *>(table->cellWidget(0, 0))->setValue(5);
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT"))
                dialog->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-encounter.png");
            dialog->findChild<QPushButton *>("applyEncounter")->click();
            if (dialog->isVisible()) dialog->reject();
        });
        window.findChild<QToolButton *>("editTargets")->click();
        const auto snapshot = options->Snapshot();
        QString error;
        SimulationOptions restored;
        QVERIFY2(restored.RestoreSnapshot(snapshot, error), qPrintable(error));
        auto cfg = restored.Config();
        QCOMPARE(cfg.encounter.targets.size(), 2u);
        QCOMPARE(cfg.encounter.switches.at(1).frame, 80);
        QCOMPARE(cfg.encounter.targets[1].initial.shield, 13000);
        QCOMPARE(cfg.encounter.targets[1].initial.life, .6);
        const auto compiled = rt::MacroCompiler::Compile(cfg.book->default_macro, desktop::MacroOptions(restored.Specialization()));
        QVERIFY(compiled.second.empty());
        auto rules = desktop::MakeRules(cfg);
        rt::Simulation<decltype(rules)> sim(compiled.first.program, rules);
        auto handle = JX3DPS::engine::Create();
        const auto result = JX3DPS::engine::Batch(handle.get(),cfg,cfg.book->default_macro,{2,42,640,1},true,nullptr,false,true);
        double total = 0;
        for (int i=0;i<2;++i) {
            sim.Start(640,rt::IterationSeed(42,i));
            sim.Run();
            QCOMPARE(sim.GetState().target_index,1);
            bool second=false, lingering=false;
            total += sim.TotalDamage([&](const rt::DamageIntent &hit,JX3DPS::value_t){
                if(hit.frame>=80) {
                    if(hit.target==1) second=true;
                    else lingering=true;
                } else QCOMPARE(hit.target,0);
            });
            QVERIFY(second);
            QVERIFY(lingering);
        }
        QCOMPARE(result.primary.mean_damage,total/2.);
        QCOMPARE(result.histogram.size(),24u);
        QCOMPARE(result.dps_series.size(),40u);
        cfg.encounter.switches = {{0,1},{80,0},{200,1}};
        DebugSimulator debugger;
        debugger.SetOptions(cfg, 320, 42);
        QVERIFY(debugger.Initialize(desktop::Text(cfg.book->default_macro),error));
        QCOMPARE(debugger.GetPlayerState().targetId,2);
        while (!debugger.IsFinished()) debugger.Continue();
        QCOMPARE(debugger.GetPlayerState().targetId,2);
        const auto hits = debugger.TakeEvents();
        QVERIFY(std::ranges::any_of(hits,[](const auto &hit){return hit.frame>=80 && hit.frame<200 && hit.target=="目标 1";}));
        desktop::CombatHistory trace;
        trace.Append(debugger.TakeHistory());
        QCOMPARE(trace.TargetNames(), QStringList({"目标 1", "目标 2"}));
        for (const auto &[frame, expected] : {std::pair{79, 1}, {80, 0}, {199, 0}, {200, 1}}) {
            const auto snapshot = trace.At(frame);
            QVERIFY(snapshot);
            QCOMPARE(snapshot->state.target_index, expected);
        }
        cfg.encounter.targets[1].enter=5;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,rt::season50::Prepare(cfg));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            window.findChild<QToolButton *>("startButton")->click();
            QTRY_VERIFY(window.findChild<QLabel *>("meanDps")->text()!="--");
            QTest::qWait(180);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-dashboard.png"));
        }
        window.findChild<QToolButton *>("singleTraceButton")->click();
        auto *picker = window.findChild<QComboBox *>("damageTargetPicker");
        auto *events = window.findChild<QTableView *>("damageEvents");
        QVERIFY(picker && events);
        QTRY_COMPARE_WITH_TIMEOUT(picker->count(), 3, 10000);
        window.findChild<QPushButton *>("nav_events")->click();
        QTRY_VERIFY(picker->isVisible());
        const auto *model = events->model();
        const int all = model->rowCount();
        int combined = 0;
        for (int i : {1, 2}) {
            picker->setCurrentIndex(i);
            QVERIFY(model->rowCount() > 0);
            combined += model->rowCount();
            for (int row = 0; row < model->rowCount(); ++row) {
                QCOMPARE(model->index(row, 6).data().toString(), picker->currentData().toString());
            }
        }
        QCOMPARE(combined, all);
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT"))
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-target-events.png"));
        picker->setCurrentIndex(0);
        QCOMPARE(model->rowCount(), all);
    }

    void flowMacroDrivesSimulation()
    {
        SimulationOptions options;
        auto             *choice = options.findChild<QComboBox *>("specialization");
        auto             *flow   = options.findChild<CodeEditor *>("flowMacroEditor");
        flow->setPlainText("/set_target level=52 shield=4500 life=25% distance=3 vulnerable=5%\n/set_player "
                           "qidian=3\n00:02 /set_target distance=30");
        QString error;
        QVERIFY2(options.CheckFlowMacro(error), qPrintable(error));
        for (auto code : { "tx", "mw", "gfj" }) {
            choice->setCurrentIndex(choice->findData(code));
            const auto cfg = options.Config();
            QCOMPARE(cfg.target.level, 52);
            QCOMPARE(cfg.target.shield, 4500);
            QCOMPARE(cfg.target.life, .25);
            QCOMPARE(cfg.target.vulnerable, 51);
            QCOMPARE(cfg.target_events.size(), std::size_t(1));
            DebugSimulator dbg;
            dbg.SetOptions(cfg, 160, 7);
            QVERIFY(dbg.Initialize(desktop::Text(cfg.book->default_macro), error));
            QCOMPARE(dbg.GetPlayerState().targetLifePercent, .25);
            if (cfg.book->code == "tx") {
                QCOMPARE(dbg.GetPlayerState().qidian, 3);
            }
            while (!dbg.IsFinished()) {
                dbg.Continue();
            }
            QVERIFY(!dbg.TakeEvents().isEmpty());
        }
    }

    void flowMacroPersistenceAndValidation()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        const auto *options  = window.findChild<SimulationOptions *>();
        auto       *flow     = window.findChild<CodeEditor *>("flowMacroEditor");
        auto       *rotation = window.findChild<MacroEditor *>("macroEditor");
        QVERIFY(!window.findChild<QDialog *>("targetSettingsDialog"));
        QVERIFY(!window.findChild<QToolButton *>("openTargetSettings"));
        QVERIFY(!window.findChild<QSpinBox *>("targetLevel"));
        const auto SOURCE = QStringLiteral("# keep comments\n/set_target level=52 life=50%\n/set_player qidian=3");
        flow->setPlainText(SOURCE);
        rotation->SetBreakpoint(1, true);
        const auto ROTATION_SOURCE = rotation->toPlainText();
        QString    error;
        QVERIFY2(options->CheckFlowMacro(error), qPrintable(error));
        const auto snapshot = options->Snapshot();
        QCOMPARE(snapshot.value("flowMacro").toString(), SOURCE);
        QCOMPARE(snapshot.value("values").toObject().value("targetLevel").toInt(), 52);
        const QTemporaryDir DIRECTORY;
        const auto          PATH = DIRECTORY.filePath("flow.json");
        QVERIFY2(options->ExportConfiguration(PATH, error), qPrintable(error));
        SimulationOptions restored;
        QVERIFY2(restored.ImportConfiguration(PATH, error), qPrintable(error));
        QCOMPARE(restored.Snapshot(), snapshot);
        auto legacy = snapshot;
        legacy["version"]        = 4;
        legacy["specialization"] = 0;
        legacy.remove("flowMacro");
        auto values = legacy.value("values").toObject();
        values.insert("targetLevel", 127);
        values.insert("mwStyle", 0);
        legacy.insert("values", values);
        QVERIFY2(restored.RestoreSnapshot(legacy, error), qPrintable(error));
        QCOMPARE(restored.Config().target.level, 54);
        QCOMPARE(restored.Config().target.shield, 6592);
        const auto MIGRATED = restored.Snapshot();
        auto       mismatch = snapshot;
        mismatch.insert("values", values);
        QVERIFY(!restored.RestoreSnapshot(mismatch, error));
        QCOMPARE(restored.Snapshot(), MIGRATED);
        flow->appendPlainText(QStringLiteral("/set_target life=wrong"));
        QVERIFY(!options->CheckFlowMacro(error));
        QVERIFY(error.contains(QStringLiteral("第 4 行")));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, options->ActiveConfig());
        QVERIFY(!options->ExportConfiguration(PATH, error));
        window.findChild<QToolButton *>("startButton")->click();
        QVERIFY(!window.findChild<BatchWorker *>());
        QVERIFY(window.findChild<QLabel *>("simulationResult")->text().contains(QStringLiteral("流程宏")));
        QCOMPARE(rotation->toPlainText(), ROTATION_SOURCE);
        QVERIFY(rotation->HasBreakpoint(1));
        const auto INVALID_SOURCE = flow->toPlainText();
        options->SaveSettings();
        const SimulationOptions draft;
        QCOMPARE(draft.findChild<CodeEditor *>("flowMacroEditor")->toPlainText(), INVALID_SOURCE);
        QVERIFY(!draft.CheckFlowMacro(error));
        QCOMPARE(draft.Snapshot().value("values"), snapshot.value("values"));
        flow->undo();
        QCOMPARE(flow->toPlainText(), SOURCE);
        QVERIFY(options->CheckFlowMacro(error));
        QCOMPARE(options->Snapshot(), snapshot);
        window.findChild<QToolButton *>("debugButton")->click();
        window.findChild<QToolButton *>("startButton")->click();
        const auto *session = window.findChild<DebugSession *>();
        QTRY_COMPARE(session->GetState(), DebugSession::PAUSED);
        QVERIFY(flow->isReadOnly());
        QCOMPARE(session->GetDebugInfo().targetLifePercent, .5);
        QCOMPARE(session->GetDebugInfo().qidian, 3);
        window.findChild<QPushButton *>("nav_simulation")->click();
        window.findChild<QToolButton *>("openFlowMacroHelp")->click();
        auto *help = window.findChild<QDialog *>("flowMacroHelpDialog");
        QTRY_VERIFY(help->isVisible());
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(flow->toPlainText(), SOURCE);
        QCOMPARE(rotation->toPlainText(), ROTATION_SOURCE);
        help->close();
        window.findChild<QAction *>("debugStop")->trigger();
        QVERIFY(!flow->isReadOnly());
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-flow-macro.png"));
        }
        QVERIFY(window.close());
    }

    void historyChartInteractions()
    {
        desktop::HistoryChart chart;
        chart.resize(850, 310);
        chart.show();
        chart.SetPoints({
            { 1, 0 },
            { 2, 0 },
            { 3, 0 }
        });
        for (int i = 0; i < 3; ++i) {
            QVERIFY(chart.PlotRect().contains(chart.PointPosition(i)));
        }
        chart.SetPoints({
            { 10, 30000 },
            { 11, 36000 },
            { 12, 34000 }
        });
        chart.SetReference(50000);
        for (int i = 0; i < 3; ++i) {
            QVERIFY(chart.PlotRect().contains(chart.PointPosition(i)));
        }
        quint64 selected  = 0;
        chart.runSelected = [&selected](quint64 id) {
            selected = id;
        };
        QTest::mouseClick(&chart, Qt::LeftButton, Qt::NoModifier, chart.PointPosition(0).toPoint());
        QCOMPARE(selected, quint64(10));
        QTest::keyClick(&chart, Qt::Key_Right);
        QCOMPARE(selected, quint64(11));
        QTest::keyClick(&chart, Qt::Key_Left);
        QCOMPARE(selected, quint64(10));
        chart.SetReference(std::nullopt);
        chart.SetPoints({
            { 13, 34000 }
        });
        QCOMPARE(chart.PointPosition(0).x(), chart.PlotRect().center().x());
        chart.SetPoints({});
        QVERIFY(chart.accessibleDescription().contains(QStringLiteral("尚无")));
        QCOMPARE(chart.grab().toImage().pixelColor(10, 80), QColor(desktop::theme::Surface));
    }

    void singleWindowTitleBar()
    {
        Workbench window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *navigation = window.findChild<QWidget *>("topNavigation");
        QVERIFY(navigation);
        QCOMPARE(window.windowTitle(), QStringLiteral("JX3DPS"));
        const auto bars = window.findChildren<TitleBar *>();
#if __has_include(<QWKWidgets/widgetwindowagent.h>)
#    if defined(Q_OS_MACOS) && !QWINDOWKIT_CONFIG(FORCE_QT_WINDOW_CONTEXT)
        const bool useQwk = QGuiApplication::platformName() == QStringLiteral("cocoa");
#    else
        const bool useQwk = true;
#    endif
        if (useQwk) {
            QCOMPARE(bars.size(), 1);
            auto *bar = bars.first();
            auto *agent = window.GetWindowAgent();
            QVERIFY(agent);
            QCOMPARE(agent->titleBar(), bar);
            QCOMPARE(bar->mapTo(&window, QPoint()), QPoint());
            QCOMPARE(bar->height(), desktop::theme::NavigationHeight);
            QCOMPARE(bar->width(), window.width());
            QCOMPARE(bar->Widget(TitleBar::CUSTOM), navigation);
            QCOMPARE(navigation->geometry(), bar->rect());
            QCOMPARE(window.ContentWidget()->mapTo(&window, QPoint()).y(), bar->height());
            QCOMPARE(bar->grab().toImage().pixelColor(3, 3), QColor(desktop::theme::Canvas));
            auto *title = qobject_cast<QLabel *>(bar->Widget(TitleBar::TITLE));
            QVERIFY(title);
            QCOMPARE(title->text(), window.windowTitle());
            auto *items = navigation->findChild<QWidget *>("centeredNavigation");
            auto *status = navigation->findChild<QLabel *>("engineStatus");
            QVERIFY(items && status);
            QVERIFY(!agent->isHitTestVisible(navigation));
            QVERIFY(!agent->isHitTestVisible(items));
            QVERIFY(!agent->isHitTestVisible(status));
            for (auto *button : items->findChildren<QPushButton *>()) {
                QVERIFY(agent->isHitTestVisible(button));
            }
            QVERIFY(title->mapTo(navigation, title->rect().topRight()).x() < items->geometry().left());
            QVERIFY(items->geometry().right() < status->mapTo(navigation, QPoint()).x());
#    if defined(Q_OS_MACOS) && !QWINDOWKIT_CONFIG(FORCE_QT_WINDOW_CONTEXT)
            QCOMPARE(window.frameGeometry().top(), window.geometry().top());
            auto *buttons = agent->systemButtonArea();
            QVERIFY(buttons && buttons->isVisible());
            auto *icon = bar->Widget(TitleBar::ICON);
            QVERIFY(icon && buttons->geometry().right() < icon->x());
            QVERIFY(!bar->Widget(TitleBar::MIN_BUTTON));
            QVERIFY(!bar->Widget(TitleBar::MAX_BUTTON));
            QVERIFY(!bar->Widget(TitleBar::CLOSE_BUTTON));
            QVERIFY(!window.testAttribute(Qt::WA_ContentsMarginsRespectsSafeArea));
#    else
            QVERIFY(bar->Widget(TitleBar::MIN_BUTTON));
            QVERIFY(status->geometry().right() < bar->Widget(TitleBar::MIN_BUTTON)->geometry().left());
            QVERIFY(bar->Widget(TitleBar::MAX_BUTTON));
            QVERIFY(bar->Widget(TitleBar::CLOSE_BUTTON));
            QCOMPARE(agent->systemButton(QWK::WidgetWindowAgent::Minimize), bar->Widget(TitleBar::MIN_BUTTON));
            QCOMPARE(agent->systemButton(QWK::WidgetWindowAgent::Maximize), bar->Widget(TitleBar::MAX_BUTTON));
            QCOMPARE(agent->systemButton(QWK::WidgetWindowAgent::Close), bar->Widget(TitleBar::CLOSE_BUTTON));
#    endif
            return;
        }
#endif
        QVERIFY(!window.GetWindowAgent());
        QVERIFY(bars.isEmpty());
        QVERIFY(!window.windowFlags().testFlag(Qt::FramelessWindowHint));
        QCOMPARE(navigation->mapTo(&window, QPoint()).y(), 0);
    }

    void titleNavigationClicks()
    {
        Workbench window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *navigation = window.findChild<QWidget *>("topNavigation");
        auto *items = window.findChild<QWidget *>("centeredNavigation");
        auto *status = window.findChild<QLabel *>("engineStatus");
        QVERIFY(navigation && items && status);
        QCOMPARE(window.findChildren<QWidget *>("topNavigation").size(), 1);
        QCOMPARE(items->findChildren<QPushButton *>().size(), 5);
        for (const QSize size : { QSize(1120, 820), QSize(1366, 900) }) {
            window.resize(size);
            // Apply pending frame geometry changes before measuring movement caused by a click.
            QCoreApplication::processEvents();
            QTRY_COMPARE(navigation->width(), size.width());
            const auto center = items->mapTo(&window, items->rect().center());
            QVERIFY(std::abs(center.x() - window.rect().center().x()) <= 1);
            QVERIFY(std::abs(center.y() - status->mapTo(&window, status->rect().center()).y()) <= 1);
            QVERIFY(status->isVisible());
            const auto origin = window.pos();
            for (const auto *name : { "nav_raid", "nav_analysis", "nav_replay", "nav_settings", "nav_simulation" }) {
                auto *button = items->findChild<QPushButton *>(QString::fromLatin1(name));
                QVERIFY(button);
                // Dispatch via QWindow so QWK's drag handling participates in the hit test.
                QTest::mouseClick(window.windowHandle(), Qt::LeftButton, {}, button->mapTo(&window, button->rect().center()));
                QTRY_VERIFY(button->isChecked());
                QCOMPARE(window.pos(), origin);
                QCOMPARE(items->mapTo(&window, items->rect().center()), center);
            }
        }
    }

    void raidPartyFormations()
    {
        namespace raid      = JX3DPS::raid;
        auto        t       = raid::Preset(0);
        const auto &catalog = raid::Catalog();
        for (auto &[code, role] : catalog["roles"].items()) {
            QVERIFY(catalog["formations"].contains(code));
        }
        t["leaders"] = { 0, 7, 0, 0, 0 };
        t["party"][15]["emit"].erase("tianluo");
        raid::UpgradeFormations(t);
        QVERIFY(t["leaders"] == raid::Json::array({ 1, 7, 11, 16, 21 }));
        raid::SwapMembers(t, 0, 2);
        raid::SwapMembers(t, 2, 6);
        QVERIFY(t["leaders"] == raid::Json::array({ 7, 1, 11, 16, 21 }));
        raid::Validate(t);
        t["leaders"][1] = 7;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, raid::Validate(t));

        t                  = raid::Preset(0);
        t["sec"]           = 45;
        t["party"][20]     = raid::Member("tlgd", 21);
        const auto with    = raid::Request(t);
        const auto without = raid::Request(t, 16, raid::ExcludeFormation);
        for (int i = 0; i < 25; ++i) {
            if (i / 5 != 3) {
                QVERIFY(with["party"][i] == without["party"][i]);
            } else {
                QVERIFY(with["party"][i]["formation"] == "天罗阵");
                QVERIFY(without["party"][i]["formation"] == "");
            }
        }
        raid::Control a, b;
        const auto    first     = raid::Run(with, 1, 1, true, a);
        const auto    second    = raid::Run(without, 1, 1, true, b);
        bool          changed   = false;
        int           parties   = 0;
        bool          partyCrit = false;
        for (auto &event : first["first"]["emissions"]) {
            const auto &key = catalog["rules"][event[1].get<int>()]["k"];
            if (key == "daozong") {
                QVERIFY(event[0] == 11 && event[4] == (1 << 10));
                QVERIFY(event[8] >= 11 && event[8] <= 15);
                partyCrit |= event[8] != event[0];
                QVERIFY(std::any_of(first["first"]["events"].begin(), first["first"]["events"].end(), [&](const raid::Json &hit) {
                    return hit[1] == event[8] && hit[0].get<int>() + 1 == event[2] && hit[2] == event[6] && hit[4] == 1;
                }));
            }
            if (key != "tianluo") {
                continue;
            }
            int id = event[0];
            QVERIFY(id == 16 || id == 21);
            parties |= id == 16 ? 1 : 2;
            QCOMPARE(event[4].get<int>(), 31 << (id - 1));
            QVERIFY(std::any_of(first["first"]["casts"].begin(), first["first"]["casts"].end(), [&](const raid::Json &cast) {
                return cast[1] == id && cast[0] < event[2] && cast[2] == event[5] && cast[3] == event[6];
            }));
        }
        QVERIFY(partyCrit);
        QCOMPARE(parties, 3);
        for (size_t i = 0; i < first["members"].size(); ++i) {
            auto &m     = first["members"][i];
            auto &other = second["members"][i];
            QVERIFY(m[2] == other[2]);
            if (m[0] >= 16 && m[0] <= 20) {
                changed |= m[1] != other[1];
            } else {
                QVERIFY(m[1] == other[1]);
            }
        }
        QVERIFY(changed);
        t["shared"]    = false;
        const auto off = raid::Request(t);
        for (const auto &p : off["party"]) {
            QVERIFY(p["formation"] == "" && p["out"].empty());
        }
    }

    void raidFormationScopes()
    {
        namespace raid = JX3DPS::raid;
        auto t         = raid::Preset(0);
        t["sec"]       = 60;
        for (const auto &[slot, code] :
             std::map<int, std::string>{
                 { 0,  "fysj" },
                 { 5,  "ztg"  },
                 { 10, "wsj"  },
                 { 15, "shxj" },
                 { 20, "fysj" }
        })
        {
            t["party"][slot] = raid::Member(code, slot + 1);
        }
        t["mechanics"] = {
            { 32, "闪避", 14 },
            { 64, "闪避", 7  }
        };
        const auto   &rules   = raid::Catalog()["rules"];
        auto          request = raid::Request(t);
        raid::Control a, b;
        auto          result = raid::Run(request, 4, 2, true, a);
        auto          replay = raid::Run(request, 4, 1, true, b);
        QVERIFY(result["members"] == replay["members"] && result["coverage"] == replay["coverage"]);
        QVERIFY(result["first"] == replay["first"]);
        int  sources = 0;
        bool cross = false, evade = false, duan = false, wan = false, zang = false;
        for (const auto &e : result["first"]["emissions"]) {
            const int   id = e[0], mask = e[4];
            const auto &r = rules[e[1].get<int>()];
            if (r["form"] != true) {
                continue;
            }
            if (r["scope"] == "raid6") {
                int picked = e.at(9);
                QCOMPARE(std::popcount(unsigned(picked)), 6);
                QVERIFY((mask & ~picked) == 0);
                cross   |= (mask & ~request["party"][id - 1]["nearMask"].get<int>()) != 0;
                sources |= 1 << (id - 1);
                QVERIFY(e[6] == "驱夜断愁");
            } else if (r["scope"] == "self") {
                QCOMPARE(mask, 1 << (id - 1));
            } else {
                QCOMPARE(mask & ~request["party"][id - 1]["nearMask"].get<int>(), 0);
            }
            if (r["k"] == "cjevade") {
                QVERIFY(id == 11 && e[8] == 14 && e[2] == 33 && e[3] == 113);
                evade = true;
            }
            duan |= r["k"] == "duanshi" && e[6] == "引窍";
            wan  |= r["k"] == "wanling" && (e[6] == "弛风鸣角" || e[6] == "没石饮羽");
            zang |= r["k"] == "zangjian" && e[6] == "莺鸣柳";
        }
        QCOMPARE(sources, 1 | (1 << 20));
        QVERIFY(cross && evade && duan && wan && zang);
    }

    void raidSharedAuras()
    {
        namespace raid = JX3DPS::raid;
        auto t         = raid::Preset(5);
        t["sec"]       = 75;
        for (int i = 5; i < 9; ++i) {
            t["party"][i]["tal"]   = raid::Json::array();
            t["party"][i]["macro"] = "/cast [nobuff:碎星辰] 碎星辰\n/cast 三环套月";
        }
        t["party"][9]          = raid::Member("tx", 10);
        t["party"][9]["macro"] = "/cast 三环套月";
        const auto all         = raid::Request(t);
        int        key         = -1;
        for (const auto &r : raid::Catalog()["rules"]) {
            if (r["k"] == "sui") {
                key = r["idx"];
            }
        }
        QVERIFY(key >= 0);
        const auto none = raid::Trace(raid::Request(t, raid::AllProviders, key));
        for (int i = 6; i < 9; ++i) {
            t["party"][i]["emit"]["sui"]["enabled"] = false;
        }
        const auto    one = raid::Trace(raid::Request(t));
        raid::Control control;
        const auto    four = raid::Run(all, 1, 1, true, control);
        QVERIFY(four["first"]["values"] == one["values"]);
        auto amount = [](const raid::Json &fight, int who) {
            for (auto &v : fight["values"]) {
                if (v[0] == who) {
                    return v[1].get<qint64>();
                }
            }
            return qint64(0);
        };
        QCOMPARE(amount(one, 6), amount(none, 6));
        QVERIFY(amount(one, 10) > amount(none, 10));
        QCOMPARE(amount(one, 11), amount(none, 11));
        int merged = 0;
        for (auto &v : four["coverage"]) {
            if (v[0] == 0 && v[1] == key) {
                ++merged;
                QVERIFY(v[2] > 0 && v[2] <= v[4].get<int>() * 75 * 16);
            }
        }
        QCOMPARE(merged, 1);
    }

    void raidProcTiming()
    {
        namespace raid = JX3DPS::raid;
        auto t         = raid::Preset(5);
        t["sec"]       = 90;
        raid::Control                      c;
        auto                               result = raid::Run(raid::Request(t), 3, 2, true, c);
        const auto                        &first  = result["first"];
        std::map<std::pair<int, int>, int> next;
        qint64                             sum = 0, logged = 0;
        bool                               strain = false;
        for (auto &e : first["emissions"]) {
            const auto &r = raid::Catalog()["rules"][e[1].get<int>()];
            if (const int cd = r.value("icd", 0)) {
                auto &ready = next[{ e[0], e[1] }];
                QVERIFY(e[2] >= ready);
                ready = e[2].get<int>() + cd;
            }
            if (r["k"] == "tlcrit") {
                strain = true;
                QCOMPARE(e[3].get<int>(), std::min(90 * 16, e[2].get<int>() + 160));
                QCOMPARE(e[4].get<int>(), 1 << 15);
            }
            if (r["k"] == "zhonghe") {
                QVERIFY(e[10] >= 1 && e[10] <= 100);
                QVERIFY(e[9] != "" || e[11] == 0);
                sum += e[11].get<qint64>();
            }
        }
        for (auto &e : first["events"]) {
            if (e[2] == "乱暮浊茵阵·附伤（估算）") {
                QVERIFY(e[1] >= 21 && e[1] <= 25 && e[4] == 0);
                logged += e[3].get<qint64>();
            }
        }
        QVERIFY(strain && sum > 0 && next.size() >= 3);
        QCOMPARE(sum, logged);
    }

    void raidCastCompletion()
    {
        namespace raid = JX3DPS::raid;
        auto t = raid::Preset(0);
        t["sec"] = 12;
        t["leaders"] = {1, 6, 11, 16, 21};
        auto firstProc = [&](const char *code, const char *macro, const char *effect, raid::Json talents, bool precombat = false) {
            auto &m = t["party"][5];
            m = raid::Member(code, 6);
            m["macro"] = macro;
            m["tal"] = talents;
            m["recipes"] = m["equipment"] = raid::Json::array();
            m["stats"]["haste"] = 0;
            m["stats"]["crit"] = 10000;
            m["precombat"] = precombat;
            m["emit"][effect]["enabled"] = true;
            const auto trace = raid::Trace(raid::Request(t));
            for (const auto &e : trace.at("emissions")) {
                if (e[0] == 6 && raid::Catalog()["rules"][e[1].get<int>()]["k"] == effect) return e[2].get<int>();
            }
            return -1;
        };
        const auto none = raid::Json::array();
        QCOMPARE(firstProc("jyj", "/scast 追命箭\n/sfcast 罡风镖法", "jingyu", none), -1);
        QCOMPARE(firstProc("jyj", "/scast 追命箭", "jingyu", none), 49);
        QCOMPARE(firstProc("dj", "/scast 蝎心\n/sfcast 灵蛊", "dujing", none), -1);
        QCOMPARE(firstProc("dj", "/scast 蝎心", "dujing", none), 29);
        QCOMPARE(firstProc("dj", "/scast 蝎心", "dujing", {"蝎毒"}), 1);
        QCOMPARE(firstProc("mw", "/scast 宫", "mowen", {"鹿鸣"}), 1);
        QCOMPARE(firstProc("tx", "/scast 碎星辰", "chun", none), -1);
        QCOMPARE(firstProc("tx", "/scast 三环套月", "chun", none), 1);
        QCOMPARE(firstProc("tlgd", "/scast 蚀肌弹\n/sfcast 心无旁骛", "tianluo", {"横断天枢"}, true), -1);
        QCOMPARE(firstProc("tlgd", "/scast 蚀肌弹", "tianluo", {"横断天枢"}, true), 29);
        QCOMPARE(firstProc("tlgd", "/scast 暴雨梨花针", "tianluo", none), 8);
        QCOMPARE(firstProc("tlgd", "/scast 暴雨梨花针\n/sfcast 心无旁骛", "tianluo", none), -1);
    }

    void raidMistAndWeakness()
    {
        namespace raid = JX3DPS::raid;
        auto team = raid::Preset(0);
        team["sec"] = 12;
        auto &healer = team["party"][5];
        healer = raid::Member("ls", 6);
        healer["macro"] = "/scast 逐云寒蕊";
        healer["talentIds"] = {"", "", "", "", "", "", "", "", ""};
        healer["emit"].erase("mist");
        healer["emit"]["piao"]["scope"] = "raid";
        auto &tank = team["party"][0];
        tank = raid::Member("tg", 1);
        tank["talentIds"] = {"", "", "", "", "44566", "", "", "", ""};
        tank["macro"] = "/scast 盾飞";
        team["party"][6] = raid::Member("tx", 7);
        raid::UpgradeFormations(team);
        const auto trace = raid::Trace(raid::Request(team));
        bool mist = false, weak = false;
        for (const auto &e : trace.at("emissions")) {
            if (e[0] == 6) {
                QVERIFY(e[1] == 81);
                const auto mask = e[4].get<unsigned>();
                QVERIFY((mask & 64u) && !(mask & ~0x3e0u));
                mist = true;
            }
            if (e[0] == 1 && e[1] == 8) {
                QCOMPARE(e[7].get<int>(), 2);
                weak = true;
            }
        }
        QVERIFY(mist && weak);
    }

    void raidDrumAndMistConditions()
    {
        namespace raid = JX3DPS::raid;
        auto t = raid::Preset(0);
        t["sec"] = 75;
        t["dist"] = 4;
        auto &party = t["party"];
        for (int seat = 1; seat <= 25; ++seat) {
            auto &member = party[seat - 1];
            member = raid::Member("tl", seat);
            member["macro"] = "/scast 龙吟";
            member["opt"]["haste"] = 0;
        }
        auto &receiver = party[6];
        receiver = raid::Member("tx", 7);
        receiver["precombat"] = false;
        receiver["stats"]["haste"] = 0;
        receiver["delay"] = 0;
        receiver["macro"] = "/cast [buff:团·号令三军>=60&bufftime:团·号令三军>30] 三环套月";
        party[5]["macro"] = "/scast 号令三军";
        party[5]["opt"]["primary"] = 9600;
        party[7]["macro"] = "/scast 龙吟\n/scast 穿云\n/scast 号令三军";
        party[7]["opt"]["primary"] = 7680;
        const auto drums = raid::Trace(raid::Request(t));
        for (int frame : {529, 561}) {
            QVERIFY(std::ranges::any_of(drums.at("casts"), [&](const auto &event) {
                return event[1] == 7 && event[0] == frame;
            }));
        }
        t["sec"] = 10;
        receiver = raid::Member("hjy", 7);
        receiver["precombat"] = false;
        // 零加速时第二次持续伤害恰在第 97 帧先破隐，宏不能同帧再施放。
        receiver["stats"]["haste"] = 0;
        receiver["stats"]["haste_percent"] = 0;
        receiver["food"] = false;
        receiver["equipment"] = raid::Json::array();
        receiver["tal"] = raid::Json::array();
        receiver["recipes"] = raid::Json::array();
        receiver["macro"] = "/cast [buff:团·逐云隐匿] 商阳指";
        party[5] = raid::Member("ls", 6);
        party[5]["macro"] = "/scast 逐云寒蕊";
        party[5]["talentIds"] = {"", "", "", "", "", "", "", "", ""};
        const auto mist = raid::Trace(raid::Request(t));
        std::vector<int> frames;
        for (const auto &cast : mist.at("casts")) if (cast[1] == 7) frames.push_back(cast[0].get<int>());
        QVERIFY(frames == std::vector<int>({1, 33, 65}));
    }

    void raidDrumReplacement()
    {
        namespace raid = JX3DPS::raid;
        auto team = raid::Preset(0);
        team["sec"] = 70;
        auto &tank = team["party"][0];
        tank = raid::Member("tl", 1);
        tank["talentIds"] = {"15115", "", "", "42574", "", "", "", "", ""};
        tank["emit"].erase("pozhen"); // Plain v8.0 save with a recipient filter on the old skill.
        tank["emit"]["gu"]["scope"] = "p7";
        team["party"][6] = raid::Member("tx", 7);
        raid::UpgradeFormations(team);
        QVERIFY(tank["emit"]["pozhen"] == tank["emit"]["gu"]);
        for (auto macro : {"/scast 号令三军", "/scast 破阵乐"}) {
            tank["macro"] = macro;
            const auto trace = raid::Trace(raid::Request(team));
            int count = 0;
            for (const auto &e : trace.at("emissions")) {
                if (e[0] != 1) continue;
                QVERIFY(e[1] == 80 && e[6] == "破阵乐");
                QCOMPARE(e[2].get<int>(), 17 + 16 * count);
                QCOMPARE(e[3].get<int>(), 65 + 48 * count);
                QCOMPARE(e[4].get<int>(), 1 << 6);
                ++count;
            }
            QCOMPARE(count, 20);
        }
        tank["macro"] = "/scast 破阵乐\n/sfcast 撼如雷";
        const auto clipped = raid::Trace(raid::Request(team));
        for (const auto &e : clipped.at("emissions")) QVERIFY(e[0] != 1 || e[1] != 80);
    }

    void raidBaDaoTankCriticals()
    {
        namespace raid = JX3DPS::raid;
        auto team = raid::Preset(0);
        team["sec"] = 90;
        team["dist"] = 4;
        team["leaders"][1] = 7;
        auto &party = team["party"];
        for (int i = 0; i < 25; ++i) {
            party[i] = raid::Member("tl", i + 1);
            party[i]["macro"] = "/cast 撼如雷";
            party[i]["opt"]["tankCrit"] = 100;
        }
        party[0]["macro"] = "/cast 穿云"; // Same attack from outside the squad.
        auto &leader = party[6];
        leader = raid::Member("baj", 7);
        leader["macro"] = "/cast 破釜沉舟";
        leader["precombat"] = false;
        leader["stats"]["crit"] = 0;
        leader["equipment"] = raid::Json::array();
        leader["recipes"] = raid::Json::array();
        leader["tal"] = raid::Json::array();
        leader["emit"]["badao"]["enabled"] = false;
        auto &tank = party[5];
        for (const auto &[code, skill] : std::map<std::string, std::string>{
                 {"tl", "穿云"}, {"mz", "赤日轮"}, {"tg", "盾飞"}, {"xs", "普渡四方"}}) {
            tank = raid::Member(code, 6);
            tank["macro"] = "/cast " + skill;
            tank["opt"]["tankCrit"] = 100;
            tank["opt"]["swingCrit"] = 0;
            const auto trace = raid::Trace(raid::Request(team));
            int last = -32;
            for (const auto &e : trace.at("emissions")) {
                if (e[1] != 61) continue;
                const int frame = e[2];
                if (last < 0) QCOMPARE(frame, code == "tg" ? 3 : 1);
                QVERIFY(frame >= last + 32);
                QVERIFY(e[0] == 7 && e[4] == (1 << 6) && e[6] == skill && e[7] == 1 && e[8] == 6);
                last = frame;
            }
            QVERIFY(last > 0);
            QVERIFY(trace.at("values").size() == 1);
            tank["opt"]["tankCrit"] = 0;
            const auto quiet = raid::Trace(raid::Request(team));
            QVERIFY(std::ranges::none_of(quiet.at("emissions"), [](const auto &e) { return e[1] == 61; }));
        }
        tank["opt"].erase("tankCrit");
        tank["opt"].erase("swingCrit");
        const auto legacy = raid::Request(team);
        raid::UpgradeFormations(team);
        QVERIFY(legacy == raid::Request(team));
        raid::BatchSession compiled(legacy), ordinary(legacy, ~0u, false);
        QVERIFY(compiled.RunBlock(0, 8, true) == ordinary.RunBlock(0, 8, true));
    }

    void raidTankSwings()
    {
        namespace raid = JX3DPS::raid;
        auto team = raid::Preset(0);
        team["sec"] = 30;
        team["dist"] = 4;
        team["leaders"][1] = 7;
        auto &members = team["party"];
        members[6] = raid::Member("gfj", 7);
        auto &tank = members[5];
        auto attacks = [&] {
            const auto trace = raid::Trace(raid::Request(team));
            std::vector<std::pair<int, std::string>> hits;
            for (const auto &e : trace.at("emissions")) {
                if (e[0] == 7 && e[8] == 6) hits.emplace_back(e[2].get<int>(), e[6].get<std::string>());
            }
            return hits;
        };
        struct Swing { std::string code, cast, name; int first, gap; };
        for (const auto &s : std::vector<Swing>{ {"tl", "穿云", "梅花枪法", 1, 25}, {"mz", "赤日轮", "大漠刀法", 1, 15},
                                                 {"tg", "盾飞", "卷雪刀", 3, 22}, {"xs", "普渡四方", "六合棍", 1, 25} }) {
            tank = raid::Member(s.code, 6);
            tank["macro"] = "/cast " + s.cast;
            tank["opt"]["tankCrit"] = 0;
            tank["opt"]["swingCrit"] = 10000;
            const auto hits = attacks();
            int next = s.first;
            for (const auto &[frame, name] : hits) {
                QVERIFY(name == s.name);
                QCOMPARE(frame, next);
                next += s.gap;
            }
            QVERIFY(next >= 30 * 16);
        }
        members[6] = raid::Member("tlgd", 7);
        QVERIFY(attacks().empty()); // 六合棍 is physical even for an internal tank.
        tank["opt"]["tankCrit"] = 100;
        QVERIFY(!attacks().empty());
        members[6] = raid::Member("gfj", 7);
        tank = raid::Member("tl", 6);
        tank["opt"]["tankCrit"] = 0;
        tank["opt"]["swingCrit"] = 10000;
        tank["macro"] = "/cast 撼如雷";
        QVERIFY(attacks().empty());
        tank["macro"] = "/cast 龙吟";
        team["dist"] = 8;
        QVERIFY(attacks().empty());
    }

    void raidSingleHitAndSharedTarget()
    {
        namespace raid = JX3DPS::raid;
        auto  t        = raid::Preset(0);
        auto &party    = t["party"];
        for (int i = 0; i < 25; ++i) {
            party[i]                            = raid::Member("tl", i + 1);
            party[i]["macro"]                   = "/cast 龙吟";
            party[i]["emit"]["jing"]["enabled"] = false;
        }
        t["sec"]        = 10;
        t["seed"]       = 14;
        t["leaders"][1] = 7;
        t["mechanics"]  = {
            { 41, "被会心", 7 }
        };
        auto &p                          = party[6];
        p                                = raid::Member("baj", 7);
        p["emit"]["badao"]["enabled"]    = false;
        p["emit"]["baenergy"]["enabled"] = false;
        const auto buff                  = raid::Trace(raid::Request(t));
        p["emit"]["baguard"]["enabled"]  = false;
        const auto plain                 = raid::Trace(raid::Request(t));
        QCOMPARE(buff["events"].size(), plain["events"].size());
        int changed = 0;
        for (size_t i = 0; i < plain["events"].size(); ++i) {
            auto &a = buff["events"][i];
            if (a != plain["events"][i]) {
                ++changed;
                QVERIFY(a[0] == 42 && a[2] == "霜风刀法" && a[4] == 1);
            }
        }
        QCOMPARE(changed, 1);

        t["sec"]          = 25;
        t["mechanics"]    = raid::Json::array();
        t["leaders"][1]   = 6;
        party[0]          = raid::Member("tg", 1);
        party[0]["macro"] = "/cast 盾飞";
        p                 = raid::Member("fsj", 7);
        p["tal"][2]       = "偃守孤旌";
        p["macro"]        = "/cast [tbuff:虚弱] 偃守孤旌\n/cast 斩刀\n/cast 盾刀";
        const auto weak   = raid::BatchSession(raid::Request(t)).RunBlock(0, 2, true).at("first");
        QVERIFY(std::ranges::any_of(weak["events"], [](const auto &e) { return e[2] == "流血(DOT)"; }));
        party[0]["emit"]["xu"]["enabled"] = false;
        const auto none                   = raid::Trace(raid::Request(t));
        QVERIFY(std::ranges::none_of(none["events"], [](const auto &e) { return e[2] == "流血(DOT)"; }));
    }

    void raidFieldHandoff()
    {
        namespace raid                       = JX3DPS::raid;
        auto t                               = raid::Preset(0);
        t["sec"]                             = 45;
        auto &party                          = t["party"];
        auto &receiver                       = party[6];
        receiver                             = raid::Member("zxg", 7);
        receiver["precombat"]                = true;
        receiver["macro"]                    = "/cast [buff:团·破苍穹] 四象轮回";
        party[7]                             = raid::Member("zxg", 8);
        party[7]["tal"]                      = { "抱阳" };
        party[7]["macro"]                    = "/cast 破苍穹";
        party[7]["emit"]["cang"]["scope"]    = "p7";
        party[18]["emit"]["cang"]["enabled"] = false;
        const auto  batch                    = raid::BatchSession(raid::Request(t)).RunBlock(0, 2, true);
        const auto &first                    = batch.at("first");
        const auto &fields                   = first.at("effectiveFields");
        QVERIFY(std::ranges::any_of(fields, [](const auto &e) {
            return e[0] == 8 && e[2] == 512 && e[3] == 720 && e[4] == 64;
        }));
        QVERIFY(std::ranges::any_of(first["casts"], [](const auto &e) { return e[1] == 7 && e[0] == 512; }));
        QVERIFY(std::ranges::any_of(batch["stats"]["coverage"], [](const auto &e) { return e[0] == 8 && e[2] == 2 * (720 - 512); }));
    }

    void raidTalentAndFieldExpiry()
    {
        namespace raid = JX3DPS::raid;
        auto t         = raid::Preset(0);
        t["sec"]       = 90;
        auto &party    = t["party"];
        for (auto code : { "tl", "tg", "ys", "lj", "bt" }) {
            auto member                   = raid::Member(code, 1);
            member["opt"]["talentAction"] = 1;
            QVERIFY(raid::SupportOptions(member)["talentAction"] == 1);
            member["talentIds"] = std::vector<std::string>(9);
            QVERIFY(raid::SupportOptions(member)["talentAction"] == 0);
        }
        for (auto code : { "xs", "tg", "xz", "lj", "ls" }) {
            auto       m      = raid::Member(code, 1);
            const auto legacy = raid::SupportOptions(m);
            m["talentIds"]    = std::vector<std::string>(9);
            const auto empty  = raid::SupportOptions(m);
            for (const auto &r : raid::Catalog()["rules"]) {
                if (r.contains("talentId") && r["from"][0] == code) {
                    const auto key = r["k"].get<std::string>();
                    QVERIFY(legacy[key] == 1 && empty[key] == 0);
                }
            }
        }
        auto &ls        = party[21];
        ls["talentIds"] = { "28710", "", "28421", "", "", "", "", "", "" };
        ls["macro"]     = "/cast 逐云寒蕊";
        auto result     = raid::Trace(raid::Request(t));
        for (const auto &e : result["emissions"]) {
            QVERIFY(e[0] != 22 || e[1] != 3);
        }
        const auto &skills = result["support"]["22"]["skills"];
        QVERIFY(std::ranges::any_of(skills, [](const auto &v) { return v[0] == "逐云寒蕊" && v[1] == 74 * 16; }));

        for (const auto code : { "tx", "zxg" }) {
            const bool sword                     = std::string_view(code) == "tx";
            party[18]["emit"]["cang"]["enabled"] = false;
            for (int id : { 7, 8 }) {
                auto &m        = party[id - 1];
                m              = raid::Member(code, id);
                m["tal"]       = raid::Json::array();
                m["precombat"] = false;
                m["macro"]     = sword ? "/cast [buff:团·碎星辰] 三环套月\n/cast [nobuff:碎星辰] 碎星辰"
                                       : "/cast [buff:团·破苍穹] 四象轮回\n/cast [nobuff:破苍穹] 破苍穹";
            }
            result     = raid::Trace(raid::Request(t));
            int fields = 0;
            for (const auto &e : result["casts"]) {
                if (e[1] != 7 && e[1] != 8) {
                    continue;
                }
                QVERIFY(e[3] == (sword ? "碎星辰" : "破苍穹"));
                ++fields;
            }
            QVERIFY(fields >= 4);
        }
    }

    void raidFieldEligibility()
    {
        namespace raid = JX3DPS::raid;
        auto team      = raid::Preset(0);
        for (auto code : { "tx", "zxg" }) {
            const bool        sword      = std::string_view(code) == "tx";
            const std::string key        = sword ? "sui" : "cang";
            auto             &source     = team["party"][5];
            source                       = raid::Member(code, 6);
            source["emit"][key]["scope"] = "raid"; // Old exports defaulted to raid.
            for (int i : { 6, 7, 10 }) {
                team["party"][i] = raid::Member(sword ? "gfj" : "hjy", i + 1);
            }
            team["party"][6]["x"] = 10;
            team["party"][7]["x"] = 10.1;
            auto destinations     = [&] {
                const auto request = raid::Request(team);
                for (const auto &link : request["party"][5]["out"]) {
                    if (raid::Catalog()["rules"][link[0].get<int>()]["k"] == key) {
                        return link[1].get<unsigned>();
                    }
                }
                return 0u;
            };
            QCOMPARE(destinations(), 0u);
            source["tal"] = raid::Json::array();
            QCOMPARE(destinations() & ((1u << 6) | (1u << 7) | (1u << 10)), 1u << 6);
            source["emit"][key]["scope"] = "p11";
            QCOMPARE(destinations(), 0u);
        }
    }

    void raidFormationBonuses()
    {
        namespace raid = JX3DPS::raid;
        auto team      = raid::Preset(0);
        team["sec"]    = 30;
        auto &party    = team["party"];
        for (int i = 0; i < 25; ++i) {
            party[i]                            = raid::Member("tl", i + 1);
            party[i]["macro"]                   = "/cast 龙吟";
            party[i]["emit"]["jing"]["enabled"] = false;
        }
        auto amounts = [&] {
            raid::Control control;
            auto          report = raid::Run(raid::Request(team), 6, 2, true, control);
            const auto   &rows   = report["members"];
            const auto   &r      = rows[rows.size() - 1];
            return std::pair{ r[1].get<int64_t>(), r[2].get<int64_t>() };
        };
        auto &leader                         = party[5];
        auto &dps                            = party[6];
        leader                               = raid::Member("wf", 6);
        leader["emit"]["zhonghe"]["enabled"] = false;
        dps                                  = raid::Member("gfj", 7);
        const auto active                    = amounts();
        team["shared"]                       = false;
        dps["stats"]["damage_percent"]       = 31;
        dps["stats"]["crit_basis_points"]    = 500;
        QCOMPARE(active.first, amounts().first);
        team["shared"]   = true;
        leader           = raid::Member("lhj", 6);
        dps              = raid::Member("tx", 7);
        dps["macro"]     = "/cast 三环套月";
        team["dist"]     = 5;
        const auto melee = amounts();
        QVERIFY(melee.first > 0 && melee.second == 0);
        team["dist"] = 5.1;
        QCOMPARE(amounts().first, 0);
        leader            = raid::Member("ztg", 6);
        dps               = raid::Member("zxg", 7);
        dps["macro"]      = "/cast 四象轮回";
        team["dist"]      = 22;
        const auto ranged = amounts();
        QVERIFY(ranged.first > 0 && ranged.second == 0);
    }

    void raidThunderSources()
    {
        namespace raid = JX3DPS::raid;
        auto team      = raid::Preset(0);
        team["sec"]    = 45;
        auto &party    = team["party"];
        for (int i = 0; i < 25; ++i) {
            party[i]                            = raid::Member("tl", i + 1);
            party[i]["macro"]                   = "/cast 龙吟";
            party[i]["emit"]["jing"]["enabled"] = false;
        }
        party[6]      = raid::Member("axzy", 7);
        auto simulate = [&](bool own, bool ally) {
            party[6]["macro"] = own ? "/scast 撼如雷\n/cast 穿云" : "/cast 穿云";
            party[7]["macro"] = ally ? "/scast 撼如雷" : "/cast 龙吟";
            raid::Control control;
            return raid::Run(raid::Request(team), 8, 2, true, control);
        };
        const auto none     = simulate(false, false);
        const auto external = simulate(false, true);
        const auto personal = simulate(true, false);
        const auto both     = simulate(true, true);
        QVERIFY(external["members"][0][1] > none["members"][0][1]);
        QVERIFY(external["members"][0][2] == none["members"][0][2]);
        QVERIFY(both["members"] == personal["members"]);
        QVERIFY(std::ranges::none_of(both["first"]["effectiveFields"], [](const auto &e) {
            return e[0] == 8 && (e[4].template get<int>() & 64);
        }));
    }

    void raidTalentSources()
    {
        namespace raid = JX3DPS::raid;
        auto t = raid::Preset(0);
        t["sec"] = 12;
        auto &p = t["party"][5];
        p = raid::Member("tx", 6);
        p["tal"] = raid::Json::array();
        p["talentIds"] = {"", "", "", "", "18799", "", "", "", ""};
        raid::UpgradeFormations(t);
        QVERIFY(p["tal"] == raid::Json::array({"故长"}));
        auto emitted = [&](int key) {
            const auto trace = raid::Trace(raid::Request(t));
            return std::ranges::any_of(trace.at("emissions"), [&](const auto &e) { return e[0] == 6 && e[1] == key; });
        };
        p["macro"] = "/cast 碎星辰";
        QVERIFY(!emitted(17));
        p["talentIds"][4] = "";
        QVERIFY(emitted(17));
        p = raid::Member("xz", 6);
        p["macro"] = "/cast 宫";
        p["opt"]["fang"] = 0;
        QVERIFY(!emitted(14));
        p["opt"]["fang"] = 1;
        QVERIFY(emitted(14));
        p = raid::Member("axzy", 6);
        p["macro"] = "/cast 撼如雷";
        p["tal"] = raid::Json::array();
        QVERIFY(!emitted(79));
        p["tal"] = {"激雷"};
        QVERIFY(emitted(79));
    }

    void raidSameFrameHealing()
    {
        namespace raid = JX3DPS::raid;
        auto t = raid::Preset(0);
        t["sec"] = 10;
        auto &p = t["party"][5];
        for (const auto code : {"lj", "xz"}) {
            const bool needle = std::string_view(code) == "lj";
            p = raid::Member(code, 6);
            p["opt"]["target"] = 8;
            if (needle) {
                p["opt"]["inkBook"] = 0;
                p["macro"] = "/scast 彼针\n/scast 握针";
            } else {
                p["opt"]["fang"] = 0;
                p["macro"] = "/scast 商\n/scast 角\n/scast 宫\n/scast 商";
            }
            const auto trace = raid::Trace(raid::Request(t));
            const auto &events = trace.at("emissions");
            const int tick = needle ? 25 : 77;
            auto recipients = [&](std::string_view skill) {
                for (const auto &e : events)
                    if (e[0] == 6 && e[2] == tick && e[6] == skill) return e[4].get<int>();
                return 0;
            };
            QVERIFY(recipients(needle ? "彼针" : "宫") & (1 << 6));
            QCOMPARE(recipients(needle ? "握针" : "商"), 1 << 7);
        }
        p = raid::Member("ztg", 6);
        p["tal"] = {"蛰微", "风萦", "一阳来复"};
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, raid::UpgradeFormations(t));
        p = raid::Member("xs", 6);
        t["phases"] = {{1, 29}};
        p["macro"] = "/cast [buff:普渡四方] 拿云式\n/cast 普渡四方";
        p["talentIds"] = {"", "", "", "", "", "17750", "5929", "", ""};
        auto execute = [&] {
            const auto trace = raid::Trace(raid::Request(t));
            return std::ranges::any_of(trace.at("casts"), [](const auto &c) { return c[1] == 6 && c[3] == "拿云式"; });
        };
        QVERIFY(!execute());
        p["talentIds"][2] = "24891";
        QVERIFY(execute());
    }

    void raidDynamicCritAndRoot()
    {
        namespace raid = JX3DPS::raid;
        auto t = raid::Preset(0);
        t["sec"] = 30;
        for (auto &m : t["party"]) {
            for (auto &effect : m["emit"]) effect["enabled"] = false;
        }
        auto &leader = t["party"][5];
        leader = raid::Member("tlgd", 6);
        leader["macro"] = "/cast 蚀肌弹";
        auto &ally = t["party"][6];
        ally = raid::Member("wsj", 7);
        ally["macro"] = "/scast 平湖断月\n/cast 听雷";
        ally["stats"]["crit"] = 0;
        ally["stats"]["crit_basis_points"] = 6500;
        for (auto key : {"tal", "recipes", "equipment"}) ally[key] = raid::Json::array();
        auto stats = [&] {
            raid::Control control;
            auto result = raid::Run(raid::Request(t), 16, 2, true, control);
            for (auto &row : result["members"]) {
                if (row[0] == 7) return row;
            }
            return raid::Json();
        };
        const auto boosted = stats();
        leader["emit"]["tianluo"]["enabled"] = false;
        const auto plain = stats();
        ally["stats"]["crit_basis_points"] = 7000;
        const auto flat = stats();
        QVERIFY(boosted[3]["断潮"] == flat[3]["断潮"]);
        QVERIFY(boosted[3]["断潮"][1] > plain[3]["断潮"][1]);
        for (auto code : {"zxg", "txj"}) {
            ally = raid::Member(code, 7);
            // 隔离火离定身分支。鬼遁战前已布三灯时，起卦会强制水坎。
            if (std::string_view(code) == "txj") ally["precombat"] = false;
            ally["macro"] = std::string_view(code) == "zxg" ? "/cast 六合独尊" : "/cast 起火卦\n/cast 祝由·火离";
            t["mechanics"] = raid::Json::array();
            const auto normal = stats();
            t["mechanics"] = {{0, "定身", 480}};
            const auto rooted = stats();
            QVERIFY(rooted[1] > normal[1] && rooted[2] > normal[2]);
        }
    }

    void raidBaselineReuse()
    {
        namespace raid = JX3DPS::raid;
        auto t         = raid::Preset(3);
        t["sec"]       = 25;
        raid::Control       control;
        raid::BaselineCache cache;
        auto                verify = [&](int reused) {
            const auto q    = raid::Request(t);
            const auto hot  = raid::Run(q, 4, 2, true, control, &cache);
            const auto cold = raid::Run(q, 4, 1, true, control);
            QVERIFY(hot.at("reusedBaselines") == reused);
            QVERIFY(hot.at("members") == cold.at("members"));
            QVERIFY(hot.at("coverage") == cold.at("coverage"));
            QVERIFY(hot.at("first") == cold.at("first"));
        };
        verify(0);
        t["leaders"][1] = 7;
        t["party"][6]["x"] = 19;
        verify(19);
        t["party"][6]["stats"]["attack_base"] = 6000;
        verify(18);
        t["seed"] = 21;
        verify(0);
        t["mechanics"] = {{0, "定身", 200}};
        verify(0);
        verify(19);
    }

    void raidMemberDistanceAndValidation()
    {
        namespace raid             = JX3DPS::raid;
        auto team                  = raid::Preset(0);
        team["sec"]                = 30;
        team["shared"]             = false;
        team["party"][16]["macro"] = "/cast 宫";
        team["party"][5]["x"]      = 20;
        const auto near            = raid::Trace(raid::Request(team));
        team["party"][5]["x"]      = 21;
        const auto far             = raid::Trace(raid::Request(team));
        QVERIFY(near["values"] == far["values"]);
        QVERIFY(std::ranges::any_of(far["values"], [](const auto &row) { return row[0] == 17 && row[1] > 0; }));

        team["party"][0]                        = raid::Member("bt", 1);
        team["party"][0]["opt"]["talentAction"] = 0;
        auto debug                              = raid::Request(team);
        debug["watch"]                          = 1;
        const auto rejected                     = raid::Trace(debug);
        QVERIFY(rejected["debug"][0][4] == 8);
        team["party"][0] = raid::Member("tl", 1);
        team["phases"]   = {
            { 0, 80 }
        };
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, raid::Validate(team));
        team["phases"] = {
            { 1, 0.55 }
        };
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, raid::Validate(team));
        team["phases"] = {
            { 1, 1 }
        };
        raid::Validate(team);
        team["party"][0]["supportBooks"] = raid::Json::array();
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, raid::Validate(team));
        team["party"][0] = raid::Member("tg", 1);
        auto &opt        = team["party"][0]["opt"];
        opt["fort"]      = 0;
        opt["block"]     = 175;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, raid::Validate(team));
        opt["fort"] = 1;
        raid::Validate(team);
    }

    void raidPrayerCoverage()
    {
        namespace raid                   = JX3DPS::raid;
        auto team                        = raid::Preset(0);
        team["sec"]                      = 20;
        auto &weak                       = team["party"][0];
        weak                             = raid::Member("mz", 1);
        weak["opt"]["prayer"]            = 0;
        weak["macro"]                    = "/cast [tnobuff:戒火] 戒火斩\n/cast 朝圣言";
        auto &strong                     = team["party"][1];
        strong["macro"]                  = "/cast 朝圣言";
        strong["emit"]["sheng"]["scope"] = "p17";
        const auto  result               = raid::BatchSession(raid::Request(team)).RunBlock(0, 1, false);
        const auto &first                = result.at("first");
        int         self = 0, other = 0, end = 0;
        for (const auto &e : first.at("effectivePrayers")) {
            if (e[0] == 2) {
                end = e[3];
            } else if (e[0] == 1) {
                const int duration = e[3].get<int>() - e[2].get<int>();
                if (e[4].get<int>() & (1 << 16)) {
                    QVERIFY(end > 0 && e[2] >= end);
                    self += duration;
                }
                if (e[4].get<int>() & (1 << 17)) {
                    other += duration;
                }
            }
        }
        QVERIFY(self > 0 && self < other);
        QCOMPARE(other, 128);
    }

    void raidBatchMatchesSerial()
    {
        namespace raid        = JX3DPS::raid;
        auto team             = raid::Preset(3);
        team["sec"]           = 60;
        const auto    request = raid::Request(team);
        raid::Control a, b;
        const auto    serial   = raid::Run(request, 8, 1, true, a);
        const auto    parallel = raid::Run(request, 8, 4, true, b);
        QCOMPARE(b.completed.load(), 8);
        QVERIFY(serial.at("members") == parallel.at("members"));
        QVERIFY(serial.at("coverage") == parallel.at("coverage"));
        QVERIFY(serial.at("first") == parallel.at("first"));
        QCOMPARE(parallel.at("first").at("values").size(), size_t(19));
        QVERIFY(!parallel.at("first").at("links").empty());
    }

    void raidRotationEquivalence()
    {
        namespace raid = JX3DPS::raid;
        for (int preset : { 0, 1, 3, 5 }) {
            auto team      = raid::Preset(preset);
            team["sec"]    = 90;
            team["phases"] = {
                { 35, 60 },
                { 68, 18 }
            };
            team["mechanics"] = {
                { 45,  "被会心", 7   },
                { 114, "闪避",   19  },
                { 60,  "定身",   140 }
            };
            if (preset == 1) {
                // Pollen timing now depends on a teammate's actual macro.
                team["party"][21]["macro"] = "/cast [buff:团·圣浴明心] 逐云寒蕊\n/cast 白芷含芳";
            }
            const auto         request = raid::Request(team);
            raid::BatchSession compiled(request);
            raid::BatchSession ordinary(request, ~0u, false);
            // Workers can start away from zero. The plan must not depend
            // on which iteration was assigned to the worker first.
            for (int start : { 29, 0, 73 }) {
                const auto reference = ordinary.RunBlock(start, 4, true);
                const auto actual    = compiled.RunBlock(start, 4, true);
                QVERIFY(actual == reference);
            }
            const auto    reference = ordinary.RunBlock(0, 12, true);
            raid::Control control;
            const auto    shared = raid::Run(request, 12, 3, true, control);
            QVERIFY(shared.at("first") == reference.at("first"));
            QVERIFY(shared.at("members") == reference.at("stats").at("members"));
            QVERIFY(shared.at("coverage") == reference.at("stats").at("coverage"));
        }
    }

    void raidMemberSettings()
    {
        namespace raid = JX3DPS::raid;
        // Mixed-school weapon hits use target defense. Character buffs still
        // follow the school's own attack type.
        const auto &catalog = raid::Catalog();
        for (const auto &rule : catalog.at("rules")) {
            if (rule["k"] == "jing" || rule["k"] == "sui") {
                for (auto code : {"yjj", "fysj"}) {
                    QCOMPARE(raid::MatchesSchool(rule, catalog["roles"][code]), rule["k"] == "jing");
                }
            }
        }
        auto food = JX3DPS::engine::Scenario("gfj");
        food.base_major = 2491;
        food.permanents = {{"食品辅助", "云芝竹沥羹·精（主属）"}};
        const auto prepared = JX3DPS::runtime::season50::Prepare(food, true);
        QCOMPARE(prepared->effective_major, 2649);
        QCOMPARE(food.base_major.value(), 2491);
        SimulationOptions editor(nullptr, SimulationOptions::Mode::Member);
        auto zhe = JX3DPS::engine::Scenario("ztg");
        zhe.talents = {"蛰微", "神封", "玉枕", "涣风", "摧烟", "一阳来复", "茫缈", "封府", "清然"};
        editor.LoadMember(zhe, {});
        QVERIFY(editor.MemberConfig().talents == zhe.talents);
        QCOMPARE(editor.MemberTalents().at(0).toString(), QStringLiteral("38490"));
        QCOMPARE(editor.MemberTalents().at(5).toString(), QStringLiteral("38511"));
        for (const auto &book : JX3DPS::runtime::season50::Books()) {
            auto cfg = JX3DPS::engine::Scenario(book.code);
            editor.LoadMember(cfg, {});
            const auto saved = editor.MemberConfig();
            QVERIFY2(std::is_permutation(cfg.talents.begin(), cfg.talents.end(), saved.talents.begin(), saved.talents.end()),
                     book.code.data());
            QVERIFY2(std::is_permutation(cfg.recipes.begin(), cfg.recipes.end(), saved.recipes.begin(), saved.recipes.end()),
                     book.code.data());
            QVERIFY(saved.equipment == cfg.equipment);
            QCOMPARE(saved.attributes.attack_base, cfg.attributes.attack_base);
            QCOMPARE(saved.attributes.haste, cfg.attributes.haste);
        }
        auto raw = JX3DPS::engine::Scenario("tx");
        editor.LoadMember(raw, {});
        editor.findChild<QToolButton *>("memberRecommended")->click();
        auto equipped = editor.MemberConfig();
        QVERIFY(!equipped.permanents.empty() && !equipped.permanents.contains("阵法"));
        QCOMPARE(equipped.attributes.attack_base, raw.attributes.attack_base);
        auto roster        = raid::Preset(5);
        roster["party"][5] = raid::FromSolo(equipped, roster["party"][5]["macro"], 6);
        const auto request = raid::Request(roster);
        QVERIFY(request["party"][5]["config"]["permanents"].size() > 3);
        QVERIFY(!request["party"][6]["config"].contains("permanents"));
        editor.findChild<QToolButton *>("memberClear")->click();
        QVERIFY(editor.MemberConfig().permanents.empty());
        roster["party"][0]["permanents"] = {
            { "食品增强", "藤椒鱼片·精（加速)"    },
            { "食品辅助", "云芝竹沥羹·精（主属）" }
        };
        auto supp = raid::Request(roster)["party"][0];
        QVERIFY(supp["opt"]["primary"] == 9758);
        QVERIFY(supp["config"]["attributes"]["haste"] == 158);
        QVERIFY(roster["party"][0]["opt"]["haste"] == 0);
    }

    void raidCoreTalentDependencies()
    {
        namespace raid = JX3DPS::raid;
        auto check = [](const char *code, int childSlot, const char *child) {
            auto team = raid::Preset(0);
            auto &member = team["party"][6];
            member = raid::Member(code, 7);
            member["talentIds"] = std::vector<std::string>(9);
            if (std::string_view(code) == "txj") {
                member["talentIds"][0] = "25026";
                member["talentIds"][5] = "25383";
            } else if (std::string_view(code) == "baj") {
                member["talentIds"][0] = "25095";
                member["talentIds"][3] = "44396";
            } else {
                member["talentIds"][0] = "41740";
                member["talentIds"][4] = "37558";
            }
            try {
                const auto request = raid::Request(team);
                QVERIFY(!request.empty());
            } catch (...) {
                QFAIL("合法核心奇穴组合不应被拒绝");
            }
            member["talentIds"][childSlot] = child;
            if (std::string_view(code) == "txj") member["talentIds"][0] = "";
            if (std::string_view(code) == "baj") member["talentIds"][0] = "";
            if (std::string_view(code) == "fsj") member["talentIds"][0] = "";
            QVERIFY_THROWS_EXCEPTION(std::invalid_argument, raid::Request(team));
        };
        // The valid arrays above include the core and dependent talent. Removing
        // the core must fail with a dependency error in the saved-slot path.
        check("txj", 5, "25383");
        check("baj", 3, "44396");
        check("fsj", 4, "37558");
    }

    void raidModule()
    {
        Workbench window;
        window.resize(1440, 900);
        window.show();
        auto      *editor   = window.findChild<MacroEditor *>("macroEditor");
        const auto original = editor->toPlainText();
        window.findChild<QPushButton *>("nav_raid")->click();
        auto *page = window.findChild<desktop::RaidPage *>("raidPage");
        QVERIFY(page);
        QTRY_VERIFY_WITH_TIMEOUT(!page->Running(), 10000);
        auto *count = page->findChild<QSpinBox *>("raidRounds");
        auto *tabs  = page->findChild<QTabBar *>("raidTabs");
        auto *run   = page->findChild<QPushButton *>("raidRun");
        auto *stop  = page->findChild<QPushButton *>("raidCancel");
        auto *rank  = page->findChild<QTableWidget *>("raidRanking");
        QVERIFY(count && tabs && run && stop && rank);
        QCOMPARE(count->maximum(), 100000);
        QCOMPARE(rank->rowCount(), 19);
        count->setValue(100000);
        run->click();
        QVERIFY(page->Running());
        stop->click();
        QTRY_VERIFY_WITH_TIMEOUT(!page->Running(), 10000);
        QCOMPARE(rank->rowCount(), 19);
        count->setValue(qEnvironmentVariableIntValue("JX3DPS_RAID_BENCH") == 100000 ? 100000 : 8);
        QElapsedTimer clock;
        clock.start();
        run->click();
        const auto shot = [&](const QString &name) {
            if (!qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                return;
            }
            QTest::qWait(420);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-" + name + ".png"));
        };
        shot("running");
        QTRY_VERIFY_WITH_TIMEOUT(!page->Running(), 480000);
        qInfo() << "raid elapsed ms" << clock.elapsed() << page->findChild<QLabel *>("raidElapsed")->text()
                << page->findChild<QLabel *>("raidDps")->text();
        QVERIFY(run->isEnabled());
        QCOMPARE(rank->rowCount(), 19);
        for (int i = 0; i < 4; ++i) {
            tabs->setCurrentIndex(i);
            shot(QString::number(i));
        }
        tabs->setCurrentIndex(0);
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT") && count->value() == 8) {
            QTimer::singleShot(40, page, [page] {
                auto *menu = page->findChild<QMenu *>("raidFormationMenu");
                if (!menu) {
                    return;
                }
                menu->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-formation.png");
                menu->actions().last()->trigger();
                menu->close();
            });
            page->findChild<QPushButton *>("raidFormation3")->click();
            QTimer capture;
            int    affected = 0;
            connect(&capture, &QTimer::timeout, page, [&] {
                auto *impact = page->findChild<QDialog *>("raidImpact");
                if (!impact || !impact->isVisible()) {
                    return;
                }
                affected = impact->findChild<QTableWidget *>()->rowCount();
                impact->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-impact.png");
                impact->accept();
            });
            capture.start(40);
            QTRY_COMPARE_WITH_TIMEOUT(affected, 5, 10000);
        }
        auto *firstParty = page->findChild<QPushButton *>("raidFormation1");
        auto *lastParty  = page->findChild<QPushButton *>("raidFormation5");
        QVERIFY(firstParty && lastParty);
        QVERIFY(firstParty->text().startsWith("铁牢阵"));
        const auto lastTitle = lastParty->text();
        QTimer::singleShot(40, page, [page] {
            auto *menu = page->findChild<QMenu *>("raidFormationMenu");
            if (!menu) {
                return;
            }
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                menu->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-menu.png");
            }
            auto *pick = menu->findChild<QPushButton *>("raidLeader3");
            if (pick) {
                pick->click();
            } else {
                menu->close();
            }
        });
        firstParty->click();
        QVERIFY(firstParty->text().startsWith("云裳阵"));
        QCOMPARE(lastParty->text(), lastTitle);
        page->findChild<QPushButton *>("raidUndo")->click();
        QVERIFY(firstParty->text().startsWith("铁牢阵"));
        window.resize(1120, 768);
        shot("compact");
        window.findChild<QPushButton *>("nav_simulation")->click();
        QCOMPARE(editor->toPlainText(), original);
        QVERIFY(editor->isVisible());
    }

    void magpieShellNavigation()
    {
        Workbench window;
        window.resize(1206, 860);
        window.show();
        QTest::qWait(100);
        auto       *navigation = window.findChild<QWidget *>("topNavigation");
        auto       *editor     = window.findChild<MacroEditor *>("macroEditor");
        const auto *options    = window.findChild<SimulationOptions *>();
        const auto *pages      = window.findChild<QStackedWidget *>("workspacePages");
        QVERIFY(navigation);
        QVERIFY(!window.findChild<QWidget *>("navigationSidebar"));
        QCOMPARE(navigation->height(), desktop::theme::NavigationHeight);
        QCOMPARE(navigation->width(), window.width());
        QCOMPARE(navigation->grab().toImage().pixelColor(3, 3), QColor(desktop::theme::Canvas));
        QVERIFY(pages->mapTo(&window, QPoint()).x() <= 20);
        QVERIFY(pages->mapTo(&window, QPoint()).y() > navigation->mapTo(&window, navigation->rect().bottomLeft()).y());
        QTRY_VERIFY(window.findChild<QToolButton *>("debugButton")->isVisible());
        const auto snapshot = options->Snapshot();
        editor->appendPlainText(QStringLiteral("# 导航不丢失宏草稿"));
        editor->SetBreakpoint(2, true);
        const auto SOURCE   = editor->toPlainText();
        auto      *document = editor->document();
        const auto shot     = [&window](const QString &name) {
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                QTest::qWait(180);
                QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-magpie-" + name + ".png"));
            }
        };
        shot("simulation");
        auto *focus = window.findChild<QToolButton *>("focusMacro");
        focus->click();
        QTRY_VERIFY(!window.findChild<QWidget *>("configurationScroll")->isVisible());
        shot("focused-editor");
        focus->click();
        for (const auto *page : { "general", "about", "statistics", "skills", "gains", "hotspots", "timeline", "events", "buffs" }) {
            auto *button = window.findChild<QPushButton *>(QStringLiteral("nav_%1").arg(QString::fromLatin1(page)));
            QVERIFY(button);
            const QString KEY = QString::fromLatin1(page);
            if (button->parentWidget()->objectName() == "replayChildren")
                window.findChild<QPushButton *>("nav_replay")->click();
            if (KEY == "general" || KEY == "about") {
                window.findChild<QPushButton *>("nav_settings")->click();
            }
            if (button->parentWidget()->objectName() == "analysisChildren") {
                window.findChild<QPushButton *>("nav_analysis")->click();
            }
            QCoreApplication::processEvents();
            QVERIFY(button->isVisible());
            QTest::mouseClick(button, Qt::LeftButton);
            QCoreApplication::processEvents();
            QVERIFY(button->isChecked());
            QCOMPARE(options->Snapshot(), snapshot);
            QCOMPARE(editor->document(), document);
            QCOMPARE(editor->toPlainText(), SOURCE);
            QVERIFY(editor->HasBreakpoint(2));
            QVERIFY(pages->currentWidget()->isVisible());
            if (KEY == "hotspots") {
                QVERIFY(window.findChild<QLabel *>("hotspotSummary")->text().contains("性能采样"));
            }
            if (KEY == "events") {
                QCOMPARE(window.findChild<QTabWidget *>("analysisViews")->currentWidget(),
                         window.findChild<QTableView *>("damageEvents"));
            }
            QCOMPARE(window.findChild<QPushButton *>("nav_replay")->isChecked(),
                     button->parentWidget()->objectName() == "replayChildren");
            shot(QString::fromLatin1(page));
        }
        window.findChild<QPushButton *>("nav_simulation")->click();
        window.resize(1120, 820);
        QCoreApplication::processEvents();
        QCOMPARE(window.size(), QSize(1120, 820));
        QVERIFY(window.findChild<QWidget *>("gameAttributePanel")->isVisible());
        QCOMPARE(window.findChild<QScrollArea *>("configurationScroll")->horizontalScrollBar()->maximum(), 0);
        window.resize(1206, 860);
        window.findChild<QPushButton *>("nav_general")->click();
        auto *restore = window.findChild<QAbstractButton *>("restoreDrafts");
        restore->click();
        QVERIFY(!QSettings().value("workspace/restoreDrafts").toBool());
        restore->click();
        auto *size = window.findChild<QComboBox *>("editorFontSize");
        size->setCurrentIndex(size->findData(18));
        QCOMPARE(editor->font().pixelSize(), 18);
        auto *search = window.findChild<QLineEdit *>("searchSettings");
        search->setText(QStringLiteral("窗口尺寸"));
        QVERIFY(window.findChild<QAbstractButton *>("rememberGeometry")->isVisible());
        QVERIFY(!restore->isVisible());
        search->clear();
        QVERIFY(restore->isVisible());
        window.findChild<QPushButton *>("nav_simulation")->click();
        window.findChild<QSpinBox *>("iterations")->setValue(5);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(10);
        window.findChild<QToolButton *>("startButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QToolButton *>("startButton")->isEnabled(), 10000);
        QVERIFY(QLocale(QLocale::English).toDouble(window.findChild<QLabel *>("meanDps")->text()) > 0);
        for (const int ATTACK : { 11000, 10500, 12500, 14000 }) {
            window.findChild<QSpinBox *>("attackBase")->setValue(ATTACK);
            window.findChild<QToolButton *>("startButton")->click();
            QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QToolButton *>("startButton")->isEnabled(), 10000);
        }
        window.findChild<QPushButton *>("nav_statistics")->click();
        window.findChild<QTabWidget *>("resultTabs")->setCurrentIndex(0);
        QCOMPARE(window.findChild<QTableWidget *>("resultHistory")->rowCount(), 5);
        QVERIFY(window.findChild<QWidget *>("historyDpsChart")->accessibleDescription().contains(QStringLiteral("5 次运行")));
        shot("history");
        auto *chart = static_cast<desktop::HistoryChart *>(window.findChild<QWidget *>("historyDpsChart"));
        QTest::mouseClick(chart, Qt::LeftButton, Qt::NoModifier, chart->PointPosition(0).toPoint());
        QCOMPARE(window.findChild<QTableWidget *>("resultHistory")->currentRow(), 0);
        QTest::keyClick(chart, Qt::Key_Right);
        QCOMPARE(window.findChild<QTableWidget *>("resultHistory")->currentRow(), 1);
        const auto *details = window.findChild<QTextBrowser *>("resultDetails");
        QVERIFY(!details->isVisible());
        window.findChild<QPushButton *>("toggleResultDetails")->click();
        QVERIFY(details->isVisible());
        QVERIFY(details->toPlainText().contains(QStringLiteral("#2")));
        window.findChild<QPushButton *>("toggleResultDetails")->click();
        QVERIFY(!details->isVisible());
        window.findChild<QPushButton *>("nav_simulation")->click();
        QVERIFY(editor->isVisible());
        QTRY_VERIFY(window.findChild<QToolButton *>("startButton")->isVisible());
        QVERIFY(window.findChild<QToolButton *>("startButton")->isEnabled());
        window.findChild<QToolButton *>("startButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QToolButton *>("startButton")->isEnabled(), 10000);
        QCOMPARE(window.findChild<QTableWidget *>("resultHistory")->rowCount(), 6);
        window.findChild<QPushButton *>("nav_simulation")->click();
        window.resize(1120, 820);
        QCoreApplication::processEvents();
        QCOMPARE(window.size(), QSize(1120, 820));
        QVERIFY(editor->width() >= 250);
        const auto *debug_toggle = window.findChild<QToolButton *>("debugButton");
        QTRY_VERIFY(debug_toggle->isVisible());
        QVERIFY(debug_toggle->visibleRegion().contains(debug_toggle->rect().center()));
        const auto *more = window.findChild<QToolButton *>("macroMore");
        QVERIFY(more->isVisible());
        QVERIFY(more->visibleRegion().contains(more->rect().center()));
        shot("compact");
        for (const auto *button : navigation->findChildren<QPushButton *>()) {
            QVERIFY(button->isVisible());
            QVERIFY2(button->visibleRegion().boundingRect().contains(button->rect()), qPrintable(button->objectName()));
            QVERIFY(navigation->rect().contains(button->mapTo(navigation, button->rect().bottomRight())));
        }
        window.findChild<QPushButton *>("nav_settings")->click();
        QVERIFY(window.findChild<QPushButton *>("nav_general")->isVisible());
        QVERIFY(window.findChild<QPushButton *>("nav_settings")->isChecked());
        QVERIFY(!window.findChild<QWidget *>("replayChildren")->isVisible());
        QVERIFY(!window.findChild<QToolButton *>("toggleSidebar"));
        QVERIFY(window.close());
    }

    void singleEntryPointsAndReportNavigation()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        const auto *options = window.findChild<SimulationOptions *>();
        window.findChild<QSpinBox *>("iterations")->setValue(12);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(30);
        const auto CLICK_PAGE = [&](const char *key) {
            auto *button = window.findChild<QPushButton *>(QStringLiteral("nav_") + QString::fromLatin1(key));
            QVERIFY(button && button->isVisible());
            QTest::mouseClick(button, Qt::LeftButton);
        };
        for (const char *removed : {"nav_macro", "nav_character", "nav_profiles", "runMacroButton",
                                    "openMacroHelpFromAbout", "checkWorkspace", "calculateAttributeGains",
                                    "showAnalysis", "showRunHistory", "showTimeline", "rerunChangedInputs",
                                    "runWithHotspots", "runWithGains", "closeAnalysis"}) {
            QVERIFY2(!window.findChild<QObject *>(QString::fromLatin1(removed)), removed);
        }
        for (const char *name : {"startButton", "calculateInlineGains", "openMacroHelp", "singleTraceButton",
                                 "checkMacro", "configurationProfile", "focusMacro"}) {
            QCOMPARE(window.findChildren<QObject *>(QString::fromLatin1(name)).size(), 1);
        }
        auto *start = window.findChild<QToolButton *>("startButton");
        auto *history = window.findChild<QTableWidget *>("resultHistory");
        auto *sample = window.findChild<QToolButton *>("samplePerformance");
        auto *empty = window.findChild<QLabel *>("emptyReport");
        CLICK_PAGE("replay");
        QVERIFY(empty->isVisible() && empty->text().contains("单场运行"));
        QVERIFY(!window.findChild<QWidget *>("replayTools")->isVisible());
        CLICK_PAGE("analysis");
        QVERIFY(empty->isVisible() && !history->isVisible());
        CLICK_PAGE("hotspots");
        QVERIFY(!start->isVisible());
        QVERIFY(empty->isVisible() && empty->text().contains("性能采样"));
        CLICK_PAGE("gains");
        QVERIFY(empty->isVisible() && empty->text().contains("自动收益"));
        QCOMPARE(history->rowCount(), 0);
        CLICK_PAGE("simulation");
        sample->click();
        start->click();
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
        QCOMPARE(history->rowCount(), 1);
        QVERIFY(window.findChild<QPushButton *>("nav_hotspots")->isChecked());
        CLICK_PAGE("simulation");
        sample->click();
        window.findChild<QToolButton *>("calculateInlineGains")->click();
        start->click();
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
        QCOMPARE(history->rowCount(), 2);
        QVERIFY(options->AutoCalculateGains());
        CLICK_PAGE("analysis");
        CLICK_PAGE("gains");
        QVERIFY(window.findChild<QTableWidget *>("attributeGainsTable")->isVisible());
        CLICK_PAGE("simulation");
        window.findChild<QToolButton *>("singleTraceButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
        QVERIFY(window.findChild<QPushButton *>("nav_replay")->isChecked());
        QVERIFY(window.findChild<QPushButton *>("nav_timeline")->isChecked());
        QVERIFY(!window.findChild<QWidget *>("analysisChildren")->isVisible());
        const auto *events = window.findChild<QTableView *>("damageEvents");
        const int count = events->model()->rowCount();
        QVERIFY(count > 0 && !empty->isVisible());
        QVERIFY(!window.findChild<QAction *>("exportTrace")->isVisible());
        CLICK_PAGE("events");
        QVERIFY(events->isVisible() && window.findChild<QAction *>("exportTrace")->isVisible());
        const auto first = events->model()->index(0, 3).data();
        CLICK_PAGE("simulation");
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(60);
        start->click();
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
        CLICK_PAGE("replay");
        CLICK_PAGE("events");
        QCOMPARE(events->model()->rowCount(), count);
        QCOMPARE(events->model()->index(0, 3).data(), first);
        QVERIFY(window.findChild<QLabel *>("traceSummary")->text().contains(QString::number(count)));
        // The embedded report shares the window shortcut. One F5 produces one run.
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        const int previous = history->rowCount();
        QTest::keyClick(window.windowHandle(), Qt::Key_F5);
        QTRY_COMPARE_WITH_TIMEOUT(history->rowCount(), previous + 1, 10000);
        QTRY_VERIFY(start->isEnabled());
        QVERIFY(events->isVisible());
        QCOMPARE(events->model()->rowCount(), count);
    }

    void equipmentReferenceCard()
    {
        // Reference values exercise every visible section; production data never uses this fixture.
        const QJsonObject set{
            { "name",       QStringLiteral("西塞·冷辉")                                                                                                           },
            { "siblings",
             QJsonArray{ QStringLiteral("西塞·冷辉护手"),
                          QStringLiteral("西塞·冷辉腰带"),
                          QStringLiteral("西塞·冷辉履"),
                          QStringLiteral("西塞·冷辉冠"),
                          QStringLiteral("西塞·冷辉衣") }                                                                                                         },
            { "attributes",
             QJsonObject{ { "2", QStringLiteral("装备：施展外功伤害招式，一定几率提高自身外功会心几率4%，会心效果4%，持续6秒。") },
                           { "4", QStringLiteral("<text>text=\"“无我无剑”伤害提高10%\" font=101 </text><text>text=\"“对阵招式”伤害提高5%\" font=101 </text>") } } }
        };
        const auto ATTRIBUTE = [](const QString &label, const char *color, int bonus = 0) {
            return QJsonObject{
                { "label",        label                      },
                { "color",        QString::fromLatin1(color) },
                { "refine_bonus", bonus                      }
            };
        };
        QJsonObject item{
            { "id",                  "7_101482"                                                                                                                                           },
            { "name",                QStringLiteral("孤漠·立雪衣")                                                                                                                        },
            { "type",                QStringLiteral("上衣")                                                                                                                               },
            { "quality",             4                                                                                                                                                    },
            { "max_refine",          6                                                                                                                                                    },
            { "refine_level",        6                                                                                                                                                    },
            { "attributes",
             QJsonArray{ ATTRIBUTE(QStringLiteral("外功防御等级提高1060"), "white"),
                          ATTRIBUTE(QStringLiteral("内功防御等级提高848"), "white"),
                          ATTRIBUTE(QStringLiteral("体质提高14219"), "white", 1066),
                          ATTRIBUTE(QStringLiteral("身法提高1160"), "white", 87),
                          ATTRIBUTE(QStringLiteral("外功攻击提高2635"), "green", 198),
                          ATTRIBUTE(QStringLiteral("外功会心等级提高9695"), "green", 727),
                          ATTRIBUTE(QStringLiteral("无双等级提高7756"), "green", 582) }                                                                                                   },
            { "diamonds",            QJsonArray{ QStringLiteral("外功会心等级提高1317"), QStringLiteral("外功会心效果等级提高1317") }                                                     },
            { "require_level",       130                                                                                                                                                  },
            { "durability",          4800                                                                                                                                                 },
            { "max_durability",      4800                                                                                                                                                 },
            { "enchantments",
             QJsonArray{ QJsonObject{ { "icon_id", 9527 }, { "description", QStringLiteral("无双等级提高624") } },
                          QJsonObject{ { "icon_id", 18272 },
                                       { "description", QStringLiteral("自身受到的疗伤成效降低10%，基础攻击小幅提高（内功攻击提高791点，外功攻击提高710点），不在名剑大会中生效。") } } } },
            { "set",                 set                                                                                                                                                  },
            { "level",               25900                                                                                                                                                },
            { "level_refine_bonus",  1943                                                                                                                                                 },
            { "score",               46620                                                                                                                                                },
            { "score_refine_bonus",  3497                                                                                                                                                 },
            { "score_enchant_bonus", 9180                                                                                                                                                 },
            { "source",              QStringLiteral("套装兑换（兑换牌·纯阳） / 侠行点（侠行·纯阳，侠行·初级套装）")                                                                       }
        };
        QJsonObject equipped;
        for (const auto &slot : { QStringLiteral("帽子"), QStringLiteral("腰带"), QStringLiteral("鞋子") }) {
            equipped.insert(slot,
                            QJsonObject{
                                { "set", set }
            });
        }
        const QString                HTML = desktop::EquipmentDetailCard::Html(item, equipped, QStringLiteral("上衣"));
        desktop::EquipmentDetailCard card;
        card.icon = [](int id) {
            return desktop::GameIcon(id).pixmap(32, 32);
        };
        card.resize(751, 1133);
        card.SetContentHtml(HTML);
        card.show();
        QCoreApplication::processEvents();
        const auto text = card.toPlainText();
        QVERIFY(text.contains(QStringLiteral("精炼等级: 6 / 6")));
        QVERIFY(text.contains(QStringLiteral("身法+1160 (+87)")));
        QVERIFY(text.contains(QStringLiteral("西塞·冷辉(4/5)")));
        QVERIFY(text.contains(QStringLiteral("装备分数 46620 (+3497+9180)")));
        QVERIFY(!text.contains("font=101"));
        QCOMPARE(card.horizontalScrollBar()->maximum(), 0);
        QCOMPARE(card.grab().toImage().pixelColor(700, 600), QColor("#132221"));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(card.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-reference-card.png"));
        }

        // Missing metadata must not turn into invented durability, enchantments or refinement.
        item.remove("refine_level");
        item.remove("durability");
        item.remove("enchantments");
        const QString BASE = desktop::EquipmentDetailCard::Html(item, {}, QStringLiteral("上衣"));
        card.SetContentHtml(BASE);
        QVERIFY(card.toPlainText().contains(QStringLiteral("精炼上限: 6")));
        QVERIFY(card.toPlainText().contains(QStringLiteral("耐久度上限：4800")));
        QVERIFY(card.toPlainText().contains(QStringLiteral("西塞·冷辉(1/5)")));
        QVERIFY(!card.toPlainText().contains(QStringLiteral("无双等级提高624")));
        QVERIFY(BASE.contains("color:#acaeb1'>[4]"));
        card.resize(500, 640);
        QCoreApplication::processEvents();
        QCOMPARE(card.horizontalScrollBar()->maximum(), 0);
        QVERIFY(card.verticalScrollBar()->maximum() > 0);
        item["name"] = QStringLiteral("<img src='https://example.invalid'>测试");
        card.SetContentHtml(desktop::EquipmentDetailCard::Html(item, {}, QStringLiteral("上衣")));
        QVERIFY(card.toPlainText().contains(item.value("name").toString()));
    }

    void macroHelpOpensFromPanel()
    {
        Workbench window;
        window.show();
        const auto *options = window.findChild<SimulationOptions *>();
        auto       *editor  = window.findChild<MacroEditor *>("macroEditor");
        const auto *pages   = window.findChild<QStackedWidget *>("workspacePages");
        auto       *button  = window.findChild<QToolButton *>("openMacroHelp");
        auto       *dialog  = window.findChild<QDialog *>("macroHelpDialog");
        const auto *browser = window.findChild<QTextBrowser *>("macroHelpBrowser");
        const auto *panel   = window.findChild<QGroupBox *>("macroPanel");
        QVERIFY(button && dialog && browser && panel);
        QVERIFY(!window.findChild<QPushButton *>("nav_help"));
        QVERIFY(!window.findChild<QWidget *>("macroHelpPage"));
        QVERIFY(panel->findChild<QWidget *>("macroFooter")->isAncestorOf(button));
        const auto ORIGINAL = editor->toPlainText();
        editor->appendPlainText(QStringLiteral("\n# 帮助窗口不修改宏"));
        editor->SetBreakpoint(2, true);
        const auto SOURCE   = editor->toPlainText();
        const auto snapshot = options->Snapshot();
        auto      *document = editor->document();
        for (const QSize SIZE : { QSize(1206, 860), QSize(1120, 820) }) {
            window.resize(SIZE);
            for (const auto *page : { "simulation", "macro" }) {
                auto *nav = window.findChild<QPushButton *>("nav_simulation");
                auto *focus = window.findChild<QToolButton *>("focusMacro");
                focus->setChecked(QByteArray(page) == "macro");
                QTest::qWait(desktop::motion::SlideMs + 40);
                QVERIFY(button->isVisible() && button->visibleRegion().contains(button->rect()));
                const auto *heading = panel->findChild<QWidget *>("groupHeaderActions");
                QVERIFY(heading->isAncestorOf(focus));
                QVERIFY(heading->isAncestorOf(panel->findChild<QToolButton *>("copyMacro")));
                QVERIFY(heading->isAncestorOf(panel->findChild<QToolButton *>("restoreMacro")));
                QVERIFY(button->mapTo(panel, QPoint()).y() > heading->geometry().bottom());
                QVERIFY(focus->visibleRegion().contains(focus->rect()));
                auto *current_page = pages->currentWidget();
                if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                    QVERIFY(window.grab().save(
                        qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                        QStringLiteral("-macro-help-entry-%1-%2.png").arg(QString::fromLatin1(page)).arg(SIZE.width())));
                }
                QTest::mouseClick(button, Qt::LeftButton);
                QTRY_VERIFY(dialog->isVisible());
                QVERIFY(dialog->isWindow() && !dialog->isModal());
                QVERIFY(browser->toPlainText().contains(QStringLiteral("/cast")));
                QVERIFY(browser->toPlainText().contains(QStringLiteral("/use 寒崖听籁")));
                QVERIFY(!browser->toPlainText().contains(QStringLiteral("使用橙武")));
                QCOMPARE(pages->currentWidget(), current_page);
                QVERIFY(nav->isChecked());
                QCOMPARE(options->Snapshot(), snapshot);
                QCOMPARE(editor->document(), document);
                QCOMPARE(editor->toPlainText(), SOURCE);
                QVERIFY(editor->HasBreakpoint(2));
                QVERIFY(editor->document()->isUndoAvailable());
                QVERIFY(browser->toPlainText().contains(QStringLiteral("太虚剑意")));
                browser->verticalScrollBar()->setValue(qMin(80, browser->verticalScrollBar()->maximum()));
                const auto SCROLL_POSITION = browser->verticalScrollBar()->value();
                dialog->close();
                button->click();
                QTRY_VERIFY(dialog->isVisible());
                QCOMPARE(window.findChildren<QDialog *>("macroHelpDialog").size(), 1);
                QCOMPARE(browser->verticalScrollBar()->value(), SCROLL_POSITION);
                dialog->close();
            }
        }
        editor->undo();
        QCOMPARE(editor->toPlainText(), ORIGINAL);
        editor->redo();
        QCOMPARE(editor->toPlainText(), SOURCE);
        button->click();
        QTRY_VERIFY(dialog->isVisible());
        window.findChild<QComboBox *>("specialization")->setCurrentIndex(1);
        QVERIFY(browser->toPlainText().contains(QStringLiteral("莫问")));
        QVERIFY(browser->toPlainText().contains(desktop::DefaultMacro(desktop::Specialization::MO_WEN).trimmed()));
        QCOMPARE(desktop::theme::AccentColor(dialog), desktop::theme::AccentColor(&window));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(dialog->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-macro-help-window.png"));
        }
        dialog->close();
        window.findChild<QPushButton *>("nav_settings")->click();
        window.findChild<QPushButton *>("nav_about")->click();
        QVERIFY(!button->isVisible());
        QVERIFY(!window.findChild<QToolButton *>("openMacroHelpFromAbout"));
        window.findChild<QPushButton *>("nav_simulation")->click();
        window.findChild<QAction *>("debugStart")->trigger();
        const auto *session = window.findChild<DebugSession *>();
        QTRY_COMPARE(session->GetState(), DebugSession::PAUSED);
        const auto PAUSED_LINE     = editor->GetCurrentDebugLine();
        const auto PAUSED_SOURCE   = editor->toPlainText();
        const auto PAUSED_SNAPSHOT = options->Snapshot();
        button->click();
        QTRY_VERIFY(dialog->isVisible());
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(editor->GetCurrentDebugLine(), PAUSED_LINE);
        QCOMPARE(editor->toPlainText(), PAUSED_SOURCE);
        QCOMPARE(options->Snapshot(), PAUSED_SNAPSHOT);
        QVERIFY(editor->isReadOnly());
        QVERIFY(window.close());
        QVERIFY(!dialog->isVisible());
    }

    void equipmentOverviewAppliesOnlyConfirmedItems()
    {
        Workbench window;
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *school = options->findChild<QComboBox *>("specialization");
        school->setCurrentIndex(school->findData("dj"));
        const auto snapshot = options->Snapshot();
        options->ShowEquipment();
        auto *dialog = options->findChild<QDialog *>("equipmentDialog");
        auto *panel = dialog->findChild<EquipmentPanel *>();
        auto *catalog = panel->findChild<QListWidget *>("equipmentChoices");
        auto *preview = panel->findChild<QTextBrowser *>("equipmentCandidateDetails");
        auto *search = panel->findChild<QLineEdit *>("equipmentSearch");
        auto *quality = panel->findChild<QComboBox *>("equipmentLevel");
        auto *clear = panel->findChild<QPushButton *>("clearEquipment");
        auto *reset = panel->findChild<QToolButton *>("resetEquipmentFilters");
        auto *tag = panel->findChild<QPushButton *>("equipmentFilter/破防");
        auto *effects = dialog->findChild<QListWidget *>("activeEquipmentEffects");
        auto *side = dialog->findChild<QWidget *>("equipmentSimulation");
        QVERIFY(panel && catalog && preview && search && quality && clear && reset && tag && effects && side);
        dialog->resize(1190, 724);
        dialog->activateWindow();
        QTRY_VERIFY(dialog->isActiveWindow());
        QTRY_VERIFY(catalog->isVisible() && preview->isVisible() && side->isVisible());
        QCOMPARE(panel->findChild<QLabel *>("equipmentSchool")->text(), QStringLiteral("毒经"));
        const auto slot = [&](int i) { return panel->findChild<QToolButton *>("equipmentSlot" + QString::number(i)); };
        for (int i = 0; i < 12; ++i) {
            QVERIFY(slot(i)->visibleRegion().contains(slot(i)->rect()));
            QCOMPARE(slot(i)->x(), slot(0)->x());
        }
        QVERIFY(slot(0)->isChecked());
        QVERIFY(slot(11)->text().contains("暗器"));
        QVERIFY(catalog->count() > 1 && !clear->isEnabled());
        const auto initial = catalog->count();
        search->setText("无观冠");
        quality->setCurrentIndex(quality->findData(1280));
        tag->click();
        QVERIFY(catalog->count() > 0 && catalog->count() < initial);
        QVERIFY(preview->toPlainText().contains("破防"));
        QCOMPARE(options->Snapshot(), snapshot);
        QSignalSpy changes(panel, &EquipmentPanel::LoadoutChanged);
        QTest::mouseClick(catalog->viewport(), Qt::LeftButton, {}, catalog->visualItemRect(catalog->item(0)).center());
        QCOMPARE(changes.size(), 1);
        QVERIFY(clear->isEnabled());
        QVERIFY(slot(0)->accessibleName().contains("无观冠"));
        QCOMPARE(panel->Loadout()["items"].toObject()["帽子"].toObject()["level"].toInt(), 1280);
        const auto oneItem = options->Snapshot();
        QVERIFY(oneItem != snapshot);
        QVERIFY(oneItem["loadout"].toObject()["manual"].isObject());
        search->setText("不存在的装备");
        QCOMPARE(catalog->count(), 0);
        QVERIFY(!catalog->isVisible());
        reset->click();
        QCOMPARE(catalog->count(), initial);
        QCOMPARE(options->Snapshot(), oneItem);
        QVERIFY(!tag->isChecked() && quality->currentIndex() == 0);
        for (int i : {1, 8, 9, 11, 10}) {
            slot(i)->click();
            QVERIFY(catalog->isVisible() && catalog->count() > 0);
            catalog->setFocus();
            QTest::keyClick(catalog, Qt::Key_Return);
            QVERIFY(clear->isEnabled());
        }
        QCOMPARE(panel->Loadout()["items"].toObject().size(), 6);
        slot(0)->click();
        QTest::qWait(180);
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT"))
            QVERIFY(dialog->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-dj-gear.png"));
        QCOMPARE(preview->horizontalScrollBar()->maximum(), 0);
        const auto sixItems = options->Snapshot();
        QCOMPARE(sixItems["loadout"].toObject()["items"].toObject().size(), 6);
        QVERIFY(options->Config().attributes.weapon > 0);
        school->setCurrentIndex(school->findData("mw"));
        QVERIFY(panel->Loadout()["items"].toObject().isEmpty());
        school->setCurrentIndex(school->findData("dj"));
        QCOMPARE(panel->Loadout()["items"].toObject().size(), 6);
        QCOMPARE(options->Snapshot(), sixItems);
        clear->click();
        QVERIFY(!panel->Loadout()["items"].toObject().contains("帽子"));
        QVERIFY(!clear->isEnabled());
        QCOMPARE(options->Snapshot()["loadout"].toObject()["items"].toObject().size(), 5);
        QVERIFY(options->Snapshot() != sixItems);
        dialog->close();
    }

    void equipmentArtAndEnhancementValues()
    {
        const desktop::IconAtlas atlas(":/desktop/equipment50_icons");
        QFile gear(":/desktop/equipment50.z");
        QVERIFY(gear.open(QIODevice::ReadOnly));
        const auto catalog = QJsonDocument::fromJson(qUncompress(gear.readAll())).array();
        QVERIFY(!catalog.isEmpty());
        for (const auto &entry : catalog) {
            const auto id = QString::number(entry.toObject()["icon_id"].toInt());
            QVERIFY2(!atlas.Lookup(id).isNull(), qPrintable(id));
        }
        constexpr int expected[] = {0, 2, 5, 8, 11, 14, 17, 26, 38};
        for (int level = 0; level <= desktop::equipment::MaxStoneLevel; ++level) {
            QVERIFY(!QPixmap(desktop::equipment::StoneIcon(level)).isNull());
            QCOMPARE(desktop::equipment::StoneBonus(304, level), expected[level]);
        }
        QCOMPARE(desktop::equipment::RefineBonus(1160, 6), 87);
        QCOMPARE(desktop::equipment::RefineBonus(100, 6), 8);
        QCOMPARE(desktop::equipment::RefineBonus(1280, 8), 159);
        QCOMPARE(desktop::equipment::SocketLabel("阴性内功攻击增加304", 7), QStringLiteral("7级 · 阴性内功攻击增加26"));
    }

    void equipmentEventCoverage()
    {
        QFile file(":/desktop/equipment50.z");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto catalog = QJsonDocument::fromJson(qUncompress(file.readAll())).array();
        QSet<QString> events, legendary;
        int pendants = 0;
        for (const auto &entry : catalog) {
            const auto item = entry.toObject();
            const auto skill = desktop::equipment::ActiveSkill(item);
            for (const auto &a : item.value("attributes").toArray()) {
                const auto event = a.toObject().value("event").toString();
                if (event.isEmpty()) continue; // Treasure-hunting bonuses have no combat event.
                events.insert(event);
                const auto name = desktop::equipment::ItemEffect(item, event);
                QVERIFY2(!name.isEmpty(), qPrintable(event));
                for (const auto &book : rt::season50::Books()) {
                    QVERIFY2(std::ranges::contains(book.equipment, name.toStdString()), qPrintable(name));
                }
            }
            if (skill.isEmpty()) continue;
            if (skill == "风·灭虚") {
                ++pendants;
                QCOMPARE(item.value("type").toString(), QStringLiteral("腰坠"));
                continue;
            }
            const auto tier = QStringLiteral("橙武·%1品").arg(item.value("level").toInt());
            const auto found = std::ranges::find_if(rt::season50::Books(), [&](const auto &book) {
                return desktop::Text(book.ItemForEquipment(tier.toStdString())) == skill;
            });
            QVERIFY2(found != rt::season50::Books().end(), qPrintable(skill));
            QCOMPARE(item["school"].toString(), desktop::Text(found->info.faction));
            const auto spec = desktop::SchoolFromId(desktop::Text(found->code));
            const auto panel = desktop::equipment::CalculatePanel(spec, {{"武器", item}});
            QVERIFY(panel.effects.contains(tier));
            legendary.insert(skill + tier);
        }
        QCOMPARE(events.size(), 34);
        QCOMPARE(legendary.size(), static_cast<qsizetype>(rt::season50::Books().size() * std::size(rt::season50::LegendaryWeapons)));
        QCOMPARE(pendants, 8);
    }

    void equipmentRefinementAndSockets()
    {
        Workbench window;
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *school = options->findChild<QComboBox *>("specialization");
        school->setCurrentIndex(school->findData("dj"));
        const auto snapshot = options->Snapshot();
        options->ShowEquipment();
        auto *dialog = options->findChild<QDialog *>("equipmentDialog");
        auto *panel = dialog->findChild<EquipmentPanel *>();
        auto *catalog = panel->findChild<QListWidget *>("equipmentChoices");
        auto *preview = panel->findChild<QTextBrowser *>("equipmentCandidateDetails");
        auto *details = panel->findChild<QTextBrowser *>("equipmentDetails");
        auto *filter = panel->findChild<QLineEdit *>("equipmentSearch");
        auto *summary = panel->findChild<QToolButton *>("equipmentEffectsToggle");
        const auto slot = [&](int i) { return panel->findChild<QToolButton *>("equipmentSlot" + QString::number(i)); };
        const auto equipped = [&](const QString &part) { return panel->Loadout()["items"].toObject()[part].toObject(); };
        dialog->resize(1190, 724);
        dialog->activateWindow();
        QTRY_VERIFY(dialog->isActiveWindow());
        for (int i = 0; i < 12; ++i) QVERIFY(!slot(i)->icon().pixmap(32).isNull());
        QCOMPARE(slot(8)->icon().pixmap(32).toImage(), slot(9)->icon().pixmap(32).toImage());
        QVERIFY(slot(10)->icon().pixmap(32).toImage() != slot(11)->icon().pixmap(32).toImage());

        const auto linkPoint = [](QTextBrowser *card, const QString &link) {
            // Hit the first fragment (including the actual socket icon), not a synthetic signal.
            for (auto block = card->document()->begin(); block.isValid(); block = block.next()) {
                for (auto it = block.begin(); !it.atEnd(); ++it) {
                    auto fragment = it.fragment();
                    if (fragment.charFormat().anchorHref() != link) continue;
                    if (link.startsWith("socket:") && !fragment.charFormat().isImageFormat()) return QPoint();
                    QTextCursor cursor(card->document());
                    cursor.setPosition(fragment.position());
                    return card->cursorRect(cursor).center() + QPoint(5, 0);
                }
            }
            return QPoint();
        };
        const auto click = [&](QTextBrowser *card, const QString &link) {
            const auto point = linkPoint(card, link);
            if (point.isNull() || !card->viewport()->rect().contains(point) || card->anchorAt(point) != link) return false;
            QTest::mouseClick(card->viewport(), Qt::LeftButton, {}, point);
            return true;
        };
        const auto choose = [](QMenu *menu, int level) {
            for (auto *action : menu->actions()) {
                if (action->data().isValid() && action->data().toInt() == level && action->isEnabled()) {
                    QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(action).center());
                    return true;
                }
            }
            return false;
        };
        const auto save = [](QWidget *widget, const QString &suffix) {
            return !qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT") ||
                   widget->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-" + suffix + ".png");
        };
        QSignalSpy changes(panel, &EquipmentPanel::LoadoutChanged);
        slot(5)->click();
        filter->setText("无观鞋·内·荒");
        for (int i = 0; i < catalog->count(); ++i) {
            if (catalog->item(i)->data(Qt::UserRole).toJsonObject()["id"] == "armors_114859") catalog->setCurrentRow(i);
        }
        QTRY_VERIFY(preview->toPlainText().contains("内功攻击提高470"));
        QVERIFY(!preview->toPlainText().contains("304"));
        QCOMPARE(changes.size(), 0);
        QCOMPARE(options->Snapshot(), snapshot);
        QVERIFY(save(dialog, "empty"));
        emit catalog->itemClicked(catalog->currentItem());
        const auto noRefine = options->ActiveConfig();
        QCOMPARE(noRefine.attributes.attack_base, 473);
        QCOMPARE(noRefine.attributes.overcome, 471);
        QCOMPARE(noRefine.attributes.strain, 601);
        QCOMPARE(noRefine.gear_score.value(), 1613);
        QCOMPARE(changes.size(), 1);
        changes.clear();
        QVERIFY(click(preview, "refine:6"));
        QCOMPARE(changes.size(), 1);
        const auto refined = options->Config();
        QCOMPARE(refined.gear_score.value(), 1613 + 121);
        QCOMPARE(refined.attributes.attack_base, 508);
        QCOMPARE(refined.attributes.attack_by_class, 13);
        QCOMPARE(refined.attributes.overcome, 506);
        QCOMPARE(refined.attributes.strain, 646);
        QCOMPARE(equipped("鞋子")["id"].toString(), QStringLiteral("armors_114859"));
        QCOMPARE(equipped("鞋子")["refine_level"].toInt(), 6);
        QVERIFY(preview->toPlainText().contains("内功攻击提高470 (+35)"));
        QVERIFY(preview->toPlainText().contains("无双等级提高601 (+45)"));
        QVERIFY(preview->toPlainText().contains("品质等级 1280 (+96)"));
        QVERIFY(!preview->toPlainText().contains("防御等级提高21 (+"));
        QVERIFY(click(preview, "refine:6"));
        QCOMPARE(changes.size(), 1);
        auto *menu = preview->findChild<QMenu *>("equipmentStoneMenu");
        QVERIFY(click(preview, "socket:0"));
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(save(menu, "stones"));
        QTest::keyClick(menu, Qt::Key_Escape);
        QTRY_VERIFY(!menu->isVisible());
        QCOMPARE(changes.size(), 1);
        QVERIFY(click(preview, "socket:0"));
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(choose(menu, 6));
        QTRY_COMPARE(changes.size(), 2);
        QVERIFY(click(preview, "socket:1"));
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(choose(menu, 8));
        QTRY_COMPARE(changes.size(), 3);
        QCOMPARE(equipped("鞋子")["stone_levels"].toArray(), (QJsonArray{6, 8}));
        QVERIFY(preview->toPlainText().contains("内功破防等级提高17"));
        QVERIFY(preview->toPlainText().contains("内功攻击提高38"));
        QVERIFY(summary->text().contains("2/2"));
        QCOMPARE(preview->horizontalScrollBar()->maximum(), 0);
        const auto gemmed = options->ActiveConfig();
        QCOMPARE(gemmed.gear_score.value(), 1613 + 121 + 52);
        QCOMPARE(gemmed.attributes.attack_base, 546);
        QCOMPARE(gemmed.attributes.overcome, 523);
        QCOMPARE(gemmed.attributes.crit, 4);
        QCOMPARE(gemmed.attributes.attack_by_class, 13);
        QCOMPARE(gemmed.base_major.value(), 18);
        QCOMPARE(window.findChild<QLabel *>("gameAttributeValue_attack")->property("displayValue").toString(), QStringLiteral("559"));
        const auto fullyEquipped = options->Snapshot();
        // The desktop worker enters the engine through its serialized batch API. Compare
        // it against a separately imported panel and a direct runtime fight with the same seed.
        const auto macro = desktop::DefaultMacro(options->Specialization());
        const auto compiled = rt::MacroCompiler::Compile(macro.toStdString(), desktop::MacroOptions(options->Specialization()));
        QVERIFY(compiled.second.empty());
        const rt::BatchOptions batch{64, 42, 4800, 2, 4800 * 16, 4800 * 40};
        BatchWorker worker(compiled.first.program, batch, gemmed);
        QSignalSpy ready(&worker, &BatchWorker::StatisticsReady);
        worker.start();
        QVERIFY(worker.wait(10000));
        QTRY_COMPARE(ready.size(), 1);
        const auto actual = qvariant_cast<SimulationResult>(ready.front().front()).stats;
        const auto basic = rt::RunBatch(compiled.first.program, batch, desktop::MakeRules(noRefine));
        const auto noStones = rt::RunBatch(compiled.first.program, batch, desktop::MakeRules(refined));
        QVERIFY(noStones.mean_damage > basic.mean_damage);
        QVERIFY(actual.mean_damage > noStones.mean_damage);
        SimulationOptions manual;
        manual.findChild<QComboBox *>("specialization")->setCurrentIndex(school->findData("dj"));
        const QJsonObject imported{
            {"PoisonAttackPowerBase", 546}, {"PoisonCriticalStrike", 4}, {"PoisonCriticalDamagePower", 0},
            {"PoisonOvercome", 523}, {"Strain", 646}, {"Haste", 0}, {"Spirit", 18},
            {"MeleeWeaponDamage", 0}, {"MeleeWeaponDamageRand", 0}
        };
        QString importError;
        QVERIFY2(manual.ImportAttributes(imported, importError), qPrintable(importError));
        const auto expected = rt::RunBatch(compiled.first.program, batch, desktop::MakeRules(manual.Config()));
        QCOMPARE(actual.checksum, expected.checksum);
        QCOMPARE(actual.mean_damage, expected.mean_damage);
        qInfo() << "Seed 42, 64 fights: base, refined, socketed, imported, checksum"
                << basic.mean_damage << noStones.mean_damage << actual.mean_damage << expected.mean_damage << actual.checksum;
        QVERIFY(save(dialog, "enhanced"));
        QVERIFY(click(preview, "enchant:0"));
        auto *enchantMenu = preview->findChild<QMenu *>("equipmentEnchantMenu");
        QTRY_VERIFY(enchantMenu && enchantMenu->isVisible());
        auto *heroic = enchantMenu->actions().at(1);
        QCOMPARE(heroic->text(), QStringLiteral("刃凌·英雄"));
        QTest::mouseClick(enchantMenu, Qt::LeftButton, {}, enchantMenu->actionGeometry(heroic).center());
        QVERIFY(std::ranges::contains(options->Config().equipment, std::string_view("刃凌·英雄")));
        QVERIFY(rt::season50::Prepare(options->Config())->shoe_proc != rt::INVALID_SLOT);
        const auto enchanted = options->Snapshot();
        QString enchantError;
        QVERIFY2(options->RestoreSnapshot(fullyEquipped, enchantError), qPrintable(enchantError));
        QVERIFY(options->Config().equipment.empty());
        QVERIFY2(options->RestoreSnapshot(enchanted, enchantError), qPrintable(enchantError));
        QVERIFY(std::ranges::contains(options->Config().equipment, std::string_view("刃凌·英雄")));
        Unequip(panel, 5);
        QVERIFY(options->Config().equipment.empty());
        QVERIFY2(options->RestoreSnapshot(fullyEquipped, enchantError), qPrintable(enchantError));
        changes.clear();
        auto *source = dialog->findChild<QPushButton *>("equipmentSource");
        auto *attack = options->findChild<QSpinBox *>("attackBase");
        QVERIFY(attack->isReadOnly());
        source->click();
        QVERIFY(!options->Config().gear_score.has_value());
        QCOMPARE(options->Snapshot()["values"], snapshot["values"]);
        QVERIFY(!attack->isReadOnly());
        source->click();
        QCOMPARE(options->Snapshot(), fullyEquipped);
        QCOMPARE(options->Config().attributes.attack_base, 546);

        filter->clear();
        QCOMPARE(catalog->currentItem()->data(Qt::UserRole).toJsonObject()["id"], equipped("鞋子")["id"]);
        QTest::mouseClick(catalog->viewport(), Qt::LeftButton, {}, catalog->visualItemRect(catalog->currentItem()).center());
        QCOMPARE(changes.size(), 0);
        catalog->setCurrentRow(catalog->currentRow() == 0 ? 1 : 0);
        panel->findChild<QToolButton *>("viewEquipmentDetails")->click();
        QTRY_VERIFY(details->isVisible());
        QVERIFY(details->toPlainText().contains("内功破防等级提高17"));
        QVERIFY(save(details, "details"));
        QVERIFY(click(details, "socket:0"));
        auto *detailMenu = details->findChild<QMenu *>("equipmentStoneMenu");
        QTRY_VERIFY(detailMenu->isVisible());
        QVERIFY(choose(detailMenu, 0));
        QTRY_COMPARE(changes.size(), 1);
        QVERIFY(details->isVisible());
        QCOMPARE(equipped("鞋子")["stone_levels"].toArray(), (QJsonArray{0, 8}));
        QCOMPARE(options->Config().attributes.overcome, 506);
        QVERIFY(click(details, "refine:2"));
        QVERIFY(details->toPlainText().contains("内功攻击提高470 (+6)"));
        QVERIFY(click(details, "refine:0"));
        QVERIFY(!details->toPlainText().contains("内功攻击提高470 (+"));
        QCOMPARE(equipped("鞋子")["refine_level"].toInt(), 0);
        QCOMPARE(options->Config().attributes.attack_base, 511);
        QCOMPARE(options->Config().attributes.overcome, 471);
        QCOMPARE(equipped("鞋子")["id"].toString(), QStringLiteral("armors_114859"));
        QTest::keyClick(details, Qt::Key_Escape);
        QTRY_VERIFY(!details->isVisible());

        slot(7)->click();
        filter->setText("枯松绝壁");
        QVERIFY(click(preview, "refine:8"));
        QCOMPARE(equipped("腰坠")["refine_level"].toInt(), 8);
        dialog->resize(960, 560);
        QCoreApplication::processEvents();
        QCOMPARE(preview->horizontalScrollBar()->maximum(), 0);
        QCOMPARE(linkPoint(preview, "refine:1").y(), linkPoint(preview, "refine:8").y());
        QVERIFY(click(preview, "refine:8"));
        QVERIFY(save(dialog, "narrow"));
        dialog->resize(1190, 724);
        QCoreApplication::processEvents();
        filter->clear();
        for (int i = 0; i < catalog->count(); ++i) {
            if (catalog->item(i)->data(Qt::UserRole).toJsonObject()["max_refine"].toInt() == 6) {
                catalog->setCurrentRow(i);
                break;
            }
        }
        QTest::mouseClick(catalog->viewport(), Qt::LeftButton, {}, catalog->visualItemRect(catalog->currentItem()).center());
        QCOMPARE(catalog->currentItem()->data(Qt::UserRole).toJsonObject()["max_refine"].toInt(), 6);
        QCOMPARE(equipped("腰坠")["refine_level"].toInt(), 6);
        slot(8)->click();
        QVERIFY(click(preview, "refine:3"));
        QVERIFY(!click(preview, "socket:0"));
        slot(9)->click();
        QVERIFY(click(preview, "refine:5"));
        QCOMPARE(equipped("戒指1")["refine_level"].toInt(), 3);
        QCOMPARE(equipped("戒指2")["refine_level"].toInt(), 5);
        slot(10)->click();
        QVERIFY(click(preview, "socket:2"));
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(choose(menu, 7));
        QCOMPARE(equipped("武器")["stone_levels"].toArray(), (QJsonArray{0, 0, 7}));
        const auto current = options->Snapshot();
        school->setCurrentIndex(school->findData("mw"));
        QVERIFY(panel->Loadout()["items"].toObject().isEmpty());
        school->setCurrentIndex(school->findData("dj"));
        QCOMPARE(equipped("鞋子")["stone_levels"].toArray(), (QJsonArray{0, 8}));
        QCOMPARE(equipped("武器")["stone_levels"].toArray(), (QJsonArray{0, 0, 7}));
        QCOMPARE(options->Snapshot(), current);
        QString error;
        QVERIFY2(options->RestoreSnapshot(fullyEquipped, error), qPrintable(error));
        QCOMPARE(options->Snapshot(), fullyEquipped);
        QVERIFY2(options->ImportAttributes(imported, error), qPrintable(error));
        QVERIFY(!attack->isReadOnly());
        QCOMPARE(options->Config().attributes.attack_base, 546);
        source->click();
        QCOMPARE(options->Config().attributes.attack_base, 546);
        QVERIFY2(options->RestoreSnapshot(fullyEquipped, error), qPrintable(error));
        QCOMPARE(equipped("鞋子")["stone_levels"].toArray(), (QJsonArray{6, 8}));
        slot(5)->click();
        panel->findChild<QPushButton *>("clearEquipment")->click();
        QCOMPARE(options->Snapshot(), snapshot);
        dialog->close();
    }

    void equipmentProfilesAndSetBonuses()
    {
        SimulationOptions options;
        auto *school = options.findChild<QComboBox *>("specialization");
        school->setCurrentIndex(school->findData("dj"));
        options.ShowEquipment();
        auto *panel = options.findChild<EquipmentPanel *>();
        auto *source = options.findChild<QPushButton *>("equipmentSource");
        auto *attack = options.findChild<QSpinBox *>("attackBase");
        attack->setValue(13579);
        const auto original = options.Snapshot();
        QVERIFY(Wear(panel, 3, "armors_112216"));
        QCOMPARE(options.Config().attributes.crit_power, 0);
        // 元元 and 苍黎 share a set ID. The two-piece bonus applies exactly once.
        QVERIFY(Wear(panel, 5, "armors_112042"));
        const auto two = options.Config();
        QCOMPARE(two.base_major.value(), 18 + 219 + 190);
        QCOMPARE(two.attributes.crit, 302 + 381 + 427 / 4);
        QCOMPARE(two.attributes.crit_power, 140);
        QCOMPARE(two.attributes.overcome, 262 + 1 + 427 * 20 / 1024);
        QVERIFY(Wear(panel, 0, "armors_112312"));
        QVERIFY(Wear(panel, 1, "armors_112344"));
        QVERIFY(std::ranges::contains(options.Config().equipment, rt::season50::ClassSet));
        QVERIFY(!options.findChild<QCheckBox *>("equipment/dj/门派四件套"));
        QVERIFY(Wear(panel, 10, "weapons_46717"));
        QVERIFY(std::ranges::contains(options.Config().equipment, rt::season50::ClassSet));
        QVERIFY(std::ranges::contains(options.Config().equipment, rt::season50::WaterWeapon));
        QVERIFY(Wear(panel, 10, "weapons_48503"));
        QVERIFY(!std::ranges::contains(options.Config().equipment, rt::season50::WaterWeapon));
        QCOMPARE(options.Config().attributes.weapon, 64 + 43 / 2);
        auto *raid = options.findChild<QCheckBox *>("raidFull");
        raid->setChecked(true);
        const auto fullRaid = options.Config();
        QVERIFY(fullRaid.gear_score.has_value());
        const auto prepared = rt::season50::Prepare(fullRaid);
        QCOMPARE(prepared->config.gear_score.value(), *fullRaid.gear_score);
        QCOMPARE(prepared->raid_pollen_damage, 1800);
        raid->setChecked(false);
        const auto saved = options.Snapshot();
        QString error;
        QTemporaryDir dir;
        const auto path = dir.filePath("equipment.json");
        QVERIFY2(options.ExportConfiguration(path, error), qPrintable(error));
        Unequip(panel, 1);
        QVERIFY(!std::ranges::contains(options.Config().equipment, rt::season50::ClassSet));
        QVERIFY(Wear(panel, 1, "armors_112344"));
        source->click();
        QCOMPARE(options.Snapshot()["values"], original["values"]);
        QCOMPARE(attack->value(), 13579);
        QVERIFY2(options.ImportConfiguration(path, error), qPrintable(error));
        QCOMPARE(options.Snapshot(), saved);
        QVERIFY(attack->isReadOnly());
        options.SaveSettings();
        SimulationOptions reopened;
        QCOMPARE(reopened.Snapshot(), saved);
        reopened.ShowEquipment();
        QCOMPARE(reopened.findChild<EquipmentPanel *>()->Loadout(), panel->Loadout());
        reopened.findChild<QPushButton *>("equipmentSource")->click();
        QCOMPARE(reopened.Snapshot()["values"], original["values"]);
        // Invalid IDs, upgrades and injected panel values are rejected before touching the live state.
        for (int invalid = 0; invalid < 5; ++invalid) {
            auto bad = saved;
            auto state = bad["loadout"].toObject();
            auto items = state["items"].toObject();
            auto shoes = items["鞋子"].toObject();
            if (invalid == 0) shoes["id"] = "armors_112216";
            if (invalid == 1) shoes["stone_levels"] = QJsonArray{0, 9};
            if (invalid == 2) shoes["refine_level"] = 7;
            if (invalid == 3) shoes["attributes"] = QJsonArray{};
            if (invalid == 4) {
                auto values = bad["values"].toObject();
                values["attackBase"] = 999999;
                bad["values"] = values;
            }
            items["鞋子"] = shoes;
            state["items"] = items;
            bad["loadout"] = state;
            QVERIFY(!options.RestoreSnapshot(bad, error));
            QCOMPARE(options.Snapshot(), saved);
        }
        auto legacy = original;
        legacy.remove("loadout");
        legacy["version"] = 9;
        QVERIFY2(options.RestoreSnapshot(legacy, error), qPrintable(error));
        QCOMPARE(options.Snapshot(), original);
        QVERIFY(panel->Loadout()["items"].toObject().isEmpty());
    }

    void equipmentAllSchoolWeapons()
    {
        SimulationOptions options;
        auto *school = options.findChild<QComboBox *>("specialization");
        options.ShowEquipment();
        auto *panel = options.findChild<EquipmentPanel *>();
        auto *list = panel->findChild<QListWidget *>("equipmentChoices");
        for (int i = 0; i < school->count(); ++i) {
            school->setCurrentIndex(i);
            const auto original = options.Snapshot();
            panel->findChild<QToolButton *>("equipmentSlot10")->click();
            QVERIFY2(list->currentItem(), qPrintable(school->currentText()));
            emit list->itemClicked(list->currentItem());
            const auto cfg = options.Config();
            QVERIFY2(cfg.attributes.attack_base > 0 && cfg.base_major.value() > 18, qPrintable(school->currentText()));
            QCOMPARE(cfg.attributes.attack_by_class, *cfg.base_major * cfg.book->info.attack_from_major / 1024);
            if (cfg.book->raid.family == "天罗诡道") {
                QCOMPARE(cfg.attributes.crit, 668 + 18 / 4 + 399 * 225 / 1024);
                QCOMPARE(cfg.attributes.attack_base, 1159 + 399 * 195 / 1000);
            }
            QVERIFY(rt::season50::Prepare(cfg).get());
            panel->findChild<QPushButton *>("clearEquipment")->click();
            QCOMPARE(options.Snapshot(), original);
        }
    }

    void equipmentPreviewPreservesPausedSimulation()
    {
        Workbench window;
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *school  = options->findChild<QComboBox *>("specialization");
        school->setCurrentIndex(school->findData("mw"));
        window.findChild<QAction *>("debugStart")->trigger();
        auto *session = window.findChild<DebugSession *>();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        auto before = options->Snapshot();
        options->ShowEquipment();
        auto *dlg   = options->findChild<QDialog *>("equipmentDialog");
        auto *panel = dlg->findChild<EquipmentPanel *>();
        QTRY_VERIFY(panel && panel->isVisible());
        QVERIFY(dlg->findChild<QListWidget *>("activeEquipmentEffects"));
        panel->findChild<QToolButton *>("equipmentSlot0")->click();
        auto *items = panel->findChild<QListWidget *>("equipmentChoices");
        QVERIFY(items && items->count() > 0);
        QTest::mouseClick(items->viewport(), Qt::LeftButton, {}, items->visualItemRect(items->item(0)).center());
        QVERIFY(panel->Loadout()["items"].toObject().isEmpty());
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        dlg->close();
        QCOMPARE(options->Snapshot(), before);
        window.findChild<QAction *>("debugStop")->trigger();
        school->setCurrentIndex(school->findData("gfj"));
        options->ShowEquipment();
        QCOMPARE(panel->findChild<QLabel *>("equipmentSchool")->text(), QStringLiteral("孤锋诀"));
        QVERIFY(options->Config().equipment.empty());
        dlg->close();
    }

    void optionalFightHotspots_data()
    {
        QTest::addColumn<bool>("mo_wen");
        QTest::addColumn<bool>("trace");
        QTest::addColumn<bool>("gains");
        QTest::newRow("tai-xu-batch") << false << false << false;
        QTest::newRow("mo-wen-batch") << true << false << false;
        QTest::newRow("tai-xu-trace") << false << true << false;
        QTest::newRow("mo-wen-gains") << true << false << true;
    }

    void optionalFightHotspots()
    {
        QFETCH(bool, mo_wen);
        QFETCH(bool, trace);
        QFETCH(bool, gains);
        const desktop::Config CONFIG = JX3DPS::engine::Scenario(mo_wen ? "mw" : "tx");
        const auto SPEC     = desktop::ClassOf(CONFIG);
        const auto SOURCE   = desktop::DefaultMacro(SPEC);
        const auto COMPILED = rt::MacroCompiler::Compile(SOURCE.toStdString(), desktop::MacroOptions(SPEC));
        QVERIFY(COMPILED.second.empty());
        const rt::BatchOptions OPTIONS{ trace ? 1u : 512u, 42, 4800, 2, 4800 * 16, 4800 * 40 };
        SimulationResult       plain;
        ResultsPanel           panel;
        const auto            *tabs = panel.findChild<QTabWidget *>("resultTabs");
        const int              TAB  = tabs->count() - 1;
        for (const bool ENABLED : { false, true }) {
            BatchWorker worker(COMPILED.first.program, OPTIONS, CONFIG, nullptr, trace, gains, desktop::GainComparisonMode::SAME_VALUE, ENABLED);
            QSignalSpy ready(&worker, &BatchWorker::StatisticsReady);
            worker.start();
            QVERIFY(worker.wait(20000));
            QTRY_COMPARE(ready.size(), 1);
            const auto result = qvariant_cast<SimulationResult>(ready.front().front());
            QVERIFY(result.Complete());
            QCOMPARE(result.hotspots.has_value(), ENABLED);
            panel.AddResult(result, SOURCE, {});
            QVERIFY(tabs->isTabVisible(TAB));
            QCOMPARE(panel.findChild<QLabel *>("hotspotSummary")->text().contains("当前记录没有性能数据"), !ENABLED);
            if (!ENABLED) {
                plain = result;
                continue;
            }
            QCOMPARE(result.stats.checksum, plain.stats.checksum);
            QCOMPARE(result.skills.size(), plain.skills.size());
            for (int i = 0; i < result.gains.size(); ++i) {
                QCOMPARE(result.gains[i].stats.checksum, plain.gains[i].stats.checksum);
            }
            QCOMPARE(result.hotspots->fights,
                     OPTIONS.iterations * (gains ? rt::GainSimulationStages(CONFIG) : 1));
            QCOMPARE(result.hotspots->workers.size(), trace ? 1 : 2);
            quint64 worker_points = 0;
            quint64 worker_fights = 0;
            for (const auto &w : result.hotspots->workers) {
                QVERIFY(w.fights > 0);
                worker_points += w.samplePoints;
                worker_fights += w.fights;
            }
            QCOMPARE(worker_fights, result.hotspots->fights);
            QCOMPARE(worker_points, result.hotspots->samplePoints);
            QVERIFY(result.hotspots->workerMs > 0);
            const auto &calls = result.hotspots->calls;
            QVERIFY(!calls.isEmpty());
            QCOMPARE(calls.front().inclusive, result.hotspots->samplePoints);
            QVector<quint64> accounted(calls.size());
            for (int i = 0; i < calls.size(); ++i) {
                const auto &call  = calls[i];
                accounted[i]     += call.self;
                if (i != 0) {
                    QVERIFY(std::cmp_less(call.parent, i));
                    accounted[call.parent] += call.inclusive;
                }
            }
            for (int i = 0; i < calls.size(); ++i) {
                QCOMPARE(calls[i].inclusive, accounted[i]);
            }
            double estimate = 0;
            for (const double STAGE : result.hotspots->phaseUs) {
                estimate += STAGE;
            }
            if (result.hotspots->samplePoints != 0u) {
                QVERIFY(qAbs(estimate - result.hotspots->workerMs * 1000 / result.hotspots->fights) < 1e-6);
            }
            QCOMPARE(tabs->currentIndex(), TAB);
            QCOMPARE(panel.findChild<QTableWidget *>("fightHotspotTable")->rowCount(), 10);
            panel.findChild<QTableWidget *>("resultHistory")->selectRow(0);
            QVERIFY(panel.findChild<QLabel *>("hotspotSummary")->text().contains("当前记录没有性能数据"));
        }
    }

    void moWenDesktopParity()
    {
        const auto SOURCE = desktop::DefaultMacro(desktop::Specialization::MO_WEN);
        const auto BYTES  = SOURCE.toUtf8();
        const auto COMPILED =
            rt::MacroCompiler::Compile(std::string_view(BYTES.constData(), BYTES.size()), desktop::MacroOptions(desktop::Specialization::MO_WEN));
        QVERIFY(COMPILED.second.empty());
        auto config = JX3DPS::engine::Scenario("mw");
        const rt::BatchOptions OPTIONS{ 1, 913, 16 * 45, 1, (16 * 45 * 16) + 64, (16 * 45 * 40) + 128 };
        BatchWorker            worker(COMPILED.first.program, OPTIONS, config, nullptr, true);
        QSignalSpy             trace(&worker, &BatchWorker::TraceReady);
        QSignalSpy             buffs(&worker, &BatchWorker::BuffTraceReady);
        QSignalSpy             history_signal(&worker, &BatchWorker::HistoryReady);
        QSignalSpy             stats(&worker, &BatchWorker::StatisticsReady);
        QSignalSpy             failure(&worker, &BatchWorker::Failed);
        worker.start();
        QVERIFY(worker.wait(10000));
        QTRY_COMPARE(stats.count(), 1);
        QCOMPARE(failure.count(), 0);
        DebugSimulator debugger;
        debugger.SetOptions(config, OPTIONS.duration, OPTIONS.seed);
        QString error;
        QVERIFY2(debugger.Initialize(SOURCE, error), qPrintable(error));
        QVERIFY(debugger.GetPlayerState().details.join('\n').contains(QStringLiteral("曲风")));
        QVERIFY(debugger.SetBreakpoint(3));
        debugger.Continue();
        QVERIFY(debugger.IsPaused());
        QCOMPARE(debugger.GetPlayerState().currentMacroLine, 3);
        debugger.SetBreakpoint(3, false);
        debugger.StepInto();
        while (!debugger.IsFinished()) {
            debugger.Continue();
        }
        const auto DEBUG_EVENTS = debugger.TakeEvents();
        const auto TRACE_EVENTS = qvariant_cast<CombatEvents>(trace[0][0]);
        QTRY_COMPARE(history_signal.count(), 1);
        const auto TRACE_HISTORY = qvariant_cast<desktop::HistoryChunk>(history_signal[0][0]);
        const auto DEBUG_HISTORY = debugger.TakeHistory();
        QVERIFY(TRACE_HISTORY.initial.has_value());
        QCOMPARE(TRACE_HISTORY.attributes, DEBUG_HISTORY.attributes);
        QCOMPARE(TRACE_HISTORY.mutations, DEBUG_HISTORY.mutations);
        desktop::CombatHistory recorded;
        recorded.Append(TRACE_HISTORY);
        QVERIFY(recorded.At(OPTIONS.duration).has_value());
        QCOMPARE(recorded.At(OPTIONS.duration)->attributes, DEBUG_HISTORY.attributes.back().values);
        QCOMPARE(DEBUG_EVENTS.size(), TRACE_EVENTS.size());
        for (int index = 0; index < DEBUG_EVENTS.size(); ++index) {
            QCOMPARE(DEBUG_EVENTS[index].frame, TRACE_EVENTS[index].frame);
            QCOMPARE(DEBUG_EVENTS[index].skill, TRACE_EVENTS[index].skill);
            QCOMPARE(DEBUG_EVENTS[index].damage, TRACE_EVENTS[index].damage);
            QCOMPARE(DEBUG_EVENTS[index].outcome, TRACE_EVENTS[index].outcome);
            QCOMPARE(DEBUG_EVENTS[index].name, TRACE_EVENTS[index].name);
        }
        QCOMPARE(debugger.TakeBuffEvents(), qvariant_cast<BuffEvents>(buffs[0][0]));
        QCOMPARE(debugger.TotalDamage(), qvariant_cast<SimulationResult>(stats[0][0]).stats.min_damage);
        config.equipment = {std::string(rt::season50::WindPendant)};
        debugger.SetOptions(config, OPTIONS.duration, OPTIONS.seed);
        QVERIFY(debugger.Initialize(QStringLiteral("/scast 徵\n/fcast 使用风腰坠\n/cast 宫"), error));
        bool interruption = false;
        for (int step = 0; step < 200 && !debugger.IsFinished(); ++step) {
            debugger.StepInto();
            for (const auto &observation : debugger.TakeMacroSteps()) {
                if (observation.kind == MacroStepKind::ACTION && observation.details.contains(QStringLiteral("先打断 徵"))) {
                    interruption = true;
                }
            }
        }
        QVERIFY(interruption);
    }

    void teamBuffOptionsAndSnapshots()
    {
        SimulationOptions options;
        auto             *combo = options.findChild<QComboBox *>(QStringLiteral("permanent/外功/食品增强"));
        QVERIFY(combo);
        QVERIFY(combo->count() > 1);
        combo->setCurrentIndex(1);
        const auto        snapshot = options.Snapshot();
        SimulationOptions restored;
        QString           error;
        QVERIFY2(restored.RestoreSnapshot(snapshot, error), qPrintable(error));
        QCOMPARE(restored.Snapshot(), snapshot);
        auto bad              = snapshot;
        bad["specialization"] = "w_gfj";
        QVERIFY(!restored.RestoreSnapshot(bad, error));
        QCOMPARE(restored.Snapshot(), snapshot);
    }

    void moWenOptionsAndImports()
    {
        SimulationOptions options;
        auto             *pick = options.findChild<QComboBox *>("specialization");
        pick->setCurrentIndex(pick->findData("mw"));
        QString     error;
        QJsonObject data{
            { "LunarAttackPowerBase",     2000 },
            { "LunarCriticalStrike",      500  },
            { "LunarCriticalDamagePower", 300  },
            { "LunarOvercome",            400  },
            { "Strain",                   10   },
            { "Haste",                    20   },
            { "Spirit",                   1000 },
            { "MeleeWeaponDamage",        155  },
            { "MeleeWeaponDamageRand",    10   }
        };
        QVERIFY2(options.ImportAttributes(data, error), qPrintable(error));
        const auto cfg = options.Config();
        QCOMPARE(cfg.book->code, std::string_view("mw"));
        QCOMPARE(cfg.attributes.weapon, 160);
        QCOMPARE(cfg.attributes.attack_base, 2000);
        QVERIFY(cfg.attributes.attack_by_class > 0);
        // Current exports omit surplus. Old exports and desktop profiles still round-trip it.
        QCOMPARE(cfg.attributes.surplus, 0);
        data.insert("SurplusValue", 123);
        QVERIFY2(options.ImportAttributes(data, error), qPrintable(error));
        QCOMPARE(options.Config().attributes.surplus, 123);
        const auto legacy = options.Snapshot();
        auto current = legacy;
        auto values = current["values"].toObject();
        values.remove("surplus");
        current["values"] = values;
        QVERIFY2(options.RestoreSnapshot(current, error), qPrintable(error));
        QCOMPARE(options.Config().attributes.surplus, 0);
        QVERIFY2(options.RestoreSnapshot(legacy, error), qPrintable(error));
        QCOMPARE(options.Snapshot(), legacy);
        auto original = options.Snapshot();
        data.remove("LunarOvercome");
        QVERIFY(!options.ImportAttributes(data, error));
        QCOMPARE(options.Snapshot(), original);
        SimulationOptions copy;
        QVERIFY2(copy.RestoreSnapshot(original, error), qPrintable(error));
        QCOMPARE(copy.Snapshot(), original);
    }

    void moWenWorkbenchFlow()
    {
        Workbench window;
        window.show();
        auto *editor    = window.findChild<MacroEditor *>("macroEditor");
        auto *selection = window.findChild<QComboBox *>("specialization");
        editor->setPlainText(QStringLiteral("# 保留太虚草稿\n/cast 三环套月"));
        editor->SetBreakpoint(2, true);
        selection->setCurrentIndex(1);
        QVERIFY(editor->toPlainText().contains(QStringLiteral("羽")));
        window.findChild<QAction *>("checkMacro")->trigger();
        QCOMPARE(window.findChild<QTableWidget *>("macroProblems")->rowCount(), 0);
        editor->SetBreakpoint(3, true);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(15);
        window.findChild<CodeEditor *>("flowMacroEditor")->appendPlainText(QStringLiteral("/set_target distance=5"));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QTest::qWait(30);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-mowen-configuration.png"));
        }
        window.findChild<QToolButton *>("debugButton")->click();
        window.findChild<QToolButton *>("startButton")->click();
        const auto *session = window.findChild<DebugSession *>();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(session->GetDebugInfo().currentMacro, QStringLiteral("莫问"));
        QVERIFY(!selection->isEnabled());
        window.findChild<QAction *>("debugContinue")->trigger();
        QTRY_COMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(session->GetDebugInfo().lineNumber, 3);
        QCOMPARE(window.findChild<QListWidget *>("breakpointList")->count(), 1);
        QCOMPARE(session->GetDebugInfo().currentMacro, QStringLiteral("莫问"));
        QVERIFY(window.findChild<QTextBrowser *>("debugInspector")->toPlainText().contains(QStringLiteral("目标气血")));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QTest::qWait(30);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-mowen-debug.png"));
        }
        window.findChild<QAction *>("debugStepOver")->trigger();
        window.findChild<QAction *>("debugStop")->trigger();
        selection->setCurrentIndex(0);
        QCOMPARE(editor->toPlainText(), QStringLiteral("# 保留太虚草稿\n/cast 三环套月"));
        QVERIFY(editor->GetBreakpoints().contains(2));
        selection->setCurrentIndex(1);
        QVERIFY(editor->GetBreakpoints().contains(3));
        QVERIFY(!window.findChild<QToolButton *>("debugButton")->isChecked());
        window.findChild<QAction *>("singleTrace")->trigger();
        QTRY_COMPARE(window.findChild<QTableWidget *>("resultHistory")->rowCount(), 1);
        QTRY_VERIFY(selection->isEnabled());
        QVERIFY(window.findChild<QTableView *>("damageEvents")->model()->rowCount() > 0);
        window.close();
        const Workbench REOPENED;
        QCOMPARE(REOPENED.findChild<QComboBox *>("specialization")->currentIndex(), 1);
        REOPENED.findChild<QComboBox *>("specialization")->setCurrentIndex(0);
        QCOMPARE(REOPENED.findChild<MacroEditor *>("macroEditor")->toPlainText(), QStringLiteral("# 保留太虚草稿\n/cast 三环套月"));
    }

    void workbenchResultAnalysisNavigation()
    {
        Workbench window;
        window.resize(1366, 900);
        window.show();
        auto       *analysis      = window.findChild<QDialog *>("resultAnalysis");
        auto *show_analysis = window.findChild<QPushButton *>("nav_skills");
        const auto open_skills = [&] {
            window.findChild<QPushButton *>("nav_analysis")->click();
            QVERIFY(show_analysis->isVisible());
            show_analysis->click();
        };
        const auto *home          = window.findChild<QWidget *>("simulationPage");
        const auto *debug         = window.findChild<QTabWidget *>("debugTabs");
        QVERIFY(analysis);
        QVERIFY(!analysis->isVisible());
        QVERIFY(!analysis->isModal());
        QVERIFY(!window.findChild<QTabWidget *>("workspaceTabs"));
        auto *output = window.findChild<QWidget *>("outputPanel");
        QVERIFY(output->findChild<QWidget *>("dpsPlot"));
        QCOMPARE(output->findChildren<QToolButton *>().size(),2);
        QVERIFY(!window.findChild<QWidget *>("debugPage"));
        QVERIFY(window.findChild<QWidget *>("macroPanel")->isAncestorOf(debug));
        auto       *editor   = window.findChild<MacroEditor *>("macroEditor");
        auto       *document = editor->document();
        const auto *options  = window.findChild<SimulationOptions *>();
        const auto *session  = window.findChild<DebugSession *>();
        auto       *start    = window.findChild<QToolButton *>("startButton");
        auto       *gains    = window.findChild<QToolButton *>("calculateInlineGains");
        editor->setPlainText(desktop::DefaultMacro(desktop::Specialization::TAI_XU));
        editor->appendPlainText(QStringLiteral("# 页面切换保留撤销与断点"));
        editor->SetBreakpoint(3, true);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(20);
        window.findChild<QSpinBox *>("iterations")->setValue(20);
        const auto snapshot = options->Snapshot();
        const auto SOURCE   = editor->toPlainText();
        window.findChild<QToolButton *>("debugButton")->setChecked(true);
        QCOMPARE(editor->document(), document);
        QVERIFY(editor->isVisible());
        window.findChild<QAction *>("debugStart")->trigger();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        window.findChild<QAction *>("debugStepOver")->trigger();
        const auto PHASE = session->GetDebugInfo().phase;
        const auto LINE  = session->GetDebugInfo().lineNumber;
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QVERIFY(editor->isVisible());
        QVERIFY(editor->isReadOnly());
        QVERIFY(!start->isEnabled());
        QVERIFY(!window.findChild<QComboBox *>("specialization")->isEnabled());
        QVERIFY(!window.findChild<QSpinBox *>("attackBase")->isEnabled());
        open_skills();
        QTRY_VERIFY(analysis->isVisible());
        QVERIFY(!home->isVisible());
        QVERIFY(!analysis->isWindow());
        QCOMPARE(window.findChild<QTabWidget *>("analysisViews")->currentWidget(), window.findChild<ResultsPanel *>());
        window.findChild<QPushButton *>("nav_simulation")->click();
        QVERIFY(!analysis->isVisible());
        open_skills();
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        QTest::keyClick(window.windowHandle(), Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(!analysis->isVisible());
        QVERIFY(editor->isVisible());
        QVERIFY(window.findChild<MacroSearchBar *>()->isVisible());
        window.findChild<MacroSearchBar *>()->Close();
        QCOMPARE(session->GetDebugInfo().phase, PHASE);
        QCOMPARE(session->GetDebugInfo().lineNumber, LINE);
        QCOMPARE(editor->document(), document);
        QCOMPARE(editor->toPlainText(), SOURCE);
        QCOMPARE(options->Snapshot(), snapshot);
        QVERIFY(editor->HasBreakpoint(3));
        window.findChild<QAction *>("debugStop")->trigger();
        window.findChild<QToolButton *>("debugButton")->setChecked(false);
        editor->undo();
        QVERIFY(!editor->toPlainText().contains(QStringLiteral("页面切换")));
        QVERIFY(editor->HasBreakpoint(3));
        start->click();
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
        QVERIFY(!analysis->isVisible());
        QVERIFY(QLocale(QLocale::English).toDouble(window.findChild<QLabel *>("meanDps")->text()) > 0);
        QCOMPARE(show_analysis->text(), QStringLiteral("技能统计"));
        open_skills();
        QTRY_VERIFY(analysis->isVisible());
        QCOMPARE(window.findChild<QTabWidget *>("resultTabs")->currentIndex(), 1);
        const auto *skills = window.findChild<QTableWidget *>("skillDamage");
        QVERIFY(skills->rowCount() > 0);
        double skill_dps = 0;
        for (int row = 0; row < skills->rowCount(); ++row) {
            skill_dps += skills->item(row, 4)->text().toDouble();
        }
        QVERIFY(std::abs(skill_dps - QLocale(QLocale::English).toDouble(window.findChild<QLabel *>("meanDps")->text())) <= .5 + skills->rowCount() * .05);
        QVERIFY(window.findChild<QLabel *>("skillDamageSummary")->text().contains(QStringLiteral("20 场已完成战斗")));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QTest::qWait(250);
            QVERIFY(analysis->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-batch-skills.png"));
        }
        analysis->close();
        gains->click();
        start->click();
        QTRY_VERIFY_WITH_TIMEOUT(gains->isEnabled(), 10000);
        QVERIFY(!analysis->isVisible());
        const auto *detail_gains = window.findChild<QTableWidget *>("attributeGainsTable");
        const auto delta = window.findChild<QLabel *>("gameAttributeGain_attack")->text();
        QVERIFY(std::abs(QLocale(QLocale::English).toDouble(delta) - detail_gains->item(1, 4)->text().toDouble()) <= .55);
        open_skills();
        QTRY_VERIFY(analysis->isVisible());
        auto *history = window.findChild<QTableWidget *>("resultHistory");
        QCOMPARE(history->rowCount(), 2);
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QTest::qWait(250);
            QVERIFY(analysis->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-analysis.png"));
        }
        analysis->close();
        QVERIFY(!analysis->isVisible());
        open_skills();
        QCOMPARE(window.findChild<QTableWidget *>("resultHistory"), history);
        QCOMPARE(history->rowCount(), 2);
        analysis->close();
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            window.findChild<QPushButton *>("nav_simulation")->click();
            QTest::qWait(30);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-overview.png"));
            window.resize(1280, 840);
            QTest::qWait(30);
            QCOMPARE(window.size(), QSize(1280, 840));
            QCOMPARE(window.findChild<QScrollArea *>("configurationScroll")->horizontalScrollBar()->maximum(), 0);
            window.findChild<QTabWidget *>("configurationTabs")->setCurrentIndex(0);
            QCoreApplication::processEvents();
            const auto *talent = window.findChild<QWidget *>("talents0")->findChild<QToolButton *>("talentTier4");
            QVERIFY2(talent->visibleRegion().boundingRect().contains(talent->rect().center()),
                     qPrintable(QStringLiteral("Talent at %1,%2 in %3x%4; visible=%5, region=%6x%7")
                                    .arg(talent->pos().x())
                                    .arg(talent->pos().y())
                                    .arg(talent->parentWidget()->width())
                                    .arg(talent->parentWidget()->height())
                                    .arg(talent->isVisible())
                                    .arg(talent->visibleRegion().boundingRect().width())
                                    .arg(talent->visibleRegion().boundingRect().height())));
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-compact.png"));
            window.findChild<QComboBox *>("specialization")->setCurrentIndex(1);
            QTest::qWait(30);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-mowen-compact.png"));
        }
        open_skills();
        QVERIFY(window.close());
        QVERIFY(!analysis->isVisible());
    }

    void segmentedPageNavigation()
    {
        desktop::SegmentedTabs tabs;
        tabs.resize(420, 220);
        for (const auto *name : { "First", "Second", "Third" }) {
            tabs.addTab(new QWidget, QString::fromLatin1(name));
        }
        tabs.show();
        QCoreApplication::processEvents();
        auto      *bar   = static_cast<desktop::SegmentedTabBar *>(tabs.tabBar());
        const auto first = bar->IndicatorRect();
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, bar->tabRect(1).center());
        QCOMPARE(tabs.currentIndex(), 1);
        QVERIFY(bar->SelectionAnimating());
        QVERIFY(bar->IndicatorRect().left() < bar->tabRect(1).left());
        tabs.setCurrentIndex(2);
        QCOMPARE(tabs.currentIndex(), 2);
        QTRY_VERIFY(!bar->SelectionAnimating());
        QVERIFY(bar->IndicatorRect().center().x() > first.center().x());
        QVERIFY(bar->tabRect(2).contains(bar->IndicatorRect().toRect()));
        tabs.setTabEnabled(1, false);
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, bar->tabRect(1).center());
        QCOMPARE(tabs.currentIndex(), 2);
        QTest::keyClick(bar, Qt::Key_Left);
        QCOMPARE(tabs.currentIndex(), 0);
        tabs.hide();
        tabs.setCurrentIndex(2);
        tabs.resize(520, 240);
        tabs.show();
        QCoreApplication::processEvents();
        QVERIFY(!bar->SelectionAnimating());
        QVERIFY(bar->tabRect(2).contains(bar->IndicatorRect().toRect()));
    }

    void workbenchLayoutBalance()
    {
        Workbench window;
        window.resize(1280, 840);
        window.show();
        QCoreApplication::processEvents();
        const auto *editor        = window.findChild<MacroEditor *>("macroEditor");
        const auto *configuration = window.findChild<QScrollArea *>("configurationScroll");
        const auto *profiles      = window.findChild<QWidget *>("configurationSchemes");
        const auto *start         = window.findChild<QToolButton *>("startButton");
        QVERIFY(editor->width() >= 280);
        QCOMPARE(configuration->horizontalScrollBar()->maximum(), 0);
        QCOMPARE(window.findChild<QWidget *>("topNavigation")->height(), desktop::theme::NavigationHeight);
        auto *bar = window.findChild<QWidget *>("runBar");
        QVERIFY(bar->isAncestorOf(start) && !profiles->isVisible());
        QVERIFY(!profiles->isAncestorOf(start));
        for (const auto *name : { "iterations", "workers", "seconds", "seed", "delay" }) {
            const auto *input = window.findChild<QWidget *>(QString::fromLatin1(name));
            QVERIFY(input);
            QVERIFY2(input->visibleRegion().boundingRect().contains(input->rect().center()), name);
        }
        const auto *attributes = window.findChild<QWidget *>("gameAttributePanel");
        const auto *gains      = window.findChild<QWidget *>("attributeGainsModule");
        window.findChild<SimulationOptions *>()->ShowAttributeGains();
        QVERIFY(attributes->isVisible());
        QVERIFY(gains->isVisible());
        QVERIFY(!attributes->isAncestorOf(gains));
        window.findChild<QToolButton *>("debugButton")->click();
        window.findChild<QAction *>("debugStart")->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(window.size(), QSize(1280, 840));
        QVERIFY(editor->width() >= 280);
        QCOMPARE(configuration->horizontalScrollBar()->maximum(), 0);
        const auto PROGRESS = window.findChild<QProgressBar *>("batchProgress")->mapTo(&window, QPoint(0, 0));
        const auto STATUS   = window.findChild<QLabel *>("simulationResult")->mapTo(&window, QPoint(0, 0));
        QVERIFY(std::abs(PROGRESS.y() - STATUS.y()) <= 8);
        QVERIFY(window.close());
    }

    void floatingDebuggingInMacroEditor()
    {
        Workbench window;
        window.resize(1366, 900);
        window.show();
        auto       *analysis = window.findChild<QDialog *>("resultAnalysis");
        auto       *editor   = window.findChild<MacroEditor *>("macroEditor");
        const auto *macro    = window.findChild<QWidget *>("macroPanel");
        auto       *details  = window.findChild<QTabWidget *>("debugTabs");
        auto       *toggle   = window.findChild<QToolButton *>("debugButton");
        auto       *floating = window.findChild<DebugToolbar *>("macroDebugToolbar");
        const auto *session  = window.findChild<DebugSession *>();
        auto       *play     = floating->findChild<QToolButton *>("debugContinueButton");
        auto       *pause    = floating->findChild<QToolButton *>("debugPauseButton");
        auto       *step     = floating->findChild<QToolButton *>("debugStepOverButton");
        auto       *into     = floating->findChild<QToolButton *>("debugStepIntoButton");
        auto       *restart  = floating->findChild<QToolButton *>("debugRestartButton");
        auto       *stop     = floating->findChild<QToolButton *>("debugStopButton");
        QVERIFY(!window.findChild<QTabWidget *>("workspaceTabs"));
        QVERIFY(!window.findChild<QWidget *>("debugPage"));
        QVERIFY(macro->isAncestorOf(toggle));
        QVERIFY(macro->isAncestorOf(details));
        QVERIFY(floating->isWindow());
        QVERIFY(!floating->isVisible());
        QVERIFY(!details->isVisible());
        editor->setPlainText(QStringLiteral("/cast [qidian>=8] 无我无剑\n/cast 三环套月\n/cast 三柴剑法"));
        editor->SetBreakpoint(1, true);
        const auto SOURCE   = editor->toPlainText();
        auto      *document = editor->document();
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(3);
        toggle->click();
        QTRY_VERIFY(floating->isVisible());
        QVERIFY(details->isVisible());
        QVERIFY(!analysis->isVisible());
        QVERIFY(play->isEnabled());
        QVERIFY(step->isEnabled() && into->isEnabled());
        QVERIFY(floating->windowFlags().testFlag(Qt::WindowDoesNotAcceptFocus));
        QVERIFY(floating->testAttribute(Qt::WA_ShowWithoutActivating));
        QVERIFY(step->toolTip().contains("F10"));
        QVERIFY(into->toolTip().contains("F11"));
        QVERIFY(floating->findChild<QToolButton *>("debugStepOutButton")->toolTip().contains("Shift+F11"));
        for (const auto *button : floating->findChildren<QToolButton *>()) {
            QCOMPARE(button->focusPolicy(), Qt::NoFocus);
            QVERIFY(!button->accessibleName().isEmpty());
        }
        play->click();
        QTRY_COMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(editor->GetCurrentDebugLine(), 1);
        QVERIFY(editor->isReadOnly());
        QVERIFY(step->isEnabled());
        QVERIFY(stop->isEnabled());
        QVERIFY(window.findChild<QLabel *>("debugPosition")->text().contains(QStringLiteral("已暂停")));
        into->click();
        QVERIFY(session->GetDebugInfo().condition.contains(QStringLiteral("qidian")));
        const auto *steps            = window.findChild<MacroTracePanel *>()->findChild<QTableView *>("macroSteps");
        const auto  BEFORE_CONDITION = steps->model()->rowCount();
        window.findChild<QAction *>("debugStepInto")->trigger();
        QCOMPARE(steps->model()->rowCount(), BEFORE_CONDITION + 1);
        step->click();
        const auto PHASE = session->GetDebugInfo().phase;
        const auto LINE  = session->GetDebugInfo().lineNumber;
        QCOMPARE(editor->document(), document);
        QCOMPARE(editor->toPlainText(), SOURCE);

        const auto *runBar = window.findChild<QWidget *>("runBar");
        const auto centered = [&] {
            const auto center = runBar->mapToGlobal(runBar->rect().center());
            return (center - floating->geometry().center()).manhattanLength() <= 2;
        };
        QTRY_VERIFY(centered());
        QVERIFY(!floating->geometry().intersects(QRect(editor->mapToGlobal(QPoint()), editor->size())));
        const auto *profile = window.findChild<QWidget *>("configurationSchemes");
        QVERIFY(!floating->geometry().intersects(QRect(profile->mapToGlobal(QPoint()), profile->size())));
        auto *grip = floating->findChild<QWidget *>("dragHandle");
        QVERIFY(grip);
        const auto origin = floating->pos();
        const auto handle = grip->rect().center();
        const QPoint delta(-210, 80);
        QTest::mousePress(grip, Qt::LeftButton, Qt::NoModifier, handle);
        QMouseEvent move(QEvent::MouseMove, QPointF(handle + delta), QPointF(grip->mapToGlobal(handle) + delta),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(grip, &move);
        QTest::mouseRelease(grip, Qt::LeftButton, Qt::NoModifier, handle);
        QCOMPARE(floating->pos(), origin + delta);
        const auto relative = window.mapFromGlobal(floating->pos());
        window.move(window.pos() + QPoint(10, 10));
        QCoreApplication::processEvents();
        QCOMPARE(window.mapFromGlobal(floating->pos()), relative);
        QTest::mouseDClick(grip, Qt::LeftButton, {}, handle);
        window.resize(1206, 860);
        QTRY_VERIFY(centered());
        QCOMPARE(session->GetDebugInfo().phase, PHASE);
        QCOMPARE(session->GetDebugInfo().lineNumber, LINE);

        const auto screenshot = [&](const QString &suffix) {
            if (!qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                return;
            }
            if (suffix == "-floating-debug.png") {
                QVERIFY(floating->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-debug-toolbar.png"));
            }
            for (auto *bar : window.findChildren<QTabBar *>()) {
                if (bar->isVisible() && bar->property("segmentedControl").toBool()) {
                    QTRY_VERIFY(!static_cast<desktop::SegmentedTabBar *>(bar)->SelectionAnimating());
                }
            }
            auto     pixmap = window.grab();
            QPainter painter(&pixmap);
            painter.drawPixmap(floating->mapToGlobal(QPoint(0, 0)) - window.mapToGlobal(QPoint(0, 0)), floating->grab());
            painter.end();
            QVERIFY(pixmap.save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + suffix));
        };
        screenshot(QStringLiteral("-floating-debug.png"));
        details->setCurrentWidget(window.findChild<MacroTracePanel *>());
        QCoreApplication::processEvents();
        QVERIFY(steps->viewport()->visibleRegion().boundingRect().contains(steps->visualRect(steps->model()->index(0, 0))));
        screenshot(QStringLiteral("-floating-steps.png"));
        window.resize(1120, 820);
        QCoreApplication::processEvents();
        QCOMPARE(window.size(), QSize(1120, 820));
        QTRY_VERIFY(centered());
        QVERIFY(!floating->geometry().intersects(QRect(profile->mapToGlobal(QPoint()), profile->size())));
        const auto *position = window.findChild<QLabel *>("debugPosition");
        QVERIFY(!floating->geometry().intersects(QRect(position->mapToGlobal(QPoint()), position->size())));
        screenshot(QStringLiteral("-floating-compact.png"));
        window.findChild<QPushButton *>("nav_analysis")->click();
        QTRY_VERIFY(analysis->isVisible());
        QVERIFY(!floating->isVisible());
        QVERIFY(toggle->isChecked());
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        analysis->close();
        QTRY_VERIFY(floating->isVisible());
        QCOMPARE(session->GetDebugInfo().phase, PHASE);
        QCOMPARE(session->GetDebugInfo().lineNumber, LINE);
        play->click();
        QCOMPARE(session->GetState(), DebugSession::RUNNING);
        QVERIFY(pause->isVisible());
        QVERIFY(!step->isEnabled());
        pause->click();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        restart->click();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(session->GetDebugInfo().currentFrame, 0);
        toggle->click();
        QCOMPARE(session->GetState(), DebugSession::STOPPED);
        QVERIFY(!editor->isReadOnly());
        QVERIFY(!floating->isVisible());
        QVERIFY(!details->isVisible());
        QVERIFY(window.findChild<QComboBox *>("specialization")->isEnabled());
        editor->ClearAllBreakpoints();
        toggle->click();
        play->click();
        QTRY_COMPARE(session->GetState(), DebugSession::FINISHED);
        QCOMPARE(floating->GetDebugState(), DebugToolbar::FINISHED);
        QVERIFY(!step->isEnabled());
        QVERIFY(play->toolTip().contains(QStringLiteral("从头运行")));
        QVERIFY(restart->toolTip().contains(QStringLiteral("在首条宏前暂停")));
        QVERIFY(restart->toolTip().contains(QKeySequence(DebugToolbar::RestartKey).toString(QKeySequence::NativeText)));
        QVERIFY(restart->isEnabled());
        restart->click();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(session->GetDebugInfo().currentFrame, 0);
        QVERIFY(stop->isEnabled());
        stop->click();
        QCOMPARE(session->GetState(), DebugSession::STOPPED);
        QVERIFY(!toggle->isChecked() && !floating->isVisible());
        QVERIFY(window.findChild<QToolButton *>("startButton")->isVisible());
        QVERIFY(window.close());
        QVERIFY(!floating->isVisible());
    }

    void debugToolbarScreenBounds()
    {
        QWidget owner;
        const auto screen = owner.screen()->availableGeometry();
        owner.resize(380, 180);
        owner.move(screen.center() - owner.rect().center());
        owner.show();
        DebugToolbar floating(&owner);
        floating.ShowFloating();
        QTRY_VERIFY(floating.isVisible());
        auto *grip = floating.findChild<QWidget *>("dragHandle");
        const auto handle = grip->rect().center();
        QTest::mousePress(grip, Qt::LeftButton, {}, handle);
        const QPoint target(-100000, -100000);
        QMouseEvent move(QEvent::MouseMove, QPointF(grip->mapFromGlobal(target)), QPointF(target),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(grip, &move);
        QTest::mouseRelease(grip, Qt::LeftButton, {}, handle);
        QVERIFY(screen.contains(floating.geometry()));
        QVERIFY(!owner.geometry().contains(floating.geometry()));
        const auto dragged = floating.pos();
        owner.showMinimized();
        QTRY_VERIFY(!floating.isVisible());
        owner.showNormal();
        QTRY_VERIFY(floating.isVisible());
        QCOMPARE(floating.pos(), dragged);
        QTest::mouseDClick(grip, Qt::LeftButton, {}, handle);
        QTRY_VERIFY(owner.geometry().contains(floating.geometry()));
        floating.HideFloating();
        QVERIFY(!floating.isVisible());
    }

    void debugWindowStartsWithOneStep()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *toggle = window.findChild<QToolButton *>("debugButton");
        auto *floating = window.findChild<DebugToolbar *>("macroDebugToolbar");
        auto *session = window.findChild<DebugSession *>();
        editor->setPlainText("/cast [qidian>=8] 无我无剑\n/cast 三环套月");
        toggle->click();
        editor->setFocus();
        QTRY_VERIFY(floating->isVisible());
        QTRY_VERIFY(editor->hasFocus());
        QCOMPARE(session->GetState(), DebugSession::STOPPED);
        QTest::mouseClick(floating->findChild<QToolButton *>("debugStepIntoButton"), Qt::LeftButton);
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QVERIFY(session->GetDebugInfo().condition.contains("qidian"));
        // A tool window can share the active appearance of its owner on macOS.
        QCOMPARE(QGuiApplication::focusWindow(), window.windowHandle());
        QVERIFY(editor->hasFocus());
        window.findChild<QToolButton *>("focusMacro")->click();
        QTRY_VERIFY(floating->isVisible());
        QVERIFY(!floating->geometry().intersects(QRect(editor->mapToGlobal(QPoint()), editor->size())));
        window.hide();
        QTRY_VERIFY(!floating->isVisible());
        window.show();
        window.activateWindow();
        QTRY_VERIFY(floating->isVisible());
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        auto *out = floating->findChild<QToolButton *>("debugStepOutButton");
        QTest::mouseClick(out, Qt::LeftButton);
        QVERIFY(!session->GetDebugInfo().lastStep.isEmpty());
        QTest::keyClick(window.windowHandle(), Qt::Key_F5, Qt::ShiftModifier);
        QTRY_VERIFY(!floating->isVisible());
        QVERIFY(!toggle->isChecked());
        QCOMPARE(session->GetState(), DebugSession::STOPPED);
    }

    void attributeGainBatch()
    {
        const auto             COMPILED = rt::MacroCompiler::Compile("/cast gong", desktop::MacroOptions(desktop::Specialization::MO_WEN));
        const rt::BatchOptions OPTIONS{ 12, 9, 16 * 5, 2, 2000, 4000 };
        auto config = JX3DPS::engine::Scenario("mw");
        BatchWorker            worker(COMPILED.first.program, OPTIONS, config, nullptr, false, true);
        QSignalSpy             stats(&worker, &BatchWorker::StatisticsReady);
        QSignalSpy             failure(&worker, &BatchWorker::Failed);
        worker.start();
        QVERIFY(worker.wait(10000));
        QTRY_COMPARE(stats.count(), 1);
        QCOMPARE(failure.count(), 0);
        const auto result = qvariant_cast<SimulationResult>(stats[0][0]);
        QCOMPARE(result.gains.size(), 8);
        QVERIFY(result.skillsCollected);
        QVERIFY(!result.skills.isEmpty());
        qint64 skill_damage = 0;
        for (const auto &skill : result.skills) {
            skill_damage += skill.damage;
        }
        QVERIFY(std::abs(skill_damage - result.stats.mean_damage * result.stats.count) < .01);
        QCOMPARE(worker.Completed(), worker.Requested());
        QCOMPARE(worker.Requested(), OPTIONS.iterations * rt::GainSimulationStages(config));
        config.attributes.attack_base += 100;
        const auto direct = rt::RunBatch(COMPILED.first.program, OPTIONS, desktop::MakeRules(config));
        QCOMPARE(result.gains[0].stats.checksum, direct.checksum);
        ResultsPanel panel;
        panel.AddResult(result, QStringLiteral("/cast gong"), {});
        QCOMPARE(panel.findChild<QTableWidget *>("attributeGainsTable")->rowCount(), 9);
    }

    void attributeGainReplayUsesCommonPipeline()
    {
        const rt::BatchOptions OPTIONS{ 8, 19, 16 * 4, 2, 2000, 4000 };
        const auto             CHECK = [&](const auto &config, const auto &compiled) {
            for (const auto MODE : { desktop::GainComparisonMode::SAME_VALUE, desktop::GainComparisonMode::SAME_COST })
            {
                const auto INCREMENTS =
                    desktop::GainComparisonIncrements(MODE);
                BatchWorker worker(compiled.first.program, OPTIONS, config, nullptr, false, true, MODE);
                QSignalSpy  stats(&worker, &BatchWorker::StatisticsReady);
                QSignalSpy  failure(&worker, &BatchWorker::Failed);
                worker.start();
                QVERIFY(worker.wait(10000));
                QTRY_COMPARE(stats.count(), 1);
                QCOMPARE(failure.count(), 0);
                const auto result = qvariant_cast<SimulationResult>(stats[0][0]);
                QCOMPARE(result.gainMode, MODE);
                QCOMPARE(result.gains.size(), 8);
                QCOMPARE(worker.Completed(), worker.Requested());
                QCOMPARE(worker.Requested(), OPTIONS.iterations * rt::GainSimulationStages(config));
                for (int index = 0; index < 8; ++index) {
                    QCOMPARE(result.gains[index].increment, INCREMENTS[index]);
                    const auto CHANGED = desktop::ApplyAttributeGain(config, index, INCREMENTS[index]);
                    const auto direct  = rt::RunBatch(compiled.first.program, OPTIONS, desktop::MakeRules(CHANGED));
                    QCOMPARE(result.gains[index].stats.count, direct.count);
                    QCOMPARE(result.gains[index].stats.checksum, direct.checksum);
                    QCOMPARE(result.gains[index].stats.mean_damage, direct.mean_damage);
                }
            }
        };

        for (auto code : {"mw", "tx"}) {
            const auto config = JX3DPS::engine::Scenario(code);
            CHECK(config, rt::MacroCompiler::Compile(config.book->default_macro, rt::CatalogMacroOptions(config.book->Catalog(), false)));
        }
    }

    void chineseWorkbenchAndMoWenCompletion()
    {
        Workbench window;
        QCOMPARE(window.findChild<QAction *>("newMacro")->text(), QStringLiteral("新建"));
        QCOMPARE(window.findChild<QToolButton *>("calculateInlineGains")->text(), QStringLiteral("自动收益"));
        auto *selection = window.findChild<QComboBox *>("specialization");
        auto *editor    = window.findChild<MacroEditor *>("macroEditor");
        selection->setCurrentIndex(1);
        editor->setPlainText(QStringLiteral("/cast 无我无剑"));
        window.findChild<QAction *>("checkMacro")->trigger();
        const auto *problems = window.findChild<QTableWidget *>("macroProblems");
        QCOMPARE(problems->rowCount(), 1);
        QVERIFY(problems->item(0, 1)->text().contains(QStringLiteral("当前心法不支持")));
        window.show();
        editor->setPlainText(QStringLiteral("/cast "));
        auto cursor = editor->textCursor();
        cursor.movePosition(QTextCursor::End);
        editor->setTextCursor(cursor);
        editor->Complete();
        const auto *completer = editor->findChild<QCompleter *>("macroCompleter");
        QStringList candidates;
        for (int row = 0; row < completer->completionModel()->rowCount(); ++row) {
            candidates << completer->completionModel()->index(row, 0).data(Qt::UserRole).toString();
        }
        QVERIFY(candidates.contains(QStringLiteral("宫")));
        QVERIFY(candidates.contains(QStringLiteral("徵")));
        QVERIFY(!candidates.contains(QStringLiteral("无我无剑")));
        QTest::keyClick(editor, Qt::Key_Escape);
        selection->setCurrentIndex(0);
        editor->setPlainText(QStringLiteral("/cast [buff:碎星辰] 无我无剑\n/cast [buff:碎星辰>0] 无我无剑"));
        window.findChild<QAction *>("checkMacro")->trigger();
        QCOMPARE(problems->rowCount(), 0);
    }

    void debuggerMatchesTrace()
    {
        const QString  text = QStringLiteral("/scast 使用风腰坠\n/cast [buff:风·灭虚>0&qidian>5] wuwu\n/cast sanhuan");
        DebugSimulator debugger;
        auto config = JX3DPS::engine::Scenario("tx");
        config.equipment = {std::string(rt::season50::WindPendant)};
        debugger.SetOptions(config, 4800, 77);
        QString error;
        QVERIFY2(debugger.Initialize(text, error), qPrintable(error));
        QVERIFY(debugger.SetBreakpoint(2));
        debugger.Continue();
        QVERIFY(debugger.IsPaused());
        QCOMPARE(debugger.GetPlayerState().currentMacroLine, 2);
        debugger.StepInto();
        QVERIFY(debugger.GetPlayerState().condition.contains(QStringLiteral("成立")));
        QVERIFY(debugger.GetPlayerState().details.join('\n').contains(QStringLiteral("自身增益")));
        debugger.SetBreakpoint(2, false);
        debugger.StepOut();
        QVERIFY(!debugger.IsFinished());
        CombatEvents events     = debugger.TakeEvents();
        BuffEvents   buffEvents = debugger.TakeBuffEvents();
        BuffTrace    debug_buffs;
        debug_buffs.Reset(4800);
        debug_buffs.Append(buffEvents);
        debug_buffs.Observe(debugger.GetPlayerState().currentFrame);
        for (int i = 0; i < 1000 && !debugger.IsFinished(); ++i) {
            debugger.Continue(2000);
            events             += debugger.TakeEvents();
            const auto CHANGES  = debugger.TakeBuffEvents();
            buffEvents         += CHANGES;
            debug_buffs.Append(CHANGES);
            debug_buffs.Observe(debugger.GetPlayerState().currentFrame);
        }
        QVERIFY(debugger.IsFinished());
        QCOMPARE(debugger.GetPlayerState().currentMacroLine, -1);
        QVERIFY(debugger.TakeEvents().isEmpty());
        QVERIFY(debugger.TakeBuffEvents().isEmpty());
        const auto BYTES = text.toUtf8();
        const auto COMPILED =
            rt::MacroCompiler::Compile(std::string_view(BYTES.constData(), BYTES.size()), desktop::MacroOptions(desktop::Specialization::TAI_XU));
        QVERIFY(COMPILED.second.empty());
        rt::Simulation<rt::season50::Rules> reference(COMPILED.first.program, desktop::MakeRules(config), (4800 * 8) + 64, (4800 * 24) + 128);
        reference.Start(4800, rt::IterationSeed(77, 0));
        const auto initial_buffs = InitialBuffEvents(reference.GetState(), desktop::Specialization::TAI_XU);
        reference.Run();
        QCOMPARE(debugger.TotalDamage(), reference.TotalDamage());
        QCOMPARE(events.size(), static_cast<qsizetype>(reference.Log().Size()));
        for (int i = 0; i < events.size(); ++i) {
            const auto &hit = reference.Log().Intents()[i];
            QCOMPARE(events[i].frame, hit.frame);
            QCOMPARE(events[i].outcome, static_cast<int>(hit.outcome));
            QCOMPARE(events[i].damage, reference.GetRules().Reduce(hit));
            QCOMPARE(events[i].sequence, hit.sequence);
        }
        std::size_t mutation_cursor = 0;
        const auto  REFERENCE_BUFFS =
            initial_buffs + ReadBuffEvents(reference.Log().Mutations(), mutation_cursor, desktop::Specialization::TAI_XU);
        QCOMPARE(buffEvents, REFERENCE_BUFFS);
        QCOMPARE(mutation_cursor, reference.Log().Mutations().size());
        QVERIFY(ReadBuffEvents(reference.Log().Mutations(), mutation_cursor, desktop::Specialization::TAI_XU).isEmpty());
        QVERIFY(std::any_of(buffEvents.begin(), buffEvents.end(), [](const BuffEvent &buff) { return buff.target; }));
        BuffTrace full_buffs;
        full_buffs.Reset(4800);
        full_buffs.Append(REFERENCE_BUFFS);
        full_buffs.Observe(4800);
        const auto FULL_COVERAGE  = full_buffs.Coverage();
        const auto DEBUG_COVERAGE = debug_buffs.Coverage();
        QCOMPARE(DEBUG_COVERAGE.size(), FULL_COVERAGE.size());
        for (int i = 0; i < FULL_COVERAGE.size(); ++i) {
            QCOMPARE(DEBUG_COVERAGE[i].activeFrames, FULL_COVERAGE[i].activeFrames);
            QCOMPARE(DEBUG_COVERAGE[i].stackFrames, FULL_COVERAGE[i].stackFrames);
            QCOMPARE(DEBUG_COVERAGE[i].intervals, FULL_COVERAGE[i].intervals);
        }
        rt::BatchOptions trace_options;
        trace_options.duration          = 4800;
        trace_options.seed              = 77;
        trace_options.damage_capacity   = (4800 * 8) + 64;
        trace_options.mutation_capacity = (4800 * 24) + 128;
        BatchWorker      trace_worker(COMPILED.first.program, trace_options, config, nullptr, true);
        const QSignalSpy TRACE_BUFFS(&trace_worker, &BatchWorker::BuffTraceReady);
        const QSignalSpy TRACE_FAILED(&trace_worker, &BatchWorker::Failed);
        trace_worker.start();
        QVERIFY(trace_worker.wait(10000));
        QTRY_COMPARE(TRACE_BUFFS.count(), 1);
        QCOMPARE(TRACE_FAILED.count(), 0);
        QCOMPARE(qvariant_cast<BuffEvents>(TRACE_BUFFS.at(0).at(0)), buffEvents);
        debugger.Reset();
        QVERIFY(debugger.TakeBuffEvents().isEmpty());
    }

    void macroCompletion()
    {
        MacroEditor editor;
        editor.SetSpecialization(desktop::Specialization::TAI_XU);
        editor.resize(900, 300);
        editor.show();
        editor.setFocus();
        auto *completer = editor.findChild<QCompleter *>("macroCompleter");
        QVERIFY(completer);
        const auto input = [&](const QString &text, int position = -1) {
            editor.setPlainText(text);
            auto cursor = editor.textCursor();
            cursor.setPosition(position < 0 ? text.size() : position);
            editor.setTextCursor(cursor);
            editor.Complete();
        };
        auto candidates = [&] {
            QStringList values;
            for (int row = 0; row < completer->completionModel()->rowCount(); ++row) {
                values << completer->completionModel()->index(row, 0).data(Qt::UserRole).toString();
            }
            return values;
        };
        const auto accept = [&](const QString &value) {
            const int ROW = candidates().indexOf(value);
            if (ROW < 0) {
                return false;
            }
            const auto INDEX = completer->completionModel()->index(ROW, 0);
            return QMetaObject::invokeMethod(completer, "activated", Qt::DirectConnection, Q_ARG(QModelIndex, INDEX));
        };
        input("/s");
        QCOMPARE(candidates(), (QStringList{ "/scast", "/sfcast", "/switch" }));
        QVERIFY(accept("/scast"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/scast"));
        input("mac");
        QVERIFY(accept("macro"));
        const QString prefix = QStringLiteral("macro 起手\n/switch [气点>5] 常");
        input(prefix + "\nmacro 常规循环\n/cast 三环套月", prefix.size());
        QCOMPARE(candidates(), (QStringList{ "常规循环" }));
        QVERIFY(accept("常规循环"));
        QVERIFY(editor.toPlainText().contains("/switch [气点>5] 常规循环\nmacro 常规循环"));
        input("/u");
        QCOMPARE(candidates(), (QStringList{ "/use" }));
        QVERIFY(accept("/use"));
        QTest::keyClick(&editor, Qt::Key_Space);
        QVERIFY(completer->popup()->isVisible());
        QCOMPARE(candidates().size(), 2);
        QVERIFY(candidates().contains("风·灭虚") && candidates().contains("寒崖听籁"));
        input("/use [tbuff:风逝>3] 寒");
        QVERIFY(accept("寒崖听籁"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/use [tbuff:风逝>3] 寒崖听籁"));
        input("/use [skill_cd:风");
        QVERIFY(accept("风·灭虚"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/use [skill_cd:风·灭虚"));
        editor.SetSpecialization(desktop::Specialization::MO_WEN);
        input("/use ");
        QVERIFY(candidates().contains("志介") && !candidates().contains("寒崖听籁"));
        editor.SetSpecialization(desktop::Specialization::TAI_XU);
        input("/cast ");
        const auto catalog = desktop::Describe(desktop::Specialization::TAI_XU);
        QVERIFY(candidates().size() >= static_cast<qsizetype>(catalog.castable.size() - catalog.items.size()));
        QVERIFY(!candidates().contains("使用风腰坠") && !candidates().contains("使用橙武"));
        QVERIFY(!candidates().contains("风·灭虚") && !candidates().contains("寒崖听籁"));
        QVERIFY(!candidates().contains(QStringLiteral("pozhao")));
        for (const auto &candidate : candidates()) {
            const auto BYTES = (QStringLiteral("/cast ") + candidate).toUtf8();
            QVERIFY(rt::MacroCompiler::Compile(std::string_view(BYTES.data(), BYTES.size()), desktop::MacroOptions(desktop::Specialization::TAI_XU)).second.empty());
        }
        input("/cast [buff:");
        QCOMPARE(candidates().size(), static_cast<qsizetype>(desktop::School(desktop::Specialization::TAI_XU).buffs.size()));
        QVERIFY(candidates().contains(QStringLiteral("碎星辰")));
        QVERIFY(!candidates().contains(QStringLiteral("wuwu")));
        input("/cast [qidian>=6&tbuff:叠>=2] wuwu", QStringLiteral("/cast [qidian>=6&tbuff:叠").size());
        QCOMPARE(candidates(), (QStringList{ "叠刃" }));
        QVERIFY(accept("叠刃"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast [qidian>=6&tbuff:叠刃>=2] wuwu"));
        input("/cast [buff:碎星辰] wuwu", QStringLiteral("/cast [buff:碎").size());
        QVERIFY(accept("碎星辰"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast [buff:碎星辰] wuwu"));
        input("/cast [buf:碎星辰] wuwu", QStringLiteral("/cast [buf").size());
        QVERIFY(accept("buff:"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast [buff:碎星辰] wuwu"));
        input("/cast [last_skill:wu] sanhuan", QStringLiteral("/cast [last_skill:wu").size());
        QVERIFY(accept("wuwu"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast [last_skill:wuwu] sanhuan"));
        input("/cast [qidian>=6] wuwu", QStringLiteral("/cast [qidian>=6] wu").size());
        QVERIFY(accept("wuwu"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast [qidian>=6] wuwu"));

        editor.setPlainText(QStringLiteral("/cast [buff:"));
        editor.moveCursor(QTextCursor::End);
        QInputMethodEvent ime;
        ime.setCommitString(QStringLiteral("碎"));
        QCoreApplication::sendEvent(&editor, &ime);
        QVERIFY(completer->popup()->isVisible());
        QCOMPARE(candidates(), (QStringList{ QStringLiteral("碎星辰") }));
        QVERIFY(accept(QStringLiteral("碎星辰")));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast [buff:碎星辰"));
        editor.undo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast [buff:碎"));
        for (const auto &text : { "# /ca", "// /ca", "/switch ", "/cast [qidian>=3", "/cast [buff:碎星辰>2" }) {
            input(QString::fromUtf8(text));
            QVERIFY(!completer->popup()->isVisible());
        }
        input("/cast wu");
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast wuwu"));
        editor.undo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast wu"));
        editor.setPlainText(QStringLiteral("/cast "));
        editor.moveCursor(QTextCursor::End);
        QTest::keyClicks(&editor, "san");
        QVERIFY(completer->popup()->isVisible());
        QCOMPARE(candidates(), (QStringList{ "sanhuan", "sanchai" }));
        QTest::keyClicks(&editor, "huan");
        QVERIFY(!completer->popup()->isVisible());
        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast sanhuan\n"));
        input("/cast wu");
        QTest::keyClick(&editor, Qt::Key_Escape);
        QVERIFY(!completer->popup()->isVisible());
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast wu"));
        input("/cast wu");
        const auto STALE = completer->completionModel()->index(0, 0);
        editor.moveCursor(QTextCursor::Start);
        QVERIFY(!completer->popup()->isVisible());
        QVERIFY(QMetaObject::invokeMethod(completer, "activated", Qt::DirectConnection, Q_ARG(QModelIndex, STALE)));
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast wu"));
        input("/cast wu");
        const auto LOCKED = completer->completionModel()->index(0, 0);
        editor.setReadOnly(true);
        QVERIFY(!completer->popup()->isVisible());
        QVERIFY(QMetaObject::invokeMethod(completer, "activated", Qt::DirectConnection, Q_ARG(QModelIndex, LOCKED)));
        editor.Complete();
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast wu"));
        QVERIFY(!completer->popup()->isVisible());
    }

    void macroItemStatusAndDiagnostics()
    {
        Workbench window;
        window.show();
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *completer = editor->findChild<QCompleter *>("macroCompleter");
        auto *options = window.findChild<SimulationOptions *>();
        options->ShowEquipment();
        auto *panel = window.findChild<EquipmentPanel *>();
        QVERIFY(panel && completer);
        QVERIFY(Wear(panel, 7, "trinkets_49919"));
        QVERIFY(editor->toPlainText().contains("/use [tbuff:风逝>3] 寒崖听籁"));
        auto *status = window.findChild<QLabel *>("macroStatus");
        QVERIFY(status);
        QTRY_VERIFY(status->text().contains("风·灭虚 已启用"));
        QVERIFY(status->text().contains("寒崖听籁 未启用"));
        QVERIFY(Wear(panel, 10, "weapons_47739"));
        QTRY_VERIFY(status->text().contains("寒崖听籁 已启用"));
        Unequip(panel, 10);
        options->findChild<QDialog *>("equipmentDialog")->close();
        const auto suggestion = [&] {
            editor->setPlainText("/use 寒");
            editor->moveCursor(QTextCursor::End);
            editor->Complete();
            return completer->completionModel()->index(0, 0).data().toString();
        };
        QVERIFY(suggestion().contains("未启用"));
        QVERIFY(Wear(panel, 10, "weapons_47739"));
        QVERIFY(suggestion().contains("已启用"));
        editor->setPlainText("/use 风·灭虚\n/use 志介");
        window.findChild<QAction *>("checkMacro")->trigger();
        auto *problems = window.findChild<QTableWidget *>("macroProblems");
        QCOMPARE(problems->rowCount(), 1);
        QVERIFY(problems->item(0, 1)->text().contains("主动装备"));
        editor->setPlainText("/cast 寒崖听籁");
        window.findChild<QAction *>("checkMacro")->trigger();
        QCOMPARE(problems->rowCount(), 1);
        QVERIFY(problems->item(0, 1)->text().contains("/use 寒崖听籁"));

        DebugSimulator debugger;
        QString error;
        debugger.SetOptions(JX3DPS::engine::Scenario("tx"), 160, 42);
        QVERIFY2(debugger.Initialize("/use 寒崖听籁\n/use 风·灭虚", error), qPrintable(error));
        debugger.StepOver();
        QVERIFY(debugger.GetPlayerState().lastStep.contains("未启用 寒崖听籁"));
        debugger.StepOver();
        QVERIFY(debugger.GetPlayerState().lastStep.contains("已使用 风·灭虚"));
        QCOMPARE(debugger.GetPlayerState().lastSkill, QStringLiteral("风·灭虚"));
    }

    void macroProblemsFollowClicksAndKeyboard()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *problems = window.findChild<QTableWidget *>("macroProblems");
        auto *check = window.findChild<QAction *>("checkMacro");
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        auto *status = window.findChild<QLabel *>("macroStatus");
        editor->setPlainText("macro 起手\n/cast 不存在\n/switch 常规\nmacro 常规\n/cast 未知技能\n/cast 三环套月");
        editor->SetAllFolded(true);
        check->trigger();
        QCOMPARE(problems->rowCount(), 2);
        QTRY_VERIFY(problems->isVisible());
        QCOMPARE(editor->textCursor().blockNumber(), 1);
        QVERIFY(!editor->IsFolded(1) && editor->IsFolded(4));
        QTest::mouseClick(problems->viewport(), Qt::LeftButton, {}, problems->visualItemRect(problems->item(1, 1)).center());
        QCOMPARE(editor->textCursor().blockNumber(), 4);
        QVERIFY(!editor->IsFolded(4));
        QTest::keyClick(window.windowHandle(), Qt::Key_F8);
        QCOMPARE(editor->textCursor().blockNumber(), 1);
        QTest::keyClick(window.windowHandle(), Qt::Key_F8, Qt::ShiftModifier);
        QCOMPARE(editor->textCursor().blockNumber(), 4);
        editor->setPlainText("/cast 三环套月");
        QTRY_VERIFY(problems->isHidden());
        QTRY_VERIFY(status->text().contains("通过"));
        editor->appendPlainText("/cast 错误");
        QVERIFY(!status->text().contains("通过"));
        QTest::keyClick(window.windowHandle(), Qt::Key_F8);
        QCOMPARE(editor->textCursor().blockNumber(), 1);
        QCOMPARE(problems->rowCount(), 1);
    }

    void foldMacroSections()
    {
        MacroEditor editor;
        editor.resize(460, 260);
        editor.show();
        const auto plainWidth = editor.LineNumberAreaWidth();
        const QString source = QStringLiteral("macro 起手\n/use 风·灭虚\n/switch 循环\n\nmacro 循环\n"
                                              "/cast [气点>5] 无我无剑\n/cast 三环套月");
        editor.setPlainText(source);
        editor.SetBreakpoint(3, true);
        editor.moveCursor(QTextCursor::End);
        QCoreApplication::processEvents();
        QVERIFY(editor.HasFoldRegions());
        QVERIFY(editor.LineNumberAreaWidth() > plainWidth);
        auto *gutter = editor.findChild<QWidget *>("lineNumberArea");
        QVERIFY(gutter);
        const auto block = [&](int line) { return editor.document()->findBlockByNumber(line - 1); };
        const auto y = [&](int line) { return editor.cursorRect(QTextCursor(block(line))).center().y(); };
        const int before = y(5);
        QTest::mouseClick(gutter, Qt::LeftButton, {}, QPoint(gutter->width() - 8, y(1)));
        QVERIFY(editor.IsFolded(1));
        QVERIFY(block(1).isVisible() && !block(2).isVisible() && !block(4).isVisible() && block(5).isVisible());
        QVERIFY(y(5) < before);
        QTest::mouseClick(gutter, Qt::LeftButton, {}, QPoint(9, y(6)));
        QVERIFY(editor.HasBreakpoint(6));
        QVERIFY(editor.HasBreakpoint(3));
        QVERIFY(!editor.HasBreakpoint(1));
        editor.SetAllFolded(true);
        QVERIFY(editor.IsFolded(1) && editor.IsFolded(5));
        QVERIFY(editor.textCursor().block().isVisible());
        QCOMPARE(editor.toPlainText(), source);
        QVERIFY(!editor.document()->isModified());
        QVERIFY(!editor.document()->isUndoAvailable());
        editor.SetCurrentDebugLine(6);
        QVERIFY(!editor.IsFolded(5) && editor.IsFolded(1));
        QVERIFY(block(6).isVisible());
        QCOMPARE(editor.GetCurrentDebugLine(), 6);
        editor.ClearCurrentDebugLine();
        editor.SetAllFolded(false);
        QCOMPARE(y(5), before);
        editor.ToggleFold(5);
        QTextCursor edit(editor.document());
        edit.insertText("# 前置说明\n");
        QVERIFY(editor.IsFolded(6));
        QVERIFY(editor.HasBreakpoint(7));
        editor.undo();
        QVERIFY(editor.IsFolded(5));
        QCOMPARE(editor.toPlainText(), source);
        editor.setPlainText("/cast 三环套月\n/cast 无我无剑");
        QVERIFY(!editor.HasFoldRegions() && block(2).isVisible());
        QCOMPARE(editor.LineNumberAreaWidth(), plainWidth);
    }

    void macroNavigationWhileEditing()
    {
        Workbench window;
        window.show();
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *nav = window.findChild<QComboBox *>("macroNavigator");
        editor->setPlainText(QStringLiteral("# 注释\n/switch 常规\nmacro 常规\n/cast 未写完\n/cast 三环套月\nmacro 爆发\n/use 风·灭虚"));
        window.findChild<QAction *>("checkMacro")->trigger();
        QVERIFY(!editor->GetSyntaxErrors().isEmpty());
        QVERIFY(nav->isVisible());
        QCOMPARE(nav->count(), 3);
        QCOMPARE(nav->itemText(0), QStringLiteral("起始段"));
        QCOMPARE(nav->itemData(1).toInt(), 3);
        editor->ToggleFold(6);
        QSignalSpy changed(editor, &MacroEditor::SectionsChanged);
        QTextCursor edit(editor->document()->findBlockByNumber(3));
        edit.movePosition(QTextCursor::EndOfBlock);
        edit.insertText("字");
        editor->undo();
        QCOMPARE(changed.size(), 0);
        QVERIFY(editor->IsFolded(6));
        edit = QTextCursor(editor->document()->findBlockByNumber(2));
        edit.movePosition(QTextCursor::EndOfBlock);
        edit.insertText("循环");
        QCOMPARE(nav->itemText(1), QStringLiteral("常规循环"));
        QVERIFY(editor->IsFolded(6));
        edit.insertText("\n# 说明");
        QCOMPARE(nav->itemData(2).toInt(), 7);
        QVERIFY(editor->IsFolded(7));
        editor->undo();
        QCOMPARE(nav->itemData(2).toInt(), 6);
        editor->setPlainText(QStringLiteral("# 不是起始段\nmacro 空段\n"));
        QCOMPARE(nav->count(), 1);
        QVERIFY(!editor->HasFoldRegions());
        editor->moveCursor(QTextCursor::End);
        editor->insertPlainText("/cast 三环套月");
        QVERIFY(editor->HasFoldRegions());
        editor->undo();
        QVERIFY(!editor->HasFoldRegions());
        editor->setPlainText(QStringLiteral("/cast 三环套月"));
        QVERIFY(nav->isHidden());
    }

    void findAndNavigateFoldedMacro()
    {
        Workbench window;
        window.show();
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *navigator = window.findChild<QComboBox *>("macroNavigator");
        auto *search = window.findChild<MacroSearchBar *>();
        const auto source = QStringLiteral("macro 起手\n/use 风·灭虚\n/switch 常规\nmacro 常规\n/cast 三环套月");
        editor->setPlainText(source);
        window.findChild<QAction *>("checkMacro")->trigger();
        window.findChild<QAction *>("collapseMacros")->trigger();
        QVERIFY(editor->IsFolded(1) && editor->IsFolded(4));
        search->Open();
        search->findChild<QLineEdit *>("macroSearchQuery")->setText("三环套月");
        search->Find();
        QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("三环套月"));
        QVERIFY(editor->IsFolded(1) && !editor->IsFolded(4));
        search->Close();
        QVERIFY(QMetaObject::invokeMethod(navigator, "activated", Q_ARG(int, 0)));
        QVERIFY(!editor->IsFolded(1));
        QCOMPARE(editor->toPlainText(), source);
        editor->setPlainText("macro 起手\n/cast 不存在\nmacro 常规\n/cast 三环套月");
        editor->SetAllFolded(true);
        window.findChild<QAction *>("checkMacro")->trigger();
        auto *errors = window.findChild<QTableWidget *>("macroProblems");
        QCOMPARE(errors->rowCount(), 1);
        emit errors->cellActivated(0, 1);
        QVERIFY(!editor->IsFolded(1) && editor->IsFolded(3));
        QCOMPARE(editor->textCursor().blockNumber(), 1);
    }

    void foldingKeepsSourceLinesAndScrolling()
    {
        MacroEditor editor;
        editor.resize(300, 160);
        editor.show();
        const auto source = QStringLiteral("macro 起手\n") + QStringLiteral("/cast [气点>5] 无我无剑\n").repeated(80)
                            + QStringLiteral("macro 常规\n/cast 三环套月");
        editor.setPlainText(source);
        editor.SetBreakpoint(83, true);
        QTRY_VERIFY(editor.verticalScrollBar()->maximum() > 0);
        editor.ToggleFold(1);
        QTRY_COMPARE(editor.verticalScrollBar()->maximum(), 0);
        editor.setLineWrapMode(QPlainTextEdit::NoWrap);
        editor.resize(310, 150);
        QCoreApplication::processEvents();
        QVERIFY(editor.IsFolded(1));
        QVERIFY(!editor.document()->findBlockByNumber(80).isVisible());
        auto *gutter = editor.findChild<QWidget *>("lineNumberArea");
        const auto last = editor.document()->findBlockByNumber(82);
        const auto pos = editor.cursorRect(QTextCursor(last)).center();
        QVERIFY(editor.viewport()->rect().contains(pos));
        QTest::mouseClick(gutter, Qt::LeftButton, {}, QPoint(9, pos.y()));
        QVERIFY(editor.GetBreakpoints().isEmpty());
        editor.SetCurrentDebugLine(56);
        QVERIFY(!editor.IsFolded(1));
        QTRY_VERIFY(editor.verticalScrollBar()->maximum() > 0);
        QVERIFY(editor.viewport()->rect().intersects(editor.cursorRect(QTextCursor(editor.document()->findBlockByNumber(55)))));
        QCOMPARE(editor.toPlainText(), source);
        editor.ClearCurrentDebugLine();
        editor.ToggleFold(1);
        editor.moveCursor(QTextCursor::Start);
        editor.moveCursor(QTextCursor::EndOfBlock);
        QTest::keyClick(&editor, Qt::Key_Return);
        QVERIFY(!editor.IsFolded(1));
        QVERIFY(editor.textCursor().block().isVisible());
    }

    void switchPathRecordsTransitions()
    {
        DebugSimulator sim;
        sim.SetOptions(JX3DPS::engine::Scenario("tx"), 4800, 42);
        QString error;
        const QString source = QStringLiteral("macro 起手\n/switch [气点<0] 常规\n/switch 过渡\n"
                                              "macro 过渡\n/switch 常规\nmacro 常规\n/cast 三环套月");
        QVERIFY2(sim.Initialize(source, error), qPrintable(error));
        QVERIFY(sim.SetBreakpoint(7));
        sim.Continue();
        const auto info = sim.GetPlayerState();
        QCOMPARE(info.switchCount, 2u);
        QCOMPARE(info.macroPath.size(), 3);
        QCOMPARE(info.macroPath[0].name, QStringLiteral("起手"));
        QCOMPARE(info.macroPath[1].name, QStringLiteral("过渡"));
        QCOMPARE(info.macroPath[1].sourceLine, 3);
        QCOMPARE(info.macroPath[2].sourceLine, 5);
        QCOMPARE(info.macroPath[2].frame, 0);
        QCOMPARE(info.macroPath.last().name, info.currentMacro);
        QVERIFY(sim.Initialize(QStringLiteral("macro 甲\n/switch [last_skill:三环套月] 乙\n/cast 三环套月\n"
                                             "macro 乙\n/switch [last_skill:三柴剑法] 甲\n/cast 三柴剑法"), error));
        while (!sim.IsFinished()) sim.Continue();
        const auto repeated = sim.GetPlayerState();
        QVERIFY(repeated.switchCount > MacroPathLimit);
        QCOMPARE(repeated.macroPath.size(), MacroPathLimit);
        QCOMPARE(repeated.macroPath.last().name, repeated.currentMacro);
        for (int i = 1; i < repeated.macroPath.size(); ++i) {
            QVERIFY(repeated.macroPath[i].name != repeated.macroPath[i - 1].name);
            QVERIFY(repeated.macroPath[i].frame >= repeated.macroPath[i - 1].frame);
        }
        sim.Reset();
        QVERIFY(sim.GetPlayerState().macroPath.isEmpty());
        QVERIFY(sim.Initialize("/cast 三环套月", error));
        QVERIFY(sim.GetPlayerState().macroPath.isEmpty());
    }

    void namedMacroNavigationAndDebugging()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *nav = window.findChild<QComboBox *>("macroNavigator");
        auto *check = window.findChild<QAction *>("checkMacro");
        auto *session = window.findChild<DebugSession *>();
        QVERIFY(editor && nav && check && session);
        auto *options = window.findChild<SimulationOptions *>();
        options->ShowEquipment();
        QVERIFY(Wear(options->findChild<EquipmentPanel *>(), 7, "trinkets_" + QString::number(49919)));
        options->findChild<QDialog *>("equipmentDialog")->close();
        QVERIFY(options->IsItemEnabled("风·灭虚"));
        QVERIFY(nav->isHidden());
        const QString source = QStringLiteral("macro 起手\n/use 风·灭虚\n/switch [buff:风·灭虚] 常规循环\n\n"
                                              "macro 常规循环\n/cast 三环套月");
        editor->setPlainText(source);
        editor->SetBreakpoint(6, true);
        check->trigger();
        QTRY_VERIFY(nav->isVisible());
        QCOMPARE(nav->count(), 2);
        QCOMPARE(nav->currentText(), QStringLiteral("起手"));
        QVERIFY(QMetaObject::invokeMethod(nav, "activated", Q_ARG(int, 1)));
        QCOMPARE(editor->textCursor().blockNumber(), 4);
        QCOMPARE(nav->currentText(), QStringLiteral("常规循环"));
        QCOMPARE(editor->toPlainText(), source);
        editor->moveCursor(QTextCursor::Start);
        QCOMPARE(nav->currentText(), QStringLiteral("起手"));
        auto *toggle = window.findChild<QToolButton *>("debugButton");
        toggle->click();
        auto *path = window.findChild<QLabel *>("macroSwitchPath");
        QVERIFY(path && !path->isVisible());
        editor->ToggleFold(5);
        auto *run = window.findChild<QToolButton *>("debugContinueButton");
        run->click();
        QTRY_COMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(session->GetDebugInfo().currentMacro, QStringLiteral("常规循环"));
        QCOMPARE(session->GetDebugInfo().lineNumber, 6);
        QVERIFY(session->GetDebugInfo().lastStep.contains("切换"));
        QVERIFY(path->isVisible() && !editor->IsFolded(5));
        QCOMPARE(path->text(), QStringLiteral("起手 → 常规循环"));
        QVERIFY(path->toolTip().contains("第 3 行"));
        QVERIFY(QMetaObject::invokeMethod(editor, "CheckSyntax", Qt::DirectConnection));
        QCOMPARE(nav->currentText(), QStringLiteral("常规循环"));
        QVERIFY(!nav->isEnabled());
        window.findChild<QToolButton *>("debugRestartButton")->click();
        QCOMPARE(session->GetDebugInfo().currentMacro, QStringLiteral("起手"));
        QCOMPARE(path->text(), QStringLiteral("起手"));
        QCOMPARE(nav->currentText(), QStringLiteral("起手"));
        QCOMPARE(session->GetDebugInfo().lineNumber, 2);
        toggle->click();
        QVERIFY(nav->isEnabled());
        QVERIFY(!path->isVisible() && path->text().isEmpty());
        editor->setPlainText("macro 起手\n/switch 不存在");
        check->trigger();
        auto *problems = window.findChild<QTableWidget *>("macroProblems");
        QCOMPARE(problems->rowCount(), 1);
        QCOMPARE(problems->item(0, 0)->text(), QStringLiteral("2"));
        QVERIFY(problems->item(0, 1)->text().contains("找不到目标宏"));
    }

    void convertLegacyItemCommands()
    {
        Workbench window;
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *convert = window.findChild<QAction *>("convertItemCommands");
        QVERIFY(editor && convert && !convert->isVisible());
        const QString source = QStringLiteral("# /cast 使用风腰坠\n  /cast\t使用风腰坠  \n/cast [tbuff:风逝>3] 使用橙武\n"
                                              "/fcast 使用橙武\n/scast 使用风腰坠\n/cast 三环套月");
        editor->setPlainText(source);
        editor->SetBreakpoint(3, true);
        QTRY_VERIFY(convert->isVisible());
        convert->trigger();
        QCOMPARE(editor->toPlainText(), QStringLiteral("# /cast 使用风腰坠\n  /use\t风·灭虚  \n/use [tbuff:风逝>3] 寒崖听籁\n"
                                                       "/fcast 使用橙武\n/scast 使用风腰坠\n/cast 三环套月"));
        QVERIFY(editor->HasBreakpoint(3));
        QTRY_VERIFY(!convert->isVisible());
        editor->undo();
        QCOMPARE(editor->toPlainText(), source);
        QVERIFY(editor->HasBreakpoint(3));
    }

    void macroSearchAndReplace()
    {
        QWidget        host;
        CodeEditor     editor(&host);
        MacroSearchBar search(&editor, &host);
        host.show();
        auto         *query       = search.findChild<QLineEdit *>("macroSearchQuery");
        auto         *replacement = search.findChild<QLineEdit *>("macroReplacement");
        auto         *words       = search.findChild<QCheckBox *>("macroSearchWords");
        auto         *match_case  = search.findChild<QCheckBox *>("macroSearchCase");
        auto         *all         = search.findChild<QPushButton *>("macroReplaceAll");
        auto         *one         = search.findChild<QPushButton *>("macroReplaceOne");
        const auto   *status      = search.findChild<QLabel *>("macroSearchStatus");
        const QString SOURCE      = QStringLiteral("/cast wuwu\n/cast WUWU\n/cast wuwu_extra\n# buff:玄门\n/cast wuwu");
        editor.setPlainText(SOURCE);
        editor.SetBreakpoint(2, true);
        editor.SetBreakpoint(5, true);
        search.Open(true);
        query->setText(QStringLiteral("wuwu"));
        QVERIFY(status->text().contains(QStringLiteral("4 处匹配")));
        words->setChecked(true);
        QVERIFY(status->text().contains(QStringLiteral("3 处匹配")));
        match_case->setChecked(true);
        QVERIFY(status->text().contains(QStringLiteral("2 处匹配")));
        search.Find();
        QCOMPARE(editor.textCursor().blockNumber(), 0);
        QCOMPARE(editor.textCursor().selectedText(), QStringLiteral("wuwu"));
        search.Find();
        QCOMPARE(editor.textCursor().blockNumber(), 4);
        search.Find();
        QCOMPARE(editor.textCursor().blockNumber(), 0);
        QVERIFY(status->text().contains(QStringLiteral("已循环查找")));
        search.Find(true);
        QCOMPARE(editor.textCursor().blockNumber(), 4);
        replacement->setText(QStringLiteral("sanhuan"));
        all->click();
        QCOMPARE(editor.toPlainText(), QStringLiteral("/cast sanhuan\n/cast WUWU\n/cast wuwu_extra\n# buff:玄门\n/cast sanhuan"));
        QVERIFY(editor.HasBreakpoint(2) && editor.HasBreakpoint(5));
        QVERIFY(status->text().contains(QStringLiteral("已替换 2")));
        editor.undo();
        QCOMPARE(editor.toPlainText(), SOURCE);
        QVERIFY(editor.HasBreakpoint(2) && editor.HasBreakpoint(5));
        editor.redo();
        QVERIFY(editor.toPlainText().startsWith(QStringLiteral("/cast sanhuan")));
        editor.undo();
        query->setText(QStringLiteral("玄门"));
        replacement->clear();
        search.Find();
        one->click();
        QVERIFY(!editor.toPlainText().contains(QStringLiteral("玄门")));
        editor.undo();
        QCOMPARE(editor.toPlainText(), SOURCE);
        query->setText(QStringLiteral("wuwu"));
        replacement->setText(QStringLiteral("wuwuwuwu"));
        all->click();
        QVERIFY(status->text().contains(QStringLiteral("已替换 2")));
        editor.undo();
        QCOMPARE(editor.toPlainText(), SOURCE);
        auto cursor = editor.textCursor();
        cursor.clearSelection();
        cursor.movePosition(QTextCursor::Start);
        editor.setTextCursor(cursor);
        one->click(); // A non-matching selection first locates, rather than replaces.
        QCOMPARE(editor.toPlainText(), SOURCE);
        QCOMPARE(editor.textCursor().selectedText(), QStringLiteral("wuwu"));
        editor.setReadOnly(true);
        QVERIFY(!one->isEnabled() && !all->isEnabled() && !replacement->isEnabled());
        QVERIFY(status->text().contains(QStringLiteral("锁定")));
        search.Find();
        QCOMPARE(editor.textCursor().blockNumber(), 4);
        all->click();
        QTest::keyClick(replacement, Qt::Key_Return);
        QCOMPARE(editor.toPlainText(), SOURCE);
        editor.setReadOnly(false);
        QVERIFY(all->isEnabled());
        query->clear();
        QVERIFY(!all->isEnabled());
        query->setText(QStringLiteral("[buff:"));
        QVERIFY(status->text().contains(QStringLiteral("0 处匹配")));
        query->setText(QStringLiteral("wuwu"));
        editor.SetCurrentDebugLine(2);
        QVERIFY(editor.extraSelections().size() >= 3);
        search.Close();
        QCOMPARE(editor.GetCurrentDebugLine(), 2);
        QVERIFY(editor.extraSelections().size() < 3);
        editor.setPlainText(QStringLiteral("renjian renjian_suixing 人剑合一·DOT 人剑合一"));
        search.Open();
        query->setText(QStringLiteral("renjian"));
        QVERIFY(status->text().contains(QStringLiteral("1 处匹配")));
        query->setText(QStringLiteral("人剑合一"));
        QVERIFY(status->text().contains(QStringLiteral("1 处匹配")));
        editor.setPlainText(QStringLiteral("wuwu ").repeated(1100));
        query->setText(QStringLiteral("wuwu"));
        QVERIFY(status->text().contains(QStringLiteral("1100 处匹配")));
        QVERIFY(status->text().contains(QStringLiteral("1000 处")));
        QVERIFY(editor.extraSelections().size() <= 1002);
    }

    void builtinMacroCheckerAndCustomValidator()
    {
        CodeEditor editor;
        editor.setPlainText(QStringLiteral("/unknown"));
        editor.SetSyntaxCheckEnabled(true);
        QCOMPARE(editor.GetSyntaxErrors().size(), 1);
        QCOMPARE(editor.GetSyntaxErrors().front().severity, SyntaxError::SYNTAX_ERROR);

        editor.SetSyntaxType(CodeEditor::J_X3_MACRO);
        editor.SetSyntaxValidator([](const QString &source) {
            return QList<SyntaxError>{ SyntaxError(1, 0, source.size(), SyntaxError::WARNING, QStringLiteral("custom")) };
        });
        QCOMPARE(editor.GetSyntaxErrors().front().message, QStringLiteral("custom"));
        editor.SetSyntaxType(CodeEditor::CPP);
        QCOMPARE(editor.GetSyntaxErrors().front().severity, SyntaxError::WARNING);
        editor.SetSyntaxValidator({});
        editor.SetSyntaxCheckEnabled(false);
        editor.SetSyntaxCheckEnabled(true);
        QVERIFY(editor.GetSyntaxErrors().isEmpty());
        editor.SetSyntaxType(CodeEditor::J_X3_MACRO);
        QCOMPARE(editor.GetSyntaxErrors().size(), 1);
        QCOMPARE(editor.GetSyntaxErrors().front().severity, SyntaxError::SYNTAX_ERROR);
    }

    void searchShortcutsStayInContext()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *search = window.findChild<MacroSearchBar *>();
        auto *query = window.findChild<QLineEdit *>("macroSearchQuery");
        editor->setPlainText("/cast 三环套月\n/cast 三柴剑法\n/cast 三环套月");
        search->Open();
        QTRY_VERIFY(query->width() >= 145);
        query->setText("三环套月");
        QTest::keyClick(query, Qt::Key_Return);
        QCOMPARE(editor->textCursor().blockNumber(), 0);
        QTest::keyClick(query, Qt::Key_Return, Qt::ShiftModifier);
        QCOMPARE(editor->textCursor().blockNumber(), 2);
        QTest::keyClick(query, Qt::Key_Return, Qt::ShiftModifier);
        QCOMPARE(editor->textCursor().blockNumber(), 0);
        query->setText("不存在");
        QVERIFY(!search->findChild<QPushButton *>("macroSearchNext")->isEnabled());
        QVERIFY(!search->findChild<QPushButton *>("macroSearchPrevious")->isEnabled());
        editor->setFocus();
        QTest::keyClick(editor, Qt::Key_Escape);
        QVERIFY(search->isHidden());
        window.findChild<QPushButton *>("nav_settings")->click();
        QTest::keyClick(window.windowHandle(), Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(window.findChild<QLineEdit *>("searchSettings")->hasFocus());
        QVERIFY(search->isHidden());
        QTest::keyClick(window.windowHandle(), Qt::Key_F3);
        QVERIFY(search->isHidden());
    }

    void workbenchEditorTools()
    {
        Workbench window;
        window.show();
        auto         *editor      = window.findChild<MacroEditor *>("macroEditor");
        auto         *search      = window.findChild<MacroSearchBar *>();
        auto         *session     = window.findChild<DebugSession *>();
        auto         *query       = search->findChild<QLineEdit *>("macroSearchQuery");
        auto         *replacement = search->findChild<QLineEdit *>("macroReplacement");
        auto         *all         = search->findChild<QPushButton *>("macroReplaceAll");
        const QString SOURCE = QStringLiteral("# Tai Xu macro\n/cast [buff:碎星辰&qidian>=6] wuwu\n/cast [qidian>=8] "
                                              "wuwu\n/cast bahuang\n/cast sanhuan");
        editor->setPlainText(SOURCE);
        editor->SetBreakpoint(2, true);
        window.findChild<QAction *>("replaceMacro")->trigger();
        QVERIFY(search->isVisible());
        query->setText(QStringLiteral("wuwu"));
        replacement->setText(QStringLiteral("无我无剑"));
        search->Find();
        QCoreApplication::processEvents();
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                       QStringLiteral("-macro-search.png")));
        }
        window.findChild<QToolButton *>("debugButton")->setChecked(true);
        emit window.findChild<SimulationToolbar *>()->StartSimulationClicked();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QVERIFY(!all->isEnabled());
        QVERIFY(!window.findChild<QAction *>("completeMacro")->isEnabled());
        search->Find();
        QVERIFY(editor->textCursor().hasSelection());
        QCOMPARE(editor->GetCurrentDebugLine(), 2);
        session->Stop();
        QVERIFY(all->isEnabled());
        all->click();
        QVERIFY(editor->toPlainText().contains(QStringLiteral("无我无剑")));
        editor->undo();
        QCOMPARE(editor->toPlainText(), SOURCE);
        QVERIFY(editor->HasBreakpoint(2));
        search->Close();
        editor->setPlainText(
            QStringLiteral("# Complete a buff name\n/cast [buff:碎] wuwu\n/cast bahuang\n/cast sanhuan"));
        auto cursor = editor->textCursor();
        cursor.setPosition(editor->toPlainText().indexOf(QStringLiteral("buff:碎")) + QStringLiteral("buff:碎").size());
        editor->setTextCursor(cursor);
        QCoreApplication::processEvents();
        window.findChild<QAction *>("completeMacro")->trigger();
        const auto *completer = editor->findChild<QCompleter *>("macroCompleter");
        QVERIFY(completer->popup()->isVisible());
        QCoreApplication::processEvents();
        QVERIFY(completer->popup()->isVisible());
        const auto caret        = editor->viewport()->mapToGlobal(editor->cursorRect().bottomLeft());
        const auto POPUP_ORIGIN = completer->popup()->mapToGlobal(QPoint{});
        const auto AVAILABLE    = editor->screen()->availableGeometry();
        const auto POPUP_X =
            qBound(AVAILABLE.left(), caret.x(), qMax(AVAILABLE.left(), AVAILABLE.right() - completer->popup()->width() + 1));
        QVERIFY(std::abs(POPUP_ORIGIN.x() - POPUP_X) < 10);
        QVERIFY(std::abs(POPUP_ORIGIN.y() - caret.y()) < 10);
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            auto     screenshot = window.grab();
            QPainter painter(&screenshot);
            painter.drawPixmap(completer->popup()->mapToGlobal(QPoint{}) - window.mapToGlobal(QPoint{}),
                               completer->popup()->grab());
            painter.end();
            QVERIFY(screenshot.save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                    QStringLiteral("-macro-completion.png")));
        }
        completer->popup()->hide();
        QVERIFY(window.close());
    }

    void macroStepObservations()
    {
        DebugSimulator debugger;
        QString        error;
        const QString  SOURCE =
            QStringLiteral("# source mapping\n/cast [qidian<1&energy>0|qidian>=6] wuwu\n/cast sanhuan");
        debugger.SetOptions(JX3DPS::engine::Scenario("tx"), 16000, 7);
        QVERIFY2(debugger.Initialize(SOURCE, error), qPrintable(error));
        QVERIFY(debugger.SetBreakpoint(2));
        debugger.Continue();
        QVERIFY(debugger.TakeMacroSteps().isEmpty());
        debugger.StepInto();
        QVERIFY(debugger.GetPlayerState().condition.startsWith(QStringLiteral("下一条件预览")));
        QVERIFY(debugger.GetPlayerState().lastStep.isEmpty());
        debugger.StepInto();
        auto steps = debugger.TakeMacroSteps();
        QCOMPARE(steps.size(), 1);
        QCOMPARE(steps[0].line, 2);
        QCOMPARE(steps[0].expression, QStringLiteral("qidian<1"));
        QVERIFY(steps[0].details.contains(QStringLiteral("10 < 1")));
        QVERIFY(steps[0].details.contains(QStringLiteral("短路求值")));
        QCOMPARE(steps[0].outcome, QStringLiteral("不成立"));
        const auto EXECUTED = debugger.GetPlayerState().lastStep;
        QVERIFY(!EXECUTED.isEmpty());
        QVERIFY(debugger.TakeMacroSteps().isEmpty());
        QCOMPARE(debugger.GetPlayerState().lastStep, EXECUTED);
        debugger.StepOver();
        steps = debugger.TakeMacroSteps();
        QCOMPARE(steps.size(), 2);
        QCOMPARE(steps[0].expression, QStringLiteral("qidian>=6"));
        QCOMPARE(steps[1].kind, MacroStepKind::ACTION);
        QCOMPARE(steps[1].outcome, QStringLiteral("成功"));
        QVERIFY(debugger.GetPlayerState().lastStep.contains(QStringLiteral("成功")));
        debugger.SetBreakpoint(2, false);
        debugger.Continue(1000000);
        QVERIFY(debugger.IsFinished());
        steps = debugger.TakeMacroSteps();
        QCOMPARE(steps.size(), MacroStepHistoryLimit);
        QVERIFY(steps.front().ordinal > 1);
        for (int i = 1; i < steps.size(); ++i) {
            QCOMPARE(steps[i].ordinal, steps[i - 1].ordinal + 1);
        }
        debugger.Reset();
        QVERIFY(debugger.TakeMacroSteps().isEmpty());
        QVERIFY(debugger.GetPlayerState().lastStep.isEmpty());
        QVERIFY(debugger.Initialize(QStringLiteral("/cast wuwu"), error));
        debugger.StepOver();
        QCOMPARE(debugger.TakeMacroSteps().front().ordinal, quint64(1));
    }

    void macroStepHistory()
    {
        MacroTracePanel panel;
        panel.Reset(QStringLiteral("/cast wuwu\n/cast sanhuan"));
        MacroSteps steps;
        for (int i = 1; i <= 3000; ++i) {
            MacroStep step;
            step.ordinal    = i;
            step.frame      = i;
            step.line       = 2;
            step.kind       = ((i % 2) != 0) ? MacroStepKind::ACTION : MacroStepKind::CONDITION;
            step.passed     = i % 3 == 0;
            step.expression = QStringLiteral("/cast sanhuan");
            step.outcome    = step.passed ? QStringLiteral("成功") : QStringLiteral("受阻");
            step.details    = QStringLiteral("distance, \"range\" > 4");
            steps.append(step);
        }
        panel.Append(steps);
        auto       *table  = panel.findChild<QTableView *>("macroSteps");
        auto       *scope  = panel.findChild<QComboBox *>("macroStepScope");
        auto       *search = panel.findChild<QLineEdit *>("macroStepSearch");
        const auto *status = panel.findChild<QLabel *>("macroStepStatus");
        auto       *locate = panel.findChild<QPushButton *>("locateMacroStep");
        QCOMPARE(table->model()->rowCount(), MacroStepHistoryLimit);
        QCOMPARE(table->model()->index(0, 0).data().toULongLong(), quint64(953));
        QVERIFY(status->text().contains(QStringLiteral("已淘汰 952 条旧记录")));
        scope->setCurrentIndex(3);
        QCOMPARE(table->model()->rowCount(), MacroStepHistoryLimit / 2);
        for (int i = 0; i < table->model()->rowCount(); ++i) {
            QCOMPARE(table->model()->index(i, 3).data().toString(), QStringLiteral("动作"));
        }
        scope->setCurrentIndex(1);
        for (int i = 0; i < table->model()->rowCount(); ++i) {
            QCOMPARE(table->model()->index(i, 5).data().toString(), QStringLiteral("受阻"));
        }
        search->setText(QStringLiteral("missing"));
        QCOMPARE(table->model()->rowCount(), 0);
        search->setText(QStringLiteral("distance"));
        QVERIFY(table->model()->rowCount() > 0);
        QSignalSpy navigation(&panel, &MacroTracePanel::SourceRequested);
        table->selectRow(0);
        locate->click();
        QCOMPARE(navigation.count(), 1);
        QCOMPARE(navigation[0][0].toString(), QStringLiteral("/cast wuwu\n/cast sanhuan"));
        QCOMPARE(navigation[0][1].toInt(), 2);
        const QTemporaryDir DIRECTORY;
        QString             error;
        const auto          PATH = DIRECTORY.filePath(QStringLiteral("steps.csv"));
        QVERIFY2(panel.ExportCsv(PATH, error), qPrintable(error));
        QFile file(PATH);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto BYTES = file.readAll();
        QCOMPARE(BYTES.count('\n'), table->model()->rowCount() + 1);
        QVERIFY(BYTES.contains("distance, \"\"range\"\" > 4"));
        QVERIFY(!BYTES.contains("\"Accepted\""));
        scope->setCurrentIndex(0);
        search->clear();
        panel.findChild<QCheckBox *>()->setChecked(false);
        table->selectRow(100);
        const auto SELECTED_ORDINAL = table->model()->index(table->currentIndex().row(), 0).data().toULongLong();
        auto       next             = steps.back();
        next.ordinal                = 3001;
        panel.Append({ next });
        QCOMPARE(table->model()->rowCount(), MacroStepHistoryLimit);
        QCOMPARE(table->model()->index(table->currentIndex().row(), 0).data().toULongLong(), SELECTED_ORDINAL);
        panel.findChild<QCheckBox *>()->setChecked(true);
        QCOMPARE(table->model()->index(table->currentIndex().row(), 0).data().toULongLong(), quint64(3001));
        panel.Reset();
        QCOMPARE(table->model()->rowCount(), 0);
        QVERIFY(!locate->isEnabled());
    }

    void workbenchMacroSteps()
    {
        Workbench window;
        window.show();
        auto       *editor    = window.findChild<CodeEditor *>("macroEditor");
        auto       *session   = window.findChild<DebugSession *>();
        auto       *toolbar   = window.findChild<SimulationToolbar *>();
        auto       *panel     = window.findChild<MacroTracePanel *>();
        auto       *table     = panel->findChild<QTableView *>("macroSteps");
        const auto *inspector = window.findChild<QTextBrowser *>("debugInspector");
        editor->setPlainText(QStringLiteral("# Explain conditions and blocked casts\n/cast "
                                            "[qidian<1&energy>0|qidian>=6] wuwu\n/cast bahuang\n/cast sanhuan"));
        window.findChild<QToolButton *>("debugButton")->setChecked(true);
        emit toolbar->StartSimulationClicked();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(table->model()->rowCount(), 0);
        session->StepOver();
        QCOMPARE(table->model()->rowCount(), 3);
        session->StepOut();
        QVERIFY(table->model()->rowCount() >= 6);
        QVERIFY(inspector->toPlainText().contains(QStringLiteral("上一步执行结果")));
        QVERIFY(inspector->toPlainText().contains(QStringLiteral("公共冷却")));
        window.findChild<QTabWidget *>("debugTabs")->setCurrentWidget(panel);
        table->selectRow(0);
        panel->findChild<QPushButton *>("locateMacroStep")->click();
        QCOMPARE(editor->textCursor().blockNumber(), 1);
        table->selectRow(table->model()->rowCount() - 1);
        QCoreApplication::processEvents();
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                       QStringLiteral("-macro-steps.png")));
        }
        session->Stop();
        QVERIFY(table->model()->rowCount() > 0);
        editor->setPlainText(QStringLiteral("# edited\n/cast sanhuan"));
        const auto CURSOR = editor->textCursor().position();
        panel->findChild<QPushButton *>("locateMacroStep")->click();
        QCOMPARE(editor->textCursor().position(), CURSOR);
        QVERIFY(window.findChild<QLabel *>("simulationResult")->text().contains(QStringLiteral("先前的宏")));
        emit toolbar->StartSimulationClicked();
        QCOMPARE(table->model()->rowCount(), 0);
        session->StepOver();
        QCOMPARE(table->model()->index(0, 0).data().toULongLong(), quint64(1));
        session->Stop();
        QVERIFY(window.close());
    }

    void buffCoverageMath()
    {
        BuffTrace trace;
        trace.Reset(100);
        const BuffEvents INITIAL{
            { 0, 0, 0, false, "self", 1, 64, 0, true },
            { 0, 0, 0, true, "target", 3, 32, 16 }
        };
        trace.Append(INITIAL);
        trace.Observe(0);
        QCOMPARE(trace.Coverage()[0].activeFrames, qint64(0));
        trace.Observe(16);
        QCOMPARE(trace.Coverage()[0].activeFrames, qint64(16));
        trace.Append({
            { 16, 1, 0, false, "self", 3, 64, 0  },
            { 16, 2, 0, false, "self", 2, 80, 0  },
            { 32, 3, 0, false, "self", 2, 96, 0  },
            { 48, 4, 0, false, "self", 2, 96, 64 }
        });
        trace.Observe(64);
        auto coverage = trace.Coverage();
        QCOMPARE(coverage[0].activeFrames, qint64(64));
        QCOMPARE(coverage[0].stackFrames, qint64(112));
        QCOMPARE(coverage[0].peakStacks, 3);
        QCOMPARE(coverage[0].changes, 4);
        QCOMPARE(coverage[0].intervals,
                 QVector<BuffInterval>({
                     { 0,  16, 1 },
                     { 16, 64, 2 }
        }));
        QCOMPARE(coverage[1].activeFrames, qint64(32));
        QCOMPARE(coverage[1].stackFrames, qint64(96));
        QCOMPARE(trace.Changes()[0].kind, QStringLiteral("初始"));
        QCOMPARE(trace.Changes()[4].kind, QStringLiteral("刷新"));
        QCOMPARE(trace.Changes()[5].kind, QStringLiteral("计时更新"));
        trace.Append({
            { 64, 5, 0, false, "self",   0, 0,   0  },
            { 64, 6, 0, true,  "target", 1, 200, 80 }
        });
        trace.Observe(100);
        coverage = trace.Coverage();
        QCOMPARE(coverage[0].activeFrames, qint64(64));
        QCOMPARE(coverage[0].latest.stacks, 0);
        QCOMPARE(coverage[1].activeFrames, qint64(68));
        QCOMPARE(coverage[1].stackFrames, qint64(132));
        QCOMPARE(coverage[1].intervals,
                 QVector<BuffInterval>({
                     { 0,  32,  3 },
                     { 64, 100, 1 }
        }));
        trace.Observe(200);
        QCOMPARE(trace.ObservedFrame(), 100);
        QCOMPARE(trace.Coverage()[1].activeFrames, qint64(68));

        rt::State state;
        const auto catalog = desktop::Describe(desktop::Specialization::TAI_XU);
        state.Resize(catalog.skills.size(), catalog.buffs.size());
        const auto options = rt::CatalogMacroOptions(catalog, false);
        const auto field = options.resolve_buff("碎星辰"), dot = options.resolve_buff("叠刃");
        state.self_buff_stacks[field]        = 1;
        state.self_buff_expires_at[field]    = 160;
        state.target_buff_stacks[dot]     = 3;
        state.target_buff_expires_at[dot] = 384;
        const auto STARTING                       = InitialBuffEvents(state);
        QCOMPARE(STARTING.size(), 2);
        QVERIFY(STARTING[0].initial && STARTING[1].initial);
        QVERIFY(STARTING[1].target);
        QCOMPARE(STARTING[1].stacks, 3);
        trace.Reset(16);
        QVERIFY(trace.Coverage().isEmpty());
        QVERIFY(trace.Changes().isEmpty());
        trace.Append({
            { 0, 0, 0, false, "pulse", 1, 0, 0 },
            { 0, 1, 0, false, "pulse", 0, 0, 0 }
        });
        trace.Observe(16);
        QCOMPARE(trace.Coverage()[0].activeFrames, qint64(0));
        QVERIFY(trace.Coverage()[0].intervals.isEmpty());
    }

    void buffFilteringAndExport()
    {
        BuffPanel panel;
        panel.Reset(160);
        panel.Append({
            { 0,  1, 0, false, "Self, \"buff\"", 1, 160, 0  },
            { 16, 3, 0, true,  "Target",         2, 160, 32 }
        });
        panel.Observe(32);
        const auto *coverage = panel.findChild<QTableWidget *>("buffCoverage");
        auto       *changes  = panel.findChild<QTableWidget *>("buffChanges");
        QCOMPARE(coverage->rowCount(), 2);
        QCOMPARE(coverage->item(0, 5)->text(), QStringLiteral("100.00"));
        QCOMPARE(coverage->item(1, 5)->text(), QStringLiteral("50.00"));
        QCOMPARE(coverage->item(1, 6)->text(), QStringLiteral("1.000"));
        QCOMPARE(panel.TimelineBuffs().size(), 2);
        QCOMPARE(panel.TimelineBuffs()[1].segments[0].stacks, 2);
        QCOMPARE(panel.TimelineBuffs()[1].segments[0].endMs, 2000);
        const QSignalSpy NAVIGATION(&panel, &BuffPanel::DamageRequested);
        emit             changes->cellActivated(1, 0);
        QCOMPARE(NAVIGATION.count(), 1);
        QCOMPARE(NAVIGATION.at(0).at(0).toUInt(), quint32(3));
        auto *scope = panel.findChild<QComboBox *>("buffScope");
        scope->setCurrentIndex(2);
        QVERIFY(coverage->isRowHidden(0));
        QVERIFY(changes->isRowHidden(0));
        QVERIFY(!coverage->isRowHidden(1));
        QCOMPARE(panel.TimelineBuffs().size(), 1);
        panel.findChild<QLineEdit *>("buffFilter")->setText(QStringLiteral("missing"));
        QVERIFY(coverage->isRowHidden(1));
        QVERIFY(panel.TimelineBuffs().isEmpty());
        panel.findChild<QLineEdit *>("buffFilter")->clear();
        const QTemporaryDir FILES;
        QString             error;
        const auto          PATH = FILES.filePath(QStringLiteral("buffs.csv"));
        QVERIFY2(panel.ExportCsv(PATH, true, error), qPrintable(error));
        QFile csv(PATH);
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const auto BYTES = csv.readAll();
        QVERIFY(BYTES.contains(QStringLiteral("\"目标增益\",\"Target\"").toUtf8()));
        QVERIFY(BYTES.contains("\"50.000000\",\"1.000000\",\"1\",\"32\",\"160\""));
        QVERIFY(!BYTES.contains("Self"));
        csv.close();
        scope->setCurrentIndex(0);
        QVERIFY2(panel.ExportCsv(PATH, false, error), qPrintable(error));
        QVERIFY(csv.open(QIODevice::ReadOnly));
        QVERIFY(csv.readAll().contains("\"Self, \"\"buff\"\"\""));
        panel.Reset(0);
        QCOMPARE(coverage->rowCount(), 0);
        QCOMPARE(changes->rowCount(), 0);
        QVERIFY(!panel.findChild<QPushButton *>("exportBuffChanges")->isEnabled());
    }

    void batchSkillStatistics_data()
    {
        QTest::addColumn<int>("specialization");
        QTest::newRow("TaiXu") << 0;
        QTest::newRow("MoWen") << 1;
    }

    void batchSkillStatistics()
    {
        QFETCH(int, specialization);
        const auto SPEC = specialization == 1 ? desktop::Specialization::MO_WEN : desktop::Specialization::TAI_XU;
        auto configuration = JX3DPS::engine::Scenario(specialization == 1 ? "mw" : "tx");
        const auto SOURCE   = desktop::DefaultMacro(SPEC);
        auto       compiled = rt::MacroCompiler::Compile(SOURCE.toStdString(), desktop::MacroOptions(SPEC, false));
        QVERIFY(compiled.second.empty());
        rt::BatchOptions options{ 7, 181, 16 * 30, 1, 4000, 12000 };
        const auto       RUN = [&](const rt::BatchOptions &batch, bool gains, bool trace, SimulationResult &output) {
            BatchWorker      worker(compiled.first.program, batch, configuration, nullptr, trace, gains);
            QSignalSpy       stats(&worker, &BatchWorker::StatisticsReady);
            QSignalSpy       failure(&worker, &BatchWorker::Failed);
            QSignalSpy       events(&worker, &BatchWorker::TraceReady);
            QSignalSpy       buffs(&worker, &BatchWorker::BuffTraceReady);
            const QSignalSpy HISTORY(&worker, &BatchWorker::HistoryReady);
            worker.start();
            QVERIFY(worker.wait(10000));
            QTRY_COMPARE(stats.count(), 1);
            QCOMPARE(failure.count(), 0);
            output = qvariant_cast<SimulationResult>(stats[0][0]);
            QVERIFY(output.skillsCollected);
            QVERIFY(output.Complete());
            QCOMPARE(worker.Completed(), worker.Requested());
            QCOMPARE(events.count(), trace ? 1 : 0);
            QCOMPARE(buffs.count(), trace ? 1 : 0);
            QCOMPARE(HISTORY.count(), trace ? 1 : 0);
        };
        const auto COMPARE = [](const QVector<SkillStatistics> &actual, const QVector<SkillStatistics> &expected) {
            QCOMPARE(actual.size(), expected.size());
            for (int index = 0; index < actual.size(); ++index) {
                const auto &a = actual[index];
                const auto &e = expected[index];
                QCOMPARE(a.skill, e.skill);
                QCOMPARE(a.name, e.name);
                QCOMPARE(a.damage, e.damage);
                QCOMPARE(a.count, e.count);
                QCOMPARE(a.hit, e.hit);
                QCOMPARE(a.critical, e.critical);
                QCOMPARE(a.insight, e.insight);
                QCOMPARE(a.miss, e.miss);
                QCOMPARE(a.hit + a.critical + a.insight + a.miss, a.count);
            }
        };
        SimulationResult serial;
        SimulationResult parallel;
        SimulationResult excess_workers;
        SimulationResult gains;
        SimulationResult trace;
        RUN(options, false, false, serial);
        QVERIFY(!serial.skills.isEmpty());
        options.workers = 3;
        RUN(options, false, false, parallel);
        COMPARE(parallel.skills, serial.skills);
        options.workers = 16;
        RUN(options, false, false, excess_workers);
        COMPARE(excess_workers.skills, serial.skills);
        options.workers = 3;
        RUN(options, true, false, gains);
        COMPARE(gains.skills, serial.skills);
        QCOMPARE(gains.gains.size(), 8);
        QCOMPARE(gains.stats.checksum, parallel.stats.checksum);

        // Independently sum seeded fight logs, including DOT ticks and zero-damage outcomes.
        QVector<SkillStatistics> expected;
        {
            const auto &config = configuration;
                const auto RULES = desktop::MakeRules(config);
                const auto PLAIN = rt::RunBatch(compiled.first.program, options, RULES);
                QCOMPARE(parallel.stats.checksum, PLAIN.checksum);
                QCOMPARE(parallel.stats.mean_damage, PLAIN.mean_damage);
                rt::Simulation simulation(compiled.first.program, RULES, options.damage_capacity, options.mutation_capacity);
                QMap<int, SkillStatistics> totals;
                for (std::uint64_t iteration = 0; iteration < options.iterations; ++iteration) {
                    simulation.Start(options.duration, rt::IterationSeed(options.seed, iteration));
                    simulation.Run();
                    for (const auto &hit : simulation.Log().Intents()) {
                        auto &skill   = totals[hit.skill];
                        skill.skill   = hit.skill;
                        skill.name    = desktop::SkillName(SPEC, hit.skill);
                        skill.damage += simulation.GetRules().Reduce(hit);
                        ++skill.count;
                        if (hit.outcome == JX3DPS::RollResult::HIT) {
                            ++skill.hit;
                        } else if (hit.outcome == JX3DPS::RollResult::DOUBLE) {
                            ++skill.critical;
                        } else if (hit.outcome == JX3DPS::RollResult::INSIGHT) {
                            ++skill.insight;
                        } else {
                            ++skill.miss;
                        }
                    }
                }
                expected = totals.values();
        }
        COMPARE(parallel.skills, expected);
        qint64 total_damage = 0;
        for (const auto &skill : parallel.skills) {
            total_damage += skill.damage;
        }
        QVERIFY(std::abs(total_damage - parallel.stats.mean_damage * parallel.stats.count) < .01);
        options.iterations = 1;
        RUN(options, false, false, serial);
        RUN(options, false, true, trace);
        COMPARE(trace.skills, serial.skills);
    }

    void reportPickerAndBackgroundNavigation()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        auto *start = window.findChild<QToolButton *>("startButton");
        auto *gains = window.findChild<QToolButton *>("calculateInlineGains");
        auto *picker = window.findChild<QComboBox *>("resultRunPicker");
        auto *history = window.findChild<QTableWidget *>("resultHistory");
        auto *empty = window.findChild<QLabel *>("emptyReport");
        auto *skills = window.findChild<QTableWidget *>("skillDamage");
        auto *filter = window.findChild<QLineEdit *>("skillFilter");
        const auto nav = [&](const char *id) {
            return window.findChild<QPushButton *>(QStringLiteral("nav_") + QString::fromLatin1(id));
        };
        QVERIFY(picker && !picker->isVisible());
        window.findChild<QSpinBox *>("iterations")->setValue(8);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(30);
        gains->click();
        start->click();
        QTRY_VERIFY(start->isEnabled());
        gains->click();
        window.findChild<QSpinBox *>("attackBase")->setValue(11234);
        start->click();
        QTRY_VERIFY(start->isEnabled());
        nav("analysis")->click();
        QVERIFY(!picker->isVisible());
        nav("gains")->click();
        QVERIFY(empty->isVisible() && empty->text().contains("右上角"));
        QCOMPARE(picker->count(), 2);
        QCOMPARE(picker->currentData().toULongLong(), 2ULL);
        picker->setCurrentIndex(picker->findData(1ULL));
        QCOMPARE(history->currentRow(), 0);
        QVERIFY(!empty->isVisible());
        QVERIFY(window.findChild<QTableWidget *>("attributeGainsTable")->isVisible());
        nav("skills")->click();
        QTRY_VERIFY(skills->isVisible() && skills->rowCount() > 0);
        QTRY_VERIFY(picker->visibleRegion().contains(picker->rect()));
        const auto damage = skills->item(0, 2)->text();
        QTest::keyClick(window.windowHandle(), Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(filter->hasFocus());
        filter->setText("查无此招");
        QVERIFY(window.findChild<QLabel *>("skillFilterEmpty")->isVisible());
        QTest::keyClick(window.windowHandle(), Qt::Key_Escape);
        QVERIFY(filter->text().isEmpty());
        QVERIFY(skills->isVisible());
        nav("settings")->click();
        nav("about")->click();
        nav("analysis")->click();
        QVERIFY(nav("skills")->isChecked());
        QCOMPARE(picker->currentData().toULongLong(), 1ULL);
        nav("replay")->click();
        nav("events")->click();
        QVERIFY(!picker->isVisible());
        nav("settings")->click();
        QVERIFY(nav("about")->isChecked());
        nav("replay")->click();
        QVERIFY(nav("events")->isChecked());
        nav("simulation")->click();
        window.findChild<QComboBox *>("specialization")->setCurrentIndex(1);
        nav("analysis")->click();
        QVERIFY(nav("skills")->isChecked() && skills->isVisible());
        QCOMPARE(skills->item(0, 2)->text(), damage);

        // Finish a new simulation while looking at an earlier run.
        QTest::keyClick(window.windowHandle(), Qt::Key_F5);
        QTRY_COMPARE(history->rowCount(), 3);
        QTRY_VERIFY(start->isEnabled());
        QCOMPARE(picker->currentData().toULongLong(), 1ULL);
        QCOMPARE(skills->item(0, 2)->text(), damage);
        QVERIFY(nav("skills")->isChecked());
        picker->setCurrentIndex(picker->findData(3ULL));
        QCOMPARE(history->currentRow(), 2);
        QVERIFY(picker->currentText().contains("莫问"));
        QTRY_COMPARE(skills->horizontalScrollBar()->maximum(), 0);
        QVERIFY(skills->isColumnHidden(9) && skills->isColumnHidden(10));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QTest::qWait(200);
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-picker.png"));
        }
        nav("simulation")->click();
        window.findChild<QToolButton *>("samplePerformance")->click();
        start->click();
        nav("settings")->click();
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
        QVERIFY(nav("about")->isChecked() && !picker->isVisible());
        QCOMPARE(history->rowCount(), 4);
    }

    void historyPickerKeepsStableRunIds()
    {
        ResultsPanel panel;
        QComboBox picker;
        panel.UseWorkspaceNavigation(&picker);
        SimulationResult run;
        run.options = { 1, 0, 160, 1, 4096, 8192 };
        run.skillsCollected = true;
        run.skills = {{0, "历史", 1000, 1, 1, 0, 0, 0}};
        run.stats.Add(1000, 0);
        for (int i = 0; i < 50; ++i) panel.AddResult(run, "test", {});
        picker.setCurrentIndex(picker.findData(2ULL));
        panel.AddResult(run, "next", {}, {}, true);
        QCOMPARE(picker.count(), 50);
        QCOMPARE(picker.currentData().toULongLong(), 2ULL);
        auto *history = panel.findChild<QTableWidget *>("resultHistory");
        QCOMPARE(history->currentRow(), 0);
        panel.AddResult(run, "next", {}, {}, true);
        QCOMPARE(picker.currentData().toULongLong(), 52ULL);
        QCOMPARE(history->currentRow(), 49);
        panel.ClearTrace(10);
        panel.AppendTrace({{0, 4, "调试", 100, 0}});
        auto *skills = panel.findChild<QTableWidget *>("skillDamage");
        QCOMPARE(skills->item(0, 0)->text(), QStringLiteral("调试"));
        picker.setCurrentIndex(picker.findData(33ULL));
        panel.AppendTrace({{0, 4, "调试", 100, 0}});
        QCOMPARE(skills->item(0, 0)->text(), QStringLiteral("历史"));
        picker.setCurrentIndex(picker.findData(0ULL));
        QCOMPARE(skills->item(0, 2)->text(), QStringLiteral("200"));
        panel.ClearTrace(10, desktop::Specialization::MO_WEN, false);
        QCOMPARE(skills->item(0, 0)->text(), QStringLiteral("历史"));
        QCOMPARE(picker.currentData().toULongLong(), 33ULL);
    }

    void skillStatisticsHistory()
    {
        ResultsPanel     panel;
        SimulationResult first;
        first.options = { 2, 0, 160, 1, 4096, 8192 };
        first.stats.Add(1000, 0);
        first.stats.Add(3000, 1);
        first.skillsCollected = true;
        first.skills          = {
            { 0, "A", 3000, 3, 1, 1, 0, 1 },
            { 1, "B", 1000, 2, 1, 0, 1, 0 }
        };
        panel.AddResult(first, "first", {});
        const auto *damage  = panel.findChild<QTableWidget *>("skillDamage");
        auto       *history = panel.findChild<QTableWidget *>("resultHistory");
        const auto *tabs    = panel.findChild<QTabWidget *>("resultTabs");
        QCOMPARE(tabs->currentIndex(), 1);
        QCOMPARE(damage->rowCount(), 2);
        QCOMPARE(damage->item(0, 2)->text(), QStringLiteral("3000"));
        QCOMPARE(damage->item(0, 3)->text(), QStringLiteral("75.0%"));
        QCOMPARE(damage->item(0, 4)->text(), QStringLiteral("150.0"));
        auto second  = first;
        second.stats = {};
        second.stats.Add(5000, 0);
        second.skills = {
            { 2, "C", 5000, 10, 4, 3, 2, 1 }
        };
        panel.AddResult(second, "second", {});
        QCOMPARE(damage->rowCount(), 1);
        QCOMPARE(damage->item(0, 0)->text(), QStringLiteral("C"));
        QCOMPARE(damage->item(0, 4)->text(), QStringLiteral("500.0"));
        history->selectRow(0);
        panel.ShowSkillStatistics();
        QCOMPARE(damage->rowCount(), 2);
        QCOMPARE(damage->item(0, 0)->text(), QStringLiteral("A"));
        const QTemporaryDir FILES;
        QString             error;
        const auto          PATH = FILES.filePath(QStringLiteral("skills.json"));
        QVERIFY2(panel.ExportSelected(PATH, error), qPrintable(error));
        QFile exported(PATH);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const auto report = QJsonDocument::fromJson(exported.readAll()).object();
        QVERIFY(report.value("skillsCollected").toBool());
        const auto SKILLS = report.value("skills").toArray();
        QCOMPARE(SKILLS.size(), 2);
        QCOMPARE(SKILLS[0].toObject().value("damage").toString(), QStringLiteral("3000"));
        QCOMPARE(SKILLS[0].toObject().value("critical").toString(), QStringLiteral("1"));
        panel.ClearTrace(10);
        QCOMPARE(damage->rowCount(), 0);
        panel.AppendTrace({
            { 0, 4, "debug", 100, 0 }
        });
        panel.ShowSkillStatistics();
        QCOMPARE(damage->item(0, 0)->text(), QStringLiteral("debug"));
        QCOMPARE(damage->item(0, 4)->text(), QStringLiteral("10.0"));
        history->selectRow(1);
        QCOMPARE(damage->item(0, 0)->text(), QStringLiteral("C"));
        auto empty  = second;
        empty.stats = {};
        empty.skills.clear();
        panel.AddResult(empty, "cancelled", {});
        QCOMPARE(damage->rowCount(), 0);
        QVERIFY(panel.findChild<QLabel *>("skillDamageSummary")->text().contains(QStringLiteral("0 场已完成战斗")));
    }

    void batchCancellationAndFailure()
    {
        const auto       COMPILED = rt::MacroCompiler::Compile("/cast wuwu\n/cast sanhuan", desktop::MacroOptions(desktop::Specialization::TAI_XU));
        rt::BatchOptions options;
        options.iterations = 1000000;
        options.duration   = 4800;
        options.workers    = 2;
        BatchWorker      worker(COMPILED.first.program, options, JX3DPS::engine::Scenario("tx"));
        const QSignalSpy result(&worker, &BatchWorker::ResultReady);
        const QSignalSpy STATISTICS(&worker, &BatchWorker::StatisticsReady);
        const QSignalSpy NO_BUFF_TRACE(&worker, &BatchWorker::BuffTraceReady);
        const QSignalSpy NO_HISTORY(&worker, &BatchWorker::HistoryReady);
        const QSignalSpy FAILED(&worker, &BatchWorker::Failed);
        int              heartbeats = 0;
        QTimer           timer;
        connect(&timer, &QTimer::timeout, this, [&] { ++heartbeats; });
        timer.start(1);
        worker.start();
        QTRY_VERIFY_WITH_TIMEOUT(worker.Completed() > 0, 10000);
        QVERIFY(heartbeats > 0);
        worker.RequestCancel();
        QVERIFY(worker.wait(10000));
        QTRY_COMPARE(result.count(), 1);
        QTRY_COMPARE(STATISTICS.count(), 1);
        const auto PARTIAL = qvariant_cast<SimulationResult>(STATISTICS.at(0).at(0));
        QCOMPARE(PARTIAL.stats.count, worker.Completed());
        QVERIFY(PARTIAL.skillsCollected);
        QVERIFY(!PARTIAL.skills.isEmpty());
        qint64 skill_damage = 0;
        for (const auto &skill : PARTIAL.skills) {
            skill_damage += skill.damage;
        }
        QVERIFY(std::abs(skill_damage - PARTIAL.stats.mean_damage * PARTIAL.stats.count) < .01);
        QVERIFY(!PARTIAL.Complete());
        QCOMPARE(PARTIAL.options.seed, options.seed);
        QCOMPARE(FAILED.count(), 0);
        QCOMPARE(NO_BUFF_TRACE.count(), 0);
        QCOMPARE(NO_HISTORY.count(), 0);
        QVERIFY(result.at(0).at(0).toString().contains(QStringLiteral("已取消")));
        QVERIFY(worker.Completed() < options.iterations);
        auto invalid           = JX3DPS::engine::Scenario("tx");
        invalid.initial_qidian = -1;
        BatchWorker      bad(COMPILED.first.program, options, invalid);
        const QSignalSpy ERRORS(&bad, &BatchWorker::Failed);
        bad.start();
        QVERIFY(bad.wait(10000));
        QTRY_COMPARE(ERRORS.count(), 1);

        BatchWorker      cancelled(COMPILED.first.program, options, JX3DPS::engine::Scenario("tx"));
        const QSignalSpy cancelled_result(&cancelled, &BatchWorker::ResultReady);
        const QSignalSpy CANCELLED_STATS(&cancelled, &BatchWorker::StatisticsReady);
        cancelled.RequestCancel();
        cancelled.start();
        QVERIFY(cancelled.wait(10000));
        QTRY_COMPARE(cancelled_result.count(), 1);
        QCOMPARE(cancelled.Completed(), std::uint64_t(0));
        QTRY_COMPARE(CANCELLED_STATS.count(), 1);
        QCOMPARE(qvariant_cast<SimulationResult>(CANCELLED_STATS.at(0).at(0)).stats.count, std::uint64_t(0));
        QVERIFY(qvariant_cast<SimulationResult>(CANCELLED_STATS.at(0).at(0)).skills.isEmpty());
    }

    void profileActionsExplainAndProtectTheSelection()
    {
        Workbench window;
        window.show();
        auto *profiles = window.findChild<QComboBox *>("configurationProfile");
        auto *caption = window.findChild<QLabel *>("profileCaption");
        auto *save = window.findChild<QPushButton *>("saveProfile");
        auto *load = window.findChild<QPushButton *>("loadProfile");
        auto *remove = window.findChild<QAction *>("deleteProfile");
        auto *attack = window.findChild<QSpinBox *>("attackBase");
        auto *status = window.findChild<QLabel *>("simulationResult");
        auto *options = window.findChild<SimulationOptions *>();
        QVERIFY(!save->isEnabled() && !load->isEnabled() && !remove->isEnabled());
        profiles->setEditText("  ");
        QVERIFY(!save->isEnabled());
        profiles->setEditText(" 裸桩 ");
        QVERIFY(save->isEnabled() && !load->isEnabled());
        QCOMPARE(caption->text(), QStringLiteral("新方案"));
        save->click();
        const auto saved = options->Snapshot();
        QCOMPARE(profiles->currentText(), QStringLiteral("裸桩"));
        QVERIFY(status->text().contains("已保存"));
        QVERIFY(!save->isEnabled() && load->isEnabled() && remove->isEnabled());
        attack->setValue(10501);
        QTRY_COMPARE(caption->text(), QStringLiteral("已修改"));
        QVERIFY(save->isEnabled());
        profiles->setEditText("副本");
        save->click();
        QCOMPARE(options->ProfileName(), QStringLiteral("副本"));
        profiles->setCurrentIndex(profiles->findText("裸桩"));
        QCOMPARE(caption->text(), QStringLiteral("待加载"));
        QCOMPARE(save->text(), QStringLiteral("覆盖"));
        QCOMPARE(attack->value(), 10501);
        const auto center = profiles->rect().center();
        QWheelEvent wheel(center, profiles->mapToGlobal(center), {}, {0, -120}, Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(profiles, &wheel);
        QCOMPARE(profiles->currentText(), QStringLiteral("裸桩"));
        QVERIFY(!wheel.isAccepted());
        bool warned = false;
        QTimer::singleShot(0, &window, [&] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                warned = box->text().contains("裸桩");
                box->reject();
            }
        });
        save->click();
        QVERIFY(warned);
        QCOMPARE(options->ProfileName(), QStringLiteral("副本"));
        load->click();
        QCOMPARE(options->Snapshot(), saved);
        QCOMPARE(options->ProfileName(), QStringLiteral("裸桩"));
        QCOMPARE(caption->text(), QStringLiteral("已保存"));
        QVERIFY(status->text().contains("已加载"));
    }

    void historyProtectsTheDestinationMacro()
    {
        Workbench window;
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *school = options->findChild<QComboBox *>("specialization");
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *results = window.findChild<ResultsPanel *>();
        const auto source = editor->toPlainText();
        const auto config = options->Snapshot();
        editor->SetBreakpoint(2, true);
        const auto cursor = editor->document()->findBlockByNumber(2);
        editor->setTextCursor(QTextCursor(cursor));
        emit results->InputsRequested(source, config);
        QVERIFY(editor->HasBreakpoint(2));
        QCOMPARE(editor->textCursor().blockNumber(), 2);
        QVERIFY(!editor->document()->isModified());

        editor->appendPlainText("# 未保存的太虚宏");
        const auto draft = editor->toPlainText();
        school->setCurrentIndex(school->findData("mw"));
        const auto incoming = editor->toPlainText();
        const auto original = options->Snapshot();
        bool protectedDraft = false;
        QTimer::singleShot(0, &window, [&] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                protectedDraft = box->text().contains("太虚剑意");
                box->reject();
            }
        });
        emit results->InputsRequested(source, config);
        QVERIFY(protectedDraft);
        QCOMPARE(options->Snapshot(), original);
        QCOMPARE(editor->toPlainText(), incoming);
        editor->appendPlainText("# 未保存的莫问宏");
        const auto mwDraft = editor->toPlainText();
        emit results->InputsRequested(draft, config);
        QCOMPARE(editor->toPlainText(), draft);
        QVERIFY(editor->document()->isModified() && editor->HasBreakpoint(2));
        school->setCurrentIndex(school->findData("mw"));
        QCOMPARE(editor->toPlainText(), mwDraft);
        QVERIFY(editor->document()->isModified());
    }

    void configurationRoundTrip()
    {
        SimulationOptions options;
        auto             *attack = options.findChild<QSpinBox *>("attackBase");
        attack->setValue(45678);
        options.findChild<QLineEdit *>("seed")->setText(QStringLiteral("18446744073709551615"));
        options.findChild<QDoubleSpinBox *>("seconds")->setValue(10.0625);
        options.findChild<QCheckBox *>(QStringLiteral("recipe/tx/无我无剑·5%伤害"))->setChecked(false);
        const auto saved_recipes = options.Config().recipes;
        const auto          snapshot = options.Snapshot();
        // A workspace saved before another school shipped has no fields for that school.
        auto older = snapshot;
        auto oldTalents = older["talents"].toObject(), oldValues = older["values"].toObject();
        oldTalents.remove("yly");
        for (const auto &key : oldValues.keys())
            if (key.startsWith("recipe/yly/") || key.startsWith("equipment/yly/")) oldValues.remove(key);
        older["talents"] = oldTalents;
        older["values"] = oldValues;
        QString restoreError;
        QVERIFY2(options.RestoreSnapshot(older, restoreError), qPrintable(restoreError));
        QCOMPARE(options.Snapshot(), snapshot);
        const QTemporaryDir FILES;
        QVERIFY(FILES.isValid());
        QString    error;
        const auto PATH = FILES.filePath(QStringLiteral("config.json"));
        QVERIFY2(options.ExportConfiguration(PATH, error), qPrintable(error));
        attack->setValue(1);
        QVERIFY2(options.ImportConfiguration(PATH, error), qPrintable(error));
        QCOMPARE(options.Snapshot(), snapshot);
        QCOMPARE(options.Config().attributes.attack_base, JX3DPS::value_t(45678));
        QCOMPARE(options.Batch().seed, std::numeric_limits<std::uint64_t>::max());
        QCOMPARE(options.Batch().duration, 161);
        QCOMPARE(options.Config().recipes, saved_recipes);

        QSignalSpy changed(attack, &QSpinBox::valueChanged);
        const auto reject = [&](QJsonObject bad) {
            QVERIFY(!options.RestoreSnapshot(bad, error));
            QVERIFY(!error.isEmpty());
            QCOMPARE(options.Snapshot(), snapshot);
            QCOMPARE(changed.count(), 0);
        };
        for (const auto &value : { QJsonValue(-1), QJsonValue(1.25), QJsonValue("100"), QJsonValue(1000001) }) {
            auto bad    = snapshot;
            auto values = bad.value("values").toObject();
            values.insert("attackBase", value);
            bad.insert("values", values);
            reject(bad);
        }
        for (const auto &value : { QJsonValue("18446744073709551616"), QJsonValue(123), QJsonValue(" 123") }) {
            auto bad    = snapshot;
            auto values = bad.value("values").toObject();
            values.insert("seed", value);
            bad.insert("values", values);
            reject(bad);
        }
        auto bad = snapshot;
        bad.insert("version", 999);
        reject(bad);
        auto values = snapshot.value("values").toObject();
        values.remove("workers");
        bad = snapshot;
        bad.insert("values", values);
        reject(bad);
        values = snapshot.value("values").toObject();
        values.insert("attackBase", 12345);
        for (const unsigned FLAG : { 1u, 2u, 4u, 8u, 16u }) {
            values.insert(QStringLiteral("wuwu%1").arg(FLAG), true);
        }
        bad.insert("values", values);
        reject(bad);

        QFile malformed(PATH);
        QVERIFY(malformed.open(QIODevice::WriteOnly));
        malformed.write("{ broken");
        malformed.close();
        QVERIFY(!options.ImportConfiguration(PATH, error));
        QCOMPARE(options.Snapshot(), snapshot);

        auto *profiles = options.findChild<QComboBox *>("configurationProfile");
        profiles->setCurrentText(QStringLiteral("Trial configuration"));
        options.findChild<QPushButton *>("saveProfile")->click();
        attack->setValue(99);
        options.findChild<QPushButton *>("loadProfile")->click();
        QCOMPARE(options.Snapshot(), snapshot);
        const SimulationOptions RESTORED;
        RESTORED.findChild<QComboBox *>("configurationProfile")->setCurrentText(QStringLiteral("Trial configuration"));
        RESTORED.findChild<QPushButton *>("loadProfile")->click();
        QCOMPARE(RESTORED.Snapshot(), snapshot);
    }

    void resultAnalysis()
    {
        ResultsPanel            panel;
        const SimulationOptions OPTIONS;
        SimulationResult        first;
        first.options.iterations = 2;
        first.options.duration   = 160;
        first.options.seed       = std::numeric_limits<std::uint64_t>::max();
        first.elapsedSeconds     = .5;
        first.stats.Add(1000, 0);
        first.stats.Add(3000, 1);
        const auto    CONFIG = OPTIONS.Snapshot();
        const QString SOURCE = QStringLiteral("/cast sanhuan");
        panel.AddResult(first, SOURCE, CONFIG);
        const auto *history = panel.findChild<QTableWidget *>("resultHistory");
        QCOMPARE(history->item(0, 3)->text(), QStringLiteral("200.0"));
        QCOMPARE(history->item(0, 4)->text(), QStringLiteral("100.0"));
        panel.findChild<QPushButton *>("setResultBaseline")->click();
        auto second  = first;
        second.stats = {};
        second.stats.Add(4000, 0);
        second.stats.Add(4000, 1);
        panel.AddResult(second, SOURCE, CONFIG);
        QCOMPARE(history->item(1, 5)->text(), QStringLiteral("+100.00%"));
        const QTemporaryDir FILES;
        QString             error;
        const auto          PATH = FILES.filePath(QStringLiteral("run.json"));
        QVERIFY2(panel.ExportSelected(PATH, error), qPrintable(error));
        QFile exported(PATH);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const auto report = QJsonDocument::fromJson(exported.readAll()).object();
        QCOMPARE(report.value("macro").toString(), SOURCE);
        QCOMPARE(report.value("configuration").toObject(), CONFIG);
        const auto STATS = report.value("result").toObject();
        QCOMPARE(STATS.value("seed").toString(), QStringLiteral("18446744073709551615"));
        QCOMPARE(STATS.value("checksum").toString(), QString::number(second.stats.checksum));
        QCOMPARE(STATS.value("meanDps").toDouble(), 400.0);
        QCOMPARE(STATS.value("minDamage").toString(), QStringLiteral("4000"));
        const QSignalSpy INPUTS(&panel, &ResultsPanel::InputsRequested);
        panel.SetInputsEnabled(false);
        QVERIFY(!panel.findChild<QPushButton *>("useResultInputs")->isEnabled());
        panel.SetInputsEnabled(true);
        panel.findChild<QPushButton *>("useResultInputs")->click();
        QCOMPARE(INPUTS.count(), 1);
        QCOMPARE(INPUTS.at(0).at(0).toString(), SOURCE);

        panel.ClearTrace(10);
        panel.AppendTrace({
            { 0,  0, "skill A", 100, 0 },
            { 16, 0, "skill A", 200, 1 },
            { 32, 1, "skill B", 50,  4 }
        });
        panel.AppendTrace({
            { 48, 0, "skill A", 0, 126 }
        });
        const auto *damage = panel.findChild<QTableWidget *>("skillDamage");
        QCOMPARE(damage->rowCount(), 2);
        QCOMPARE(damage->item(0, 1)->text(), QStringLiteral("3"));
        QCOMPARE(damage->item(0, 2)->text(), QStringLiteral("300"));
        QCOMPARE(damage->item(0, 3)->text(), QStringLiteral("85.7%"));
        QCOMPARE(damage->item(0, 4)->text(), QStringLiteral("30.0"));
        QCOMPARE(damage->item(0, 7)->text(), QStringLiteral("1"));
        QCOMPARE(damage->item(0, 8)->text(), QStringLiteral("33.3%"));
        QVERIFY(!damage->isColumnHidden(9) && !damage->isColumnHidden(10));
        QCOMPARE(damage->item(0, 10)->text(), QStringLiteral("1"));
        QCOMPARE(damage->item(1, 9)->text(), QStringLiteral("1"));
        panel.ClearTrace(10);
        panel.AppendTrace({
            { 0, 0, "skill A", 0, 126 }
        });
        QCOMPARE(damage->item(0, 3)->text(), QStringLiteral("0.0%"));
        QVERIFY(damage->isColumnHidden(9) && !damage->isColumnHidden(10));

        auto empty  = first;
        empty.stats = {};
        panel.AddResult(empty, SOURCE, CONFIG);
        QCOMPARE(history->item(2, 3)->text(), QStringLiteral("--"));
        QVERIFY(!panel.findChild<QPushButton *>("setResultBaseline")->isEnabled());
        for (int i = 0; i < 50; ++i) {
            panel.AddResult(second, SOURCE, CONFIG);
        }
        QCOMPARE(history->rowCount(), 50);
        QCOMPARE(history->item(49, 5)->text(), QStringLiteral("+100.00%"));
        QVERIFY(panel.findChild<QTextBrowser *>("resultDetails")->toPlainText().contains(QStringLiteral("基准 #1")));
    }

    void statusBarShowsProgressAndErrors()
    {
        QSettings().setValue("appearance/showStatus", false);
        Workbench window;
        window.show();
        auto *bar = window.findChild<QWidget *>("workspaceStatus");
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        auto *check = window.findChild<QAction *>("checkMacro");
        auto *status = window.findChild<QLabel *>("simulationResult");
        auto *run = window.findChild<QToolButton *>("startButton");
        auto *cancel = window.findChild<QPushButton *>("cancelBatch");
        QVERIFY(!bar->isVisible());
        editor->setPlainText("/switch 缺少目标");
        check->trigger();
        QVERIFY(bar->isVisible());
        QVERIFY(status->text().contains("错误"));
        editor->setPlainText("/cast 三环套月");
        QTRY_VERIFY(!bar->isVisible());
        check->trigger();
        QVERIFY(!bar->isVisible());
        window.findChild<QSpinBox *>("iterations")->setValue(1000000);
        run->click();
        QVERIFY(bar->isVisible() && cancel->isVisible());
        cancel->click();
        QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled(), 10000);
        QVERIFY(!bar->isVisible());
        QVERIFY(!status->text().contains("平均秒伤"));
    }

    void staleOutputAndRandomSeed()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        auto *seed = window.findChild<QLineEdit *>("seed");
        auto *mode = window.findChild<QComboBox *>("seedMode");
        auto *start = window.findChild<QToolButton *>("startButton");
        auto *summary = window.findChild<QLabel *>("outputDetails");
        auto *status = window.findChild<QLabel *>("simulationResult");
        auto *bar = window.findChild<QWidget *>("workspaceStatus");
        QVERIFY(status && bar && !bar->isVisible());
        QVERIFY(!window.findChild<QPushButton *>("rerunChangedInputs"));
        auto *editor = window.findChild<MacroEditor *>("macroEditor");
        QVERIFY(!window.findChild<QAction *>("wrapMacro"));
        auto *seconds = window.findChild<QDoubleSpinBox *>("seconds");
        auto *history = window.findChild<QTableWidget *>("resultHistory");
        window.findChild<QSpinBox *>("iterations")->setValue(4);
        seed->setText("123456789");
        mode->setCurrentIndex(mode->findData("random"));
        QVERIFY(!seed->isEnabled());
        QCOMPARE(mode->currentText(), QStringLiteral("随机"));
        QTRY_VERIFY(mode->width() >= mode->sizeHint().width());
        start->click();
        QVERIFY(bar->isVisible());
        QVERIFY(window.findChild<QPushButton *>("cancelBatch")->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 10000);
        QTRY_VERIFY(!bar->isVisible());
        QVERIFY(status->text().isEmpty());
        QVERIFY(summary->toolTip().contains("校验值"));
        QVERIFY(!window.findChild<QLabel *>("meanDps")->text().isEmpty());
        QVERIFY(summary->toolTip().contains("随机"));
        QVERIFY(!summary->toolTip().contains("123456789"));
        QCOMPARE(start->text(), QStringLiteral("全量运行"));
        const auto original = editor->toPlainText();
        QCOMPARE(editor->lineWrapMode(), QPlainTextEdit::NoWrap);
        QCOMPARE(editor->toPlainText(), original);
        QCOMPARE(start->text(), QStringLiteral("全量运行"));
        editor->appendPlainText("# 修改测试");
        QTRY_COMPARE(start->text(), QStringLiteral("重新模拟"));
        QVERIFY(summary->text().contains("输入已修改"));
        editor->undo();
        QTRY_COMPARE(start->text(), QStringLiteral("全量运行"));
        seconds->setValue(120);
        QTRY_COMPARE(start->text(), QStringLiteral("重新模拟"));
        start->click();
        QTRY_COMPARE_WITH_TIMEOUT(history->rowCount(), 2, 10000);
        QTRY_VERIFY(start->isEnabled());
        QCOMPARE(start->text(), QStringLiteral("全量运行"));
        mode->setCurrentIndex(mode->findData("fixed"));
        QVERIFY(seed->isEnabled());
        QCOMPARE(seed->text(), QStringLiteral("123456789"));
        QTRY_COMPARE(start->text(), QStringLiteral("重新模拟"));
        QVERIFY(FormatElapsed(.002).contains("ms"));
        QVERIFY(FormatElapsed(.0002).contains("µs"));
    }

    void compareInputsAndFilterSkills()
    {
        SimulationOptions options;
        auto config = options.Snapshot();
        auto talents = config.value("talents").toObject();
        auto tx = talents.value("tx").toArray();
        QVERIFY(!tx.isEmpty() && !tx[0].toString().isEmpty());
        ResultsPanel panel;
        SimulationResult run;
        run.stats.Add(300, 0);
        run.skillsCollected = true;
        run.skills = {{0, "小技能", 20, 1, 1}, {1, "大技能", 280, 1, 1}};
        panel.AddResult(run, "/cast 三柴剑法", config, "太虚对照");
        tx[0] = QString{};
        talents.insert("tx", tx);
        config.insert("talents", talents);
        config.insert("flowMacro", config.value("flowMacro").toString() + "\n# test");
        run.stats = {};
        run.stats.Add(330, 0);
        panel.AddResult(run, "/cast 三柴剑法", config);
        const auto *history = panel.findChild<QTableWidget *>("resultHistory");
        QVERIFY(history->item(0, 0)->text().contains("太虚对照"));
        QCOMPARE(history->item(1, 5)->text(), QStringLiteral("+10.00%"));
        const auto text = panel.findChild<QTextBrowser *>("resultDetails")->toPlainText();
        QVERIFY(text.contains("第1重奇穴") && text.contains("玄门") && text.contains("未选择"));
        QVERIFY(text.contains("流程宏") && !text.contains("配置与基准相同"));
        auto *filter = panel.findChild<QLineEdit *>("skillFilter");
        auto *table = panel.findChild<QTableWidget *>("skillDamage");
        QCOMPARE(table->item(0, 2)->text(), QStringLiteral("280"));
        filter->setText("小技能");
        QVERIFY(table->isRowHidden(0) && !table->isRowHidden(1));
        table->sortItems(2, Qt::AscendingOrder);
        QCOMPARE(table->item(0, 2)->text(), QStringLiteral("20"));
        QVERIFY(!table->isRowHidden(0) && table->isRowHidden(1));
        filter->clear();
        QVERIFY(!table->isRowHidden(1));
    }

    void wornEffectsFollowEquipment()
    {
        Workbench window;
        window.show();
        auto &options = *window.findChild<SimulationOptions *>();
        options.ShowEquipment();
        auto *panel = options.findChild<EquipmentPanel *>();
        auto *list = options.findChild<QListWidget *>("activeEquipmentEffects");
        auto *dialog = options.findChild<QDialog *>("equipmentDialog");
        QVERIFY(dialog && panel && list && dialog->findChildren<QCheckBox *>().isEmpty());
        const auto original = options.Snapshot();
        const auto has = [&](std::string_view name) { return std::ranges::contains(options.Config().equipment, name); };
        QVERIFY(Wear(panel, 7, "trinkets_49919"));
        QVERIFY(options.IsItemEnabled("风·灭虚"));
        QVERIFY(Wear(panel, 10, "weapons_47871"));
        QVERIFY(options.IsItemEnabled("寒崖听籁"));
        QVERIFY(has("橙武·1240品"));
        QVERIFY(Wear(panel, 2, "armors_112467"));
        QVERIFY(has("腰带·双属性188"));
        QVERIFY(Wear(panel, 3, "armors_112501"));
        QVERIFY(has("护腕·巽7档"));
        QVERIFY(Wear(panel, 6, "trinkets_51516"));
        QVERIFY(has("无观项链·破防转攻击64"));
        QVERIFY(Wear(panel, 8, "trinkets_49945"));
        QVERIFY(Wear(panel, 9, "trinkets_49947"));
        QVERIFY(Wear(panel, 11, "weapons_48051"));
        QVERIFY(has("无观囊·加速攻击181"));
        QVERIFY(Wear(panel, 11, "weapons_48018"));
        QVERIFY(!has("无观囊·加速攻击181"));
        QVERIFY(has("无观囊·伤害10档"));
        const auto prepared = rt::season50::Prepare(options.Config());
        QCOMPARE(prepared->ring_crit_amount, 425);
        QCOMPARE(prepared->ring_overcome_amount, 425);
        QCOMPARE(prepared->legendary_strain_per_stack, 84);
        QCOMPARE(list->count(), 8);
        QCoreApplication::processEvents();
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT"))
            QVERIFY(dialog->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-auto-effects.png"));
        const auto worn = options.Snapshot();
        const auto choices = options.Config().equipment;
        Unequip(panel, 9);
        QVERIFY(has("戒指·会心425") && !has("戒指·破防425"));
        auto *school = options.findChild<QComboBox *>("specialization");
        school->setCurrentIndex(school->findData("dj"));
        QVERIFY(options.Config().equipment.empty());
        school->setCurrentIndex(school->findData("tx"));
        QVERIFY(has("戒指·会心425") && !has("戒指·破防425"));
        QString error;
        QVERIFY2(options.RestoreSnapshot(worn, error), qPrintable(error));
        QCOMPARE(options.Config().equipment, choices);
        for (const int slot : {2, 3, 6, 7, 8, 9, 10, 11}) Unequip(panel, slot);
        QCOMPARE(options.Snapshot(), original);
        QVERIFY(options.Config().equipment.empty());
        QVERIFY(!options.IsItemEnabled("风·灭虚") && !options.IsItemEnabled("寒崖听籁"));
        QCOMPARE(list->count(), 0);
        auto legacy = original;
        legacy["version"] = 10;
        auto values = legacy["values"].toObject();
        values["equipment/tx/橙武·960品"] = true;
        values["equipment/tx/风特效腰坠"] = true;
        legacy["values"] = values;
        QVERIFY2(options.RestoreSnapshot(legacy, error), qPrintable(error));
        QVERIFY(options.Config().equipment.empty());
        QCOMPARE(options.Snapshot(), original);
    }

    void denseTimelineDrillDown()
    {
        Timeline timeline;
        timeline.resize(800, 210);
        timeline.show();
        QVector<Timeline::EventItem> hits;
        for (int i = 0; i < 128; ++i) {
            Timeline::EventItem e{};
            e.timestamp = i * 62.5;
            e.damage = 1000;
            hits.append(e);
        }
        timeline.AppendEvents(hits);
        timeline.SetTimeRange(0, 8000);
        const QSignalSpy range(&timeline, &Timeline::VisibleRangeChanged);
        int selected = -1;
        connect(&timeline, &Timeline::EventClicked, this, [&](int i, const Timeline::EventItem &) { selected = i; });
        QTest::mouseClick(&timeline, Qt::LeftButton, {}, QPoint(400, 120));
        QCOMPARE(selected, -1);
        QCOMPARE(range.last().at(0).toInt(), 3500);
        QCOMPARE(range.last().at(1).toInt(), 4500);
        QTest::mouseClick(&timeline, Qt::LeftButton, {}, QPoint(400, 120));
        QCOMPARE(selected, 64);
    }

    void workbenchCapturesInputs()
    {
        const Workbench WINDOW;
        auto           *editor = WINDOW.findChild<CodeEditor *>("macroEditor");
        const QString   SOURCE = QStringLiteral("/cast sanhuan");
        editor->setPlainText(SOURCE);
        WINDOW.findChild<QSpinBox *>("iterations")->setValue(100);
        WINDOW.findChild<QSpinBox *>("workers")->setValue(2);
        WINDOW.findChild<QDoubleSpinBox *>("seconds")->setValue(5);
        auto *toolbar = WINDOW.findChild<SimulationToolbar *>();
        emit  toolbar->StartSimulationClicked();
        QVERIFY(!WINDOW.findChild<QComboBox *>("specialization")->isEnabled());
        editor->setPlainText(QStringLiteral("/cast wuwu"));
        QTRY_VERIFY_WITH_TIMEOUT(toolbar->isEnabled(), 10000);
        const auto *results = WINDOW.findChild<ResultsPanel *>();
        QCOMPARE(results->findChild<QTableWidget *>("resultHistory")->rowCount(), 1);
        const auto *details = results->findChild<QTextBrowser *>("resultDetails");
        QVERIFY(details->toPlainText().contains(SOURCE));
        QVERIFY(!details->toPlainText().contains(QStringLiteral("/cast wuwu")));
        WINDOW.findChild<QSpinBox *>("iterations")->setValue(1);
        editor->document()->setModified(false);
        results->findChild<QPushButton *>("useResultInputs")->click();
        QCOMPARE(editor->toPlainText(), SOURCE);
        QVERIFY(editor->document()->isModified());
        QCOMPARE(WINDOW.findChild<QSpinBox *>("iterations")->value(), 100);
    }

    void workbenchFlow()
    {
        Workbench window;
        window.show();
        auto       *editor   = window.findChild<CodeEditor *>("macroEditor");
        const auto *table    = window.findChild<QTableView *>("damageEvents");
        const auto *problems = window.findChild<QTableWidget *>("macroProblems");
        auto       *check    = window.findChild<QAction *>("checkMacro");
        auto       *trace    = window.findChild<QAction *>("singleTrace");
        auto       *session  = window.findChild<DebugSession *>();
        QVERIFY(editor && table && problems && check && trace && session);
        QCoreApplication::processEvents();
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                       QStringLiteral("-configuration.png")));
        }
        editor->setPlainText(QStringLiteral("/cast [buff:碎星辰] wuwu\n/cast [buff:碎星辰>0] wuwu\n/cast sanhuan"));
        check->trigger();
        QCOMPARE(problems->rowCount(), 0);
        editor->appendPlainText(QStringLiteral("/cast unknown_skill"));
        check->trigger();
        QCOMPARE(problems->rowCount(), 1);
        QCOMPARE(problems->item(0, 0)->text(), QStringLiteral("4"));

        editor->setPlainText(QStringLiteral("/cast [qidian>5] wuwu\n/cast sanhuan"));
        editor->SetBreakpoint(1, true);
        window.findChild<QDoubleSpinBox *>("seconds")->setValue(30);
        window.findChild<QLineEdit *>("seed")->setText(QStringLiteral("77"));
        trace->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(trace->isEnabled(), 10000);
        QVERIFY(table->model()->rowCount() > 1);
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(window.findChild<QDialog *>("resultAnalysis")->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + QStringLiteral("-trace.png")));
        }
        qint64 total = 0;
        for (int i = 0; i < table->model()->rowCount(); ++i) {
            total += table->model()->index(i, 3).data().toLongLong();
        }
        auto *results = window.findChild<ResultsPanel *>();
        QCOMPARE(results->findChild<QTableWidget *>("resultHistory")->rowCount(), 1);
        const auto *skills       = results->findChild<QTableWidget *>("skillDamage");
        qint64      skills_total = 0;
        for (int i = 0; i < skills->rowCount(); ++i) {
            skills_total += skills->item(i, 2)->text().toLongLong();
        }
        QCOMPARE(skills_total, total);
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            auto *views    = window.findChild<QTabWidget *>("analysisViews");
            auto *analysis = window.findChild<QDialog *>("resultAnalysis");
            views->setCurrentWidget(results);
            QTest::qWait(250);
            QVERIFY(analysis->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                          QStringLiteral("-results.png")));
            results->findChild<QTabWidget *>("resultTabs")->setCurrentIndex(1);
            QTest::qWait(250);
            QVERIFY(analysis->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                          QStringLiteral("-skills.png")));
            views->setCurrentIndex(0);
        }
        auto *mode = window.findChild<QToolButton *>("debugButton");
        QVERIFY(mode);
        mode->setChecked(true);
        auto *toolbar = window.findChild<SimulationToolbar *>();
        emit  toolbar->StartSimulationClicked();
        QCOMPARE(session->GetState(), DebugSession::PAUSED);
        QVERIFY(editor->isReadOnly());
        const auto SOURCE = editor->toPlainText();
        QTest::keyClick(editor, Qt::Key_Tab);
        QTest::keyClick(editor, Qt::Key_Return);
        editor->FormatDocument();
        QCOMPARE(editor->toPlainText(), SOURCE);
        QVERIFY(QMetaObject::invokeMethod(editor, "CheckSyntax", Qt::DirectConnection));
        session->StepInto();
        QCOMPARE(session->GetDebugInfo().phase, QStringLiteral("条件"));
        QVERIFY(session->GetDebugInfo().condition.contains(QStringLiteral("成立")));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT")));
        }
        session->RemoveBreakpoint(1);
        session->Continue();
        QTRY_COMPARE_WITH_TIMEOUT(session->GetState(), DebugSession::FINISHED, 10000);
        QCOMPARE(session->TotalDamage(), total);
        QVERIFY(!editor->isReadOnly());
        session->Stop();
        QVERIFY(editor->HasBreakpoint(1));
        editor->document()->setModified(true);
        QVERIFY(window.close());
        const Workbench RESTORED;
        const auto     *restored_editor = RESTORED.findChild<CodeEditor *>("macroEditor");
        QCOMPARE(restored_editor->toPlainText(), SOURCE);
        QVERIFY(restored_editor->HasBreakpoint(1));
        QVERIFY(restored_editor->document()->isModified());
        QCOMPARE(RESTORED.findChild<QLineEdit *>("seed")->text(), QStringLiteral("77"));
    }

    void breakpointsFollowEdits()
    {
        const Workbench WINDOW;
        auto           *editor  = WINDOW.findChild<CodeEditor *>("macroEditor");
        const auto     *session = WINDOW.findChild<DebugSession *>();
        editor->setPlainText(QStringLiteral("/cast ziqi\n/cast wuwu\n/cast sanhuan"));
        editor->SetBreakpoint(2, true);
        QTextCursor cursor(editor->document());
        cursor.insertText(QStringLiteral("# comment\n"));
        QVERIFY(editor->HasBreakpoint(3));
        QVERIFY(session->HasBreakpoint(3));
        QVERIFY(!session->HasBreakpoint(2));
        editor->undo();
        QVERIFY(editor->HasBreakpoint(2));
        QVERIFY(session->HasBreakpoint(2));
        editor->SetBreakpoint(2, false);
        QVERIFY(editor->GetBreakpoints().isEmpty());
        QVERIFY(session->GetBreakpoints().isEmpty());
    }

    void legacyIconControls()
    {
        Workbench window;
        window.show();
        auto *options = window.findChild<SimulationOptions *>();
        auto *picker  = options->findChild<QComboBox *>("specialization");
        QCOMPARE(picker->count(), static_cast<int>(rt::season50::Books().size()));
        for (int i = 0; i < picker->count(); ++i) {
            picker->setCurrentIndex(i);
            const auto &book = desktop::School(options->Specialization());
            QVERIFY(!picker->itemIcon(i).pixmap(38, 38).isNull());
            QCOMPARE(picker->itemData(i).toString(), desktop::Text(book.code));
            const auto *panel = options->findChild<desktop::TalentPanel *>("talents" + QString::number(i));
            QVERIFY(panel);
            QCOMPARE(panel->Selection().size(), 9);
            QVERIFY(!panel->HeaderWidget()->findChild<QToolButton *>("legacyTalentToggle"));
        }
        QVERIFY(!window.findChild<QToolButton *>("openSeason50"));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            picker->setCurrentIndex(picker->findData("gfj"));
            QCoreApplication::processEvents();
            QVERIFY(window.grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-flagship.png"));
            picker->showPopup();
            QTest::qWait(80);
            auto *popup = QApplication::activePopupWidget();
            QVERIFY(popup);
            QVERIFY(popup->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") + "-schools.png"));
        }
    }

    void iconChoicesUseVerticalRows()
    {
        Workbench window;
        window.resize(1120, 820);
        window.show();
        auto *options        = window.findChild<SimulationOptions *>();
        auto *specialization = static_cast<desktop::IconComboBox *>(window.findChild<QComboBox *>("specialization"));
        specialization->setCurrentIndex(1);
        QTest::qWait(80);
        auto *team = static_cast<desktop::IconComboBox *>(options->findChild<QComboBox *>("permanent/内功/阵法"));
        team->setCurrentIndex(1);
        QCoreApplication::processEvents();
        const auto check_list = [&](desktop::IconComboBox *combo) {
            const auto BEFORE = options->Snapshot();
            combo->showPopup();
            const auto *view  = combo->choiceView();
            auto       *popup = static_cast<desktop::ChoicePopup *>(view->window());
            QTRY_VERIFY(popup->isVisible());
            QTRY_VERIFY(!popup->ExpansionAnimating());
            QCOMPARE(view->viewMode(), QListView::ListMode);
            QCOMPARE(view->flow(), QListView::TopToBottom);
            QVERIFY(!view->isWrapping());
            QCOMPARE(view->horizontalScrollBar()->maximum(), 0);
            if (combo->count() > 8) {
                QVERIFY(view->verticalScrollBar()->maximum() > 0);
            }
            QVERIFY(popup->screen()->availableGeometry().contains(popup->geometry()));
            int previous_bottom = view->visualRect(combo->model()->index(0, combo->modelColumn())).top() - 1;
            for (int i = 0; i < combo->count(); ++i) {
                const auto ROW = view->visualRect(combo->model()->index(i, combo->modelColumn()));
                QCOMPARE(ROW.left(), 0);
                QCOMPARE(ROW.width(), view->viewport()->width());
                QCOMPARE(ROW.top(), previous_bottom + 1);
                QCOMPARE(ROW.height(), view->sizeHintForRow(i));

                previous_bottom        = ROW.bottom();
                if (!view->viewport()->rect().contains(ROW)) {
                    continue;
                }
                // The text column must actually be painted, not just available through a tooltip.
                const auto IMAGE       = view->viewport()->grab(ROW).toImage();
                const auto RATIO       = IMAGE.devicePixelRatio();
                int        text_pixels = 0;
                for (int y = 0; y < IMAGE.height(); ++y) {
                    for (int x = qRound(52 * RATIO); x < qRound((ROW.width() - 34) * RATIO); ++x) {
                        const auto COLOR  = IMAGE.pixelColor(x, y);
                        text_pixels      += COLOR.red() > 150 && COLOR.green() > 150 && COLOR.blue() > 150;
                    }
                }
                QVERIFY2(text_pixels > 3, qPrintable(combo->itemText(i)));
            }
            QCOMPARE(options->Snapshot(), BEFORE);
            if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
                QVERIFY(popup->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                           QStringLiteral("-vertical-%1.png").arg(combo->objectName().replace('/', '-'))));
            }
        };
        check_list(team);
        QCOMPARE(team->itemText(0), QStringLiteral("无"));
        auto            *view = team->choiceView();
        const QSignalSpy ACTIVATED(team, &QComboBox::activated);
        const auto       last = view->visualRect(team->model()->index(2, 0));
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(80, last.center().y()));
        QCOMPARE(team->currentIndex(), 2);
        QCOMPARE(ACTIVATED.count(), 1);
        QVERIFY(!view->window()->isVisible());
        team->showPopup();
        QTest::keyClick(view, Qt::Key_Home);
        QTest::keyClick(view, Qt::Key_Return);
        QCOMPARE(team->currentIndex(), 0);
        QVERIFY(!view->window()->isVisible());
        check_list(specialization);
        QTest::keyClick(specialization->choiceView(), Qt::Key_Home);
        QTest::keyClick(specialization->choiceView(), Qt::Key_Escape);
        QCOMPARE(specialization->currentIndex(), 1);
        QVERIFY(!specialization->choiceView()->window()->isVisible());
        auto *food = static_cast<desktop::IconComboBox *>(options->findChild<QComboBox *>("permanent/内功/食品增强"));
        check_list(food);
        food->hidePopup();
    }

    void iconPopupExpansion()
    {
        QWidget    host;
        const auto AVAILABLE = host.screen()->availableGeometry();
        host.resize(180, 120);
        host.move(AVAILABLE.topLeft() + QPoint(20, 20));
        desktop::IconComboBox choice(QStringLiteral("图标"), &host);
        choice.move(20, 20);
        for (int index = 0; index < 16; ++index) {
            choice.addItem(desktop::GameIcon(8484), QString::number(index));
        }
        host.show();
        QCoreApplication::processEvents();
        choice.showPopup();
        const auto *popup  = static_cast<desktop::ChoicePopup *>(choice.choiceView()->window());
        const auto  BOUNDS = popup->geometry();
        QVERIFY(AVAILABLE.contains(BOUNDS));
        QVERIFY(popup->ExpansionAnimating());
        QVERIFY(popup->mask().boundingRect().height() < popup->height());
        QCOMPARE(popup->mask().boundingRect().top(), 0);
        QTRY_VERIFY(!popup->ExpansionAnimating());
        QCOMPARE(popup->geometry(), BOUNDS);
        QVERIFY(popup->mask().isEmpty());
        QCOMPARE(choice.choiceView()->viewMode(), QListView::ListMode);
        QCOMPARE(choice.choiceView()->horizontalScrollBar()->maximum(), 0);
        QVERIFY(choice.choiceView()->verticalScrollBar()->maximum() > 0);
        choice.hidePopup();

        host.move(AVAILABLE.right() - host.width() + 1, AVAILABLE.bottom() - host.height() + 1);
        QCoreApplication::processEvents();
        choice.showPopup();
        QVERIFY(popup->ExpansionAnimating());
        QVERIFY(AVAILABLE.contains(popup->geometry()));
        QVERIFY(popup->geometry().bottom() < choice.mapToGlobal(QPoint()).y());
        QCOMPARE(popup->mask().boundingRect().bottom(), popup->height() - 1);
        QVERIFY(popup->mask().boundingRect().top() > 0);
        QTest::keyClick(choice.choiceView(), Qt::Key_Escape);
        QVERIFY(!popup->isVisible());
        QVERIFY(!popup->ExpansionAnimating());
        QVERIFY(popup->mask().isEmpty());

        choice.showPopup();
        QVERIFY(popup->ExpansionAnimating());
        QTest::keyClick(choice.choiceView(), Qt::Key_End);
        QTest::keyClick(choice.choiceView(), Qt::Key_Return);
        QCOMPARE(choice.currentIndex(), 15);
        QVERIFY(!popup->isVisible());
        QVERIFY(!popup->ExpansionAnimating());
        QVERIFY(popup->mask().isEmpty());
        choice.showPopup();
        QTRY_VERIFY(!popup->ExpansionAnimating());
        const auto SELECTED = choice.choiceView()->visualRect(choice.model()->index(15, 0));
        QVERIFY(choice.choiceView()->viewport()->rect().contains(SELECTED));
        choice.hidePopup();
        choice.setEnabled(false);
        choice.showPopup();
        QVERIFY(!popup->isVisible());
    }

    void talentTierSelection()
    {
        SimulationOptions options;
        auto             *school = options.findChild<QComboBox *>("specialization");
        school->setCurrentIndex(school->findData("gfj"));
        auto *panel = options.findChild<desktop::TalentPanel *>(QStringLiteral("talents%1").arg(school->currentIndex()));
        QVERIFY(panel);
        QCOMPARE(panel->Selection().size(), 9);
        const auto &defaults = desktop::School(options.Specialization()).default_talents;
        QVERIFY(std::ranges::is_permutation(options.Config().talents, defaults));
        panel->ClearSelection();
        QVERIFY(options.Config().talents.empty());
        panel->RestoreSelection(panel->DefaultSelection());
        QVERIFY(!options.Config().talents.empty());
        auto *recipe = options.findChild<QCheckBox *>(QStringLiteral("recipe/gfj/孤锋破浪·5%伤害"));
        QVERIFY(recipe);
        recipe->setChecked(false);
        const auto savedRecipes = options.Config().recipes;
        const auto id = options.Snapshot();
        school->setCurrentIndex(school->findData("mw"));
        const auto &mwRecipes = desktop::School(desktop::Specialization::MO_WEN).default_recipes;
        QVERIFY(std::ranges::is_permutation(options.Config().recipes, mwRecipes));
        QString error;
        QVERIFY(options.RestoreSnapshot(id, error));
        QCOMPARE(options.Config().recipes, savedRecipes);
        QVERIFY(!panel->findChild<QToolButton *>("legacyTalentToggle"));
    }

    void timelineContinuousCursor()
    {
        Timeline timeline;
        timeline.resize(800, 240);
        Timeline::BuffItem buff;
        buff.name     = QStringLiteral("自身增益：紫气东来");
        buff.icon     = desktop::GameIcon(desktop::Specialization::TAI_XU, QStringLiteral("紫气东来")).pixmap(32, 32);
        buff.segments = {
            { 0, 1000, 1 }
        };
        timeline.SetBuffs({ buff });
        timeline.SetTimeRange(0, 1000);
        timeline.show();
        QSignalSpy cursor(&timeline, &Timeline::CursorTimeChanged);
        QSignalSpy leave(&timeline, &Timeline::CursorLeft);
        QTest::mouseMove(&timeline, QPoint(420, 155));
        QVERIFY(!cursor.isEmpty());
        QCOMPARE(cursor.last()[0].toDouble(), 500.0);
        QTest::mouseMove(&timeline, QPoint(610, 195));
        QCOMPARE(cursor.last()[0].toDouble(), 750.0);
        timeline.SetTimeRange(500, 1000);
        QCOMPARE(cursor.last()[0].toDouble(), 875.0);
        QTest::mouseMove(&timeline, QPoint(20, 195));
        QVERIFY(!leave.isEmpty());
        const int count = leave.size();
        QTest::mouseMove(&timeline, QPoint(610, 155));
        QEvent event(QEvent::Leave);
        QApplication::sendEvent(&timeline, &event);
        QCOMPARE(leave.size(), count + 1);
    }

    void historicalAttributesAndSeeking()
    {
        auto config = JX3DPS::engine::Scenario("tx");
        config.initial_qidian = 0;
        DebugSimulator debugger;
        debugger.SetOptions(config, 640, 913);
        QString error;
        QVERIFY2(debugger.Initialize(QStringLiteral("/scast 碎星辰\n/cast 三柴剑法"), error), qPrintable(error));
        while (!debugger.IsFinished()) debugger.Continue();
        desktop::CombatHistory history;
        history.Append(debugger.TakeHistory());
        const auto field = desktop::MacroOptions(desktop::Specialization::TAI_XU).resolve_buff("碎星辰");
        const auto active = history.At(32), expired = history.At(639);
        QVERIFY(active && expired);
        QCOMPARE(active->state.self_buff_stacks[field], 1);
        QCOMPARE(expired->state.self_buff_stacks[field], 0);
        QCOMPARE(history.At(32)->attributes, active->attributes);
        QVERIFY(!history.At(641));
        history.Clear();
        QVERIFY(!history.At(0));
    }

    void historyCheckpointReplay()
    {
        desktop::HistoryChunk chunk;
        chunk.initial.emplace();
        const auto catalog = desktop::Describe(desktop::Specialization::TAI_XU);
        chunk.initial->Resize(catalog.skills.size(), catalog.buffs.size());
        chunk.attributes.push_back({ 0, {} });
        for (int frame = 0; frame < 900; ++frame) {
            chunk.mutations.push_back(
                { frame, static_cast<unsigned>(frame), rt::MutationKind::RESOURCES, rt::INVALID_SLOT, false, frame % 11, frame, frame / 10 });
        }
        chunk.observedFrame = 900;
        desktop::CombatHistory history;
        history.Append(chunk);
        for (const int FRAME : { 899, 0, 255, 256, 511, 512, 257, 900, 300 }) {
            const auto result = history.At(FRAME);
            QVERIFY(result.has_value());
            QCOMPARE(result->state.energy, std::min(FRAME, 899));
            QCOMPARE(result->state.qidian, std::min(FRAME, 899) % 11);
        }
    }

    void timelineEventSelection()
    {
        Timeline timeline;
        timeline.resize(800, 210);
        timeline.show();
        Timeline::EventItem event{};
        event.timestamp = 500;
        event.name      = QStringLiteral("命中");
        event.damage    = 123;
        timeline.SetEvents({ event, event });
        timeline.SetTimeRange(0, 1000);
        int selected = -1;
        int clicks   = 0;
        connect(&timeline, &Timeline::EventClicked, this, [&](int index, const Timeline::EventItem &item) {
            selected = index;
            ++clicks;
            QCOMPARE(item.damage, qint64(123));
        });
        QTest::mouseClick(&timeline, Qt::LeftButton, {}, QPoint(400, 120));
        QCOMPARE(selected, 1);
        QTest::mouseClick(&timeline, Qt::LeftButton, {}, QPoint(200, 120));
        QCOMPARE(clicks, 1);
        QTest::mousePress(&timeline, Qt::LeftButton, {}, QPoint(400, 120));
        QTest::mouseMove(&timeline, QPoint(430, 120));
        QTest::mouseMove(&timeline, QPoint(400, 120));
        QTest::mouseRelease(&timeline, Qt::LeftButton, {}, QPoint(400, 120));
        QCOMPARE(clicks, 1);
        Timeline::BuffItem buff;
        buff.name     = QStringLiteral("Buff: sample");
        buff.color    = Qt::green;
        buff.segments = {
            { 0, 1000, 2 }
        };
        timeline.SetBuffs({ buff });
        timeline.SetTimeRange(0, 1000);
        QTest::mouseClick(&timeline, Qt::LeftButton, {}, QPoint(420, 120));
        QCOMPARE(clicks, 2);
        QSignalSpy range(&timeline, &Timeline::VisibleRangeChanged);
        for (int i = 0; i < 100; ++i) {
            timeline.ZoomIn();
        }
        QVERIFY(!range.isEmpty());
        QCOMPARE(range.last().at(1).toInt() - range.last().at(0).toInt(), 1);
        for (int i = 0; i < 100; ++i) {
            timeline.ZoomOut();
        }
        QCOMPARE(range.last().at(0).toInt(), 0);
        QCOMPARE(range.last().at(1).toInt(), 1000);
        timeline.Clear();
        QTest::mouseClick(&timeline, Qt::LeftButton, {}, QPoint(400, 120));
        QCOMPARE(clicks, 2);
    }

    void workbenchBuffAnalysis()
    {
        Workbench window;
        window.show();
        // This fixture follows the sword debuff at frame zero in isolation.
        QVERIFY(window.findChild<SimulationOptions *>()->Config().equipment.empty());
        auto *editor = window.findChild<CodeEditor *>("macroEditor");
        editor->setPlainText(
            QStringLiteral("/cast [qidian>=8] 无我无剑\n/cast [nobuff:碎星辰] 碎星辰\n/cast 三环套月"));

        window.findChild<QDoubleSpinBox *>("seconds")->setValue(60);
        auto *trace = window.findChild<QAction *>("singleTrace");
        trace->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(trace->isEnabled(), 10000);
        auto       *panel    = window.findChild<BuffPanel *>();
        const auto *coverage = panel->findChild<QTableWidget *>("buffCoverage");
        auto       *changes  = panel->findChild<QTableWidget *>("buffChanges");
        auto       *damage   = window.findChild<QTableView *>("damageEvents");
        auto       *views    = window.findChild<QTabWidget *>("analysisViews");
        QVERIFY(coverage->rowCount() >= 2);
        QVERIFY(changes->rowCount() > coverage->rowCount());
        QVERIFY(panel->findChild<QLabel *>("buffStatus")->text().contains(QStringLiteral("60.0000 / 60.0000")));
        QStringList reference;
        for (int row = 0; row < coverage->rowCount(); ++row) {
            for (int column = 0; column < coverage->columnCount(); ++column) {
                reference << coverage->item(row, column)->text();
            }
        }
        emit changes->cellActivated(0, 0);
        QCOMPARE(views->currentWidget(), damage);
        QVERIFY(damage->currentIndex().isValid());
        QVERIFY(damage->currentIndex().siblingAtColumn(5).data().toUInt() >= changes->item(0, 2)->text().toUInt());
        auto *scroll = window.findChild<QScrollArea *>("timelineScroll");
        views->setCurrentIndex(0);
        QCoreApplication::processEvents();
        scroll->setMaximumHeight(220);
        QCoreApplication::processEvents();
        QVERIFY(scroll->verticalScrollBar()->maximum() > 0);
        scroll->setMaximumHeight(QWIDGETSIZE_MAX);
        QCoreApplication::processEvents();
        const auto *history  = window.findChild<HistoryPanel *>("timelineHistory");
        auto       *timeline = window.findChild<Timeline *>("combatTimeline");
        QVERIFY(history && timeline);
        QVERIFY(!history->History().Empty());
        const auto OLD_ATTACK = history->History().At(16)->attributes.attack;
        window.findChild<QSpinBox *>("attackBase")->setValue(50000);
        QCOMPARE(history->History().At(16)->attributes.attack, OLD_ATTACK);
        window.findChild<QSpinBox *>("attackBase")->setValue(10000);
        timeline->SetTimeRange(0, 16000);
        const QPoint POSITION(timeline->width() / 3, 195);
        QMouseEvent move(QEvent::MouseMove, POSITION, timeline->mapToGlobal(POSITION), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(timeline, &move);
        QCoreApplication::processEvents();
        QVERIFY(!history->findChild<QLabel *>("historyTime")->text().startsWith("0.0000"));
        if (qEnvironmentVariableIsSet("JX3DPS_TEST_SCREENSHOT")) {
            auto *analysis = window.findChild<QDialog *>("resultAnalysis");
            QTest::qWait(250);
            QVERIFY(analysis->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                          QStringLiteral("-buff-timeline.png")));
            views->setCurrentWidget(panel);
            QTest::qWait(250);
            QVERIFY(analysis->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                          QStringLiteral("-buffs.png")));
            panel->findChild<QTabWidget *>("buffTabs")->setCurrentIndex(1);
            QTest::qWait(250);
            QVERIFY(analysis->grab().save(qEnvironmentVariable("JX3DPS_TEST_SCREENSHOT") +
                                          QStringLiteral("-buff-changes.png")));
        }
        auto *mode = window.findChild<QToolButton *>("debugButton");
        mode->setChecked(true);
        auto *session = window.findChild<DebugSession *>();
        session->AddBreakpoint(2);
        emit window.findChild<SimulationToolbar *>()->StartSimulationClicked();
        QCOMPARE(coverage->rowCount(), 1);
        QCOMPARE(coverage->item(0, 1)->text(), QStringLiteral("玄应回气"));
        session->Continue();
        QTRY_COMPARE(session->GetState(), DebugSession::PAUSED);
        QCOMPARE(session->GetDebugInfo().currentFrame, 0);
        QCOMPARE(coverage->rowCount(), 3);
        QStringList active;
        for (int row = 0; row < coverage->rowCount(); ++row)
            active << coverage->item(row, 1)->text();
        QVERIFY(active.contains("玄应回气") && active.contains("叠刃") && active.contains("三柴计时"));
        QCOMPARE(coverage->item(0, 4)->text(), QStringLiteral("0.0000"));
        QCOMPARE(coverage->item(0, 5)->text(), QStringLiteral("--"));
        session->RemoveBreakpoint(2);
        session->Continue();
        QTRY_COMPARE_WITH_TIMEOUT(session->GetState(), DebugSession::FINISHED, 10000);
        QStringList debug;
        for (int row = 0; row < coverage->rowCount(); ++row) {
            for (int column = 0; column < coverage->columnCount(); ++column) {
                debug << coverage->item(row, column)->text();
            }
        }
        QCOMPARE(debug, reference);
        session->Stop();
        mode->setChecked(false);
        window.findChild<QSpinBox *>("iterations")->setValue(1);
        emit window.findChild<SimulationToolbar *>()->StartSimulationClicked();
        QTRY_VERIFY_WITH_TIMEOUT(trace->isEnabled(), 10000);
        QCOMPARE(coverage->rowCount(), 0);
        QCOMPARE(changes->rowCount(), 0);
        QVERIFY(panel->TimelineBuffs().isEmpty());
        QVERIFY(window.close());
    }

    void closeDuringBatch()
    {
        Workbench window;
        window.show();
        window.findChild<QSpinBox *>("iterations")->setValue(1000000);
        window.findChild<QSpinBox *>("workers")->setValue(2);
        auto *toolbar = window.findChild<SimulationToolbar *>();
        emit  toolbar->StartSimulationClicked();
        QVERIFY(!toolbar->isEnabled());
        QVERIFY(window.findChild<QPushButton *>("cancelBatch")->isEnabled());
        QVERIFY(!window.close());
        QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 10000);
        QVERIFY(toolbar->isEnabled());
    }
};

QTEST_MAIN(DesktopTests)
#include "desktop_tests.moc"
