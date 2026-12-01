# 把蓝图脚步 Notify（AN_FootPlant_Left/Right）的父类换成 C++ UFootstepNotify。

import unreal

PARENT_PATH = '/Script/FARBOUND.FootstepNotify'
parent_class = unreal.load_class(None, PARENT_PATH)
if parent_class is None:
    unreal.log_error("REPARENT: 找不到 %s" % PARENT_PATH)
else:
    for asset_path in (
        '/Game/Effects/AnimationNotifies/AN_FootPlant_Left',
        '/Game/Effects/AnimationNotifies/AN_FootPlant_Right',
    ):
        bp = unreal.load_asset(asset_path)
        if bp is None:
            unreal.log_error("REPARENT: 加载失败 %s" % asset_path)
            continue

        done = False
        for call in (
            lambda: unreal.BlueprintEditorLibrary.reparent_blueprint(bp, parent_class),
            lambda: bp.set_editor_property('parent_class', parent_class),
        ):
            try:
                call()
                done = True
                break
            except Exception as exc:  # noqa: BLE001
                unreal.log("REPARENT_RETRY: %s :: %s" % (asset_path, exc))

        if done:
            unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
            new_parent = None
            try:
                new_parent = bp.get_editor_property('parent_class')
            except Exception:
                pass
            unreal.log("REPARENT_OK: %s -> %s" % (asset_path, new_parent))
        else:
            unreal.log_error("REPARENT_FAIL: %s" % asset_path)
