


#include "MyCharacter.h"
#include "EncounterSystem/EncounterSubsystem.h"
#include "EncounterSystem/EncounterInstance.h"
#include "EncounterSystem/SquadInstance.h"
#include "EncounterSystem/PatrolSpline.h"
#include "EncounterSystem/Encounter.h"
#include "AudioSystem/AudioIntentComponent.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"

// Sets default values
AMyCharacter::AMyCharacter()
{
 	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

	// Initialize character type
	bIsPlayer = false; // Default to NPC, set to true in player Blueprint

	// Initialize encounter tracking
	bIsRegisteredToEncounter = false;
	AssignedEncounterID = FGuid(); // Invalid GUID initially
	EncounterCharacterData = nullptr;
	EncounterInstance = nullptr;

	// Initialize squad tracking
	AssignedSquadIndex = -1;
	AssignedSquadName = NAME_None;

	// Initialize patrol tracking
	AssignedPatrolSpline = nullptr;
	CurrentPatrolPointIndex = 0;
	bPatrolInReverse = false;

	//Create actor components
	HealthComponent = CreateDefaultSubobject<UHealthComponent>("HealthComponent");
	AudioIntentComponent = CreateDefaultSubobject<UAudioIntentComponent>("AudioIntentComponent");

}

// Called when the game starts or when spawned
void AMyCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Initialize AI from encounter character data if available
	if (EncounterCharacterData && EncounterCharacterData->IsValid())
	{
		InitializeAIFromData();
	}

	// Register to encounter if we have a valid encounter ID
	if (AssignedEncounterID.IsValid())
	{
		RegisterToEncounter();
	}

	// Bind to death event to handle encounter cleanup
	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddDynamic(this, &AMyCharacter::OnDeath);
	}
}

void AMyCharacter::Destroyed()
{
	// Unregister from encounter when destroyed
	UnregisterFromEncounter();

	Super::Destroyed();
}

void AMyCharacter::OnDeath_Implementation(AActor* Killer)
{
	UE_LOG(LogTemp, Log, TEXT("AMyCharacter::OnDeath - %s died. Killer: %s"),
		*GetName(),
		Killer ? *Killer->GetName() : TEXT("Unknown"));

	if (bIsPlayer)
	{
		// Player death - fail the assigned encounter
		FailAssignedEncounter();
	}
	else
	{
		// NPC death - squad will handle unregistration after processing tactical responses
		// This ensures fallback/reinforcements are triggered before the character is removed
		UE_LOG(LogTemp, Log, TEXT("AMyCharacter::OnDeath - NPC death, squad will handle cleanup"));
	}

	// Blueprint implementable events will be called automatically after this
	// Override OnDeath in Blueprint to add custom death behavior:
	// - Disable AI
	// - Play death animation
	// - Start ragdoll
	// - Spawn VFX/SFX
	// - Schedule actor destruction
}

void AMyCharacter::InitializeAIFromData()
{
	// Get the AI controller
	AAIController* AIController = Cast<AAIController>(GetController());
	if (!AIController)
	{
		UE_LOG(LogTemp, Warning, TEXT("AMyCharacter::InitializeAIFromData - %s does not have an AI controller"),
			*GetName());
		return;
	}

	// Validate data asset
	if (!EncounterCharacterData || !EncounterCharacterData->IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("AMyCharacter::InitializeAIFromData - Invalid EncounterCharacterData on %s"),
			*GetName());
		return;
	}

	// Start behavior tree (this automatically initializes the blackboard from the behavior tree's BlackboardAsset)
	if (EncounterCharacterData->BehaviorTree)
	{
		bool bSuccess = AIController->RunBehaviorTree(EncounterCharacterData->BehaviorTree);
		if (bSuccess)
		{
			UE_LOG(LogTemp, Log, TEXT("AMyCharacter::InitializeAIFromData - Started behavior tree %s with blackboard %s for %s"),
				*EncounterCharacterData->BehaviorTree->GetName(),
				*EncounterCharacterData->BlackboardAsset->GetName(),
				*GetName());
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("AMyCharacter::InitializeAIFromData - Failed to start behavior tree for %s"),
				*GetName());
		}
	}
}

