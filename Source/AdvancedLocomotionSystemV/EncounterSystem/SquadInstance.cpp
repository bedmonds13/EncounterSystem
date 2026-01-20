#include "SquadInstance.h"
#include "EncounterInstance.h"
#include "EncounterSubsystem.h"
#include "../MyCharacter.h"
#include "NavigationSpace.h"
#include "Encounter.h"

USquadInstance::USquadInstance()
{
	SquadIndex = -1;
	SquadName = NAME_None;
	ParentEncounter = nullptr;
	NavSpaces.Empty();
	SquadCenterOfMass = FVector::ZeroVector;
	AliveCount = 0;
	CombatCount = 0;
	CurrentSquadState = ESquadState::Idle;
	StateStartTime = 0.0f;
	TacticalStateDuration = 10.0f;
	TacticalActionCompletionThreshold = 1.0f;
}

void USquadInstance::Initialize(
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
	float InTacticalActionCompletionThreshold)
{
	SquadIndex = InSquadIndex;
	SquadName = InSquadName;
	NavSpaces = InNavSpaces;
	ParentEncounter = InParentEncounter;

	// Set tactical parameters
	bEnableFallback = InEnableFallback;
	FallbackStages = InFallbackStages;
	bEnableReinforcements = InEnableReinforcements;
	ReinforcementsPerDeath = InReinforcementsPerDeath;
	MaxTotalReinforcements = InMaxTotalReinforcements;

	// Set alert system parameters
	AlertNotificationRadius = InAlertNotificationRadius;
	AlertedStateDuration = InAlertedStateDuration;

	// Set tactical action completion threshold
	TacticalActionCompletionThreshold = FMath::Clamp(InTacticalActionCompletionThreshold, 0.01f, 1.0f);

	// Clear any existing data
	SquadMembers.Empty();
	MemberPositions.Empty();
	MovementQueue.Empty();
	ActiveMovements.Empty();
	CombatStatusMap.Empty();
	MembersCompletedTacticalAction.Empty();

	AliveCount = 0;
	CombatCount = 0;
	CurrentFallbackStage = -1;
	TotalReinforcementsSpawned = 0;
	SquadCenterOfMass = FVector::ZeroVector;
	CurrentSquadState = ESquadState::Idle;
	StateStartTime = 0.0f;

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::Initialize - Squad[%d] '%s' initialized with %d NavSpaces (Fallback: %s with %d stages, Reinforcements: %s, %d per death, max %d)"),
		SquadIndex, *SquadName.ToString(), NavSpaces.Num(),
		bEnableFallback ? TEXT("Enabled") : TEXT("Disabled"), FallbackStages.Num(),
		bEnableReinforcements ? TEXT("Enabled") : TEXT("Disabled"), ReinforcementsPerDeath, MaxTotalReinforcements);
}

// --- Member Management ---

bool USquadInstance::RegisterMember(AMyCharacter* Character)
{
	if (!Character)
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::RegisterMember - Null character"));
		return false;
	}

	// Check if already registered
	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	if (SquadMembers.Contains(WeakChar))
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::RegisterMember - Character %s already registered to squad '%s'"),
		       *Character->GetName(), *SquadName.ToString());
		return false;
	}

	// Add to squad
	SquadMembers.Add(WeakChar);

	// Initialize combat status
	FCombatStatus InitialStatus;
	InitialStatus.bIsAlive = true;
	InitialStatus.bUnderFire = false;
	InitialStatus.HealthPercent = 1.0f;
	InitialStatus.AlertLevel = 0;
	InitialStatus.TimeSinceLastDamage = 0.0f;
	InitialStatus.LastKnownEnemyLocation = FVector::ZeroVector;
	CombatStatusMap.Add(WeakChar, InitialStatus);

	// Bind to character's health component events
	if (Character->HealthComponent)
	{
		Character->HealthComponent->OnDeath.AddDynamic(this, &USquadInstance::OnMemberDeath);
		Character->HealthComponent->OnDamageTaken.AddDynamic(this, &USquadInstance::OnMemberDamageTaken);
		UE_LOG(LogTemp, Log, TEXT("USquadInstance::RegisterMember - Bound to %s's health events"), *Character->GetName());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::RegisterMember - Character %s has no HealthComponent"), *Character->GetName());
	}

	// Update counts
	UpdateCombatCounts();

	// Track initial member count (only count alive members)
	if (InitialMemberCount == 0 || AliveCount > InitialMemberCount)
	{
		InitialMemberCount = AliveCount;
	}

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::RegisterMember - Character %s registered to squad[%d] '%s'. Total members: %d"),
	       *Character->GetName(), SquadIndex, *SquadName.ToString(), SquadMembers.Num());

	return true;
}

bool USquadInstance::UnregisterMember(AMyCharacter* Character)
{
	if (!Character)
	{
		return false;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);

	// Unbind from health component events
	if (Character->HealthComponent)
	{
		Character->HealthComponent->OnDeath.RemoveDynamic(this, &USquadInstance::OnMemberDeath);
		Character->HealthComponent->OnDamageTaken.RemoveDynamic(this, &USquadInstance::OnMemberDamageTaken);
	}

	// Remove from all tracking structures
	int32 RemovedCount = SquadMembers.Remove(WeakChar);
	MemberPositions.Remove(WeakChar);
	ActiveMovements.Remove(WeakChar);
	CombatStatusMap.Remove(WeakChar);
	MembersCompletedTacticalAction.Remove(WeakChar);

	// Remove from movement queue
	MovementQueue.RemoveAll([Character](const FMovementQueueEntry& Entry)
	{
		return Entry.Character.Get() == Character;
	});

	if (RemovedCount > 0)
	{
		UpdateCombatCounts();
		UE_LOG(LogTemp, Log, TEXT("USquadInstance::UnregisterMember - Character %s unregistered from squad '%s'. Remaining: %d"),
		       *Character->GetName(), *SquadName.ToString(), SquadMembers.Num());
		return true;
	}

	return false;
}

