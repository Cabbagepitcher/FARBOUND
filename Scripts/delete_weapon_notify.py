# 删除依赖 Lyra 装备系统（ULyraPawnComponent_CharacterParts）的蓝图 Notify，
# 武器装备/卸下改由后续 C++ 的 UWeaponAnimComponent 负责。

import unreal

target = '/Game/Characters/Heroes/Mannequin/Animations/AnimNotifies/AN_PlayWeaponMontage'
if unreal.EditorAssetLibrary.does_asset_exist(target):
    if unreal.EditorAssetLibrary.delete_asset(target):
        unreal.log("NOTIFY_DEL: %s" % target)
    else:
        unreal.log("NOTIFY_DEL_FAIL: %s" % target)
else:
    unreal.log("NOTIFY_DEL: 不存在 %s" % target)
