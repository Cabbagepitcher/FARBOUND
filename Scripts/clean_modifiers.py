# 清理序列/蒙太奇上的 AnimationModifiersAssetUserData 绑定，
# 并删除依赖 Lyra ContextEffects 的 Modifier 蓝图资产（对应迁移文档 §3.2）。

import unreal

SEQ_CLASSES = (unreal.AnimSequence, unreal.AnimMontage, unreal.AnimComposite)

visited = 0
cleared = 0
failed = []

for p in unreal.EditorAssetLibrary.list_assets('/Game', recursive=True, include_folder=False):
    asset = unreal.load_asset(p)
    if asset is None or not isinstance(asset, SEQ_CLASSES):
        continue
    visited += 1
    try:
        data = asset.get_editor_property('asset_user_data')
    except Exception as exc:  # noqa: BLE001
        failed.append("%s :: %s" % (p, exc))
        continue
    if data:
        asset.set_editor_property('asset_user_data', [])
        unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
        cleared += 1

unreal.log("MODCLEAN: sequences=%d cleared=%d failed=%d" % (visited, cleared, len(failed)))
for f in failed:
    unreal.log("MODCLEAN_FAIL: %s" % f)

modifier_dir = '/Game/Characters/Heroes/Mannequin/Animations/AnimModifiers'
for p in unreal.EditorAssetLibrary.list_assets(modifier_dir, recursive=True, include_folder=False):
    pkg = p.partition('.')[0]
    if unreal.EditorAssetLibrary.delete_asset(pkg):
        unreal.log("MODCLEAN_DEL: %s" % pkg)
    else:
        unreal.log("MODCLEAN_DEL_FAIL: %s" % pkg)

unreal.log("MODCLEAN: done")