TArray<AMyCharacter*> USquadInstance::GetValidMembers() const
{
	TArray<AMyCharacter*> ValidMembers;
	ValidMembers.Reserve(SquadMembers.Num());

	for (const TWeakObjectPtr<AMyCharacter>& WeakMember : SquadMembers)
	{
		if (AMyCharacter* Member = WeakMember.Get())
		{
			if (IsValid(Member))
			{
				ValidMembers.Add(Member);
			}
		}
	}

	return ValidMembers;
}

int32 USquadInstance::GetMemberCount() const
{
	return SquadMembers.Num();
}

// --- Position Tracking ---

void USquadInstance::UpdateMemberPositions()
{
	MemberPositions.Empty();

	for (const TWeakObjectPtr<AMyCharacter>& WeakMember : SquadMembers)
	{
		if (AMyCharacter* Member = WeakMember.Get())
		{
			if (IsValid(Member))
			{
				MemberPositions.Add(WeakMember, Member->GetActorLocation());
			}
		}
	}
}

bool USquadInstance::GetMemberPosition(AMyCharacter* Character, FVector& OutPosition) const
{
	if (!Character)
	{
		return false;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	const FVector* FoundPosition = MemberPositions.Find(WeakChar);

	if (FoundPosition)
	{
		OutPosition = *FoundPosition;
		return true;
	}

	return false;
}

TArray<FVector> USquadInstance::GetAllMemberPositions() const
{
	TArray<FVector> Positions;
	Positions.Reserve(MemberPositions.Num());

	for (const auto& Pair : MemberPositions)
	{
		Positions.Add(Pair.Value);
	}

	return Positions;
}

// --- Movement Coordination ---

bool USquadInstance::QueueMovement(AMyCharacter* Character, const FVector& TargetLocation, int32 Priority)
{
	if (!Character)
	{
		return false;
	}

	// Check if already queued
	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	for (const FMovementQueueEntry& Entry : MovementQueue)
	{
		if (Entry.Character == WeakChar)
		{
			UE_LOG(LogTemp, Warning, TEXT("USquadInstance::QueueMovement - Character %s already has queued movement"), *Character->GetName());
			return false;
		}
	}

	// Create new entry
	FMovementQueueEntry NewEntry;
	NewEntry.Character = WeakChar;
	NewEntry.TargetLocation = TargetLocation;
	NewEntry.Priority = Priority;
	NewEntry.QueueTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	NewEntry.bIsExecuting = false;

	MovementQueue.Add(NewEntry);

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::QueueMovement - Queued movement for %s to %s (Priority: %d)"),
	       *Character->GetName(), *TargetLocation.ToString(), Priority);

	return true;
}

bool USquadInstance::CancelMovement(AMyCharacter* Character)
{
	if (!Character)
	{
		return false;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);

	// Remove from active movements
	ActiveMovements.Remove(WeakChar);

	// Remove from queue
	int32 RemovedCount = MovementQueue.RemoveAll([Character](const FMovementQueueEntry& Entry)
	{
		return Entry.Character.Get() == Character;
	});

	return RemovedCount > 0;
}

bool USquadInstance::HasPendingMovement(AMyCharacter* Character) const
{
	if (!Character)
	{
		return false;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);

	// Check active movements
	if (ActiveMovements.Contains(WeakChar))
	{
		return true;
	}

	// Check queue
	for (const FMovementQueueEntry& Entry : MovementQueue)
	{
		if (Entry.Character == WeakChar)
		{
			return true;
		}
	}

	return false;
}

