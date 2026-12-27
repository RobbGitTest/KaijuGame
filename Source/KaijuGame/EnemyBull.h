// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "EnemyCharacter.h"
#include "EnemyBull.generated.h"

/**
 * The SciFi Beast. Charges the player and mixes punches, slams, headbutts and a long combo up close;
 * when the player is far away it throws red energy balls while closing in. All behaviour is in AEnemyCharacter.
 */
UCLASS()
class KAIJUGAME_API AEnemyBull : public AEnemyCharacter
{
	GENERATED_BODY()

public:
	AEnemyBull();
};
