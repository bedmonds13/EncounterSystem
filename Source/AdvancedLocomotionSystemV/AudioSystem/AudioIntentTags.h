#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

/**
 * Native Gameplay Tags for Audio Intents
 * These tags define the types of audio callouts NPCs can make
 */
namespace AudioIntentTags
{
	// Combat audio intents
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_UnderFire);    // Taking damage / Being shot at
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_AllyDown);     // Squad member died
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_Advance);      // Moving forward
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_Retreat);      // Falling back
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_Flank);        // Flanking maneuver
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_EnemySpotted); // Target acquired
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_Death);        // Character Death
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_TakingFire);   // Initial contact - this character hit
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_Contact);      // Initial contact - nearby ally hit

	// Future: Stealth audio intents
	// UE_DECLARE_GAMEPLAY_TAG_EXTERN(Stealth_Alert);
	// UE_DECLARE_GAMEPLAY_TAG_EXTERN(Stealth_Suspicious);

	// Future: Quest audio intents
	// UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Greeting);
	// UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Farewell);
}
