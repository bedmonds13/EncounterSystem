#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "SquadTypes.h"
#include "SquadInstance.generated.h"

// Forward declarations
class AMyCharacter;
class UEncounterInstance;
class ANavigationSpace;
struct FFallbackStage;

// Squad event delegates
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSquadAllyDied, AActor*, DeadAlly);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSquadStateChanged, ESquadState, OldState, ESquadState, NewState);

// Fired when squad takes first damage after returning to Idle
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(
	FOnSquadInitialContact,
	AActor*, DamagedMember,        // Character who took damage
	AActor*, Instigator,           // Actor who caused damage
	FVector, DamageLocation,       // Location where damage occurred
	float, Damage,                 // Amount of damage taken
	AController*, InstigatedBy     // Controller of instigator
);

// Fired when tactical action completion threshold is reached
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnTacticalActionThresholdReached,
	ESquadState, TacticalState,    // State that was completed
	int32, CompletedCount,          // Number of members who completed
	int32, RequiredCount            // Number required to meet threshold
);

/**
 * FCombatStatus - Per-member combat state tracking
 */
USTRUCT(BlueprintType)
struct FCombatStatus
{
	GENERATED_BODY()

	/** Is this member alive? */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	bool bIsAlive = true;

	/** Is this member currently under fire? */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	bool bUnderFire = false;

	/** Health percentage (0.0-1.0) */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	float HealthPercent = 1.0f;

	/** Alert level (0=idle, 1=suspicious, 2=combat) */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	int32 AlertLevel = 0;

	/** Time since last damage received */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	float TimeSinceLastDamage = 0.0f;

	/** Last known enemy location */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	FVector LastKnownEnemyLocation = FVector::ZeroVector;
};

/**
 * FMovementQueueEntry - Represents a queued movement command
 */
USTRUCT(BlueprintType)
struct FMovementQueueEntry
{
	GENERATED_BODY()

	/** Character performing the movement */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	TWeakObjectPtr<AMyCharacter> Character;

	/** Target location to move to */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	FVector TargetLocation = FVector::ZeroVector;

	/** Movement priority (higher = more important) */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	int32 Priority = 0;

	/** Time when movement was queued */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	float QueueTime = 0.0f;

	/** Is this movement currently being executed? */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	bool bIsExecuting = false;
};

/**
 * USquadInstance - Runtime state for a single squad
 * Tracks squad members, positions, movement coordination, and combat status
 */
UCLASS(BlueprintType)
class ADVANCEDLOCOMOTIONSYSTEMV_API USquadInstance : public UObject
{
	GENERATED_BODY()

public:
	USquadInstance();

	// --- Core Properties ---

	/** Index of this squad within the encounter's Squads array */
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	int32 SquadIndex;

	/** Name identifier of this squad (from FEncounterSquadData::SquadName) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	FName SquadName;

	/** Members currently in this squad (weak references for safety) */
	UPROPERTY()
	TArray<TWeakObjectPtr<AMyCharacter>> SquadMembers;

	/** Reference back to parent encounter instance */
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	TObjectPtr<UEncounterInstance> ParentEncounter;

	/** Navigation spaces associated with this squad (multiple patrol areas) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	TArray<TObjectPtr<ANavigationSpace>> NavSpaces;

	// --- Squad Event Delegates ---

	/** Fired when a squad member dies */
	UPROPERTY(BlueprintAssignable, Category = "Squad|Events")
	FOnSquadAllyDied OnSquadAllyDied;

	/** Fired when squad state changes (for audio callouts, behavior tree updates, etc.) */
	UPROPERTY(BlueprintAssignable, Category = "Squad|Events")
	FOnSquadStateChanged OnSquadStateChanged;

	/** Fired when squad takes first damage after returning to Idle (initial contact) */
	UPROPERTY(BlueprintAssignable, Category = "Squad|Events")
	FOnSquadInitialContact OnSquadInitialContact;

	/** Fired when tactical action completion threshold is reached */
	UPROPERTY(BlueprintAssignable, Category = "Squad|Events")
	FOnTacticalActionThresholdReached OnTacticalActionThresholdReached;

	// --- Position Tracking ---

	/** Cached positions of squad members (updated each frame) */
	UPROPERTY()
	TMap<TWeakObjectPtr<AMyCharacter>, FVector> MemberPositions;

	/** Center of mass for the squad (average position) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Positions")
	FVector SquadCenterOfMass;

	// --- Movement Coordination ---

	/** Queue of pending movement commands */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Movement")
	TArray<FMovementQueueEntry> MovementQueue;

	/** Map of characters to their current movement destinations */
	UPROPERTY()
	TMap<TWeakObjectPtr<AMyCharacter>, FVector> ActiveMovements;

