#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AudioCoordinationTypes.h"
#include "../EncounterSystem/SquadTypes.h"
#include "AudioIntentComponent.generated.h"

class UWorldAudioCoordinatorSubsystem;
class UHealthComponent;
class UAudioIntentDefinitionAsset;

/**
 * Per-NPC component that converts gameplay events into audio intents
 * Automatically binds to owner's component delegates (HealthComponent, SquadInstance, etc.)
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class ADVANCEDLOCOMOTIONSYSTEMV_API UAudioIntentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAudioIntentComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Manual intent submission (Blueprint-callable)
	UFUNCTION(BlueprintCallable, Category = "Audio Intent")
	void SubmitAudioIntent(FGameplayTag IntentTag, EAudioIntentPriority Priority = EAudioIntentPriority::Medium);

	// Bind to squad events (called after character is registered to squad)
	UFUNCTION(BlueprintCallable, Category = "Audio Intent")
	void BindToSquadEvents();

	// Minimum damage threshold to trigger "under fire" audio
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio Intent Config")
	float DamageThreshold = 10.0f;

	// Probability of reacting to ally death (0.0 - 1.0)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio Intent Config")
	float AllyDeathReactionChance = 0.3f;

protected:
	// Cached subsystem reference
	UPROPERTY()
	UWorldAudioCoordinatorSubsystem* Coordinator;

	// Cached character-type audio definitions (from EncounterCharacterData)
	UPROPERTY()
	TObjectPtr<UAudioIntentDefinitionAsset> CharacterAudioDefinitions;

	// Track whether we've bound to squad events already
	bool bBoundToSquadEvents = false;

	// Auto-bind to owner's component delegates
	void BindToOwnerComponents();

	// HealthComponent delegate handlers
	UFUNCTION()
	void HandleDamageTaken(AActor* DamagedActor, float Damage, AActor* DamageCauser, AController* InstigatedBy);

	UFUNCTION()
	void HandleDeath(AActor* Killer);

	// Squad event delegate handlers
	UFUNCTION()
	void HandleAllyDeath(AActor* DeadAlly);

	UFUNCTION()
	void HandleSquadStateChanged(ESquadState OldState, ESquadState NewState);

	/** Handle squad initial contact event */
	UFUNCTION()
	void HandleInitialContact(
		AActor* DamagedMember,
		AActor* Instigator,
		FVector DamageLocation,
		float Damage,
		AController* InstigatedBy
	);

	// Internal submission helper
	void SubmitIntentInternal(FGameplayTag IntentTag, EAudioIntentPriority Priority);
};
