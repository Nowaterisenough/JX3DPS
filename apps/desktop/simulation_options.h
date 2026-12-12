#ifndef DESKTOP_SIMULATION_OPTIONS_H
#define DESKTOP_SIMULATION_OPTIONS_H

#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <QJsonObject>
#include <QMap>
#include <QWidget>

#include "src/core/runtime/batch.hpp"

#include "attribute_gain_mode.h"
#include "runtime_catalog.h"

class QCheckBox;
class QSpinBox;
class QDoubleSpinBox;
class QLineEdit;
class QVBoxLayout;
class QComboBox;
class QTabWidget;
class QDialog;
class QAction;
class QTabBar;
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
    explicit SimulationOptions(QWidget *parent = nullptr);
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
    QWidget                        *TakeProfileBar();
    void                            SetAttributeGainResult(const SimulationResult &result);
    void                            ClearAttributeGains();
    desktop::GainComparisonMode     GainMode() const;
    bool                            AutoCalculateGains() const;
    void                            ShowEquipment();
    bool                            IsItemEnabled(const QString &name) const;
    void                            CloseAuxiliaryWindows();
    bool                            CheckFlowMacro(QString &error) const;
    void                            FocusFlowMacro();

    QAction *GainsAction() const;

signals:
    void SpecializationChanged();
    void InputsChanged();

private:
    std::map<std::string, std::string> SelectedPermanents(const QJsonObject &, desktop::Specialization) const;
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
    void            UpdateFlowMacro();
    void            UpdateTalentHeight();
    QWidget        *m_profileBar;
    QWidget        *m_attributePane;
    desktop::GameAttributePanel              *m_gameAttributes;
    desktop::AttributeGainsPanel             *m_gameGains;
    QTabBar                                  *m_permanentsInPanel;
    QDialog                                  *m_attributeEditor;
    QDialog                                  *m_equipmentDialog;
    QMap<QString, QSpinBox *>                 m_integers;
    QMap<QString, QDoubleSpinBox *>           m_decimals;
    QList<QCheckBox *>                        m_checks;
    using MacroItem = std::pair<QString, QCheckBox *>;
    std::vector<QList<MacroItem>>             m_macroItems;
    QJsonObject                               m_values;
    QJsonObject                               m_talents;
    CodeEditor                               *m_flowEditor;
    desktop::FlowTimelineEditor              *m_flowTimeline;
    QLabel                                   *m_flowStatus;
    QJsonObject                               m_flowValues;
    std::vector<JX3DPS::runtime::TargetEvent> m_flowEvents;
    QString                                   m_flowSource;
    QString                                   m_flowError;
    bool                                      m_flowInitialized = false;
    QJsonObject                               m_gainSnapshot;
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
