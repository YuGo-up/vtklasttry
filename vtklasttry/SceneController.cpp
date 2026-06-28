#include "SceneController.h"

#include <algorithm>
#include <array>

#include <QFileInfo>

#include <vtkCallbackCommand.h>
#include <vtkCellPicker.h>
#include <vtkCommand.h>
#include <vtkCellTypes.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkLegendBoxActor.h>
#include <vtkLookupTable.h>
#include <vtkNamedColors.h>
#include <vtkNew.h>
#include <vtkOutlineFilter.h>
#include <vtkRenderer.h>
#include <vtkScalarBarActor.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>
#include <vtkExtractCells.h>
#include <vtkDataSetMapper.h>
#include <vtkIdList.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkCamera.h>
#include <vtkGeometryFilter.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkDataSetSurfaceFilter.h>
#include <vtkPlaneSource.h>
#include <vtkMapper.h>
#include <vtkCellData.h>
#include <vtkUnsignedCharArray.h>
#include <vtkIdTypeArray.h>
#include <vtkUnstructuredGrid.h>

#include "mainwindow.h"
#include "UiLog.h"
#include "RuleEngine.h"
#include "BadCellsPanel.h"
#include "SelectionController.h"
#include "PickController.h"
#include "MetricNameResolver.h"

namespace
{
static const std::vector<std::array<double, 3>>& pathologicLegendColors()
{
    // Saturated, screen-friendly colors (readable on dark blue background + mesh overlay).
    static const std::vector<std::array<double, 3>> k = {
        { {1.00, 0.90, 0.15} }, // yellow
        { {1.00, 0.55, 0.12} }, // orange
        { {0.25, 0.95, 0.88} }, // bright teal (avoid near-background teal)
        { {1.00, 0.38, 0.38} }, // bright coral / red
        { {1.00, 0.25, 0.92} }, // vivid magenta
        { {1.00, 0.62, 0.78} }, // bright pink
        { {0.98, 0.72, 0.35} }, // amber (replace low-contrast brown)
        { {0.70, 0.58, 1.00} }, // light purple-blue
        { {0.35, 0.95, 1.00} }, // cyan
        { {0.88, 0.48, 1.00} }, // purple
    };
    return k;
}

// Full-width digits / dot so CJK metric names and numbers look balanced at one VTK font size.
static QString toFullWidthNumberString(const QString& s)
{
    QString out;
    out.reserve(s.size());
    for (QChar c : s)
    {
        const ushort u = c.unicode();
        if (u >= '0' && u <= '9')
            out += QChar(static_cast<ushort>(0xFF10 + (u - '0')));
        else if (c == QLatin1Char('.'))
            out += QChar(0xFF0E); // fullwidth full stop
        else
            out += c;
    }
    return out;
}

static QString pickChineseFontFile()
{
    const QStringList candidates = {
        QStringLiteral("C:/Windows/Fonts/msyh.ttc"),
        QStringLiteral("C:/Windows/Fonts/msyh.ttf"),
        QStringLiteral("C:/Windows/Fonts/msyhl.ttc"),
        QStringLiteral("C:/Windows/Fonts/simhei.ttf"),
        QStringLiteral("C:/Windows/Fonts/simsun.ttc"),
        QStringLiteral("C:/Windows/Fonts/simsun.ttf"),
        QStringLiteral("C:/Windows/Fonts/arialuni.ttf")
    };
    for (const QString& p : candidates)
    {
        if (QFileInfo::exists(p))
            return p;
    }
    return QString();
}

static void onLeftButtonPressPick(vtkObject*, unsigned long, void* clientData, void*)
{
    mainwindow* self = reinterpret_cast<mainwindow*>(clientData);
    if (!self)
        return;
    self->pickFromInteractor();
}
} // namespace

