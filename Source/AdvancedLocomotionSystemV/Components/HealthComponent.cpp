


#include "HealthComponent.h"

// Sets default values for this component's properties
UHealthComponent::UHealthComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;
}


// Called when the game starts
void UHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	// Initialize health from configured initial value
	// Blueprint values are applied before BeginPlay, so InitialHealth will have the correct value
	Health = InitialHealth;
}


// Called every frame
void UHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

float UHealthComponent::GetHealth()
{
	return Health;
}

void UHealthComponent::TakeDamage(float Damage, AActor* DamageCauser, AController* InstigatedBy)
{
	if (IsDead() || Damage <= 0.0f)
	{
		return;
	}

	// Broadcast damage taken event before modifying health (include owner actor)
	AActor* Owner = GetOwner();
	OnDamageTaken.Broadcast(Owner, Damage, DamageCauser, InstigatedBy);

	float OldHealth = Health;
	Health = FMath::Max(0.0f, Health - Damage);

	// Broadcast the health change event
	OnHealthChanged.Broadcast(Health, Damage);

	// Check if this damage killed the character
	if (Health <= 0.0f && OldHealth > 0.0f)
	{
		OnDeath.Broadcast(DamageCauser);
	}
}

bool UHealthComponent::IsDead() const
{
	return Health <= 0.0f;
}

