// KaijuGame

#include "EnemyCharacter.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "EnemyAnimInstance.h"
#include "EnemyHealthBarWidget.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HealthComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LightningProjectile.h"

namespace
{
	const FName LockOnTargetTag(TEXT("LockOnTarget"));

	/** Projectiles start an attack only when it faces the target this closely; melee uses the attack's own angle. */
	constexpr float ProjectileFacingAngle = 20.f;
}

AEnemyCharacter::AEnemyCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	Tags.Add(LockOnTargetTag);
	Tags.Add(TEXT("Enemy"));
	DisplayName = NSLOCTEXT("KaijuGame", "EnemyName", "ENEMY");

	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned; // Character movement needs a controller; the default AI one will do.
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->MaxAcceleration = 4000.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 4000.f;
	GetCharacterMovement()->MaxStepHeight = 80.f;

	// Don't let enemies push the chase camera in.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetCapsuleComponent()->CanCharacterStepUpOn = ECB_No;
	GetMesh()->SetAnimInstanceClass(UEnemyAnimInstance::StaticClass());

	LockOnPoint = CreateDefaultSubobject<USceneComponent>(TEXT("LockOnPoint"));
	LockOnPoint->SetupAttachment(GetCapsuleComponent());
	LockOnPoint->ComponentTags.Add(TEXT("LockOnPoint"));

	Health = CreateDefaultSubobject<UHealthComponent>(TEXT("Health"));

	HealthBar = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthBar"));
	HealthBar->SetupAttachment(GetCapsuleComponent());
	HealthBar->SetWidgetSpace(EWidgetSpace::Screen);
	HealthBar->SetDrawSize(FVector2D(240.f, 48.f));
	HealthBar->SetWidgetClass(UEnemyHealthBarWidget::StaticClass());
	HealthBar->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	SetupBody(60.f, 100.f, 1.f);
}

void AEnemyCharacter::SetupBody(float Radius, float HalfHeight, float MeshScale)
{
	GetCapsuleComponent()->InitCapsuleSize(Radius, HalfHeight);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -HalfHeight), FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetRelativeScale3D(FVector(MeshScale));
	LockOnPoint->SetRelativeLocation(FVector(0.f, 0.f, HalfHeight * 0.2f)); // Chest.
	HealthBar->SetRelativeLocation(FVector(0.f, 0.f, HalfHeight + 70.f));
}

void AEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();
	ReadyTimes.Init(0.0, Attacks.Num());

	Health->OnHealthChanged.AddUniqueDynamic(this, &AEnemyCharacter::HandleHealthChanged);
	Health->OnHealthDepleted.AddUniqueDynamic(this, &AEnemyCharacter::HandleHealthDepleted);
	if (UEnemyHealthBarWidget* Bar = Cast<UEnemyHealthBarWidget>(HealthBar->GetUserWidgetObject()))
	{
		Bar->SetEnemyName(DisplayName);
		Bar->SetHealth(Health->MaxHealth, Health->MaxHealth);
	}
}

// --- Health --------------------------------------------------------------------------------

float AEnemyCharacter::TakeDamage(float Damage, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	APawn* Attacker = DamageCauser ? DamageCauser->GetInstigator() : nullptr;
	if (EventInstigator)
	{
		Attacker = EventInstigator->GetPawn();
	}
	if (State == EEnemyState::Dead || Cast<AEnemyCharacter>(Attacker)) // Enemies don't hurt each other.
	{
		return 0.f;
	}
	if (State == EEnemyState::Idle && Attacker && Attacker->IsPlayerControlled())
	{
		Target = Attacker;
		State = EEnemyState::Chase;
	}
	return Super::TakeDamage(Damage, DamageEvent, EventInstigator, DamageCauser); // UHealthComponent listens to this.
}

void AEnemyCharacter::HandleHealthChanged(float NewHealth, float Delta)
{
	if (UEnemyHealthBarWidget* Bar = Cast<UEnemyHealthBarWidget>(HealthBar->GetUserWidgetObject()))
	{
		Bar->SetHealth(NewHealth, Health->MaxHealth);
	}
}

