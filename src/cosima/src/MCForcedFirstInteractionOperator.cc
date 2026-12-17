/*
 * MCForcedFirstInteractionOperator.cc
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

// edited by Andrea Frassà, 11/10/26: new class


// Cosima:
#include "MCForcedFirstInteractionOperator.hh"
#include "MCForcedFirstInteractionSampling.hh"
#include "MCTrackInformation.hh"
#include "MCSource.hh"

// Geant4:
#include "G4Track.hh"
#include "G4LogicalVolume.hh"
#include "G4LogicalVolumeStore.hh"
#include "G4VPhysicalVolume.hh"
#include "G4BiasingProcessInterface.hh"
#include "G4Navigator.hh"
#include "G4TransportationManager.hh"
#include "G4Gamma.hh"
#include "G4ProcessManager.hh"
#include "G4ProcessVector.hh"
#include "G4VProcess.hh"
#include "G4VEmProcess.hh"
#include "G4HadronicProcess.hh"
#include "G4HadronicProcessStore.hh"
#include "G4Version.hh"
#include "G4MaterialCutsCouple.hh"
#include "G4Material.hh"
#include "G4SystemOfUnits.hh"
#include "Randomize.hh"
#include "geomdefs.hh"

// MEGAlib:
#include "MStreams.h"

// Standard lib:
#include <cmath>
#include <cfloat>
#include <algorithm>
using namespace std;


/******************************************************************************/

// Materials below this density are vacuum (Geomega "Vacuum": 1e-12 g/cm3, air: 1.2e-3 g/cm3)
// edited by Andrea Frassà, 12/17/26
const double MCForcedFirstInteractionOperator::c_VacuumDensity = 1e-6*g/cm3;


/******************************************************************************
 * Default constructor
 */
MCForcedFirstInteractionOperator::MCForcedFirstInteractionOperator()
  : G4VBiasingOperator("MCForcedFirstInteractionOperator"), m_Navigator(nullptr), m_NImpossible(0)
{
  m_Operation = new MCForcedFirstInteractionOperation();
}


/******************************************************************************
 * Default destructor
 */
MCForcedFirstInteractionOperator::~MCForcedFirstInteractionOperator()
{
  delete m_Operation;
  for (auto& F: m_Flights) delete F.second;
  delete m_Navigator;
}


/******************************************************************************
 * Attach to every logical volume
 */
void MCForcedFirstInteractionOperator::AttachToAllVolumes()
{
  // G4VBiasingOperator::AttachTo: Geant4 asks this operator about every step in that volume
  G4LogicalVolumeStore* Store = G4LogicalVolumeStore::GetInstance();
  for (unsigned int v = 0; v < Store->size(); ++v) {
    AttachTo((*Store)[v]);
  }
  mout<<"Forced first interaction: biasing operator attached to "<<Store->size()<<" logical volumes"<<endl;
}


/******************************************************************************
 * True if the track still waits for its forced interaction
 */
bool MCForcedFirstInteractionOperator::IsArmed(const G4Track* Track) const
{
  MCTrackInformation* Info = dynamic_cast<MCTrackInformation*>(Track->GetUserInformation());
  if (Info == nullptr) return false;
  if (Info->IsForcedFirstInteractionPending() == false) return false;
  if (Info->GetForcedFirstInteractionDistance() < 0.0) return false;

  return true;
}


/******************************************************************************
 * Track start: sample x0 and w for armed primaries
 * (Geant4 calls it after MCTrackingAction::PreUserTrackingAction, which armed the track)
 */
void MCForcedFirstInteractionOperator::StartTracking(const G4Track* Track)
{
  MCTrackInformation* Info = dynamic_cast<MCTrackInformation*>(Track->GetUserInformation());
  if (Info == nullptr || Info->IsForcedFirstInteractionPending() == false) return;

  double Distance = -1.0;
  double Weight = 0.0;
  if (SampleFirstInteraction(Track, Info->GetForcedFirstInteractionProcessID(), Distance, Weight) == true) {
    Info->SetForcedFirstInteractionPoint(Distance, Weight);
  } else {
    // Impossible on the whole path (e.g. PAIR below 1.022 MeV, or only vacuum): run analog, w = 0 ("FAILED")
    if (m_NImpossible == 0) {
      mout<<"Forced first interaction: The forced process ("
          <<MCSource::GetForcedFirstInteractionAsString(Info->GetForcedFirstInteractionProcessID())
          <<") is impossible along the whole path of a primary (E="<<Track->GetKineticEnergy()/keV<<" keV), e.g. it only crosses vacuum."<<endl
          <<"  Such primaries are simulated analog and are marked with \"FAILED\" in the CC line. This message is only shown once."<<endl;
    }
    m_NImpossible++;
    Info->SetForcedFirstInteractionDone(false);
  }
}


