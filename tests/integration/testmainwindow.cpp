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

// What the main window's actions tell the user.

#include <QAction>
#include <QTemporaryDir>
#include <QtTest>

#include "application.h"
#include "mainwindow.h"
#include "testsettings.h"

class TestMainWindow : public QObject {
  Q_OBJECT

private Q_SLOTS:
  // The keys of the data range actions, which their tool tips and status tips name.
  void dataRangeShortcuts_data() {
    QTest::addColumn<QString>("text");
    QTest::addColumn<QKeySequence>("key");
    QTest::addColumn<QString>("tip");
    QTest::newRow("back") << "&Back One Screen" << QKeySequence(Qt::Key_PageUp) << "(Page Up)";
    QTest::newRow("forward") << "&Forward One Screen" << QKeySequence(Qt::Key_PageDown) << "(Page Down)";
    QTest::newRow("back 1/5th") << "&Back 1/5th Screen" << QKeySequence(Qt::SHIFT | Qt::Key_PageUp) << "(Shift + Page Up)";
    QTest::newRow("forward 1/5th") << "&Forward 1/5th Screen" << QKeySequence(Qt::SHIFT | Qt::Key_PageDown) << "(Shift + Page Down)";
  }

  void dataRangeShortcuts() {
    QFETCH(QString, text);
    QFETCH(QKeySequence, key);
    QFETCH(QString, tip);
    QAction *action = nullptr;
    for (QAction *a : kstApp->mainWindow()->findChildren<QAction *>()) {
      if (a->text() == text) {
        action = a;
      }
    }
    QVERIFY(action);
    QCOMPARE(action->shortcut(), key);
    QVERIFY2(action->toolTip().endsWith(tip), qPrintable(action->toolTip()));
    QVERIFY2(action->statusTip().endsWith(tip), qPrintable(action->statusTip()));
  }
};

int main(int argc, char **argv) {
  QTemporaryDir settings;
  isolateTestSettings(settings.path());
  Kst::Application application(argc, argv);
  Q_INIT_RESOURCE(icons);
  application.initMainWindow();
  TestMainWindow test;
  return QTest::qExec(&test, argc, argv);
}

#include "testmainwindow.moc"
