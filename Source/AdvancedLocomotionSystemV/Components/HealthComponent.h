

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HealthComponent.generated.h"

// Delegate for health change events
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHealthChanged, float, NewHealth, float, DamageTaken);

// Delegate fired when character dies (health reaches 0)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDeath, AActor*, Killer);

// Delegate fired when damage is taken (before health is modified)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnDamageTaken, AActor*, DamagedActor, float, Damage, AActor*, DamageCauser, AController*, InstigatedBy);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class ADVANCEDLOCOMOTIONSYSTEMV_API UHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UHealthComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

public:
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Delegate fired when health changes
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnHealthChanged OnHealthChanged;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config")
	float InitialHealth;
	
	// Delegate fired when character dies
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnDeath OnDeath;

	// Delegate fired when damage is taken
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnDamageTaken OnDamageTaken;

	UFUNCTION(BlueprintCallable)
	float GetHealth();

	UFUNCTION(BlueprintCallable)
	void TakeDamage(float Damage, AActor* DamageCauser = nullptr, AController* InstigatedBy = nullptr);

	UFUNCTION(BlueprintCallable)
	bool IsDead() const;

private:
	float Health;

	
		
};
