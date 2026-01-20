#include "WorldAudioCoordinatorSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"

void UWorldAudioCoordinatorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UWorldAudioCoordinatorSubsystem::Deinitialize()
{
	// Clear queue
	AudioQueue.Empty();
	ActiveAudio.Reset();

	// Clear cooldowns
	TagCooldowns.Empty();
	GroupCooldowns.Empty();
	SpeakerCooldowns.Empty();

	Super::Deinitialize();
}

void UWorldAudioCoordinatorSubsystem::SetIntentDefinitions(UAudioIntentDefinitionAsset* Definitions)
{
	IntentDefinitions = Definitions;
}

void UWorldAudioCoordinatorSubsystem::SubmitIntent(const FAudioIntent& Intent, UAudioIntentDefinitionAsset* CharacterAudioDefs)
{
	if (!Intent.Speaker.IsValid() || !Intent.IntentTag.IsValid())
	{
		return;
	}

	FAudioIntent NewIntent = Intent;

	// Set timestamp if not already set
	if (NewIntent.Timestamp == 0.0f)
	{
		NewIntent.Timestamp = GetWorld()->GetTimeSeconds();
	}

	// Store character-type audio definitions (for playback)
	NewIntent.AudioDefinitionOverride = CharacterAudioDefs;

	// Apply definition defaults (try character-type first, then global fallback)
	ApplyDefinitionDefaults(NewIntent);

	// Add to persistent queue instead of pending array
	float CurrentTime = GetWorld()->GetTimeSeconds();
	FQueuedAudioIntent QueuedIntent(NewIntent, CurrentTime);

	// Calculate effective priority score for sorting
	QueuedIntent.EffectivePriorityScore = CalculatePriorityScore(NewIntent);

	// Add to queue
	AudioQueue.Add(QueuedIntent);

	// Enforce max queue size
	EnforceMaxQueueSize();
}

void UWorldAudioCoordinatorSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	float CurrentTime = GetWorld()->GetTimeSeconds();

	// Process audio queue (check active audio, play next intent if idle)
	ProcessAudioQueue(CurrentTime);

	// Periodically clean up expired cooldowns to prevent map growth
	static float LastCleanupTime = 0.0f;
	if (CurrentTime - LastCleanupTime > 10.0f)
	{
		CleanupExpiredCooldowns(CurrentTime);
		LastCleanupTime = CurrentTime;
	}
}

TStatId UWorldAudioCoordinatorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldAudioCoordinatorSubsystem, STATGROUP_Tickables);
}

void UWorldAudioCoordinatorSubsystem::ProcessAudioQueue(float CurrentTime)
{
	// Check if active audio has finished
	if (ActiveAudio.IsFinished(CurrentTime))
	{
		UE_LOG(LogTemp, Log, TEXT("AudioCoordinator: Active audio finished for intent '%s'"),
			*ActiveAudio.ActiveIntent.IntentTag.ToString());
		ActiveAudio.Reset();
	}

	// Prune expired intents from queue
	PruneExpiredIntents(CurrentTime);

	// If idle and queue has valid intents, play next intent
	if (!ActiveAudio.bIsPlaying && AudioQueue.Num() > 0)
	{
		// Sort queue by effective priority score (descending)
		AudioQueue.Sort([](const FQueuedAudioIntent& A, const FQueuedAudioIntent& B) {
			return A.EffectivePriorityScore > B.EffectivePriorityScore;
		});

		// Find first valid intent (not on cooldown, speaker still valid)
		for (int32 i = 0; i < AudioQueue.Num(); ++i)
		{
			FQueuedAudioIntent& QueuedIntent = AudioQueue[i];

			// Validate speaker still exists
			if (!QueuedIntent.Intent.Speaker.IsValid())
			{
				AudioQueue.RemoveAt(i);
				--i;
				continue;
			}

			// Check cooldowns
			if (IsOnCooldown(QueuedIntent.Intent, CurrentTime))
			{
				continue; // Keep in queue, might be playable later
			}

			// Found valid intent - play it!
			PlayIntentWithTracking(QueuedIntent.Intent, CurrentTime);
			RecordCooldown(QueuedIntent.Intent, CurrentTime);

			// Remove from queue
			AudioQueue.RemoveAt(i);
			break;
		}
	}
}

