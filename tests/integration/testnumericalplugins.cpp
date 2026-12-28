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

// The results of data-object plugins, loaded as kst loads them, against values worked out here.

#include <QtTest>
#include <QTemporaryDir>

#include <cmath>
#include <limits>

#include "basicplugin.h"
#include "dataobject.h"
#include "editablevector.h"
#include "objectstore.h"
#include "testsettings.h"

using namespace Kst;

typedef QVector<double> Values;
Q_DECLARE_METATYPE(Values)

namespace {

const double NaN = std::numeric_limits<double>::quiet_NaN();
const double Inf = std::numeric_limits<double>::infinity();

ObjectStore _store;

VectorPtr makeVector(const Values &values) {
  EditableVectorPtr v = _store.createObject<EditableVector>();
  v->writeLock();
  v->resize(values.size());
  for (int i = 0; i < values.size(); ++i) {
    v->setValue(i, values[i]);
  }
  v->registerChange();
  v->internalUpdate();
  v->unlock();
  return v;
}

ScalarPtr makeScalar(double v) {
  ScalarPtr s = _store.createObject<Scalar>();
  s->setValue(v);
  return s;
}

Values valuesOf(VectorPtr v) {
  Values r;
  for (int i = 0; i < v->length(); ++i) {
    r << v->value()[i];
  }
  return r;
}

BasicPluginPtr makePlugin(const QString &name) {
  if (!DataObject::pluginList().contains(name)) {
    return BasicPluginPtr();   // built without GSL
  }
  DataObjectConfigWidget *widget = DataObject::pluginWidget(name);
  BasicPluginPtr p = kst_cast<BasicPlugin>(DataObject::createPlugin(name, &_store, widget, true));
  delete widget;
  return p;
}

void update(BasicPluginPtr p) {
  p->writeLock();
  p->registerChange();
  p->internalUpdate();
  p->unlock();
}

// Repeatable values between -1 and 1, without symmetry.
Values noise(int n, quint32 seed) {
  QRandomGenerator g(seed);
  Values r;
  for (int i = 0; i < n; ++i) {
    r << 2.0 * g.generateDouble() - 1.0;
  }
  return r;
}

double at(const Values &v, int i) { return i >= 0 && i < v.size() ? v[i] : 0.0; }

// The convolution of data with response, whose sample size/2 is time zero.
Values convolved(const Values &data, const Values &response) {
  Values r(data.size(), 0.0);
  for (int n = 0; n < data.size(); ++n) {
    for (int j = 0; j < response.size(); ++j) {
      r[n] += response[j] * at(data, n - (j - int(response.size()) / 2));
    }
  }
  return r;
}

// sum of a(i) b(i + lag), for lags from -n/2
Values correlated(const Values &a, const Values &b) {
  const int n = a.size();
  Values r(n, 0.0);
  for (int k = 0; k < n; ++k) {
    for (int i = 0; i < n; ++i) {
      r[k] += a[i] * at(b, i + k - n / 2);
    }
  }
  return r;
}

void compare(const Values &actual, const Values &expected, double tolerance = 1e-9) {
  QCOMPARE(actual.size(), expected.size());
  for (int i = 0; i < actual.size(); ++i) {
    const bool same = std::isnan(expected[i]) ? std::isnan(actual[i])
                                              : std::fabs(actual[i] - expected[i]) <= tolerance;
    QVERIFY2(same, qPrintable(QString("sample %1: %2, expected %3").arg(i).arg(actual[i], 0, 'g', 12).arg(expected[i], 0, 'g', 12)));
  }
}

// Data for the nonlinear fits: functions and parameters as in the handbook.
Values fitX(const QString &name) {
  Values x;
  for (int i = 0; i < 200; ++i) {
    x << (name == "Exponential" ? i / 20.0 : i / 10.0 - 10.0);
  }
  return x;
}

double fitFunction(const QString &name, double x, const Values &p) {
  if (name == "Gaussian") {
    return p[0] * std::exp(-(x - p[2]) * (x - p[2]) / (2 * p[1] * p[1])) + p[3];
  }
  if (name == "Exponential") {
    return p[0] * std::exp((x - p[3]) / p[1]) + p[2];
  }
  return p[0] / (1 + (x - p[1]) * (x - p[1]) / (p[2] * p[2])) + p[3];
}

// The function plus noise, uniform between -amplitude and amplitude.
Values fitY(const QString &name, const Values &x, const Values &p, const Values &amplitude) {
  const Values n = noise(x.size(), 7);
  Values y;
  for (int i = 0; i < x.size(); ++i) {
    y << fitFunction(name, x[i], p) + amplitude[i] * n[i];
  }
  return y;
}

// The exponential's X_o is fixed.
int freeParameters(const QString &name) { return name == "Exponential" ? 3 : 4; }

}

