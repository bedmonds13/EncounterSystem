#include "AudioSystemInitializer.h"
#include "WorldAudioCoordinatorSubsystem.h"

AAudioSystemInitializer::AAudioSystemInitializer()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AAudioSystemInitializer::BeginPlay()
{
	Super::BeginPlay();

	// Get the audio coordinator subsystem
	if (UWorld* World = GetWorld())
	{
		if (UWorldAudioCoordinatorSubsystem* AudioSys = World->GetSubsystem<UWorldAudioCoordinatorSubsystem>())
		{
			if (AudioIntentDefinitions)
			{
				AudioSys->SetIntentDefinitions(AudioIntentDefinitions);
				UE_LOG(LogTemp, Log, TEXT("AAudioSystemInitializer: Audio intent definitions set successfully"));
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("AAudioSystemInitializer: No AudioIntentDefinitions assigned!"));
			}
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("AAudioSystemInitializer: Could not get WorldAudioCoordinatorSubsystem"));
		}
	}
}
