#include "Encounter.h"
#include "EncounterSubsystem.h"
#include "EncounterCharacterData.h"
#include "EncounterInstance.h"
#include "SquadInstance.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Misc/DataValidation.h"

// Sets default values
AEncounter::AEncounter()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
}

// Called when the game starts or when spawned
void AEncounter::BeginPlay()
{
	Super::BeginPlay();

	// Auto-migrate deprecated properties if needed
	MigrateDeprecatedPropertiesToSquads();

	// Validate squads (warnings only, don't block)
	TArray<FString> ValidationErrors;
	if (!ValidateSquads(ValidationErrors))
	{
		UE_LOG(LogTemp, Warning, TEXT("AEncounter::BeginPlay - Validation warnings for encounter %s:"), *GetName());
		for (const FString& Error : ValidationErrors)
		{
			UE_LOG(LogTemp, Warning, TEXT("  - %s"), *Error);
		}
	}
}

void AEncounter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Attach all NavSpaces to this encounter so they move together in editor
	AttachAllNavSpaces();
}

// Called every frame
void AEncounter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

#if WITH_EDITOR
	// Draw fallback debug visualization continuously in editor (not during PIE)
	// ShouldTickIfViewportsOnly() allows this to tick in editor viewports
	if (bShowFallbackDebug && GetWorld() && !GetWorld()->IsGameWorld())
	{
		DrawFallbackDebugVisualization();
	}
#endif
}

