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

// The --ascii... options of the command line apply to the files after them, however these are
// named, and win over the settings saved for the file.

#include <QDir>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "application.h"
#include "datasourcepluginmanager.h"
#include "datavector.h"
#include "document.h"
#include "mainwindow.h"
#include "objectstore.h"
#include "updatemanager.h"

using namespace Kst;

class TestCommandLine : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void asciiOptions_data() {
    QTest::addColumn<QString>("file");
    QTest::newRow("relative") << "relative.txt";
    QTest::newRow("relative, with saved settings") << "saved.txt";
    QTest::newRow("in a subdirectory") << "sub/below.txt";
    QTest::newRow("full path") << "full.txt";
  }

  void asciiOptions() {
    QFETCH(QString, file);
    const QString path = QDir::current().absoluteFilePath(file);
    int found = 0;
    for (DataVectorPtr v : kstApp->mainWindow()->document()->objectStore()->getObjects<DataVector>()) {
      if (QDir::current().absoluteFilePath(v->filename()) == path) {
        ++found;
        QVERIFY2(v->field() == "Time" || v->field() == "DetA", qPrintable(v->field()));
        QCOMPARE(v->length(), 3);
        QCOMPARE(v->value(2), v->field() == "Time" ? 3.0 : 30.0);
      }
    }
    QCOMPARE(found, 2);
  }
};

int main(int argc, char **argv) {
  QTemporaryDir dir;
  // Kst's settings and the plugins' go to a temporary directory, never the user's own.
  qputenv("XDG_CONFIG_HOME", dir.path().toLocal8Bit());
  QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, dir.path());
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());

  const QString start = QDir::currentPath();
  QDir::setCurrent(dir.path());
  QDir().mkdir("sub");
  for (const char *file : {"relative.txt", "saved.txt", "sub/below.txt", "full.txt"}) {
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly)) {
      return 1;
    }
    f.write("Time DetA\n1 10\n2 20\n3 30\n");
  }

  // Kst reads its command line from the application's arguments.
  QList<QByteArray> words{argv[0], "--asciiFieldNames", "1", "--asciiDataStart", "2"};
  for (const QByteArray &file : {QByteArray("relative.txt"), QByteArray("saved.txt"), QByteArray("sub/below.txt"),
                                 QDir::current().absoluteFilePath("full.txt").toLocal8Bit()}) {
    words << file << "-x" << "Time" << "-y" << "DetA";
  }
  std::vector<char *> args;
  for (QByteArray &word : words) {
    args.push_back(word.data());
  }
  args.push_back(nullptr);
  int n = int(words.size());

  Kst::Application application(n, args.data());
  Q_INIT_RESOURCE(icons);
  application.initMainWindow();
  QSettings &saved = DataSourcePluginManager::settingsObject();
  saved.beginGroup("ASCII file");
  saved.beginGroup(QDir::current().absoluteFilePath("saved.txt"));
  saved.setValue("Read Fields", false);
  saved.setValue("Data Start", 0);
  saved.endGroup();
  saved.endGroup();
  if (!application.mainWindow()->initFromCommandLine()) {
    return 1;
  }
  UpdateManager::self()->doUpdates(true);

  TestCommandLine test;
  const int result = QTest::qExec(&test, argc, argv);
  QDir::setCurrent(start);
  return result;
}

#include "testcommandline.moc"