// Called every frame
void AMyCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

// Called to bind functionality to input
void AMyCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

}

bool AMyCharacter::CanBeSeenFrom(const FVector& ObserverLocation, FVector& OutSeenLocation, int32& NumberOfLoSChecksPerformed, float& OutSightStrength, const AActor* IgnoreActor , const bool* bWasVisible, int32* UserData) const
{
	static const FName Name_AILineOfSight = FName(TEXT("TestPawnLineOfSight"));
	FHitResult HitResults;
	FVector SightTargetLocation = GetMesh()->GetSocketLocation("head");

	bool hit = GetWorld()->LineTraceSingleByChannel(HitResults, ObserverLocation, SightTargetLocation, ECC_Visibility, FCollisionQueryParams(Name_AILineOfSight, false, IgnoreActor));
	if (!hit || (IsValid(HitResults.GetActor()) && HitResults.GetActor()->IsOwnedBy(this)))
	{
		OutSeenLocation = SightTargetLocation;
		OutSightStrength = 1;
		return true;
	}
	OutSightStrength = 0;
	return false;
}

void AMyCharacter::RegisterToEncounter()
{
	// Already registered
	if (bIsRegisteredToEncounter)
	{
		return;
	}

	// Check if we have a valid encounter ID
	if (!AssignedEncounterID.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("AMyCharacter::RegisterToEncounter - No valid encounter ID assigned to %s"),
			*GetName());
		return;
	}

	// Get encounter subsystem
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UEncounterSubsystem* EncounterSys = World->GetSubsystem<UEncounterSubsystem>();
	if (!EncounterSys)
	{
		UE_LOG(LogTemp, Error, TEXT("AMyCharacter::RegisterToEncounter - Failed to get EncounterSubsystem"));
		return;
	}

	// Register to the subsystem
	if (EncounterSys->RegisterNPC(this, AssignedEncounterID))
	{
		bIsRegisteredToEncounter = true;

		// Cache the encounter instance reference for easy access by behavior tree
		EncounterInstance = EncounterSys->GetEncounterInstance(AssignedEncounterID);

		UE_LOG(LogTemp, Log, TEXT("NPC %s registered to encounter %s"),
			*GetName(),
			*AssignedEncounterID.ToString());

		// Broadcast squad registration if we're in a squad
		if (IsInSquad())
		{
			OnSquadRegistered.Broadcast();
		}
	}
}

void AMyCharacter::UnregisterFromEncounter()
{
	if (!bIsRegisteredToEncounter)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UEncounterSubsystem* EncounterSys = World->GetSubsystem<UEncounterSubsystem>();
	if (EncounterSys)
	{
		EncounterSys->UnregisterNPC(this);
		bIsRegisteredToEncounter = false;

		// Clear the cached encounter instance reference
		EncounterInstance = nullptr;

		UE_LOG(LogTemp, Log, TEXT("NPC %s unregistered from encounter"), *GetName());
	}
}

void AMyCharacter::OnAggroTriggered(AActor* Target)
{
	// This is called when NPC detects player/enemy
	// Common triggers: AI sight perception, damage received, etc.

	UE_LOG(LogTemp, Log, TEXT("NPC %s triggered aggro on target %s"),
		*GetName(),
		Target ? *Target->GetName() : TEXT("None"));

	// Register to encounter system
	RegisterToEncounter();

	// TODO: Additional combat logic
	// - Start AI combat behavior tree
	// - Set player target in encounter instance
	// - Trigger combat animations/sounds
}

TArray<AMyCharacter*> AMyCharacter::GetSquadMembers() const
{
	TArray<AMyCharacter*> SquadMembers;

	// Need valid squad assignment and encounter instance
	if (!IsInSquad() || !EncounterInstance)
	{
		return SquadMembers;
	}

	// Iterate through all NPCs in encounter and filter by squad index
	for (AMyCharacter* NPC : EncounterInstance->ActiveNPCs)
	{
		if (IsValid(NPC) && NPC->AssignedSquadIndex == AssignedSquadIndex)
		{
			SquadMembers.Add(NPC);
		}
	}

	return SquadMembers;
}