bool USquadInstance::GetActiveMovementDestination(AMyCharacter* Character, FVector& OutDestination) const
{
	if (!Character)
	{
		return false;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	const FVector* Destination = ActiveMovements.Find(WeakChar);

	if (Destination)
	{
		OutDestination = *Destination;
		return true;
	}

	return false;
}

TMap<AMyCharacter*, FVector> USquadInstance::GetActiveMovements() const
{
	TMap<AMyCharacter*, FVector> Result;

	// Convert internal TMap with weak pointers to Blueprint-friendly TMap with raw pointers
	for (const TPair<TWeakObjectPtr<AMyCharacter>, FVector>& Pair : ActiveMovements)
	{
		if (Pair.Key.IsValid())
		{
			Result.Add(Pair.Key.Get(), Pair.Value);
		}
	}

	return Result;
}

void USquadInstance::ProcessMovementQueue()
{
	if (MovementQueue.Num() == 0)
	{
		return;
	}

	// Sort by priority (highest first)
	MovementQueue.Sort([](const FMovementQueueEntry& A, const FMovementQueueEntry& B)
	{
		return A.Priority > B.Priority;
	});

	// Process top priority movements
	// For now, just mark the highest priority as executing and move to active
	for (int32 i = MovementQueue.Num() - 1; i >= 0; i--)
	{
		FMovementQueueEntry& Entry = MovementQueue[i];

		// Validate character still exists
		AMyCharacter* Character = Entry.Character.Get();
		if (!Character || !IsValid(Character))
		{
			MovementQueue.RemoveAt(i);
			continue;
		}

		// Move to active movements
		if (!Entry.bIsExecuting)
		{
			Entry.bIsExecuting = true;
			ActiveMovements.Add(Entry.Character, Entry.TargetLocation);
			MovementQueue.RemoveAt(i);
		}
	}
}

bool USquadInstance::IsLocationAvailable(const FVector& Location, float MinDistance, AMyCharacter* IgnoreCharacter) const
{
	// Location is available if it's neither occupied nor targeted
	return !IsLocationOccupied(Location, MinDistance, IgnoreCharacter)
	       && !IsLocationTargeted(Location, MinDistance, IgnoreCharacter);
}

bool USquadInstance::IsLocationOccupied(const FVector& Location, float MinDistance, AMyCharacter* IgnoreCharacter) const
{
	const float MinDistanceSq = MinDistance * MinDistance;

	// Check current positions of all squad members
	for (const auto& Pair : MemberPositions)
	{
		AMyCharacter* Member = Pair.Key.Get();
		if (!Member || !IsValid(Member))
		{
			continue;
		}

		// Skip the character we're ignoring
		if (IgnoreCharacter && Member == IgnoreCharacter)
		{
			continue;
		}

		// Check distance to this member's current position
		const FVector& MemberPos = Pair.Value;
		float DistSq = FVector::DistSquared(Location, MemberPos);
		if (DistSq < MinDistanceSq)
		{
			return true; // Location is occupied
		}
	}

	return false; // Location is not occupied
}

bool USquadInstance::IsLocationTargeted(const FVector& Location, float MinDistance, AMyCharacter* IgnoreCharacter) const
{
	const float MinDistanceSq = MinDistance * MinDistance;

	// Check active movements
	for (const auto& Pair : ActiveMovements)
	{
		AMyCharacter* Member = Pair.Key.Get();
		if (!Member || !IsValid(Member))
		{
			continue;
		}

		// Skip the character we're ignoring
		if (IgnoreCharacter && Member == IgnoreCharacter)
		{
			continue;
		}

		// Check distance to this member's target location
		const FVector& TargetPos = Pair.Value;
		float DistSq = FVector::DistSquared(Location, TargetPos);
		if (DistSq < MinDistanceSq)
		{
			return true; // Location is targeted
		}
	}

	// Check queued movements
	for (const FMovementQueueEntry& Entry : MovementQueue)
	{
		AMyCharacter* Member = Entry.Character.Get();
		if (!Member || !IsValid(Member))
		{
			continue;
		}

		// Skip the character we're ignoring
		if (IgnoreCharacter && Member == IgnoreCharacter)
		{
			continue;
		}

		// Check distance to this queued target location
		float DistSq = FVector::DistSquared(Location, Entry.TargetLocation);
		if (DistSq < MinDistanceSq)
		{
			return true; // Location is targeted
		}
	}

	return false; // Location is not targeted
}

// --- Combat Status ---

void USquadInstance::UpdateMemberCombatStatus(AMyCharacter* Character, const FCombatStatus& NewStatus)
{
	if (!Character)
	{
		return;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	CombatStatusMap.Add(WeakChar, NewStatus);

	UpdateCombatCounts();
}

bool USquadInstance::GetMemberCombatStatus(AMyCharacter* Character, FCombatStatus& OutStatus) const
{
	if (!Character)
	{
		return false;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	const FCombatStatus* Status = CombatStatusMap.Find(WeakChar);

	if (Status)
	{
		OutStatus = *Status;
		return true;
	}

	return false;
}

void USquadInstance::NotifyNearbyMembersOfContact(
	const FVector& DamageLocation,
	AActor* Instigator,
	float NotificationRadius)
{
	const float RadiusSq = NotificationRadius * NotificationRadius;
	int32 NotifiedCount = 0;

	for (auto& Pair : CombatStatusMap)
	{
		AMyCharacter* Member = Pair.Key.Get();
		if (!Member || !IsValid(Member))
			continue;

		FVector MemberPosition;
		if (!GetMemberPosition(Member, MemberPosition))
			continue;

		float DistSq = FVector::DistSquared(DamageLocation, MemberPosition);
		if (DistSq <= RadiusSq)
		{
			FCombatStatus& Status = Pair.Value;

			// Only update if member is idle and alive
			if (Status.AlertLevel == 0 && Status.bIsAlive)
			{
				Status.AlertLevel = 1; // Suspicious
				Status.LastKnownEnemyLocation = Instigator ?
					Instigator->GetActorLocation() : DamageLocation;
				NotifiedCount++;
			}
		}
	}

	UE_LOG(LogTemp, Log,
		TEXT("Squad '%s' notified %d members within %.0f units of contact"),
		*SquadName.ToString(), NotifiedCount, NotificationRadius);
}

void USquadInstance::ReportMemberDamage(AMyCharacter* Character, float DamageAmount, AActor* DamageInstigator)
{
	if (!Character)
	{
		return;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	FCombatStatus* Status = CombatStatusMap.Find(WeakChar);

	if (!Status)
		return;

	FVector DamageLocation = Character->GetActorLocation();

	// Update combat status
	Status->bUnderFire = true;
	Status->TimeSinceLastDamage = 0.0f;

	// Update health if we can get it from character
	// This is a placeholder - you'd get actual health from character
	Status->HealthPercent = FMath::Max(0.0f, Status->HealthPercent - (DamageAmount / 100.0f));

	// Damaged member goes to combat alert level
	Status->AlertLevel = 2;

	// Track enemy location
	if (DamageInstigator)
	{
		Status->LastKnownEnemyLocation = DamageInstigator->GetActorLocation();
	}

	UpdateCombatCounts();

	// INITIAL CONTACT DETECTION
	if (CurrentSquadState == ESquadState::Idle && !bHasBeenAlertedSinceIdle)
	{
		// First damage after returning to Idle - trigger alert
		bHasBeenAlertedSinceIdle = true;

		UE_LOG(LogTemp, Warning,
			TEXT("INITIAL CONTACT! Squad '%s' alerted by damage to %s"),
			*SquadName.ToString(), *Character->GetName());

		// Transition to Alerted state
		SetSquadState(ESquadState::Alerted);

		// Get instigator controller
		AController* InstigatedBy = nullptr;
		if (DamageInstigator)
		{
			APawn* InstigatorPawn = Cast<APawn>(DamageInstigator);
			if (InstigatorPawn)
				InstigatedBy = InstigatorPawn->GetController();
		}

		// Broadcast initial contact event
		OnSquadInitialContact.Broadcast(
			Character,
			DamageInstigator,
			DamageLocation,
			DamageAmount,
			InstigatedBy
		);

		// Notify nearby squad members
		NotifyNearbyMembersOfContact(DamageLocation, DamageInstigator, AlertNotificationRadius);
	}
	else if (CurrentSquadState == ESquadState::Alerted)
	{
		// Already alerted, escalate to combat
		UE_LOG(LogTemp, Log,
			TEXT("Squad '%s' escalating from Alerted to InCombat (additional damage to %s)"),
			*SquadName.ToString(), *Character->GetName());
		SetSquadState(ESquadState::InCombat);
	}
	else if (CurrentSquadState == ESquadState::Idle)
	{
		// Already alerted previously, go straight to combat
		UE_LOG(LogTemp, Log,
			TEXT("Squad '%s' entering combat (already alerted previously, member %s took damage)"),
			*SquadName.ToString(), *Character->GetName());
		SetSquadState(ESquadState::InCombat);
	}
	// Other states remain unchanged

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::ReportMemberDamage - %s took %.1f damage. Health: %.1f%%, State: %d"),
		*Character->GetName(), DamageAmount, Status->HealthPercent * 100.0f,
		static_cast<int32>(CurrentSquadState));
}

void USquadInstance::ReportMemberDeath(AMyCharacter* Character)
{
	if (!Character)
	{
		return;
	}

	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	FCombatStatus* Status = CombatStatusMap.Find(WeakChar);

	if (Status)
	{
		Status->bIsAlive = false;
		Status->HealthPercent = 0.0f;
		Status->bUnderFire = false;

		UpdateCombatCounts();

		UE_LOG(LogTemp, Log, TEXT("USquadInstance::ReportMemberDeath - %s has died. Alive members: %d"),
		       *Character->GetName(), AliveCount);
	}
}

TArray<AMyCharacter*> USquadInstance::GetMembersUnderFire() const
{
	TArray<AMyCharacter*> MembersUnderFire;

	for (const auto& Pair : CombatStatusMap)
	{
		if (Pair.Value.bUnderFire && Pair.Value.bIsAlive)
		{
			if (AMyCharacter* Member = Pair.Key.Get())
			{
				if (IsValid(Member))
				{
					MembersUnderFire.Add(Member);
				}
			}
		}
	}

	return MembersUnderFire;
}

TArray<AMyCharacter*> USquadInstance::GetAliveMembers() const
{
	TArray<AMyCharacter*> AliveMembers;

	for (const auto& Pair : CombatStatusMap)
	{
		if (Pair.Value.bIsAlive)
		{
			if (AMyCharacter* Member = Pair.Key.Get())
			{
				if (IsValid(Member))
				{
					AliveMembers.Add(Member);
				}
			}
		}
	}

	return AliveMembers;
}

// --- Squad State ---

void USquadInstance::SetSquadState(ESquadState NewState)
{
	if (CurrentSquadState == NewState)
	{
		return; // Already in this state
	}

	ESquadState OldState = CurrentSquadState;
	CurrentSquadState = NewState;
	StateStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;

	// Reset alert flag when returning to Idle
	if (NewState == ESquadState::Idle)
	{
		bHasBeenAlertedSinceIdle = false;
		UE_LOG(LogTemp, Log,
			TEXT("Squad '%s' returned to Idle, reset alert flag"),
			*SquadName.ToString());
	}

	// Track Alerted state start time
	if (NewState == ESquadState::Alerted)
	{
		AlertedStateStartTime = StateStartTime;
	}

	// Reset tactical action tracking when entering tactical states
	if (NewState == ESquadState::Retreating ||
		NewState == ESquadState::Advancing ||
		NewState == ESquadState::Regrouping)
	{
		ResetTacticalActionTracking();
	}

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::SetSquadState - Squad '%s' state changed: %d -> %d"),
		*SquadName.ToString(), static_cast<int32>(OldState), static_cast<int32>(NewState));

	// Broadcast state change event
	OnSquadStateChanged.Broadcast(OldState, NewState);
}

// --- Update & Lifecycle ---

void USquadInstance::UpdateSquad(float DeltaTime)
{
	// Prune invalid members first
	PruneInvalidMembers();

	// Prune invalid/dead members from tactical action completion tracking
	PruneCompletedMembersTracking();

	// Update positions
	UpdateMemberPositions();

	// Process movement queue
	ProcessMovementQueue();

	// Recalculate squad center
	RecalculateSquadCenter();

	// Update combat timers
	for (auto& Pair : CombatStatusMap)
	{
		FCombatStatus& Status = Pair.Value;

		// Increment time since last damage
		Status.TimeSinceLastDamage += DeltaTime;

		// Clear "under fire" flag after a few seconds without damage
		if (Status.TimeSinceLastDamage > 3.0f)
		{
			Status.bUnderFire = false;
		}
	}

	// Update combat counts
	UpdateCombatCounts();

	// Handle squad state transitions
	float CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	float TimeInState = CurrentTime - StateStartTime;

	// Early exit from tactical states via completion threshold
	if (CurrentSquadState == ESquadState::Advancing ||
		CurrentSquadState == ESquadState::Retreating ||
		CurrentSquadState == ESquadState::Regrouping)
	{
		if (HasMetTacticalActionThreshold())
		{
			int32 CompletedCount = GetMembersWhoCompletedTacticalAction().Num();
			int32 RequiredCount = FMath::CeilToInt(AliveCount * TacticalActionCompletionThreshold);

			UE_LOG(LogTemp, Log, TEXT("Squad '%s' tactical action threshold met (%d/%d alive members = %.1f%% >= %.1f%%), exiting %s state early after %.1fs"),
				*SquadName.ToString(),
				CompletedCount, AliveCount,
				GetTacticalActionCompletionPercentage() * 100.0f,
				TacticalActionCompletionThreshold * 100.0f,
				*UEnum::GetValueAsString(CurrentSquadState),
				TimeInState);

			// Broadcast threshold reached delegate
			OnTacticalActionThresholdReached.Broadcast(CurrentSquadState, CompletedCount, RequiredCount);

			SetSquadState(ESquadState::InCombat);
		}
	}

	// Alerted state timeout
	if (CurrentSquadState == ESquadState::Alerted && AlertedStateDuration > 0.0f)
	{
		if (TimeInState >= AlertedStateDuration)
		{
			if (CombatCount > 0)
			{
				// Still in combat, escalate
				UE_LOG(LogTemp, Log,
					TEXT("Squad '%s' Alerted timeout with active combat, escalating to InCombat"),
					*SquadName.ToString());
				SetSquadState(ESquadState::InCombat);
			}
			else
			{
				// No combat, return to idle
				UE_LOG(LogTemp, Log,
					TEXT("Squad '%s' Alerted timeout with no combat, returning to Idle"),
					*SquadName.ToString());
				SetSquadState(ESquadState::Idle);
			}
		}
	}

	// Auto-transition from tactical states to InCombat after duration (if configured)
	if (TacticalStateDuration > 0.0f && TimeInState >= TacticalStateDuration)
	{
		if (CurrentSquadState == ESquadState::Advancing ||
		    CurrentSquadState == ESquadState::Flanking ||
		    CurrentSquadState == ESquadState::Retreating ||
		    CurrentSquadState == ESquadState::Regrouping)
		{
			UE_LOG(LogTemp, Log, TEXT("USquadInstance::UpdateSquad - Squad '%s' tactical state expired (%.1fs), reverting to InCombat"),
				*SquadName.ToString(), TimeInState);
			SetSquadState(ESquadState::InCombat);
		}
	}

	// Handle Idle → Alerted/InCombat transition
	if (CurrentSquadState == ESquadState::Idle && CombatCount > 0)
	{
		if (!bHasBeenAlertedSinceIdle)
		{
			UE_LOG(LogTemp, Log, TEXT("Squad '%s' transitioning to Alerted (%d members engaged)"),
				*SquadName.ToString(), CombatCount);
			SetSquadState(ESquadState::Alerted);
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("Squad '%s' entering combat (%d members engaged)"),
				*SquadName.ToString(), CombatCount);
			SetSquadState(ESquadState::InCombat);
		}
	}

	// Transition from InCombat/Alerted back to Idle when combat ends
	if ((CurrentSquadState == ESquadState::InCombat || CurrentSquadState == ESquadState::Alerted)
		&& CombatCount == 0 && AliveCount > 0)
	{
		UE_LOG(LogTemp, Log, TEXT("USquadInstance::UpdateSquad - Squad '%s' combat ended, returning to Idle"),
			*SquadName.ToString());
		SetSquadState(ESquadState::Idle);
	}
}

void USquadInstance::Cleanup()
{
	SquadMembers.Empty();
	MemberPositions.Empty();
	MovementQueue.Empty();
	ActiveMovements.Empty();
	CombatStatusMap.Empty();

	AliveCount = 0;
	CombatCount = 0;
	SquadCenterOfMass = FVector::ZeroVector;

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::Cleanup - Squad[%d] '%s' cleaned up"), SquadIndex, *SquadName.ToString());
}

// --- Private Methods ---

void USquadInstance::PruneInvalidMembers()
{
	// Remove null/destroyed members
	SquadMembers.RemoveAll([](const TWeakObjectPtr<AMyCharacter>& WeakMember)
	{
		AMyCharacter* Member = WeakMember.Get();
		return !Member || !IsValid(Member);
	});

	// Remove from position map
	TArray<TWeakObjectPtr<AMyCharacter>> InvalidKeys;
	for (const auto& Pair : MemberPositions)
	{
		if (!Pair.Key.Get() || !IsValid(Pair.Key.Get()))
		{
			InvalidKeys.Add(Pair.Key);
		}
	}
	for (const TWeakObjectPtr<AMyCharacter>& Key : InvalidKeys)
	{
		MemberPositions.Remove(Key);
	}

	// Remove from combat status map
	InvalidKeys.Empty();
	for (const auto& Pair : CombatStatusMap)
	{
		if (!Pair.Key.Get() || !IsValid(Pair.Key.Get()))
		{
			InvalidKeys.Add(Pair.Key);
		}
	}
	for (const TWeakObjectPtr<AMyCharacter>& Key : InvalidKeys)
	{
		CombatStatusMap.Remove(Key);
	}

	// Remove from active movements
	InvalidKeys.Empty();
	for (const auto& Pair : ActiveMovements)
	{
		if (!Pair.Key.Get() || !IsValid(Pair.Key.Get()))
		{
			InvalidKeys.Add(Pair.Key);
		}
	}
	for (const TWeakObjectPtr<AMyCharacter>& Key : InvalidKeys)
	{
		ActiveMovements.Remove(Key);
	}

	// Clean movement queue
	MovementQueue.RemoveAll([](const FMovementQueueEntry& Entry)
	{
		AMyCharacter* Char = Entry.Character.Get();
		return !Char || !IsValid(Char);
	});
}

void USquadInstance::RecalculateSquadCenter()
{
	if (MemberPositions.Num() == 0)
	{
		SquadCenterOfMass = FVector::ZeroVector;
		return;
	}

	FVector Sum = FVector::ZeroVector;
	int32 ValidCount = 0;

	for (const auto& Pair : MemberPositions)
	{
		Sum += Pair.Value;
		ValidCount++;
	}

	if (ValidCount > 0)
	{
		SquadCenterOfMass = Sum / ValidCount;
	}
	else
	{
		SquadCenterOfMass = FVector::ZeroVector;
	}
}

void USquadInstance::UpdateCombatCounts()
{
	AliveCount = 0;
	CombatCount = 0;

	for (const auto& Pair : CombatStatusMap)
	{
		const FCombatStatus& Status = Pair.Value;

		if (Status.bIsAlive)
		{
			AliveCount++;

			// Consider in combat if alert level is 2 (combat) or under fire
			if (Status.AlertLevel >= 2 || Status.bUnderFire)
			{
				CombatCount++;
			}
		}
	}
}

// --- Tactical Action Completion ---

void USquadInstance::ReportMemberTacticalActionComplete(AMyCharacter* Character)
{
	if (!Character)
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::ReportMemberTacticalActionComplete - Null character"));
		return;
	}

	// Validate current state is a tactical state
	if (CurrentSquadState != ESquadState::Retreating &&
		CurrentSquadState != ESquadState::Advancing &&
		CurrentSquadState != ESquadState::Regrouping)
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::ReportMemberTacticalActionComplete - Squad '%s' not in tactical state (current: %d)"),
			*SquadName.ToString(), static_cast<int32>(CurrentSquadState));
		return;
	}

	// Validate character is in squad
	TWeakObjectPtr<AMyCharacter> WeakChar(Character);
	if (!SquadMembers.Contains(WeakChar))
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::ReportMemberTacticalActionComplete - %s is not in squad '%s'"),
			*Character->GetName(), *SquadName.ToString());
		return;
	}

	// Check if character is alive
	const FCombatStatus* Status = CombatStatusMap.Find(WeakChar);
	if (!Status || !Status->bIsAlive)
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::ReportMemberTacticalActionComplete - %s is not alive"),
			*Character->GetName());
		return;
	}

	// Check if already reported completion (prevent duplicates)
	if (MembersCompletedTacticalAction.Contains(WeakChar))
	{
		UE_LOG(LogTemp, Log, TEXT("USquadInstance::ReportMemberTacticalActionComplete - %s already reported completion"),
			*Character->GetName());
		return;
	}

	// Add to completion tracking
	MembersCompletedTacticalAction.Add(WeakChar);

	float CompletionPercentage = GetTacticalActionCompletionPercentage();
	int32 CompletedCount = GetMembersWhoCompletedTacticalAction().Num();

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::ReportMemberTacticalActionComplete - %s completed tactical action. Progress: %d/%d alive members (%.1f%%)"),
		*Character->GetName(), CompletedCount, AliveCount, CompletionPercentage * 100.0f);

	// Check if threshold met
	if (HasMetTacticalActionThreshold())
	{
		int32 RequiredCount = FMath::CeilToInt(AliveCount * TacticalActionCompletionThreshold);

		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::ReportMemberTacticalActionComplete - Squad '%s' tactical action threshold met! (%d/%d = %.1f%% >= %.1f%%), triggering early exit"),
			*SquadName.ToString(), CompletedCount, AliveCount,
			CompletionPercentage * 100.0f, TacticalActionCompletionThreshold * 100.0f);

		// Broadcast threshold reached delegate
		OnTacticalActionThresholdReached.Broadcast(CurrentSquadState, CompletedCount, RequiredCount);

		// Transition to InCombat
		SetSquadState(ESquadState::InCombat);
	}
}