/******************************************************************************
 * Trace the straight path segment by segment, then sample x0 and w
 * (before its first interaction the photon flies straight at constant energy)
 */
bool MCForcedFirstInteractionOperator::SampleFirstInteraction(const G4Track* Track, const int ForcedID, double& Distance, double& Weight)
{
  // First call: collect the real gamma processes (G4GenericBiasingPhysics wrapped them)
  if (m_GammaProcesses.size() == 0) {
    G4ProcessVector* Processes = G4Gamma::Gamma()->GetProcessManager()->GetProcessList();
    for (G4int p = 0; p < (G4int) Processes->size(); ++p) {
      G4BiasingProcessInterface* Interface = dynamic_cast<G4BiasingProcessInterface*>((*Processes)[p]);
      if (Interface != nullptr && Interface->GetWrappedProcess() != nullptr) {
        m_GammaProcesses.push_back(Interface->GetWrappedProcess());
      }
    }
    mout<<"Forced first interaction: gamma processes used for the total cross section:";
    for (unsigned int p = 0; p < m_GammaProcesses.size(); ++p) mout<<" "<<m_GammaProcesses[p]->GetProcessName();
    mout<<endl;
  }

  // Own G4Navigator: walks the geometry without disturbing the tracking navigator
  if (m_Navigator == nullptr) {
    m_Navigator = new G4Navigator();
    m_Navigator->SetWorldVolume(G4TransportationManager::GetTransportationManager()->GetNavigatorForTracking()->GetWorldVolume());
  }

  const double Energy = Track->GetKineticEnergy();
  G4ThreeVector Position = Track->GetPosition();
  const G4ThreeVector Direction = Track->GetMomentumDirection();

  // Walk volume by volume: each volume crossed is one segment
  vector<MCForcedSegment> Segments;
  double Start = 0.0;
  // LocateGlobalPointAndSetup: which volume is this point in
  G4VPhysicalVolume* Volume = m_Navigator->LocateGlobalPointAndSetup(Position, &Direction, false, false);
  const unsigned int MaxSegments = 100000; // protection against geometry hick-ups
  while (Volume != nullptr && Segments.size() < MaxSegments) {
    G4double Safety = 0.0;
    // ComputeStep: distance to the next volume boundary along the direction
    G4double Length = m_Navigator->ComputeStep(Position, Direction, kInfinity, Safety);
    if (Length >= kInfinity) break; // should not happen inside a closed world

    // GetMaterialCutsCouple: the volume's material, needed by the cross-section tables
    const G4MaterialCutsCouple* Couple = Volume->GetLogicalVolume()->GetMaterialCutsCouple();
    // Vacuum (density < c_VacuumDensity) is empty space: no segment, the photon just crosses it
    // edited by Andrea Frassà, 12/17/26
    if (Length > 0.0 && Couple != nullptr && Couple->GetMaterial()->GetDensity() >= c_VacuumDensity) {
      MCForcedSegment S { Start, Length, 0.0, 0.0 };
      for (unsigned int p = 0; p < m_GammaProcesses.size(); ++p) {
        double Mu = GetCrossSection(m_GammaProcesses[p], Energy, Couple);
        if (Mu <= 0.0 || std::isfinite(Mu) == false) continue;
        S.MuTotal += Mu;
        if (MCForcedFirstInteractionOperation::GetGammaProcessID(m_GammaProcesses[p]->GetProcessName()) == ForcedID) {
          S.MuForced += Mu;
        }
      }
      Segments.push_back(S);
    }

    // Move to the next volume
    Start += Length;
    Position += Length*Direction;
    m_Navigator->SetGeometricallyLimitedStep();
    Volume = m_Navigator->LocateGlobalPointAndSetup(Position, &Direction, true);
  }

  // P_k, w = sum P_k, roulette over k, inversion for the depth (see MCForcedFirstInteractionSampling.hh)
  return MCSampleForcedPoint(Segments, G4UniformRand(), G4UniformRand(), Distance, Weight);
}


