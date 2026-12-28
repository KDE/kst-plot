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

#include "localfitwidget.h"

#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include <cmath>

#include "dialogdefaults.h"

namespace Kst {

static QLineEdit *numberEdit(const char *name, QWidget *parent) {
  QLineEdit *edit = new QLineEdit(parent);
  edit->setObjectName(name);
  return edit;
}


// All the digits it takes to get the number back, and no more.
static QString text(double value) {
  return QString::number(value, 'g', QLocale::FloatingPointShortest);
}


LocalFitWidget::LocalFitWidget(QWidget *parent)
  : QWidget(parent) {

  QVBoxLayout *layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);

  QGroupBox *rangeBox = new QGroupBox(tr("Fit Range"), this);
  QHBoxLayout *range = new QHBoxLayout(rangeBox);
  _xMin = numberEdit("_localFitXMin", rangeBox);
  _xMax = numberEdit("_localFitXMax", rangeBox);
  QLabel *from = new QLabel(tr("&X from", "the start of a range"), rangeBox);
  from->setBuddy(_xMin);
  QLabel *to = new QLabel(tr("&to", "the end of a range"), rangeBox);
  to->setBuddy(_xMax);
  _plotRange = new QPushButton(tr("&Use Plot's X Range"), rangeBox);
  _plotRange->setObjectName("_localFitPlotRange");
  _plotRange->setToolTip(tr("Fit the points that the plot shows now"));
  _plotRange->setAutoDefault(false);
  range->addWidget(from);
  range->addWidget(_xMin);
  range->addWidget(to);
  range->addWidget(_xMax);
  range->addWidget(_plotRange);
  layout->addWidget(rangeBox);

  QGroupBox *curveBox = new QGroupBox(tr("Fit Curve"), this);
  QGridLayout *curve = new QGridLayout(curveBox);
  _evenlySpaced = new QRadioButton(tr("&Evenly spaced points"), curveBox);
  _evenlySpaced->setObjectName("_localFitEvenlySpaced");
  _atDataX = new QRadioButton(tr("At the X &values of the fitted data"), curveBox);
  _atDataX->setObjectName("_localFitAtDataX");
  _extension = numberEdit("_localFitExtension", curveBox);
  _samples = numberEdit("_localFitSamples", curveBox);
  QLabel *extend = new QLabel(tr("Extend past &fit range by"), curveBox);
  extend->setBuddy(_extension);
  QLabel *number = new QLabel(tr("&Number of points"), curveBox);
  number->setBuddy(_samples);
  curve->addWidget(_evenlySpaced, 0, 0, 1, 4);
  curve->setColumnMinimumWidth(0, 20);
  curve->addWidget(extend, 1, 1);
  curve->addWidget(_extension, 1, 2);
  curve->addWidget(new QLabel(tr("% on each side"), curveBox), 1, 3);
  curve->addWidget(number, 2, 1);
  curve->addWidget(_samples, 2, 2);
  curve->addWidget(_atDataX, 3, 0, 1, 4);
  curve->setColumnStretch(3, 1);
  layout->addWidget(curveBox);

  _problem = new QLabel(this);
  _problem->setObjectName("_localFitProblem");
  _problem->setWordWrap(true);
  layout->addWidget(_problem);

  for (QLineEdit *edit : {_xMin, _xMax, _extension, _samples}) {
    connect(edit, &QLineEdit::textChanged, this, &LocalFitWidget::changed);
  }
  connect(_evenlySpaced, &QRadioButton::toggled, this, &LocalFitWidget::changed);
  connect(_atDataX, &QRadioButton::toggled, this, &LocalFitWidget::changed);
  connect(_plotRange, &QPushButton::clicked, this, &LocalFitWidget::plotRangeRequested);

  setSettings(defaults());
}


void LocalFitWidget::setRange(double xMin, double xMax) {
  _xMin->setText(text(xMin));
  _xMax->setText(text(xMax));
}


void LocalFitWidget::setSettings(const LocalFitSettings &settings) {
  setRange(settings.xMin, settings.xMax);
  _evenlySpaced->setChecked(settings.evenlySpaced);
  _atDataX->setChecked(!settings.evenlySpaced);
  _extension->setText(text(settings.extension));
  _samples->setText(QString::number(settings.samples));
}