	// --- Combat Status ---

	/** Per-member combat status tracking */
	UPROPERTY()
	TMap<TWeakObjectPtr<AMyCharacter>, FCombatStatus> CombatStatusMap;

	/** Number of alive members */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Combat")
	int32 AliveCount;

	/** Number of members currently in combat */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Combat")
	int32 CombatCount;

	// --- Squad State ---

	/** Current tactical state of the squad */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|State")
	ESquadState CurrentSquadState;

	/** Time when current state was entered */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|State")
	float StateStartTime;

	/** How long to stay in tactical states (Advancing/Flanking) before reverting to InCombat (0 = indefinite, -1 = instant) */
	UPROPERTY(EditDefaultsOnly, Category = "Squad|State")
	float TacticalStateDuration = 10.0f;

	/** Has this squad been alerted since last Idle state? (resets when returning to Idle) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|State")
	bool bHasBeenAlertedSinceIdle = false;

	/** Time when squad entered Alerted state (for timeout transitions) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|State")
	float AlertedStateStartTime = 0.0f;

	/** Duration to stay in Alerted state before timeout (initialized from FEncounterSquadData) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|State")
	float AlertedStateDuration = 5.0f;

	/** Proximity radius for initial contact notifications (initialized from FEncounterSquadData) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Combat")
	float AlertNotificationRadius = 1500.0f;

	// --- Tactical Action Completion Tracking ---

	/** Completion threshold for tactical actions (0.01-1.0, e.g., 0.75 = 75% of squad must complete)
	 * When this percentage of alive squad members complete their tactical action (Retreating/Advancing/Regrouping),
	 * squad immediately exits the tactical state instead of waiting for timeout. Default 1.0 = all members must complete. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	float TacticalActionCompletionThreshold = 1.0f;

	/** Members who have completed their current tactical action (Retreating/Advancing/Regrouping)
	 * Tracked using TArray to avoid TWeakObjectPtr hashing issues. Reset when entering new tactical state. */
	UPROPERTY()
	TArray<TWeakObjectPtr<AMyCharacter>> MembersCompletedTacticalAction;

	// --- Initialization ---

	/**
	 * Initialize squad instance with core data
	 * @param InSquadIndex - Index in encounter's Squads array
	 * @param InSquadName - Squad identifier name
	 * @param InNavSpaces - Navigation spaces for this squad (multiple areas)
	 * @param InParentEncounter - Parent encounter instance
	 * @param InEnableFallback - Enable tactical fallback
	 * @param InFallbackStages - Array of fallback stages with retreat positions
	 * @param InEnableReinforcements - Enable reinforcement requests
	 * @param InReinforcementsPerDeath - How many to spawn per death
	 * @param InMaxTotalReinforcements - Maximum total reinforcements (0 = unlimited)
	 * @param InAlertNotificationRadius - Proximity radius for initial contact notifications
	 * @param InAlertedStateDuration - Duration to stay in Alerted state before timeout
	 * @param InTacticalActionCompletionThreshold - Completion threshold for tactical actions (0.01-1.0)
	 */
	void Initialize(
		int32 InSquadIndex,
		FName InSquadName,
		const TArray<TObjectPtr<ANavigationSpace>>& InNavSpaces,
		UEncounterInstance* InParentEncounter,
		bool InEnableFallback,
		const TArray<FFallbackStage>& InFallbackStages,
		bool InEnableReinforcements,
		int32 InReinforcementsPerDeath,
		int32 InMaxTotalReinforcements,
		float InAlertNotificationRadius,
		float InAlertedStateDuration,
		float InTacticalActionCompletionThreshold);

	// --- Member Management ---

	/**
	 * Register a character to this squad
	 * @param Character - Character to add
	 * @return true if successfully added
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad")
	bool RegisterMember(AMyCharacter* Character);

	/**
	 * Unregister a character from this squad
	 * @param Character - Character to remove
	 * @return true if successfully removed
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad")
	bool UnregisterMember(AMyCharacter* Character);

	/**
	 * Get all valid (non-null, alive) squad members
	 * @return Array of valid squad members
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	TArray<AMyCharacter*> GetValidMembers() const;

	/**
	 * Get count of valid squad members
	 * @return Number of valid members
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	int32 GetMemberCount() const;

	// --- Position Tracking ---

	/**
	 * Update cached positions for all squad members
	 * Called each frame by UpdateSquad()
	 */
	void UpdateMemberPositions();

