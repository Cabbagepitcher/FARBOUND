// FARBOUND 默认 GameMode 实现。

#include "FarboundGameMode.h"

#include "Character/FarboundCharacter.h"

AFarboundGameMode::AFarboundGameMode()
{
	DefaultPawnClass = AFarboundCharacter::StaticClass();
}