static void read(QLineEdit *edit, double *value) {
  const QString t = edit->text().trimmed();
  if (!t.isEmpty()) {
    bool ok;
    const double v = t.toDouble(&ok);
    *value = ok ? v : NAN;
  }
}


LocalFitSettings LocalFitWidget::settings(const LocalFitSettings &old) const {
  LocalFitSettings s = old;
  read(_xMin, &s.xMin);
  read(_xMax, &s.xMax);
  read(_extension, &s.extension);
  if (!_samples->text().trimmed().isEmpty()) {
    s.samples = _samples->text().trimmed().toInt();   // 0, which is not valid, if it is no number
  }
  if (_evenlySpaced->isChecked() || _atDataX->isChecked()) {
    s.evenlySpaced = _evenlySpaced->isChecked();
  }
  return s;
}


void LocalFitWidget::setMultiple(bool multiple) {
  _multiple = multiple;
  if (multiple) {
    // Neither button is checked until the user chooses one.
    for (QRadioButton *button : {_evenlySpaced, _atDataX}) {
      button->setAutoExclusive(false);
      button->setChecked(false);
      button->setAutoExclusive(true);
    }
    for (QLineEdit *edit : {_xMin, _xMax, _extension, _samples}) {
      edit->clear();
    }
  }
  updateState();
}


void LocalFitWidget::setPlotRangeEnabled(bool enabled) {
  _plotRange->setEnabled(enabled);
}


QString LocalFitWidget::problem() const {
  auto blank = [](QLineEdit *edit) { return edit->text().trimmed().isEmpty(); };
  LocalFitSettings s = settings();
  if (_multiple) {
    if (blank(_xMin) != blank(_xMax)) {
      return tr("Give both ends of the fit range, or neither.");
    }
  } else if (blank(_xMin) || blank(_xMax)) {
    return tr("Give both ends of the fit range.");
  }
  if (!std::isfinite(s.xMin) || !std::isfinite(s.xMax) || !(s.xMin < s.xMax)) {
    return tr("The fit range must be two numbers, the smaller one first.");
  }
  if (_atDataX->isChecked()) {
    return QString();
  }
  if ((!_multiple && blank(_extension)) || !std::isfinite(s.extension) || s.extension < 0.0) {
    return tr("The curve can extend past the fit range by 0 % or more.");
  }
  if ((!_multiple && blank(_samples)) || s.samples < LocalFitSettings::MinSamples
      || s.samples > LocalFitSettings::MaxSamples) {
    return tr("The number of points must be from %1 to %2.")
        .arg(LocalFitSettings::MinSamples).arg(LocalFitSettings::MaxSamples);
  }
  return s.isValid() ? QString() : tr("The fit range is too large.");
}


bool LocalFitWidget::isValid() const {
  return problem().isEmpty();
}


void LocalFitWidget::updateState() {
  _extension->setEnabled(!_atDataX->isChecked());
  _samples->setEnabled(!_atDataX->isChecked());
  _problem->setText(problem());
  _problem->setVisible(!_problem->text().isEmpty());
}


void LocalFitWidget::changed() {
  updateState();
  emit modified();
}


LocalFitSettings LocalFitWidget::defaults() {
  LocalFitSettings s;
  s.evenlySpaced = dialogDefaults().value("localfit/evenlySpaced", s.evenlySpaced).toBool();
  s.extension = dialogDefaults().value("localfit/extension", s.extension).toDouble();
  s.samples = dialogDefaults().value("localfit/samples", s.samples).toInt();
  return s.isValid() ? s : LocalFitSettings();
}


void LocalFitWidget::saveDefaults(const LocalFitSettings &settings) {
  dialogDefaults().setValue("localfit/evenlySpaced", settings.evenlySpaced);
  dialogDefaults().setValue("localfit/extension", settings.extension);
  dialogDefaults().setValue("localfit/samples", settings.samples);
}

}

// vim: ts=2 sw=2 et
