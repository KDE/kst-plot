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

// Local fits in the GUI: the plot's menu, the dialog, moving fits to the range that a plot shows,
// editing several, and sessions.  What they calculate is in testnumericalplugins.

#include <memory>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "application.h"
#include "basicplugin.h"
#include "curve.h"
#include "datavector.h"
#include "debug.h"
#include "datasourcepluginmanager.h"
#include "dialogdefaults.h"
#include "dialoglauncher.h"
#include "document.h"
#include "editmultiplewidget.h"
#include "filterfitdialog.h"
#include "generatedvector.h"
#include "mainwindow.h"
#include "objectstore.h"
#include "plotitem.h"
#include "plotitemmanager.h"
#include "tabwidget.h"
#include "updatemanager.h"
#include "view.h"

using namespace Kst;

namespace {

MainWindow *window() { return kstApp->mainWindow(); }
ObjectStore *store() { return window()->document()->objectStore(); }

VectorPtr makeVector(double from, double to) {
  GeneratedVectorPtr v = store()->createObject<GeneratedVector>();
  v->writeLock();
  v->changeRange(from, to, 101);
  v->registerChange();
  v->unlock();
  return VectorPtr(v.data());
}

// A fit made without the dialog.
BasicPluginPtr makeLinearFit(VectorPtr x, VectorPtr y) {
  std::unique_ptr<DataObjectConfigWidget> widget(DataObject::pluginWidget("Linear Fit"));
  if (!widget) {
    return BasicPluginPtr();
  }
  widget->setObjectStore(store());
  widget->setVectorX(x);
  widget->setVectorY(y);
  return kst_cast<BasicPlugin>(DataObject::createPlugin("Linear Fit", store(), widget.get(), true));
}

// A plot of y = 2 x + 1, x from 0 to 10.
PlotItem *makePlot() {
  CurvePtr c = store()->createObject<Curve>();
  VectorPtr x = makeVector(0, 10), y = makeVector(1, 21);
  c->writeLock();
  c->setXVector(x);
  c->setYVector(y);
  c->registerChange();
  c->unlock();
  UpdateManager::self()->doUpdates(true);
  CreatePlotForCurve *cmd = new CreatePlotForCurve();
  cmd->createItem();
  PlotItem *plot = static_cast<PlotItem *>(cmd->item());
  plot->view()->appendToLayout(CurvePlacement::Auto, plot, 0);
  plot->renderItem(PlotRenderItem::Cartesian)->addRelation(kst_cast<Relation>(c));
  return plot;
}

void show(PlotItem *plot, double from, double to) {
  plot->zoomXRange(QRectF(QPointF(from, 0), QPointF(to, 30)));
}

QAction *find(const QList<QAction *> &actions, const QString &text) {
  for (QAction *a : actions) {
    if (a->text() == text) {
      return a;
    }
  }
  return nullptr;
}

QStringList texts(QMenu *menu) {
  QStringList r;
  for (QAction *a : menu->actions()) {
    if (!a->isSeparator()) {
      r << a->text();
    }
  }
  return r;
}

FilterFitDialog *dialog() {
  FilterFitDialog *r = nullptr;
  for (QWidget *w : QApplication::topLevelWidgets()) {
    FilterFitDialog *d = qobject_cast<FilterFitDialog *>(w);
    if (d && d->isVisible()) {
      r = d;
    }
  }
  return r;
}

QLineEdit *edit(QWidget *d, const char *name) { return d->findChild<QLineEdit *>(name); }
QPushButton *okButton(QWidget *d) { return d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok); }

// Opens the dialog for a new local fit of the plot's first curve, from the plot's menu.
FilterFitDialog *openNew(PlotItem *plot) {
  QMenu menu;
  plot->addToMenuForContextEvent(menu);
  QAction *create = find(menu.actions(), "Create Local Fit");
  if (!create || !create->menu() || create->menu()->isEmpty()) {
    return nullptr;
  }
  create->menu()->actions().first()->trigger();
  FilterFitDialog *d = dialog();
  if (d) {
    d->findChild<QComboBox *>("_pluginCombo")->setCurrentText("Linear Fit");
  }
  return d;
}

BasicPluginPtr makeFit(PlotItem *plot) {
  const BasicPluginList before = plot->localFits();
  FilterFitDialog *d = openNew(plot);
  if (!d) {
    return BasicPluginPtr();
  }
  okButton(d)->click();
  UpdateManager::self()->doUpdates(true);
  for (const BasicPluginPtr &fit : plot->localFits()) {
    if (!before.contains(fit)) {
      return fit;
    }
  }
  return BasicPluginPtr();
}

