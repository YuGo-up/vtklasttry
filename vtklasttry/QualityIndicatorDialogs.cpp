#include "QualityIndicatorDialogs.h"

#include "RuleTablePanel.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QFrame>
#include <QGridLayout>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QStatusBar>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QHash>
#include <QObject>

namespace vtklasttry
{
namespace
{

class CollapsibleSection final : public QWidget
{
public:
    CollapsibleSection(const QString& title, QWidget* body, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_body(body)
        , m_plainTitle(title)
    {
        m_toggle = new QToolButton(this);
        m_toggle->setCheckable(true);
        m_toggle->setChecked(true);
        m_toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_toggle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        m_toggle->setStyleSheet(QStringLiteral(
            "QToolButton { border: 1px solid #888; border-radius: 3px; padding: 4px 6px; text-align: left; background: #f5f5f5; font-weight: bold; }"
            "QToolButton:checked { background: #e8e8e8; }"));
        m_body->setVisible(true);
        refreshTitle();

        QObject::connect(m_toggle, &QToolButton::toggled, this, [this](bool on) {
            m_body->setVisible(on);
            Q_UNUSED(on);
            refreshTitle();
        });

        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 2, 0, 2);
        lay->setSpacing(4);
        lay->addWidget(m_toggle);
        lay->addWidget(m_body);
    }

private:
    void refreshTitle()
    {
        const QString arrow = QString(m_toggle->isChecked() ? QChar(0x25BC) : QChar(0x25B6)) + QLatin1Char(' ');
        m_toggle->setText(arrow + m_plainTitle);
    }

