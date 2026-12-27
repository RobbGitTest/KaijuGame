// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "EnemyCharacter.generated.h"

class ALightningProjectile;
class UAnimMontage;
class UAnimSequence;
class UHealthComponent;
class UWidgetComponent;

UENUM(BlueprintType)
enum class EEnemyState : uint8
{
	/** Nothing to fight. */
	Idle,
	/** Closing in on the target and waiting for a chance to attack. */
	Chase,
	Attack,
	Dead,
};

UENUM(BlueprintType)
enum class EEnemyAttackType : uint8
{
	Melee,
	Projectile,
};

/** One move an enemy can do. Distances are gaps between the two bodies' surfaces, so they don't depend on either one's size. */
USTRUCT(BlueprintType)
struct FEnemyAttack
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack")
	EEnemyAttackType Type = EEnemyAttackType::Melee;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack")
	TObjectPtr<UAnimSequence> Animation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack", meta = (ClampMin = "0.05"))
	float PlayRate = 1.f;

	/** When the attack connects (or the projectile leaves), as fractions of the animation. Several = a combo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack")
	TArray<float> HitTimes = { 0.5f };

	/** Damage of each hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack", meta = (ClampMin = "0"))
	float Damage = 10.f;

	/** The enemy starts this attack only with the target between MinRange and MaxRange. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack", meta = (ClampMin = "0", Units = "cm"))
	float MinRange = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack", meta = (ClampMin = "0", Units = "cm"))
	float MaxRange = 150.f;

	/** Time before this same attack can be used again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack", meta = (ClampMin = "0", Units = "s"))
	float Cooldown = 0.f;

	/** Chance of being picked, relative to the other attacks that are possible at that moment. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack", meta = (ClampMin = "0"))
	float Weight = 1.f;

	/** Melee: a hit lands if the target is this close... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Melee", meta = (ClampMin = "0", Units = "cm"))
	float Reach = 170.f;

	/** ...and within this angle to either side of straight ahead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Melee", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float HalfAngle = 60.f;

	/** Speed of the step toward the target until the last hit. 0 = attack on the spot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Melee", meta = (ClampMin = "0", Units = "cm/s"))
	float LungeSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Projectile")
	TSubclassOf<ALightningProjectile> ProjectileClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Projectile", meta = (ClampMin = "1", Units = "cm/s"))
	float ProjectileSpeed = 4000.f;

	/** 0 = thrown at where the target is, 1 = at where it will be if it keeps moving the same way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Projectile", meta = (ClampMin = "0", ClampMax = "1"))
	float AimLead = 0.5f;

	/** Bone or socket the projectile leaves from. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Projectile")
	FName MuzzleBone;
};

/**
 * Base for every enemy: health with a floating bar, lock-on support, and an AI that notices the player, follows it and
 * uses whichever of its Attacks fits the distance.
 *
 * A new enemy is usually just a subclass whose constructor sets the mesh, the animations, the numbers and the Attacks list
 * (see AEnemyBull). Override ChooseAttack or PerformHit for behaviour the list can't describe.
 *
 * Moves straight at the target and steers around what's in the way, so levels need no navmesh; it won't solve mazes.
 */
