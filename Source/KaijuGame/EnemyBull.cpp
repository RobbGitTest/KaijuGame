// KaijuGame

#include "EnemyBull.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnemyProjectile.h"
#include "Engine/SkeletalMesh.h"
#include "HealthComponent.h"
#include "UObject/ConstructorHelpers.h"

#define BULL_ANIM(Name) \
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Name(TEXT("/Game/SciFi_Beast06/Animations/Anim_SciFi_Beast06_" #Name ".Anim_SciFi_Beast06_" #Name))

AEnemyBull::AEnemyBull()
{
	DisplayName = NSLOCTEXT("KaijuGame", "BullName", "BULL");
	Health->MaxHealth = 400.f;
	ChaseSpeed = 1100.f; // Just under Heavy's hover speed: walking away barely works, running does.

	// The mesh is 208 cm tall; at 1.5 it towers over Heavy (230 cm).
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/SciFi_Beast06/Mesh/SK_SciFi_Beast06_Skin1.SK_SciFi_Beast06_Skin1"));
	GetMesh()->SetSkeletalMeshAsset(Body.Object);
	SetupBody(95.f, 156.f, 1.5f);

	BULL_ANIM(Idle1);
	BULL_ANIM(WalkF);
	BULL_ANIM(Run);
	BULL_ANIM(Death1);
	BULL_ANIM(Death2);
	IdleAnimation = Idle1.Object;
	WalkAnimation = WalkF.Object;
	RunAnimation = Run.Object;
	DeathAnimations = { Death1.Object, Death2.Object };

	BULL_ANIM(Attack1);
	BULL_ANIM(Attack3);
	BULL_ANIM(Attack4);
	BULL_ANIM(Attack5);
	BULL_ANIM(Attack6);

	// HitTimes are the moments the fist or head is furthest forward in each clip.
	const auto AddMelee = [this](UAnimSequence* Animation, float PlayRate, TArray<float> HitTimes, float Damage, float Weight)
	{
		FEnemyAttack& Attack = Attacks.AddDefaulted_GetRef();
		Attack.Animation = Animation;
		Attack.PlayRate = PlayRate;
		Attack.HitTimes = MoveTemp(HitTimes);
		Attack.Damage = Damage;
		Attack.Weight = Weight;
		Attack.LungeSpeed = 500.f;
	};
	AddMelee(Attack1.Object, 0.8f, { 0.7f }, 8.f, 1.f);                   // Right punch.
	AddMelee(Attack6.Object, 0.8f, { 0.55f }, 8.f, 1.f);                  // Right hook.
	AddMelee(Attack4.Object, 0.8f, { 0.6f }, 10.f, 1.f);                  // Rising headbutt.
	AddMelee(Attack3.Object, 0.9f, { 0.5f }, 14.f, 0.8f);                 // Two-handed slam.
	AddMelee(Attack5.Object, 1.f, { 0.2f, 0.5f, 0.62f }, 5.f, 0.5f);      // Combo.

	FEnemyAttack& Throw = Attacks.AddDefaulted_GetRef();
	Throw.Type = EEnemyAttackType::Projectile;
	Throw.Animation = Attack1.Object;
	Throw.PlayRate = 0.6f; // Slow wind-up, so it can be read from afar.
	Throw.HitTimes = { 0.68f };
	Throw.Damage = 12.f;
	Throw.MinRange = 1200.f;
	Throw.MaxRange = 8000.f;
	Throw.Cooldown = 2.5f;
	Throw.ProjectileClass = AEnemyProjectile::StaticClass();
	Throw.MuzzleBone = TEXT("hand_r");
}

#undef BULL_ANIM