void AEnemyCharacter::HandleHealthDepleted()
{
	State = EEnemyState::Dead;
	CurrentAttack = INDEX_NONE;
	Tags.Remove(LockOnTargetTag); // Releases Heavy's lock-on.
	HealthBar->SetVisibility(false);

	// The body no longer blocks anything but the ground.
	GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->MaxWalkSpeed = 0.f;

	if (DeathAnimations.Num() > 0)
	{
		if (UAnimMontage* Montage = PlayAction(DeathAnimations[FMath::RandHelper(DeathAnimations.Num())], 1.f))
		{
			// Stay down. Set on the playing instance: it copied the montage's own flag when it started.
			if (FAnimMontageInstance* Instance = GetMesh()->GetAnimInstance()->GetActiveInstanceForMontage(Montage))
			{
				Instance->bEnableAutoBlendOut = false;
			}
		}
	}
	SetLifeSpan(FMath::Max(CorpseTime, 0.1f));
}

// --- AI ------------------------------------------------------------------------------------

void AEnemyCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State == EEnemyState::Dead)
	{
		return;
	}

	PauseLeft -= DeltaSeconds;
	UpdateTarget();
	if (State == EEnemyState::Chase)
	{
		TickChase(DeltaSeconds);
	}
	else if (State == EEnemyState::Attack)
	{
		TickAttack(DeltaSeconds);
	}
}

void AEnemyCharacter::UpdateTarget()
{
	const auto IsAlive = [](const APawn* Pawn)
	{
		const UHealthComponent* PawnHealth = Pawn ? Pawn->FindComponentByClass<UHealthComponent>() : nullptr;
		return Pawn && (!PawnHealth || !PawnHealth->IsDepleted());
	};

	if (State == EEnemyState::Idle)
	{
		APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		if (IsAlive(Player) && GetDistanceTo(Player) <= DetectionRange)
		{
			Target = Player;
			State = EEnemyState::Chase;
		}
	}
	else if (!IsAlive(Target.Get()) || GetDistanceTo(Target.Get()) > FMath::Max(LoseRange, DetectionRange))
	{
		Target.Reset();
		// An attack already under way plays out; TickAttack then goes idle.
		if (State == EEnemyState::Chase)
		{
			State = EEnemyState::Idle;
		}
	}
}

void AEnemyCharacter::TickChase(float DeltaSeconds)
{
	const float Gap = GetGapToTarget();
	if (PauseLeft <= 0.f)
	{
		const int32 Index = ChooseAttack(Gap);
		if (Attacks.IsValidIndex(Index))
		{
			StartAttack(Index);
			return;
		}
	}

	FVector FaceDirection = Target->GetActorLocation() - GetActorLocation();
	const float FlatGap = FaceDirection.Size2D() - GetSimpleCollisionRadius() - Target->GetSimpleCollisionRadius();
	if (FlatGap > StopDistance)
	{
		GetCharacterMovement()->MaxWalkSpeed = ChaseSpeed;
		FaceDirection = FindMoveDirection(DeltaSeconds);
		AddMovementInput(FaceDirection);
	}
	TurnToward(FaceDirection, TurnRate, DeltaSeconds);
}

int32 AEnemyCharacter::ChooseAttack(float Gap) const
{
	const double Now = GetWorld()->GetTimeSeconds();
	const float Angle = GetAngleToTarget();

	TArray<int32, TInlineAllocator<8>> Options;
	for (int32 i = 0; i < Attacks.Num(); ++i)
	{
		const FEnemyAttack& Attack = Attacks[i];
		const bool bProjectile = Attack.Type == EEnemyAttackType::Projectile;
		if (Attack.Animation && Attack.Weight > 0.f && Gap >= Attack.MinRange && Gap <= Attack.MaxRange
			&& (!ReadyTimes.IsValidIndex(i) || Now >= ReadyTimes[i])
			&& Angle <= (bProjectile ? ProjectileFacingAngle : Attack.HalfAngle)
			&& (!bProjectile || HasClearShot(Attack)))
		{
			Options.Add(i);
		}
	}
	if (Options.Num() > 1)
	{
		Options.Remove(LastAttack); // Don't repeat a move while there is another choice.
	}

	float TotalWeight = 0.f;
	for (const int32 i : Options)
	{
		TotalWeight += Attacks[i].Weight;
	}
	float Pick = FMath::FRand() * TotalWeight;
	for (const int32 i : Options)
	{
		Pick -= Attacks[i].Weight;
		if (Pick <= 0.f)
		{
			return i;
		}
	}
	return Options.Num() > 0 ? Options.Last() : INDEX_NONE;
}

