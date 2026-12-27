// KaijuGame

#include "TargetDummy.h"

#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "EnemyHealthBarWidget.h"
#include "HealthComponent.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ATargetDummy::ATargetDummy()
{
	PrimaryActorTick.bCanEverTick = true;
	Tags.Add(TEXT("LockOnTarget"));
	Tags.Add(TEXT("Enemy"));
	DisplayName = NSLOCTEXT("KaijuGame", "TargetDummyName", "ENEMY");

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	// Basic shapes are 100 cm; pillar 300 cm wide x 800 cm tall, standing on the root.
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetRelativeLocation(FVector(0.f, 0.f, 400.f));
	Body->SetRelativeScale3D(FVector(3.f, 3.f, 8.f));
	if (CylinderMesh.Succeeded())
	{
		Body->SetStaticMesh(CylinderMesh.Object);
	}

	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Root);
	Head->SetRelativeLocation(FVector(0.f, 0.f, 950.f));
	Head->SetRelativeScale3D(FVector(3.5f));
	if (SphereMesh.Succeeded())
	{
		Head->SetStaticMesh(SphereMesh.Object);
	}

	LockOnPoint = CreateDefaultSubobject<USceneComponent>(TEXT("LockOnPoint"));
	LockOnPoint->SetupAttachment(Root);
	LockOnPoint->SetRelativeLocation(FVector(0.f, 0.f, 600.f));
	LockOnPoint->ComponentTags.Add(TEXT("LockOnPoint"));

	Health = CreateDefaultSubobject<UHealthComponent>(TEXT("Health"));

	HealthBar = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthBar"));
	HealthBar->SetupAttachment(Root);
	HealthBar->SetRelativeLocation(FVector(0.f, 0.f, 1200.f));
	HealthBar->SetWidgetSpace(EWidgetSpace::Screen);
	HealthBar->SetDrawSize(FVector2D(240.f, 48.f));
	HealthBar->SetWidgetClass(UEnemyHealthBarWidget::StaticClass());
	HealthBar->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ATargetDummy::BeginPlay()
{
	Super::BeginPlay();
	StartLocation = GetActorLocation();
	MoveTime = 0.f;

	Health->OnHealthChanged.AddUniqueDynamic(this, &ATargetDummy::HandleHealthChanged);
	Health->OnHealthDepleted.AddUniqueDynamic(this, &ATargetDummy::HandleHealthDepleted);
	if (UEnemyHealthBarWidget* Bar = Cast<UEnemyHealthBarWidget>(HealthBar->GetUserWidgetObject()))
	{
		Bar->SetEnemyName(DisplayName);
	}
	HandleHealthChanged(Health->GetHealth(), 0.f);
}

void ATargetDummy::HandleHealthChanged(float NewHealth, float Delta)
{
	if (UEnemyHealthBarWidget* Bar = Cast<UEnemyHealthBarWidget>(HealthBar->GetUserWidgetObject()))
	{
		Bar->SetHealth(NewHealth, Health->MaxHealth);
	}
}

void ATargetDummy::HandleHealthDepleted()
{
	SetPresent(false);
	GetWorldTimerManager().SetTimer(RespawnTimer, this, &ATargetDummy::Respawn, FMath::Max(RespawnDelay, 0.01f), false);
}

void ATargetDummy::Respawn()
{
	Health->ResetHealth();
	SetPresent(true);
}

void ATargetDummy::SetPresent(bool bPresent)
{
	SetActorHiddenInGame(!bPresent);
	SetActorEnableCollision(bPresent);
	HealthBar->SetVisibility(bPresent); // A screen-space widget doesn't follow the actor's hidden flag.
}

void ATargetDummy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bMoveBackAndForth || MovePeriod <= 0.f)
	{
		return;
	}

	// Smooth ping-pong: 0 at the start, 1 at the far end, eased at both ends.
	MoveTime += DeltaSeconds;
	const float Alpha = 0.5f * (1.f - FMath::Cos(UE_TWO_PI * MoveTime / MovePeriod));
	const FVector WorldOffset = GetActorTransform().TransformVectorNoScale(MoveOffset);
	const FVector OldLocation = GetActorLocation();
	SetActorLocation(StartLocation + WorldOffset * Alpha);
	if (DeltaSeconds > UE_SMALL_NUMBER)
	{
		// Moved by hand, so report the velocity ourselves: GetVelocity() lets weapons lead the dummy.
		Root->ComponentVelocity = (GetActorLocation() - OldLocation) / DeltaSeconds;
	}
}