	/**
	 * Get cached position of a specific member
	 * @param Character - Character to look up
	 * @param OutPosition - Position if found
	 * @return true if position found
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	bool GetMemberPosition(AMyCharacter* Character, FVector& OutPosition) const;

	/**
	 * Get all member positions as array
	 * @return Array of positions
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	TArray<FVector> GetAllMemberPositions() const;

	// --- Movement Coordination ---

	/**
	 * Queue a movement command for a squad member
	 * @param Character - Character to move
	 * @param TargetLocation - Where to move
	 * @param Priority - Movement priority (higher = more important)
	 * @return true if queued successfully
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad")
	bool QueueMovement(AMyCharacter* Character, const FVector& TargetLocation, int32 Priority = 0);

	/**
	 * Cancel queued movement for a character
	 * @param Character - Character to cancel movement for
	 * @return true if movement was cancelled
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad")
	bool CancelMovement(AMyCharacter* Character);

	/**
	 * Check if character has pending movement
	 * @param Character - Character to check
	 * @return true if movement is queued or active
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	bool HasPendingMovement(AMyCharacter* Character) const;

	/**
	 * Get destination for character if movement is active
	 * @param Character - Character to check
	 * @param OutDestination - Destination if found
	 * @return true if character has active movement
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	bool GetActiveMovementDestination(AMyCharacter* Character, FVector& OutDestination) const;

	/**
	 * Get all active movements (Blueprint-accessible)
	 * @return Map of characters to their movement destinations
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	TMap<AMyCharacter*, FVector> GetActiveMovements() const;

	/**
	 * Process movement queue (called each frame)
	 * Executes highest priority movements
	 */
	void ProcessMovementQueue();

	/**
	 * Check if a location is available (not occupied or targeted by another squad member)
	 * @param Location - Location to check
	 * @param MinDistance - Minimum distance to consider a location occupied (default 100cm)
	 * @param IgnoreCharacter - Optional character to ignore in the check (for re-queuing movement)
	 * @return true if location is available
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	bool IsLocationAvailable(const FVector& Location, float MinDistance = 100.0f, AMyCharacter* IgnoreCharacter = nullptr) const;

	/**
	 * Check if a location is currently occupied by a squad member
	 * @param Location - Location to check
	 * @param MinDistance - Minimum distance to consider occupied
	 * @param IgnoreCharacter - Optional character to ignore
	 * @return true if location is occupied
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	bool IsLocationOccupied(const FVector& Location, float MinDistance = 100.0f, AMyCharacter* IgnoreCharacter = nullptr) const;

	/**
	 * Check if a location is being targeted by another squad member's movement
	 * @param Location - Location to check
	 * @param MinDistance - Minimum distance to consider targeted
	 * @param IgnoreCharacter - Optional character to ignore
	 * @return true if location is targeted
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	bool IsLocationTargeted(const FVector& Location, float MinDistance = 100.0f, AMyCharacter* IgnoreCharacter = nullptr) const;

	// --- Combat Status ---

	/**
	 * Update combat status for a specific member
	 * @param Character - Member to update
	 * @param NewStatus - New combat status
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad")
	void UpdateMemberCombatStatus(AMyCharacter* Character, const FCombatStatus& NewStatus);

	/**
	 * Get combat status for a member
	 * @param Character - Member to query
	 * @param OutStatus - Combat status if found
	 * @return true if status found
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	bool GetMemberCombatStatus(AMyCharacter* Character, FCombatStatus& OutStatus) const;

	/**
	 * Mark member as taking damage
	 * @param Character - Member who took damage
	 * @param DamageAmount - Amount of damage
	 * @param DamageInstigator - Actor who caused damage
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad")
	void ReportMemberDamage(AMyCharacter* Character, float DamageAmount, AActor* DamageInstigator);

	/**
	 * Notify squad members within radius of initial contact
	 * Sets nearby members to AlertLevel 1 (suspicious)
	 * @param DamageLocation - Location where damage occurred
	 * @param Instigator - Actor who caused damage
	 * @param NotificationRadius - Radius to check for nearby members
	 */
	void NotifyNearbyMembersOfContact(
		const FVector& DamageLocation,
		AActor* Instigator,
		float NotificationRadius
	);

	/**
	 * Mark member as dead
	 * @param Character - Member who died
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad")
	void ReportMemberDeath(AMyCharacter* Character);

	/**
	 * Get members currently under fire
	 * @return Array of members under fire
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	TArray<AMyCharacter*> GetMembersUnderFire() const;

	/**
	 * Get members currently alive
	 * @return Array of alive members
	 */
	UFUNCTION(BlueprintPure, Category = "Squad")
	TArray<AMyCharacter*> GetAliveMembers() const;

	// --- Squad State ---

