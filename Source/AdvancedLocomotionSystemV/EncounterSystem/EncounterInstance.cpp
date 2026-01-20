#include "EncounterInstance.h"
#include "../MyCharacter.h"
#include "NavigationSpace.h"
#include "Encounter.h"
#include "SquadInstance.h"

UEncounterInstance::UEncounterInstance()
{
	EncounterState = EEncounterState::Active;
	CreationTime = 0.0f;
	SpawnLocation = FVector::ZeroVector;
}

void UEncounterInstance::Initialize(ANavigationSpace* InNavSpace, const FVector& InSpawnLocation, AEncounter* InSourceEncounter)
{
	// Generate unique ID
	EncounterID = FGuid::NewGuid();

	// Set initial state
	EncounterState = EEncounterState::Active;

	// Store references
	NavSpace = InNavSpace;
	SpawnLocation = InSpawnLocation;
	SourceEncounter = InSourceEncounter;

	// Store creation time for tracking
	if (UWorld* World = GetWorld())
	{
		CreationTime = World->GetTimeSeconds();
	}

	// Bind to reinforcement request delegate
	OnReinforcementRequested.AddDynamic(this, &UEncounterInstance::OnSquadRequestedReinforcements);
}

bool UEncounterInstance::RegisterNPC(AMyCharacter* NPC)
{
	if (!NPC || !IsValid(NPC))
	{
		return false;
	}

	// Check if already registered
	for (const TObjectPtr<AMyCharacter>& ExistingNPC : ActiveNPCs)
	{
		if (ExistingNPC && ExistingNPC == NPC)
		{
			return false; // Already registered
		}
	}

	ActiveNPCs.Add(NPC);

	// Register NPC to their assigned squad if they have one
	if (NPC->IsInSquad())
	{
		RegisterNPCToSquad(NPC);
	}

	return true;
}

bool UEncounterInstance::UnregisterNPC(AMyCharacter* NPC)
{
	if (!NPC)
	{
		return false;
	}

	// Unregister from squad if assigned to one
	if (NPC->IsInSquad())
	{
		UnregisterNPCFromSquad(NPC);
	}

	int32 RemovedCount = ActiveNPCs.RemoveAll([NPC](const TObjectPtr<AMyCharacter>& NPCPtr)
	{
		return NPCPtr && NPCPtr == NPC;
	});

	return RemovedCount > 0;
}

void UEncounterInstance::SetPlayerTarget(AActor* Target)
{
	PlayerTarget = Target;
}

void UEncounterInstance::UpdateEncounter(float DeltaTime)
{
	// Remove destroyed NPCs
	PruneInvalidNPCs();

	// Update all squad instances
	for (USquadInstance* Squad : SquadInstances)
	{
		if (Squad)
		{
			Squad->UpdateSquad(DeltaTime);
		}
	}

	// Check if encounter should end
	if (EncounterState == EEncounterState::Active)
	{
		if (GetActiveNPCCount() == 0)
		{
			// All NPCs defeated - complete encounter
			CompleteEncounter();
		}
	}
}

void UEncounterInstance::CompleteEncounter()
{
	if (EncounterState == EEncounterState::Active)
	{
		EncounterState = EEncounterState::Complete;
		UE_LOG(LogTemp, Log, TEXT("Encounter %s completed"), *EncounterID.ToString());

		// Broadcast completion event
		OnCompleted.Broadcast();
	}
}

void UEncounterInstance::FailEncounter()
{
	if (EncounterState == EEncounterState::Active)
	{
		EncounterState = EEncounterState::Failed;
		UE_LOG(LogTemp, Log, TEXT("Encounter %s failed"), *EncounterID.ToString());

		// Broadcast failure event
		OnFailed.Broadcast();
	}
}

bool UEncounterInstance::ShouldCleanup() const
{
	// Cleanup if encounter is finished AND all NPCs are gone
	return (EncounterState != EEncounterState::Active) && (GetActiveNPCCount() == 0);
}

int32 UEncounterInstance::GetActiveNPCCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<AMyCharacter>& NPCPtr : ActiveNPCs)
	{
		if (IsValid(NPCPtr))
		{
			Count++;
		}
	}
	return Count;
}

