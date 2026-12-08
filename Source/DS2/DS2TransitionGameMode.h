#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DS2TransitionGameMode.generated.h"

/**
 * Neutral GameMode: no pawn, no menu, no HUD.
 * Used as GlobalDefaultGameMode so maps WITHOUT their own override (TransitionMap during
 * seamless travel) no longer fall back to the menu GameMode and spawn menu widgets.
 * Every real DS2 map sets its own GameMode (MYMAP, LobbyMap, race via ?game=).
 */
UCLASS()
class DS2_API ADS2TransitionGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADS2TransitionGameMode()
	{
		DefaultPawnClass = nullptr;
		bUseSeamlessTravel = true;
	}
};
