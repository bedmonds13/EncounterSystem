#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../MyCharacter.h"
#include "NavigationSpace.h"
#include "EncounterCharacterData.h"
#include "PatrolSpline.h"
#include "Misc/Guid.h"
#include "Encounter.generated.h"

/**
 * FCharacterSpawnEntry - Defines a character type and amount to spawn
 * Allows specifying multiple instances of the same character type
 */
USTRUCT(BlueprintType)
struct FCharacterSpawnEntry
{
	GENERATED_BODY()

	/** Character data asset defining what to spawn */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter")
	TObjectPtr<UEncounterCharacterData> CharacterData;

	/** How many of this character type to spawn */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter", meta = (ClampMin = "1", UIMin = "1"))
	int32 Amount = 1;

	/** OPTIONAL: Patrol spline for this character type
	 * If set, characters will spawn at the first spline point instead of NavSpace locations
	 * and will have access to patrol route data for behavior trees
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Patrol")
	TObjectPtr<APatrolSpline> PatrolSpline;

	/** Constructor */
	FCharacterSpawnEntry()
		: CharacterData(nullptr)
		, Amount(1)
		, PatrolSpline(nullptr)
	{}

	/** Validation check */
	bool IsValid() const
	{
		return CharacterData != nullptr && CharacterData->IsValid() && Amount > 0;
	}
};

/**
 * FFallbackStage - Defines a single fallback/retreat stage
 * Squads can have multiple stages, retreating progressively through defensive positions
 */
USTRUCT(BlueprintType)
struct FFallbackStage
{
	GENERATED_BODY()

	/** Casualty threshold to trigger this fallback stage (0.0-1.0, e.g., 0.3 = 30% casualties) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fallback")
	float CasualtyThreshold = 0.5f;

	/** Navigation spaces to retreat to when this stage is triggered (multiple areas) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fallback")
	TArray<TObjectPtr<ANavigationSpace>> RetreatNavSpaces;

	/** Allow reinforcement requests during this fallback stage */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fallback")
	bool bAllowReinforcementsAtThisStage = true;

	/** Optional name for this fallback stage (for debugging/logging) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fallback")
	FName StageName = NAME_None;

	FFallbackStage()
		: CasualtyThreshold(0.5f)
		, bAllowReinforcementsAtThisStage(true)
		, StageName(NAME_None)
	{}

	bool IsValid() const
	{
		// Must have at least one retreat space
		if (RetreatNavSpaces.Num() == 0)
		{
			return false;
		}

		// All retreat NavSpaces must be valid (non-null)
		for (const TObjectPtr<ANavigationSpace>& NavSpace : RetreatNavSpaces)
		{
			if (!NavSpace)
			{
				return false;
			}
		}

		// Casualty threshold must be valid
		return CasualtyThreshold >= 0.0f && CasualtyThreshold <= 1.0f;
	}
};

/**
 * FEncounterSquadData - Defines a squad within an encounter
 * Each squad has its own character composition and navigation space
 */
USTRUCT(BlueprintType)
struct FEncounterSquadData
{
	GENERATED_BODY()

	/** Unique name identifier for this squad (e.g., "Alpha", "Bravo", "Patrol_01") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	FName SquadName;

	/** List of character types and quantities to spawn in this squad */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	TArray<FCharacterSpawnEntry> CharactersToSpawn;

	/** Navigation spaces where this squad spawns and patrols (multiple areas) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	TArray<TObjectPtr<ANavigationSpace>> NavSpaces;

	// --- Tactical Response Settings ---

	/** Enable tactical fallback for this squad when casualties are high */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|Tactics")
	bool bEnableFallback = true;

	/** Fallback stages (ordered by casualty threshold, lowest to highest)
	 * Squad will progressively retreat through these positions as casualties mount
	 * Example: Stage 1 at 25% casualties, Stage 2 at 50%, Stage 3 at 75%
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|Tactics", meta = (EditCondition = "bEnableFallback"))
	TArray<FFallbackStage> FallbackStages;

	/** Enable reinforcement requests when squad members die */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|Tactics")
	bool bEnableReinforcements = true;

	/** Number of reinforcements to spawn per death (0 = disabled) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|Tactics", meta = (ClampMin = "0", EditCondition = "bEnableReinforcements"))
	int32 ReinforcementsPerDeath = 1;

	/** Maximum total reinforcements this squad can request (0 = unlimited) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|Tactics", meta = (ClampMin = "0", EditCondition = "bEnableReinforcements"))
	int32 MaxTotalReinforcements = 0;

	// --- Alert System Settings ---

	/** Proximity radius for initial contact alert notifications (units, 1500 = ~15 meters) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|Alert System", meta = (ClampMin = "0"))
	float AlertNotificationRadius = 1500.0f;

	/** Duration to stay in Alerted state before auto-timeout to Idle (seconds, 0 = indefinite) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|Alert System", meta = (ClampMin = "0"))
	float AlertedStateDuration = 5.0f;

	/** Completion threshold for tactical actions (0.01-1.0, e.g., 0.75 = 75% of squad must complete)
	 * When this percentage of alive squad members complete their tactical action (Retreating/Advancing/Regrouping),
	 * squad immediately exits the tactical state instead of waiting for timeout.
	 * Default 1.0 = all members must complete before early exit. Minimum 0.01 to prevent instant transitions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|Tactics", meta = (ClampMin = "0.01", ClampMax = "1.0", UIMin = "0.01", UIMax = "1.0"))
	float TacticalActionCompletionThreshold = 1.0f;

	/** Constructor */
	FEncounterSquadData()
		: SquadName(NAME_None)
		, bEnableFallback(true)
		, bEnableReinforcements(true)
		, ReinforcementsPerDeath(1)
		, MaxTotalReinforcements(0)
		, AlertNotificationRadius(1500.0f)
		, AlertedStateDuration(5.0f)
		, TacticalActionCompletionThreshold(1.0f)
	{}

