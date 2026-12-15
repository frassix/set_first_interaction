/*
 * UTCosimaForcedFirstInteraction.cc
 *
 * Copyright (C) by the MEGAlib contributors.
 *
 * This file is part of MEGAlib.
 *
 * MEGAlib is free software: you can redistribute it and/or modify it under
 * the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * MEGAlib is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public
 * License (License.md) for more details.
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 */


/******************************************************************************
 *
 * Unit test of the forced first interaction math (MCSampleForcedPoint), the
 * same code cosima runs, against the exact formula and a brute-force analog
 * Monte Carlo on toy photon paths. Run: UTCosimaForcedFirstInteraction
 *
 * edited by Andrea Frassà, 12/15/26: new file
 *
 */

// Cosima:
#include "MCForcedFirstInteractionSampling.hh"

// Standard lib:
#include <cstdio>
#include <random>
#include <vector>
#include <cmath>
using namespace std;


using Path = vector<MCForcedSegment>;


/// Build a path from {length, mu_tot, mu_forced} per segment
Path MakePath(const vector<vector<double>>& Segments)
{
  Path P;
  double Start = 0;
  for (auto& S: Segments) {
    P.push_back({Start, S[0], S[1], S[2]});
    Start += S[0];
  }
  return P;
}


/// Analog photon: distance of the first interaction if it is the forced type, else -1
double Analog(const Path& P, mt19937_64& G)
{
  uniform_real_distribution<double> U(0, 1);
  for (auto& S: P) {
    if (S.MuTotal <= 0) continue;
    double s = -log(1 - U(G))/S.MuTotal;                                  // free path in this segment
    if (s < S.Length) return (U(G) < S.MuForced/S.MuTotal) ? S.Start + s : -1; // which process?
  }
  return -1; // escaped
}


/// Exact rate per photon of "first interaction is the forced type" in [x0, x1]
double Exact(const Path& P, double x0, double x1)
{
  double R = 0, T = 0;
  for (auto& S: P) {
    double a = max(x0, S.Start), b = min(x1, S.Start + S.Length);
    if (b > a && S.MuTotal > 0) {
      R += S.MuForced*exp(-T)*(exp(-S.MuTotal*(a - S.Start)) - exp(-S.MuTotal*(b - S.Start)))/S.MuTotal;
    }
    T += S.MuTotal*S.Length;
  }
  return R;
}


int main()
{
  mt19937_64 G(12345);
  uniform_real_distribution<double> U(0, 1);
  int Fails = 0;

  // One path: vacuum, plastic (forced process rare), gap, high Z, air.  {L [cm], mu_tot, mu_forced [1/cm]}
  Path P = MakePath({{5.0, 0.0, 0.0}, {2.0, 0.10, 0.0005}, {1.0, 0.0, 0.0}, {4.0, 0.357, 0.035}, {10.0, 0.0002, 1e-8}});

  // Test 1: weight w = analog fraction of photons whose first interaction is the forced type
  const long Na = 20000000;
  long nA = 0;
  for (long i = 0; i < Na; ++i) if (Analog(P, G) >= 0) ++nA;
  double D, W;
  MCSampleForcedPoint(P, 0.5, 0.5, D, W);
  double Pull = (W - double(nA)/Na)/(sqrt(double(nA))/Na);
  printf("Test 1  w = analog fraction:      analog %.6f  w %.6f  pull %+.2f  %s\n", double(nA)/Na, W, Pull, fabs(Pull) < 4 ? "OK" : "FAIL");
  if (fabs(Pull) >= 4) ++Fails;

  // Test 2: forced points (x w) follow p(x) = mu_i exp(-integral mu_tot) exactly
  const long Nf = 20000000;
  const int NBins = 44;
  const double BinWidth = 0.5;
  vector<double> H(NBins), H2(NBins);
  for (long i = 0; i < Nf; ++i) {
    MCSampleForcedPoint(P, U(G), U(G), D, W);
    int b = int(D/BinWidth);
    if (b < NBins) { H[b] += W; H2[b] += W*W; }
  }
  double Chi2 = 0;
  int NDF = 0;
  for (int b = 0; b < NBins; ++b) {
    double Var = H2[b]/(double(Nf)*Nf);
    if (Var <= 0) continue;
    double d = H[b]/Nf - Exact(P, b*BinWidth, (b + 1)*BinWidth);
    Chi2 += d*d/Var;
    ++NDF;
  }
  printf("Test 2  depth shape vs exact:     chi2/ndf = %.1f/%d  %s\n", Chi2, NDF, Chi2/NDF < 2 ? "OK" : "FAIL");
  if (Chi2/NDF >= 2) ++Fails;

  // Test 3: two different paths (calorimeter P~0.1, thin support P~0.001): weights restore the real mix
  Path A = MakePath({{20.0, 0.30, 0.030}});
  Path B = MakePath({{0.4, 0.05, 0.0025}});
  const long N = 10000000;
  double aA = 0, aB = 0;
  for (long i = 0; i < N; ++i) {
    if (Analog(A, G) >= 0) ++aA;
    if (Analog(B, G) >= 0) ++aB;
  }
  double wA, wB;
  MCSampleForcedPoint(A, 0.5, 0.5, D, wA);
  MCSampleForcedPoint(B, 0.5, 0.5, D, wB);
  double PullA = (wA - aA/N)/(sqrt(aA)/N), PullB = (wB - aB/N)/(sqrt(aB)/N);
  printf("Test 3  two paths, A/B ratio:     analog %.0f   forced unweighted 1   forced x w %.0f   pulls %+.2f %+.2f  %s\n",
         aA/aB, wA/wB, PullA, PullB, (fabs(PullA) < 4 && fabs(PullB) < 4) ? "OK" : "FAIL");
  if (fabs(PullA) >= 4 || fabs(PullB) >= 4) ++Fails;

  // Test 4: forced process impossible on the whole path -> false, w = 0 (photon runs analog)
  bool Possible = MCSampleForcedPoint(MakePath({{5.0, 0.3, 0.0}}), 0.5, 0.5, D, W);
  printf("Test 4  impossible process:       %s, w = %g  %s\n", Possible ? "true" : "false", W, (!Possible && W == 0) ? "OK" : "FAIL");
  if (Possible || W != 0) ++Fails;

  printf("%s\n", Fails == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
  return Fails;
}


/*
 * UTCosimaForcedFirstInteraction.cc: the end...
 ******************************************************************************/
