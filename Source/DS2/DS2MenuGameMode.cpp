#include "DS2MenuGameMode.h"

#include "DS2MenuPlayerController.h"
#include "DS2PlayerState.h"

ADS2MenuGameMode::ADS2MenuGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ADS2MenuPlayerController::StaticClass();
	PlayerStateClass = ADS2PlayerState::StaticClass();
}
