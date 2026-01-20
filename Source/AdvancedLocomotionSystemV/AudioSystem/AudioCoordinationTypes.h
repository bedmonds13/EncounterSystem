#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundBase.h"
#include "GameplayTagContainer.h"
#include "AudioCoordinationTypes.generated.h"

// Forward declarations
class UAudioIntentDefinitionAsset;

/**
 * Priority levels for audio intents
 * Higher priority intents can interrupt or override lower priority ones
 */
UENUM(BlueprintType)
enum class EAudioIntentPriority : uint8
{
	Ambient UMETA(DisplayName = "Ambient"),
	Low UMETA(DisplayName = "Low"),
	Medium UMETA(DisplayName = "Medium"),
	High UMETA(DisplayName = "High"),
	Critical UMETA(DisplayName = "Critical")
};

/**
 * Category classification for audio intents
 * Used for filtering and organization
 */
UENUM(BlueprintType)
enum class EAudioIntentCategory : uint8
{
	Combat UMETA(DisplayName = "Combat"),
	Stealth UMETA(DisplayName = "Stealth"),
	Quest UMETA(DisplayName = "Quest"),
	Ambient UMETA(DisplayName = "Ambient")
};

/**
 * Represents a request to play NPC audio
 * Submitted to World Audio Coordinator for arbitration
 */
USTRUCT(BlueprintType)
struct FAudioIntent
{
	GENERATED_BODY()

	// Unique identifier for this type of audio (e.g., Audio.Combat.UnderFire)
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	FGameplayTag IntentTag;

	// Priority level for arbitration
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	EAudioIntentPriority Priority = EAudioIntentPriority::Medium;

	// Category classification
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	EAudioIntentCategory Category = EAudioIntentCategory::Combat;

	// NPC requesting to speak (may be invalidated safely)
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	TWeakObjectPtr<AActor> Speaker;

	// Cached world location at request time
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	FVector WorldLocation = FVector::ZeroVector;

	// Radius within which similar intents are suppressed
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	float MaxRadius = 1000.0f;

	// Cooldown duration for this specific intent tag
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	float CooldownSeconds = 5.0f;

	// Optional shared cooldown group (e.g., all "under fire" variants share cooldown)
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	FGameplayTag CooldownGroupTag;

	// Timestamp when this intent was created
	UPROPERTY(BlueprintReadWrite, Category = "Audio Intent")
	float Timestamp = 0.0f;

	// Audio definition asset to use for this intent (overrides global)
	UPROPERTY()
	TObjectPtr<UAudioIntentDefinitionAsset> AudioDefinitionOverride;

	FAudioIntent()
	{
	}
};

/**
 * Data asset definition for an audio intent type
 * Maps intent tags to actual sound content and configuration
 */
USTRUCT(BlueprintType)
struct FAudioIntentDefinition
{
	GENERATED_BODY()

	// Unique identifier for this intent
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	FGameplayTag IntentTag;

	// Sound variants (one will be randomly selected)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	TArray<USoundBase*> Variants;

	// Default cooldown duration in seconds
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	float DefaultCooldown = 5.0f;

	// Default suppression radius
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	float MaxRadius = 1000.0f;

	// Priority level
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	EAudioIntentPriority Priority = EAudioIntentPriority::Medium;

	// Category
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	EAudioIntentCategory Category = EAudioIntentCategory::Combat;

	// Optional cooldown group tag
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	FGameplayTag CooldownGroupTag;

	FAudioIntentDefinition()
	{
	}
};

/**
 * Internal cooldown tracking data
 */
USTRUCT()
struct FCooldownData
{
	GENERATED_BODY()

	// When this cooldown expires
	UPROPERTY()
	float ExpirationTime = 0.0f;

	// Location where the audio was played (for spatial suppression)
	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	FCooldownData()
	{
	}

	FCooldownData(float InExpirationTime, const FVector& InLocation)
		: ExpirationTime(InExpirationTime), Location(InLocation)
	{
	}
};

/**
 * Wrapper for queued audio intents with queue metadata
 * Used by the persistent audio queue system
 */
USTRUCT()
struct FQueuedAudioIntent
{
	GENERATED_BODY()

	// The actual audio intent data
	UPROPERTY()
	FAudioIntent Intent;

	// When this intent was submitted (for expiration tracking)
	UPROPERTY()
	float SubmissionTime = 0.0f;

	// Cached effective priority score (priority + distance modifier)
	UPROPERTY()
	float EffectivePriorityScore = 0.0f;

	FQueuedAudioIntent()
	{
	}

	FQueuedAudioIntent(const FAudioIntent& InIntent, float InSubmissionTime)
		: Intent(InIntent), SubmissionTime(InSubmissionTime), EffectivePriorityScore(0.0f)
	{
	}
};

/**
 * Tracks the currently playing audio intent
 * Used to determine when audio finishes and queue can continue
 */
USTRUCT()
struct FActiveAudioState
{
	GENERATED_BODY()

	// The intent currently being played
	UPROPERTY()
	FAudioIntent ActiveIntent;

	// When the active audio is expected to finish
	UPROPERTY()
	float FinishTime = 0.0f;

	// Whether audio is currently playing
	UPROPERTY()
	bool bIsPlaying = false;

	FActiveAudioState()
	{
	}

	void Reset()
	{
		bIsPlaying = false;
		FinishTime = 0.0f;
		ActiveIntent = FAudioIntent();
	}

	bool IsFinished(float CurrentTime) const
	{
		return bIsPlaying && (CurrentTime >= FinishTime);
	}
};
