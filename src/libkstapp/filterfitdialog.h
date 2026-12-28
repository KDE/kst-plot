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

#ifndef FILTERFITDIALOG_H
#define FILTERFITDIALOG_H

#include "datadialog.h"
#include "datatab.h"
#include "dataobjectplugin.h"
#include "plotitem.h"

#include "kstcore_export.h"

#include "ui_filterfittab.h"

#include <QPointer>

namespace Kst {

class LocalFitWidget;

class FilterFitTab : public DataTab, Ui::FilterFitTab {
  Q_OBJECT
  public:
    explicit FilterFitTab(QString& pluginName, QWidget *parent = 0, bool localFit = false);
    virtual ~FilterFitTab();

    void setObjectStore(ObjectStore *store);
    void setVectorX(VectorPtr vector);
    void setVectorY(VectorPtr vector);

    CurveAppearance* curveAppearance() const;
    CurvePlacement* curvePlacement() const;
    bool ignoreAutoScale() const;

    // The range and curve settings of a local fit; null for other fits and filters.
    LocalFitWidget* localFitWidget() const { return _localFitWidget; }
    // Several local fits are edited: only their range and curve settings can be changed.
    void setMultiple(bool multiple);

    DataObjectConfigWidget* configWidget() { return _configWidget; }

    void loadSettings();
    void saveSettings();

    void setPlotMode(PlotItem* plot);
    void lockVectors();

    QString pluginName();
    // The object exists: it can't become another plugin.
    void lockPlugin();

  public Q_SLOTS:
    void pluginChanged(const QString&);

  Q_SIGNALS:
    void pluginSelected(const QString &pluginName);

  private:
    DataObjectConfigWidget* _configWidget;
    QGridLayout* _layout;
    LocalFitWidget* _localFitWidget;
    DataObjectPluginInterface::PluginTypeID _type;
    ObjectStore *_store;
    VectorPtr _vectorX, _vectorY;
    bool _lockVectors;

};

class FilterFitDialog : public DataDialog {
  Q_OBJECT
  public:
    FilterFitDialog(QString& pluginName, ObjectPtr dataObject, QWidget *parent = 0, bool localFit = false);
    virtual ~FilterFitDialog();

    void setVectorX(VectorPtr vector);
    void setVectorY(VectorPtr vector);
    void setPlotMode(PlotItem* plot);

  protected:
    virtual QString tagString() const;
    virtual ObjectPtr createNewDataObject();
    virtual ObjectPtr editExistingDataObject() const;
    bool dialogValid() const override;

  private Q_SLOTS:
    void startEditMultiple();
    void startEditSingle();
    void usePlotRange();

  private:
    PlotItem *plotForRange() const;
    void updateLocalFit();
    void configureTab();
    void setNewTitle(const QString &pluginName);
    FilterFitTab *_filterFitTab;
    QPointer<PlotItem> _plot;   // the plot that a new fit was asked for in
    VectorPtr _vectorX;
    VectorPtr _vectorY;

  protected:
    void configureFromObject() override;
};

}

#endif

// vim: ts=2 sw=2 et
