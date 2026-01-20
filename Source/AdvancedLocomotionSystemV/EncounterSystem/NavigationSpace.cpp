


#include "NavigationSpace.h"
#include "NavigationSystem.h"
#include "DrawDebugHelpers.h"


// Sets default values
ANavigationSpace::ANavigationSpace()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;
	Space = CreateDefaultSubobject<UBoxComponent>(FName("NavigationSpace"));
	Space->SetBoxExtent(FVector(500, 500, 500));



}

// Called when the game starts or when spawned
void ANavigationSpace::BeginPlay()
{
	Super::BeginPlay();
	
}

// Called every frame
void ANavigationSpace::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

void ANavigationSpace::OnQueryFinished(TSharedPtr<FEnvQueryResult> QueryResult)
{
	QueryResult->GetAllAsLocations(NavLocations);
}

void ANavigationSpace::RunNavQuery()
{
	NavQueryRequest->Execute(EEnvQueryRunMode::AllMatching, this, &ANavigationSpace::OnQueryFinished);
}

void ANavigationSpace::GetNavContext(TArray<AActor*>& Actors, TArray<FVector>& Locations)
{
	// Early return if points already generated (cached)
	if (Points.Num() > 0)
	{
		Actors.Add(this);
		Locations = Points;
		return;
	}

	// Get navigation system
	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetNavigationSystem(GetWorld());
	if (!NavSys || !Space)
	{
		UE_LOG(LogTemp, Warning, TEXT("ANavigationSpace::GetNavContext - NavSystem or Space is invalid"));
		return;
	}

	// Get box extent and location
	FVector BoxExtent = Space->GetScaledBoxExtent();
	FVector QueryLocation = Space->GetComponentLocation();

	// Calculate step sizes for the grid
	// Step = (BoxExtent * 2) / (GridRows - 1)
	float DivisorSafe = FMath::Max(GridRows - 1, 1); // Prevent division by zero
	FVector Step = (BoxExtent * 2.0f) / DivisorSafe;

	// Generate 3D grid of navigation points
	for (int32 i = 0; i < GridRows; i++)
	{
		for (int32 j = 0; j < GridRows; j++)
		{
			for (int32 k = 0; k < GridRows; k++)
			{
				// Calculate offset from center for this grid position
				// Offset = (index - (GridRows-1)/2) * Step
				float OffsetX = (i - (GridRows - 1) / 2.0f) * Step.X;
				float OffsetY = (j - (GridRows - 1) / 2.0f) * Step.Y;
				float OffsetZ = (k - (GridRows - 1) / 2.0f) * Step.Z;

				FVector Offset(OffsetX, OffsetY, OffsetZ);
				FVector Point = QueryLocation + Offset;

				// Project point to navmesh
				FNavLocation NavLocation;
				if (NavSys->ProjectPointToNavigation(Point, NavLocation))
				{
					// Add unique point to array
					Points.AddUnique(NavLocation.Location);

					// Debug visualization
					DrawDebugSphere(GetWorld(), NavLocation.Location, 25.0f, 8, FColor::Green, false, 5.0f);
				}
			}
		}
	}

	// Return results
	Actors.Add(this);
	Locations = Points;

	UE_LOG(LogTemp, Log, TEXT("ANavigationSpace::GetNavContext - Generated %d navigation points"), Points.Num());
}

