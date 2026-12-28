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

#include "basicpluginfactory.h"

#include "debug.h"
#include "basicplugin.h"
#include "datacollection.h"
#include "objectstore.h"

#include <memory>

namespace Kst {

BasicPluginFactory::BasicPluginFactory()
: ObjectFactory() {
  registerFactory(BasicPlugin::staticTypeTag, this);
}


BasicPluginFactory::~BasicPluginFactory() {
}


DataObjectPtr BasicPluginFactory::generateObject(ObjectStore *store, QXmlStreamReader& xml) {
  Q_ASSERT(store);

  // Only to create the plugin.  Its selectors are set to this store and listen
  // for object list changes: one left behind outlives the store.
  std::unique_ptr<DataObjectConfigWidget> configWidget;
  QString pluginName;
  QString descriptiveName;
  QString slaveShortNames;
  BasicPluginPtr dataObject;
  struct Connection {
    QString element, type, tag;
  };
  QList<Connection> connections;
  bool isLocalFit = false;
  LocalFitSettings localFit;
  QString localFitShortNames;
  //bool validTag;
  while (!xml.atEnd()) {
    const QString n = xml.name().toString();
    if (xml.isStartElement()) {
      if (n == BasicPlugin::staticTypeTag) {
        QXmlStreamAttributes attrs = xml.attributes();
        pluginName = attrs.value("type").toString();
        if (attrs.value("descriptiveNameIsManual").toString() == "true") {
          descriptiveName = attrs.value("descriptiveName").toString();
        }
        slaveShortNames = attrs.value(slaveShortNamesAttribute).toString();
        Object::processShortNameIndexAttributes(attrs);
        isLocalFit = attrs.hasAttribute("localfitxmin") && DataObject::localFitPluginList().contains(pluginName);
        if (isLocalFit) {
          localFit.xMin = attrs.value("localfitxmin").toDouble();
          localFit.xMax = attrs.value("localfitxmax").toDouble();
          localFit.evenlySpaced = attrs.value("localfitevenlyspaced") != QLatin1String("false");
          localFit.extension = attrs.value("localfitextension").toDouble();
          localFitShortNames = attrs.value("localfitshortnames").toString();
          localFit.samples = attrs.value("localfitsamples").toInt();
        }

        configWidget.reset(DataObject::pluginWidget(pluginName));
        if (configWidget) {
          if (!configWidget->configurePropertiesFromXml(store, attrs) ) {
            Debug::self()->log(QObject::tr("Error: unable to create data object from plugin"), Debug::Warning);
            return 0;
          } else {
            if (xml.isEndElement() && n == BasicPlugin::staticTypeTag) {
              break;
            }
          }
        } else {
          Debug::self()->log(QObject::tr("Error: unable to find plugin for data object"), Debug::Warning);
          return 0;
        }

        while (!xml.atEnd() && !(xml.isEndElement() && xml.name() == BasicPlugin::staticTypeTag)) {
          xml.readNext();
          if (xml.isStartElement()) {
            attrs = xml.attributes();
            connections.append({xml.name().toString(), attrs.value("type").toString(), attrs.value("tag").toString()});
          }
        }
      } else {
        return 0;
      }
    }
    if (xml.isEndElement()) {
      if (n == BasicPlugin::staticTypeTag) {
        break;
      } else {
        Debug::self()->log(QObject::tr("Error creating Plugin Object from Kst file."), Debug::Warning);
        return 0;
      }
    }
    xml.readNext();
  }

  if (xml.hasError()) {
    return 0;
  }

  // The inputs, before the plugin is made: one without them cannot even tell its name.
  QHash<int, ObjectPtr> inputs;
  for (int i = 0; i < connections.size(); ++i) {
    const Connection &c = connections[i];
    ObjectPtr input;
    if (c.element == "inputvector") {
      input = kst_cast<Object>(kst_cast<Vector>(store->retrieveObject(c.tag)));
    } else if (c.element == "inputscalar") {
      input = kst_cast<Object>(kst_cast<Scalar>(store->retrieveObject(c.tag)));
    } else if (c.element == "inputstring") {
      input = kst_cast<Object>(kst_cast<String>(store->retrieveObject(c.tag)));
    } else {
      continue;
    }
    if (!input) {
      Debug::self()->log(QObject::tr("Error creating %1 from Kst file.  Could not find %2.").arg(pluginName, c.tag),
                         Debug::Warning);
      return 0;
    }
    inputs[i] = input;
  }

  dataObject = kst_cast<BasicPlugin>(DataObject::createPlugin(pluginName, store, configWidget.get(), false));
  if (!dataObject) {
    return 0;
  }
  for (int i = 0; i < connections.size(); ++i) {
    const Connection &c = connections[i];
    if (c.element == "inputvector") {
      dataObject->setInputVector(c.type, kst_cast<Vector>(inputs[i]));
    } else if (c.element == "inputscalar") {
      dataObject->setInputScalar(c.type, kst_cast<Scalar>(inputs[i]));
    } else if (c.element == "inputstring") {
      dataObject->setInputString(c.type, kst_cast<String>(inputs[i]));
    } else if (c.element == "outputvector") {
      dataObject->setOutputVector(c.type, c.tag);
    } else if (c.element == "outputscalar") {
      const QString renamed = dataObject->renamedOutputScalar(c.type);
      dataObject->setOutputScalar(renamed, renamed != c.type && c.tag == c.type ? renamed : c.tag);
    } else if (c.element == "outputstring") {
      dataObject->setOutputString(c.type, c.tag);
    }
  }

  if (isLocalFit) {
    dataObject->setLocalFit(localFit);
    dataObject->claimLocalFitShortNames(localFitShortNames);
  }

  PrimitiveList scalars;
  for (ScalarPtr s : dataObject->outputScalars()) {
    scalars.append(PrimitivePtr(s.data()));
  }
  claimSlaveShortNames(slaveShortNames, scalars);

  dataObject->setDescriptiveName(descriptiveName);

  dataObject->writeLock();
  dataObject->registerChange();
  dataObject->unlock();

  return dataObject;
}

}

// vim: ts=2 sw=2 et
