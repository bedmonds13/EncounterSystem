#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AudioSystemInitializer.generated.h"

class UAudioIntentDefinitionAsset;

/**
 * Simple actor that initializes the audio coordination system
 * Place one in your level and assign the AudioIntentDefinitionAsset
 */
UCLASS()
class ADVANCEDLOCOMOTIONSYSTEMV_API AAudioSystemInitializer : public AActor
{
	GENERATED_BODY()

public:
	AAudioSystemInitializer();

	// Audio intent definitions to use for this level
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio System")
	UAudioIntentDefinitionAsset* AudioIntentDefinitions;

protected:
	virtual void BeginPlay() override;
};