void AEncounter::SpawnCharacters(){
	// Get the encounter subsystem
	UEncounterSubsystem* EncounterSys = GetEncounterSubsystem();
	if (!EncounterSys)
	{
		UE_LOG(LogTemp, Error, TEXT("AEncounter::SpawnCharacters - Failed to get EncounterSubsystem"));
		return;
	}

	// Validate squads before spawning (warnings only, continue anyway)
	TArray<FString> ValidationErrors;
	if (!ValidateSquads(ValidationErrors))
	{
		UE_LOG(LogTemp, Warning, TEXT("AEncounter::SpawnCharacters - Validation warnings (will attempt to spawn anyway):"));
		for (const FString& Error : ValidationErrors)
		{
			UE_LOG(LogTemp, Warning, TEXT("  - %s"), *Error);
		}
	}

	// If no squads at all, we can't spawn anything
	if (Squads.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("AEncounter::SpawnCharacters - No squads defined, nothing to spawn"));
		return;
	}

	// Create encounter instance in subsystem
	// NOTE: We pass the first squad's first NavSpace for backward compatibility with subsystem
	ANavigationSpace* PrimaryNavSpace = (Squads.Num() > 0 && Squads[0].NavSpaces.Num() > 0) ? Squads[0].NavSpaces[0] : nullptr;
	EncounterInstanceID = EncounterSys->CreateEncounterInstance(
		PrimaryNavSpace,
		GetActorLocation(),
		this
	);

	if (!EncounterInstanceID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("AEncounter::SpawnCharacters - Failed to create encounter instance"));
		return;
	}

	// Bind to encounter instance events
	UEncounterInstance* EncounterInstance = EncounterSys->GetEncounterInstance(EncounterInstanceID);
	if (EncounterInstance)
	{
		EncounterInstance->OnCompleted.AddDynamic(this, &AEncounter::OnInstanceCompleted);
		EncounterInstance->OnFailed.AddDynamic(this, &AEncounter::OnInstanceFailed);
		UE_LOG(LogTemp, Log, TEXT("AEncounter::SpawnCharacters - Bound to encounter instance events"));
	}

	UE_LOG(LogTemp, Log, TEXT("AEncounter::SpawnCharacters - Starting spawn for encounter %s with %d squads"),
	       *EncounterInstanceID.ToString(), Squads.Num());

	// Track total spawned for logging
	int32 TotalSpawned = 0;
	int32 TotalFailed = 0;

	// Iterate through each squad
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); SquadIndex++)
	{
		const FEncounterSquadData& Squad = Squads[SquadIndex];

		if (!Squad.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("AEncounter::SpawnCharacters - Skipping invalid squad[%d] '%s'"),
			       SquadIndex, *Squad.SquadName.ToString());
			continue;
		}

		UE_LOG(LogTemp, Log, TEXT("AEncounter::SpawnCharacters - Spawning squad[%d] '%s' with %d NavSpaces"),
		       SquadIndex, *Squad.SquadName.ToString(), Squad.NavSpaces.Num());

		// CHANGED: Aggregate spawn points from ALL NavSpaces
		TArray<FVector> AggregatedSpawnLocations;

		for (TObjectPtr<ANavigationSpace> NavSpace : Squad.NavSpaces)
		{
			if (!NavSpace)
			{
				UE_LOG(LogTemp, Warning, TEXT("AEncounter::SpawnCharacters - Null NavSpace in squad[%d] '%s', skipping"),
				       SquadIndex, *Squad.SquadName.ToString());
				continue;
			}

			TArray<AActor*> NavActors;
			TArray<FVector> NavLocations;
			NavSpace->GetNavContext(NavActors, NavLocations);

			if (NavLocations.Num() > 0)
			{
				AggregatedSpawnLocations.Append(NavLocations);
				UE_LOG(LogTemp, Log, TEXT("  - NavSpace '%s' provided %d spawn points"),
				       *NavSpace->GetName(), NavLocations.Num());
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("  - NavSpace '%s' returned no spawn locations"),
				       *NavSpace->GetName());
			}
		}

		// Fallback if no spawn locations found
		if (AggregatedSpawnLocations.Num() == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("AEncounter::SpawnCharacters - Squad[%d] '%s' NavSpaces returned no spawn locations. Falling back to encounter location."),
			       SquadIndex, *Squad.SquadName.ToString());
			AggregatedSpawnLocations.Add(GetActorLocation());
		}

		UE_LOG(LogTemp, Log, TEXT("  - Total aggregated spawn points: %d"), AggregatedSpawnLocations.Num());

		// Rename variable for clarity
		TArray<FVector>& SpawnLocations = AggregatedSpawnLocations;

		// Track spawn location index for distribution
		int32 SpawnLocationIndex = 0;

		// Iterate through each character type in the squad
		for (int32 EntryIndex = 0; EntryIndex < Squad.CharactersToSpawn.Num(); EntryIndex++)
		{
			const FCharacterSpawnEntry& Entry = Squad.CharactersToSpawn[EntryIndex];

			if (!Entry.IsValid())
			{
				UE_LOG(LogTemp, Warning, TEXT("AEncounter::SpawnCharacters - Skipping invalid entry[%d] in squad[%d] '%s'"),
				       EntryIndex, SquadIndex, *Squad.SquadName.ToString());
				continue;
			}

			// Spawn the specified amount of this character type
			for (int32 InstanceIndex = 0; InstanceIndex < Entry.Amount; InstanceIndex++)
			{
				FVector SpawnLocation;

				// Check if this entry has a patrol spline assigned
				if (Entry.PatrolSpline && Entry.PatrolSpline->IsValid())
				{
					// Use the first point of the patrol spline as spawn location
					SpawnLocation = Entry.PatrolSpline->GetStartLocation();

					UE_LOG(LogTemp, Log, TEXT("  Using patrol spline '%s' spawn location for character instance %d"),
						*Entry.PatrolSpline->GetName(), InstanceIndex);
				}
				else
				{
					// Use NavSpace locations (existing behavior)
					if (SpawnLocations.Num() > 0)
					{
						SpawnLocation = SpawnLocations[SpawnLocationIndex % SpawnLocations.Num()];
						SpawnLocationIndex++;
					}
					else
					{
						// Ultimate fallback: encounter location with offset
						SpawnLocation = GetActorLocation() + FVector(TotalSpawned * 200.0f, 0, 0);
					}
				}

				// Use helper function to spawn character
				AMyCharacter* SpawnedCharacter = SpawnCharacterInstance(Entry, SquadIndex, Squad.SquadName, SpawnLocation);

				if (SpawnedCharacter)
				{
					TotalSpawned++;
					UE_LOG(LogTemp, Log, TEXT("  Spawned character %s for squad[%d] '%s' at location %s"),
					    *SpawnedCharacter->GetName(),
					    SquadIndex,
					    *Squad.SquadName.ToString(),
					    *SpawnLocation.ToString());
				}
				else
				{
					TotalFailed++;
					UE_LOG(LogTemp, Error, TEXT("  Failed to spawn character for squad[%d] '%s'"),
					    SquadIndex,
					    *Squad.SquadName.ToString());
				}
			}
		}

		UE_LOG(LogTemp, Log, TEXT("AEncounter::SpawnCharacters - Completed squad[%d] '%s'"),
		       SquadIndex, *Squad.SquadName.ToString());
	}

	UE_LOG(LogTemp, Log, TEXT("AEncounter::SpawnCharacters - Completed encounter %s: %d spawned, %d failed"),
	       *EncounterInstanceID.ToString(), TotalSpawned, TotalFailed);
}