void compareRange(BasicPluginPtr fit, double from, double to) {
  QVERIFY(fit);
  QVERIFY2(qAbs(fit->localFit().xMin - from) < 1e-9 && qAbs(fit->localFit().xMax - to) < 1e-9,
           qPrintable(QString("%1 to %2").arg(fit->localFit().xMin).arg(fit->localFit().xMax)));
}

}

namespace {

// The short names of everything a fit makes, with what they are.
QStringList outputNames(BasicPluginPtr fit) {
  QStringList r;
  for (auto it = fit->outputVectors().constBegin(); it != fit->outputVectors().constEnd(); ++it) {
    r << it.key() + ' ' + it.value()->shortName();
    const ScalarMap statistics = it.value()->scalars();
    for (auto s = statistics.constBegin(); s != statistics.constEnd(); ++s) {
      r << it.key() + ':' + s.key() + ' ' + s.value()->shortName();
    }
  }
  for (auto it = fit->outputScalars().constBegin(); it != fit->outputScalars().constEnd(); ++it) {
    r << it.key() + ' ' + it.value()->shortName();
  }
  r.sort();
  return r;
}

}

class TestLocalFit : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase() {
    window()->show();
    QVERIFY(QTest::qWaitForWindowExposed(window()));
    if (!DataObject::localFitPluginList().contains("Linear Fit")) {
      QSKIP("fits not built (no GSL)");
    }
  }

  void init() { dialogDefaults().remove("localfit"); }

  void cleanup() {
    for (QWidget *w : QApplication::topLevelWidgets()) {
      if (qobject_cast<QDialog *>(w) && w->isVisible()) {
        w->close();
      }
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  }

  void newFit() {
    PlotItem *plot = makePlot();
    show(plot, 2, 4);
    FilterFitDialog *d = openNew(plot);
    QVERIFY(d);
    QCOMPARE(d->windowTitle(), QString("New Local Linear Fit"));
    QCOMPARE(d->findChild<QComboBox *>("_pluginCombo")->findText("Knee Frequency Fit"), -1);
    QCOMPARE(edit(d, "_localFitXMin")->text().toDouble(), 2.0);
    QCOMPARE(edit(d, "_localFitXMax")->text().toDouble(), 4.0);
    QCOMPARE(edit(d, "_localFitExtension")->text(), QString("5"));
    QCOMPARE(edit(d, "_localFitSamples")->text(), QString("500"));
    QVERIFY(d->findChild<QRadioButton *>("_localFitEvenlySpaced")->isChecked());

    // The plot is zoomed while the dialog is open.
    show(plot, 3, 5);
    QCOMPARE(edit(d, "_localFitXMin")->text().toDouble(), 2.0);
    d->findChild<QPushButton *>("_localFitPlotRange")->click();
    QCOMPARE(edit(d, "_localFitXMin")->text().toDouble(), 3.0);

    // A bad range cannot be applied.
    edit(d, "_localFitXMin")->setText("7");
    QVERIFY(!okButton(d)->isEnabled());
    edit(d, "_localFitXMin")->setText("x");
    QVERIFY(!okButton(d)->isEnabled());
    edit(d, "_localFitXMin")->setText("3");
    QVERIFY(okButton(d)->isEnabled());
    okButton(d)->click();
    UpdateManager::self()->doUpdates(true);

    QCOMPARE(plot->localFits().size(), 1);
    BasicPluginPtr fit = plot->localFits().first();
    compareRange(fit, 3, 5);
    QCOMPARE(plot->curveList().size(), 2);
    CurvePtr curve = plot->curveList().last();
    QCOMPARE(curve->xVector().data(), fit->outputVector(BasicPlugin::localFitX).data());
    QCOMPARE(curve->yVector().data(), fit->outputVector("Fit").data());
    QCOMPARE(curve->xVector()->length(), 500);
    QVERIFY(qAbs(curve->xVector()->min() - 2.9) < 1e-9);
    QVERIFY(qAbs(curve->xVector()->max() - 5.1) < 1e-9);
    QVERIFY(qAbs(fit->outputVector("Parameters Vector")->value(1) - 2) < 1e-9);
  }

  // The fits of whole vectors have nothing of local fits.
  void wholeFitIsAsBefore() {
    PlotItem *plot = makePlot();
    QMenu menu;
    plot->addToMenuForContextEvent(menu);
    QAction *create = find(menu.actions(), "Create Fit");
    QVERIFY(create);
    QVERIFY(!find(menu.actions(), "Move Local Fit Here"));
    create->menu()->actions().first()->trigger();
    FilterFitDialog *d = dialog();
    QVERIFY(d);
    QVERIFY(!edit(d, "_localFitXMin"));
    d->findChild<QComboBox *>("_pluginCombo")->setCurrentText("Linear Fit");
    okButton(d)->click();
    UpdateManager::self()->doUpdates(true);
    QCOMPARE(plot->curveList().size(), 2);
    QCOMPARE(plot->curveList().last()->xVector().data(), plot->curveList().first()->xVector().data());
    QVERIFY(plot->localFits().isEmpty());
  }

  // The axes follow the data, not the curve of the fit, unless it is the only curve.
  void autoscale() {
    PlotItem *plot = makePlot();   // x from 0 to 10; the curve of the fit from -0.5 to 10.5
    plot->zoomMaximum();
    const double from = plot->xMin(), to = plot->xMax();
    FilterFitDialog *d = openNew(plot);
    QVERIFY(d);
    QCheckBox *ignore = d->findChild<QCheckBox *>("_ignoreAutoScale");
    QVERIFY(ignore->isChecked());
    edit(d, "_localFitXMin")->setText("0");
    edit(d, "_localFitXMax")->setText("10");
    okButton(d)->click();
    UpdateManager::self()->doUpdates(true);
    QVERIFY(plot->curveList().last()->ignoreAutoScale());
    plot->zoomMaximum();
    QCOMPARE(plot->xMin(), from);
    QCOMPARE(plot->xMax(), to);

    d = openNew(plot);
    QVERIFY(d);
    d->findChild<QCheckBox *>("_ignoreAutoScale")->setChecked(false);
    edit(d, "_localFitXMin")->setText("0");
    edit(d, "_localFitXMax")->setText("10");
    okButton(d)->click();
    UpdateManager::self()->doUpdates(true);
    plot->zoomMaximum();
    QVERIFY(plot->xMin() <= -0.5 && plot->xMax() >= 10.5);

    const QList<PlotItem *> before = PlotItemManager::plotsForView(plot->view());
    d = openNew(plot);
    QVERIFY(d);
    d->findChild<QRadioButton *>("_newPlot")->click();
    okButton(d)->click();
    UpdateManager::self()->doUpdates(true);
    int added = 0;
    for (PlotItem *p : PlotItemManager::plotsForView(plot->view())) {
      if (!before.contains(p)) {
        ++added;
        QCOMPARE(p->curveList().size(), 1);
        QVERIFY(!p->curveList().first()->ignoreAutoScale());
      }
    }
    QCOMPARE(added, 1);
  }

  // How the curve is calculated is the default for the next fit; the range is not.
  void defaultsAreRemembered() {
    PlotItem *plot = makePlot();
    show(plot, 2, 4);
    FilterFitDialog *d = openNew(plot);
    QVERIFY(d);
    edit(d, "_localFitExtension")->setText("20");
    edit(d, "_localFitSamples")->setText("50");
    d->findChild<QRadioButton *>("_localFitAtDataX")->click();
    QVERIFY(!edit(d, "_localFitSamples")->isEnabled());
    okButton(d)->click();
    show(plot, 6, 8);
    d = openNew(plot);
    QVERIFY(d);
    QCOMPARE(edit(d, "_localFitXMin")->text().toDouble(), 6.0);
    QCOMPARE(edit(d, "_localFitExtension")->text(), QString("20"));
    QCOMPARE(edit(d, "_localFitSamples")->text(), QString("50"));
    QVERIFY(d->findChild<QRadioButton *>("_localFitAtDataX")->isChecked());
  }

  void moveHere() {
    PlotItem *plot = makePlot();
    show(plot, 2, 4);
    BasicPluginPtr first = makeFit(plot), second = makeFit(plot);
    QVERIFY(first && second);
    show(plot, 6, 8);
    compareRange(first, 2, 4);   // zooming alone does not move it

    QMenu menu;
    plot->addToMenuForContextEvent(menu);
    QAction *move = find(menu.actions(), "Move Local Fit Here");
    QVERIFY(move);
    QCOMPARE(texts(move->menu()), QStringList({first->Name(), second->Name(), "All in This Plot"}));
    find(move->menu()->actions(), first->Name())->trigger();
    compareRange(first, 6, 8);
    compareRange(second, 2, 4);
    // The extension follows the range; the number of points stays.
    VectorPtr x = first->outputVector(BasicPlugin::localFitX);
    QCOMPARE(x->length(), 500);
    QVERIFY(qAbs(x->min() - 5.9) < 1e-9 && qAbs(x->max() - 8.1) < 1e-9);

    find(move->menu()->actions(), "All in This Plot")->trigger();
    compareRange(second, 6, 8);
  }

  void moveInTiedPlots() {
    PlotItem *a = makePlot(), *b = makePlot(), *c = makePlot();
    BasicPluginPtr fitA = makeFit(a), fitB = makeFit(b), fitC = makeFit(c);
    QVERIFY(fitA && fitB && fitC);
    a->setTiedZoom(true, false);
    b->setTiedZoom(true, false);
    show(a, 1, 2);
    QMenu menu;
    a->addToMenuForContextEvent(menu);
    QAction *move = find(menu.actions(), "Move Local Fit Here");
    QVERIFY(move);
    QCOMPARE(texts(move->menu()), QStringList({fitA->Name(), "All in Tied Plots"}));
    find(move->menu()->actions(), "All in Tied Plots")->trigger();
    compareRange(fitA, 1, 2);
    compareRange(fitB, 1, 2);
    QVERIFY(fitC->localFit().xMax > 9);
    a->setTiedZoom(false, false);
    b->setTiedZoom(false, false);
  }

  void editOneAndSeveral() {
    PlotItem *plot = makePlot();
    show(plot, 2, 4);
    BasicPluginPtr first = makeFit(plot), second = makeFit(plot), third = makeFit(plot);
    QVERIFY(first && second && third);

    DialogLauncher::self()->showObjectDialog(first);
    FilterFitDialog *d = dialog();
    QVERIFY(d);
    QCOMPARE(d->windowTitle(), QString("Edit Local Linear Fit"));
    QCOMPARE(edit(d, "_localFitXMin")->text().toDouble(), 2.0);
    // It follows a move from the plot's menu, and takes the range of the plot with the fit.
    show(plot, 5, 9);
    d->findChild<QPushButton *>("_localFitPlotRange")->click();
    QCOMPARE(edit(d, "_localFitXMin")->text().toDouble(), 5.0);
    edit(d, "_localFitSamples")->setText("30");
    d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Apply)->click();
    compareRange(first, 5, 9);
    QCOMPARE(first->localFit().samples, 30);

    // Several: what is left blank stays as it is.
    d->editMultiple({ObjectPtr(first.data()), ObjectPtr(second.data())});
    QVERIFY(edit(d, "_localFitXMin")->text().isEmpty());
    edit(d, "_localFitXMin")->setText("1");
    QVERIFY(!okButton(d)->isEnabled());   // half a range
    edit(d, "_localFitXMax")->setText("3");
    QVERIFY(okButton(d)->isEnabled());
    okButton(d)->click();
    UpdateManager::self()->doUpdates(true);
    compareRange(first, 1, 3);
    compareRange(second, 1, 3);
    compareRange(third, 2, 4);
    QCOMPARE(first->localFit().samples, 30);
    QCOMPARE(second->localFit().samples, 500);
    QVERIFY(second->localFit().evenlySpaced);
  }

  // Last: they replace the session.
  void session() {
    PlotItem *plot = makePlot();
    show(plot, 0.1, 1.0 / 3.0 + 1);
    // Other scalars can be made between the plugin's outputs and those of the local fit, as the
    // dialog of a Gaussian fit does for its offset.
    BasicPluginPtr fit = makeLinearFit(plot->curveList().first()->xVector(), plot->curveList().first()->yVector());
    QVERIFY(fit);
    fit->writeLock();
    ScalarPtr between = store()->createObject<Scalar>();
    between->setOrphan(true);
    fit->setLocalFit(LocalFitSettings());
    fit->registerChange();
    fit->unlock();
    CurvePtr curve = store()->createObject<Curve>();
    curve->setXVector(fit->outputVector(BasicPlugin::localFitX));
    curve->setYVector(fit->outputVector("Fit"));
    plot->renderItem(PlotRenderItem::Cartesian)->addRelation(kst_cast<Relation>(curve));
    curve = 0;
    LocalFitSettings settings = fit->localFit();
    settings.extension = 12.5;
    settings.samples = 77;
    settings.xMin = 0.1;
    settings.xMax = 1.0 / 3.0 + 1;
    fit->writeLock();
    fit->setLocalFit(settings);
    fit->registerChange();
    fit->unlock();
    UpdateManager::self()->doUpdates(true);
    const QString name = fit->shortName();
    const QStringList outputs = outputNames(fit);
    const double chi2 = fit->outputScalar("chi^2/nu")->value();
    fit = 0;
    between = 0;
    Debug::self()->clear();

    QTemporaryDir dir;
    const QString file = dir.filePath("local.kst");
    QVERIFY(window()->document()->save(file));
    // The fit's dialog is closed; delete it, as the event loop does before a user can open a file.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    window()->newDoc(true);
    QVERIFY(window()->document()->open(file));
    UpdateManager::self()->doUpdates(true);

    BasicPluginPtr loaded = kst_cast<BasicPlugin>(store()->retrieveObject(name));
    QVERIFY(loaded);
    QVERIFY(loaded->isLocalFit());
    QVERIFY(loaded->localFit() == settings);
    QCOMPARE(outputNames(loaded), outputs);
    for (const Debug::LogMessage &m : Debug::self()->messages()) {
      QVERIFY2(!m.msg.contains("used twice"), qPrintable(m.msg));
    }
    QCOMPARE(loaded->outputVector(BasicPlugin::localFitX)->length(), 77);
    QVERIFY(qAbs(loaded->outputScalar("chi^2/nu")->value() - chi2) < 1e-12);
    bool drawn = false;
    for (PlotItem *p : PlotItemManager::plotsForView(window()->tabWidget()->currentView())) {
      drawn = drawn || p->localFits().contains(loaded);
    }
    QVERIFY(drawn);
  }

  // Opening a session updates the fits once before the data are read: not worth a message.
  void sessionWithDataFile() {
    QTemporaryDir dir;
    const QString data = dir.filePath("data.txt"), file = dir.filePath("local.kst");
    QFile f(data);
    QVERIFY(f.open(QIODevice::WriteOnly));
    for (int i = 0; i < 100; ++i) {
      f.write(QByteArray::number(i) + ' ' + QByteArray::number(2 * i + 1) + '\n');
    }
    f.close();
    window()->newDoc(true);
    DataSourcePtr source = DataSourcePluginManager::findOrLoadSource(store(), data);
    QVERIFY(source);
    DataVectorPtr v[2];
    for (int i = 0; i < 2; ++i) {
      v[i] = store()->createObject<DataVector>();
      v[i]->writeLock();
      v[i]->change(source, QString("Column %1").arg(i + 1), 0, false, -1, true, 0, false, false);
      v[i]->registerChange();
      v[i]->unlock();
    }
    for (bool local : {false, true}) {
      BasicPluginPtr fit = makeLinearFit(VectorPtr(v[0].data()), VectorPtr(v[1].data()));
      QVERIFY(fit);
      fit->writeLock();
      if (local) {
        LocalFitSettings settings;
        settings.xMin = 10;
        settings.xMax = 20;
        fit->setLocalFit(settings);
      }
      fit->registerChange();
      fit->unlock();
    }
    UpdateManager::self()->doUpdates(true);
    v[0] = v[1] = 0;
    source = 0;
    QVERIFY(window()->document()->save(file));

    Debug::self()->clear();
    window()->openFile(file);
    const auto fitted = []() {
      int n = 0;
      for (const BasicPluginPtr &fit : store()->getObjects<BasicPlugin>()) {
        n += qAbs(fit->outputVector("Parameters Vector")->value(1) - 2) < 1e-9;
      }
      return n;
    };
    QTRY_COMPARE(fitted(), 2);
    for (const Debug::LogMessage &m : Debug::self()->messages()) {
      QVERIFY2(!m.msg.contains("algorithm failed") && !m.msg.contains("works again")
               && !m.msg.contains("used twice"), qPrintable(m.msg));
    }
  }
};

int main(int argc, char **argv) {
  QTemporaryDir settings;
  // Kst's settings and the plugins' go to a temporary directory, never the user's own.
  qputenv("XDG_CONFIG_HOME", settings.path().toLocal8Bit());
  QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settings.path());
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
  Kst::Application application(argc, argv);
  Q_INIT_RESOURCE(icons);
  application.initMainWindow();
  TestLocalFit test;
  return QTest::qExec(&test, argc, argv);
}

#include "testlocalfit.moc"
