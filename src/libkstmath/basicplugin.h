/***************************************************************************
 *                                                                         *
 *   copyright : (C) 2006 The University of Toronto                        *
 *                   netterfield@astro.utoronto.ca                         *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#ifndef BASICPLUGIN_H
#define BASICPLUGIN_H

#include <memory>

#include "dataobject.h"
#include "kstmath_export.h"

namespace Kst {

class ObjectStore;

// A local fit uses only the points of a curve with xMin <= x <= xMax, and has X vectors of its own
// for its outputs.
struct KSTMATH_EXPORT LocalFitSettings {
  double xMin = 0.0;
  double xMax = 1.0;
  // Where the fitted curve is calculated: at samples evenly spaced points, from extension percent
  // of the range before xMin to as much after xMax; or at the X values of the fitted points.
  bool evenlySpaced = true;
  double extension = 5.0;
  int samples = 500;

  static constexpr int MinSamples = 2;
  static constexpr int MaxSamples = 10000000;

  bool operator==(const LocalFitSettings &o) const {
    return xMin == o.xMin && xMax == o.xMax && evenlySpaced == o.evenlySpaced
        && extension == o.extension && samples == o.samples;
  }
  bool isValid() const;
};

class KSTMATH_EXPORT BasicPlugin : public DataObject {
  Q_OBJECT

  public:
    static const QString staticTypeString;
    QString typeString() const { return staticTypeString; }
    static const QString staticTypeTag;

    //The implementation of the algorithm the plugin provides.
    //Operates on the inputVectors, inputScalars, and inputStrings
    //to produce the outputVectors, outputScalars, and outputStrings.
    virtual bool algorithm() = 0;

    //String lists of the names of the expected inputs.
    virtual QStringList inputVectorList() const = 0;
    virtual QStringList inputScalarList() const = 0;
    virtual QStringList inputStringList() const = 0;
    //String lists of the names of the expected outputs.
    virtual QStringList outputVectorList() const = 0;
    virtual QStringList outputScalarList() const = 0;
    virtual QStringList outputStringList() const = 0;

    //Pure virtual methods inherited from DataObject
    //This _must_ equal the 'Name' entry in the .desktop file of
    //the plugin
    QString propertyString() const { return name(); } //no longer virtual

    //Provide an impl...
    virtual DataObjectPtr makeDuplicate() const;

    virtual QString descriptionTip() const;

    // Validator of plugin data.  Expensive, only use to verify successful creation.
    virtual bool isValid() { return (inputsExist() && runAlgorithm()); }
    QString errorMessage() { return _errorString; }

  public slots:
    //Pure virtual slots from DataObject
    //Each plugin can provide an implementation or use the default
    virtual void showNewDialog();
    virtual void showEditDialog();

  public:
    virtual void change(DataObjectConfigWidget *configWidget) = 0;

    //Returns the respective input object for name
    VectorPtr inputVector(const QString& name) const;
    ScalarPtr inputScalar(const QString& name) const;
    StringPtr inputString(const QString& name) const;

    void setOutputVector(const QString &type, const QString &name);
    void setOutputScalar(const QString &type, const QString &name);
    void setOutputString(const QString &type, const QString &name);

    // for setting non primitive properties
    virtual void setProperty(const QString &key, const QString &val) {Q_UNUSED(key) Q_UNUSED(val);}

    void setPluginName(const QString &pluginName);
    QString pluginName() { return _pluginName; }

    //Regular virtual methods from DataObject
    virtual void save(QXmlStreamWriter &s);
    virtual void saveProperties(QXmlStreamWriter &s);

    void createScalars();
    QString label(int precision) const;
    // Names of the fitted parameters, in the order of the "Parameters Vector"
    // output (empty for plugins without one, or before the first update).
    QStringList parameterNames() const;

    virtual void internalUpdate();
    virtual bool hasParameterVector() const { return _outputVectors.contains("Parameters Vector");}
    virtual QString parameterVectorToString() const { return label(9);}
    // The current name of an output scalar that older sessions saved under another name
    // (a misspelt fit parameter, say). Session loading uses it; the default keeps the name.
    virtual QString renamedOutputScalar(const QString &savedName) const { return savedName; }

    // Local fits: only for plugins whose interface says supportsLocalFit().  Making one adds its X
    // outputs; it cannot be undone.  Hold the write lock, and call registerChange() afterwards.
    void setLocalFit(const LocalFitSettings &settings);
    // The short names of what setLocalFit() made, from a session file.
    void claimLocalFitShortNames(const QString &saved);
    bool isLocalFit() const { return bool(_localFit); }
    LocalFitSettings localFit() const;

    // The extra output vectors of a local fit: the X values of the fitted curve ("Fit" and any
    // limits), and those of the residuals, which are always at the fitted points.
    static const QString localFitX;
    static const QString localResidualsX;

  protected:
    BasicPlugin(ObjectStore *store);
    virtual ~BasicPlugin();

    // The fitted function at n values of x, with the parameters algorithm() has just found.  It is
    // called right after algorithm().  lo and hi are null for fits without such outputs.
    virtual bool evaluateFit(const double *x, int n, double *fit, double *lo, double *hi) const;

    //Pure virtual methods inherited from DataObject
    //We do this one ourselves for benefit of all plugins...

    virtual QString parameterName(int index) const;
    QString _errorString;
    virtual void _initializeShortName();
  private:
    bool inputsExist() const;
    void updateOutput() const;
    bool runAlgorithm();
    bool waitingForData() const;
    PrimitiveList localFitPrimitives() const;
    bool runLocalFit();
    void blankLocalFit();

    struct LocalFit;
    std::unique_ptr<LocalFit> _localFit;

    QString _pluginName;
    // The failure last logged; a failure that repeats on every update is
    // logged once (devel-docs/messages_plan.md, §3).
    QString _loggedFailure;
};

typedef SharedPtr<BasicPlugin> BasicPluginPtr;
typedef ObjectList<BasicPlugin> BasicPluginList;

}

#endif

// vim: ts=2 sw=2 et
