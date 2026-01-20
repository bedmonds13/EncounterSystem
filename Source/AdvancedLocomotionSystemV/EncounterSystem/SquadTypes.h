#pragma once

#include "CoreMinimal.h"
#include "SquadTypes.generated.h"

/**
 * ESquadState - Squad tactical state for behavior tree integration
 * This enum is exposed to Blueprint and can be used in Blackboard keys
 */
UENUM(BlueprintType)
enum class ESquadState : uint8
{
	Idle           UMETA(DisplayName = "Idle"),           // Not in combat, patrolling/idle
	Alerted        UMETA(DisplayName = "Alerted"),        // First contact detected, investigating
	InCombat       UMETA(DisplayName = "In Combat"),      // Engaged with enemies, no special maneuver
	Advancing      UMETA(DisplayName = "Advancing"),      // Pushing forward aggressively
	Retreating     UMETA(DisplayName = "Retreating"),     // Falling back to fallback position
	Flanking       UMETA(DisplayName = "Flanking"),       // Executing flanking maneuver
	Regrouping     UMETA(DisplayName = "Regrouping")      // Members moving to rally point
};
