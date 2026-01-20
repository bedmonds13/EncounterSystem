#include "AudioIntentComponent.h"
#include "WorldAudioCoordinatorSubsystem.h"
#include "AudioIntentDefinitionAsset.h"
#include "AudioIntentTags.h"
#include "../Components/HealthComponent.h"
#include "../MyCharacter.h"
#include "../EncounterSystem/SquadInstance.h"
#include "../EncounterSystem/EncounterCharacterData.h"

UAudioIntentComponent::UAudioIntentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAudioIntentComponent::BeginPlay()
{
	Super::BeginPlay();

	// Cache coordinator reference
	if (UWorld* World = GetWorld())
	{
		Coordinator = World->GetSubsystem<UWorldAudioCoordinatorSubsystem>();
	}

	// Try to get audio definitions from owner's EncounterCharacterData
	if (AMyCharacter* Character = Cast<AMyCharacter>(GetOwner()))
	{
		if (Character->EncounterCharacterData)
		{
			CharacterAudioDefinitions = Character->EncounterCharacterData->AudioDefinitions;

			if (CharacterAudioDefinitions)
			{
				UE_LOG(LogTemp, Log, TEXT("AudioIntentComponent: Using character-type audio definitions from %s"),
					*CharacterAudioDefinitions->GetName());
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("AudioIntentComponent: No audio definitions assigned to %s, will use global fallback if available"),
					*Character->EncounterCharacterData->GetName());
			}
		}

		// Bind to OnSquadRegistered delegate to know when to bind squad events
		Character->OnSquadRegistered.AddDynamic(this, &UAudioIntentComponent::BindToSquadEvents);
	}

	// Bind to owner's component events
	BindToOwnerComponents();
}

void UAudioIntentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Unbind delegates to prevent dangling references
	AActor* Owner = GetOwner();
	if (Owner)
	{
		// Unbind from HealthComponent
		if (UHealthComponent* HealthComp = Owner->FindComponentByClass<UHealthComponent>())
		{
			HealthComp->OnDamageTaken.RemoveDynamic(this, &UAudioIntentComponent::HandleDamageTaken);
			HealthComp->OnDeath.RemoveDynamic(this, &UAudioIntentComponent::HandleDeath);
		}

		// Unbind from MyCharacter OnSquadRegistered
		if (AMyCharacter* Character = Cast<AMyCharacter>(Owner))
		{
			Character->OnSquadRegistered.RemoveDynamic(this, &UAudioIntentComponent::BindToSquadEvents);
		}

		// Unbind from squad events (only if we actually bound)
		if (bBoundToSquadEvents)
		{
			if (AMyCharacter* Character = Cast<AMyCharacter>(Owner))
			{
				if (USquadInstance* Squad = Character->GetSquadInstance())
				{
					Squad->OnSquadAllyDied.RemoveDynamic(this, &UAudioIntentComponent::HandleAllyDeath);
					Squad->OnSquadStateChanged.RemoveDynamic(this, &UAudioIntentComponent::HandleSquadStateChanged);
					Squad->OnSquadInitialContact.RemoveDynamic(this, &UAudioIntentComponent::HandleInitialContact);
				}
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}

void UAudioIntentComponent::BindToOwnerComponents()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// Bind to HealthComponent events (always available)
	if (UHealthComponent* HealthComp = Owner->FindComponentByClass<UHealthComponent>())
	{
		HealthComp->OnDamageTaken.AddDynamic(this, &UAudioIntentComponent::HandleDamageTaken);
		HealthComp->OnDeath.AddDynamic(this, &UAudioIntentComponent::HandleDeath);
	}

	// Note: Squad events are bound later via BindToSquadEvents() after squad registration
}

void UAudioIntentComponent::BindToSquadEvents()
{
	// Prevent double-binding
	if (bBoundToSquadEvents)
	{
		return;
	}

	AMyCharacter* Character = Cast<AMyCharacter>(GetOwner());
	if (!Character)
	{
		return;
	}

	USquadInstance* Squad = Character->GetSquadInstance();
	if (!Squad)
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioIntentComponent::BindToSquadEvents - Character %s has no squad instance yet"), *Character->GetName());
		return;
	}

	// Bind to squad event delegates
	Squad->OnSquadAllyDied.AddDynamic(this, &UAudioIntentComponent::HandleAllyDeath);
	Squad->OnSquadStateChanged.AddDynamic(this, &UAudioIntentComponent::HandleSquadStateChanged);
	Squad->OnSquadInitialContact.AddDynamic(this, &UAudioIntentComponent::HandleInitialContact);

	bBoundToSquadEvents = true;

	UE_LOG(LogTemp, Log, TEXT("AudioIntentComponent::BindToSquadEvents - Bound to squad events for %s (Squad: %s)"),
		*Character->GetName(), *Squad->SquadName.ToString());
}

void UAudioIntentComponent::SubmitAudioIntent(FGameplayTag IntentTag, EAudioIntentPriority Priority)
{
	SubmitIntentInternal(IntentTag, Priority);
}

