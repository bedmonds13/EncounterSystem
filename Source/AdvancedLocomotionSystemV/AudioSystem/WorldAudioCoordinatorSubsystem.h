#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AudioCoordinationTypes.h"
#include "AudioIntentDefinitionAsset.h"
#include "WorldAudioCoordinatorSubsystem.generated.h"

/**
 * World subsystem for centralized audio coordination
 * Handles arbitration, throttling, and prioritization of NPC audio intents
 */
UCLASS()
class ADVANCEDLOCOMOTIONSYSTEMV_API UWorldAudioCoordinatorSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// Submit an audio intent for arbitration
	UFUNCTION(BlueprintCallable, Category = "Audio Coordination")
	void SubmitIntent(const FAudioIntent& Intent, UAudioIntentDefinitionAsset* CharacterAudioDefs = nullptr);

	// Set the intent definitions asset (can be set in GameMode or level Blueprint)
	UFUNCTION(BlueprintCallable, Category = "Audio Coordination")
	void SetIntentDefinitions(UAudioIntentDefinitionAsset* Definitions);

	// Get current intent definitions
	UFUNCTION(BlueprintCallable, Category = "Audio Coordination")
	UAudioIntentDefinitionAsset* GetIntentDefinitions() const { return IntentDefinitions; }

	// Subsystem lifecycle
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Tick override for processing pending intents
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	// Configuration
	UPROPERTY()
	UAudioIntentDefinitionAsset* IntentDefinitions;

	// Persistent priority queue of audio intents
	UPROPERTY()
	TArray<FQueuedAudioIntent> AudioQueue;

	// Currently playing audio state
	UPROPERTY()
	FActiveAudioState ActiveAudio;

	// Cooldown tracking
	UPROPERTY()
	TMap<FGameplayTag, FCooldownData> TagCooldowns;

	UPROPERTY()
	TMap<FGameplayTag, FCooldownData> GroupCooldowns;

	UPROPERTY()
	TMap<TWeakObjectPtr<AActor>, FCooldownData> SpeakerCooldowns;

	// Default speaker cooldown (prevents individual NPC spam)
	UPROPERTY(EditDefaultsOnly, Category = "Audio Coordination")
	float DefaultSpeakerCooldown = 3.0f;

	// How long queued intents wait before expiring (seconds)
	UPROPERTY(EditDefaultsOnly, Category = "Audio Coordination")
	float QueueExpirationTime = 5.0f;

	// Fallback duration if USoundBase::GetDuration() returns invalid value
	UPROPERTY(EditDefaultsOnly, Category = "Audio Coordination")
	float FallbackAudioDuration = 2.0f;

	// Maximum queue size (prevent unbounded growth)
	UPROPERTY(EditDefaultsOnly, Category = "Audio Coordination")
	int32 MaxQueueSize = 50;

	// DEPRECATED: Queue now plays one intent at a time
	UPROPERTY(EditDefaultsOnly, Category = "Audio Coordination", meta=(DeprecatedProperty, DeprecationMessage="Queue now plays one intent at a time"))
	int32 MaxSimultaneousIntents = 1;

public:
	// Debug functions
	UFUNCTION(BlueprintCallable, Category = "Audio Coordination|Debug")
	int32 GetQueueSize() const { return AudioQueue.Num(); }

	UFUNCTION(BlueprintCallable, Category = "Audio Coordination|Debug")
	bool IsAudioPlaying() const { return ActiveAudio.bIsPlaying; }

	UFUNCTION(BlueprintCallable, Category = "Audio Coordination|Debug")
	float GetActiveAudioTimeRemaining() const;

private:
	// Core queue processing logic
	void ProcessAudioQueue(float CurrentTime);
	void PlayIntentWithTracking(const FAudioIntent& Intent, float CurrentTime);
	float GetSoundDuration(USoundBase* Sound) const;
	void PruneExpiredIntents(float CurrentTime);
	void EnforceMaxQueueSize();
	float CalculatePriorityScore(const FAudioIntent& Intent) const;

	// Cooldown system (preserved from original)
	bool IsOnCooldown(const FAudioIntent& Intent, float CurrentTime) const;
	void RecordCooldown(const FAudioIntent& Intent, float CurrentTime);
	void CleanupExpiredCooldowns(float CurrentTime);

	// Helper to apply definition defaults to an intent
	void ApplyDefinitionDefaults(FAudioIntent& Intent);
};
