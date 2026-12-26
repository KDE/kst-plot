/***************************************************************************
 *                                                                         *
 *   copyright : (C) 2007 The University of Toronto                        *
 *                   netterfield@astro.utoronto.ca                         *
 *   copyright : (C) 2004 University of British Columbia                  *
 *                   dscott@phas.ubc.ca                                    *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "eventmonitorentry.h"

#include <QXmlStreamWriter>

#include "objectstore.h"

namespace Kst {

const QString EventMonitorEntry::staticTypeString = "Event Monitor";
const QString EventMonitorEntry::staticTypeTag = "eventmonitor";

EventMonitorEntry::EventMonitorEntry(ObjectStore *store) : DataObject(store) {
  _typeString = staticTypeString;
  _type = "Event";
  _initializeShortName();

  // The outputs hold one sample that says "no match".
  for (const char *name : {"X", "Y"}) {
    VectorPtr v = store->createObject<Vector>();
    v->resize(1);
    v->raw_V_ptr()[0] = 0.0;
    v->setProvider(this);
    _outputVectors.insert(name, v);
  }
}


EventMonitorEntry::~EventMonitorEntry() {
}


void EventMonitorEntry::_initializeShortName() {
  _shortName = 'A'+QString::number(_eventmonitornum);
  if (_eventmonitornum>max_eventmonitornum)
    max_eventmonitornum = _eventmonitornum;
  _eventmonitornum++;
}


void EventMonitorEntry::save(QXmlStreamWriter &xml) {
  xml.writeStartElement(staticTypeTag);
  xml.writeAttribute("equation", _event);
  xml.writeAttribute("description", _description);
  xml.writeAttribute("logdebug", QVariant(_logDebug).toString());
  xml.writeAttribute("loglevel", QString::number(int(_level)));
  saveNameInfo(xml, VECTORNUM|SCALARNUM|EVENTMONITORNUM);
  xml.writeEndElement();
}


void EventMonitorEntry::warnRemoved() {
  if (!_warned) {
    _warned = true;
    Debug::self()->log(tr("Event monitor %1 (%2) does nothing: Kst no longer has event monitors. Use a script instead.")
                         .arg(Name(), _event), Debug::Warning);
  }
}


void EventMonitorEntry::showEditDialog() {
  // There is no dialog: say why.
  _warned = false;
  warnRemoved();
}


QString EventMonitorEntry::propertyString() const {
  return tr("Event monitor (does nothing): %1").arg(_event);
}


DataObjectPtr EventMonitorEntry::makeDuplicate() const {
  EventMonitorEntryPtr eventMonitor = store()->createObject<EventMonitorEntry>();

  eventMonitor->setEvent(_event);
  eventMonitor->setDescription(_description);
  eventMonitor->setLevel(_level);
  eventMonitor->setLogDebug(_logDebug);
  if (descriptiveNameIsManual()) {
    eventMonitor->setDescriptiveName(descriptiveName());
  }

  eventMonitor->writeLock();
  eventMonitor->registerChange();
  eventMonitor->unlock();

  return DataObjectPtr(eventMonitor);
}


QString EventMonitorEntry::_automaticDescriptiveName() const {
  return tr("event");
}


QString EventMonitorEntry::descriptionTip() const {
  return tr("Event: %1").arg(Name());
}

}

// vim: ts=2 sw=2 et
