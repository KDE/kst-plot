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

#ifndef EVENTMONITORENTRY_H
#define EVENTMONITORENTRY_H

#include "dataobject.h"
#include "debug.h"

namespace Kst {

/** Event monitors were removed after Kst 3.3.  This is what is left of them:
 *  an object that keeps its settings but watches nothing, so that sessions
 *  which have one still open (with whatever uses its output vectors), and
 *  so that scripts for protocol 1.0 still run.  Nothing in Kst's windows
 *  makes one. */
class KSTMATH_EXPORT EventMonitorEntry : public DataObject {
  Q_OBJECT
  public:
    static const QString staticTypeString;
    QString typeString() const override { return staticTypeString; }
    static const QString staticTypeTag;

    void save(QXmlStreamWriter &s) override;
    QString propertyString() const override;
    void showNewDialog() override {}
    void showEditDialog() override;

    const QString& kstEvent() const { return _event; }
    const QString& description() const { return _description; }
    Debug::LogLevel level() const { return _level; }
    bool logDebug() const { return _logDebug; }

    void setEvent(const QString& event) { _event = event; }
    void setDescription(const QString& description) { _description = description; }
    void setLevel(Debug::LogLevel level) { _level = level; }
    void setLogDebug(bool logDebug) { _logDebug = logDebug; }

    /** Logs, once for each object, that it does nothing. */
    void warnRemoved();

    DataObjectPtr makeDuplicate() const override;
    QString descriptionTip() const override;
    void internalUpdate() override {}

  protected:
    EventMonitorEntry(ObjectStore *store);
    ~EventMonitorEntry() override;

    friend class ObjectStore;

    QString _automaticDescriptiveName() const override;
    void _initializeShortName() override;

  private:
    QString _event;
    QString _description;
    Debug::LogLevel _level = Debug::Warning;
    bool _logDebug = true;
    bool _warned = false;
};

typedef SharedPtr<EventMonitorEntry> EventMonitorEntryPtr;

}

#endif
// vim: ts=2 sw=2 et
