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

// The function that both Lorentzian fits fit, for non_linear.h and non_linear_weighted.h:
//   y = A/(1 + (x - x_o)^2/h^2) + C

#ifndef LORENTZIAN_H
#define LORENTZIAN_H

void function_initial_estimate(const double X[], const double Y[], int npts, double P[]) {
  double min_y = 1E300;
  double max_y = -1E300;
  double min_x = 1E300;
  double max_x = -1E300;
  double mean_y = 0.0;
  double x_at_min_y=0;
  double x_at_max_y=0;

  double A, B, D;

  // find peak, vally, and mean
  for (int i = 0; i<npts; i++) {
    if (min_y > Y[i]) {
      min_y = Y[i];
      x_at_min_y = X[i];
    }
    if (max_y < Y[i]) {
      max_y = Y[i];
      x_at_max_y = X[i];
    }
    mean_y += Y[i];

    if (min_x > X[i]) {
      min_x = X[i];
    }
    if (max_x < X[i]) {
      max_x = X[i];
    }
  }
  if (npts>0) {
    mean_y /= double(npts);
  }

  // Heuristic for finding the sign : less time is spent in the peak than
  // in background if the range covers more than ~+- 2 sigma.
  // It will fail if you are
  // really zoomed in.  Not sure what happens then :-(
  if (max_y - mean_y > mean_y - min_y) { // positive going gaussian
    A = max_y - min_y;
    D = min_y;
    B = x_at_max_y;
  } else { // negative going gaussian
    A = min_y - mean_y;
    D = max_y;
    B = x_at_min_y;
  }

  P[0] = A; // amplitude
  P[1] = B; // x0
  P[2] = (max_x - min_x)*0.1; // Half Width: guess 1/10 the fit range
  P[3] = D; // offset
}


double function_calculate(double x, double P[]) {
  double A = P[0]; // amplitude
  double B = P[1]; // x0
  double C = P[2]; // Half Width
  double D = P[3]; // offset

  x -= B;

  double Y = A/(1.0 + x*x/(C*C)) + D;

  return Y;

}

void function_derivative(double x, double P[], double dFdP[]) {

  double A = P[0]; // amplitude
  double B = P[1]; // x0
  double C = P[2]; // Half Width

  double C2 = C*C;
  x -= B;
  double x2 = x*x;
  double m = (x2 + C2);


  dFdP[0] = 1.0/(1.0 + x2/C2); // dF/dA
  dFdP[1] = 2.0*A*C2*x/(m*m);
  dFdP[2] = 2.0*A*C*x2/(m*m);
  dFdP[3] = 1.0;
}


static QString lorentzian_parameter_name(int index) {
  QString parameter;
  switch (index) {
    case 0:
      parameter = "Amplitude";
      break;
    case 1:
      parameter = "x_o";
      break;
    case 2:
      parameter = "Half Width";
      break;
    case 3:
      parameter = "Offset";
      break;
  }

  return parameter;
}

#endif
