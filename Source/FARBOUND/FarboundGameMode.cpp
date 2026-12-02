// FARBOUND 默认 GameMode 实现。

#include "FarboundGameMode.h"

#include "Character/FarboundCharacter.h"
#include "Game/FarboundGameState.h"
#include "Player/FarboundPlayerController.h"
#include "Player/FarboundPlayerState.h"

AFarboundGameMode::AFarboundGameMode()
{
	DefaultPawnClass = AFarboundCharacter::StaticClass();
	PlayerControllerClass = AFarboundPlayerController::StaticClass();
	PlayerStateClass = AFarboundPlayerState::StaticClass();
	GameStateClass = AFarboundGameState::StaticClass();
}