    QToolButton* m_toggle = nullptr;
    QWidget* m_body = nullptr;
    QString m_plainTitle;
};

static void copyComboItems(QComboBox* dst, const QComboBox* src)
{
    if (!dst || !src)
        return;
    dst->clear();
    for (int i = 0; i < src->count(); ++i)
        dst->addItem(src->itemText(i), src->itemData(i));
}

static void setDialogButtonBoxChinese(QDialogButtonBox* bb)
{
    if (!bb)
        return;
    if (QAbstractButton* b = bb->button(QDialogButtonBox::Ok))
        b->setText(QString::fromWCharArray(L"\u786E\u5B9A"));
    if (QAbstractButton* b = bb->button(QDialogButtonBox::Cancel))
        b->setText(QString::fromWCharArray(L"\u53D6\u6D88"));
    if (QAbstractButton* b = bb->button(QDialogButtonBox::Apply))
        b->setText(QString::fromWCharArray(L"\u5E94\u7528"));
}

static void copyRuleTable(QTableWidget* dst, const QTableWidget* src)
{
    if (!dst || !src)
        return;
    dst->clear();
    dst->setColumnCount(src->columnCount());
    QStringList hdrs;
    for (int c = 0; c < src->columnCount(); ++c)
    {
        QTableWidgetItem* it = src->horizontalHeaderItem(c);
        hdrs << (it ? it->text() : QString::number(c));
    }
    dst->setHorizontalHeaderLabels(hdrs);
    dst->verticalHeader()->setVisible(src->verticalHeader()->isVisible());
    dst->setSelectionBehavior(src->selectionBehavior());
    dst->setSelectionMode(src->selectionMode());
    dst->setEditTriggers(src->editTriggers());
    dst->setRowCount(src->rowCount());
}

static void syncRuleTableRowsFromMain(QTableWidget* dialogTable,
                                      const QTableWidget* mainTable,
                                      QComboBox* primaryMetricCombo,
                                      QComboBox* primaryBadRuleCombo,
                                      QDoubleSpinBox* primaryThresholdSpin,
                                      QComboBox* templateCombo,
                                      QObject* recv,
                                      const char* slotMetric,
                                      const char* slotTpl)
{
    if (!dialogTable || !mainTable)
        return;
    const int n = mainTable->rowCount();
    dialogTable->setRowCount(n);
    for (int r = 0; r < n; ++r)
    {
        vtklasttry::RuleTablePanel::setupRuleTableRowWidgets(dialogTable,
                                                             r,
                                                             primaryMetricCombo,
                                                             primaryBadRuleCombo,
                                                             primaryThresholdSpin,
                                                             templateCombo,
                                                             recv,
                                                             slotMetric,
                                                             slotTpl);
        if (QComboBox* mcb = qobject_cast<QComboBox*>(mainTable->cellWidget(r, 0)))
        {
            if (QComboBox* dcb = qobject_cast<QComboBox*>(dialogTable->cellWidget(r, 0)))
            {
                const QString k = mcb->currentData().toString();
                const int ix = dcb->findData(k);
                if (ix >= 0)
                    dcb->setCurrentIndex(ix);
            }
        }
        if (QComboBox* rcb = qobject_cast<QComboBox*>(mainTable->cellWidget(r, 1)))
        {
            if (QComboBox* dcb = qobject_cast<QComboBox*>(dialogTable->cellWidget(r, 1)))
                dcb->setCurrentIndex(rcb->currentIndex());
        }
        if (QDoubleSpinBox* sp = qobject_cast<QDoubleSpinBox*>(mainTable->cellWidget(r, 2)))
        {
            if (QDoubleSpinBox* dsp = qobject_cast<QDoubleSpinBox*>(dialogTable->cellWidget(r, 2)))
                dsp->setValue(sp->value());
        }
        if (QComboBox* tcb = qobject_cast<QComboBox*>(mainTable->cellWidget(r, 3)))
        {
            if (QComboBox* dcb = qobject_cast<QComboBox*>(dialogTable->cellWidget(r, 3)))
            {
                const QString tk = tcb->currentData().toString();
                const int ix = dcb->findData(tk);
                if (ix >= 0)
                    dcb->setCurrentIndex(ix);
            }
        }
    }
    vtklasttry::RuleTablePanel::refreshRuleTableRowProperty(dialogTable);
}

static void ensureRuleTableRows(QTableWidget* mainTable,
                                int targetRows,
                                QComboBox* primaryMetricCombo,
                                QComboBox* primaryBadRuleCombo,
                                QDoubleSpinBox* primaryThresholdSpin,
                                QComboBox* templateCombo,
                                QObject* recv,
                                const char* slotMetric,
                                const char* slotTpl)
{
    if (!mainTable)
        return;
    const int want = targetRows < 2 ? 2 : targetRows;
    while (mainTable->rowCount() < want)
    {
        const int r = mainTable->rowCount();
        mainTable->insertRow(r);
        vtklasttry::RuleTablePanel::setupRuleTableRowWidgets(mainTable,
                                                             r,
                                                             primaryMetricCombo,
                                                             primaryBadRuleCombo,
                                                             primaryThresholdSpin,
                                                             templateCombo,
                                                             recv,
                                                             slotMetric,
                                                             slotTpl);
    }
    while (mainTable->rowCount() > want)
        mainTable->removeRow(mainTable->rowCount() - 1);
    vtklasttry::RuleTablePanel::refreshRuleTableRowProperty(mainTable);
}

static void copyRuleTableBackToMain(QTableWidget* mainTable,
                                    const QTableWidget* dialogTable,
                                    QComboBox* primaryMetricCombo,
                                    QComboBox* primaryBadRuleCombo,
                                    QDoubleSpinBox* primaryThresholdSpin,
                                    QComboBox* templateCombo,
                                    QObject* recv,
                                    const char* slotMetric,
                                    const char* slotTpl)
{
    if (!mainTable || !dialogTable)
        return;
    const int n = dialogTable->rowCount();
    ensureRuleTableRows(mainTable, n, primaryMetricCombo, primaryBadRuleCombo, primaryThresholdSpin, templateCombo, recv, slotMetric, slotTpl);

    for (int r = 0; r < n; ++r)
    {
        if (!mainTable->cellWidget(r, 0))
        {
            vtklasttry::RuleTablePanel::setupRuleTableRowWidgets(mainTable,
                                                                 r,
                                                                 primaryMetricCombo,
                                                                 primaryBadRuleCombo,
                                                                 primaryThresholdSpin,
                                                                 templateCombo,
                                                                 recv,
                                                                 slotMetric,
                                                                 slotTpl);
        }
        if (QComboBox* sm = qobject_cast<QComboBox*>(dialogTable->cellWidget(r, 0)))
        {
            if (QComboBox* dm = qobject_cast<QComboBox*>(mainTable->cellWidget(r, 0)))
            {
                const QString k = sm->currentData().toString();
                const int ix = dm->findData(k);
                if (ix >= 0)
                    dm->setCurrentIndex(ix);
            }
        }
        if (QComboBox* sr = qobject_cast<QComboBox*>(dialogTable->cellWidget(r, 1)))
        {
            if (QComboBox* dr = qobject_cast<QComboBox*>(mainTable->cellWidget(r, 1)))
                dr->setCurrentIndex(sr->currentIndex());
        }
        if (QDoubleSpinBox* ss = qobject_cast<QDoubleSpinBox*>(dialogTable->cellWidget(r, 2)))
        {
            if (QDoubleSpinBox* ds = qobject_cast<QDoubleSpinBox*>(mainTable->cellWidget(r, 2)))
                ds->setValue(ss->value());
        }
        if (QComboBox* st = qobject_cast<QComboBox*>(dialogTable->cellWidget(r, 3)))
        {
            if (QComboBox* dt = qobject_cast<QComboBox*>(mainTable->cellWidget(r, 3)))
            {
                const QString tk = st->currentData().toString();
                const int ix = dt->findData(tk);
                if (ix >= 0)
                    dt->setCurrentIndex(ix);
            }
        }
    }
    vtklasttry::RuleTablePanel::refreshRuleTableRowProperty(mainTable);
}

} // namespace

void showSingleMetricSettingsDialog(QWidget* parent,
                                    QComboBox* comboMetric,
                                    QDoubleSpinBox* spinThreshold,
                                    QComboBox* comboBadRule,
                                    QCheckBox* checkEnableCombo,
                                    QStatusBar* statusBar)
{
    if (!comboMetric || !spinThreshold || !comboBadRule || !checkEnableCombo)
        return;

    QDialog dlg(parent);
    dlg.setWindowTitle(QString::fromWCharArray(L"\u8D28\u91CF\u6307\u6807\u8BBE\u7F6E\uFF08\u5355\u6307\u6807\uFF09"));
    dlg.resize(520, 560);

    auto* root = new QVBoxLayout(&dlg);

    auto* hint = new QLabel(QString::fromWCharArray(
        L"\u6298\u53E0\u5404\u9879\u8BBE\u7F6E\u9608\u503C\u4E0E\u5224\u5B9A\uFF1B\u5E95\u90E8\u9009\u62E9\u4E3B\u6307\u6807\u540E\uFF0C\u786E\u5B9A/\u5E94\u7528\u5C06\u540C\u6B65\u5230\u4FA7\u680F\u5E76\u5207\u6362\u4E3A\u5355\u6307\u6807\u6A21\u5F0F\u3002"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* primaryBox = new QGroupBox(QString::fromWCharArray(L"\u4E3B\u6307\u6807\uFF08\u4E0E\u8BA1\u7B97/\u663E\u793A\u540C\u6B65\uFF09"));
    auto* primaryLay = new QHBoxLayout(primaryBox);
    auto* primaryCombo = new QComboBox(primaryBox);
    copyComboItems(primaryCombo, comboMetric);
    primaryCombo->setCurrentIndex(comboMetric->currentIndex());
    primaryLay->addWidget(new QLabel(QString::fromWCharArray(L"\u5F53\u524D\u4E3B\u6307\u6807")));
    primaryLay->addWidget(primaryCombo, 1);
    root->addWidget(primaryBox);

    QHash<QString, double> thrByKey;
    QHash<QString, QString> ruleByKey; // "ge"/"le"
    QHash<QString, bool> skipByKey;

    const QString curKey = comboMetric->currentData().toString();
    const double curThr = spinThreshold->value();
    const QString curRule = comboBadRule->currentData().toString();
    for (int i = 0; i < comboMetric->count(); ++i)
    {
        const QString k = comboMetric->itemData(i).toString();
        if (k.isEmpty())
            continue;
        thrByKey[k] = (k == curKey) ? curThr : 5.0;
        ruleByKey[k] = (k == curKey) ? curRule : QStringLiteral("ge");
        skipByKey[k] = false;
    }

    auto* scroll = new QScrollArea(&dlg);
    scroll->setWidgetResizable(true);
    auto* scrollContent = new QWidget;
    auto* v = new QVBoxLayout(scrollContent);
    v->setSpacing(6);

    for (int i = 0; i < comboMetric->count(); ++i)
    {
        const QString key = comboMetric->itemData(i).toString();
        const QString title = comboMetric->itemText(i);
        if (key.isEmpty())
            continue;

        auto* body = new QWidget;
        auto* gl = new QGridLayout(body);
        gl->setContentsMargins(8, 4, 8, 8);
        auto* sp = new QDoubleSpinBox(body);
        sp->setDecimals(6);
        sp->setRange(0.0, 1e9);
        sp->setValue(thrByKey.value(key));
        auto* rc = new QComboBox(body);
        rc->addItem(QString::fromWCharArray(L"\u574F\uFF1Aq \u2265 \u9608\u503C"), "ge");
        rc->addItem(QString::fromWCharArray(L"\u574F\uFF1Aq \u2264 \u9608\u503C"), "le");
        {
            const int ix = rc->findData(ruleByKey.value(key));
            if (ix >= 0)
                rc->setCurrentIndex(ix);
        }
        auto* sk = new QCheckBox(QString::fromWCharArray(L"\u53D6\u6D88\u8BC4\u4F30\uFF08\u4E0D\u4F5C\u4E3A\u4E3B\u6307\u6807\uFF09"), body);
        sk->setChecked(skipByKey.value(key));
        gl->addWidget(new QLabel(QString::fromWCharArray(L"\u9608\u503C")), 0, 0);
        gl->addWidget(sp, 0, 1);
        gl->addWidget(new QLabel(QString::fromWCharArray(L"\u574F\u5355\u5143\u5224\u5B9A")), 1, 0);
        gl->addWidget(rc, 1, 1);
        gl->addWidget(sk, 2, 0, 1, 2);

        QObject::connect(sp, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [key, &thrByKey, sp]() { thrByKey[key] = sp->value(); });
        QObject::connect(rc, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [key, &ruleByKey, rc]() {
            ruleByKey[key] = rc->currentData().toString();
        });
        QObject::connect(sk, &QCheckBox::toggled, &dlg, [key, &skipByKey, sk]() { skipByKey[key] = sk->isChecked(); });

        const QString secTitle = QStringLiteral("QI-%1").arg(title);
        v->addWidget(new CollapsibleSection(secTitle, body, scrollContent));
    }
    v->addStretch(1);
    scroll->setWidget(scrollContent);
    root->addWidget(scroll, 1);

    // --- 阈值倾向：滑块与 Good/Warn/Fail/Worse 四档同宽对齐（与滑块列同列）---
    auto* bottomFrame = new QFrame;
    bottomFrame->setFrameShape(QFrame::StyledPanel);
    auto* bottomLay = new QVBoxLayout(bottomFrame);
    auto* sld = new QSlider(Qt::Horizontal);
    sld->setRange(0, 100);
    sld->setValue(50);
    auto* sldLab = new QLabel(QString::fromWCharArray(L"\u6807\u51C6"));

    auto connectSliderLabel = [sld, sldLab]() {
        const int v = sld->value();
        if (v < 34)
            sldLab->setText(QString::fromWCharArray(L"\u504F\u5BBD\u677E"));
        else if (v > 66)
            sldLab->setText(QString::fromWCharArray(L"\u504F\u4E25\u683C"));
        else
            sldLab->setText(QString::fromWCharArray(L"\u6807\u51C6"));
    };
    connectSliderLabel();
    QObject::connect(sld, &QSlider::valueChanged, &dlg, [connectSliderLabel](int) { connectSliderLabel(); });

    auto mkDot = [](const QString& bg) {
        auto* lab = new QLabel;
        lab->setFixedSize(14, 14);
        lab->setStyleSheet(QStringLiteral("background:%1; border-radius:7px; border:1px solid #444;").arg(bg));
        return lab;
    };

    auto* thrGrid = new QGridLayout;
    thrGrid->setColumnStretch(1, 1);
    thrGrid->addWidget(new QLabel(QString::fromWCharArray(L"\u9608\u503C\u503E\u5411")), 0, 0, Qt::AlignVCenter);
    thrGrid->addWidget(sld, 0, 1);
    thrGrid->addWidget(sldLab, 0, 2, Qt::AlignVCenter);

    auto* bandRow = new QWidget;
    auto* bandLay = new QHBoxLayout(bandRow);
    bandLay->setContentsMargins(0, 6, 0, 0);
    auto addLevelCell = [&mkDot, bandLay](const QString& text, const QString& color) {
        auto* cell = new QWidget;
        auto* h = new QHBoxLayout(cell);
        h->setContentsMargins(0, 0, 0, 0);
        h->addStretch(1);
        h->addWidget(new QLabel(text));
        h->addWidget(mkDot(color));
        h->addStretch(1);
        bandLay->addWidget(cell, 1);
    };
    addLevelCell(QStringLiteral("Good"), QStringLiteral("#2ecc71"));
    addLevelCell(QStringLiteral("Warn"), QStringLiteral("#f1c40f"));
    addLevelCell(QStringLiteral("Fail"), QStringLiteral("#e67e22"));
    addLevelCell(QStringLiteral("Worse"), QStringLiteral("#c0392b"));
    thrGrid->addWidget(bandRow, 1, 1);

    bottomLay->addLayout(thrGrid);
    root->addWidget(bottomFrame);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
    setDialogButtonBoxChinese(bb);
    root->addWidget(bb);

    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto applyFn = [&]() -> bool {
        const QString pk = primaryCombo->currentData().toString();
        if (pk.isEmpty())
            return false;
        if (skipByKey.value(pk, false))
        {
            QMessageBox::warning(&dlg,
                                 QString::fromWCharArray(L"\u63D0\u793A"),
                                 QString::fromWCharArray(L"\u4E3B\u6307\u6807\u5DF2\u52FE\u9009\u201C\u53D6\u6D88\u8BC4\u4F30\u201D\uFF0C\u8BF7\u53D6\u6D88\u8BE5\u52FE\u9009\u6216\u66F4\u6362\u4E3B\u6307\u6807\u3002"));
            return false;
        }
        checkEnableCombo->setChecked(false);
        const int mix = comboMetric->findData(pk);
        if (mix >= 0)
            comboMetric->setCurrentIndex(mix);
        spinThreshold->setValue(thrByKey.value(pk));
        const QString rk = ruleByKey.value(pk);
        const int rix = comboBadRule->findData(rk);
        if (rix >= 0)
            comboBadRule->setCurrentIndex(rix);
        if (statusBar)
            statusBar->showMessage(QString::fromWCharArray(L"\u5DF2\u5E94\u7528\u5355\u6307\u6807\u8D28\u91CF\u8BBE\u7F6E\u3002"));
        return true;
    };

    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (applyFn())
            dlg.accept();
    });

    if (QAbstractButton* ap = bb->button(QDialogButtonBox::Apply))
        QObject::connect(ap, &QAbstractButton::clicked, &dlg, [&]() { applyFn(); });

    dlg.exec();
}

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
                                   QStatusBar* statusBar)
{
    if (!comboLogicOp || !tableRuleConditions || !primaryMetricCombo || !primaryBadRuleCombo || !primaryThresholdSpin || !templateCombo
        || !checkEnableCombo)
        return;

    QDialog dlg(parent);
    dlg.setWindowTitle(QString::fromWCharArray(L"\u8D28\u91CF\u6307\u6807\u8BBE\u7F6E\uFF08\u591A\u6307\u6807\u7EC4\u5408\uFF09"));
    dlg.resize(640, 560);

    auto* root = new QVBoxLayout(&dlg);
    auto* hint = new QLabel(QString::fromWCharArray(
        L"\u7F16\u8F91\u7EC4\u5408\u903B\u8F91\u4E0E\u6761\u4EF6\u8868\uFF1B\u786E\u5B9A/\u5E94\u7528\u540E\u5C06\u540C\u6B65\u5230\u4E3B\u754C\u9762\u5E76\u542F\u7528\u591A\u6307\u6807\u6A21\u5F0F\u3002"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    // 逻辑区（可折叠标题）
    auto* logicBody = new QWidget;
    auto* logicLay = new QHBoxLayout(logicBody);
    auto* logicClone = new QComboBox(logicBody);
    copyComboItems(logicClone, comboLogicOp);
    logicClone->setCurrentIndex(comboLogicOp->currentIndex());
    logicLay->addWidget(new QLabel(QString::fromWCharArray(L"\u7EC4\u5408\u903B\u8F91")));
    logicLay->addWidget(logicClone, 1);
    root->addWidget(new CollapsibleSection(QString::fromWCharArray(L"\u7EC4\u5408\u903B\u8F91\uFF08AND/OR\uFF09"), logicBody, &dlg));

    // 表格区：独立 QTableWidget，避免直接操作主窗口表结构时与 RuleTablePanel 冲突
    auto* tableBody = new QWidget;
    auto* tableLay = new QVBoxLayout(tableBody);
    auto* tbl = new QTableWidget(tableBody);
    copyRuleTable(tbl, tableRuleConditions);
    syncRuleTableRowsFromMain(tbl,
                              tableRuleConditions,
                              primaryMetricCombo,
                              primaryBadRuleCombo,
                              primaryThresholdSpin,
                              templateCombo,
                              nullptr,
                              nullptr,
                              nullptr);

    tbl->setMinimumHeight(220);
    tableLay->addWidget(tbl);

    auto* btnRow = new QHBoxLayout;
    auto* btnAdd = new QPushButton(QString::fromWCharArray(L"\u6DFB\u52A0\u6761\u4EF6"), tableBody);
    auto* btnRem = new QPushButton(QString::fromWCharArray(L"\u5220\u9664\u9009\u4E2D\u884C"), tableBody);
    btnRow->addWidget(btnAdd);
    btnRow->addWidget(btnRem);
    btnRow->addStretch(1);
    tableLay->addLayout(btnRow);

    QObject::connect(btnAdd, &QPushButton::clicked, &dlg, [&]() {
        vtklasttry::RuleTablePanel::onAddRuleRow(tbl,
                                                 primaryMetricCombo,
                                                 primaryBadRuleCombo,
                                                 primaryThresholdSpin,
                                                 templateCombo,
                                                 statusBar,
                                                 true,
                                                 nullptr,
                                                 nullptr,
                                                 nullptr);
    });
    QObject::connect(btnRem, &QPushButton::clicked, &dlg, [&]() {
        vtklasttry::RuleTablePanel::onRemoveRuleRow(tbl, statusBar, true, &dlg);
    });

    root->addWidget(new CollapsibleSection(QString::fromWCharArray(L"\u7EC4\u5408\u6761\u4EF6\uFF08\u8868\u683C\uFF09"), tableBody, &dlg), 1);

    auto* bottomFrame = new QFrame;
    bottomFrame->setFrameShape(QFrame::StyledPanel);
    auto* bottomLay = new QVBoxLayout(bottomFrame);
    auto* sld = new QSlider(Qt::Horizontal);
    sld->setRange(0, 100);
    sld->setValue(50);
    auto* sldLab = new QLabel(QString::fromWCharArray(L"\u6807\u51C6"));
    QObject::connect(sld, &QSlider::valueChanged, &dlg, [sld, sldLab](int v) {
        if (v < 34)
            sldLab->setText(QString::fromWCharArray(L"\u504F\u5BBD\u677E"));
        else if (v > 66)
            sldLab->setText(QString::fromWCharArray(L"\u504F\u4E25\u683C"));
        else
            sldLab->setText(QString::fromWCharArray(L"\u6807\u51C6"));
    });

    auto mkDotMulti = [](const QString& bg) {
        auto* lab = new QLabel;
        lab->setFixedSize(14, 14);
        lab->setStyleSheet(QStringLiteral("background:%1; border-radius:7px; border:1px solid #444;").arg(bg));
        return lab;
    };

    auto* thrGrid = new QGridLayout;
    thrGrid->setColumnStretch(1, 1);
    thrGrid->addWidget(new QLabel(QString::fromWCharArray(L"\u9608\u503C\u503E\u5411")), 0, 0, Qt::AlignVCenter);
    thrGrid->addWidget(sld, 0, 1);
    thrGrid->addWidget(sldLab, 0, 2, Qt::AlignVCenter);

    auto* bandRow = new QWidget;
    auto* bandLay = new QHBoxLayout(bandRow);
    bandLay->setContentsMargins(0, 6, 0, 0);
    auto addLevelCellMulti = [&mkDotMulti, bandLay](const QString& text, const QString& color) {
        auto* cell = new QWidget;
        auto* h = new QHBoxLayout(cell);
        h->setContentsMargins(0, 0, 0, 0);
        h->addStretch(1);
        h->addWidget(new QLabel(text));
        h->addWidget(mkDotMulti(color));
        h->addStretch(1);
        bandLay->addWidget(cell, 1);
    };
    addLevelCellMulti(QStringLiteral("Good"), QStringLiteral("#2ecc71"));
    addLevelCellMulti(QStringLiteral("Warn"), QStringLiteral("#f1c40f"));
    addLevelCellMulti(QStringLiteral("Fail"), QStringLiteral("#e67e22"));
    addLevelCellMulti(QStringLiteral("Worse"), QStringLiteral("#c0392b"));
    thrGrid->addWidget(bandRow, 1, 1);

    bottomLay->addLayout(thrGrid);
    root->addWidget(bottomFrame);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
    setDialogButtonBoxChinese(bb);
    root->addWidget(bb);

    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto applyFn = [&]() {
        checkEnableCombo->setChecked(true);
        comboLogicOp->setCurrentIndex(logicClone->currentIndex());
        copyRuleTableBackToMain(tableRuleConditions,
                                tbl,
                                primaryMetricCombo,
                                primaryBadRuleCombo,
                                primaryThresholdSpin,
                                templateCombo,
                                mainReceiverForSlots,
                                slotMetricOrThresholdChanged,
                                slotAnyRuleTemplateChanged);
        if (mainReceiverForSlots && slotMetricOrThresholdChanged)
            QMetaObject::invokeMethod(mainReceiverForSlots, slotMetricOrThresholdChanged);
        if (statusBar)
            statusBar->showMessage(QString::fromWCharArray(L"\u5DF2\u5E94\u7528\u591A\u6307\u6807\u7EC4\u5408\u8BBE\u7F6E\u3002"));
    };

    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        applyFn();
        dlg.accept();
    });

    if (QAbstractButton* ap = bb->button(QDialogButtonBox::Apply))
        QObject::connect(ap, &QAbstractButton::clicked, &dlg, applyFn);

    dlg.exec();
}

} // namespace vtklasttry