float USquadInstance::GetTacticalActionCompletionPercentage() const
{
	if (AliveCount == 0)
	{
		return 0.0f;
	}

	// Count only alive members who completed
	int32 AliveCompletedCount = 0;
	for (const TWeakObjectPtr<AMyCharacter>& WeakMember : MembersCompletedTacticalAction)
	{
		if (AMyCharacter* Member = WeakMember.Get())
		{
			if (IsValid(Member))
			{
				const FCombatStatus* Status = CombatStatusMap.Find(WeakMember);
				if (Status && Status->bIsAlive)
				{
					AliveCompletedCount++;
				}
			}
		}
	}

	return static_cast<float>(AliveCompletedCount) / static_cast<float>(AliveCount);
}

bool USquadInstance::HasMetTacticalActionThreshold() const
{
	return GetTacticalActionCompletionPercentage() >= TacticalActionCompletionThreshold;
}

TArray<AMyCharacter*> USquadInstance::GetMembersWhoCompletedTacticalAction() const
{
	TArray<AMyCharacter*> CompletedMembers;
	CompletedMembers.Reserve(MembersCompletedTacticalAction.Num());

	for (const TWeakObjectPtr<AMyCharacter>& WeakMember : MembersCompletedTacticalAction)
	{
		if (AMyCharacter* Member = WeakMember.Get())
		{
			if (IsValid(Member))
			{
				const FCombatStatus* Status = CombatStatusMap.Find(WeakMember);
				if (Status && Status->bIsAlive)
				{
					CompletedMembers.Add(Member);
				}
			}
		}
	}

	return CompletedMembers;
}