namespace vtklasttry
{
void SceneController::initVtkScene(mainwindow* w)
{
    if (!w)
        return;

    vtkNew<vtkNamedColors> colors;
    std::array<unsigned char, 4> bkg{ { 26, 51, 102, 255 } };
    colors->SetColor("BkgColor", bkg[0], bkg[1], bkg[2], bkg[3]);

    w->rendererSp() = vtkSmartPointer<vtkRenderer>::New();
    w->rendererSp()->SetBackground(colors->GetColor3d("BkgColor").GetData());

    w->renderWindowSp() = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    w->renderWindowSp()->AddRenderer(w->rendererSp());
    w->vtkWidget()->SetRenderWindow(w->renderWindowSp());

    w->cellPickerSp() = vtkSmartPointer<vtkCellPicker>::New();
    w->cellPickerSp()->SetTolerance(0.0005);
    w->pickCallbackSp() = vtkSmartPointer<vtkCallbackCommand>::New();
    w->pickCallbackSp()->SetCallback(onLeftButtonPressPick);
    w->pickCallbackSp()->SetClientData(w);
    if (w->vtkWidget() && w->vtkWidget()->GetInteractor())
        w->vtkWidget()->GetInteractor()->AddObserver(vtkCommand::LeftButtonPressEvent, w->pickCallbackSp(), 0.0);

    w->lutSp() = vtkSmartPointer<vtkLookupTable>::New();
    w->lutSp()->SetNumberOfTableValues(256);
    // Single-metric base colormap: keep red reserved for "bad cell" overlays.
    // Use a blue -> yellow ramp (no red).
    w->lutSp()->SetHueRange(0.667, 0.167);
    w->lutSp()->Build();

    w->scalarBarSp() = vtkSmartPointer<vtkScalarBarActor>::New();
    w->scalarBarSp()->SetLookupTable(w->lutSp());
    w->scalarBarSp()->SetTitle("Quality");
    w->scalarBarSp()->SetNumberOfLabels(5);
    w->scalarBarSp()->SetWidth(0.10);
    w->scalarBarSp()->SetHeight(0.45);
    w->scalarBarSp()->SetPosition(0.88, 0.25);
    w->scalarBarSp()->GetTitleTextProperty()->SetColor(1, 1, 1);
    w->scalarBarSp()->GetLabelTextProperty()->SetColor(1, 1, 1);
    w->rendererSp()->AddActor2D(w->scalarBarSp());
    // Hide until a visualization mode actually needs the continuous color bar.
    w->scalarBarSp()->SetVisibility(false);

    w->comboLegendSp() = vtkSmartPointer<vtkLegendBoxActor>::New();
    w->comboLegendSp()->SetNumberOfEntries(0);
    w->comboLegendSp()->UseBackgroundOn();
    {
        const double* bg = w->rendererSp()->GetBackground();
        w->comboLegendSp()->SetBackgroundColor(bg[0], bg[1], bg[2]);
    }
    w->comboLegendSp()->SetBackgroundOpacity(0.78);
    w->comboLegendSp()->SetBorder(1);
    w->comboLegendSp()->SetPadding(3);
    w->comboLegendSp()->LockBorderOff();

    const QString cjkFontFile = pickChineseFontFile();
    if (!cjkFontFile.isEmpty())
    {
        static std::string sCjkFontFileUtf8;
        sCjkFontFileUtf8 = cjkFontFile.toUtf8().toStdString();
        w->comboLegendSp()->GetEntryTextProperty()->SetFontFamily(VTK_FONT_FILE);
        w->comboLegendSp()->GetEntryTextProperty()->SetFontFile(sCjkFontFileUtf8.c_str());
    }
    else
    {
        w->comboLegendSp()->GetEntryTextProperty()->SetFontFamilyAsString("Microsoft YaHei");
    }
    w->comboLegendSp()->GetEntryTextProperty()->SetColor(1, 1, 1);

    const double legX = 0.012;
    const double legY = 0.825;
    const double legW = 0.22;
    const double legH = 0.12;
    w->comboLegendSp()->GetEntryTextProperty()->SetFontSize(9);
    w->comboLegendSp()->GetEntryTextProperty()->SetBold(false);
    w->comboLegendSp()->SetPosition(legX, legY);
    w->comboLegendSp()->SetWidth(legW);
    w->comboLegendSp()->SetHeight(legH);
    w->rendererSp()->AddActor2D(w->comboLegendSp());
    w->comboLegendSp()->SetVisibility(false);

    w->comboLegendTitleSp() = vtkSmartPointer<vtkTextActor>::New();
    if (!cjkFontFile.isEmpty())
    {
        static std::string sCjkFontFileUtf8Title;
        sCjkFontFileUtf8Title = cjkFontFile.toUtf8().toStdString();
        w->comboLegendTitleSp()->GetTextProperty()->SetFontFamily(VTK_FONT_FILE);
        w->comboLegendTitleSp()->GetTextProperty()->SetFontFile(sCjkFontFileUtf8Title.c_str());
    }
    else
    {
        w->comboLegendTitleSp()->GetTextProperty()->SetFontFamilyAsString("Microsoft YaHei");
    }
    w->comboLegendTitleSp()->GetTextProperty()->SetColor(1.0, 1.0, 1.0);
    w->comboLegendTitleSp()->GetTextProperty()->SetBold(true);
    w->comboLegendTitleSp()->GetTextProperty()->SetFontSize(11);
    static const std::string kLegendTitleUtf8 = u8"病态网格元素";
    w->comboLegendTitleSp()->SetInput(kLegendTitleUtf8.c_str());
    w->comboLegendTitleSp()->GetPositionCoordinate()->SetCoordinateSystemToNormalizedViewport();
    w->comboLegendTitleSp()->SetPosition(legX + 0.003, legY + legH + 0.01);
    w->rendererSp()->AddActor2D(w->comboLegendTitleSp());
    w->comboLegendTitleSp()->SetVisibility(false);
}

void SceneController::pickFromInteractor(mainwindow* w, const vtklasttry::SceneViewRequest& req)
{
    if (!w || !w->cellPickerSp() || !w->rendererSp() || !w->meshDataSp())
        return;

    vtkRenderWindowInteractor* iren = w->vtkWidget() ? w->vtkWidget()->GetInteractor() : nullptr;
    if (!iren)
        return;

    const vtklasttry::PickResult r = vtklasttry::PickController::pickFromInteractor(w->cellPickerSp(),
                                                                                   w->rendererSp(),
                                                                                   w->meshDataSp(),
                                                                                   w->qualityArraySp(),
                                                                                   iren);
    if (!r.picked)
        return;

    w->selectedCellIdRef() = r.cellId;
    SceneController::updateSelectedCellOverlay(w, static_cast<long long>(r.cellId));
    if (req.isolateSelectedBad)
        SceneController::applyIsolationMode(w, true, req);

    vtklasttry::PickController::logPick(w->uiTextLog(), w->statusBar(), r);
    if (w->renderWindowSp())
        w->renderWindowSp()->Render();
}

void SceneController::updateVisualization(mainwindow* w, const vtklasttry::SceneViewRequest& req)
{
    if (!w || !w->meshDataSp() || !w->qualityArraySp())
        return;

    const bool comboEnabled = req.comboEnabled;

    vtkNew<vtkDataSetSurfaceFilter> surface;
    surface->SetInputData(w->meshDataSp());
    surface->Update();

    vtkNew<vtkDataSetMapper> mapper;
    mapper->SetInputConnection(surface->GetOutputPort());
    if (comboEnabled)
    {
        mapper->ScalarVisibilityOff();
        if (w->scalarBarSp()) w->scalarBarSp()->SetVisibility(false);
        // Combo-mode legend is handled by overlay pipeline.
        if (w->comboLegendTitleSp())
        {
            static const std::string kComboLegendTitleUtf8 = u8"病态网格元素";
            w->comboLegendTitleSp()->SetInput(kComboLegendTitleUtf8.c_str());
        }
        w->setComboLegendChromeVisiblePublic(true);
    }
    else
    {
        // Single-metric: binary visualization requested by user.
        // Base mesh = "good" (blue). "Bad" cells are shown by the red overlay actor.
        mapper->ScalarVisibilityOff();
        if (w->scalarBarSp()) w->scalarBarSp()->SetVisibility(false);
        // Add a simple binary legend: blue=good, red=bad.
        if (w->comboLegendSp())
        {
            w->comboLegendSp()->SetNumberOfEntries(2);
            // Compact legend style for single-metric (2 rows).
            w->comboLegendSp()->SetPadding(2);
            w->comboLegendSp()->SetBackgroundOpacity(0.70);
            w->comboLegendSp()->GetEntryTextProperty()->SetBold(false);
            w->comboLegendSp()->GetEntryTextProperty()->SetFontSize(10);

            const QStringList labels = {
                QString::fromWCharArray(L"好单元"),
                QString::fromWCharArray(L"坏单元")
            };

            w->comboLegendEntryUtf8Ref().clear();
            w->comboLegendEntryUtf8Ref().reserve(labels.size());
            for (int i = 0; i < labels.size(); ++i)
                w->comboLegendEntryUtf8Ref().push_back(labels[i].toUtf8());

            {
                vtkNew<vtkPlaneSource> legSym;
                legSym->SetXResolution(1);
                legSym->SetYResolution(1);
                legSym->SetOrigin(0.0, 0.0, 0.0);
                legSym->SetPoint1(1.0, 0.0, 0.0);
                legSym->SetPoint2(0.0, 1.0, 0.0);
                legSym->Update();
                double rgb[3] = { 0.20, 0.55, 1.00 };
                w->comboLegendSp()->SetEntry(0, legSym->GetOutput(), w->comboLegendEntryUtf8Ref()[0].constData(), rgb);
            }
            {
                vtkNew<vtkPlaneSource> legSym;
                legSym->SetXResolution(1);
                legSym->SetYResolution(1);
                legSym->SetOrigin(0.0, 0.0, 0.0);
                legSym->SetPoint1(1.0, 0.0, 0.0);
                legSym->SetPoint2(0.0, 1.0, 0.0);
                legSym->Update();
                double rgb[3] = { 1.00, 0.00, 0.00 };
                w->comboLegendSp()->SetEntry(1, legSym->GetOutput(), w->comboLegendEntryUtf8Ref()[1].constData(), rgb);
            }

            // Position/size (normalized viewport).
            const double x = 0.014;
            const double top = 0.965;
            const double h = 0.090;
            const double y = std::max(0.02, top - h);
            w->comboLegendSp()->SetPosition(x, y);
            w->comboLegendSp()->SetWidth(0.145);
            w->comboLegendSp()->SetHeight(h);
        }

        if (w->comboLegendTitleSp())
        {
            static const std::string kSingleLegendTitleUtf8 = u8"单指标图例";
            w->comboLegendTitleSp()->SetInput(kSingleLegendTitleUtf8.c_str());
            w->comboLegendTitleSp()->GetTextProperty()->SetBold(true);
            w->comboLegendTitleSp()->GetTextProperty()->SetFontSize(11);
            w->comboLegendTitleSp()->GetPositionCoordinate()->SetCoordinateSystemToNormalizedViewport();
            w->comboLegendTitleSp()->SetPosition(0.017, 0.973);
        }

        w->setComboLegendChromeVisiblePublic(true);
    }

    if (!w->meshActorSp())
        w->meshActorSp() = vtkSmartPointer<vtkActor>::New();
    w->meshActorSp()->SetMapper(mapper);
    w->meshActorSp()->GetProperty()->SetOpacity(1.0);
    w->meshActorSp()->GetProperty()->SetRepresentationToSurface();
    w->meshActorSp()->GetProperty()->EdgeVisibilityOn();
    w->meshActorSp()->GetProperty()->SetEdgeColor(0.0, 0.0, 0.0);
    w->meshActorSp()->GetProperty()->SetLineWidth(1.0);
    if (comboEnabled)
        w->meshActorSp()->GetProperty()->SetColor(0.20, 0.75, 0.20);
    else
        w->meshActorSp()->GetProperty()->SetColor(0.20, 0.55, 1.00);
}

void SceneController::updateBadCellsOverlay(mainwindow* w,
                                            const vtklasttry::OverlayRequest& req)
{
    if (!w || !w->meshDataSp() || !w->qualityArraySp())
        return;

    if (!req.showBad)
    {
        if (w->badActorSp())
            w->rendererSp()->RemoveActor(w->badActorSp());
        for (auto& a : w->comboBadActorsRef())
            if (a) w->rendererSp()->RemoveActor(a);
        w->comboBadActorsRef().clear();
        w->setComboLegendChromeVisiblePublic(false);
        vtklasttry::BadCellsPanel::clear(w->uiBadCellsList());
        return;
    }

    const bool comboEnabled = req.comboEnabled;
    const QString metricKey1 = req.metricKeySingle;
    const double thr1 = req.thresholdSingle;
    const bool isGE1 = req.isGESingle;

    const QString op = req.logicOp; // and/or
    const QVector<vtklasttry::RuleCondition> tableConds = req.tableConds;

    if (!comboEnabled)
    {
        vtklasttry::appendUiLog(w->uiTextLog(), QString("bad-cell rule: q %1 %2").arg(isGE1 ? ">=" : "<=").arg(thr1, 0, 'g', 8));
        // Ensure multi-metric overlays are cleared.
        for (auto& a : w->comboBadActorsRef())
            if (a) w->rendererSp()->RemoveActor(a);
        w->comboBadActorsRef().clear();
        // Do not force-hide the legend here; single-metric uses a binary legend
        // controlled by updateVisualization().
    }
    else
    {
        vtklasttry::appendUiLog(w->uiTextLog(), QString("bad-cell combo: %1").arg(req.comboRuleText));
        // Keep a single red union overlay for bad cells even in combo mode.
    }

    {
        double r[2] = { 0.0, 0.0 };
        w->qualityArraySp()->GetRange(r);
        vtklasttry::appendUiLog(w->uiTextLog(), QString("quality range: [%1, %2]").arg(r[0], 0, 'g', 8).arg(r[1], 0, 'g', 8));
    }

    const vtkIdType nCells = w->meshDataSp()->GetNumberOfCells();
    w->lastBadCellIdsRef().clear();
    vtklasttry::BadCellEvalResult eval;
    if (!comboEnabled)
    {
        vtkDataArray* q1 = w->qualityCacheRef().contains(metricKey1) ? w->qualityCacheRef().value(metricKey1) : w->qualityArraySp();
        eval = vtklasttry::evaluateBadCellsSingle(w->meshDataSp(), q1, metricKey1, isGE1, thr1);
    }
    else
    {
        eval = vtklasttry::evaluateBadCellsCombo(w->meshDataSp(), w->qualityCacheRef(), tableConds, op);
    }

    w->lastBadCellIdsRef() = eval.badIdsUnion;
    vtklasttry::appendUiLog(w->uiTextLog(), QString("bad cells selected: %1 / %2").arg(w->lastBadCellIdsRef().size()).arg(nCells));
    w->lastTotalCellsForStatsRef() = static_cast<int>(nCells);
    vtklasttry::BadCellsPanel::updateBadStatsLabel(w->uiBadStatsLabel(), w->lastBadCellIdsRef(), w->lastTotalCellsForStatsRef());

    vtklasttry::BadCellsPanel::renderList(w->uiBadCellsList(), w->lastBadCellIdsRef(), w->qualityArraySp());

    // Step 1: render-only part.
    vtklasttry::SceneController::updateBadCellsOverlayRender(w, comboEnabled, tableConds, eval, req.metricUiItems);
}

void SceneController::updateBadCellsOverlayRender(mainwindow* w,
                                                  bool comboEnabled,
                                                  const QVector<vtklasttry::RuleCondition>& tableConds,
                                                  const vtklasttry::BadCellEvalResult& eval,
                                                  const QVector<QPair<QString, QString>>& metricUiItems)
{
    if (!w || !w->meshDataSp() || !w->rendererSp())
        return;

    // If there are no bad cells, ensure all overlays/legends are cleared.
    // Otherwise the previous overlay actor may remain visible and look like "false positives".
    if (eval.badIdsUnion.isEmpty())
    {
        if (w->badActorSp())
            w->rendererSp()->RemoveActor(w->badActorSp());
        for (auto& a : w->comboBadActorsRef())
            if (a) w->rendererSp()->RemoveActor(a);
        w->comboBadActorsRef().clear();
        w->comboLegendEntryUtf8Ref().clear();
        w->comboBadColorByCellRef().clear();
        w->setComboLegendChromeVisiblePublic(false);
        return;
    }

    // Build overlay geometry from extracted cells (union overlay).
    vtkNew<vtkIdList> badIdList;
    badIdList->SetNumberOfIds(static_cast<vtkIdType>(eval.badIdsUnion.size()));
    for (int k = 0; k < eval.badIdsUnion.size(); ++k)
        badIdList->SetId(k, static_cast<vtkIdType>(eval.badIdsUnion[k]));

    vtkNew<vtkExtractCells> extract;
    extract->SetInputData(w->meshDataSp());
    extract->SetCellList(badIdList);
    extract->Update();

    // Combo mode: build a stable "mixed color" per bad cell (single overlay actor).
    // This avoids nondeterminism from multiple translucent per-rule overlay actors.
    if (comboEnabled)
    {
        // Map: originalCellId -> blended RGB (0..1)
        QHash<vtkIdType, std::array<double, 3>> sumRgb;
        QHash<vtkIdType, int> hitCount;

        const std::vector<std::array<double, 3>>& colors = pathologicLegendColors();
        const int nRules = tableConds.size();
        for (int r = 0; r < nRules; ++r)
        {
            const auto& col = colors[static_cast<size_t>(r) % colors.size()];
            if (r >= eval.badIdsByRule.size())
                continue;
            const QVector<vtkIdType>& ids = eval.badIdsByRule[r];
            for (int k = 0; k < ids.size(); ++k)
            {
                const vtkIdType cid = ids[k];
                auto it = sumRgb.find(cid);
                if (it == sumRgb.end())
                    sumRgb.insert(cid, { { col[0], col[1], col[2] } });
                else
                {
                    it.value()[0] += col[0];
                    it.value()[1] += col[1];
                    it.value()[2] += col[2];
                }
                hitCount[cid] = hitCount.value(cid, 0) + 1;
            }
        }

        // Store blended colors for isolation/picking mode.
        w->comboBadColorByCellRef().clear();
        for (auto it = sumRgb.begin(); it != sumRgb.end(); ++it)
        {
            const vtkIdType cid = it.key();
            const int c = std::max(1, hitCount.value(cid, 1));
            std::array<double, 3> rgb = it.value();
            rgb[0] /= static_cast<double>(c);
            rgb[1] /= static_cast<double>(c);
            rgb[2] /= static_cast<double>(c);
            w->comboBadColorByCellRef().insert(cid, rgb);
        }

        vtkUnstructuredGrid* sub = extract->GetOutput();
        if (sub && sub->GetCellData())
        {
            vtkNew<vtkUnsignedCharArray> cellColors;
            cellColors->SetName("BadColorRGB");
            cellColors->SetNumberOfComponents(3);
            cellColors->SetNumberOfTuples(sub->GetNumberOfCells());

            // Prefer vtkOriginalCellIds if present; otherwise fall back to cellList order.
            vtkIdTypeArray* origIds = vtkIdTypeArray::SafeDownCast(sub->GetCellData()->GetArray("vtkOriginalCellIds"));

            for (vtkIdType i = 0; i < sub->GetNumberOfCells(); ++i)
            {
                vtkIdType orig = -1;
                if (origIds && i < origIds->GetNumberOfTuples())
                    orig = origIds->GetValue(i);
                else if (i < badIdList->GetNumberOfIds())
                    orig = badIdList->GetId(i);

                std::array<double, 3> rgb = { { 1.0, 0.0, 0.0 } }; // fallback: red
                if (orig >= 0 && w->comboBadColorByCellRef().contains(orig))
                    rgb = w->comboBadColorByCellRef().value(orig);

                const auto clamp01 = [](double v) -> double {
                    return (v < 0.0) ? 0.0 : (v > 1.0) ? 1.0 : v;
                };
                unsigned char uc[3] = {
                    static_cast<unsigned char>(clamp01(rgb[0]) * 255.0),
                    static_cast<unsigned char>(clamp01(rgb[1]) * 255.0),
                    static_cast<unsigned char>(clamp01(rgb[2]) * 255.0)
                };
                cellColors->SetTypedTuple(i, uc);
            }

            sub->GetCellData()->SetScalars(cellColors);
        }
    }

    vtkNew<vtkGeometryFilter> geom;
    geom->SetInputConnection(extract->GetOutputPort());
    geom->Update();

    vtkNew<vtkDataSetMapper> badMapper;
    badMapper->SetInputConnection(geom->GetOutputPort());
    if (comboEnabled)
    {
        badMapper->SetScalarModeToUseCellData();
        badMapper->SelectColorArray("BadColorRGB");
        badMapper->SetColorModeToDirectScalars();
        badMapper->ScalarVisibilityOn();
    }
    else
    {
        badMapper->ScalarVisibilityOff();
    }
    // Make overlay edges visible and reduce Z-fighting with base mesh.
    badMapper->SetResolveCoincidentTopologyToPolygonOffset();
    // NOTE: use negative offset to pull overlay slightly towards the camera
    // so it stays visible on top of the base mesh.
    badMapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-1.0, -1.0);

