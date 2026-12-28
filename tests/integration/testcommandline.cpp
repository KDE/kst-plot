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

// Data files named on the command line: the --ascii... options apply to the files after them,
// however these are named, and win over the settings saved for the file.  And in sessions: the
// path that is saved, and what happens when the file is gone.

#include <memory>

#include <QDialog>
#include <QDir>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtTest>

#include "application.h"
#include "basicplugin.h"
#include "curve.h"
#include "datasourcepluginmanager.h"
#include "datasourceselector.h"
#include "datavector.h"
#include "debug.h"
#include "document.h"
#include "interactive.h"
#include "mainwindow.h"
#include "objectstore.h"
#include "psd.h"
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

  // From here they replace the session.  Saved in another directory than the one kst was started in.
  void sessionPaths() {
    QVERIFY(QDir().mkdir("elsewhere"));
    const QString file = QDir::current().absoluteFilePath("elsewhere/s.kst");
    const QString data = QDir::current().absoluteFilePath("relative.txt");
    QVERIFY(document()->save(file));
    const QString text = read(file);
    QVERIFY(text.contains("file=\"" + data + "\" fileRelative=\"../relative.txt\""));
    QVERIFY(!text.contains("elsewhere/relative.txt"));
    Debug::self()->clear();
    kstApp->mainWindow()->newDoc(true);
    QVERIFY(document()->open(file));
    UpdateManager::self()->doUpdates(true);
    QCOMPARE(store()->getObjects<DataVector>().size(), 8);
    for (DataVectorPtr v : store()->getObjects<DataVector>()) {
      QCOMPARE(v->length(), 3);
    }
    noMessages();
  }

  // The same file by a relative name, its full path and a URL is one data source.
  void oneSourcePerFile() {
    kstApp->mainWindow()->newDoc(true);
    const QString path = QDir::current().absoluteFilePath("relative.txt");
    DataSourcePtr source = DataSourcePluginManager::findOrLoadSource(store(), "relative.txt");
    QVERIFY(source);
    QCOMPARE(source->fileName(), path);
    QCOMPARE(DataSourcePluginManager::findOrLoadSource(store(), path).data(), source.data());
    QCOMPARE(DataSourcePluginManager::findOrLoadSource(store(), QUrl::fromLocalFile(path).toString()).data(), source.data());
  }

  void missingFile_data() {
    QTest::addColumn<QString>("replacement");
    QTest::newRow("skip") << "";
    QTest::newRow("another file") << "moved.txt";
  }

  // The dialog for a data file that is not there: the rest of the session loads without the file,
  // or everything as it was with the one chosen instead.
  void missingFile() {
    QFETCH(QString, replacement);
    if (!DataObject::localFitPluginList().contains("Gaussian Fit")) {
      QSKIP("fits not built (no GSL)");
    }
    kstApp->mainWindow()->newDoc(true);
    QFile::remove("moved.txt");
    QVERIFY(QFile::copy("full.txt", "gone.txt"));
    DataSourcePluginManager::settingsObject().beginGroup("ASCII file");
    for (const char *name : {"gone.txt", "moved.txt"}) {
      DataSourcePluginManager::settingsObject().beginGroup(QDir::current().absoluteFilePath(name));
      DataSourcePluginManager::settingsObject().setValue("Read Fields", true);
      DataSourcePluginManager::settingsObject().setValue("Data Start", 1);
      DataSourcePluginManager::settingsObject().endGroup();
    }
    DataSourcePluginManager::settingsObject().endGroup();
    VectorPtr x = vector("gone.txt", "Time"), y = vector("gone.txt", "DetA");
    QVERIFY(x && y);
    VectorPtr kept = vector("full.txt", "INDEX");
    QVERIFY(kept);
    std::unique_ptr<DataObjectConfigWidget> widget(DataObject::pluginWidget("Gaussian Fit"));
    widget->setObjectStore(store());
    widget->setVectorX(x);
    widget->setVectorY(y);
    BasicPluginPtr fit = kst_cast<BasicPlugin>(DataObject::createPlugin("Gaussian Fit", store(), widget.get(), true));
    QVERIFY(fit);
    PSDPtr spectra[2];
    for (int i = 0; i < 2; ++i) {
      spectra[i] = store()->createObject<PSD>();
      spectra[i]->writeLock();
      spectra[i]->change(i ? kept : y, 1.0, false, 4, false, false, QString(), QString());
      spectra[i]->registerChange();
      spectra[i]->unlock();
    }
    CurvePtr curve = store()->createObject<Curve>();
    curve->setXVector(x);
    curve->setYVector(fit->outputVector("Fit"));
    UpdateManager::self()->doUpdates(true);
    const QStringList names = objectNames();
    const QString keptName = spectra[1]->shortName();
    widget.reset();
    curve = 0;
    spectra[0] = spectra[1] = 0;
    fit = 0;
    x = y = kept = 0;
    const QString file = QDir::current().absoluteFilePath("missing.kst");
    QVERIFY(document()->save(file));
    QVERIFY(QFile::rename("gone.txt", "moved.txt"));

    kstApp->mainWindow()->newDoc(true);
    Debug::self()->clear();
    const bool wasInteractive = isInteractive();
    setInteractive(true);
    int dialogs = 0;
    QTimer answer;
    connect(&answer, &QTimer::timeout, this, [&]() {
      QDialog *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!d || !d->findChild<QPushButton *>("_skip")) {
        return;
      }
      if (replacement.isEmpty()) {
        ++dialogs;
        d->findChild<QPushButton *>("_skip")->click();
      } else if (d->findChild<QPushButton *>("_change")->isEnabled()) {
        ++dialogs;
        d->findChild<QPushButton *>("_change")->click();
      } else {
        DataSourceSelector *url = d->findChild<DataSourceSelector *>("_url");
        const QString path = QDir(QFileInfo(file).absolutePath()).absoluteFilePath(replacement);
        if (url->file() != path) {
          url->setFile(path);
        }
      }
    });
    answer.start(50);
    const bool opened = document()->open(file);
    answer.stop();
    setInteractive(wasInteractive);
    QVERIFY2(opened, qPrintable(document()->lastError()));
    UpdateManager::self()->doUpdates(true);
    QCOMPARE(dialogs, 1);
    if (replacement.isEmpty()) {
      QCOMPARE(store()->getObjects<DataVector>().size(), 1);
      QCOMPARE(store()->getObjects<BasicPlugin>().size(), 0);
      QCOMPARE(store()->getObjects<Curve>().size(), 0);
      QCOMPARE(store()->getObjects<PSD>().size(), 1);
      QCOMPARE(store()->getObjects<PSD>().first()->shortName(), keptName);
    } else {
      QCOMPARE(store()->dataSourceList().size(), 2);
      QCOMPARE(objectNames(), names);
      noRenames();
    }
    // Kst goes on working.
    UpdateManager::self()->doUpdates(true);
    QVERIFY(document()->save(file));
  }

private:
  static Document *document() { return kstApp->mainWindow()->document(); }
  static ObjectStore *store() { return document()->objectStore(); }

  static QString read(const QString &file) {
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
  }

  static VectorPtr vector(const QString &file, const QString &field) {
    DataSourcePtr source = DataSourcePluginManager::findOrLoadSource(store(), file);
    if (!source) {
      return VectorPtr();
    }
    DataVectorPtr v = store()->createObject<DataVector>();
    v->writeLock();
    v->change(source, field, 0, false, -1, true, 0, false, false);
    v->registerChange();
    v->unlock();
    return VectorPtr(v.data());
  }

  static QStringList objectNames() {
    QStringList names;
    for (ObjectPtr o : store()->objectList()) {
      names << o->typeString() + ' ' + o->shortName();
    }
    names.sort();
    return names;
  }

  static void noRenames() {
    for (const Debug::LogMessage &m : Debug::self()->messages()) {
      QVERIFY2(!m.msg.contains("used twice"), qPrintable(m.msg));
    }
  }

  static void noMessages() {
    for (const Debug::LogMessage &m : Debug::self()->messages()) {
      QVERIFY2(m.level == Debug::Trace || m.level == Debug::Notice, qPrintable(m.msg));
    }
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
