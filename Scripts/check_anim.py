# 检查迁移后 AnimBlueprint 的父类是否正确解析到 LyraGame.LyraAnimInstance。

import unreal

paths = unreal.EditorAssetLibrary.list_assets('/Game', recursive=True, include_folder=False)
checked = 0
bad = []

for p in paths:
    pkg_path, _, asset_name = p.partition('.')
    if not asset_name.startswith('ABP_'):
        continue
    class_path = "%s.%s_C" % (pkg_path, asset_name)
    cls = unreal.load_class(None, class_path)
    if cls is None:
        bad.append("%s :: 生成类加载失败" % pkg_path)
        continue
    checked += 1
    parent = cls.get_super_class()
    parent_name = parent.get_name() if parent else 'None'
    unreal.log("ANIMBP: %s -> %s" % (pkg_path, parent_name))
    if parent_name != 'LyraAnimInstance':
        bad.append("%s :: 父类=%s" % (pkg_path, parent_name))

unreal.log("ANIMBP: checked=%d bad=%d" % (checked, len(bad)))
for b in bad:
    unreal.log("ANIMBP_BAD: %s" % b)
