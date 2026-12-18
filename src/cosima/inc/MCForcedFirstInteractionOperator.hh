/*
 * MCForcedFirstInteractionOperator.hh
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
 * Forced first interaction: the Geant4 biasing operator (the "referee").
 * Attached to every volume, it acts only on armed primaries:
 *  1. StartTracking: trace the straight path, sample the point x0 and the weight w
 *     (vacuum is skipped: no forced interaction there - edited by Andrea Frassà, 12/17/26)
 *  2. Flight to x0: only the forced process may fire, exactly at x0
 *  3. At x0: the forced process does its real physics; then the track is normal
 *
 * edited by Andrea Frassà, 11/10/26: new class
 *
 */

#ifndef ___MCForcedFirstInteractionOperator___
#define ___MCForcedFirstInteractionOperator___

// Geant4:
#include "globals.hh"
#include "G4VBiasingOperator.hh"

// Cosima:
#include "MCForcedFirstInteractionOperation.hh"
#include "MCForcedFirstInteractionFlight.hh"

// Standard lib:
#include <map>
#include <vector>
using namespace std;

// Forward declarations:
class G4Navigator;
class G4VProcess;
class G4MaterialCutsCouple;


/******************************************************************************/

class MCForcedFirstInteractionOperator : public G4VBiasingOperator
{
  // public interface:
public:
  /// Default constructor
  MCForcedFirstInteractionOperator();
  /// Default destructor
  virtual ~MCForcedFirstInteractionOperator();

  /// Materials below this density are treated as vacuum and skipped (edited by Andrea Frassà, 12/17/26)
  static const double c_VacuumDensity;

  /// Attach to every logical volume (the first interaction can be anywhere)
  void AttachToAllVolumes();

  /// Geant4 calls this when a track starts: sample x0 and w for armed primaries
  virtual void StartTracking(const G4Track* Track);

  // protected methods:
protected:
  /// Not used
  virtual G4VBiasingOperation* ProposeNonPhysicsBiasingOperation(const G4Track* Track,
                                                                 const G4BiasingProcessInterface* CallingProcess);
  /// Where may this process interact? Forced process: at x0; others: never
  virtual G4VBiasingOperation* ProposeOccurenceBiasingOperation(const G4Track* Track,
                                                                const G4BiasingProcessInterface* CallingProcess);
  /// What happens when it fires? The forced process's real physics, then disarm
  virtual G4VBiasingOperation* ProposeFinalStateBiasingOperation(const G4Track* Track,
                                                                 const G4BiasingProcessInterface* CallingProcess);

  /// Trace the path, then sample x0 (distance from the start) and w; false if impossible
  bool SampleFirstInteraction(const G4Track* Track, const int ForcedID, double& Distance, double& Weight);

  /// mu of one gamma process in one material [1/length]
  double GetCrossSection(G4VProcess* Process, const double Energy, const G4MaterialCutsCouple* Couple);

  /// True if the track still waits for its forced interaction
  bool IsArmed(const G4Track* Track) const;

  // protected members:
protected:


  // private members:
private:
  /// What happens at x0 (one for all processes)
  MCForcedFirstInteractionOperation* m_Operation;
  /// Where each process may interact (one per process)
  map<const G4BiasingProcessInterface*, MCForcedFirstInteractionFlight*> m_Flights;

  /// Own navigator to trace the path (the tracking one must not be touched)
  G4Navigator* m_Navigator;
  /// The real (unwrapped) gamma processes
  vector<G4VProcess*> m_GammaProcesses;

  /// Primaries for which the forced process was impossible (for a warning)
  long m_NImpossible;
};

#endif


/*
 * MCForcedFirstInteractionOperator.hh: the end...
 ******************************************************************************/
