# 勘察 ABP_Mannequin_Base 的变量与函数图，为状态层 C++ 化做准备。

import unreal

PATH = '/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base'
bp = unreal.load_asset(PATH)
unreal.log("PROBE: asset=%s type=%s" % (PATH, type(bp).__name__))

for prop in ('new_variables', 'function_graphs', 'ubergraph_pages', 'generated_class', 'parent_class', 'skeleton'):
    try:
        value = bp.get_editor_property(prop)
        if hasattr(value, '__len__'):
            unreal.log("PROBE_PROP: %s len=%d" % (prop, len(value)))
        else:
            unreal.log("PROBE_PROP: %s = %s" % (prop, value))
    except Exception as exc:  # noqa: BLE001
        unreal.log("PROBE_PROP_ERR: %s :: %s" % (prop, exc))

try:
    variables = bp.get_editor_property('new_variables')
    for v in variables:
        name = v.get_editor_property('var_name')
        try:
            ptype = v.get_editor_property('var_type')
            cat = ptype.get_editor_property('pin_category')
            sub = ptype.get_editor_property('pin_sub_category_object')
            unreal.log("PROBE_VAR: %s  (%s / %s)" % (name, cat, sub))
        except Exception:
            unreal.log("PROBE_VAR: %s" % name)
except Exception as exc:  # noqa: BLE001
    unreal.log("PROBE_VAR_ERR: %s" % exc)

try:
    graphs = bp.get_editor_property('function_graphs')
    for g in graphs:
        unreal.log("PROBE_GRAPH: %s" % g.get_name())
except Exception as exc:  # noqa: BLE001
    unreal.log("PROBE_GRAPH_ERR: %s" % exc)
