#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Misc/Guid.h"
#include "EncounterInstance.generated.h"

// Forward declarations
class AMyCharacter;
class ANavigationSpace;
class AActor;
class AEncounter;
class USquadInstance;

// Delegate for reinforcement requests
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnReinforcementRequested, int32, SquadIndex, FName, SquadName);

// Delegate for encounter completion
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEncounterCompleted);

// Delegate for encounter failure
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEncounterFailed);

/**
 * Encounter state enum - tracks lifecycle of encounter
 */
UENUM(BlueprintType)
enum class EEncounterState : uint8
{
	Active      UMETA(DisplayName = "Active"),
	Complete    UMETA(DisplayName = "Complete"),
	Failed      UMETA(DisplayName = "Failed")
};

/**
 * UEncounterInstance - Represents a single encounter with NPCs
 * Tracks active NPCs, encounter state, player/target references, and spawn location
 */
UCLASS(BlueprintType)
class ADVANCEDLOCOMOTIONSYSTEMV_API UEncounterInstance : public UObject
{
	GENERATED_BODY()

public:
	UEncounterInstance();

	// --- Core Properties ---

	/** Unique identifier for this encounter */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	FGuid EncounterID;

	/** List of NPCs currently registered to this encounter */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	TArray<TObjectPtr<AMyCharacter>> ActiveNPCs;

	/** Runtime squad instances for this encounter */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	TArray<TObjectPtr<USquadInstance>> SquadInstances;

	/** Current state of the encounter */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	EEncounterState EncounterState;

	/** Primary player target for this encounter (can be nullptr for ambient encounters) */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<AActor> PlayerTarget;

	/** Navigation space defining the encounter area */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<ANavigationSpace> NavSpace;

	/** Original spawn location of the encounter */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	FVector SpawnLocation;

	/** Weak reference to the encounter actor that spawned this instance */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<AEncounter> SourceEncounter;

	/** Time when encounter was created */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	float CreationTime;

	/** Delegate fired when a squad requests reinforcements */
	UPROPERTY(BlueprintAssignable, Category = "Encounter")
	FOnReinforcementRequested OnReinforcementRequested;

	/** Delegate fired when encounter is completed (all NPCs defeated) */
	UPROPERTY(BlueprintAssignable, Category = "Encounter")
	FOnEncounterCompleted OnCompleted;

	/** Delegate fired when encounter fails (player defeated, etc.) */
	UPROPERTY(BlueprintAssignable, Category = "Encounter")
	FOnEncounterFailed OnFailed;

	// --- Methods ---

	/**
	 * Initialize the encounter instance with core data
	 * @param InNavSpace - Navigation space for this encounter
	 * @param InSpawnLocation - World location where encounter spawned
	 * @param InSourceEncounter - The AEncounter actor that created this instance
	 */
	void Initialize(ANavigationSpace* InNavSpace, const FVector& InSpawnLocation, AEncounter* InSourceEncounter);

	/**
	 * Register an NPC to this encounter
	 * @param NPC - The character to register
	 * @return true if successfully registered
	 */
	bool RegisterNPC(AMyCharacter* NPC);

	/**
	 * Unregister an NPC from this encounter
	 * @param NPC - The character to unregister
	 * @return true if successfully unregistered
	 */
	bool UnregisterNPC(AMyCharacter* NPC);

	/**
	 * Set the player target for this encounter
	 * @param Target - The player or target actor
	 */
	void SetPlayerTarget(AActor* Target);

	/**
	 * Update encounter state
	 * Called each frame to check win/loss conditions
	 * @param DeltaTime - Time since last update
	 */
	void UpdateEncounter(float DeltaTime);

	/**
	 * Mark encounter as complete
	 */
	void CompleteEncounter();

	/**
	 * Mark encounter as failed
	 */
	void FailEncounter();

	/**
	 * Check if encounter should be cleaned up
	 * @return true if encounter is finished and can be removed
	 */
	bool ShouldCleanup() const;

	/**
	 * Get number of active NPCs (excluding invalid/destroyed)
	 * @return Count of valid active NPCs
	 */
	int32 GetActiveNPCCount() const;

	/**
	 * Cleanup all references and prepare for destruction
	 */
	void Cleanup();

	/**
	 * Create squad instances from encounter's squad configuration
	 * @param SourceEncounter - AEncounter with Squads array configuration
	 */
	void CreateSquadInstances(AEncounter* InSourceEncounter);

	/**
	 * Get squad instance by index
	 * @param SquadIndex - Index of squad
	 * @return Squad instance or nullptr if not found
	 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	USquadInstance* GetSquadInstance(int32 SquadIndex) const;

	/**
	 * Get squad instance by name
	 * @param SquadName - Name of squad
	 * @return Squad instance or nullptr if not found
	 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	USquadInstance* GetSquadInstanceByName(FName SquadName) const;

	/**
	 * Register NPC to their assigned squad instance
	 * @param NPC - Character to register
	 * @return true if successfully registered to squad
	 */
	bool RegisterNPCToSquad(AMyCharacter* NPC);

	/**
	 * Unregister NPC from their squad instance
	 * @param NPC - Character to unregister
	 */
	void UnregisterNPCFromSquad(AMyCharacter* NPC);

private:
	/** Remove any invalid/destroyed NPCs from the active list */
	void PruneInvalidNPCs();

	/** Handle reinforcement requests from squads */
	UFUNCTION()
	void OnSquadRequestedReinforcements(int32 SquadIndex, FName SquadName);
};
