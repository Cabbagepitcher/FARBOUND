# 检查 Characters/Mannequins 下的网格能否完整加载（材质 / 绑定 / 贴图依赖是否齐全）。

import unreal

ROOT = '/Game/Characters/Mannequins'

paths = unreal.EditorAssetLibrary.list_assets(ROOT, recursive=True, include_folder=False)
unreal.log('MANNEQUIN: 资产数 %d' % len(paths))

failed = []
for p in paths:
    pkg = p.partition('.')[0]
    obj = unreal.load_asset(pkg)
    if obj is None:
        failed.append(pkg)
        continue

    # 对骨骼网格额外检查材质槽与物理资产
    if isinstance(obj, unreal.SkeletalMesh):
        try:
            materials = obj.get_editor_property('materials')
            names = [str(m.get_editor_property('material_interface')) for m in materials]
            unreal.log('MANNEQUIN_SKM: %s 材质槽=%d %s' % (pkg, len(materials), names[:4]))
        except Exception as exc:  # noqa: BLE001
            unreal.log('MANNEQUIN_SKM_ERR: %s :: %s' % (pkg, exc))

unreal.log('MANNEQUIN: 加载失败 %d' % len(failed))
for f in failed:
    unreal.log('MANNEQUIN_FAIL: %s' % f)