	/** Validation check */
	bool IsValid() const
	{
		// Must have characters and at least one NavSpace
		if (CharactersToSpawn.Num() == 0 || NavSpaces.Num() == 0)
		{
			return false;
		}

		// All NavSpaces must be valid (non-null)
		for (const TObjectPtr<ANavigationSpace>& NavSpace : NavSpaces)
		{
			if (!NavSpace)
			{
				return false;
			}
		}

		// Validate character entries
		for (const FCharacterSpawnEntry& Entry : CharactersToSpawn)
		{
			if (!Entry.IsValid())
			{
				return false;
			}
		}

		return true;
	}

	/** Get total character count for this squad */
	int32 GetTotalCharacterCount() const
	{
		int32 Total = 0;
		for (const FCharacterSpawnEntry& Entry : CharactersToSpawn)
		{
			Total += Entry.Amount;
		}
		return Total;
	}
};

// Encounter event delegates
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEncounterCompletedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEncounterFailedDelegate);

UCLASS()
class ADVANCEDLOCOMOTIONSYSTEMV_API AEncounter : public AActor
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	AEncounter();

	/** NEW SYSTEM: Squad-based organization with dedicated nav spaces */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Squads")
	TArray<FEncounterSquadData> Squads;

private:
	/** DEPRECATED: Use Squads array instead. Kept for backward compatibility during migration only. */
	UPROPERTY()
	TArray<TObjectPtr<UEncounterCharacterData>> CharactersToSpawn_DEPRECATED;

	/** DEPRECATED: Use NavigationSpace in each squad instead. Kept for backward compatibility during migration only. */
	UPROPERTY()
	ANavigationSpace* NavSpace_DEPRECATED;

public:

	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	TArray<FVector> NavPoints;

	/** GUID of the encounter instance in the subsystem */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	FGuid EncounterInstanceID;

	/** Event fired when this encounter is completed (all NPCs defeated) */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events")
	FOnEncounterCompletedDelegate OnEncounterCompleted;

	/** Event fired when this encounter fails (player defeated, etc.) */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events")
	FOnEncounterFailedDelegate OnEncounterFailed;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	// Called when constructing in editor or at runtime
	virtual void OnConstruction(const FTransform& Transform) override;

public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;

#if WITH_EDITOR
	// Allow this actor to tick in editor viewports (not just during PIE)
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
#endif


	UFUNCTION(BlueprintCallable)
	void SpawnCharacters();

	/** Spawn reinforcements for a specific squad
	 * @param SquadIndex - Index of the squad to reinforce
	 * @param Count - Number of characters to spawn (0 = spawn all characters from squad config again)
	 * @return Number of characters actually spawned
	 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	int32 SpawnReinforcements(int32 SquadIndex, int32 Count = 1);

	/*
	UFUNCTION(BlueprintCallable)
		void SpawnNavSpaces();
	*/

	void AddNavPoint(FVector NewPoint);
	void RemoveNavPoint(FVector NewPoint);

	/** Check if encounter is using deprecated flat-list system vs new squad system */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	bool IsUsingDeprecatedSystem() const;

	/** Migrate deprecated properties to squad system at runtime (called automatically) */
	void MigrateDeprecatedPropertiesToSquads();

	/** Validate all squads have valid data */
	bool ValidateSquads(TArray<FString>& OutErrors) const;

	/** Get total character count across all squads */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	int32 GetTotalCharacterCount() const;

#if WITH_EDITOR
	/** Editor validation to catch configuration errors early */
	virtual void PostLoad() override;
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;

	/** Called when a property is changed in the editor */
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	/** Helper to get the encounter subsystem */
	class UEncounterSubsystem* GetEncounterSubsystem() const;

	/** Enable debug visualization of fallback stages in editor */
	UPROPERTY(EditAnywhere, Category = "Debug")
	bool bShowFallbackDebug = true;

	/** Draw debug visualization for fallback stages */
	void DrawFallbackDebugVisualization() const;

private:
	/** Helper function to spawn a single character with proper setup
	 * @param Entry - Character spawn entry with data and amount
	 * @param SquadIndex - Index of the squad this character belongs to
	 * @param SquadName - Name of the squad
	 * @param SpawnLocation - World location to spawn at
	 * @return Spawned character or nullptr if failed
	 */
	AMyCharacter* SpawnCharacterInstance(
		const FCharacterSpawnEntry& Entry,
		int32 SquadIndex,
		FName SquadName,
		const FVector& SpawnLocation);

	/** Attach all NavSpaces to this encounter actor (called in OnConstruction)
	 * Attaches all squad NavSpaces and fallback retreat NavSpaces while keeping world position
	 */
	void AttachAllNavSpaces();

	/** Handler called when the encounter instance completes */
	UFUNCTION()
	void OnInstanceCompleted();

	/** Handler called when the encounter instance fails */
	UFUNCTION()
	void OnInstanceFailed();
};
