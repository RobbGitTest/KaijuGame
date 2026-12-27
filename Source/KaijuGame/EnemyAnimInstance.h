// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_SequencePlayer.h"
#include "AnimNodes/AnimNode_MultiWayBlend.h"
#include "AnimNodes/AnimNode_Slot.h"
#include "EnemyAnimInstance.generated.h"

/** The anim graph of UEnemyAnimInstance, built in code: idle / walk / run blended by speed, then the default montage slot. */
USTRUCT()
struct FEnemyAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FEnemyAnimInstanceProxy() = default;
	explicit FEnemyAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

protected:
	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return &Slot; }
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override;

private:
	FAnimNode_SequencePlayer_Standalone Idle;
	FAnimNode_SequencePlayer_Standalone Walk;
	FAnimNode_SequencePlayer_Standalone Run;
	FAnimNode_MultiWayBlend Locomotion;
	FAnimNode_Slot Slot;
};

/**
 * Animation for any AEnemyCharacter, without an Animation Blueprint. The clips come from the enemy (its "Enemy|Animation"
 * properties); attacks and deaths play through the default slot. An enemy that needs more can use its own AnimBP instead,
 * as long as that has a DefaultSlot node.
 */
UCLASS(Transient)
class KAIJUGAME_API UEnemyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FEnemyAnimInstanceProxy(this); }
};
