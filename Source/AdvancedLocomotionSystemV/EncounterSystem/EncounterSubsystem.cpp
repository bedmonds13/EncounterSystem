#include "EncounterSubsystem.h"
#include "../MyCharacter.h"
#include "NavigationSpace.h"
#include "Encounter.h"
#include "Engine/World.h"

UEncounterSubsystem::UEncounterSubsystem()
{
}

void UEncounterSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UE_LOG(LogTemp, Log, TEXT("UEncounterSubsystem initialized for world: %s"),
		*GetWorld()->GetName());

	// Bind tick delegate
	TickDelegateHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(
		this, &UEncounterSubsystem::TickEncounters);
}

void UEncounterSubsystem::Deinitialize()
{
	// Unbind tick delegate
	FWorldDelegates::OnWorldPostActorTick.Remove(TickDelegateHandle);

	// Cleanup all encounters
	for (auto& EncounterPair : ActiveEncounters)
	{
		if (EncounterPair.Value)
		{
			EncounterPair.Value->Cleanup();
		}
	}

	ActiveEncounters.Empty();
	NPCToEncounter.Empty();

	UE_LOG(LogTemp, Log, TEXT("UEncounterSubsystem deinitialized"));

	Super::Deinitialize();
}

void UEncounterSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// Optional: Any additional setup when gameplay starts
}

FGuid UEncounterSubsystem::CreateEncounterInstance(
	ANavigationSpace* NavSpace,
	const FVector& SpawnLocation,
	AEncounter* SourceEncounter)
{
	if (!NavSpace)
	{
		UE_LOG(LogTemp, Warning, TEXT("CreateEncounterInstance: NavSpace is null"));
		return FGuid();
	}

	// Create new encounter instance as outer of this subsystem
	UEncounterInstance* NewEncounter = NewObject<UEncounterInstance>(
		this,
		UEncounterInstance::StaticClass()
	);

	if (!NewEncounter)
	{
		UE_LOG(LogTemp, Error, TEXT("Failed to create UEncounterInstance"));
		return FGuid();
	}

	// Initialize the instance
	NewEncounter->Initialize(NavSpace, SpawnLocation, SourceEncounter);

	// Create squad instances from the source encounter configuration
	if (SourceEncounter)
	{
		NewEncounter->CreateSquadInstances(SourceEncounter);
	}

	// Store in map
	ActiveEncounters.Add(NewEncounter->EncounterID, NewEncounter);

	UE_LOG(LogTemp, Log, TEXT("Created encounter instance: %s at location: %s"),
		*NewEncounter->EncounterID.ToString(),
		*SpawnLocation.ToString());

	return NewEncounter->EncounterID;
}

bool UEncounterSubsystem::RegisterNPC(AMyCharacter* NPC, FGuid EncounterID)
{
	if (!NPC)
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterNPC: NPC is null"));
		return false;
	}

	// Check if GUID is valid
	if (!EncounterID.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterNPC: Invalid encounter GUID"));
		return false;
	}

	// Find the encounter
	TObjectPtr<UEncounterInstance>* FoundEncounter = ActiveEncounters.Find(EncounterID);
	if (!FoundEncounter || !(*FoundEncounter))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterNPC: Encounter %s not found"),
			*EncounterID.ToString());
		return false;
	}

	// Check if NPC is already registered elsewhere
	FGuid ExistingEncounterID;
	if (GetNPCEncounter(NPC, ExistingEncounterID))
	{
		if (ExistingEncounterID == EncounterID)
		{
			// Already registered to this encounter
			return true;
		}
		else
		{
			// Unregister from previous encounter
			UnregisterNPC(NPC);
		}
	}

	// Register to encounter instance
	if ((*FoundEncounter)->RegisterNPC(NPC))
	{
		// Add to lookup map
		NPCToEncounter.Add(NPC, EncounterID);

		UE_LOG(LogTemp, Log, TEXT("Registered NPC %s to encounter %s"),
			*NPC->GetName(),
			*EncounterID.ToString());

		return true;
	}

	return false;
}

bool UEncounterSubsystem::UnregisterNPC(AMyCharacter* NPC)
{
	if (!NPC)
	{
		return false;
	}

	// Find which encounter this NPC belongs to
	FGuid EncounterID;
	if (!GetNPCEncounter(NPC, EncounterID))
	{
		return false; // Not registered
	}

	// Find the encounter instance
	TObjectPtr<UEncounterInstance>* FoundEncounter = ActiveEncounters.Find(EncounterID);
	if (FoundEncounter && (*FoundEncounter))
	{
		(*FoundEncounter)->UnregisterNPC(NPC);
	}

	// Remove from map
	RemoveNPCFromMap(NPC);

	UE_LOG(LogTemp, Log, TEXT("Unregistered NPC %s from encounter %s"),
		*NPC->GetName(),
		*EncounterID.ToString());

	return true;
}