/******************************************************************************
 * mu of one gamma process in one material [1/length]
 */
double MCForcedFirstInteractionOperator::GetCrossSection(G4VProcess* Process, const double Energy, const G4MaterialCutsCouple* Couple)
{
  // EM processes: mu from the same tables Geant4 uses during tracking
  // (named CrossSectionPerVolume up to Geant4 11.0, GetCrossSection from 11.1; edited by Andrea Frassà, 11/17/26)
  G4VEmProcess* EmProcess = dynamic_cast<G4VEmProcess*>(Process);
  if (EmProcess != nullptr) {
#if G4VERSION_NUMBER >= 1110
    return EmProcess->GetCrossSection(Energy, Couple);
#else
    return EmProcess->CrossSectionPerVolume(Energy, Couple);
#endif
  }

  // Photo-nuclear: G4HadronicProcessStore::GetCrossSectionPerVolume gives its mu
  if (dynamic_cast<G4HadronicProcess*>(Process) != nullptr) {
    return G4HadronicProcessStore::Instance()->GetCrossSectionPerVolume(G4Gamma::Gamma(), Energy, Process, Couple->GetMaterial());
  }

  // Anything else (e.g. gamma -> muon pairs above 211 MeV) is ignored
  return 0.0;
}


/******************************************************************************
 * Not used
 */
G4VBiasingOperation* MCForcedFirstInteractionOperator::ProposeNonPhysicsBiasingOperation(const G4Track*,
                                                                                         const G4BiasingProcessInterface*)
{
  return nullptr;
}


/******************************************************************************
 * Geant4 asks this for every gamma process at every step: where may it interact?
 */
G4VBiasingOperation* MCForcedFirstInteractionOperator::ProposeOccurenceBiasingOperation(const G4Track* Track,
                                                                                        const G4BiasingProcessInterface* CallingProcess)
{
  if (IsArmed(Track) == false) return nullptr; // nullptr = normal Geant4

  MCTrackInformation* Info = dynamic_cast<MCTrackInformation*>(Track->GetUserInformation());

  MCForcedFirstInteractionFlight* Flight = nullptr;
  auto Iter = m_Flights.find(CallingProcess);
  if (Iter == m_Flights.end()) {
    Flight = new MCForcedFirstInteractionFlight();
    m_Flights[CallingProcess] = Flight;
  } else {
    Flight = Iter->second;
  }

  // GetCurrentInteractionLength: 1/mu of this process at this step (Geant4 already computed it).
  // Only used to keep Geant4's own track weights at 1.
  G4VProcess* Wrapped = CallingProcess->GetWrappedProcess();
  double Lambda = Wrapped->GetCurrentInteractionLength();
  double Mu = (Lambda > 0.0 && Lambda < DBL_MAX) ? 1.0/Lambda : 0.0;

  if (MCForcedFirstInteractionOperation::GetGammaProcessID(Wrapped->GetProcessName()) == Info->GetForcedFirstInteractionProcessID()) {
    // Forced process: interact at x0. Straight path, so remaining = x0 - track length so far
    Flight->SetInteractionAt(Info->GetForcedFirstInteractionDistance() - Track->GetTrackLength(), Mu);
  } else {
    // Others: never (surviving them is already inside the sampling of x0)
    Flight->SetNoInteraction(Mu);
  }

  return Flight;
}


/******************************************************************************
 * Geant4 asks this when a process fires: for an armed track it is the forced one at x0
 */
G4VBiasingOperation* MCForcedFirstInteractionOperator::ProposeFinalStateBiasingOperation(const G4Track* Track,
                                                                                         const G4BiasingProcessInterface*)
{
  if (IsArmed(Track) == true) {
    return m_Operation;
  }

  return nullptr;
}


/*
 * MCForcedFirstInteractionOperator.cc: the end...
 ******************************************************************************/
