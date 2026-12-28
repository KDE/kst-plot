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

// Edit dialogs and objects changed elsewhere (devel-docs/demodal_plan.md,
// steps e and f): one dialog per object; fields not edited in the dialog
// follow changes made elsewhere; a field edited in the dialog and changed
// elsewhere is named in a bar; Apply writes only edited fields; a deleted
// object disables the dialog; "New ..." buttons open non-modal dialogs.
// A new session closes the windows that show the old one.

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

#include "application.h"
#include "applicationsettingsdialog.h"
#include "basicplugin.h"
#include "colorbutton.h"
#include "curve.h"
#include "curvedialog.h"
#include "datawizard.h"
#include "debugdialog.h"
#include "dialoglauncher.h"
#include "document.h"
#include "filterfitdialog.h"
#include "generatedvector.h"
#include "labelcreator.h"
#include "labelitem.h"
#include "labelitemdialog.h"
#include "lineitem.h"
#include "lineitemdialog.h"
#include "mainwindow.h"
#include "objectstore.h"
#include "plotitem.h"
#include "plotitemdialog.h"
#include "dialogpage.h"
#include "tabwidget.h"
#include "updateserver.h"
#include "vectordialog.h"
#include "vectorselector.h"
#include "view.h"
#include "viewmatrixdialog.h"
#include "viewprimitivedialog.h"

using namespace Kst;

namespace {

MainWindow *window() { return kstApp->mainWindow(); }
ObjectStore *store() { return window()->document()->objectStore(); }

template <class T> QList<T *> visibleDialogs() {
  QList<T *> r;
  for (QWidget *w : QApplication::topLevelWidgets()) {
    if (T *d = qobject_cast<T *>(w)) {
      if (d->isVisible()) {
        r << d;
      }
    }
  }
  return r;
}

GeneratedVectorPtr makeVector(double from, double to) {
  GeneratedVectorPtr v = store()->createObject<GeneratedVector>();
  v->writeLock();
  v->changeRange(from, to, 10);
  v->registerChange();
  v->unlock();
  return v;
}

CurvePtr makeCurve() {
  VectorPtr x(makeVector(0, 1).data());
  VectorPtr y(makeVector(1, 2).data());
  CurvePtr c = store()->createObject<Curve>();
  c->writeLock();
  c->setXVector(x);
  c->setYVector(y);
  c->setColor(QColor("#0000ff"));
  c->setLineWidth(1);
  c->registerChange();
  c->unlock();
  return c;
}

// What a script's object.set does to a curve (lock, set, registerChange) and
// what the IPC server does after a write.
void scriptSets(CurvePtr c, const std::function<void(Curve *)> &set) {
  c->writeLock();
  set(c.data());
  c->registerChange();
  c->unlock();
  UpdateServer::self()->requestUpdateSignal();
}

QWidget *bar(QWidget *dialog) { return dialog->findChild<QWidget *>("_changedElsewhereBar"); }
QString barText(QWidget *dialog) {
  QLabel *l = dialog->findChild<QLabel *>("_changedElsewhereText");
  return l ? l->text() : QString();
}
bool barShown(QWidget *dialog) { return bar(dialog) && bar(dialog)->isVisible(); }

QPushButton *button(QWidget *dialog, QDialogButtonBox::StandardButton which) {
  return dialog->findChild<QDialogButtonBox *>()->button(which);
}

// Types into a spin box as a user would (key events, so the dialog sees input).
void typeInto(QDoubleSpinBox *spin, const QString &text) {
  spin->setFocus();
  QTest::keyClick(spin, Qt::Key_A, Qt::ControlModifier);
  QTest::keyClicks(spin, text);
  QTest::keyClick(spin, Qt::Key_Tab);
}

// What happens in a new session once the old one is gone: new objects, and
// the update that makes every open selector list the vectors of its store.
void useNewSession() {
  makeCurve();
  makeCurve();
  UpdateServer::self()->requestUpdateSignal();
  QTest::qWait(300);   // Dialog::scheduleCheck()'s timer too
}

CurveDialog *openCurveDialog(CurvePtr c) {
  DialogLauncher::self()->showCurveDialog(c);
  QList<CurveDialog *> dialogs = visibleDialogs<CurveDialog>();
  return dialogs.isEmpty() ? nullptr : dialogs.last();
}

}