void USquadInstance::ResetTacticalActionTracking()
{
	MembersCompletedTacticalAction.Empty();

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::ResetTacticalActionTracking - Squad '%s' reset tactical action tracking for state %d"),
		*SquadName.ToString(), static_cast<int32>(CurrentSquadState));
}

void USquadInstance::PruneCompletedMembersTracking()
{
	// Remove invalid/null/dead members from completion tracking
	MembersCompletedTacticalAction.RemoveAll([this](const TWeakObjectPtr<AMyCharacter>& WeakMember)
	{
		AMyCharacter* Member = WeakMember.Get();
		if (!Member || !IsValid(Member))
		{
			return true; // Remove invalid
		}

		// Check if member is still alive
		const FCombatStatus* Status = CombatStatusMap.Find(WeakMember);
		if (!Status || !Status->bIsAlive)
		{
			return true; // Remove dead members
		}

		return false; // Keep valid, alive members
	});
}

// --- Squad Tactics ---

void USquadInstance::OnMemberDamageTaken(AActor* DamagedActor, float Damage, AActor* DamageCauser, AController* InstigatedBy)
{
	// Cast to MyCharacter
	AMyCharacter* DamagedCharacter = Cast<AMyCharacter>(DamagedActor);

	if (!DamagedCharacter)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("USquadInstance::OnMemberDamageTaken - Damaged actor is not AMyCharacter"));
		return;
	}

	// Verify this character is actually in our squad
	TWeakObjectPtr<AMyCharacter> WeakChar(DamagedCharacter);
	if (!SquadMembers.Contains(WeakChar))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("USquadInstance::OnMemberDamageTaken - %s is not in squad '%s'"),
			*DamagedCharacter->GetName(), *SquadName.ToString());
		return;
	}

	// Forward to existing damage reporting system
	ReportMemberDamage(DamagedCharacter, Damage, DamageCauser);
}