	/**
	 * Get current squad state
	 * @return Current squad tactical state
	 */
	UFUNCTION(BlueprintPure, Category = "Squad|State")
	ESquadState GetSquadState() const { return CurrentSquadState; }

	/**
	 * Check if squad is in a specific state
	 * @param State - State to check against
	 * @return true if squad is in the specified state
	 */
	UFUNCTION(BlueprintPure, Category = "Squad|State")
	bool IsInState(ESquadState State) const { return CurrentSquadState == State; }

	/**
	 * Manually set squad state (for Blueprint/BT control)
	 * @param NewState - New state to transition to
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad|State")
	void SetSquadState(ESquadState NewState);

	// --- Tactical Action Completion ---

	/**
	 * Report that a squad member has completed their current tactical action
	 * Called from behavior trees when member reaches retreat/advance/regroup position
	 * @param Character - Member who completed the tactical action
	 */
	UFUNCTION(BlueprintCallable, Category = "Squad|Tactics")
	void ReportMemberTacticalActionComplete(AMyCharacter* Character);

	/**
	 * Get percentage of alive members who completed their tactical action
	 * @return Completion percentage (0.0-1.0)
	 */
	UFUNCTION(BlueprintPure, Category = "Squad|Tactics")
	float GetTacticalActionCompletionPercentage() const;

	/**
	 * Check if squad has met the tactical action completion threshold
	 * @return true if enough members have completed to trigger early state exit
	 */
	UFUNCTION(BlueprintPure, Category = "Squad|Tactics")
	bool HasMetTacticalActionThreshold() const;

	/**
	 * Get all members who have completed their tactical action (for debugging)
	 * @return Array of members who reported completion and are still alive
	 */
	UFUNCTION(BlueprintPure, Category = "Squad|Tactics")
	TArray<AMyCharacter*> GetMembersWhoCompletedTacticalAction() const;

	// --- Update & Lifecycle ---

	/**
	 * Update squad state each frame
	 * @param DeltaTime - Time since last update
	 */
	void UpdateSquad(float DeltaTime);

	/**
	 * Clean up references when squad is being destroyed
	 */
	void Cleanup();

	// --- Squad Tactics ---

	/** Enable tactical fallback for this squad */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	bool bEnableFallback = true;

	/** Fallback stages defining retreat positions and thresholds */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	TArray<FFallbackStage> FallbackStages;

	/** Current fallback stage index (-1 = no fallback yet, 0+ = active stage) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	int32 CurrentFallbackStage = -1;

	/** Enable reinforcement requests */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	bool bEnableReinforcements = true;

	/** Number of reinforcements to spawn per death */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	int32 ReinforcementsPerDeath = 1;

	/** Maximum total reinforcements this squad can request (0 = unlimited) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	int32 MaxTotalReinforcements = 0;

	/** Total reinforcements spawned so far */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	int32 TotalReinforcementsSpawned = 0;

	/** Initial squad member count (set when squad is created) */
	UPROPERTY(BlueprintReadOnly, Category = "Squad|Tactics")
	int32 InitialMemberCount = 0;

	/** Request reinforcements for this squad */
	UFUNCTION(BlueprintCallable, Category = "Squad|Tactics")
	void RequestReinforcements();

	/** Trigger tactical fallback */
	UFUNCTION(BlueprintCallable, Category = "Squad|Tactics")
	void TriggerFallback();

	/** Check if squad should fallback based on casualties */
	bool ShouldTriggerFallback() const;

	/** Trigger squad advance (broadcasts OnSquadAdvance) */
	UFUNCTION(BlueprintCallable, Category = "Squad|Tactics")
	void TriggerAdvance();

	/** Trigger squad flank maneuver (broadcasts OnSquadFlank) */
	UFUNCTION(BlueprintCallable, Category = "Squad|Tactics")
	void TriggerFlank();

private:
	/** Called when a squad member dies (bound to HealthComponent::OnDeath) */
	UFUNCTION()
	void OnMemberDeath(AActor* Killer);

	/** Called when a squad member's HealthComponent takes damage */
	UFUNCTION()
	void OnMemberDamageTaken(AActor* DamagedActor, float Damage, AActor* DamageCauser, AController* InstigatedBy);

	/** Remove invalid/destroyed members from tracking */
	void PruneInvalidMembers();

	/** Recalculate squad center of mass */
	void RecalculateSquadCenter();

	/** Update combat counts (alive, in combat, etc.) */
	void UpdateCombatCounts();

	/** Reset tactical action completion tracking (called when entering new tactical state) */
	void ResetTacticalActionTracking();

	/** Remove invalid/dead members from tactical action completion tracking */
	void PruneCompletedMembersTracking();
};
