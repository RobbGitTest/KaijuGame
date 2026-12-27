// KaijuGame

#include "EnemyAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "EnemyCharacter.h"

void FEnemyAnimInstanceProxy::Initialize(UAnimInstance* InAnimInstance)
{
	if (const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(InAnimInstance->GetOwningActor()))
	{
		Idle.SetSequence(Enemy->IdleAnimation);
		Walk.SetSequence(Enemy->WalkAnimation);
		Run.SetSequence(Enemy->RunAnimation);
	}

	// Keep the feet of walk and run in step while they blend.
	for (FAnimNode_SequencePlayer_Standalone* Gait : { &Walk, &Run })
	{
		Gait->SetGroupName(TEXT("Gait"));
		Gait->SetGroupMethod(EAnimSyncMethod::SyncGroup);
	}

	Locomotion.ResetPoses();
	for (FAnimNode_SequencePlayer_Standalone* Player : { &Idle, &Walk, &Run })
	{
		Locomotion.AddPose();
		Locomotion.Poses.Last().SetLinkNode(Player);
	}
	Locomotion.DesiredAlphas[0] = 1.f;
	Slot.Source.SetLinkNode(&Locomotion);
	Slot.bAlwaysUpdateSourcePose = true;

	FAnimInstanceProxy::Initialize(InAnimInstance); // Picks up GetCustomRootNode, so the graph has to be ready.
}

void FEnemyAnimInstanceProxy::GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes)
{
	OutNodes.Append({ &Idle, &Walk, &Run, &Locomotion, &Slot });
}

void FEnemyAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(InAnimInstance->GetOwningActor());
	if (!Enemy || Locomotion.DesiredAlphas.Num() != 3)
	{
		return;
	}

	const float Speed = Enemy->GetVelocity().Size2D();
	const float WalkSpeed = FMath::Max(Enemy->WalkAnimationSpeed, 1.f);
	const float RunSpeed = FMath::Max(Enemy->RunAnimationSpeed, WalkSpeed + 1.f);
	const float MoveAlpha = FMath::Clamp(Speed / WalkSpeed, 0.f, 1.f);
	const float RunAlpha = FMath::Clamp((Speed - WalkSpeed) / (RunSpeed - WalkSpeed), 0.f, 1.f);
	Locomotion.DesiredAlphas[0] = 1.f - MoveAlpha;
	Locomotion.DesiredAlphas[1] = MoveAlpha * (1.f - RunAlpha);
	Locomotion.DesiredAlphas[2] = MoveAlpha * RunAlpha;

	// Past the run clip's own speed, play it faster so the feet keep up.
	const float Rate = FMath::Clamp(Speed / FMath::Lerp(WalkSpeed, RunSpeed, RunAlpha), 0.5f, FMath::Max(Enemy->MaxGaitPlayRate, 0.5f));
	Walk.SetPlayRate(Rate);
	Run.SetPlayRate(Rate);
}
