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

#include "basicplugin.h"

#include <stdlib.h>

#include <cmath>
#include <vector>

#include <QXmlStreamWriter>

#ifndef Q_OS_WIN32
#include <unistd.h>
#endif



#include "math_kst.h"
#include "debug.h"
#include "dialoglauncher.h"
#include "datacollection.h"
#include "objectstore.h"
#include "dataobjectplugin.h"

namespace Kst {

const QString BasicPlugin::staticTypeString = "Plugin";
const QString BasicPlugin::staticTypeTag = "plugin";
const QString BasicPlugin::localFitX = "Fit X";
const QString BasicPlugin::localResidualsX = "Residuals X";

static const QString XInput = "X Vector";
static const QString YInput = "Y Vector";

bool LocalFitSettings::isValid() const {
  return std::isfinite(xMin) && std::isfinite(xMax) && xMin < xMax && std::isfinite(xMax - xMin)
      && std::isfinite(extension) && extension >= 0.0 && samples >= MinSamples && samples <= MaxSamples;
}


// The points in the range are copied to vectors that stand in for the plugin's inputs while its
// algorithm runs.  They live in a store of their own, so that the session never sees them.
struct BasicPlugin::LocalFit {
  LocalFitSettings settings;
  ObjectStore store;
  QHash<QString, VectorPtr> points;   // by input name