void AEncounter::AddNavPoint(FVector NewPoint)
{

}

void AEncounter::RemoveNavPoint(FVector NewPoint)
{
}

bool AEncounter::IsUsingDeprecatedSystem() const
{
	// Using deprecated system if:
	// 1. Squads array is empty AND
	// 2. Old CharactersToSpawn has entries OR old NavSpace is set
	return Squads.Num() == 0 &&
	       (CharactersToSpawn_DEPRECATED.Num() > 0 || NavSpace_DEPRECATED != nullptr);
}

void AEncounter::MigrateDeprecatedPropertiesToSquads()
{
	// Only migrate if using deprecated system
	if (!IsUsingDeprecatedSystem())
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("AEncounter::MigrateDeprecatedPropertiesToSquads - Migrating deprecated flat-list to squad system for encounter %s"), *GetName());

	// Create a single "Default" squad from deprecated data
	FEncounterSquadData DefaultSquad;
	DefaultSquad.SquadName = FName(TEXT("Default"));

	// CHANGED: Migrate NavSpace to NavSpaces array
	if (NavSpace_DEPRECATED)
	{
		DefaultSquad.NavSpaces.Add(NavSpace_DEPRECATED);
	}

	// Migrate characters - convert each data asset to a spawn entry with Amount=1
	for (UEncounterCharacterData* CharData : CharactersToSpawn_DEPRECATED)
	{
		if (CharData && CharData->IsValid())
		{
			FCharacterSpawnEntry Entry;
			Entry.CharacterData = CharData;
			Entry.Amount = 1;
			DefaultSquad.CharactersToSpawn.Add(Entry);
		}
	}

	// Add default squad to Squads array
	if (DefaultSquad.IsValid())
	{
		Squads.Add(DefaultSquad);
		UE_LOG(LogTemp, Log, TEXT("AEncounter::MigrateDeprecatedPropertiesToSquads - Created 'Default' squad with %d characters and %d NavSpace(s)"),
		       DefaultSquad.CharactersToSpawn.Num(),
		       DefaultSquad.NavSpaces.Num());
	}
}