void AEnemyCharacter::StartAttack(int32 Index)
{
	const FEnemyAttack& Attack = Attacks[Index];
	State = EEnemyState::Attack;
	CurrentAttack = Index;
	LastAttack = Index;
	NextHit = 0;
	AttackTime = 0.f;

	const float PlayRate = FMath::Max(Attack.PlayRate, 0.05f);
	AttackDuration = Attack.Animation->GetPlayLength() / PlayRate;
	PlayAction(Attack.Animation, PlayRate);
	if (ReadyTimes.IsValidIndex(Index))
	{
		ReadyTimes[Index] = GetWorld()->GetTimeSeconds() + AttackDuration + Attack.Cooldown;
	}
}

void AEnemyCharacter::TickAttack(float DeltaSeconds)
{
	if (!Attacks.IsValidIndex(CurrentAttack))
	{
		EndAttack();
		return;
	}
	const FEnemyAttack Attack = Attacks[CurrentAttack]; // A copy: a hit may run game code that edits the list.
	AttackTime += DeltaSeconds;

	if (Target.IsValid() && NextHit < Attack.HitTimes.Num())
	{
		TurnToward(Target->GetActorLocation() - GetActorLocation(), AttackTurnRate, DeltaSeconds);
		if (Attack.LungeSpeed > 0.f && GetGapToTarget() > StopDistance)
		{
			GetCharacterMovement()->MaxWalkSpeed = Attack.LungeSpeed;
			AddMovementInput(GetActorForwardVector());
		}
	}

	while (NextHit < Attack.HitTimes.Num() && AttackTime >= Attack.HitTimes[NextHit] * AttackDuration)
	{
		++NextHit;
		PerformHit(Attack);
		if (State != EEnemyState::Attack)
		{
			return;
		}
	}
	if (AttackTime >= AttackDuration)
	{
		EndAttack();
	}
}

void AEnemyCharacter::EndAttack()
{
	CurrentAttack = INDEX_NONE;
	PauseLeft = FMath::FRandRange(AttackPause.X, FMath::Max(AttackPause.X, AttackPause.Y));
	State = Target.IsValid() ? EEnemyState::Chase : EEnemyState::Idle;
}

void AEnemyCharacter::PerformHit(const FEnemyAttack& Attack)
{
	APawn* Victim = Target.Get();
	if (!Victim)
	{
		return;
	}

	if (Attack.Type == EEnemyAttackType::Melee)
	{
		if (GetGapToTarget() <= Attack.Reach && GetAngleToTarget() <= Attack.HalfAngle)
		{
			UGameplayStatics::ApplyDamage(Victim, Attack.Damage, GetController(), this, nullptr);
		}
		return;
	}

	if (!Attack.ProjectileClass)
	{
		return;
	}
	const FVector Muzzle = GetMuzzleLocation(Attack);
	const float Speed = FMath::Max(Attack.ProjectileSpeed, 1.f);
	const FVector VictimLocation = Victim->GetActorLocation();
	const FVector AimPoint = VictimLocation + Victim->GetVelocity() * (FVector::Dist(Muzzle, VictimLocation) / Speed * Attack.AimLead);

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ALightningProjectile* Projectile = GetWorld()->SpawnActor<ALightningProjectile>(
		Attack.ProjectileClass, Muzzle, (AimPoint - Muzzle).Rotation(), Params))
	{
		// Flies on well past MaxRange, so backing off doesn't make it vanish in the player's face.
		Projectile->Launch(Speed, Attack.Damage, Attack.MaxRange * 1.5f, nullptr);
	}
}

// --- Helpers -------------------------------------------------------------------------------

UAnimMontage* AEnemyCharacter::PlayAction(UAnimSequence* Animation, float PlayRate)
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	return AnimInstance && Animation
		? AnimInstance->PlaySlotAnimationAsDynamicMontage(Animation, FAnimSlotGroup::DefaultSlotName, 0.12f, 0.2f, PlayRate)
		: nullptr;
}