bool UWorldAudioCoordinatorSubsystem::IsOnCooldown(const FAudioIntent& Intent, float CurrentTime) const
{
	// Check tag cooldown
	if (const FCooldownData* TagCD = TagCooldowns.Find(Intent.IntentTag))
	{
		if (TagCD->ExpirationTime > CurrentTime)
		{
			return true;
		}
	}

	// Check group cooldown
	if (Intent.CooldownGroupTag.IsValid())
	{
		if (const FCooldownData* GroupCD = GroupCooldowns.Find(Intent.CooldownGroupTag))
		{
			if (GroupCD->ExpirationTime > CurrentTime)
			{
				return true;
			}
		}
	}

	// Check speaker cooldown
	if (const FCooldownData* SpeakerCD = SpeakerCooldowns.Find(Intent.Speaker))
	{
		if (SpeakerCD->ExpirationTime > CurrentTime)
		{
			return true;
		}
	}

	return false;
}

void UWorldAudioCoordinatorSubsystem::PlayIntentWithTracking(const FAudioIntent& Intent, float CurrentTime)
{
	if (!Intent.Speaker.IsValid())
	{
		return;
	}

	USoundBase* Sound = nullptr;

	// Try character-type audio first
	if (Intent.AudioDefinitionOverride)
	{
		Sound = Intent.AudioDefinitionOverride->GetRandomVariant(Intent.IntentTag);
	}

	// Fallback to global definitions
	if (!Sound && IntentDefinitions)
	{
		Sound = IntentDefinitions->GetRandomVariant(Intent.IntentTag);
	}

	if (!Sound)
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioCoordinator: No sound variant found for intent '%s'"),
			*Intent.IntentTag.ToString());
		return;
	}

	// Query sound duration
	float Duration = GetSoundDuration(Sound);

	// Play audio at speaker location
	UGameplayStatics::PlaySoundAtLocation(
		GetWorld(),
		Sound,
		Intent.WorldLocation,
		1.0f,  // VolumeMultiplier
		1.0f   // PitchMultiplier
	);

	// Track active audio state
	ActiveAudio.ActiveIntent = Intent;
	ActiveAudio.bIsPlaying = true;
	ActiveAudio.FinishTime = CurrentTime + Duration;

	UE_LOG(LogTemp, Log, TEXT("AudioCoordinator: Playing intent '%s' (duration: %.2fs, finish time: %.2f)"),
		*Intent.IntentTag.ToString(), Duration, ActiveAudio.FinishTime);
}

void UWorldAudioCoordinatorSubsystem::RecordCooldown(const FAudioIntent& Intent, float CurrentTime)
{
	// Record tag cooldown
	TagCooldowns.Add(Intent.IntentTag, FCooldownData(CurrentTime + Intent.CooldownSeconds, Intent.WorldLocation));

	// Record group cooldown if specified
	if (Intent.CooldownGroupTag.IsValid())
	{
		GroupCooldowns.Add(Intent.CooldownGroupTag, FCooldownData(CurrentTime + Intent.CooldownSeconds, Intent.WorldLocation));
	}

	// Record speaker cooldown
	SpeakerCooldowns.Add(Intent.Speaker, FCooldownData(CurrentTime + DefaultSpeakerCooldown, Intent.WorldLocation));
}

