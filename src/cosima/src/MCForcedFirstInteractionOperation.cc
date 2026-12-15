/*
 * MCForcedFirstInteractionOperation.cc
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

// edited by Andrea Frassà, 11/10/26: new class (forced first interaction mode)


// Cosima:
#include "MCForcedFirstInteractionOperation.hh"
#include "MCTrackInformation.hh"
#include "MCSteppingAction.hh"
#include "MCSource.hh"

// Geant4:
#include "G4BiasingProcessInterface.hh"
#include "G4VProcess.hh"
#include "G4Track.hh"
#include "G4Step.hh"
#include "G4Material.hh"
#include "G4SystemOfUnits.hh"

// MEGAlib:
#include "MStreams.h"

// Standard lib:
#include <cfloat>
using namespace std;


/******************************************************************************
 * Default constructor
 */
MCForcedFirstInteractionOperation::MCForcedFirstInteractionOperation()
  : G4VBiasingOperation("MCForcedFirstInteractionOperation"), m_NFailed(0)
{
  // Intentionally left blank
}


/******************************************************************************
 * Default destructor
 */
MCForcedFirstInteractionOperation::~MCForcedFirstInteractionOperation()
{
  // Intentionally left blank
}


/******************************************************************************
 * Geant4 process name --> cosima process ID
 * Keep in sync with the list in the MCSteppingAction constructor!
 */
int MCForcedFirstInteractionOperation::GetGammaProcessID(const G4String& Name)
{
  if (Name == "compt" || Name == "polarLowEnCompt" || Name == "PenCompton" || Name == "LowEnCompton") {
    return MCSteppingAction::c_ProcessIDCompton;
  } else if (Name == "phot" || Name == "LowEnPhotoElec" || Name == "PenPhotoElec") {
    return MCSteppingAction::c_ProcessIDPhoto;
  } else if (Name == "conv" || Name == "PenConversion" || Name == "LowEnConversion" || Name == "LowEnPolarizConversion") {
    return MCSteppingAction::c_ProcessIDPair;
  } else if (Name == "Rayl" || Name == "PenRayleigh" || Name == "LowEnRayleigh") {
    return MCSteppingAction::c_ProcessIDRayleigh;
  } else if (Name == "photonNuclear" || Name == "PhotonInelastic") {
    return MCSteppingAction::c_ProcessIDInelasticScattering;
  }

  return MCSteppingAction::c_ProcessIDUncovered;
}


/******************************************************************************
 * Final state at the sampled point x0
 * edited by Andrea Frassà, 12/15/26: shorter comments
 */
G4VParticleChange* MCForcedFirstInteractionOperation::ApplyFinalStateBiasing(const G4BiasingProcessInterface* CallingProcess,
                                                                             const G4Track* Track,
                                                                             const G4Step* Step,
                                                                             G4bool& ForceBiasedFinalState)
{
  // true = Geant4 must not touch the track weight (our weight w goes to the CC line)
  ForceBiasedFinalState = true;

  // GetWrappedProcess: the real physics process inside Geant4's biasing wrapper
  G4VProcess* Process = CallingProcess->GetWrappedProcess();

  // Not armed (should not happen): plain analog interaction
  MCTrackInformation* Info = dynamic_cast<MCTrackInformation*>(Track->GetUserInformation());
  if (Info == nullptr || Info->IsForcedFirstInteractionPending() == false) {
    return Process->PostStepDoIt(*Track, *Step);
  }

  int ForcedID = Info->GetForcedFirstInteractionProcessID();

  // Case 1 (normal): the forced process is the one firing at x0
  if (GetGammaProcessID(Process->GetProcessName()) == ForcedID) {
    // GetCurrentInteractionLength: 1/mu_i in the current material (DBL_MAX if mu_i = 0)
    double Lambda = Process->GetCurrentInteractionLength();
    if (Lambda > 0.0 && Lambda < DBL_MAX) {
      // PostStepDoIt: the real Geant4 interaction (angles, energies, secondaries) - no bias here
      G4VParticleChange* ParticleChange = Process->PostStepDoIt(*Track, *Step);
      // Disarm: from now on everything is analog
      Info->SetForcedFirstInteractionDone(true);
      return ParticleChange;
    }

    // Case 2: mu_i = 0 at x0 (only by rounding on a boundary): nothing happens, continue analog, FAILED
    if (m_NFailed == 0) {
      mout<<"Forced first interaction: The forced process ("<<MCSource::GetForcedFirstInteractionAsString(ForcedID)
          <<") has a zero cross section at the sampled interaction point (E="<<Track->GetKineticEnergy()/CLHEP::keV
          <<" keV, material: "<<Track->GetMaterial()->GetName()<<")."<<endl
          <<"  Such primaries are simulated analog and are marked with \"FAILED\" in the CC line. This message is only shown once."<<endl;
    }
    m_NFailed++;
    Info->SetForcedFirstInteractionDone(false);
    m_ParticleChange.Initialize(*Track);
    return &m_ParticleChange;
  }

  // Case 3: another process fired (should never happen, all others are switched off): analog, FAILED
  if (m_NFailed == 0) {
    mout<<"Forced first interaction: Unexpected first interaction "<<Process->GetProcessName()
        <<" instead of "<<MCSource::GetForcedFirstInteractionAsString(ForcedID)<<"."<<endl
        <<"  Such primaries are simulated analog and are marked with \"FAILED\" in the CC line. This message is only shown once."<<endl;
  }
  m_NFailed++;
  Info->SetForcedFirstInteractionDone(false);
  return Process->PostStepDoIt(*Track, *Step);
}


/******************************************************************************
 * Not used: the occurrence biasing is done by MCForcedFirstInteractionFlight
 */
const G4VBiasingInteractionLaw* MCForcedFirstInteractionOperation::ProvideOccurenceBiasingInteractionLaw(const G4BiasingProcessInterface*,
                                                                                                         G4ForceCondition&)
{
  return nullptr;
}


/******************************************************************************
 * Not used: no non-physics biasing
 */
G4double MCForcedFirstInteractionOperation::DistanceToApplyOperation(const G4Track*,
                                                                     G4double,
                                                                     G4ForceCondition* Condition)
{
  *Condition = NotForced;
  return DBL_MAX;
}


/******************************************************************************
 * Not used: no non-physics biasing
 */
G4VParticleChange* MCForcedFirstInteractionOperation::GenerateBiasingFinalState(const G4Track*,
                                                                                const G4Step*)
{
  return nullptr;
}


/*
 * MCForcedFirstInteractionOperation.cc: the end...
 ******************************************************************************/
