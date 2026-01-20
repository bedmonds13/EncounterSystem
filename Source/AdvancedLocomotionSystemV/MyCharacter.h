

#pragma once

#include "CoreMinimal.h"
#include "Perception/AISightTargetInterface.h"
#include "GameFramework/Character.h"
#include "Misc/Guid.h"
#include "EncounterSystem/EncounterCharacterData.h"
#include "EncounterSystem/PatrolSpline.h"
#include "Components/HealthComponent.h"
#include "MyCharacter.generated.h"

// Delegate fired when character is registered to a squad
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSquadRegistered);

UCLASS()
class ADVANCEDLOCOMOTIONSYSTEMV_API AMyCharacter : public ACharacter, public IAISightTargetInterface
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AMyCharacter();

	/** Is this character a player? (vs NPC) - Set this to true for player characters */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character")
	bool bIsPlayer;

	/** Assigned encounter GUID (set when spawned by AEncounter) */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	FGuid AssignedEncounterID;

	/** Has this NPC registered to the encounter system yet? */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	bool bIsRegisteredToEncounter;

	/** Character data used to spawn this NPC (set by AEncounter when spawning) */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<UEncounterCharacterData> EncounterCharacterData;

	/** Index of the squad this character belongs to within the encounter (-1 if not assigned) */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter|Squad")
	int32 AssignedSquadIndex;

	/** Name of the squad this character belongs to (for debugging and gameplay logic) */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter|Squad")
	FName AssignedSquadName;

	/** Cached reference to the encounter instance this character belongs to */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<class UEncounterInstance> EncounterInstance;

	/** Assigned patrol spline (nullable - only set if this character has a patrol route) */
	UPROPERTY(BlueprintReadOnly, Category = "Encounter|Patrol")
	TObjectPtr<class APatrolSpline> AssignedPatrolSpline;

	/** Current patrol point index (used by behavior tree to track patrol progress) */
	UPROPERTY(BlueprintReadWrite, Category = "Encounter|Patrol")
	int32 CurrentPatrolPointIndex;

	/** Is the patrol currently moving in reverse? (for ping-pong mode) */
	UPROPERTY(BlueprintReadWrite, Category = "Encounter|Patrol")
	bool bPatrolInReverse;

	/**Health component that controls death events**/
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	UHealthComponent* HealthComponent;

	/** Audio intent component for NPC voice callouts */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	class UAudioIntentComponent* AudioIntentComponent;

	/** Delegate fired when this character is registered to a squad */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Squad")
	FOnSquadRegistered OnSquadRegistered;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	virtual void Destroyed() override;

	/** Initialize AI controller, blackboard, and behavior tree from EncounterCharacterData */
	void InitializeAIFromData();

	/**
	 * Called when this character dies (bound to HealthComponent::OnDeath)
	 * Override in Blueprint to add custom death behavior (animations, VFX, etc.)
	 * C++ implementation handles encounter unregistration
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Combat")
	void OnDeath(AActor* Killer);

public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// Called to bind functionality to input
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	virtual bool CanBeSeenFrom(const FVector& ObserverLocation, FVector& OutSeenLocation, int32& NumberOfLoSChecksPerformed, float& OutSightStrength, const AActor* IgnoreActor = nullptr, const bool* bWasVisible = nullptr, int32* UserData = nullptr) const;

	/** Register this NPC to its assigned encounter when entering combat */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	void RegisterToEncounter();

	/** Unregister from encounter when exiting combat or dying */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	void UnregisterFromEncounter();

	/** Called when this NPC detects a player/enemy (aggro trigger) */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void OnAggroTriggered(AActor* Target);

	/** Get the squad index this character belongs to */
	UFUNCTION(BlueprintPure, Category = "Encounter|Squad")
	int32 GetSquadIndex() const { return AssignedSquadIndex; }

	/** Get the squad name this character belongs to */
	UFUNCTION(BlueprintPure, Category = "Encounter|Squad")
	FName GetSquadName() const { return AssignedSquadName; }

	/** Check if this character is assigned to a squad */
	UFUNCTION(BlueprintPure, Category = "Encounter|Squad")
	bool IsInSquad() const { return AssignedSquadIndex >= 0 && AssignedSquadName != NAME_None; }

	/** Get all characters in the same squad (requires encounter instance) */
	UFUNCTION(BlueprintCallable, Category = "Encounter|Squad")
	TArray<AMyCharacter*> GetSquadMembers() const;

	/** Get the squad instance this character belongs to */
	UFUNCTION(BlueprintPure, Category = "Encounter|Squad")
	class USquadInstance* GetSquadInstance() const;

	/** Report that this character completed their current tactical action (retreat, advance, regroup)
	 * Calls through to squad instance if member of a squad */
	UFUNCTION(BlueprintCallable, Category = "Encounter|Squad")
	void ReportTacticalActionComplete();

	// Patrol Functions

	/** Check if this character has an assigned patrol route */
	UFUNCTION(BlueprintPure, Category = "Encounter|Patrol")
	bool HasPatrolRoute() const { return AssignedPatrolSpline != nullptr && AssignedPatrolSpline->IsValid(); }

	/** Get the assigned patrol spline */
	UFUNCTION(BlueprintPure, Category = "Encounter|Patrol")
	class APatrolSpline* GetPatrolSpline() const { return AssignedPatrolSpline; }

	/** Get current patrol point location */
	UFUNCTION(BlueprintPure, Category = "Encounter|Patrol")
	FVector GetCurrentPatrolPoint() const;

	/** Advance to the next patrol point and return its location */
	UFUNCTION(BlueprintCallable, Category = "Encounter|Patrol")
	FVector AdvanceToNextPatrolPoint();

	/** Get number of patrol points (0 if no patrol assigned) */
	UFUNCTION(BlueprintPure, Category = "Encounter|Patrol")
	int32 GetPatrolPointCount() const;

	/** Reset patrol to start (useful after combat ends) */
	UFUNCTION(BlueprintCallable, Category = "Encounter|Patrol")
	void ResetPatrolToStart();

	// Player-Specific Functions

	/**
	 * Assign this character to an encounter (for player characters)
	 * Call this from Blueprint when player enters encounter area
	 * @param EncounterActor - The AEncounter actor to assign to
	 */
	UFUNCTION(BlueprintCallable, Category = "Encounter|Player")
	void AssignToEncounter(AActor* EncounterActor);

	/**
	 * Fail the encounter this player is assigned to
	 * Called automatically when player dies
	 */
	void FailAssignedEncounter();
};
