/***************************************************************************
 *                                                                         *
 *   copyright : (C) 2007 The University of Toronto                        *
 *                   netterfield@astro.utoronto.ca                         *
 *   copyright : (C) 2005  University of British Columbia                  *
 *                   dscott@phas.ubc.ca                                    *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#ifndef INTERPOLATIONS_H
#define INTERPOLATIONS_H

#include <cmath>
#include <limits>

#include <QObject>

#include <vector.h>

// Interpolates y(x) at each x1.  Returns false, with the reason in errorString, if x and y can't be
// interpolated.
//
// Outside the range of x, a periodic interpolation continues with the same period (that of x: from
// its first to its last sample).  The others have nothing to go by there, so they give NaN, as does
// an x1 that is not a number.
//
// GSL's default error handler aborts the program, so everything GSL would object to is caught here.
static bool interpolate(Kst::VectorPtr xVector,
                        Kst::VectorPtr yVector,
                        Kst::VectorPtr x1Vector,
                        Kst::VectorPtr yOutVector,
                        const gsl_interp_type* pType,
                        QString& errorString) {

  const int iLengthData = qMin(xVector->length(), yVector->length());
  const int iLengthInterp = x1Vector->length();

  if (iLengthInterp < 1) {
    errorString = QObject::tr("Error:  Input Vector X' invalid size");
    return false;
  }
  // GSL says that 2 points are enough for the periodic cubic spline, but then aborts: it needs 3.
  const int iLengthMin = pType == gsl_interp_cspline_periodic ? 3 : int(gsl_interp_type_min_size(pType));
  if (iLengthData < iLengthMin) {
    errorString = QObject::tr("Error:  Not enough points in Input Vectors X and Y");
    return false;
  }

  double const *pX = xVector->noNanValue();
  double const *pY = yVector->noNanValue();
  double const *pX1 = x1Vector->value();  // a NaN here is not interpolated over
  const double dXMin = pX[0];
  const double dXMax = pX[iLengthData-1];

  bool bIncreasing = std::isfinite(dXMin) && std::isfinite(dXMax);
  for (int i = 1; i < iLengthData && bIncreasing; ++i) {
    bIncreasing = pX[i] > pX[i-1];
  }
  if (!bIncreasing) {
    errorString = QObject::tr("Error:  Input Vector X must increase from each sample to the next");
    return false;
  }

  if (!yOutVector->resize(iLengthInterp, true)) {
    errorString = QObject::tr("Error:  Out of memory");
    return false;
  }

  bool bReturn = false;
  gsl_interp_accel *pAccel = gsl_interp_accel_alloc();
  gsl_spline *pSpline = gsl_spline_alloc(pType, iLengthData);
  if (pAccel && pSpline && !gsl_spline_init(pSpline, pX, pY, iLengthData)) {
    const bool bPeriodic = pType == gsl_interp_cspline_periodic || pType == gsl_interp_akima_periodic;
    const double dPeriod = dXMax - dXMin;
    double *pYOut = yOutVector->raw_V_ptr();

    for (int i = 0; i < iLengthInterp; ++i) {
      double dX = pX1[i];
      if (bPeriodic && std::isfinite(dX) && (dX < dXMin || dX > dXMax)) {
        dX = std::fmod(dX - dXMin, dPeriod);
        if (dX < 0.0) {
          dX += dPeriod;
        }
        dX = qBound(dXMin, dXMin + dX, dXMax);  // rounding must not leave the range
      }
      if (dX >= dXMin && dX <= dXMax) {  // false for NaN
        pYOut[i] = gsl_spline_eval(pSpline, dX, pAccel);
      } else {
        pYOut[i] = std::numeric_limits<double>::quiet_NaN();
      }
    }
    bReturn = true;
  }
  if (pSpline) {
    gsl_spline_free(pSpline);
  }
  if (pAccel) {
    gsl_interp_accel_free(pAccel);
  }

  return bReturn;
}

#endif