void USquadInstance::OnMemberDeath(AActor* Killer)
{
	// Find which character died by checking the killer's last victim
	// We need to identify the character from the death event
	AMyCharacter* DeadCharacter = Cast<AMyCharacter>(Killer ? Killer->GetOwner() : nullptr);

	// Since the delegate doesn't pass the character itself, we need to find it differently
	// The character that triggered this event should be in our squad members list
	// For now, let's iterate through squad members and check their health components
	for (const TWeakObjectPtr<AMyCharacter>& WeakMember : SquadMembers)
	{
		if (AMyCharacter* Member = WeakMember.Get())
		{
			if (IsValid(Member) && Member->HealthComponent && Member->HealthComponent->IsDead())
			{
				// Found a dead member - check if we haven't processed their death yet
				FCombatStatus* Status = CombatStatusMap.Find(WeakMember);
				if (Status && Status->bIsAlive)
				{
					// This is the character who just died
					DeadCharacter = Member;
					break;
				}
			}
		}
	}

	if (!DeadCharacter)
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::OnMemberDeath - Could not identify dead character in squad '%s'"), *SquadName.ToString());
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("USquadInstance::OnMemberDeath - Squad '%s' member %s died. Killer: %s"),
		*SquadName.ToString(), *DeadCharacter->GetName(), Killer ? *Killer->GetName() : TEXT("Unknown"));

	// Broadcast ally death event to squad members (for audio reactions)
	OnSquadAllyDied.Broadcast(DeadCharacter);

	// Report the death (updates combat status)
	ReportMemberDeath(DeadCharacter);

	// Check if we should trigger fallback (if enabled)
	// ShouldTriggerFallback() handles checking if there's a next stage available
	if (bEnableFallback && ShouldTriggerFallback())
	{
		TriggerFallback();
	}

	// Request reinforcements when a member dies (if enabled)
	// Also check if current fallback stage allows reinforcements
	bool bAllowReinforcementsAtCurrentStage = true;
	if (CurrentFallbackStage >= 0 && FallbackStages.IsValidIndex(CurrentFallbackStage))
	{
		bAllowReinforcementsAtCurrentStage = FallbackStages[CurrentFallbackStage].bAllowReinforcementsAtThisStage;
	}

	if (bEnableReinforcements && bAllowReinforcementsAtCurrentStage)
	{
		RequestReinforcements();
	}
	else if (bEnableReinforcements && !bAllowReinforcementsAtCurrentStage)
	{
		UE_LOG(LogTemp, Log, TEXT("USquadInstance::OnMemberDeath - Reinforcements disabled at fallback stage %d for squad '%s'"),
			CurrentFallbackStage, *SquadName.ToString());
	}

	// Now that we've processed tactical responses (fallback/reinforcements),
	// unregister the dead character from squad and encounter
	UnregisterMember(DeadCharacter);

	// Unregister from encounter subsystem to update ActiveNPCs count
	if (UWorld* World = GetWorld())
	{
		if (UEncounterSubsystem* EncounterSys = World->GetSubsystem<UEncounterSubsystem>())
		{
			EncounterSys->UnregisterNPC(DeadCharacter);
			UE_LOG(LogTemp, Log, TEXT("USquadInstance::OnMemberDeath - Unregistered %s from encounter subsystem"),
				*DeadCharacter->GetName());
		}
	}
}