UCLASS(Abstract)
class KAIJUGAME_API AEnemyCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AEnemyCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float Damage, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UFUNCTION(BlueprintPure, Category = "Enemy")
	EEnemyState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "Enemy")
	UHealthComponent* GetHealth() const { return Health; }

	/** The pawn it is fighting, or null. */
	UFUNCTION(BlueprintPure, Category = "Enemy")
	APawn* GetTarget() const { return Target.Get(); }

	/** Shown above the health bar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy")
	FText DisplayName;

	/** How long the body stays after dying. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy", meta = (ClampMin = "0.1", Units = "s"))
	float CorpseTime = 4.f;

	// --- AI --------------------------------------------------------------------------------

	/** Notices the player within this distance. Being shot always gets its attention. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|AI", meta = (ClampMin = "0", Units = "cm"))
	float DetectionRange = 8000.f;

	/** Gives up when the player gets this far away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|AI", meta = (ClampMin = "0", Units = "cm"))
	float LoseRange = 14000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|AI", meta = (ClampMin = "0", Units = "cm/s"))
	float ChaseSpeed = 1000.f;

	/** Stops walking when this close to the target (gap between the bodies). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|AI", meta = (ClampMin = "0", Units = "cm"))
	float StopDistance = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|AI", meta = (ClampMin = "0"))
	float TurnRate = 300.f;

	/** Turn rate while winding up an attack (deg/s). Lower = easier to sidestep. After the last hit it doesn't turn at all. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|AI", meta = (ClampMin = "0"))
	float AttackTurnRate = 120.f;

	/** Random pause between the end of one attack and the start of the next (min, max). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|AI")
	FVector2D AttackPause = FVector2D(0.4f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|AI")
	TArray<FEnemyAttack> Attacks;

	// --- Animation -------------------------------------------------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Animation")
	TObjectPtr<UAnimSequence> IdleAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Animation")
	TObjectPtr<UAnimSequence> WalkAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Animation")
	TObjectPtr<UAnimSequence> RunAnimation;

	/** One is picked at random. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Animation")
	TArray<TObjectPtr<UAnimSequence>> DeathAnimations;

	/** Ground speed at which the walk clip's feet don't slide. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Animation", meta = (ClampMin = "1", Units = "cm/s"))
	float WalkAnimationSpeed = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Animation", meta = (ClampMin = "1", Units = "cm/s"))
	float RunAnimationSpeed = 800.f;

	/** Limit on speeding up the run clip to match the ground speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Animation", meta = (ClampMin = "0.5"))
	float MaxGaitPlayRate = 1.8f;

protected:
	virtual void BeginPlay() override;

	/** For subclass constructors: sizes the capsule and fits the mesh (pivot at the feet, facing +Y), health bar and lock-on point to it. */
	void SetupBody(float Radius, float HalfHeight, float MeshScale);

	/** Index into Attacks to start now, or INDEX_NONE to keep chasing. Default: a weighted random pick among those that fit. */
	virtual int32 ChooseAttack(float Gap) const;

	/** Called at each of the attack's HitTimes. */
	virtual void PerformHit(const FEnemyAttack& Attack);

	/** Distance between the surfaces of this enemy's and the target's collision capsules. */
	float GetGapToTarget() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UHealthComponent> Health;

	/** Screen-space health bar above the head. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWidgetComponent> HealthBar;

	/** Aim point for Heavy's lock-on (component tag "LockOnPoint"). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> LockOnPoint;

private:
	UFUNCTION()
	void HandleHealthChanged(float NewHealth, float Delta);

	UFUNCTION()
	void HandleHealthDepleted();

	void UpdateTarget();
	void TickChase(float DeltaSeconds);
	void TickAttack(float DeltaSeconds);
	void StartAttack(int32 Index);
	void EndAttack();

	void TurnToward(const FVector& Direction, float DegreesPerSecond, float DeltaSeconds);
	float GetAngleToTarget() const;
	bool HasClearShot(const FEnemyAttack& Attack) const;
	FVector GetMuzzleLocation(const FEnemyAttack& Attack) const;
	/** Direction to walk in to get to the target: straight there, or along the nearest free angle past an obstacle. */
	FVector FindMoveDirection(float DeltaSeconds);
	UAnimMontage* PlayAction(UAnimSequence* Animation, float PlayRate);

	EEnemyState State = EEnemyState::Idle;
	TWeakObjectPtr<APawn> Target;

	int32 CurrentAttack = INDEX_NONE;
	int32 LastAttack = INDEX_NONE;
	int32 NextHit = 0;
	float AttackTime = 0.f;
	float AttackDuration = 0.f;
	float PauseLeft = 0.f;
	/** World time from which each attack may be used again. */
	TArray<double> ReadyTimes;
	/** Side it is passing an obstacle on (1 = right, -1 = left, 0 = nothing in the way). It sticks to it until it is past. */
	float AvoidSide = 0.f;
	float AvoidTimeLeft = 0.f;
};
