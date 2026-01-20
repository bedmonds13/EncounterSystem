#include "AudioIntentDefinitionAsset.h"

FAudioIntentDefinition* UAudioIntentDefinitionAsset::FindDefinition(FGameplayTag IntentTag)
{
	for (FAudioIntentDefinition& Definition : IntentDefinitions)
	{
		if (Definition.IntentTag == IntentTag)
		{
			return &Definition;
		}
	}
	return nullptr;
}

bool UAudioIntentDefinitionAsset::FindDefinitionByTag(FGameplayTag IntentTag, FAudioIntentDefinition& OutDefinition)
{
	FAudioIntentDefinition* Definition = FindDefinition(IntentTag);
	if (Definition)
	{
		OutDefinition = *Definition;
		return true;
	}
	return false;
}

USoundBase* UAudioIntentDefinitionAsset::GetRandomVariant(FGameplayTag IntentTag)
{
	FAudioIntentDefinition* Definition = FindDefinition(IntentTag);
	if (Definition && Definition->Variants.Num() > 0)
	{
		int32 RandomIndex = FMath::RandRange(0, Definition->Variants.Num() - 1);
		return Definition->Variants[RandomIndex];
	}
	return nullptr;
}
