#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/BoxComponent.h"
#include "EnvironmentQuery/EnvQuery.h"
#include "EnvironmentQuery/EnvQueryTypes.h"
#include "EnvironmentQuery/EnvQueryManager.h"
#include "NavigationSpace.generated.h"


UCLASS()
class ADVANCEDLOCOMOTIONSYSTEMV_API ANavigationSpace : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	ANavigationSpace();


	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	UBoxComponent* Space;

	UPROPERTY(BlueprintReadWrite)
	TArray<FVector> NavLocations;

	/** Number of rows/columns/layers for the 3D navigation grid (default 5x5x5 = 125 points) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	int32 GridRows = 5;

	/** Cached navigation points generated from grid */
	UPROPERTY(BlueprintReadOnly, Category = "Navigation")
	TArray<FVector> Points;

private:
	struct FEnvQueryRequest* NavQueryRequest;
	class UEnvQuery* NavQuery;


protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	void OnQueryFinished(TSharedPtr<FEnvQueryResult> QueryResult);
	void RunNavQuery();

	/** Generates 3D grid of navigation points within the box volume and returns them along with this actor */
	UFUNCTION(BlueprintCallable, Category = "Navigation")
	void GetNavContext(TArray<AActor*>& Actors, TArray<FVector>& Locations);
};