float AEnemyCharacter::GetGapToTarget() const
{
	if (!Target.IsValid())
	{
		return TNumericLimits<float>::Max();
	}
	// Two upright capsules: the distance between their inner line segments, minus both radii.
	float Radius, HalfHeight, TargetRadius, TargetHalfHeight;
	GetSimpleCollisionCylinder(Radius, HalfHeight);
	Target->GetSimpleCollisionCylinder(TargetRadius, TargetHalfHeight);
	const FVector Offset = Target->GetActorLocation() - GetActorLocation();
	const float SegmentHalfLengths = FMath::Max(HalfHeight - Radius, 0.f) + FMath::Max(TargetHalfHeight - TargetRadius, 0.f);
	const float VerticalGap = FMath::Max(FMath::Abs(Offset.Z) - SegmentHalfLengths, 0.f);
	return FMath::Max(FMath::Sqrt(Offset.SizeSquared2D() + FMath::Square(VerticalGap)) - Radius - TargetRadius, 0.f);
}

float AEnemyCharacter::GetAngleToTarget() const
{
	if (!Target.IsValid())
	{
		return 180.f;
	}
	const FVector ToTarget = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(GetActorForwardVector(), ToTarget), -1.f, 1.f)));
}

void AEnemyCharacter::TurnToward(const FVector& Direction, float DegreesPerSecond, float DeltaSeconds)
{
	if (!Direction.IsNearlyZero())
	{
		const FRotator Current = GetActorRotation();
		SetActorRotation(FRotator(0.f, FMath::FixedTurn(Current.Yaw, Direction.Rotation().Yaw, DegreesPerSecond * DeltaSeconds), 0.f));
	}
}

FVector AEnemyCharacter::GetMuzzleLocation(const FEnemyAttack& Attack) const
{
	return GetMesh()->DoesSocketExist(Attack.MuzzleBone) // Also true for bones.
		? GetMesh()->GetSocketLocation(Attack.MuzzleBone)
		: GetActorLocation() + GetActorForwardVector() * GetSimpleCollisionRadius();
}

bool AEnemyCharacter::HasClearShot(const FEnemyAttack& Attack) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyClearShot), false, this);
	Params.AddIgnoredActor(Target.Get());
	return !GetWorld()->LineTraceTestByChannel(LockOnPoint->GetComponentLocation(), Target->GetActorLocation(), ECC_Visibility, Params);
}

FVector AEnemyCharacter::FindMoveDirection(float DeltaSeconds)
{
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const FVector Direct = ToTarget.GetSafeNormal2D();

	// Feel ahead with a body-sized sphere, high enough to pass over steps and gentle slopes.
	const float Radius = GetSimpleCollisionRadius();
	const float LookAhead = FMath::Min(ToTarget.Size2D(), 700.f);
	const FVector Start = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyAvoidance), false, this);
	Params.AddIgnoredActor(Target.Get());

	const auto IsFree = [&](const FVector& Direction)
	{
		FHitResult Hit;
		return !GetWorld()->SweepSingleByChannel(Hit, Start, Start + Direction * LookAhead, FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeSphere(Radius * 0.9f), Params)
			|| Hit.ImpactNormal.Z >= GetCharacterMovement()->GetWalkableFloorZ(); // A ramp is not an obstacle.
	};

	if (IsFree(Direct))
	{
		// Forget the side only after the way has been free for a moment, so a corner can't send it back and forth.
		AvoidTimeLeft -= DeltaSeconds;
		if (AvoidTimeLeft <= 0.f)
		{
			AvoidSide = 0.f;
		}
		return Direct;
	}
	AvoidTimeLeft = 0.5f;

	// Smallest turn to the given side that gets past; 0 if there is none.
	const auto FindAngle = [&](float Side)
	{
		for (float Angle = 15.f; Angle <= 165.f; Angle += 15.f)
		{
			if (IsFree(Direct.RotateAngleAxis(Angle * Side, FVector::UpVector)))
			{
				return Angle;
			}
		}
		return 0.f;
	};

	if (AvoidSide == 0.f)
	{
		const float Right = FindAngle(1.f);
		const float Left = FindAngle(-1.f);
		AvoidSide = Left > 0.f && (Right <= 0.f || Left < Right) ? -1.f : 1.f;
	}
	float Angle = FindAngle(AvoidSide);
	if (Angle <= 0.f) // Dead end: try the other way round.
	{
		AvoidSide = -AvoidSide;
		Angle = FindAngle(AvoidSide);
	}
	return Direct.RotateAngleAxis(Angle * AvoidSide, FVector::UpVector);
}