void UEncounterInstance::Cleanup()
{
	// Cleanup all squad instances
	for (USquadInstance* Squad : SquadInstances)
	{
		if (Squad)
		{
			Squad->Cleanup();
		}
	}
	SquadInstances.Empty();

	ActiveNPCs.Empty();
	PlayerTarget = nullptr;
	NavSpace = nullptr;
	SourceEncounter = nullptr;
}

void UEncounterInstance::CreateSquadInstances(AEncounter* InSourceEncounter)
{
	if (!InSourceEncounter)
	{
		UE_LOG(LogTemp, Error, TEXT("UEncounterInstance::CreateSquadInstances - Null source encounter"));
		return;
	}

	// Clear existing squad instances
	SquadInstances.Empty();

	// Create a squad instance for each squad configuration
	for (int32 i = 0; i < InSourceEncounter->Squads.Num(); i++)
	{
		const FEncounterSquadData& SquadData = InSourceEncounter->Squads[i];

		// Validate squad data
		if (!SquadData.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::CreateSquadInstances - Squad[%d] '%s' has invalid data, skipping"),
			       i, *SquadData.SquadName.ToString());
			continue;
		}

		// Create new squad instance
		USquadInstance* NewSquad = NewObject<USquadInstance>(this);
		if (NewSquad)
		{
			// Initialize squad with data from configuration (including tactical and alert settings)
			NewSquad->Initialize(
				i,
				SquadData.SquadName,
				SquadData.NavSpaces,
				this,
				SquadData.bEnableFallback,
				SquadData.FallbackStages,
				SquadData.bEnableReinforcements,
				SquadData.ReinforcementsPerDeath,
				SquadData.MaxTotalReinforcements,
				SquadData.AlertNotificationRadius,
				SquadData.AlertedStateDuration,
				SquadData.TacticalActionCompletionThreshold
			);
			SquadInstances.Add(NewSquad);

			UE_LOG(LogTemp, Log, TEXT("UEncounterInstance::CreateSquadInstances - Created squad[%d] '%s' with %d NavSpaces"),
			       i, *SquadData.SquadName.ToString(),
			       SquadData.NavSpaces.Num());
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("UEncounterInstance::CreateSquadInstances - Failed to create squad instance for '%s'"),
			       *SquadData.SquadName.ToString());
		}
	}

	UE_LOG(LogTemp, Log, TEXT("UEncounterInstance::CreateSquadInstances - Created %d squad instances from %d squad configurations"),
	       SquadInstances.Num(), InSourceEncounter->Squads.Num());
}

USquadInstance* UEncounterInstance::GetSquadInstance(int32 SquadIndex) const
{
	if (SquadInstances.IsValidIndex(SquadIndex))
	{
		return SquadInstances[SquadIndex];
	}
	return nullptr;
}

USquadInstance* UEncounterInstance::GetSquadInstanceByName(FName SquadName) const
{
	for (USquadInstance* Squad : SquadInstances)
	{
		if (Squad && Squad->SquadName == SquadName)
		{
			return Squad;
		}
	}
	return nullptr;
}

bool UEncounterInstance::RegisterNPCToSquad(AMyCharacter* NPC)
{
	if (!NPC)
	{
		UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::RegisterNPCToSquad - Null NPC"));
		return false;
	}

	// Check if NPC has a valid squad assignment
	int32 SquadIndex = NPC->GetSquadIndex();
	if (SquadIndex < 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::RegisterNPCToSquad - NPC %s has invalid squad index %d"),
		       *NPC->GetName(), SquadIndex);
		return false;
	}

	// Get the squad instance
	USquadInstance* Squad = GetSquadInstance(SquadIndex);
	if (!Squad)
	{
		UE_LOG(LogTemp, Error, TEXT("UEncounterInstance::RegisterNPCToSquad - No squad found at index %d for NPC %s"),
		       SquadIndex, *NPC->GetName());
		return false;
	}

	// Verify squad name matches (for debugging/validation)
	if (Squad->SquadName != NPC->GetSquadName())
	{
		UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::RegisterNPCToSquad - Squad name mismatch for NPC %s. Expected '%s', got '%s'"),
		       *NPC->GetName(), *Squad->SquadName.ToString(), *NPC->GetSquadName().ToString());
	}

	// Register to squad
	bool bSuccess = Squad->RegisterMember(NPC);
	if (bSuccess)
	{
		UE_LOG(LogTemp, Log, TEXT("UEncounterInstance::RegisterNPCToSquad - Successfully registered %s to squad[%d] '%s'"),
		       *NPC->GetName(), SquadIndex, *Squad->SquadName.ToString());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::RegisterNPCToSquad - Failed to register %s to squad[%d] '%s'"),
		       *NPC->GetName(), SquadIndex, *Squad->SquadName.ToString());
	}

	return bSuccess;
}

