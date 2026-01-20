#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Misc/Guid.h"
#include "EncounterInstance.h"
#include "EncounterSubsystem.generated.h"

// Forward declarations
class AMyCharacter;
class UEncounterInstance;
class ANavigationSpace;
class AEncounter;

/**
 * UEncounterSubsystem - World subsystem managing all active encounters
 * Handles NPC registration, encounter lifecycle, and potential merging
 */
UCLASS()
class ADVANCEDLOCOMOTIONSYSTEMV_API UEncounterSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UEncounterSubsystem();

	// --- UWorldSubsystem Interface ---

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	// --- Core Encounter Management ---

	/**
	 * Create a new encounter instance
	 * Called by AEncounter.SpawnCharacters()
	 * @param NavSpace - Navigation space for encounter
	 * @param SpawnLocation - World location of spawn
	 * @param SourceEncounter - The encounter actor creating this instance
	 * @return GUID of created encounter instance
	 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	FGuid CreateEncounterInstance(ANavigationSpace* NavSpace, const FVector& SpawnLocation, AEncounter* SourceEncounter);

	/**
	 * Register an NPC to the encounter system
	 * Called when NPC enters aggro/combat state
	 * @param NPC - The character to register
	 * @param EncounterID - Optional specific encounter ID to register to
	 * @return true if successfully registered
	 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	bool RegisterNPC(AMyCharacter* NPC, FGuid EncounterID);

	/**
	 * Unregister an NPC from the encounter system
	 * Called when NPC dies or exits combat
	 * @param NPC - The character to unregister
	 * @return true if successfully unregistered
	 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	bool UnregisterNPC(AMyCharacter* NPC);

	/**
	 * Find or create encounter for an NPC based on proximity
	 * Used for dynamic encounter assignment when EncounterID is not known
	 * @param NPC - The character needing encounter assignment
	 * @return GUID of found or created encounter
	 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	FGuid FindOrCreateEncounter(AMyCharacter* NPC);

	/**
	 * Get encounter instance by GUID
	 * @param EncounterID - The encounter to retrieve
	 * @return Encounter instance or nullptr if not found
	 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	UEncounterInstance* GetEncounterInstance(const FGuid& EncounterID) const;

	/**
	 * Get the encounter GUID that an NPC is registered to
	 * @param NPC - The character to look up
	 * @param OutEncounterID - The encounter GUID if found
	 * @return true if NPC is registered to an encounter
	 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	bool GetNPCEncounter(AMyCharacter* NPC, FGuid& OutEncounterID) const;

	/**
	 * STUB: Merge two encounters into one
	 * Not implemented in initial version - placeholder for future
	 * @param EncounterA - First encounter ID
	 * @param EncounterB - Second encounter ID
	 * @return GUID of merged encounter (currently returns invalid GUID)
	 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	FGuid MergeEncounters(const FGuid& EncounterA, const FGuid& EncounterB);

	/**
	 * Manually complete an encounter
	 * @param EncounterID - The encounter to complete
	 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	void CompleteEncounter(const FGuid& EncounterID);

	/**
	 * Get all active encounters
	 * @return Array of all active encounter instances
	 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	TArray<UEncounterInstance*> GetAllActiveEncounters() const;

private:
	// --- Data Storage ---

	/** Map of GUID to encounter instances - UPROPERTY ensures GC doesn't destroy them */
	UPROPERTY()
	TMap<FGuid, TObjectPtr<UEncounterInstance>> ActiveEncounters;

	/** Map of NPC to their encounter GUID for quick lookup */
	UPROPERTY()
	TMap<TWeakObjectPtr<AActor>, FGuid> NPCToEncounter;

	// --- Internal Methods ---

	/**
	 * Tick function to update all active encounters
	 * Bound to FWorldDelegates::OnWorldPostActorTick
	 */
	void TickEncounters(UWorld* World, ELevelTick TickType, float DeltaTime);

	/**
	 * Cleanup finished encounters
	 * Removes encounters that have completed/failed and have no NPCs
	 */
	void CleanupFinishedEncounters();

	/**
	 * Remove an NPC from the lookup map
	 * @param NPC - The NPC to remove from tracking
	 */
	void RemoveNPCFromMap(AMyCharacter* NPC);

	/** Delegate handle for tick binding */
	FDelegateHandle TickDelegateHandle;
};
