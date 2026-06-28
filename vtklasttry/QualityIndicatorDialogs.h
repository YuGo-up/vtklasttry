#pragma once

class QWidget;
class QComboBox;
class QDoubleSpinBox;
class QCheckBox;
class QTableWidget;
class QStatusBar;
class QObject;

namespace vtklasttry
{

// 单指标：折叠式“QI”设置面板，确定/应用写回主界面控件。
void showSingleMetricSettingsDialog(QWidget* parent,
                                    QComboBox* comboMetric,
                                    QDoubleSpinBox* spinThreshold,
                                    QComboBox* comboBadRule,
                                    QCheckBox* checkEnableCombo,
                                    QStatusBar* statusBar);

// 多指标：组合逻辑 + 组合条件表（与主界面同步），确定/应用写回。
void showMultiMetricSettingsDialog(QWidget* parent,
                                   QComboBox* comboLogicOp,
                                   QTableWidget* tableRuleConditions,
                                   QComboBox* primaryMetricCombo,
                                   QComboBox* primaryBadRuleCombo,
                                   QDoubleSpinBox* primaryThresholdSpin,
                                   QComboBox* templateCombo,
                                   QCheckBox* checkEnableCombo,
                                   QObject* mainReceiverForSlots,
                                   const char* slotMetricOrThresholdChanged,
                                   const char* slotAnyRuleTemplateChanged,
                                   QStatusBar* statusBar);

} // namespace vtklasttry
