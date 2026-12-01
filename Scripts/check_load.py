# 批量加载 FARBOUND Content 下的所有资产，报告加载失败的包。
# 用法：UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this>" -unattended -nopause -nullrhi -log

import unreal

asset_registry = unreal.AssetRegistryHelpers.get_asset_registry()
assets = asset_registry.get_all_assets(True)

paths = sorted({str(a.package_name) for a in assets})

# __ExternalActors__ / __ExternalObjects__ 是 World Partition 的关卡内对象，不是可独立加载的资产；
# 个别音频设置对象也不是资产，跳过它们，避免误报。
SKIP_MARKERS = ('/__ExternalActors__/', '/__ExternalObjects__/', 'TempITDSpatializationSourceSettings')
paths = [p for p in paths if not any(m in p for m in SKIP_MARKERS)]

unreal.log("CHECKLOAD: total assets = %d" % len(paths))

failed = []
for p in paths:
    try:
        obj = unreal.load_asset(p)
        if obj is None:
            failed.append(p)
    except Exception as exc:  # noqa: BLE001
        failed.append("%s :: %s" % (p, exc))

unreal.log("CHECKLOAD: failed = %d" % len(failed))
for f in failed:
    unreal.log("CHECKLOAD_FAIL: %s" % f)

unreal.log("CHECKLOAD: done")