#define REQUIRE_PLUGIN(p, name) \
  BasicPluginPtr p = makePlugin(name); \
  if (!p) QSKIP("plugin not built (no GSL)")

class TestNumericalPlugins : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void cleanupTestCase() { _store.clear(); }

  // ---- Interpolation: GSL aborts the program on an X' outside X, or an X that does not increase

  void interpolation_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("periodic");
    QTest::newRow("linear") << "Interpolation Linear Spline" << false;
    QTest::newRow("polynomial") << "Interpolation Polynomial Spline" << false;
    QTest::newRow("cubic") << "Interpolation Cubic Spline Spline" << false;
    QTest::newRow("akima") << "Interpolation Akima Spline" << false;
    QTest::newRow("cubic periodic") << "Interpolation Cubic Spline Periodic Spline" << true;
    QTest::newRow("akima periodic") << "Interpolation Akima Periodic Spline" << true;
  }

  void interpolation() {
    QFETCH(QString, name);
    QFETCH(bool, periodic);
    REQUIRE_PLUGIN(p, name);

    // One period, 8, of a wave, starting at 1.
    const Values x{1, 2, 3, 4, 5, 6, 7, 8, 9};
    const Values y{0, 1, 2, 1, 0, -1, -2, -1, 0};
    p->setInputVector("Vector X In", makeVector(x));
    p->setInputVector("Vector Y In", makeVector(y));
    VectorPtr out = p->outputVector("Y Interpolated");

    // In range, including both ends.
    p->setInputVector("Vector X' In", makeVector({1, 3, 6.5, 8, 9}));
    update(p);
    Values v = valuesOf(out);
    QCOMPARE(v.size(), 5);
    compare({v[0], v[1], v[3], v[4]}, {0, 2, -1, 0});
    QVERIFY(v[2] < -1 && v[2] > -2);
    const double inside = v[2];

    // Outside, and not numbers.
    p->setInputVector("Vector X' In", makeVector({0, 0.999, NaN, 6.5, Inf, 9.001, 11, -Inf, 14.5, -17.5}));
    update(p);
    QVERIFY(p->errorMessage().isEmpty());
    v = valuesOf(out);
    QCOMPARE(v.size(), 10);
    if (periodic) {
      const double before = v[1];
      const double after = v[5];
      QVERIFY(before < 0 && before > -0.01);
      QVERIFY(after > 0 && after < 0.01);
      compare(v, {-1, before, NaN, inside, NaN, after, 2, NaN, inside, inside});
    } else {
      compare(v, {NaN, NaN, NaN, inside, NaN, NaN, NaN, NaN, NaN, NaN});
    }
  }

  // Each method works with the fewest points that it needs.
  void interpolationFewestPoints_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<int>("fewest");
    QTest::newRow("linear") << "Interpolation Linear Spline" << 2;
    QTest::newRow("polynomial") << "Interpolation Polynomial Spline" << 3;
    QTest::newRow("cubic") << "Interpolation Cubic Spline Spline" << 3;
    QTest::newRow("akima") << "Interpolation Akima Spline" << 5;
    QTest::newRow("cubic periodic") << "Interpolation Cubic Spline Periodic Spline" << 3;   // GSL says 2, and aborts
    QTest::newRow("akima periodic") << "Interpolation Akima Periodic Spline" << 5;
  }

  void interpolationFewestPoints() {
    QFETCH(QString, name);
    QFETCH(int, fewest);
    REQUIRE_PLUGIN(p, name);
    const bool periodic = name.contains("Periodic");
    p->setInputVector("Vector X' In", makeVector({0, 0.5, 1}));
    for (int n = 1; n <= fewest; ++n) {
      Values x, y;
      for (int i = 0; i < n; ++i) {
        x << i;
        y << (periodic ? 3 : 3 + 2 * i);   // a line; periodic data must end as they begin
      }
      p->setInputVector("Vector X In", makeVector(x));
      p->setInputVector("Vector Y In", makeVector(y));
      update(p);
      QCOMPARE(p->errorMessage().isEmpty(), n == fewest);
    }
    compare(valuesOf(p->outputVector("Y Interpolated")), periodic ? Values{3, 3, 3} : Values{3, 4, 5});
  }

  void interpolationBadX_data() { interpolation_data(); }

  void interpolationBadX() {
    QFETCH(QString, name);
    REQUIRE_PLUGIN(p, name);
    p->setInputVector("Vector Y In", makeVector({0, 1, 2, 1, 0, 1, 0}));
    p->setInputVector("Vector X' In", makeVector({1.5, 2.5}));

    const QList<Values> bad{{0, 1, 3, 2, 4, 5, 6}, {0, 1, 1, 2, 3, 4, 5}, {6, 5, 4, 3, 2, 1, 0},
                            {NaN, 1, 2, 3, 4, 5, 6}, {-Inf, 1, 2, 3, 4, 5, 6}, {0, 1, 2, 3, 4, 5, Inf},
                            {NaN, NaN, NaN, NaN, NaN, NaN, NaN}, {1}};
    for (const Values &x : bad) {
      p->setInputVector("Vector X In", makeVector(x));
      update(p);
      QVERIFY(!p->errorMessage().isEmpty());
    }

    p->setInputVector("Vector X In", makeVector({0, 1, 2, 3, 4, 5, 6}));
    update(p);
    QVERIFY(p->errorMessage().isEmpty());
    QCOMPARE(p->outputVector("Y Interpolated")->length(), 2);
  }

  // ---- Correlation and convolution, against directly computed sums

  void correlation_data() {
    QTest::addColumn<int>("n");
    for (int n : {1, 2, 5, 31, 32, 33, 200}) {
      QTest::newRow(qPrintable(QString::number(n))) << n;
    }
  }

  void correlation() {
    QFETCH(int, n);
    REQUIRE_PLUGIN(p, "Auto Correlation");
    const Values a = noise(n, 1);
    const Values b = noise(n, 2);
    p->setInputVector("Vector In", makeVector(a));
    update(p);
    compare(valuesOf(p->outputVector("Auto-Correlated")), correlated(a, a));
    QCOMPARE(p->outputVector("Step Value")->value()[0], double(-(n / 2)));

    BasicPluginPtr c = makePlugin("Cross Correlation");
    QVERIFY(c);
    c->setInputVector("Vector One In", makeVector(a));
    c->setInputVector("Vector Two In", makeVector(b));
    update(c);
    compare(valuesOf(c->outputVector("C")), correlated(a, b));
  }

  void autoCorrelationOfFive() {
    REQUIRE_PLUGIN(p, "Auto Correlation");
    p->setInputVector("Vector In", makeVector({1, 2, 3, 4, 5}));
    update(p);
    compare(valuesOf(p->outputVector("Auto-Correlated")), {26, 40, 55, 40, 26});
  }

  void convolution_data() {
    QTest::addColumn<int>("response");
    QTest::addColumn<int>("data");
    // 60 + 4 fills the transform of 64 samples exactly
    for (int n : {60, 100}) {
      for (int m = 1; m <= 9; ++m) {
        QTest::newRow(qPrintable(QString("%1 in %2").arg(m).arg(n))) << m << n;
      }
    }
    QTest::newRow("same length") << 33 << 33;
  }

  void convolution() {
    QFETCH(int, response);
    QFETCH(int, data);
    REQUIRE_PLUGIN(p, "Convolve");
    const Values d = noise(data, 3);
    const Values r = noise(response, 4);
    p->setInputVector("Vector One In", makeVector(d));
    p->setInputVector("Vector Two In", makeVector(r));
    update(p);
    compare(valuesOf(p->outputVector("Vector Out")), convolved(d, r));
  }

  void deconvolution_data() {
    QTest::addColumn<Values>("response");
    QTest::newRow("1") << Values{2};
    QTest::newRow("2") << Values{0.3, 1};
    QTest::newRow("3") << Values{0.2, 1, 0.3};
    QTest::newRow("4") << Values{0.1, 0.2, 1, 0.3};
    QTest::newRow("5") << Values{0.1, 0.2, 1, 0.3, 0.15};
    QTest::newRow("6") << Values{0.1, 0.05, 0.2, 1, 0.3, 0.1};
    QTest::newRow("7") << Values{0.1, 0.05, 0.2, 1, 0.3, 0.1, 0.1};
  }

  // Deconvolving a convolution gives the data back.
  void deconvolution() {
    QFETCH(Values, response);
    REQUIRE_PLUGIN(p, "Deconvolve");
    Values d(100, 0.0);
    const Values middle = noise(60, 5);
    for (int i = 0; i < middle.size(); ++i) {
      d[20 + i] = middle[i];
    }
    p->setInputVector("Vector One In", makeVector(convolved(d, response)));
    p->setInputVector("Vector Two In", makeVector(response));
    update(p);
    compare(valuesOf(p->outputVector("Vector Out")), d);
  }

  // A response with no power at a frequency (here at Nyquist) says nothing about the data there.
  // The rest must still come out, not a vector of NaN.
  void deconvolutionWithZeroInResponse_data() {
    QTest::addColumn<Values>("response");
    QTest::newRow("1 2 1") << Values{1, 2, 1};
    QTest::newRow("0.1 0.2 0.1") << Values{0.1, 0.2, 0.1};
    QTest::newRow("1 1") << Values{1, 1};
  }

  void deconvolutionWithZeroInResponse() {
    QFETCH(Values, response);
    REQUIRE_PLUGIN(p, "Deconvolve");
    // No power at Nyquist in the data either: every pair of samples is equal.
    Values d(100, 0.0);
    const Values middle = noise(30, 6);
    for (int i = 0; i < middle.size(); ++i) {
      d[20 + 2 * i] = d[21 + 2 * i] = middle[i];
    }
    p->setInputVector("Vector One In", makeVector(convolved(d, response)));
    p->setInputVector("Vector Two In", makeVector(response));
    update(p);
    compare(valuesOf(p->outputVector("Vector Out")), d, 1e-6);
  }

  // ---- Sinusoid fits name the parameters of the harmonics

  void sinusoidHarmonics_data() {
    QTest::addColumn<QString>("name");
    QTest::newRow("unweighted") << "Sinusoid Fit";
    QTest::newRow("weighted") << "Sinusoid Weighted Fit";
  }

  void sinusoidHarmonics() {
    QFETCH(QString, name);
    REQUIRE_PLUGIN(p, name);
    Values x, y, w;
    for (int i = 0; i < 100; ++i) {
      const double t = 2 * M_PI * i / 100.0;
      x << i / 100.0;
      y << 3 + 2 * std::cos(t) - 4 * std::sin(t) + 0.5 * std::cos(2 * t) - 0.25 * std::sin(2 * t);
      w << 1;
    }
    p->setInputVector("X Vector", makeVector(x));
    p->setInputVector("Y Vector", makeVector(y));
    if (p->inputVectorList().contains("Weights Vector")) {
      p->setInputVector("Weights Vector", makeVector(w));
    }
    p->setInputScalar("Period Scalar", makeScalar(1));
    p->setInputScalar("Harmonics Scalar", makeScalar(0));
    update(p);
    const QStringList fundamental{"Mean", "cos(1 2PI x/P)", "-sin(1 2PI x/P)"};
    QCOMPARE(p->parameterNames(), fundamental);

    p->setInputScalar("Harmonics Scalar", makeScalar(1));
    update(p);
    QCOMPARE(p->parameterNames(), fundamental + QStringList({"cos(2 2PI x/P)", "-sin(2 2PI x/P)"}));
    compare(valuesOf(p->outputVector("Parameters Vector")), {3, 2, 4, 0.5, 0.25});
    QVERIFY(std::fabs(p->outputScalar("-sin(2 2PI x/P)")->value() - 0.25) < 1e-9);
  }

  // ---- Nonlinear fits

  void nonlinearFit_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<Values>("parameters");
    QTest::newRow("gaussian") << "Gaussian" << Values{5, 1.5, 1, 2};
    QTest::newRow("exponential") << "Exponential" << Values{3, -2, 1, 0};
    QTest::newRow("lorentzian") << "Lorentzian" << Values{5, 1, 1.5, 2};
  }

  // The unweighted fits: chi^2/nu is the sum of the squared residuals over the degrees of freedom.
  void nonlinearFit() {
    QFETCH(QString, name);
    QFETCH(Values, parameters);
    REQUIRE_PLUGIN(p, name + " Fit");
    if (p->inputScalarList().contains("Offset")) {
      p->setInputScalar("Offset", makeScalar(0));   // needed even if it isn't used
    }
    const Values x = fitX(name);
    p->setInputVector("X Vector", makeVector(x));
    p->setInputVector("Y Vector", makeVector(fitY(name, x, parameters, Values(x.size(), 0.1))));
    update(p);
    const Values residuals = valuesOf(p->outputVector("Residuals"));
    double sum = 0;
    for (double r : residuals) {
      sum += r * r;
    }
    const double chi2 = sum / (x.size() - freeParameters(name));
    QVERIFY(chi2 > 0.001 && chi2 < 0.01);   // the noise is uniform in +-0.1
    compare({p->outputScalar("chi^2/nu")->value()}, {chi2}, 1e-9);
    compare(valuesOf(p->outputVector("Parameters Vector")), parameters, 0.1);
  }

  // The covariance matrix is stored row by row with a row for each parameter, fixed ones too.  With
  // weights of 1 the weighted fit gives the same.
  void nonlinearCovariance_data() { nonlinearFit_data(); }

  void nonlinearCovariance() {
    QFETCH(QString, name);
    QFETCH(Values, parameters);
    const Values x = fitX(name);
    const Values y = fitY(name, x, parameters, Values(x.size(), 0.1));
    QList<Values> covariances;
    for (const QString &type : {QString(" Fit"), QString(" Weighted Fit")}) {
      REQUIRE_PLUGIN(p, name + type);
      p->setInputVector("X Vector", makeVector(x));
      p->setInputVector("Y Vector", makeVector(y));
      if (p->inputVectorList().contains("Weights Vector")) {
        p->setInputVector("Weights Vector", makeVector(Values(x.size(), 1)));
      }
      if (p->inputScalarList().contains("Offset")) {
        p->setInputScalar("Offset", makeScalar(0));
      }
      update(p);
      covariances << valuesOf(p->outputVector("Covariance"));
    }
    const Values &c = covariances[0];
    QCOMPARE(c.size(), 16);
    const int free = freeParameters(name);
    for (int i = 0; i < 4; ++i) {
      for (int j = 0; j < 4; ++j) {
        QCOMPARE(c[4 * i + j], c[4 * j + i]);
        QCOMPARE(c[4 * i + j] == 0, i >= free || j >= free);
      }
    }
    compare(c, covariances[1], 1e-4);
  }

  void nonlinearWeightedFit_data() { nonlinearFit_data(); }

  // Weights are 1/sigma^2, as in the linear fits: with the right ones chi^2/nu is about 1.
  void nonlinearWeightedFit() {
    QFETCH(QString, name);
    QFETCH(Values, parameters);
    REQUIRE_PLUGIN(p, name + " Weighted Fit");
    if (p->inputScalarList().contains("Offset")) {
      p->setInputScalar("Offset", makeScalar(0));   // needed even if it isn't used
    }
    const Values x = fitX(name);
    Values amplitude, weights;
    for (int i = 0; i < x.size(); ++i) {
      amplitude << (i % 2 ? 0.02 : 0.2);
      weights << 3 / (amplitude[i] * amplitude[i]);   // sigma^2 of uniform noise is amplitude^2/3
    }
    Values y = fitY(name, x, parameters, amplitude);
    y[60] += 1;   // not counted
    weights[60] = 0;
    p->setInputVector("X Vector", makeVector(x));
    p->setInputVector("Y Vector", makeVector(y));
    p->setInputVector("Weights Vector", makeVector(weights));
    update(p);
    compare(valuesOf(p->outputVector("Parameters Vector")), parameters, 0.03);
    const Values residuals = valuesOf(p->outputVector("Residuals"));
    double sum = 0;
    for (int i = 0; i < x.size(); ++i) {
      sum += residuals[i] * residuals[i] * weights[i];
    }
    const double chi2 = sum / (x.size() - freeParameters(name));
    QVERIFY(chi2 > 0.8 && chi2 < 1.2);
    compare({p->outputScalar("chi^2/nu")->value()}, {chi2}, 1e-6);

    // The variances scale as sigma^2.
    const double variance = p->outputVector("Covariance")->value()[0];
    for (double &w : weights) {
      w /= 4;
    }
    p->setInputVector("Weights Vector", makeVector(weights));
    update(p);
    if (name == "Lorentzian") {
      QCOMPARE(p->parameterNames(), QStringList({"Amplitude", "x_o", "Half Width", "Offset"}));
    }
    compare({p->outputVector("Covariance")->value()[0] / variance}, {4}, 0.01);
    compare(valuesOf(p->outputVector("Parameters Vector")), parameters, 0.03);
  }

  // ---- Local fits

