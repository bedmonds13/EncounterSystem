// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/SplineComponent.h"
#include "PatrolSpline.generated.h"

/**
 * EPatrolLoopMode - Defines how the patrol route loops
 */
UENUM(BlueprintType)
enum class EPatrolLoopMode : uint8
{
	/** Patrol from start to end, then reverse back to start */
	PingPong UMETA(DisplayName = "Ping Pong"),

	/** Loop continuously from start back to start */
	Loop UMETA(DisplayName = "Loop"),

	/** Patrol once from start to end, then stop */
	Once UMETA(DisplayName = "Once")
};

/**
 * APatrolSpline - Defines a patrol route using a spline component
 *
 * This actor defines patrol routes that can be assigned to characters during spawn.
 * Characters will spawn at the first spline point and follow the route using behavior trees.
 */
UCLASS()
class ADVANCEDLOCOMOTIONSYSTEMV_API APatrolSpline : public AActor
{
	GENERATED_BODY()

public:
	APatrolSpline();

	/** Spline component defining the patrol route */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Patrol")
	TObjectPtr<USplineComponent> PatrolSpline;

	/** How the patrol should loop (ping-pong, loop, or once) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol")
	EPatrolLoopMode LoopMode;

	/** Should AI wait at each patrol point? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol")
	bool bWaitAtPoints;

	/** Wait duration at each patrol point (if bWaitAtPoints is true) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol", meta = (EditCondition = "bWaitAtPoints", ClampMin = "0.0"))
	float WaitDuration;

	/** Optional random variation to wait duration (±seconds) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol", meta = (EditCondition = "bWaitAtPoints", ClampMin = "0.0"))
	float WaitDurationRandomDeviation;

	/** Should the spline be visualized in editor and game? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug")
	bool bDrawDebugSpline;

	/** Color for debug visualization */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug")
	FLinearColor DebugColor;

protected:
	virtual void BeginPlay() override;

public:
	virtual void Tick(float DeltaTime) override;

#if WITH_EDITOR
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
	virtual void OnConstruction(const FTransform& Transform) override;
#endif

	/** Get the number of patrol points (spline points) */
	UFUNCTION(BlueprintPure, Category = "Patrol")
	int32 GetNumberOfPatrolPoints() const;

	/** Get location of a specific patrol point by index */
	UFUNCTION(BlueprintPure, Category = "Patrol")
	FVector GetPatrolPointLocation(int32 PointIndex) const;

	/** Get the first patrol point location (spawn location) */
	UFUNCTION(BlueprintPure, Category = "Patrol")
	FVector GetStartLocation() const;

	/** Get the next patrol point index based on current index and direction */
	UFUNCTION(BlueprintCallable, Category = "Patrol")
	int32 GetNextPatrolPointIndex(int32 CurrentIndex, bool& bInReverse) const;

	/** Get wait duration for a patrol point (with random variation if enabled) */
	UFUNCTION(BlueprintPure, Category = "Patrol")
	float GetWaitDurationAtPoint(int32 PointIndex) const;

	/** Validate patrol spline has at least 2 points */
	UFUNCTION(BlueprintPure, Category = "Patrol")
	bool IsValid() const;

private:
	/** Draw debug visualization for the patrol route */
	void DrawDebugVisualization() const;
};
