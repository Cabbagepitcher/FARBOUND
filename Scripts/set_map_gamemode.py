# 把 M_Test 关卡 WorldSettings 的 GameMode 指向新的 BP_FarboundGameMode（原 GM_Main 已删除）。

import unreal

MAP_PATH = '/Game/Map/M_Test'
GM_CLASS = '/Game/FARBOUND/Game/BP_FarboundGameMode.BP_FarboundGameMode_C'

game_mode_class = unreal.load_class(None, GM_CLASS)
if game_mode_class is None:
    unreal.log_error('SETGM: 找不到 %s' % GM_CLASS)
else:
    try:
        unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
    except Exception as exc:  # noqa: BLE001
        unreal.log_error('SETGM: 打开关卡失败 %s' % exc)
    else:
        world = None
        for getter in (
            lambda: unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(),
            lambda: unreal.EditorLevelLibrary.get_editor_world(),
        ):
            try:
                world = getter()
                if world:
                    break
            except Exception:  # noqa: BLE001
                continue

        if world is None:
            unreal.log_error('SETGM: 取不到编辑器 World')
        else:
            settings = world.get_world_settings()
            settings.set_editor_property('default_game_mode', game_mode_class)
            unreal.log('SETGM: 已设置 WorldSettings.DefaultGameMode = %s' % settings.get_editor_property('default_game_mode'))

            saved = False
            for saver in (
                lambda: unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level(),
                lambda: unreal.EditorLevelLibrary.save_current_level(),
            ):
                try:
                    saver()
                    saved = True
                    break
                except Exception as exc:  # noqa: BLE001
                    unreal.log('SETGM: 保存重试 %s' % exc)
            unreal.log('SETGM: 保存结果 %s' % saved)