bool USquadInstance::ShouldTriggerFallback() const
{
	if (InitialMemberCount == 0 || FallbackStages.Num() == 0)
	{
		return false;
	}

	// Check if there's a next fallback stage available
	int32 NextStageIndex = CurrentFallbackStage + 1;
	if (!FallbackStages.IsValidIndex(NextStageIndex))
	{
		return false; // No more fallback stages
	}

	// Calculate current casualty rate
	int32 DeadCount = InitialMemberCount - AliveCount;
	float CasualtyRate = static_cast<float>(DeadCount) / static_cast<float>(InitialMemberCount);

	// Check if we've reached the next stage's threshold
	const FFallbackStage& NextStage = FallbackStages[NextStageIndex];
	return CasualtyRate >= NextStage.CasualtyThreshold;
}

void USquadInstance::TriggerFallback()
{
	// Check if there's a next fallback stage available
	int32 NextStageIndex = CurrentFallbackStage + 1;
	if (!FallbackStages.IsValidIndex(NextStageIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::TriggerFallback - No more fallback stages available for squad '%s'"), *SquadName.ToString());
		return;
	}

	const FFallbackStage& NextStage = FallbackStages[NextStageIndex];

	// Validate the fallback stage
	if (!NextStage.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("USquadInstance::TriggerFallback - Invalid fallback stage[%d] for squad '%s'"), NextStageIndex, *SquadName.ToString());
		return;
	}

	// Advance to next fallback stage
	CurrentFallbackStage = NextStageIndex;

	// Store old NavSpaces count for logging, then REPLACE entire array with retreat spaces
	int32 OldNavSpaceCount = NavSpaces.Num();
	NavSpaces = NextStage.RetreatNavSpaces;

	UE_LOG(LogTemp, Warning, TEXT("USquadInstance::TriggerFallback - Squad '%s' retreating to stage %d '%s'! Casualties: %d/%d (%.1f%%), NavSpaces: %d -> %d"),
		*SquadName.ToString(),
		CurrentFallbackStage,
		*NextStage.StageName.ToString(),
		InitialMemberCount - AliveCount,
		InitialMemberCount,
		(1.0f - static_cast<float>(AliveCount) / InitialMemberCount) * 100.0f,
		OldNavSpaceCount,
		NavSpaces.Num());

	// Change squad state to Retreating (also broadcasts OnSquadStateChanged delegate)
	SetSquadState(ESquadState::Retreating);

	// Notify all squad members to retreat to new positions
	TArray<AMyCharacter*> ValidMembers = GetValidMembers();
	for (AMyCharacter* Member : ValidMembers)
	{
		// TODO: Set blackboard key "bSquadInFallback" to true
		// TODO: Set blackboard key "FallbackNavSpaces" to new NavSpaces array
		// This will be picked up by behavior trees to move to retreat positions
		UE_LOG(LogTemp, Log, TEXT("  - Notifying %s to retreat to stage %d"), *Member->GetName(), CurrentFallbackStage);
	}
}