private:
  static LocalFitSettings localSettings(double xMin, double xMax, bool evenlySpaced, double extension = 0, int samples = 2) {
    LocalFitSettings s;
    s.xMin = xMin;
    s.xMax = xMax;
    s.evenlySpaced = evenlySpaced;
    s.extension = extension;
    s.samples = samples;
    return s;
  }

  static void setLocalFit(BasicPluginPtr p, const LocalFitSettings &s) {
    p->writeLock();
    p->setLocalFit(s);
    p->unlock();
    update(p);
  }

  static void setInputs(BasicPluginPtr p, const Values &x, const Values &y, const Values &weights) {
    p->setInputVector("X Vector", makeVector(x));
    p->setInputVector("Y Vector", makeVector(y));
    if (p->inputVectorList().contains("Weights Vector")) {
      p->setInputVector("Weights Vector", makeVector(weights));
    }
    const QMap<QString, double> scalars{{"Offset", 0}, {"Order Scalar", 2}, {"Harmonics Scalar", 1}, {"Period Scalar", 6}};
    for (const QString &name : p->inputScalarList()) {
      QVERIFY2(scalars.contains(name), qPrintable(name));
      p->setInputScalar(name, makeScalar(scalars[name]));
    }
  }

private Q_SLOTS:
  void localFit_data() {
    QTest::addColumn<QString>("name");
    const QStringList names = DataObject::localFitPluginList();
    if (names.isEmpty()) {
      QSKIP("fits not built (no GSL)");
    }
    QCOMPARE(names.size(), DataObject::fitsPluginList().size() - 1);
    QVERIFY(!names.contains("Knee Frequency Fit"));
    for (const QString &name : names) {
      QTest::newRow(qPrintable(name)) << name;
    }
  }

  // A local fit gives what the fit of a vector with only the points in the range gives, and its
  // evenly spaced curve is the same function.
  void localFit() {
    QFETCH(QString, name);
    const Values n = noise(101, 3), w = noise(101, 5);
    Values x, y, weights, xIn, yIn, weightsIn;
    for (int i = 0; i <= 100; ++i) {
      const double u = (i - 50) / 10.0;
      x << u + 10;
      weights << 2 + w[i];
      // A peak for some, a slope for others; far off outside the range.
      y << (std::fabs(u) <= 2 ? 3 * std::exp(-u * u) + 0.2 * u + 0.01 * n[i] : 1e4 * n[i]);
      if (i == 45) {
        y[i] = NaN;
      } else if (i >= 30 && i <= 70) {
        xIn << x[i];
        yIn << y[i];
        weightsIn << weights[i];
      }
    }

    REQUIRE_PLUGIN(whole, name);
    setInputs(whole, xIn, yIn, weightsIn);
    update(whole);
    REQUIRE_PLUGIN(local, name);
    setInputs(local, x, y, weights);
    setLocalFit(local, localSettings(7.95, 12.05, false));
    QVERIFY(local->isLocalFit());

    for (const QString &output : whole->outputVectorList()) {
      compare(valuesOf(local->outputVector(output)), valuesOf(whole->outputVector(output)), 1e-9);
    }
    compare({local->outputScalar("chi^2/nu")->value()}, {whole->outputScalar("chi^2/nu")->value()});
    compare(valuesOf(local->outputVector(BasicPlugin::localFitX)), xIn);
    compare(valuesOf(local->outputVector(BasicPlugin::localResidualsX)), xIn);
    // The inputs are still the user's.
    QCOMPARE(local->inputVector("X Vector")->length(), 101);

    // At the same points, except that one is not missing.
    Values fit = valuesOf(local->outputVector("Fit"));
    const Values parameters = valuesOf(local->outputVector("Parameters Vector"));
    setLocalFit(local, localSettings(8, 12, true, 0, 41));
    Values evenly = valuesOf(local->outputVector("Fit"));
    QCOMPARE(evenly.size(), 41);
    evenly.removeAt(15);
    compare(evenly, fit, 1e-6);
    compare(valuesOf(local->outputVector("Parameters Vector")), parameters);
    QCOMPARE(local->outputVector("Residuals")->length(), 40);
    compare(valuesOf(local->outputVector(BasicPlugin::localResidualsX)), xIn);
    if (local->outputVector("Lo Vector")) {
      Values lo = valuesOf(local->outputVector("Lo Vector"));
      lo.removeAt(15);
      compare(lo, valuesOf(whole->outputVector("Lo Vector")), 1e-6);
    }

    // Past the range: 25% of 4 on each side, the points of the range in the middle.
    setLocalFit(local, localSettings(8, 12, true, 25, 61));
    const Values gridX = valuesOf(local->outputVector(BasicPlugin::localFitX));
    QCOMPARE(gridX.size(), 61);
    compare({gridX.first(), gridX.last()}, {7, 13});
    Values middle = valuesOf(local->outputVector("Fit")).mid(10, 41);
    middle.removeAt(15);
    compare(middle, fit, 1e-6);
  }

  // The data leave the range and come back; or are not in it at first.
  void localFitWithoutData_data() { localFit_data(); }

  void localFitWithoutData() {
    QFETCH(QString, name);
    Values x, away, y;
    for (int i = 0; i < 40; ++i) {
      x << i / 10.0;
      away << i / 10.0 + 100;
      y << std::exp(-(i - 20) * (i - 20) / 50.0) + i / 40.0;
    }
    REQUIRE_PLUGIN(p, name);
    const Values weights(40, 1);
    setInputs(p, away, y, weights);
    setLocalFit(p, localSettings(0, 4, true, 5, 100));
    for (VectorPtr v : p->outputVectors()) {
      for (double value : valuesOf(v)) {
        QVERIFY(std::isnan(value));
      }
    }

    p->setInputVector("X Vector", makeVector(x));
    update(p);
    // The gradient fits have an unused element after their only parameter.
    const int free = p->parameterNames().size();
    const Values parameters = valuesOf(p->outputVector("Parameters Vector")).mid(0, free);
    const Values fit = valuesOf(p->outputVector("Fit"));
    QCOMPARE(fit.size(), 100);
    for (double value : parameters + fit) {
      QVERIFY(std::isfinite(value));
    }
    QVERIFY(!p->parameterNames().isEmpty());

    p->setInputVector("X Vector", makeVector(away));
    update(p);
    QVERIFY(std::isnan(p->outputVector("Fit")->value()[50]));
    QVERIFY(std::isnan(p->outputScalar("chi^2/nu")->value()));
    for (const QString &parameter : p->parameterNames()) {
      QVERIFY2(std::isnan(p->outputScalar(parameter)->value()), qPrintable(parameter));
    }

    p->setInputVector("X Vector", makeVector(x));
    update(p);
    compare(valuesOf(p->outputVector("Parameters Vector")).mid(0, free), parameters);
    compare(valuesOf(p->outputVector("Fit")), fit);
    QCOMPARE(p->outputScalar(p->parameterNames().first())->value(), parameters.first());
  }

  // The points are the samples of Y, with X interpolated to them.
  void localFitInterpolatesX() {
    REQUIRE_PLUGIN(p, "Linear Fit");
    Values y;
    for (int i = 0; i <= 20; ++i) {
      y << 3 * i + 1;
    }
    setInputs(p, {0, 5, 10}, y, {});   // x = i/2
    setLocalFit(p, localSettings(2, 6, false));
    compare(valuesOf(p->outputVector(BasicPlugin::localFitX)), {2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6});
    compare(valuesOf(p->outputVector("Parameters Vector")), {1, 6});
  }

  void localFitUsesNoSessionNames() {
    REQUIRE_PLUGIN(p, "Linear Fit");
    setInputs(p, {0, 1, 2, 3, 4, 5}, {0, 1, 2, 3, 4, 5}, {});
    const int before = _vectornum;
    const int objects = _store.getObjects<Vector>().size();
    setLocalFit(p, localSettings(0, 5, true));
    QCOMPARE(_vectornum, before + 2);   // its two X outputs
    QCOMPARE(_store.getObjects<Vector>().size(), objects + 2);
  }

  void localFitSettingsAreChecked() {
    QVERIFY(LocalFitSettings().isValid());
    QVERIFY(!localSettings(1, 1, true).isValid());
    QVERIFY(!localSettings(2, 1, true).isValid());
    QVERIFY(!localSettings(NaN, 1, true).isValid());
    QVERIFY(!localSettings(0, Inf, true).isValid());
    QVERIFY(!localSettings(0, 1, true, -1).isValid());
    QVERIFY(!localSettings(0, 1, true, 5, 1).isValid());
  }
};

int main(int argc, char **argv) {
  QTemporaryDir settings;
  isolateTestSettings(settings.path());
  QApplication application(argc, argv);
  TestNumericalPlugins test;
  return QTest::qExec(&test, argc, argv);
}

#include "testnumericalplugins.moc"