void UWorldAudioCoordinatorSubsystem::CleanupExpiredCooldowns(float CurrentTime)
{
	// Clean up tag cooldowns
	for (auto It = TagCooldowns.CreateIterator(); It; ++It)
	{
		if (It.Value().ExpirationTime < CurrentTime)
		{
			It.RemoveCurrent();
		}
	}

	// Clean up group cooldowns
	for (auto It = GroupCooldowns.CreateIterator(); It; ++It)
	{
		if (It.Value().ExpirationTime < CurrentTime)
		{
			It.RemoveCurrent();
		}
	}

	// Clean up speaker cooldowns (also remove invalid speakers)
	for (auto It = SpeakerCooldowns.CreateIterator(); It; ++It)
	{
		if (It.Value().ExpirationTime < CurrentTime || !It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

void UWorldAudioCoordinatorSubsystem::ApplyDefinitionDefaults(FAudioIntent& Intent)
{
	FAudioIntentDefinition* Definition = nullptr;

	// Try character-type audio definitions first
	if (Intent.AudioDefinitionOverride)
	{
		Definition = Intent.AudioDefinitionOverride->FindDefinition(Intent.IntentTag);
	}

	// Fallback to global definitions if needed
	if (!Definition && IntentDefinitions)
	{
		Definition = IntentDefinitions->FindDefinition(Intent.IntentTag);
	}

	// Apply definition values if found
	if (Definition)
	{
		// Only override if values are still at defaults
		if (Intent.CooldownSeconds == 5.0f)
		{
			Intent.CooldownSeconds = Definition->DefaultCooldown;
		}

		if (Intent.MaxRadius == 1000.0f)
		{
			Intent.MaxRadius = Definition->MaxRadius;
		}

		Intent.Priority = Definition->Priority;
		Intent.Category = Definition->Category;

		if (!Intent.CooldownGroupTag.IsValid() && Definition->CooldownGroupTag.IsValid())
		{
			Intent.CooldownGroupTag = Definition->CooldownGroupTag;
		}
	}
}

float UWorldAudioCoordinatorSubsystem::GetSoundDuration(USoundBase* Sound) const
{
	if (!Sound)
	{
		return FallbackAudioDuration;
	}

	// Query duration from USoundBase
	float Duration = Sound->GetDuration();

	// Validate duration (some sounds return -1.0f or 0.0f for streaming/procedural audio)
	if (Duration <= 0.0f || !FMath::IsFinite(Duration))
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioCoordinator: Invalid duration (%.2f) for sound '%s', using fallback duration %.2fs"),
			Duration, *Sound->GetName(), FallbackAudioDuration);
		return FallbackAudioDuration;
	}

	return Duration;
}

void UWorldAudioCoordinatorSubsystem::PruneExpiredIntents(float CurrentTime)
{
	int32 InitialCount = AudioQueue.Num();

	// Remove expired intents
	AudioQueue.RemoveAll([this, CurrentTime](const FQueuedAudioIntent& QueuedIntent) {
		float QueueTime = CurrentTime - QueuedIntent.SubmissionTime;
		bool bExpired = QueueTime > QueueExpirationTime;

		if (bExpired)
		{
			UE_LOG(LogTemp, Verbose, TEXT("AudioCoordinator: Pruning expired intent '%s' (queued for %.2fs)"),
				*QueuedIntent.Intent.IntentTag.ToString(), QueueTime);
		}

		return bExpired;
	});

	if (AudioQueue.Num() < InitialCount)
	{
		UE_LOG(LogTemp, Log, TEXT("AudioCoordinator: Pruned %d expired intents (remaining: %d)"),
			InitialCount - AudioQueue.Num(), AudioQueue.Num());
	}
}

void UWorldAudioCoordinatorSubsystem::EnforceMaxQueueSize()
{
	if (AudioQueue.Num() <= MaxQueueSize)
	{
		return;
	}

	// Sort by priority score (ascending) so lowest priority are first
	AudioQueue.Sort([](const FQueuedAudioIntent& A, const FQueuedAudioIntent& B) {
		return A.EffectivePriorityScore < B.EffectivePriorityScore;
	});

	// Remove lowest priority intents until within limit
	int32 NumToRemove = AudioQueue.Num() - MaxQueueSize;
	for (int32 i = 0; i < NumToRemove; ++i)
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioCoordinator: Queue full, dropping low-priority intent '%s'"),
			*AudioQueue[i].Intent.IntentTag.ToString());
	}

	AudioQueue.RemoveAt(0, NumToRemove);
}

float UWorldAudioCoordinatorSubsystem::CalculatePriorityScore(const FAudioIntent& Intent) const
{
	// Base priority score from enum (0-4 mapped to 0-1000)
	float BaseScore = static_cast<float>(Intent.Priority) * 250.0f;

	// Distance modifier (closer = higher priority, max 250 bonus)
	FVector PlayerLoc = FVector::ZeroVector;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (APawn* PlayerPawn = PC->GetPawn())
		{
			PlayerLoc = PlayerPawn->GetActorLocation();
		}
	}

	float DistanceSq = FVector::DistSquared(PlayerLoc, Intent.WorldLocation);
	float MaxDistanceSq = Intent.MaxRadius * Intent.MaxRadius;
	float DistanceRatio = FMath::Clamp(1.0f - (DistanceSq / MaxDistanceSq), 0.0f, 1.0f);
	float DistanceBonus = DistanceRatio * 250.0f;

	return BaseScore + DistanceBonus;
}

float UWorldAudioCoordinatorSubsystem::GetActiveAudioTimeRemaining() const
{
	if (!ActiveAudio.bIsPlaying)
	{
		return 0.0f;
	}

	float CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	return FMath::Max(0.0f, ActiveAudio.FinishTime - CurrentTime);
}
