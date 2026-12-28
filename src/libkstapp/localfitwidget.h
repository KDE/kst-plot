/***************************************************************************
 *                                                                         *
 *   copyright : (C) 2026 The University of Toronto                        *
 *                   netterfield@astro.utoronto.ca                         *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#ifndef LOCALFITWIDGET_H
#define LOCALFITWIDGET_H

#include <QWidget>

#include "basicplugin.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;

namespace Kst {

// The range of a local fit, and where its curve is calculated (LocalFitSettings).  When editing
// several fits, what is left blank is not changed.
class LocalFitWidget : public QWidget {
  Q_OBJECT
  public:
    explicit LocalFitWidget(QWidget *parent = 0);

    void setRange(double xMin, double xMax);
    void setSettings(const LocalFitSettings &settings);
    // The settings of the dialog, with those of old where it has none.
    LocalFitSettings settings(const LocalFitSettings &old = LocalFitSettings()) const;

    void setMultiple(bool multiple);
    bool isValid() const;

    void setPlotRangeEnabled(bool enabled);

    // How the curve is calculated is remembered for the next new fit; the range is not.
    static LocalFitSettings defaults();
    static void saveDefaults(const LocalFitSettings &settings);

  Q_SIGNALS:
    void modified();
    void plotRangeRequested();

  private Q_SLOTS:
    void changed();

  private:
    void updateState();
    QString problem() const;

    QLineEdit *_xMin;
    QLineEdit *_xMax;
    QPushButton *_plotRange;
    QRadioButton *_evenlySpaced;
    QLineEdit *_extension;
    QLineEdit *_samples;
    QRadioButton *_atDataX;
    QLabel *_problem;
    bool _multiple = false;
};

}

#endif

// vim: ts=2 sw=2 et