bool AEncounter::ValidateSquads(TArray<FString>& OutErrors) const
{
	OutErrors.Empty();

	if (Squads.Num() == 0)
	{
		OutErrors.Add(TEXT("No squads defined"));
		return false;
	}

	for (int32 i = 0; i < Squads.Num(); i++)
	{
		const FEncounterSquadData& Squad = Squads[i];

		if (Squad.SquadName == NAME_None)
		{
			OutErrors.Add(FString::Printf(TEXT("Squad[%d]: No squad name set"), i));
		}

		// CHANGED: Validate NavSpaces array
		if (Squad.NavSpaces.Num() == 0)
		{
			OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s': No NavigationSpaces assigned (must have at least one)"),
			    i, *Squad.SquadName.ToString()));
		}
		else
		{
			// Check for null entries in NavSpaces array
			for (int32 j = 0; j < Squad.NavSpaces.Num(); j++)
			{
				if (!Squad.NavSpaces[j])
				{
					OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s': NavSpaces[%d] is null"),
					    i, *Squad.SquadName.ToString(), j));
				}
			}
		}

		if (Squad.CharactersToSpawn.Num() == 0)
		{
			OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s': No characters to spawn"),
			    i, *Squad.SquadName.ToString()));
		}

		for (int32 j = 0; j < Squad.CharactersToSpawn.Num(); j++)
		{
			const FCharacterSpawnEntry& Entry = Squad.CharactersToSpawn[j];

			if (!Entry.CharacterData)
			{
				OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s', Entry[%d]: Null CharacterData"),
				    i, *Squad.SquadName.ToString(), j));
			}
			else if (!Entry.CharacterData->IsValid())
			{
				OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s', Entry[%d]: Invalid CharacterData"),
				    i, *Squad.SquadName.ToString(), j));
			}

			if (Entry.Amount <= 0)
			{
				OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s', Entry[%d]: Amount must be > 0"),
				    i, *Squad.SquadName.ToString(), j));
			}
		}

		// CHANGED: Validate fallback stages
		if (Squad.bEnableFallback && Squad.FallbackStages.Num() > 0)
		{
			for (int32 j = 0; j < Squad.FallbackStages.Num(); j++)
			{
				const FFallbackStage& Stage = Squad.FallbackStages[j];

				if (Stage.RetreatNavSpaces.Num() == 0)
				{
					OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s': FallbackStage[%d] '%s' has no RetreatNavSpaces"),
					    i, *Squad.SquadName.ToString(), j, *Stage.StageName.ToString()));
				}
				else
				{
					// Check for null entries in RetreatNavSpaces array
					for (int32 k = 0; k < Stage.RetreatNavSpaces.Num(); k++)
					{
						if (!Stage.RetreatNavSpaces[k])
						{
							OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s': FallbackStage[%d] '%s' RetreatNavSpaces[%d] is null"),
							    i, *Squad.SquadName.ToString(), j, *Stage.StageName.ToString(), k));
						}
					}
				}

				if (!Stage.IsValid())
				{
					OutErrors.Add(FString::Printf(TEXT("Squad[%d] '%s': FallbackStage[%d] '%s' is invalid"),
					    i, *Squad.SquadName.ToString(), j, *Stage.StageName.ToString()));
				}
			}
		}
	}

	return OutErrors.Num() == 0;
}

int32 AEncounter::GetTotalCharacterCount() const
{
	int32 Total = 0;
	for (const FEncounterSquadData& Squad : Squads)
	{
		Total += Squad.GetTotalCharacterCount();
	}
	return Total;
}

#if WITH_EDITOR
void AEncounter::PostLoad()
{
	Super::PostLoad();

	// Auto-migrate deprecated properties when loading in editor
	MigrateDeprecatedPropertiesToSquads();
}

EDataValidationResult AEncounter::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	// Warn about deprecated properties
	if (IsUsingDeprecatedSystem())
	{
		Context.AddWarning(FText::FromString(TEXT("Using deprecated flat character list. Consider migrating to squad-based system.")));
	}

	// Validate squads (warnings only, not errors)
	TArray<FString> SquadErrors;
	if (!ValidateSquads(SquadErrors))
	{
		for (const FString& Error : SquadErrors)
		{
			Context.AddWarning(FText::FromString(Error));
		}
	}

	return Result;
}

void AEncounter::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	// Attach NavSpaces whenever arrays are modified
	if (PropertyChangedEvent.Property)
	{
		FName PropertyName = PropertyChangedEvent.Property->GetFName();

		// Check if Squads array or any nested NavSpaces/FallbackStages were modified
		if (PropertyName == GET_MEMBER_NAME_CHECKED(AEncounter, Squads) ||
			PropertyName == GET_MEMBER_NAME_CHECKED(FEncounterSquadData, NavSpaces) ||
			PropertyName == GET_MEMBER_NAME_CHECKED(FEncounterSquadData, FallbackStages) ||
			PropertyName == GET_MEMBER_NAME_CHECKED(FFallbackStage, RetreatNavSpaces))
		{
			AttachAllNavSpaces();
		}
	}
}
#endif

UEncounterSubsystem* AEncounter::GetEncounterSubsystem() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	return World->GetSubsystem<UEncounterSubsystem>();
}