FGuid UEncounterSubsystem::FindOrCreateEncounter(AMyCharacter* NPC)
{
	if (!NPC)
	{
		return FGuid();
	}

	// TODO: Implement proximity-based encounter finding
	// For now, just return invalid GUID
	UE_LOG(LogTemp, Warning, TEXT("FindOrCreateEncounter not fully implemented yet"));
	return FGuid();
}

UEncounterInstance* UEncounterSubsystem::GetEncounterInstance(const FGuid& EncounterID) const
{
	const TObjectPtr<UEncounterInstance>* FoundEncounter = ActiveEncounters.Find(EncounterID);
	if (FoundEncounter && (*FoundEncounter))
	{
		return *FoundEncounter;
	}
	return nullptr;
}

bool UEncounterSubsystem::GetNPCEncounter(AMyCharacter* NPC, FGuid& OutEncounterID) const
{
	if (!NPC)
	{
		return false;
	}

	const FGuid* FoundGuid = NPCToEncounter.Find(NPC);
	if (FoundGuid && FoundGuid->IsValid())
	{
		OutEncounterID = *FoundGuid;
		return true;
	}

	return false;
}

FGuid UEncounterSubsystem::MergeEncounters(const FGuid& EncounterA, const FGuid& EncounterB)
{
	// STUB: Not implemented yet
	UE_LOG(LogTemp, Warning, TEXT("MergeEncounters is not yet implemented"));
	return FGuid(); // Return invalid GUID
}

void UEncounterSubsystem::CompleteEncounter(const FGuid& EncounterID)
{
	UEncounterInstance* Encounter = GetEncounterInstance(EncounterID);
	if (Encounter)
	{
		Encounter->CompleteEncounter();
	}
}

TArray<UEncounterInstance*> UEncounterSubsystem::GetAllActiveEncounters() const
{
	TArray<UEncounterInstance*> Result;
	for (const auto& EncounterPair : ActiveEncounters)
	{
		if (EncounterPair.Value)
		{
			Result.Add(EncounterPair.Value);
		}
	}
	return Result;
}

void UEncounterSubsystem::TickEncounters(UWorld* World, ELevelTick TickType, float DeltaTime)
{
	// Only process for our world
	if (World != GetWorld())
	{
		return;
	}

	// Update all active encounters
	for (auto& EncounterPair : ActiveEncounters)
	{
		if (EncounterPair.Value)
		{
			EncounterPair.Value->UpdateEncounter(DeltaTime);
		}
	}

	// Cleanup finished encounters
	CleanupFinishedEncounters();
}

void UEncounterSubsystem::CleanupFinishedEncounters()
{
	TArray<FGuid> EncountersToRemove;

	// Find encounters ready for cleanup
	for (auto& EncounterPair : ActiveEncounters)
	{
		if (EncounterPair.Value && EncounterPair.Value->ShouldCleanup())
		{
			EncountersToRemove.Add(EncounterPair.Key);
		}
	}

	// Remove encounters
	for (const FGuid& EncounterID : EncountersToRemove)
	{
		TObjectPtr<UEncounterInstance>* FoundEncounter = ActiveEncounters.Find(EncounterID);
		if (FoundEncounter && (*FoundEncounter))
		{
			(*FoundEncounter)->Cleanup();
		}

		ActiveEncounters.Remove(EncounterID);

		UE_LOG(LogTemp, Log, TEXT("Cleaned up encounter: %s"),
			*EncounterID.ToString());
	}

	// Clean up NPCToEncounter map of stale entries
	TArray<TWeakObjectPtr<AActor>> NPCsToRemove;
	for (auto& NPCPair : NPCToEncounter)
	{
		if (!NPCPair.Key.IsValid() || !ActiveEncounters.Contains(NPCPair.Value))
		{
			NPCsToRemove.Add(NPCPair.Key);
		}
	}

	for (const TWeakObjectPtr<AActor>& NPC : NPCsToRemove)
	{
		NPCToEncounter.Remove(NPC);
	}
}

void UEncounterSubsystem::RemoveNPCFromMap(AMyCharacter* NPC)
{
	if (NPC)
	{
		NPCToEncounter.Remove(NPC);
	}
}