  explicit LocalFit(const QStringList &inputs) {
    NameIndexSnapshot keepNames;
    NamedObject::UnclaimedScope unclaimed;
    for (const QString &input : inputs) {
      points[input] = store.createObject<Vector>();
    }
  }
};

BasicPlugin::BasicPlugin(ObjectStore *store)
: DataObject(store) {
  _typeString = "Plugin";
  _type = "Plugin";

  _initializeShortName();
}


BasicPlugin::~BasicPlugin() {
}

void BasicPlugin::_initializeShortName() {
  _shortName = 'U'+QString::number(_pluginnum);
  if (_pluginnum>max_pluginnum)
    max_pluginnum = _pluginnum;
  _pluginnum++;

}


void BasicPlugin::setPluginName(const QString &pluginName) {
  _pluginName = pluginName;
}


DataObjectPtr BasicPlugin::makeDuplicate() const {
  // FIXME: implement this
  return 0L;
}

void BasicPlugin::showNewDialog() {
  DialogLauncher::self()->showBasicPluginDialog(_pluginName);
}


void BasicPlugin::showEditDialog() {
  DialogLauncher::self()->showBasicPluginDialog(_pluginName, this);
}


VectorPtr BasicPlugin::inputVector(const QString& vector) const {
  VectorMap::ConstIterator i = _inputVectors.constFind(vector);
  if (i != _inputVectors.constEnd())
    return *i;
  else
    return 0;
}


ScalarPtr BasicPlugin::inputScalar(const QString& scalar) const {
  ScalarMap::ConstIterator i = _inputScalars.constFind(scalar);
  if (i != _inputScalars.constEnd())
    return *i;
  else
    return 0;
}


StringPtr BasicPlugin::inputString(const QString& string) const {
  StringMap::ConstIterator i = _inputStrings.constFind(string);
  if (i != _inputStrings.constEnd())
    return *i;
  else
    return 0;
}


void BasicPlugin::setOutputVector(const QString &type, const QString &name) {
  QString txt = !name.isEmpty() ? name : type;
  Q_ASSERT(store());
  VectorPtr v = store()->createObject<Vector>();
  v->setProvider(this);
  v->setSlaveName(txt);
  _outputVectors.insert(type, v);
}


void BasicPlugin::setOutputScalar(const QString &type, const QString &name) {
  QString txt = !name.isEmpty() ? name : type;
  Q_ASSERT(store());
  ScalarPtr s = store()->createObject<Scalar>();
  s->setProvider(this);
  s->setSlaveName(txt);
  _outputScalars.insert(type, s);
}


void BasicPlugin::setOutputString(const QString &type, const QString &name) {
  QString txt = !name.isEmpty() ? name : type;
  Q_ASSERT(store());
  StringPtr s = store()->createObject<String>();
  s->setProvider(this);
  s->setSlaveName(txt);
  s->setOrphan(false);
  _outputStrings.insert(type, s);
}


void BasicPlugin::internalUpdate() {

  //Make sure we have all the necessary inputs
  if (!inputsExist())
    return;

  writeLockInputsAndOutputs();

  //Call the plugins algorithm to operate on the inputs
  //and produce the outputs.  errorMessage() is that of the last run.
  _errorString.clear();
  if ( !runAlgorithm() ) {
    // Logged when it starts or changes, not on every update.
    const QString reason = _errorString.simplified();
    const QString failure = reason.isEmpty()
        ? tr("%1: the %2 algorithm failed.").arg(Name(), propertyString())
        : tr("%1: the %2 algorithm failed: %3").arg(Name(), propertyString(), reason);
    if (failure != _loggedFailure && !waitingForData()) {
      // Data that leave the range of a local fit are nothing unusual.
      Debug::self()->log(failure, isLocalFit() ? Debug::Notice : Debug::Error);
      _loggedFailure = failure;
    }
    if (isLocalFit()) {
      // The old results are not those of the data in the range now.
      blankLocalFit();
      updateOutput();
    }
    unlockInputsAndOutputs();
    return;
  }
  if (!_loggedFailure.isEmpty()) {
    Debug::self()->log(tr("%1 works again.").arg(Name()), Debug::Notice);
    _loggedFailure.clear();
  }

  // Register that the outputs have been recalculated.
  updateOutput();

  createScalars();

  unlockInputsAndOutputs();

  return;
}


// A vector is one NaN until its data are read: opening a session updates everything once before that.
bool BasicPlugin::waitingForData() const {
  for (const VectorPtr &v : _inputVectors) {
    if (v && v->length() == 1 && std::isnan(v->value(0))) {
      return true;
    }
  }
  return false;
}


bool BasicPlugin::runAlgorithm() {
  return isLocalFit() ? runLocalFit() : algorithm();
}


bool BasicPlugin::evaluateFit(const double *, int, double *, double *, double *) const {
  return false;
}


LocalFitSettings BasicPlugin::localFit() const {
  return _localFit ? _localFit->settings : LocalFitSettings();
}


void BasicPlugin::setLocalFit(const LocalFitSettings &settings) {
  if (!_localFit) {
    _localFit.reset(new LocalFit(inputVectorList()));
  }
  _localFit->settings = settings;
  // A session file names them itself.
  for (const QString &output : {localFitX, localResidualsX}) {
    if (!_outputVectors.contains(output)) {
      setOutputVector(output, QString());
    }
  }
}


PrimitiveList BasicPlugin::localFitPrimitives() const {
  PrimitiveList primitives;
  for (const QString &output : {localFitX, localResidualsX}) {
    VectorPtr v = _outputVectors.value(output);
    primitives.append(PrimitivePtr(v.data()));
    const ScalarMap statistics = v->scalars();
    QStringList keys = statistics.keys();
    keys.sort();
    for (const QString &key : std::as_const(keys)) {
      primitives.append(PrimitivePtr(statistics.value(key).data()));
    }
  }
  return primitives;
}


void BasicPlugin::claimLocalFitShortNames(const QString &saved) {
  const QStringList names = saved.split(',', Qt::SkipEmptyParts);
  const PrimitiveList primitives = localFitPrimitives();
  if (names.size() != primitives.size()) {
    return;
  }
  for (int i = 0; i < names.size(); ++i) {
    if (shortNameType(names[i]) == shortNameType(PrimitivePtr(primitives[i])->shortName())) {
      PrimitivePtr(primitives[i])->claimShortName(names[i]);
    }
  }
}


static void copyTo(VectorPtr v, const std::vector<double> &values) {
  v->resize(int(values.size()), false);
  std::copy(values.begin(), values.end(), v->raw_V_ptr());
}


bool BasicPlugin::runLocalFit() {
  const LocalFitSettings &s = _localFit->settings;
  const QStringList inputs = inputVectorList();
  VectorPtr xIn = inputVector(XInput);
  VectorPtr yIn = inputVector(YInput);
  VectorPtr fitX = outputVector(localFitX);
  VectorPtr residualsX = outputVector(localResidualsX);
  VectorPtr fit = outputVector("Fit");
  if (!s.isValid() || !xIn || !yIn || !fitX || !residualsX || !fit) {
    _errorString = tr("The fit range is not valid.");
    return false;
  }

  // The points are the samples of Y; the other inputs are interpolated to them.
  const int n = yIn->length();
  std::vector<VectorPtr> from;
  for (const QString &input : inputs) {
    from.push_back(_inputVectors.value(input));
  }
  std::vector<std::vector<double> > points(from.size());
  std::vector<double> point(from.size());
  for (int i = 0; i < n; ++i) {
    const double x = xIn->interpolate(i, n);
    if (!(x >= s.xMin && x <= s.xMax)) {
      continue;
    }
    bool good = true;
    for (size_t j = 0; j < from.size() && good; ++j) {
      point[j] = from[j]->interpolate(i, n);
      good = std::isfinite(point[j]);
    }
    if (good) {
      for (size_t j = 0; j < from.size(); ++j) {
        points[j].push_back(point[j]);
      }
    }
  }
  const std::vector<double> xs = points[inputs.indexOf(XInput)];
  if (xs.size() < 2) {
    _errorString = tr("There are not enough points in the fit range.");
    return false;
  }

  // The algorithm sees only those points...
  for (size_t j = 0; j < from.size(); ++j) {
    VectorPtr v = _localFit->points.value(inputs[int(j)]);
    copyTo(v, points[j]);
    v->setLabelInfo(from[j]->labelInfo());
    v->writeLock();
    v->internalUpdate();
    v->unlock();
    _inputVectors[inputs[int(j)]] = v;
  }
  const bool ok = algorithm();
  for (size_t j = 0; j < from.size(); ++j) {
    _inputVectors[inputs[int(j)]] = from[j];
  }
  if (!ok) {
    if (_errorString.isEmpty()) {
      _errorString = tr("There may not be enough points in the fit range.");
    }
    return false;
  }

  // ...and its outputs are at their X values.
  copyTo(residualsX, xs);
  residualsX->setLabelInfo(xIn->labelInfo());
  fitX->setLabelInfo(xIn->labelInfo());
  if (!s.evenlySpaced) {
    copyTo(fitX, xs);
    return true;
  }

  const double extra = (s.xMax - s.xMin) * s.extension / 100.0;
  const double first = s.xMin - extra;
  const double step = (s.xMax - s.xMin + 2.0 * extra) / (s.samples - 1);
  std::vector<double> grid(s.samples);
  for (int i = 0; i < s.samples; ++i) {
    grid[i] = first + i * step;
  }
  copyTo(fitX, grid);
  fit->resize(s.samples);
  VectorPtr lo = outputVector("Lo Vector");
  VectorPtr hi = outputVector("Hi Vector");
  if (lo && hi) {
    lo->resize(s.samples);
    hi->resize(s.samples);
  }
  return evaluateFit(fitX->raw_V_ptr(), s.samples, fit->raw_V_ptr(),
                     lo && hi ? lo->raw_V_ptr() : nullptr, lo && hi ? hi->raw_V_ptr() : nullptr);
}


void BasicPlugin::blankLocalFit() {
  for (VectorPtr v : std::as_const(_outputVectors)) {
    std::fill(v->raw_V_ptr(), v->raw_V_ptr() + v->length(), NOPOINT);
  }
  for (ScalarPtr s : std::as_const(_outputScalars)) {
    s->setValue(NOPOINT);
  }
}


// If a plugin provides a Parameters Vector, then scalars will be created, as well as a label.
void BasicPlugin::createScalars() {
  // Assumes that this is called with a write lock in place on this object
  Q_ASSERT(myLockStatus() == KstRWLock::WRITELOCKED);

  if (hasParameterVector()) {
    VectorPtr vectorParam = _outputVectors["Parameters Vector"];
    if (vectorParam) {
      QString paramName;
      int i = 0;
      int length = vectorParam->length();

      Q_ASSERT(store());
      for (paramName = parameterName(i);
          !paramName.isEmpty() && i < length;
           paramName = parameterName(++i)) {
        double scalarValue = vectorParam->value(i);
        if (!_outputScalars.contains(paramName)) {
          ScalarPtr s = store()->createObject<Scalar>();
          s->setProvider(this);
          s->setSlaveName(paramName);
          s->setValue(scalarValue);
          s->writeLock();
          _outputScalars.insert(paramName, s);
        } else {
          _outputScalars[paramName]->setValue(scalarValue);
        }
      }
    }
  }
}


QString BasicPlugin::parameterName(int /*index*/) const {
    return QString();
}


QStringList BasicPlugin::parameterNames() const {
  QStringList names;
  if (hasParameterVector()) {
    VectorPtr vectorParam = _outputVectors.value("Parameters Vector");
    const int length = vectorParam ? vectorParam->length() : 0;
    for (int i = 0; i < length; ++i) {
      const QString name = parameterName(i);
      if (name.isEmpty()) {
        break;
      }
      names << name;
    }
  }
  return names;
}


QString BasicPlugin::label(int precision) const {
  Q_UNUSED(precision)
  QString label;
  QString paramName;

  VectorPtr yVector = outputVectors().value(outputVectorList().first());

  label = yVector->labelInfo().name;

  if (hasParameterVector()) {
    VectorPtr vectorParam = _outputVectors["Parameters Vector"];
    int length = vectorParam->length();
    int i=0;
    for (paramName = parameterName(i);
         !paramName.isEmpty() && i < length;
         paramName = parameterName(++i)) {
        if (_outputScalars.contains(paramName)) {
          label += QString("\n%1: [%2]").arg(paramName).arg(_outputScalars[paramName]->Name());
        }
    }
  }

  return label;
}


template<class T, class V>
static void writeVectors(T& vectors, const QString& element, QXmlStreamWriter& stream, QString (V::* name)() const) {
  for (QStringList::iterator it = vectors.ordered.begin(); it != vectors.ordered.end(); ++it) {
    typename T::iterator i = vectors.find(*it);
    stream.writeStartElement(element);
    stream.writeAttribute("type", i.key());
    stream.writeAttribute("tag", (i.value()->*name)());
    stream.writeEndElement();
  }
}


void BasicPlugin::save(QXmlStreamWriter &stream) {
  stream.writeStartElement(staticTypeTag);
  stream.writeAttribute("type", _pluginName);
  saveNameInfo(stream, VECTORNUM|PLUGINNUM|SCALARNUM);
  // The scalars of a fit's parameters are made when it first runs, not with
  // the plugin: their numbers do not follow from the first.
  PrimitiveList scalars;
  for (ScalarPtr s : std::as_const(_outputScalars)) {
    scalars.append(PrimitivePtr(s.data()));
  }
  saveSlaveShortNames(stream, scalars);
  if (_localFit) {
    const LocalFitSettings &s = _localFit->settings;
    stream.writeAttribute("localfitxmin", QString::number(s.xMin, 'g', 17));
    stream.writeAttribute("localfitxmax", QString::number(s.xMax, 'g', 17));
    stream.writeAttribute("localfitevenlyspaced", s.evenlySpaced ? "true" : "false");
    stream.writeAttribute("localfitextension", QString::number(s.extension, 'g', 17));
    stream.writeAttribute("localfitsamples", QString::number(s.samples));
    // They were made after the plugin's own outputs, and other scalars can have the numbers between.
    QStringList names;
    for (PrimitivePtr primitive : localFitPrimitives()) {
      names << primitive->shortName();
    }
    stream.writeAttribute("localfitshortnames", names.join(','));
  }
  saveProperties(stream);
  writeVectors(_inputVectors, "inputvector", stream, &NamedObject::Name);
  writeVectors(_inputScalars, "inputscalar", stream, &NamedObject::Name);
  writeVectors(_inputStrings, "inputstring", stream, &NamedObject::Name);
  writeVectors(_outputVectors, "outputvector", stream, &Primitive::slaveName);
  writeVectors(_outputScalars, "outputscalar", stream, &Primitive::slaveName);
  writeVectors(_outputStrings, "outputstring", stream, &Primitive::slaveName);

  stream.writeEndElement();
}


void BasicPlugin::saveProperties(QXmlStreamWriter &s) {
  Q_UNUSED(s);
}


//TODO Could use some templates perhaps...
bool BasicPlugin::inputsExist() const {
  //First, check the inputVectors...
  QStringList iv = inputVectorList();
  QStringList::ConstIterator ivI = iv.constBegin();
  for (; ivI != iv.constEnd(); ++ivI) {
    if (!inputVector(*ivI))
      return false;
  }

  //Now, check the inputScalars...
  QStringList is = inputScalarList();
  QStringList::ConstIterator isI = is.constBegin();
  for (; isI != is.constEnd(); ++isI) {
    if (!inputScalar(*isI))
      return false;
  }

  //Finally, check the inputStrings...
  QStringList istr = inputStringList();
  QStringList::ConstIterator istrI = istr.constBegin();
  for (; istrI != istr.constEnd(); ++istrI) {
    if (!inputString(*istrI))
      return false;
  }
  return true;
}


// Register that the outputs have been recalculated.
void BasicPlugin::updateOutput() const {
  //output vectors...
  //FIXME: _outputVectors should be used, not this string list!
  QStringList ov = outputVectorList();
  if (_localFit) {
    ov << localFitX << localResidualsX;
  }
  QStringList::ConstIterator ovI = ov.constBegin();
  for (; ovI != ov.constEnd(); ++ovI) {
    if (VectorPtr o = outputVector(*ovI)) {
      Q_ASSERT(o->myLockStatus() == KstRWLock::WRITELOCKED);
      //vectorRealloced(o, o->value(), o->length()); // why here?
      o->setNewAndShift(o->length(), o->numShift());
    }
  }
}

QString BasicPlugin::descriptionTip() const {
  if (_localFit) {
    return tr("Local fit: %1\nX from %2 to %3").arg(Name())
        .arg(_localFit->settings.xMin).arg(_localFit->settings.xMax);
  }
  return tr("Plugin: %1").arg(Name());
}

}
// vim: ts=2 sw=2 et