void UEncounterInstance::UnregisterNPCFromSquad(AMyCharacter* NPC)
{
	if (!NPC)
	{
		UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::UnregisterNPCFromSquad - Null NPC"));
		return;
	}

	// Get squad index from NPC
	int32 SquadIndex = NPC->GetSquadIndex();
	if (SquadIndex < 0)
	{
		// NPC is not assigned to a squad, nothing to unregister
		return;
	}

	// Get the squad instance
	USquadInstance* Squad = GetSquadInstance(SquadIndex);
	if (!Squad)
	{
		UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::UnregisterNPCFromSquad - No squad found at index %d for NPC %s"),
		       SquadIndex, *NPC->GetName());
		return;
	}

	// Unregister from squad
	bool bSuccess = Squad->UnregisterMember(NPC);
	if (bSuccess)
	{
		UE_LOG(LogTemp, Log, TEXT("UEncounterInstance::UnregisterNPCFromSquad - Successfully unregistered %s from squad[%d] '%s'"),
		       *NPC->GetName(), SquadIndex, *Squad->SquadName.ToString());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::UnregisterNPCFromSquad - NPC %s was not found in squad[%d] '%s'"),
		       *NPC->GetName(), SquadIndex, *Squad->SquadName.ToString());
	}
}

void UEncounterInstance::PruneInvalidNPCs()
{
	ActiveNPCs.RemoveAll([](const TObjectPtr<AMyCharacter>& NPCPtr)
	{
		return !IsValid(NPCPtr);
	});
}

void UEncounterInstance::OnSquadRequestedReinforcements(int32 SquadIndex, FName SquadName)
{
	UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::OnSquadRequestedReinforcements - Reinforcement request received for squad[%d] '%s'"),
		SquadIndex, *SquadName.ToString());

	// Validate source encounter exists
	if (!SourceEncounter)
	{
		UE_LOG(LogTemp, Error, TEXT("UEncounterInstance::OnSquadRequestedReinforcements - No source encounter reference"));
		return;
	}

	// Get the squad instance to access reinforcement settings
	USquadInstance* Squad = GetSquadInstance(SquadIndex);
	if (!Squad)
	{
		UE_LOG(LogTemp, Error, TEXT("UEncounterInstance::OnSquadRequestedReinforcements - Squad[%d] not found"), SquadIndex);
		return;
	}

	// Get number to spawn from squad settings
	int32 NumToSpawn = Squad->ReinforcementsPerDeath;

	// Check if we'd exceed max reinforcements
	if (Squad->MaxTotalReinforcements > 0)
	{
		int32 RemainingAllowed = Squad->MaxTotalReinforcements - Squad->TotalReinforcementsSpawned;
		if (RemainingAllowed <= 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("UEncounterInstance::OnSquadRequestedReinforcements - Squad has reached max reinforcements"));
			return;
		}
		NumToSpawn = FMath::Min(NumToSpawn, RemainingAllowed);
	}

	// Call the encounter's spawn reinforcements method
	int32 NumSpawned = SourceEncounter->SpawnReinforcements(SquadIndex, NumToSpawn);

	// Track total reinforcements spawned
	Squad->TotalReinforcementsSpawned += NumSpawned;

	UE_LOG(LogTemp, Log, TEXT("UEncounterInstance::OnSquadRequestedReinforcements - Spawned %d reinforcements for squad[%d] '%s' (Total: %d/%d)"),
		NumSpawned, SquadIndex, *SquadName.ToString(), Squad->TotalReinforcementsSpawned,
		Squad->MaxTotalReinforcements > 0 ? Squad->MaxTotalReinforcements : -1);
}
