/*
 * MCForcedFirstInteractionSampling.hh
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
 * Forced first interaction: the math only (no Geant4, so it can be tested alone).
 * Input: the segments of the photon's straight path. Output: weight w and the
 * distance of the forced interaction point.
 *
 * edited by Andrea Frassà, 12/15/26: new file
 *
 */

#ifndef ___MCForcedFirstInteractionSampling___
#define ___MCForcedFirstInteractionSampling___

// Standard lib:
#include <vector>
#include <cmath>
#include <algorithm>


/******************************************************************************/

/// One segment of the path: constant material between two volume boundaries
struct MCForcedSegment
{
  /// Distance of the segment entrance from the track start
  double Start;
  /// Segment length L
  double Length;
  /// mu_tot: macroscopic cross section of all processes [1/length]
  double MuTotal;
  /// mu_i: macroscopic cross section of the forced process [1/length]
  double MuForced;
};


/// Compute w = sum P_k and sample the forced interaction point.
/// U1 picks the segment, U2 (= V on the slides) the depth; both uniform in [0, 1).
/// Returns false if the forced process is impossible on the whole path (w = 0).
inline bool MCSampleForcedPoint(const std::vector<MCForcedSegment>& Segments, double U1, double U2,
                                double& Distance, double& Weight)
{
  Distance = -1.0;
  Weight = 0.0;

  // P_k = mu_i/mu_tot * exp(-T_k) * (1 - exp(-mu_tot L_k)),  T_k = sum of mu_tot*L in front of k
  std::vector<double> P(Segments.size(), 0.0);
  double T = 0.0;
  for (unsigned int k = 0; k < Segments.size(); ++k) {
    const MCForcedSegment& S = Segments[k];
    if (S.MuTotal > 0.0 && S.MuForced > 0.0 && S.Length > 0.0) {
      P[k] = S.MuForced/S.MuTotal * std::exp(-T) * (-std::expm1(-S.MuTotal*S.Length));
    }
    Weight += P[k];
    T += S.MuTotal*S.Length;
  }
  if (!(Weight > 0.0) || std::isfinite(Weight) == false) {
    Weight = 0.0;
    return false;
  }

  // Pick segment k with probability P_k / w (roulette wheel)
  double R = U1*Weight;
  unsigned int k = 0;
  unsigned int LastPossible = 0;
  for (k = 0; k < P.size(); ++k) {
    if (P[k] <= 0.0) continue;
    LastPossible = k;
    if (R < P[k]) break;
    R -= P[k];
  }
  if (k >= P.size()) k = LastPossible; // only by rounding

  // Depth inside segment k by inversion: d = -ln[1 - V(1 - exp(-mu_tot L))] / mu_tot
  const MCForcedSegment& S = Segments[k];
  double V = std::min(std::max(U2, 0.0), 1.0 - 1E-15);
  double d = -std::log1p(-V*(-std::expm1(-S.MuTotal*S.Length)))/S.MuTotal;
  Distance = S.Start + std::min(std::max(d, 0.0), S.Length);

  return true;
}


#endif


/*
 * MCForcedFirstInteractionSampling.hh: the end...
 ******************************************************************************/