class TestEditDialogs : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase() {
    window()->show();
    QVERIFY(QTest::qWaitForWindowExposed(window()));
  }

  void cleanup() {
    for (QWidget *w : QApplication::topLevelWidgets()) {
      if (qobject_cast<QDialog *>(w) && w->isVisible()) {
        w->close();
      }
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  }

  // ---- Step e

  void oneDialogPerObject() {
    CurvePtr c = makeCurve();
    QPointer<CurveDialog> first = openCurveDialog(c);
    QVERIFY(first);
    QVERIFY(QTest::qWaitForWindowExposed(first));
    DialogLauncher::self()->showObjectDialog(c);
    QCOMPARE(visibleDialogs<CurveDialog>().size(), 1);
    QCOMPARE(visibleDialogs<CurveDialog>().first(), first.data());
    // Another curve gets a dialog of its own.
    CurvePtr other = makeCurve();
    DialogLauncher::self()->showObjectDialog(other);
    QCOMPARE(visibleDialogs<CurveDialog>().size(), 2);
  }

  void untouchedFieldsFollow() {
    CurvePtr c = makeCurve();
    QPointer<CurveDialog> dialog = openCurveDialog(c);
    QVERIFY(dialog);
    QVERIFY(QTest::qWaitForWindowExposed(dialog));
    ColorButton *color = dialog->findChild<ColorButton *>("_color");
    QDoubleSpinBox *width = dialog->findChild<QDoubleSpinBox *>("_spinBoxLineWidth");
    QVERIFY(color && width);
    QCOMPARE(color->color(), QColor("#0000ff"));

    scriptSets(c, [](Curve *curve) {
      curve->setColor(QColor("#ff0000"));
      curve->setLineWidth(4);
    });
    QTRY_COMPARE(color->color(), QColor("#ff0000"));
    QTRY_COMPARE(width->value(), 4.0);
    QVERIFY(!barShown(dialog));
  }

  void applyKeepsChangesElsewhere() {
    // The known problem: Apply wrote every field back, undoing a script's change.
    CurvePtr c = makeCurve();
    QPointer<CurveDialog> dialog = openCurveDialog(c);
    QVERIFY(dialog);
    QVERIFY(QTest::qWaitForWindowExposed(dialog));
    dialog->activateWindow();
    QDoubleSpinBox *width = dialog->findChild<QDoubleSpinBox *>("_spinBoxLineWidth");
    typeInto(width, "3");
    QCOMPARE(width->value(), 3.0);

    scriptSets(c, [](Curve *curve) { curve->setColor(QColor("#00ff00")); });
    ColorButton *color = dialog->findChild<ColorButton *>("_color");
    QTRY_COMPARE(color->color(), QColor("#00ff00"));
    QCOMPARE(width->value(), 3.0);   // the user's edit stays
    QVERIFY(!barShown(dialog));

    // A change elsewhere just before Apply, not yet seen by the dialog.
    scriptSets(c, [](Curve *curve) { curve->setHasPoints(true); });
    button(dialog, QDialogButtonBox::Apply)->click();
    QCOMPARE(c->lineWidth(), 3.0);
    QCOMPARE(c->color(), QColor("#00ff00"));
    QVERIFY(c->hasPoints());
  }

  void conflictNamesTheField() {
    CurvePtr c = makeCurve();
    QPointer<CurveDialog> dialog = openCurveDialog(c);
    QVERIFY(dialog);
    QVERIFY(QTest::qWaitForWindowExposed(dialog));
    dialog->activateWindow();
    QDoubleSpinBox *width = dialog->findChild<QDoubleSpinBox *>("_spinBoxLineWidth");
    typeInto(width, "3");

    scriptSets(c, [](Curve *curve) { curve->setLineWidth(7); });
    QTRY_VERIFY(barShown(dialog));
    QVERIFY2(barText(dialog).contains("Weight"), qPrintable(barText(dialog)));
    QCOMPARE(width->value(), 3.0);   // still the user's value

    // Reload takes the value set elsewhere.
    dialog->findChild<QPushButton *>("_changedElsewhereReload")->click();
    QCOMPARE(width->value(), 7.0);
    QVERIFY(!barShown(dialog));
  }

  void conflictKeepMine() {
    CurvePtr c = makeCurve();
    QPointer<CurveDialog> dialog = openCurveDialog(c);
    QVERIFY(dialog);
    QVERIFY(QTest::qWaitForWindowExposed(dialog));
    dialog->activateWindow();
    QDoubleSpinBox *width = dialog->findChild<QDoubleSpinBox *>("_spinBoxLineWidth");
    typeInto(width, "3");
    scriptSets(c, [](Curve *curve) { curve->setLineWidth(7); });
    QTRY_VERIFY(barShown(dialog));
    dialog->findChild<QPushButton *>("_changedElsewhereKeep")->click();
    QVERIFY(!barShown(dialog));
    button(dialog, QDialogButtonBox::Apply)->click();
    QCOMPARE(c->lineWidth(), 3.0);
  }

  void conflictAtApplyStopsApply() {
    CurvePtr c = makeCurve();
    QPointer<CurveDialog> dialog = openCurveDialog(c);
    QVERIFY(dialog);
    QVERIFY(QTest::qWaitForWindowExposed(dialog));
    dialog->activateWindow();
    QDoubleSpinBox *width = dialog->findChild<QDoubleSpinBox *>("_spinBoxLineWidth");
    typeInto(width, "3");
    // Changed elsewhere, and Apply pressed before the dialog looked.
    c->writeLock();
    c->setLineWidth(7);
    c->registerChange();
    c->unlock();
    button(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(barShown(dialog));
    QCOMPARE(c->lineWidth(), 7.0);   // nothing applied yet
    button(dialog, QDialogButtonBox::Apply)->click();   // the user has seen the bar
    QCOMPARE(c->lineWidth(), 3.0);
  }

  void deletedObject() {
    CurvePtr c = makeCurve();
    QPointer<CurveDialog> dialog = openCurveDialog(c);
    QVERIFY(dialog);
    QVERIFY(QTest::qWaitForWindowExposed(dialog));
    store()->removeObject(c);
    UpdateServer::self()->requestUpdateSignal();
    QTRY_VERIFY(barShown(dialog));
    QVERIFY2(barText(dialog).contains("deleted"), qPrintable(barText(dialog)));
    QVERIFY(!button(dialog, QDialogButtonBox::Ok)->isEnabled());
    QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
    button(dialog, QDialogButtonBox::Cancel)->click();
    QTRY_VERIFY(!dialog || !dialog->isVisible());
  }

  void plotDialog() {
    View *view = window()->tabWidget()->currentView();
    CreatePlotForCurve *cmd = new CreatePlotForCurve(view);
    cmd->createItem();
    PlotItem *plot = static_cast<PlotItem *>(cmd->item());
    view->appendToLayout(CurvePlacement::Auto, plot, 0);

    plot->edit();
    plot->edit();
    QCOMPARE(visibleDialogs<PlotItemDialog>().size(), 1);
    QPointer<PlotItemDialog> dialog = visibleDialogs<PlotItemDialog>().first();
    QVERIFY(QTest::qWaitForWindowExposed(dialog));

    QCheckBox *xLog = nullptr;
    for (DialogPage *page : dialog->findChildren<DialogPage *>()) {
      if (page->pageTitle() == QLatin1String("X-Axis")) {
        xLog = page->findChild<QCheckBox *>("_scaleLog");
      }
    }
    QVERIFY(xLog);
    QVERIFY(!xLog->isChecked());
    plot->zoomLogX(false, false, true);   // as the IPC's x_log does
    UpdateServer::self()->requestUpdateSignal();
    QTRY_VERIFY(xLog->isChecked());

    plot->remove();
    UpdateServer::self()->requestUpdateSignal();
    QTRY_VERIFY(barShown(dialog));
    QVERIFY(!button(dialog, QDialogButtonBox::Ok)->isEnabled());
  }

  // ---- Step f

  void newVectorFromSelectorIsNotModal() {
    DialogLauncher::self()->showCurveDialog();
    QList<CurveDialog *> dialogs = visibleDialogs<CurveDialog>();
    QVERIFY(!dialogs.isEmpty());
    QPointer<CurveDialog> curveDialog = dialogs.last();
    QVERIFY(QTest::qWaitForWindowExposed(curveDialog));
    VectorSelector *selector = curveDialog->findChild<VectorSelector *>("_yVector");
    QVERIFY(selector);
    QToolButton *newButton = selector->findChild<QToolButton *>("_newVector");
    QVERIFY(newButton);
    const int before = visibleDialogs<VectorDialog>().size();
    QTest::mouseClick(newButton, Qt::LeftButton);   // returns: no nested event loop
    QTRY_COMPARE(visibleDialogs<VectorDialog>().size(), before + 1);
    QVERIFY(!QApplication::activeModalWidget());
    VectorDialog *vectorDialog = visibleDialogs<VectorDialog>().last();
    QVERIFY(!vectorDialog->isModal());

    const int vectors = store()->getObjects<GeneratedVector>().size();
    QPushButton *ok = button(vectorDialog, QDialogButtonBox::Ok);
    QTRY_VERIFY(ok->isEnabled());
    ok->click();
    QTRY_COMPARE(store()->getObjects<GeneratedVector>().size(), vectors + 1);
    GeneratedVectorPtr made = store()->getObjects<GeneratedVector>().last();
    // The selector is told, and selects the new vector.
    QTRY_COMPARE(selector->selectedVector().data(), static_cast<Vector *>(made.data()));
  }

  // ---- A new session: the document and its object store are deleted

  void newSessionClosesDialogs_data() {
    QTest::addColumn<QString>("how");
    QTest::newRow("new") << "new";
    QTest::newRow("open") << "open";
    QTest::newRow("clear") << "clear";
  }

  void newSessionClosesDialogs() {
    QFETCH(QString, how);
    QTemporaryDir dir;
    const QString file = dir.filePath("session.kst");
    QString error;
    if (how == "open") {
      QVERIFY2(window()->saveSession(file, &error), qPrintable(error));
    }

    QList<QPointer<QWidget>> old;
    auto opened = [&old](QWidget *w) { old << w; return w != nullptr; };

    // A curve's dialog with an edit that is not applied.
    CurvePtr c = makeCurve();
    CurveDialog *curveDialog = openCurveDialog(c);
    QVERIFY(opened(curveDialog));
    QVERIFY(QTest::qWaitForWindowExposed(curveDialog));
    curveDialog->activateWindow();
    typeInto(curveDialog->findChild<QDoubleSpinBox *>("_spinBoxLineWidth"), "3");

    // A dialog opened from another one's selector.
    VectorSelector *selector = curveDialog->findChild<VectorSelector *>("_yVector");
    QVERIFY(selector);
    QTest::mouseClick(selector->findChild<QToolButton *>("_newVector"), Qt::LeftButton);
    QTRY_COMPARE(visibleDialogs<VectorDialog>().size(), 1);
    QVERIFY(opened(visibleDialogs<VectorDialog>().first()));

    // Dialogs of view items, with the main window as their parent or none.
    View *view = window()->tabWidget()->currentView();
    CreatePlotForCurve *cmd = new CreatePlotForCurve(view);
    cmd->createItem();
    PlotItem *plot = static_cast<PlotItem *>(cmd->item());
    view->appendToLayout(CurvePlacement::Auto, plot, 0);
    plot->edit();
    QCOMPARE(visibleDialogs<PlotItemDialog>().size(), 1);
    QVERIFY(opened(visibleDialogs<PlotItemDialog>().first()));
    LabelItem *label = new LabelItem(view, "label");
    view->scene()->addItem(label);
    label->edit();
    QCOMPARE(visibleDialogs<LabelItemDialog>().size(), 1);
    QVERIFY(opened(visibleDialogs<LabelItemDialog>().first()));
    LineItem *line = new LineItem(view);
    view->scene()->addItem(line);
    line->edit();
    QCOMPARE(visibleDialogs<LineItemDialog>().size(), 1);
    QVERIFY(opened(visibleDialogs<LineItemDialog>().first()));

    // Windows that are not Kst::Dialogs.
    window()->showScalarEditor();
    QCOMPARE(visibleDialogs<ViewPrimitiveDialog>().size(), 1);
    QVERIFY(opened(visibleDialogs<ViewPrimitiveDialog>().first()));
    window()->showMatrixEditor();
    QCOMPARE(visibleDialogs<ViewMatrixDialog>().size(), 1);
    QVERIFY(opened(visibleDialogs<ViewMatrixDialog>().first()));
    window()->showDataWizard();
    QCOMPARE(visibleDialogs<DataWizard>().size(), 1);
    QVERIFY(opened(visibleDialogs<DataWizard>().first()));

    // Closed already, but not deleted yet.
    CurveDialog *closed = openCurveDialog(makeCurve());
    QVERIFY(opened(closed));
    closed->close();

    // Not about the session: these stay.
    window()->showSettingsDialog();
    window()->showDebugDialog();

    c = nullptr;
    if (how == "new") {
      window()->newDoc(true);
    } else if (how == "open") {
      QVERIFY2(window()->openSession(file, &error), qPrintable(error));
    } else {
      window()->clearSession();
    }

    for (const QPointer<QWidget> &w : old) {
      QVERIFY2(!w, w ? w->metaObject()->className() : "");
    }
    QCOMPARE(visibleDialogs<ApplicationSettingsDialog>().size(), 1);
    QCOMPARE(visibleDialogs<DebugDialog>().size(), 1);
    useNewSession();
  }

  // The label being made is given up as if its dialog had been cancelled.
  void newSessionCancelsNewLabel() {
    QPointer<CreateLabelCommand> cmd = new CreateLabelCommand(window()->tabWidget()->currentView());
    cmd->createItem();
    QCOMPARE(visibleDialogs<LabelCreator>().size(), 1);
    QPointer<LabelCreator> dialog = visibleDialogs<LabelCreator>().first();
    window()->newDoc(true);
    QVERIFY(!dialog);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!cmd);
    useNewSession();
  }

  // ---- The title of a new filter or fit names the plugin that is selected now

  void newFilterTitleFollowsThePlugin() {
    if (DataObject::filterPluginList().size() < 2) {
      QSKIP("filter plugins not built");
    }
    const QString first = DataObject::filterPluginList().first();
    const QString last = DataObject::filterPluginList().last();
    DialogLauncher::self()->showBasicPluginDialog(first);
    QList<FilterFitDialog *> dialogs = visibleDialogs<FilterFitDialog>();
    QCOMPARE(dialogs.size(), 1);
    QCOMPARE(dialogs.first()->windowTitle(), QString("New %1 Plugin").arg(first));
    QComboBox *combo = dialogs.first()->findChild<QComboBox *>("_pluginCombo");
    QVERIFY(combo);
    combo->setCurrentText(last);
    QCOMPARE(dialogs.first()->windowTitle(), QString("New %1 Plugin").arg(last));
    QVERIFY(combo->isEnabled());
    dialogs.first()->close();
  }

  // An existing filter or fit cannot become another plugin: its settings would go to the wrong type.
  void pluginIsFixedWhenEditing() {
    const QString name = DataObject::filterPluginList().first();
    std::unique_ptr<DataObjectConfigWidget> config(DataObject::pluginWidget(name));
    config->setObjectStore(store());
    BasicPluginPtr filter = kst_cast<BasicPlugin>(DataObject::createPlugin(name, store(), config.get()));
    QVERIFY(filter);
    for (const QString &input : filter->inputVectorList()) {
      GeneratedVectorPtr g = store()->createObject<GeneratedVector>();
      g->changeRange(0, 1, 100);
      VectorPtr v = g;
      filter->setInputVector(input, v);
    }
    DialogLauncher::self()->showObjectDialog(filter);
    QList<FilterFitDialog *> dialogs = visibleDialogs<FilterFitDialog>();
    QCOMPARE(dialogs.size(), 1);
    QComboBox *combo = dialogs.first()->findChild<QComboBox *>("_pluginCombo");
    QVERIFY(combo);
    QCOMPARE(combo->currentText(), name);
    QVERIFY(!combo->isEnabled());
    dialogs.first()->close();
    store()->removeObject(filter);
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
  TestEditDialogs test;
  return QTest::qExec(&test, argc, argv);
}

#include "testeditdialogs.moc"
