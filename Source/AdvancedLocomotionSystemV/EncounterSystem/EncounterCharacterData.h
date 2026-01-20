#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "EncounterCharacterData.generated.h"

// Forward declarations
class AMyCharacter;
class UBehaviorTree;
class UBlackboardData;
class UAudioIntentDefinitionAsset;

/**
 * UEncounterCharacterData - Primary Data Asset containing AI character spawn configuration
 * Defines what character to spawn and how to configure its AI behavior
 */
UCLASS(BlueprintType)
class ADVANCEDLOCOMOTIONSYSTEMV_API UEncounterCharacterData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Character class to spawn (can be AMyCharacter or any subclass) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Encounter|Character")
	TSubclassOf<AMyCharacter> CharacterClass;

	/** Behavior tree to run on spawned character */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Encounter|AI")
	TObjectPtr<UBehaviorTree> BehaviorTree;

	/** Blackboard data asset for AI state */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Encounter|AI")
	TObjectPtr<UBlackboardData> BlackboardAsset;

	/** Audio intent definitions for this character type (optional - allows per-type audio) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Encounter|Audio")
	TObjectPtr<UAudioIntentDefinitionAsset> AudioDefinitions;

	// UPrimaryDataAsset interface
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	/** Validation to ensure data asset is properly configured */
	bool IsValid() const;

#if WITH_EDITOR
	/** Editor validation to catch configuration errors early */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