void AEncounter::DrawFallbackDebugVisualization() const
{
#if WITH_EDITOR
	if (!GetWorld())
	{
		return;
	}

	// Define colors for different stages
	const TArray<FColor> StageColors = {
		FColor::Yellow,   // Stage 0
		FColor::Orange,   // Stage 1
		FColor::Red,      // Stage 2
		FColor::Magenta,  // Stage 3
		FColor::Purple    // Stage 4+
	};

	// Iterate through each squad
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); SquadIndex++)
	{
		const FEncounterSquadData& Squad = Squads[SquadIndex];

		// Skip if no fallback enabled or no stages
		if (!Squad.bEnableFallback || Squad.FallbackStages.Num() == 0)
		{
			continue;
		}

		// Collect all initial NavSpace positions
		TArray<FVector> PreviousPositions;
		for (TObjectPtr<ANavigationSpace> NavSpace : Squad.NavSpaces)
		{
			if (NavSpace)
			{
				FVector Pos = NavSpace->GetActorLocation();
				PreviousPositions.Add(Pos);

				// Draw initial position markers
				DrawDebugSphere(GetWorld(), Pos, 50.0f, 8, FColor::Green, false, -1.0f, 0, 3.0f);
			}
		}

		// Draw squad label at first initial NavSpace or encounter location
		FVector LabelPosition = PreviousPositions.Num() > 0 ? PreviousPositions[0] : GetActorLocation();
		DrawDebugString(GetWorld(), LabelPosition + FVector(0, 0, 100),
			FString::Printf(TEXT("%s - Initial (%d areas)"), *Squad.SquadName.ToString(), PreviousPositions.Num()),
			nullptr, FColor::Green, 0.0f, true);

		// Draw connections through each fallback stage
		for (int32 StageIndex = 0; StageIndex < Squad.FallbackStages.Num(); StageIndex++)
		{
			const FFallbackStage& Stage = Squad.FallbackStages[StageIndex];
			FColor StageColor = StageColors[FMath::Min(StageIndex, StageColors.Num() - 1)];

			// Collect all retreat positions for this stage
			TArray<FVector> CurrentStagePositions;

			// Draw all retreat NavSpaces for this stage
			for (int32 NavIndex = 0; NavIndex < Stage.RetreatNavSpaces.Num(); NavIndex++)
			{
				if (!Stage.RetreatNavSpaces[NavIndex])
				{
					continue;
				}

				FVector StagePosition = Stage.RetreatNavSpaces[NavIndex]->GetActorLocation();
				CurrentStagePositions.Add(StagePosition);

				// Draw arrows from ALL previous positions to this retreat NavSpace
				for (const FVector& PrevPos : PreviousPositions)
				{
					DrawDebugDirectionalArrow(GetWorld(), PrevPos, StagePosition,
						500.0f, StageColor, false, -1.0f, 0, 5.0f);
				}

				// Draw stage marker
				DrawDebugSphere(GetWorld(), StagePosition, 50.0f, 8, StageColor, false, -1.0f, 0, 3.0f);

				// Draw stage info text
				FString StageText = FString::Printf(TEXT("Stage %d [%d]: %.0f%%\n%s\n%s"),
					StageIndex,
					NavIndex,
					Stage.CasualtyThreshold * 100.0f,
					Stage.StageName != NAME_None ? *Stage.StageName.ToString() : TEXT("Unnamed"),
					Stage.bAllowReinforcementsAtThisStage ? TEXT("Reinforcements: Yes") : TEXT("Reinforcements: No"));

				DrawDebugString(GetWorld(), StagePosition + FVector(0, 0, 100),
					StageText, nullptr, StageColor, 0.0f, true);
			}

			// Update previous positions for next iteration
			PreviousPositions = CurrentStagePositions;
		}

		// Draw squad name at encounter location
		FVector SquadLabelPos = GetActorLocation() + FVector(0, 0, 200 + (SquadIndex * 50));
		DrawDebugString(GetWorld(), SquadLabelPos,
			FString::Printf(TEXT("Squad: %s (%d fallback stages)"),
				*Squad.SquadName.ToString(), Squad.FallbackStages.Num()),
			nullptr, FColor::White, 0.0f, true);
	}
#endif
}