USquadInstance* AMyCharacter::GetSquadInstance() const
{
	// Need valid squad assignment and encounter instance
	if (!IsInSquad() || !EncounterInstance)
	{
		return nullptr;
	}

	// Get squad instance from encounter
	return EncounterInstance->GetSquadInstance(AssignedSquadIndex);
}

void AMyCharacter::ReportTacticalActionComplete()
{
	if (USquadInstance* Squad = GetSquadInstance())
	{
		Squad->ReportMemberTacticalActionComplete(this);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("AMyCharacter::ReportTacticalActionComplete - %s is not in a squad"), *GetName());
	}
}

// Patrol Functions

FVector AMyCharacter::GetCurrentPatrolPoint() const
{
	if (!HasPatrolRoute())
	{
		return FVector::ZeroVector;
	}

	return AssignedPatrolSpline->GetPatrolPointLocation(CurrentPatrolPointIndex);
}

FVector AMyCharacter::AdvanceToNextPatrolPoint()
{
	if (!HasPatrolRoute())
	{
		return FVector::ZeroVector;
	}

	// Get next patrol index based on loop mode
	CurrentPatrolPointIndex = AssignedPatrolSpline->GetNextPatrolPointIndex(CurrentPatrolPointIndex, bPatrolInReverse);

	return GetCurrentPatrolPoint();
}

int32 AMyCharacter::GetPatrolPointCount() const
{
	if (!HasPatrolRoute())
	{
		return 0;
	}

	return AssignedPatrolSpline->GetNumberOfPatrolPoints();
}

void AMyCharacter::ResetPatrolToStart()
{
	CurrentPatrolPointIndex = 0;
	bPatrolInReverse = false;

	UE_LOG(LogTemp, Log, TEXT("AMyCharacter::ResetPatrolToStart - %s patrol reset to start"), *GetName());
}

// Player-Specific Functions

void AMyCharacter::AssignToEncounter(AActor* EncounterActor)
{
	AEncounter* Encounter = Cast<AEncounter>(EncounterActor);
	if (!Encounter)
	{
		UE_LOG(LogTemp, Error, TEXT("AMyCharacter::AssignToEncounter - Invalid encounter actor"));
		return;
	}

	// Get the encounter's instance ID
	if (Encounter->EncounterInstanceID.IsValid())
	{
		AssignedEncounterID = Encounter->EncounterInstanceID;
		UE_LOG(LogTemp, Log, TEXT("AMyCharacter::AssignToEncounter - Player %s assigned to encounter %s"),
			*GetName(), *AssignedEncounterID.ToString());

		// Set player as the encounter's PlayerTarget
		UWorld* World = GetWorld();
		if (World)
		{
			UEncounterSubsystem* EncounterSys = World->GetSubsystem<UEncounterSubsystem>();
			if (EncounterSys)
			{
				UEncounterInstance* Instance = EncounterSys->GetEncounterInstance(AssignedEncounterID);
				if (Instance)
				{
					Instance->SetPlayerTarget(this);
					UE_LOG(LogTemp, Log, TEXT("AMyCharacter::AssignToEncounter - Set %s as PlayerTarget"), *GetName());
				}
			}
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("AMyCharacter::AssignToEncounter - Encounter %s has no valid instance ID. Call SpawnCharacters() first."),
			*Encounter->GetName());
	}
}

void AMyCharacter::FailAssignedEncounter()
{
	// Only fail if player has an assigned encounter
	if (!AssignedEncounterID.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("AMyCharacter::FailAssignedEncounter - Player %s died but has no assigned encounter"), *GetName());
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UEncounterSubsystem* EncounterSys = World->GetSubsystem<UEncounterSubsystem>();
	if (!EncounterSys)
	{
		return;
	}

	UEncounterInstance* Instance = EncounterSys->GetEncounterInstance(AssignedEncounterID);
	if (Instance && Instance->EncounterState == EEncounterState::Active)
	{
		UE_LOG(LogTemp, Log, TEXT("AMyCharacter::FailAssignedEncounter - Player %s died - failing encounter %s"),
			*GetName(), *AssignedEncounterID.ToString());
		Instance->FailEncounter();
	}
}