    if (!w->badActorSp())
        w->badActorSp() = vtkSmartPointer<vtkActor>::New();
    w->badActorSp()->SetMapper(badMapper);
    // In combo mode, colors come from per-cell direct scalars.
    if (!comboEnabled)
        w->badActorSp()->GetProperty()->SetColor(1.0, 0.0, 0.0);
    else
        w->badActorSp()->GetProperty()->SetColor(1.0, 1.0, 1.0);
    // Make single-metric "bad red" closer to legend red (reduce blue base-color bleed-through).
    // Keep combo mode a bit more transparent so blended colors remain readable over edges.
    w->badActorSp()->GetProperty()->SetOpacity(comboEnabled ? 0.55 : 0.88);
    w->badActorSp()->GetProperty()->EdgeVisibilityOn();
    w->badActorSp()->GetProperty()->SetEdgeColor(0.0, 0.0, 0.0);
    w->badActorSp()->GetProperty()->SetLineWidth(1.5);

    if (!w->rendererSp()->HasViewProp(w->badActorSp()))
        w->rendererSp()->AddActor(w->badActorSp());

    // Multi-metric overlays + “病态网格元素” table legend (pass rate =XX.XX % per row)
    if (comboEnabled)
    {
        for (auto& a : w->comboBadActorsRef())
            if (a) w->rendererSp()->RemoveActor(a);
        w->comboBadActorsRef().clear();
        w->comboLegendEntryUtf8Ref().clear();
        // Keep `comboBadColorByCell` produced earlier (used by isolation mode to preserve
        // the selected bad cell's blended color). Do not clear it here.
        // Keep the union bad-cell overlay red, but still show the multi-metric rule table legend.
        // (We intentionally do NOT render per-rule colored overlay actors.)

        struct ComboLegPrepared
        {
            vtklasttry::RuleCondition cond;
            QVector<vtkIdType> badIds;
            int supported = 0;
        };
        QVector<ComboLegPrepared> prepared;
        prepared.reserve(tableConds.size());

        // Reuse eval results (avoid rescanning all cells again).
        // Keep the legend row count consistent with the rule table.
        const int nRules = tableConds.size();
        for (int r = 0; r < nRules; ++r)
        {
            ComboLegPrepared row;
            row.cond = tableConds[r];
            if (r < eval.badIdsByRule.size())
                row.badIds = eval.badIdsByRule[r];
            row.supported = (r < eval.supportedByRule.size()) ? eval.supportedByRule[r] : 0;
            prepared.push_back(std::move(row));
        }

        if (w->comboLegendSp())
            w->comboLegendSp()->SetNumberOfEntries(prepared.size());
        // Keep QByteArray storage stable: avoid reallocation invalidating const char* passed to VTK.
        w->comboLegendEntryUtf8Ref().reserve(prepared.size());
        // Auto-fit legend box height for >=3 rows (prevents clipping/overlap).
        // NOTE: Do not cap height too aggressively: many rows + fixed font size causes VTK to clip
        // the *top* of tall CJK glyphs first, while ASCII digits may still show (looks like "names missing").
        if (w->comboLegendSp())
        {
            const int n = prepared.size();
            // Taller box for many rows; cap so title + legend stay in viewport.
            // Compact legend footprint (normalized viewport coords).
            const double h = std::min(0.40, 0.048 + 0.025 * static_cast<double>(n));
            const double legW = std::min(0.34, 0.190 + 0.013 * static_cast<double>(std::max(0, n - 1)));
            w->comboLegendSp()->SetWidth(legW);
            const int fs = (n <= 5) ? 9 : (n <= 8) ? 8 : 7;
            w->comboLegendSp()->GetEntryTextProperty()->SetFontSize(fs);
            w->comboLegendSp()->SetPadding(2 + (n > 7 ? 1 : 0));
            w->comboLegendSp()->SetBackgroundOpacity(0.80);
            // Keep legend top anchored inside viewport; grow downward for more rows.
            const double top = 0.965;
            const double y = std::max(0.02, top - h);
            w->comboLegendSp()->SetHeight(h);
            w->comboLegendSp()->SetPosition(0.014, y);
            if (w->comboLegendTitleSp())
            {
                w->comboLegendTitleSp()->GetPositionCoordinate()->SetCoordinateSystemToNormalizedViewport();
                // Title only slightly larger than row text (was 15 vs 9 and looked unbalanced).
                const int titleFs = std::min(12, fs + 2);
                w->comboLegendTitleSp()->GetTextProperty()->SetFontSize(titleFs);
                w->comboLegendTitleSp()->SetPosition(0.017, std::min(0.985, top + 0.002));
            }
        }

        const std::vector<std::array<double, 3>>& colors = pathologicLegendColors();
        QVector<QString> legendLabels;
        legendLabels.reserve(prepared.size());
        for (int ir = 0; ir < prepared.size(); ++ir)
        {
            const ComboLegPrepared& row = prepared[ir];
            const auto& col = colors[static_cast<size_t>(ir) % colors.size()];
            // Keep bad-cell visualization as a single red union overlay; do not add per-rule colored overlays here.

            const vtkIdType badN = static_cast<vtkIdType>(row.badIds.size());
            const double passPct = (row.supported > 0)
                ? (100.0 * static_cast<double>(row.supported - badN) / static_cast<double>(row.supported))
                : 100.0;
            const QString nameZh = vtklasttry::metricNameFromUiItems(row.cond.metricKey, metricUiItems);
            // Tabular layout; full-width numerals align visually with CJK at the same VTK font size.
            const QString nameCol = nameZh.left(8).leftJustified(8, QLatin1Char(' '));
            const QString badCol =
                toFullWidthNumberString(QString::number(static_cast<qlonglong>(badN)))
                    .rightJustified(7, QChar(0x3000));
            const QString pctVal = toFullWidthNumberString(QString::number(passPct, 'f', 2))
                                       .rightJustified(7, QChar(0x3000));
            const QString label = QStringLiteral("%1  %2  = %3%4")
                                      .arg(nameCol, badCol, pctVal, QString(QChar(0xFF05)));
            legendLabels.push_back(label);
        }

        // Two-phase legend setup: avoid pointer invalidation and ensure all rows stay valid.
        w->comboLegendEntryUtf8Ref().clear();
        w->comboLegendEntryUtf8Ref().reserve(legendLabels.size());
        for (int i = 0; i < legendLabels.size(); ++i)
            w->comboLegendEntryUtf8Ref().push_back(legendLabels[i].toUtf8());

        if (w->comboLegendSp())
        {
            for (int ir = 0; ir < prepared.size(); ++ir)
            {
                const auto& col = colors[static_cast<size_t>(ir) % colors.size()];
                double rgb[3] = { col[0], col[1], col[2] };
                vtkNew<vtkPlaneSource> legSym;
                legSym->SetXResolution(1);
                legSym->SetYResolution(1);
                legSym->SetOrigin(0.0, 0.0, 0.0);
                legSym->SetPoint1(1.0, 0.0, 0.0);
                legSym->SetPoint2(0.0, 1.0, 0.0);
                legSym->Update();
                w->comboLegendSp()->SetEntry(ir, legSym->GetOutput(), w->comboLegendEntryUtf8Ref()[ir].constData(), rgb);
            }
        }

        w->setComboLegendChromeVisiblePublic(true);
    }
}

