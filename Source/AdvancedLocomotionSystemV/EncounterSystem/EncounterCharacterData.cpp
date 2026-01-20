#include "EncounterCharacterData.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "../MyCharacter.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

FPrimaryAssetId UEncounterCharacterData::GetPrimaryAssetId() const
{
	// Return asset type and name for asset manager
	return FPrimaryAssetId("EncounterCharacterData", GetFName());
}

bool UEncounterCharacterData::IsValid() const
{
	// Runtime validation
	return CharacterClass != nullptr &&
	       BehaviorTree != nullptr &&
	       BlackboardAsset != nullptr;
}

#if WITH_EDITOR
EDataValidationResult UEncounterCharacterData::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	if (!CharacterClass)
	{
		Context.AddError(FText::FromString("Character Class is not set"));
		Result = EDataValidationResult::Invalid;
	}

	if (!BehaviorTree)
	{
		Context.AddError(FText::FromString("Behavior Tree is not set"));
		Result = EDataValidationResult::Invalid;
	}

	if (!BlackboardAsset)
	{
		Context.AddError(FText::FromString("Blackboard Asset is not set"));
		Result = EDataValidationResult::Invalid;
	}

	// Verify blackboard compatibility with behavior tree
	if (BehaviorTree && BlackboardAsset)
	{
		if (BehaviorTree->BlackboardAsset != BlackboardAsset)
		{
			Context.AddError(FText::FromString(
				"Blackboard Asset does not match the Behavior Tree's expected blackboard"
			));
			Result = EDataValidationResult::Invalid;
		}
	}

	return Result;
}
#endif
