// Copyright Epic Games, Inc. All Rights Reserved.

#include "PatrolSpline.h"
#include "DrawDebugHelpers.h"

APatrolSpline::APatrolSpline()
{
	PrimaryActorTick.bCanEverTick = true;

	// Create spline component as root
	PatrolSpline = CreateDefaultSubobject<USplineComponent>(TEXT("PatrolSpline"));
	RootComponent = PatrolSpline;

	// Default settings
	LoopMode = EPatrolLoopMode::Loop;
	bWaitAtPoints = true;
	WaitDuration = 3.0f;
	WaitDurationRandomDeviation = 1.0f;
	bDrawDebugSpline = true;
	DebugColor = FLinearColor::Yellow;
}

void APatrolSpline::BeginPlay()
{
	Super::BeginPlay();
}

void APatrolSpline::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

#if WITH_EDITOR
	// Draw debug in editor viewports
	if (bDrawDebugSpline && GetWorld() && !GetWorld()->IsGameWorld())
	{
		DrawDebugVisualization();
	}
#endif

	// Draw debug in game if enabled
	if (bDrawDebugSpline && GetWorld() && GetWorld()->IsGameWorld())
	{
		DrawDebugVisualization();
	}
}

#if WITH_EDITOR
void APatrolSpline::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Ensure spline has at least 2 points
	if (PatrolSpline && PatrolSpline->GetNumberOfSplinePoints() < 2)
	{
		// Add second point if needed
		if (PatrolSpline->GetNumberOfSplinePoints() == 1)
		{
			FVector FirstPoint = PatrolSpline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::Local);
			PatrolSpline->AddSplinePoint(FirstPoint + FVector(500, 0, 0), ESplineCoordinateSpace::Local);
		}
	}
}
#endif

int32 APatrolSpline::GetNumberOfPatrolPoints() const
{
	return PatrolSpline ? PatrolSpline->GetNumberOfSplinePoints() : 0;
}

FVector APatrolSpline::GetPatrolPointLocation(int32 PointIndex) const
{
	if (!PatrolSpline || PointIndex < 0 || PointIndex >= PatrolSpline->GetNumberOfSplinePoints())
	{
		return FVector::ZeroVector;
	}
	return PatrolSpline->GetLocationAtSplinePoint(PointIndex, ESplineCoordinateSpace::World);
}

FVector APatrolSpline::GetStartLocation() const
{
	return GetPatrolPointLocation(0);
}

int32 APatrolSpline::GetNextPatrolPointIndex(int32 CurrentIndex, bool& bInReverse) const
{
	int32 NumPoints = GetNumberOfPatrolPoints();
	if (NumPoints < 2) return 0;

	switch (LoopMode)
	{
	case EPatrolLoopMode::Loop:
		return (CurrentIndex + 1) % NumPoints;

	case EPatrolLoopMode::PingPong:
		if (bInReverse)
		{
			if (CurrentIndex <= 0)
			{
				bInReverse = false;
				return 1;
			}
			return CurrentIndex - 1;
		}
		else
		{
			if (CurrentIndex >= NumPoints - 1)
			{
				bInReverse = true;
				return NumPoints - 2;
			}
			return CurrentIndex + 1;
		}

	case EPatrolLoopMode::Once:
		if (CurrentIndex >= NumPoints - 1)
		{
			return CurrentIndex; // Stay at last point
		}
		return CurrentIndex + 1;

	default:
		return 0;
	}
}

float APatrolSpline::GetWaitDurationAtPoint(int32 PointIndex) const
{
	if (!bWaitAtPoints)
	{
		return 0.0f;
	}

	float RandomOffset = FMath::RandRange(-WaitDurationRandomDeviation, WaitDurationRandomDeviation);
	return FMath::Max(0.0f, WaitDuration + RandomOffset);
}

bool APatrolSpline::IsValid() const
{
	return PatrolSpline && PatrolSpline->GetNumberOfSplinePoints() >= 2;
}

void APatrolSpline::DrawDebugVisualization() const
{
	if (!PatrolSpline || !GetWorld())
	{
		return;
	}

	int32 NumPoints = PatrolSpline->GetNumberOfSplinePoints();
	if (NumPoints < 2)
	{
		return;
	}

	FColor DrawColor = DebugColor.ToFColor(true);

	// Draw spline segments with directional arrows
	for (int32 i = 0; i < NumPoints - 1; i++)
	{
		FVector Start = PatrolSpline->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World);
		FVector End = PatrolSpline->GetLocationAtSplinePoint(i + 1, ESplineCoordinateSpace::World);
		DrawDebugDirectionalArrow(GetWorld(), Start, End, 50.0f, DrawColor, false, -1.0f, 0, 2.0f);
	}

	// Draw loop connection for Loop mode
	if (LoopMode == EPatrolLoopMode::Loop && NumPoints >= 2)
	{
		FVector Start = PatrolSpline->GetLocationAtSplinePoint(NumPoints - 1, ESplineCoordinateSpace::World);
		FVector End = PatrolSpline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::World);
		DrawDebugDirectionalArrow(GetWorld(), Start, End, 50.0f, FColor::Cyan, false, -1.0f, 0, 2.0f);
	}

	// Draw patrol points with spheres
	for (int32 i = 0; i < NumPoints; i++)
	{
		FVector Location = PatrolSpline->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World);
		DrawDebugSphere(GetWorld(), Location, 10.0f, 8, DrawColor, false, -1.0f, 0, 3.0f);

		// Draw point index
		FString PointText = FString::Printf(TEXT("Point %d"), i);
		if (i == 0)
		{
			PointText += TEXT(" (Spawn)");
		}
		DrawDebugString(GetWorld(), Location + FVector(0, 0, 100), PointText, nullptr, DrawColor, 0.0f, true);
	}

	// Draw patrol mode indicator
	FVector SplineStart = PatrolSpline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::World);
	FString ModeText = FString::Printf(TEXT("Mode: %s"),
		LoopMode == EPatrolLoopMode::Loop ? TEXT("Loop") :
		LoopMode == EPatrolLoopMode::PingPong ? TEXT("Ping Pong") :
		TEXT("Once"));
	DrawDebugString(GetWorld(), SplineStart + FVector(0, 0, 200), ModeText, nullptr, FColor::White, 0.0f, true);
}