void UAudioIntentComponent::HandleDamageTaken(AActor* DamagedActor, float Damage, AActor* DamageCauser, AController* InstigatedBy)
{
	// Only react if damage exceeds threshold
	if (Damage >= DamageThreshold)
	{
		SubmitIntentInternal(AudioIntentTags::Combat_UnderFire, EAudioIntentPriority::High);
	}
}

void UAudioIntentComponent::HandleDeath(AActor* Killer)
{
	// Character is dying - could trigger death sound here if desired
	// For now, we let squad members react to this death via HandleAllyDeath
	SubmitIntentInternal(AudioIntentTags::Combat_Death, EAudioIntentPriority::High);
}

void UAudioIntentComponent::HandleAllyDeath(AActor* DeadAlly)
{
	// Random chance to react to ally death (not everyone reacts)
	if (FMath::FRand() < AllyDeathReactionChance)
	{
		SubmitIntentInternal(AudioIntentTags::Combat_AllyDown, EAudioIntentPriority::High);
	}
}

void UAudioIntentComponent::HandleSquadStateChanged(ESquadState OldState, ESquadState NewState)
{
	// Submit audio intent based on new squad state
	switch (NewState)
	{
		case ESquadState::Advancing:
			SubmitIntentInternal(AudioIntentTags::Combat_Advance, EAudioIntentPriority::Medium);
			break;

		case ESquadState::Retreating:
			// Only play retreat audio if character is alive
			if (UHealthComponent* HealthComponent = GetOwner()->FindComponentByClass<UHealthComponent>())
			{
				if (!HealthComponent->IsDead())
				{
					SubmitIntentInternal(AudioIntentTags::Combat_Retreat, EAudioIntentPriority::High);
				}
			}
			break;

		case ESquadState::Flanking:
			SubmitIntentInternal(AudioIntentTags::Combat_Flank, EAudioIntentPriority::Medium);
			break;

		default:
			// No audio intent for Idle, InCombat, or Regrouping states
			break;
	}
}

void UAudioIntentComponent::HandleInitialContact(
	AActor* DamagedMember,
	AActor* Instigator,
	FVector DamageLocation,
	float Damage,
	AController* InstigatedBy)
{
	AMyCharacter* OwnerChar = Cast<AMyCharacter>(GetOwner());
	if (!OwnerChar)
	{
		return;
	}

	FVector OwnerLocation = OwnerChar->GetActorLocation();
	float Distance = FVector::Dist(OwnerLocation, DamageLocation);

	if (DamagedMember == OwnerChar)
	{
		// This character was hit - "Taking fire!"
		SubmitIntentInternal(AudioIntentTags::Combat_TakingFire, EAudioIntentPriority::High);
	}
	else
	{
		// Nearby ally hit - "Contact!"
		// Closer = higher priority
		EAudioIntentPriority Priority = Distance < 1000.0f ?
			EAudioIntentPriority::High : EAudioIntentPriority::Medium;

		SubmitIntentInternal(AudioIntentTags::Combat_Contact, Priority);
	}
}

void UAudioIntentComponent::SubmitIntentInternal(FGameplayTag IntentTag, EAudioIntentPriority Priority)
{
	if (!Coordinator || !GetOwner())
	{
		return;
	}

	FAudioIntent Intent;
	Intent.IntentTag = IntentTag;
	Intent.Speaker = GetOwner();
	Intent.WorldLocation = GetOwner()->GetActorLocation();

	// Apply character-type audio definition defaults if available
	if (CharacterAudioDefinitions)
	{
		FAudioIntentDefinition* Def = CharacterAudioDefinitions->FindDefinition(IntentTag);
		if (Def)
		{
			Intent.Priority = Def->Priority;
			Intent.Category = Def->Category;
			Intent.CooldownSeconds = Def->DefaultCooldown;
			Intent.MaxRadius = Def->MaxRadius;
			Intent.CooldownGroupTag = Def->CooldownGroupTag;
		}
		else
		{
			// Intent tag not found in character audio definitions - don't submit
			UE_LOG(LogTemp, Warning, TEXT("AudioIntentComponent: Intent tag '%s' not found in character audio definitions for %s - skipping"),
				*IntentTag.ToString(), *GetOwner()->GetName());
			return;
		}
	}
	else
	{
		// No character-type audio - check if global definitions exist
		if (!Coordinator->GetIntentDefinitions())
		{
			UE_LOG(LogTemp, Warning, TEXT("AudioIntentComponent: No character or global audio definitions available for %s - skipping intent '%s'"),
				*GetOwner()->GetName(), *IntentTag.ToString());
			return;
		}

		// Use fallback values - global coordinator will apply definition defaults
		Intent.Priority = Priority;
		Intent.Category = EAudioIntentCategory::Combat;
	}

	Coordinator->SubmitIntent(Intent, CharacterAudioDefinitions);
}