void AEncounter::AttachAllNavSpaces()
{
#if WITH_EDITOR
	// Only attach in editor, not during gameplay
	if (!GetWorld() || GetWorld()->IsGameWorld())
	{
		return;
	}

	// Iterate through all squads and attach their NavSpaces
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); SquadIndex++)
	{
		const FEncounterSquadData& Squad = Squads[SquadIndex];

		// Attach all squad NavSpaces
		for (TObjectPtr<ANavigationSpace> NavSpace : Squad.NavSpaces)
		{
			if (NavSpace && IsValid(NavSpace))
			{
				// Attach to this encounter actor, keeping world position
				NavSpace->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
			}
		}

		// Attach all fallback retreat NavSpaces
		for (const FFallbackStage& Stage : Squad.FallbackStages)
		{
			for (TObjectPtr<ANavigationSpace> RetreatNavSpace : Stage.RetreatNavSpaces)
			{
				if (RetreatNavSpace && IsValid(RetreatNavSpace))
				{
					// Attach to this encounter actor, keeping world position
					RetreatNavSpace->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
				}
			}
		}
	}
#endif
}

AMyCharacter* AEncounter::SpawnCharacterInstance(
	const FCharacterSpawnEntry& Entry,
	int32 SquadIndex,
	FName SquadName,
	const FVector& SpawnLocation)
{
	if (!Entry.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("AEncounter::SpawnCharacterInstance - Invalid spawn entry"));
		return nullptr;
	}

	if (!EncounterInstanceID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("AEncounter::SpawnCharacterInstance - No valid encounter instance ID"));
		return nullptr;
	}

	FRotator SpawnRotation = FRotator::ZeroRotator;

	// If spawning from patrol spline, face the direction toward the second patrol point
	if (Entry.PatrolSpline && Entry.PatrolSpline->IsValid())
	{
		FVector FirstPoint = Entry.PatrolSpline->GetPatrolPointLocation(0);
		FVector SecondPoint = Entry.PatrolSpline->GetPatrolPointLocation(1);
		FVector Direction = (SecondPoint - FirstPoint).GetSafeNormal();
		SpawnRotation = Direction.Rotation();
	}

	FTransform SpawnTransform(SpawnRotation, SpawnLocation);

	// Use deferred spawn to set properties before BeginPlay
	AMyCharacter* SpawnedCharacter = GetWorld()->SpawnActorDeferred<AMyCharacter>(
		Entry.CharacterData->CharacterClass,
		SpawnTransform,
		this,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn
	);

	if (!SpawnedCharacter)
	{
		return nullptr;
	}

	// Set encounter tracking properties (before BeginPlay)
	SpawnedCharacter->AssignedEncounterID = EncounterInstanceID;
	SpawnedCharacter->EncounterCharacterData = Entry.CharacterData;

	// Set squad tracking properties
	SpawnedCharacter->AssignedSquadIndex = SquadIndex;
	SpawnedCharacter->AssignedSquadName = SquadName;

	// Set patrol spline reference (can be nullptr)
	SpawnedCharacter->AssignedPatrolSpline = Entry.PatrolSpline;

	// Finish spawning - this will call BeginPlay which initializes AI and registers to encounter
	SpawnedCharacter->FinishSpawning(SpawnTransform);

	return SpawnedCharacter;
}