void USquadInstance::RequestReinforcements()
{
	// Check if reinforcements are enabled
	if (!bEnableReinforcements)
	{
		return;
	}

	// Check if we've hit the max reinforcement limit
	if (MaxTotalReinforcements > 0 && TotalReinforcementsSpawned >= MaxTotalReinforcements)
	{
		UE_LOG(LogTemp, Warning, TEXT("USquadInstance::RequestReinforcements - Squad '%s' has reached max reinforcements (%d/%d)"),
			*SquadName.ToString(), TotalReinforcementsSpawned, MaxTotalReinforcements);
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("USquadInstance::RequestReinforcements - Squad '%s' requesting %d reinforcements! Alive: %d, Total spawned: %d/%d"),
		*SquadName.ToString(), ReinforcementsPerDeath, AliveCount, TotalReinforcementsSpawned,
		MaxTotalReinforcements > 0 ? MaxTotalReinforcements : -1);

	// Broadcast reinforcement request through parent encounter
	if (ParentEncounter)
	{
		ParentEncounter->OnReinforcementRequested.Broadcast(SquadIndex, SquadName);
		UE_LOG(LogTemp, Log, TEXT("  - Reinforcement request broadcasted for squad[%d] '%s'"), SquadIndex, *SquadName.ToString());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("  - Cannot request reinforcements: No parent encounter"));
	}
}

void USquadInstance::TriggerAdvance()
{
	UE_LOG(LogTemp, Log, TEXT("USquadInstance::TriggerAdvance - Squad '%s' advancing"), *SquadName.ToString());

	// Change squad state to Advancing (also broadcasts OnSquadAdvance delegate)
	SetSquadState(ESquadState::Advancing);
}

void USquadInstance::TriggerFlank()
{
	UE_LOG(LogTemp, Log, TEXT("USquadInstance::TriggerFlank - Squad '%s' flanking"), *SquadName.ToString());

	// Change squad state to Flanking (also broadcasts OnSquadFlank delegate)
	SetSquadState(ESquadState::Flanking);
}
