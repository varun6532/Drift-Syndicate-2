#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DS2MenuGameMode.generated.h"

/**
 * Main Menu and Multiplayer Garage GameMode used on /Game/MYMAP.
 * Spawns no driving pawn; presentation is handled by ADS2GarageShowroom and WBP_Multiplayer.
 */
UCLASS()
class DS2_API ADS2MenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADS2MenuGameMode();
};
