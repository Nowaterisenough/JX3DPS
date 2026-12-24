#ifndef DESKTOP_SIMULATION_OPTIONS_H
#define DESKTOP_SIMULATION_OPTIONS_H

#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QWidget>

#include "src/core/runtime/batch.hpp"

#include "attribute_gain_mode.h"
#include "runtime_catalog.h"

class QCheckBox;
class QMenu;
class QToolButton;
class QPushButton;
class EquipmentPanel;
class QSpinBox;
class QDoubleSpinBox;
class QLineEdit;
class QListWidget;
class QVBoxLayout;
class QComboBox;
class QTabWidget;
class QDialog;
class QAction;
class QLabel;
class CodeEditor;
struct SimulationResult;

namespace desktop {
class TalentPanel;
class GameAttributePanel;
class AttributeGainsPanel;
} // namespace desktop

namespace desktop {
class FlowTimelineEditor;
} // namespace desktop

class SimulationOptions : public QWidget
{
    Q_OBJECT

public:
    enum class Mode { Workbench, Member };
    explicit SimulationOptions(QWidget *parent = nullptr, Mode mode=Mode::Workbench);
    static void ValidateMemberLoadout(const desktop::Config &cfg, const QJsonObject &loadout);
    void LoadMember(const desktop::Config &cfg,const QJsonObject &loadout,const QJsonArray &talentIds={});
    desktop::Config MemberConfig() const;
    QJsonObject MemberLoadout() const {return m_loadout;}
    QJsonArray MemberTalents() const;
    ~SimulationOptions() override;

    // Wrapped descriptions must not expand the entire workspace.
    int heightForWidth(int) const override { return minimumSizeHint().height(); }

    JX3DPS::runtime::season50::Config Config() const;
    desktop::Config                 ActiveConfig() const;
    desktop::Specialization         Specialization() const;
    JX3DPS::runtime::BatchOptions   Batch() const;
    void                            SaveSettings() const;
    QString                         ProfileName() const;
    QJsonObject                     Snapshot() const;
    bool                            RestoreSnapshot(const QJsonObject &snapshot, QString &error);
    bool                            ExportConfiguration(const QString &path, QString &error) const;
    bool                            ImportConfiguration(const QString &path, QString &error);
    bool                            ImportAttributes(const QJsonObject &attributes, QString &error);
    void                            SetInputsEnabled(bool enabled);
    void                            ShowAttributeGains();
    QWidget                        *TakeComparison(QWidget *parent);
    void                            ShowFlow();
    void                            AttachRunBar(QWidget *bar);
    void                            SetRunMenu(QMenu *menu);
    void                            ShowProfiles();
    int                             DurationFrames() const;
    void                            SetEncounter(const JX3DPS::runtime::season50::Encounter &plan, const QString &source);
    QString                         FlowSource() const { return m_flowSource; }
    void                            SetAttributeGainResult(const SimulationResult &result);
    void                            ClearAttributeGains();
    void                            SetGainMacroMatches(bool matches);
    desktop::GainComparisonMode     GainMode() const;
    bool                            AutoCalculateGains() const;
    void                            ShowEquipment();
    bool                            IsItemEnabled(const QString &name) const;
    void                            CloseAuxiliaryWindows();
    bool                            CheckFlowMacro(QString &error) const;
    void                            FocusFlowMacro();
    QString                         SeedError() const;
    void                            FocusSeed();

    QAction *GainsAction() const;

signals:
    void SpecializationChanged();
    void InputsChanged();
    void ProfileNotice(const QString &message);

private:
    Mode m_mode;
    bool m_equipmentEdited=false;
    std::vector<std::string> m_existingEffects;
    std::optional<int> m_existingScore;
    int m_existingGap=0;
    std::map<std::string, std::string> SelectedPermanents(const QJsonObject &, desktop::Specialization) const;
    bool                              eventFilter(QObject *watched, QEvent *event) override;
    void                              BindConfigurationInputs();
    void                              QueueRefresh();
    void                              SetCheckBox(QCheckBox *input, bool checked);
    const QJsonObject                &Values() const { return m_values; }
    JX3DPS::runtime::season50::Config ConfigFromValues(const QJsonObject                            &values,
                                                       desktop::Specialization                       spec,
                                                       const QJsonArray                             &talents,
                                                       std::span<const JX3DPS::runtime::TargetEvent> events = {}) const;
    QJsonObject     NormalizeSnapshot(const QJsonObject &snapshot) const;
    bool            ValidateSnapshot(const QJsonObject &snapshot, QString &error) const;
    void            SetupProfiles(QVBoxLayout *layout);
    void            RefreshGameAttributes();
    void            ApplyEquipment(const QJsonObject &items, bool active);
    void            UpdateEquipmentSource();
    int             LightWeaponGap() const;
    void            UpdateEquippedItems(const QJsonObject &items);
    static bool     ValidateLoadout(const QJsonObject &state, const QJsonObject &values,
                                    desktop::Specialization spec, QString &error);
    void            UpdateFlowMacro();
    QDialog        *m_flowDialog;
    QToolButton    *m_runMenu;
    QWidget        *m_profileBar;
    QWidget        *m_attributePane;
    desktop::GameAttributePanel              *m_gameAttributes;
    desktop::AttributeGainsPanel             *m_gameGains;
    QWidget                                  *m_permanentViewport = nullptr;
    QDialog                                  *m_attributeEditor;
    QDialog                                  *m_equipmentDialog;
    EquipmentPanel                           *m_equipment;
    QLabel                                   *m_equipmentUsage;
    QLabel                                   *m_attributeNote;
    QPushButton                              *m_equipmentSource;
    QJsonObject                               m_loadout;
    QLabel                                   *m_equipmentStatsTitle;
    std::vector<std::pair<QLabel *, QLabel *>> m_equipmentStats;
    QMap<QString, QSpinBox *>                 m_integers;
    QMap<QString, QDoubleSpinBox *>           m_decimals;
    QList<QCheckBox *>                        m_checks;
    QListWidget                              *m_equipmentEffects;
    QLabel                                   *m_effectsEmpty;
    QLabel                                   *m_effectsCount;
    QJsonObject                               m_equippedItems;
    std::vector<std::string>                  m_activeEffects;
    QJsonObject                               m_values;
    QJsonObject                               m_talents;
    CodeEditor                               *m_flowEditor;
    desktop::FlowTimelineEditor              *m_flowTimeline;
    QLabel                                   *m_flowStatus;
    QJsonObject                               m_flowValues;
    QJsonObject                               m_encounter;
    std::vector<JX3DPS::runtime::TargetEvent> m_flowEvents;
    QString                                   m_flowSource;
    QString                                   m_flowError;
    bool                                      m_flowInitialized = false;
    QJsonObject                               m_gainSnapshot;
    bool                                      m_gainMacroMatches = true;
    QString                                   m_panelSchool;
    QString                                   m_profileName;
    QJsonObject                               m_panelDrafts;
    bool                                      m_refreshQueued  = false;
    std::vector<desktop::TalentPanel *>       m_talentPanels{};
    std::vector<QWidget *>                    m_inputPanels;
    QComboBox                                                                               *m_specialization;
    std::vector<QComboBox *>                                                                 m_permanents;
    QSpinBox                                                                                *m_iterations;
    QSpinBox                                                                                *m_workers;
    QDoubleSpinBox                                                                          *m_seconds;
    QLineEdit                                                                               *m_seed;
    QComboBox                                                                               *m_seedMode;
};

#endif