void SceneController::updateSelectedCellOverlay(mainwindow* w, long long cellId)
{
    if (!w)
        return;
    vtklasttry::SelectionController::updateSelectedCellOverlay(w->meshDataSp(),
                                                              w->rendererSp(),
                                                              w->uiTextLog(),
                                                              static_cast<vtkIdType>(cellId),
                                                              &w->selectedActorSp());
}
void SceneController::applyIsolationMode(mainwindow* w, bool enabled, const vtklasttry::SceneViewRequest& req)
{
    if (!w)
        return;
    const bool comboEnabled = req.comboEnabled;
    const bool showBad = req.showBad;
    vtklasttry::SelectionController::applyIsolationMode(w->meshDataSp(),
                                                       w->rendererSp(),
                                                       w->uiTextLog(),
                                                       enabled,
                                                       comboEnabled,
                                                       showBad,
                                                       w->selectedCellIdRef(),
                                                       w->meshActorSp(),
                                                       w->selectedActorSp(),
                                                       w->badActorSp(),
                                                       w->comboBadActorsRef(),
                                                       &w->isolatedActorSp(),
                                                       w->comboBadColorByCellRef(),
                                                       w->lastBadCellIdsRef(),
                                                       w->qualityArraySp(),
                                                       w->lutSp());
}
} // namespace vtklasttry

