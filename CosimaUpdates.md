# Cosima updates — Andrea Frassà

## Forced first interaction (`<Source>.ForceFirstInteraction COMP|PHOT|PAIR|RAYL`)

| Function | What it does now |
|---|---|
| `MCSource::SetForcedFirstInteraction` | Reads the type to force from the source file. |
| `MCSource::GetForcedFirstInteractionAsString` | Converts the forced type ID back to its name (COMP, PHOT, ...). |
| `MCParameterFile::Parse` | Accepts the `ForceFirstInteraction` keyword and checks it is used only with gammas and an EM physics list. |
| `MCParameterFile::UsesForcedFirstInteraction` | True if any source forces its first interaction. |
| `MCPhysicsList::Register` | Wraps all gamma processes with `G4GenericBiasingPhysics` when the mode is used. |
| `MCPhysicsList::ConstructProcess` | Keeps compt/phot/conv/Rayl as separate processes (Geant4 ≥ 10.5). |
| `MCDetectorConstruction::ConstructSDandField` | Attaches the biasing operator to all volumes. |
| `MCRun::GeneratePrimaries` | Tags the primaries of a forcing source with the type to force. |
| `MCTrackingAction::PreUserTrackingAction` | Arms the primary track if it carries the tag. |
| `MCTrackInformation::ArmForcedFirstInteraction` | Stores on the track which process to force. |
| `MCTrackInformation::SetForcedFirstInteractionPoint` | Stores the sampled distance and the weight. |
| `MCTrackInformation::SetForcedFirstInteractionDone` | Disarms the track after the forced interaction (weight 0 if it failed). |
| `MCSteppingAction::UserSteppingAction` | Uses the real process name behind `biasWrapper(...)` and writes the `CC ForcedFirstInteraction` line with the weight. |
| `MCForcedFirstInteractionOperator::StartTracking` | Samples the first interaction point and the weight of an armed primary. |
| `MCForcedFirstInteractionOperator::SampleFirstInteraction` | Walks the straight path through the geometry and collects μ_tot and μ_X per volume; vacuum (< 10⁻⁶ g/cm³) is skipped, so a photon crossing only vacuum is FAILED with w = 0. |
| `MCForcedFirstInteractionOperator::GetCrossSection` | Returns μ of one process in the current material from the Geant4 tables. |
| `MCForcedFirstInteractionOperator::ProposeOccurenceBiasingOperation` | During the flight: the forced process interacts at the sampled point, all others never. |
| `MCForcedFirstInteractionOperator::ProposeFinalStateBiasingOperation` | At the sampled point: hands over to the operation below. |
| `MCSampleForcedPoint` (`MCForcedFirstInteractionSampling.hh`) | Computes P_k and w = ΣP_k, picks the volume and inverts the exponential for the depth. |
| `MCForcedFirstInteractionOperation::ApplyFinalStateBiasing` | Runs the real Geant4 interaction of the forced process and disarms the track. |
| `MCForcedFirstInteractionOperation::GetGammaProcessID` | Maps Geant4 gamma process names to cosima process IDs. |
| `MCForcedFirstInteractionFlight::SetInteractionAt` / `SetNoInteraction` | Sets a process to interact at the remaining distance, or never. |
| `MCForcedFirstInteractionFlight::AlongMoveBy` | Reduces the remaining distance after each step. |
| `MCForcedFirstInteractionLaw::SampleInteractionLength` | Returns the remaining distance (forced process) or infinity (others). |
| `MCForcedFirstInteractionLaw::ComputeNonInteractionProbabilityAt` | Returns the physical exp(−μL), so the Geant4 track weight stays 1. |
| `MCPrimaryParticleInformation` (new class) | Carries the type to force from the source to the primary track. |

Example: `resource/examples/cosima/source/ForcedFirstInteraction.source`

## Energy window (`StoreEnergyWindow Emin Emax [detectors]`)

| Function | What it does now |
|---|---|
| `MCParameterFile::Parse` | Reads `StoreEnergyWindow` and `StoreEnergyWindowEarlyAbort`. |
| `MCDetectorConstruction::ConstructDetectors` | Checks that the named detectors exist. |
| `MCRun::GeneratePrimaries` | Adds each primary's energy to the event energy budget. |
| `MCSD::ReportDeposit` | Reports each stored deposit with its detector to the event. |
| `MC*SD::PostProcessHits` (all 6 detector types) | Call `ReportDeposit` for each deposit. |
| `MCEventAction::AddSensitiveDeposit` | Sums the counted deposit and aborts the event once it is above Emax. |
| `MCEventAction::AddEnergyWindowLoss` | Sums the energy that can no longer be counted and aborts once Emin can't be reached. |
| `MCEventAction::AddEnergyWindowPrimary` | Adds a primary to the energy budget (+1022 keV for positrons). |
| `MCEventAction::CheckEnergyWindowSecondary` | Switches the lower abort off when a particle that can release energy appears. |
| `MCEventAction::IsEnergyWindowDetector` | True if a detector counts for the window. |
| `MCEventAction::IsEnergyWindowSafeParticle` | True for gammas, e± and neutrinos. |
| `MCEventAction::AddIA` / `AddDepositPassiveMaterial` / `AddEnergyLoss` | Report escaped, absorbed and passive energy as loss. |
| `MCEventAction::EndOfEventAction` | Stores the event only if the deposit is inside the window; prints run statistics. |
| `MCSteppingAction::UserSteppingAction` | Checks new secondaries for the lower abort. |

Example: `resource/examples/cosima/source/EnergyWindow.source`
