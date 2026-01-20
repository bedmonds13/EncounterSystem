#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AudioCoordinationTypes.h"
#include "AudioIntentDefinitionAsset.generated.h"

/**
 * Data asset containing audio intent definitions
 * Designers create instances of this to configure audio intents
 */
UCLASS(BlueprintType)
class ADVANCEDLOCOMOTIONSYSTEMV_API UAudioIntentDefinitionAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	// Collection of all intent definitions
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio Intents")
	TArray<FAudioIntentDefinition> IntentDefinitions;

	// Find a definition by intent tag (C++ only, returns pointer for efficiency)
	FAudioIntentDefinition* FindDefinition(FGameplayTag IntentTag);

	// Find a definition by intent tag (Blueprint-friendly, returns by value)
	UFUNCTION(BlueprintCallable, Category = "Audio Intents")
	bool FindDefinitionByTag(FGameplayTag IntentTag, FAudioIntentDefinition& OutDefinition);

	// Get a random sound variant from an intent definition
	UFUNCTION(BlueprintCallable, Category = "Audio Intents")
	USoundBase* GetRandomVariant(FGameplayTag IntentTag);
};
