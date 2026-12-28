/***************************************************************************
 *                                                                         *
 *   copyright : (C) 2007 The University of Toronto                        *
 *                   netterfield@astro.utoronto.ca                         *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "filterfitdialog.h"
#include "interactive.h"

// #include "dialogpage.h"

#include "datacollection.h"
#include "document.h"
#include "basicplugin.h"
#include "objectstore.h"
#include "curve.h"
#include "labelitem.h"
#include "updatemanager.h"
#include "application.h"
#include "editmultiplewidget.h"
#include "localfitwidget.h"
#include "mainwindow.h"
#include "plotitemmanager.h"
#include "tabwidget.h"

#include <QMessageBox>

namespace Kst {

FilterFitTab::FilterFitTab(QString& pluginName, QWidget *parent, bool localFit)
  : DataTab(parent), _configWidget(0), _layout(0), _localFitWidget(0), _store(0), _vectorX(0), _vectorY(0), _lockVectors(false) {

  setupUi(this);
  setTabTitle(tr("Plugin"));

  _type = (DataObjectPluginInterface::PluginTypeID)DataObject::pluginType(pluginName);
  if (localFit) {
    _pluginCombo->addItems(DataObject::localFitPluginList());
    _localFitWidget = new LocalFitWidget(this);
    verticalLayout_3->insertWidget(verticalLayout_3->indexOf(_inputOutputBox) + 1, _localFitWidget);
    connect(_localFitWidget, &LocalFitWidget::modified, this, &FilterFitTab::modified);
  } else if (_type == DataObjectPluginInterface::Filter) {
    _pluginCombo->addItems(DataObject::filterPluginList());
  } else if (_type == DataObjectPluginInterface::Fit) {
    _pluginCombo->addItems(DataObject::fitsPluginList());
  }

  _curveAppearance->setVisible(false);
  _curvePlacement->setVisible(false);
  _ignoreAutoScale->setVisible(false);
  _curvePlacement->setPlace(CurvePlacement::NoPlot);

  pluginChanged(pluginName);
  connect(_pluginCombo, SIGNAL(currentTextChanged(QString)), this, SLOT(pluginChanged(QString)));
  connect(_curvePlacement->_noPlot, SIGNAL(toggled(bool)), _curveAppearance, SLOT(setDisabled(bool)));
}


FilterFitTab::~FilterFitTab() {
}


void FilterFitTab::setObjectStore(ObjectStore *store) {
  _store = store;
  _configWidget->setObjectStore(store);
}


void FilterFitTab::setVectorX(VectorPtr vector) {
  _vectorX = vector;
  if (_configWidget) {
    _configWidget->setVectorX(vector);
  }
  lockVectors();
}


void FilterFitTab::setVectorY(VectorPtr vector) {
  _vectorY = vector;
  if (_configWidget) {
    _configWidget->setVectorY(vector);
  }
  lockVectors();
}


void FilterFitTab::setPlotMode(PlotItem* plot) {

  _curvePlacement->setPlace(CurvePlacement::ExistingPlot);
  _curvePlacement->setExistingPlots(Data::self()->plotList());
  if (plot) {
    _curvePlacement->setCurrentPlot(plot);
  }
  _curveAppearance->setVisible(true);
  _curvePlacement->setVisible(true);
  _ignoreAutoScale->setVisible(true);
  // The curve of a local fit stays in its range while the data scroll on: the axes must not wait for it.
  _ignoreAutoScale->setChecked(localFitWidget());
  lockVectors();
}


void FilterFitTab::lockVectors() {
  if (!_lockVectors) {
    _lockVectors = true;
    if (_configWidget) {
      _configWidget->setVectorsLocked(true);
    }
  }
}


CurveAppearance* FilterFitTab::curveAppearance() const {
  return _curveAppearance;
}

CurvePlacement* FilterFitTab::curvePlacement() const {
  return _curvePlacement;
}


bool FilterFitTab::ignoreAutoScale() const {
  return _ignoreAutoScale->isChecked();
}


void FilterFitTab::setMultiple(bool multiple) {
  _inputOutputBox->setEnabled(!multiple);
  _localFitWidget->setMultiple(multiple);
}


QString FilterFitTab::pluginName() {
  return _pluginCombo->currentText();
}


void FilterFitTab::lockPlugin() {
  _pluginCombo->setEnabled(false);
  _pluginCombo->setToolTip(tr("An existing filter or fit cannot be changed to another. Create a new one instead."));
}


void FilterFitTab::pluginChanged(const QString &plugin) {
  if (plugin != _pluginCombo->currentText()) {
    _pluginCombo->setCurrentIndex(_pluginCombo->findText(plugin));
  }

  _pluginLabel->setText(plugin);
  _descriptionLabel->setText(DataObject::pluginDescription(plugin));

  if (_layout) {
    delete _layout;
  }
  if (_configWidget) {
    delete _configWidget;
  }
  _layout = new QGridLayout(_inputOutputBox);
  _configWidget = DataObject::pluginWidget(plugin);
  _configWidget->setupSlots(this);
  if (_store) {
    _configWidget->setObjectStore(_store);
  }
  configWidget()->load();
  if (_vectorX) {
    _configWidget->setVectorX(_vectorX);
  }
  if (_vectorY) {
    _configWidget->setVectorY(_vectorY);
  }
  if (_lockVectors) {
    _configWidget->setVectorsLocked(true);
  }
  _layout->addWidget(_configWidget, 0, 0);
  _layout->activate();

  emit pluginSelected(plugin);
}


FilterFitDialog::FilterFitDialog(QString& pluginName, ObjectPtr dataObject, QWidget *parent, bool localFit)
  : DataDialog(dataObject, parent), _vectorX(0), _vectorY(0) {

  _filterFitTab = new FilterFitTab(pluginName, this, localFit);
  addDataTab(_filterFitTab);

  if (editMode() == Edit) {
    setWindowTitle(localFit ? tr("Edit Local %1", "Arg1 is a fit plugin").arg(pluginName)
                            : tr("Edit %1 Plugin", "Arg1 is a plugin").arg(pluginName));
    _filterFitTab->lockPlugin();
  } else {
    setNewTitle(pluginName);
    connect(_filterFitTab, &FilterFitTab::pluginSelected, this, &FilterFitDialog::setNewTitle);
  }

  if (dataObject) {
    _filterFitTab->configWidget()->setupFromObject(dataObject);
  } else {
    _filterFitTab->configWidget()->load();
    configureTab();
  }

  if (localFit) {
    updateLocalFit();
    connect(_filterFitTab->localFitWidget(), &LocalFitWidget::plotRangeRequested, this, &FilterFitDialog::usePlotRange);
    connect(this, &DataDialog::editMultipleMode, this, &FilterFitDialog::startEditMultiple);
    connect(this, &DataDialog::editSingleMode, this, &FilterFitDialog::startEditSingle);
  }
}


FilterFitDialog::~FilterFitDialog() {
}


void FilterFitDialog::setNewTitle(const QString &pluginName) {
  setWindowTitle(_filterFitTab->localFitWidget() ? tr("New Local %1", "Arg1 is a fit plugin").arg(pluginName)
                                                 : tr("New %1 Plugin", "Arg1 is a plugin").arg(pluginName));
}


bool FilterFitDialog::dialogValid() const {
  return !_filterFitTab || !_filterFitTab->localFitWidget() || _filterFitTab->localFitWidget()->isValid();
}


// Shows the settings of the local fit that is edited, if any.
void FilterFitDialog::updateLocalFit() {
  LocalFitWidget *widget = _filterFitTab->localFitWidget();
  if (!widget) {
    return;
  }
  widget->setPlotRangeEnabled(plotForRange());
  if (BasicPluginPtr fit = kst_cast<BasicPlugin>(dataObject())) {
    widget->setSettings(fit->localFit());
  }
}


void FilterFitDialog::startEditMultiple() {
  _editMultipleWidget->clearObjects();
  const BasicPluginList plugins = _document->objectStore()->getObjects<BasicPlugin>();
  for (const BasicPluginPtr &plugin : plugins) {
    if (plugin->isLocalFit()) {
      _editMultipleWidget->addObject(plugin->Name(), plugin->descriptionTip());
    }
  }
  if (dataObject()) {
    _editMultipleWidget->selectObjects(QStringList(dataObject()->Name()));
  }
  _filterFitTab->setMultiple(true);
}


void FilterFitDialog::startEditSingle() {
  _filterFitTab->setMultiple(false);
  configureFromObject();
}


// The plot whose range a local fit takes: the one the fit was asked for in, or else one that shows
// the fit, or else one that shows the data it fits; those in the current tab first.
PlotItem *FilterFitDialog::plotForRange() const {
  if (_plot) {
    return _plot;
  }
  BasicPluginPtr fit = kst_cast<BasicPlugin>(dataObject());
  if (!fit) {
    return 0;
  }
  TabWidget *tabs = kstApp->mainWindow()->tabWidget();
  QList<View*> views = tabs->views();
  views.removeAll(tabs->currentView());
  views.prepend(tabs->currentView());
  PlotItem *showsData = 0;
  for (View *view : std::as_const(views)) {
    const QList<PlotItem*> plots = PlotItemManager::plotsForView(view);
    for (PlotItem *plot : plots) {
      if (plot->localFits().contains(fit)) {
        return plot;
      }
      const CurveList curves = plot->curveList();
      for (const CurvePtr &curve : curves) {
        if (!showsData && curve->xVector() == fit->inputVector("X Vector")
            && curve->yVector() == fit->inputVector("Y Vector")) {
          showsData = plot;
        }
      }
    }
  }
  return showsData;
}


void FilterFitDialog::usePlotRange() {
  PlotItem *plot = plotForRange();
  _filterFitTab->localFitWidget()->setPlotRangeEnabled(plot);
  if (plot) {
    const QRectF range = plot->projectionRect().normalized();
    _filterFitTab->localFitWidget()->setRange(range.left(), range.right());
  }
}


void FilterFitDialog::configureTab() {
  _filterFitTab->curveAppearance()->loadWidgetDefaults();
}


QString FilterFitDialog::tagString() const {
  return DataDialog::tagString();
}


void FilterFitDialog::setVectorX(VectorPtr vector) {
  _vectorX = vector;
  _filterFitTab->setVectorX(vector);
}


void FilterFitDialog::setVectorY(VectorPtr vector) {
  _vectorY = vector;
  _filterFitTab->setVectorY(vector);
}


void FilterFitDialog::setPlotMode(PlotItem* plot) {
  _filterFitTab->setPlotMode(plot);
  _plot = plot;
  if (_filterFitTab->localFitWidget()) {
    usePlotRange();
  }
}


ObjectPtr FilterFitDialog::createNewDataObject() {
  BasicPluginPtr dataObject = kst_cast<BasicPlugin>(DataObject::createPlugin(_filterFitTab->pluginName(), _document->objectStore(), _filterFitTab->configWidget()));
  Q_ASSERT(dataObject);

  if (LocalFitWidget *widget = _filterFitTab->localFitWidget()) {
    const LocalFitSettings settings = widget->settings();
    dataObject->writeLock();
    dataObject->setLocalFit(settings);
    dataObject->registerChange();
    dataObject->unlock();
    LocalFitWidget::saveDefaults(settings);
  }

  if (!dataObject->isValid()) {
    _document->objectStore()->removeObject(dataObject);
    QString msg(tr("Unable to create Plugin Object using provided parameters.\n\n"));
    msg += dataObject->errorMessage();
    showMessageBox(this, QMessageBox::Warning, tr("Kst"), msg);

    return 0;
  }

  if(editMode()==New) {
      PlotItem *plotItem = 0;
      switch (_filterFitTab->curvePlacement()->place()) {
      case CurvePlacement::NoPlot:
          break;
      case CurvePlacement::ExistingPlot:
      {
          plotItem = static_cast<PlotItem*>(_filterFitTab->curvePlacement()->existingPlot());
          break;
      }
      case CurvePlacement::NewPlotNewTab:
          _document->createView();
          [[fallthrough]];
      case CurvePlacement::NewPlot:
      {
          CreatePlotForCurve *cmd = new CreatePlotForCurve();
          cmd->createItem();

          plotItem = static_cast<PlotItem*>(cmd->item());
          if (_filterFitTab->curvePlacement()->scaleFonts()) {
              plotItem->view()->resetPlotFontSizes(plotItem);
              plotItem->view()->configurePlotFontDefaults(plotItem); // copy plots already in window
          }
          plotItem->view()->appendToLayout(_filterFitTab->curvePlacement()->layout(), plotItem,
                                           _filterFitTab->curvePlacement()->gridColumns());
          if (_filterFitTab->curvePlacement()->layout() == CurvePlacement::Custom) {
            plotItem->createCustomLayout(_filterFitTab->curvePlacement()->gridColumns());
          }
          break;
      }
      default:
          break;
      }

      if (plotItem) {
          CurvePtr curve = _document->objectStore()->createObject<Curve>();
          Q_ASSERT(curve);

          if (!_vectorX) {
              setVectorX(dataObject->inputVectors().value(dataObject->inputVectorList().first()));
          }
          Q_ASSERT(_vectorX);
          if (dataObject->isLocalFit()) {
              curve->setXVector(dataObject->outputVector(BasicPlugin::localFitX));
              // Alone in a plot, there is nothing else to scale the axes to.
              curve->setIgnoreAutoScale(_filterFitTab->ignoreAutoScale() && !plotItem->curveList().isEmpty());
          } else {
              curve->setXVector(_vectorX);
          }

          VectorPtr yVector = dataObject->outputVectors().value(dataObject->outputVectorList().first());
          Q_ASSERT(yVector);
          curve->setYVector(yVector);

          curve->setColor(_filterFitTab->curveAppearance()->color());
          curve->setHasPoints(_filterFitTab->curveAppearance()->showPoints());
          curve->setHasLines(_filterFitTab->curveAppearance()->showLines());
          curve->setHasBars(_filterFitTab->curveAppearance()->showBars());
          curve->setLineWidth(_filterFitTab->curveAppearance()->lineWidth());
          curve->setPointSize(_filterFitTab->curveAppearance()->pointSize());
          curve->setLineStyle(_filterFitTab->curveAppearance()->lineStyle());
          curve->setPointType(_filterFitTab->curveAppearance()->pointType());
          curve->setPointDensity(_filterFitTab->curveAppearance()->pointDensity());
          curve->setBarFillColor(_filterFitTab->curveAppearance()->barFillColor());

          curve->writeLock();
          curve->registerChange();
          curve->unlock();

          _filterFitTab->curveAppearance()->setWidgetDefaults(true);

          PlotRenderItem *renderItem = plotItem->renderItem(PlotRenderItem::Cartesian);
          renderItem->addRelation(kst_cast<Relation>(curve));

          dataObject->writeLock();
          dataObject->internalUpdate();
          dataObject->unlock();

          if (dataObject->hasParameterVector()) {
              CreateLabelCommand *cmd = new CreateLabelCommand;
              QString *tmpstring = new QString(dataObject->parameterVectorToString());

              cmd->createTextItem(tmpstring);
          }
          plotItem->update();

      }
  }

  _filterFitTab->configWidget()->save();
  _filterFitTab->lockPlugin(); // after Apply, the dialog edits this object

  return dataObject;
}


ObjectPtr FilterFitDialog::editExistingDataObject() const {
  LocalFitWidget *localFit = _filterFitTab->localFitWidget();
  if (localFit && editMode() == EditMultiple) {
    const QStringList names = _editMultipleWidget->selectedObjects();
    for (const QString &name : names) {
      BasicPluginPtr plugin = kst_cast<BasicPlugin>(_document->objectStore()->retrieveObject(name));
      if (plugin && plugin->isLocalFit()) {
        plugin->writeLock();
        plugin->setLocalFit(localFit->settings(plugin->localFit()));
        plugin->registerChange();
        plugin->unlock();
      }
    }
    return dataObject();
  }
  if (BasicPlugin* plugin = kst_cast<BasicPlugin>(dataObject())) {
    plugin->writeLock();
    plugin->change(_filterFitTab->configWidget());
    if (localFit) {
      plugin->setLocalFit(localFit->settings(plugin->localFit()));
      LocalFitWidget::saveDefaults(plugin->localFit());
    }
    if (DataDialog::tagStringAuto()) {
       plugin->setDescriptiveName(QString());
    } else {
       plugin->setDescriptiveName(DataDialog::tagString());
    }
    plugin->registerChange();
    plugin->unlock();
  }
  return dataObject();
}



void FilterFitDialog::configureFromObject() {
  _filterFitTab->configWidget()->setupFromObject(dataObject());
  updateLocalFit();
}

}

// vim: ts=2 sw=2 et