int32 AEncounter::SpawnReinforcements(int32 SquadIndex, int32 Count)
{
	// Validate encounter instance exists
	if (!EncounterInstanceID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("AEncounter::SpawnReinforcements - No valid encounter instance"));
		return 0;
	}

	// Validate squad index
	if (SquadIndex < 0 || SquadIndex >= Squads.Num())
	{
		UE_LOG(LogTemp, Error, TEXT("AEncounter::SpawnReinforcements - Invalid squad index %d (have %d squads)"),
			SquadIndex, Squads.Num());
		return 0;
	}

	const FEncounterSquadData& Squad = Squads[SquadIndex];

	if (!Squad.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("AEncounter::SpawnReinforcements - Squad[%d] '%s' is invalid"),
			SquadIndex, *Squad.SquadName.ToString());
		return 0;
	}

	UE_LOG(LogTemp, Warning, TEXT("AEncounter::SpawnReinforcements - Spawning %d reinforcements for squad[%d] '%s'"),
		Count, SquadIndex, *Squad.SquadName.ToString());

	// CHANGED: Aggregate spawn points from ALL current NavSpaces
	// NOTE: Use squad instance's current NavSpaces (may have changed due to fallback)
	TArray<FVector> AggregatedSpawnLocations;

	UEncounterSubsystem* EncounterSubsystem = GetEncounterSubsystem();
	if (EncounterSubsystem)
	{
		UEncounterInstance* Instance = EncounterSubsystem->GetEncounterInstance(EncounterInstanceID);
		if (Instance && Instance->SquadInstances.IsValidIndex(SquadIndex))
		{
			USquadInstance* SquadInst = Instance->SquadInstances[SquadIndex];

			// Use squad instance's current NavSpaces (respects fallback)
			for (TObjectPtr<ANavigationSpace> NavSpace : SquadInst->NavSpaces)
			{
				if (!NavSpace)
				{
					continue;
				}

				TArray<AActor*> NavActors;
				TArray<FVector> NavLocations;
				NavSpace->GetNavContext(NavActors, NavLocations);

				if (NavLocations.Num() > 0)
				{
					AggregatedSpawnLocations.Append(NavLocations);
				}
			}
		}
	}

	// Fallback if no spawn locations found
	if (AggregatedSpawnLocations.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("AEncounter::SpawnReinforcements - NavSpaces returned no locations, using encounter location"));
		AggregatedSpawnLocations.Add(GetActorLocation());
	}

	// Rename for clarity
	TArray<FVector>& SpawnLocations = AggregatedSpawnLocations;

	int32 TotalSpawned = 0;
	int32 SpawnLocationIndex = 0;
	int32 CharTypeIndex = 0;

	// Spawn the requested count, cycling through character types
	for (int32 i = 0; i < Count; i++)
	{
		// Find next valid character entry
		const FCharacterSpawnEntry* EntryToSpawn = nullptr;
		int32 SearchAttempts = 0;

		while (!EntryToSpawn && SearchAttempts < Squad.CharactersToSpawn.Num())
		{
			const FCharacterSpawnEntry& Entry = Squad.CharactersToSpawn[CharTypeIndex % Squad.CharactersToSpawn.Num()];
			if (Entry.IsValid())
			{
				EntryToSpawn = &Entry;
			}
			CharTypeIndex++;
			SearchAttempts++;
		}

		if (!EntryToSpawn)
		{
			UE_LOG(LogTemp, Warning, TEXT("AEncounter::SpawnReinforcements - No valid character entries found"));
			break;
		}

		// Get spawn location
		FVector SpawnLocation;

		// Check if this entry has a patrol spline assigned
		if (EntryToSpawn->PatrolSpline && EntryToSpawn->PatrolSpline->IsValid())
		{
			// Use the first point of the patrol spline as spawn location
			SpawnLocation = EntryToSpawn->PatrolSpline->GetStartLocation();

			UE_LOG(LogTemp, Log, TEXT("  Using patrol spline '%s' spawn location for reinforcement"),
				*EntryToSpawn->PatrolSpline->GetName());
		}
		else
		{
			// Use NavSpace locations (existing behavior)
			SpawnLocation = SpawnLocations[SpawnLocationIndex % SpawnLocations.Num()];
			SpawnLocationIndex++;
		}

		// Spawn the character using helper function
		AMyCharacter* SpawnedCharacter = SpawnCharacterInstance(*EntryToSpawn, SquadIndex, Squad.SquadName, SpawnLocation);

		if (SpawnedCharacter)
		{
			TotalSpawned++;
			UE_LOG(LogTemp, Log, TEXT("  Spawned reinforcement %s for squad[%d] '%s' at %s"),
				*SpawnedCharacter->GetName(),
				SquadIndex,
				*Squad.SquadName.ToString(),
				*SpawnLocation.ToString());
		}
	}

	UE_LOG(LogTemp, Log, TEXT("AEncounter::SpawnReinforcements - Spawned %d reinforcements for squad[%d] '%s'"),
		TotalSpawned, SquadIndex, *Squad.SquadName.ToString());

	return TotalSpawned;
}

void AEncounter::OnInstanceCompleted()
{
	UE_LOG(LogTemp, Log, TEXT("AEncounter::OnInstanceCompleted - Encounter %s completed!"), *GetName());

	// Broadcast to Blueprint
	OnEncounterCompleted.Broadcast();
}

void AEncounter::OnInstanceFailed()
{
	UE_LOG(LogTemp, Log, TEXT("AEncounter::OnInstanceFailed - Encounter %s failed!"), *GetName());

	// Broadcast to Blueprint
	OnEncounterFailed.Broadcast();
}
