# Builds /Game/Leafline/Materials/M_Leaf2 as a DUPLICATE of M_Leaf (blade mask, veins, bites, richness paleness, spent
# brown, backlight, wind sway and cutaway stay exactly as they are) and adds one Custom node "Leaf2" (leaf2_shade.hlsl)
# between M_Leaf's finished base colour and the Base Color output; its NormalTS output drives Normal. Spec:
# docs/briefs/leaf-material-2.md. The game picks it with Leaf.Tune look bLeafMaterial2 True (loaded by path).
# It is the body of an unreal-mcp ProgrammaticToolset.execute_tool_script call (the main session pastes it; agents never
# write .uasset files). Pattern and helpers as build_bark3_mcp.py.
# BASE: the M_Leaf expression wired to Base Color. docs/plan.md (M_Leaf, spent brown) says the brown blend
# LinearInterpolate_3 is the last step of the base colour; CHECK in the editor that M_Leaf's Base Color pin comes from it
# before running, and change BASE if not. If M_Leaf has anything wired to Normal, stop and tell the L1 agent.
# MODE='code' only replaces the Leaf2 node's Code on an existing M_Leaf2 (after editing the HLSL's constants): never
# delete and recreate an asset of the same name in one editor session (CLAUDE.md).
import json
MODE = 'build'  # 'build' duplicates M_Leaf and adds the Leaf2 node; 'code' updates Leaf2's Code and recompiles
DUP = True
HLSL = 'D:/UnrealProjects/AntTreeGame/Tools/materials/leaf2_shade.hlsl'
MAT = '/Game/Leafline/Materials/M_Leaf2.M_Leaf2'
BASE = 'MaterialExpressionLinearInterpolate_3'
M = 'editor_toolset.toolsets.material.MaterialTools.'
O = 'editor_toolset.toolsets.object.ObjectTools.'
A = 'editor_toolset.toolsets.asset.AssetTools.'

def t(name, args):
    return execute_tool(name, json.dumps(args))

def rp(e):
    return e['refPath'] if isinstance(e, dict) else str(e)

def code():
    with open(HLSL, 'r') as f:
        return f.read()

def sp(path, vals):
    return t(O + 'set_properties', {'instance': {'refPath': path}, 'values': json.dumps(vals)})['returnValue']

def gp(path, prop):
    got = t(O + 'get_properties', {'instance': {'refPath': path}, 'properties': [prop]})['returnValue']
    return (json.loads(got) if isinstance(got, str) else got)[prop]

def add(cls, x, y, props=None):
    e = rp(t(M + 'add_expression', {'material_or_function': {'refPath': MAT}, 'expression_class': {'refPath': '/Script/Engine.MaterialExpression' + cls}, 'x': x, 'y': y})['returnValue'])
    if props:
        sp(e, props)
    return e

def key(d, base):
    for k in (base[0].lower() + base[1:], base):
        if k in d:
            return k
    return base

def grow(path, prop, items):
    # As build_bark3_mcp.py: struct arrays only take when existing elements go back as read, one appended per call.
    cur = gp(path, prop)
    changed = False
    for i in range(min(len(cur), len(items))):
        for kk, vv in items[i].items():
            k = key(cur[i], kk)
            if cur[i].get(k) != vv:
                cur[i][k] = vv
                changed = True
    if changed:
        sp(path, {prop: cur})
        cur = gp(path, prop)
    while len(cur) < len(items):
        it = items[len(cur)]
        el = dict(cur[-1]) if cur else dict(it)
        for kk, vv in it.items():
            el[key(el, kk)] = vv
        sp(path, {prop: cur + [el]})
        cur = gp(path, prop)

def con(a, ao, b, bi):
    t(M + 'connect_expressions', {'from_expression': {'refPath': a}, 'from_output_name': ao, 'to_expression': {'refPath': b}, 'to_input_name': bi})

def out(e, name, prop):
    t(M + 'connect_to_output', {'expression': {'refPath': e}, 'output_name': name, 'material_property': prop})

def exprs():
    return [rp(e) for e in t(M + 'get_expressions', {'material_or_function': {'refPath': MAT}})['returnValue']]

def find(suffix):
    for e in exprs():
        if e.endswith('.' + suffix) or e.endswith(':' + suffix):
            return e
    raise Exception('no %s in %s' % (suffix, MAT))

def custom_node(desc):
    for e in exprs():
        if 'MaterialExpressionCustom' not in e:
            continue
        got = t(O + 'get_properties', {'instance': {'refPath': e}, 'properties': ['Description']})['returnValue']
        if (json.loads(got) if isinstance(got, str) else got).get('Description') == desc:
            return e
    raise Exception('no Custom node "%s" in %s' % (desc, MAT))

def build():
    if DUP:
        t(A + 'duplicate', {'path': '/Game/Leafline/Materials/M_Leaf', 'new_path': '/Game/Leafline/Materials/M_Leaf2'})
    base = find(BASE)
    X = -900
    uv = add('TextureCoordinate', X - 400, 600, {'CoordinateIndex': 0})
    uv2 = add('ComponentMask', X - 250, 600, {'R': True, 'G': True, 'B': False, 'A': False})
    con(uv, '', uv2, '')
    vc = add('VertexColor', X - 400, 720)
    wp = add('WorldPosition', X - 400, 840)
    ts = add('TwoSidedSign', X - 400, 960)
    leaf = add('Custom', X, 600, {'Code': code(), 'OutputType': 'CMOT_Float3', 'Description': 'Leaf2'})
    grow(leaf, 'Inputs', [{'InputName': n} for n in ['Base', 'UV', 'VC', 'VA', 'WP', 'TS']])
    grow(leaf, 'AdditionalOutputs', [{'OutputName': 'NormalTS', 'OutputType': 'CMOT_Float3'}])
    con(base, '', leaf, 'Base')
    con(uv2, '', leaf, 'UV')
    con(vc, '', leaf, 'VC')     # RGB
    con(vc, 'A', leaf, 'VA')    # alpha: richness
    con(wp, '', leaf, 'WP')
    con(ts, '', leaf, 'TS')
    # Connecting a new expression to an output replaces the old link; BASE keeps its other links (if any).
    out(leaf, '', 'MP_BaseColor')
    out(leaf, 'NormalTS', 'MP_Normal')
    ins = [i.get('InputName', i.get('inputName')) for i in gp(leaf, 'Inputs')]
    outs = t(M + 'get_expression_output_names', {'expression': {'refPath': leaf}})['returnValue']
    return {'leaf2': leaf, 'base_from': base, 'inputs': ins, 'outputs': outs}

def update_code():
    leaf = custom_node('Leaf2')
    sp(leaf, {'Code': code()})
    # Setting only Code did not always mark the package dirty (13 Nov): nudge a material property so it saves.
    clip = gp(MAT, 'OpacityMaskClipValue')
    sp(MAT, {'OpacityMaskClipValue': clip + 0.0001})
    sp(MAT, {'OpacityMaskClipValue': clip})
    return {'updated': leaf}

def run():
    res = build() if MODE == 'build' else update_code()
    errs = []
    try:
        t(M + 'recompile', {'material_or_function': {'refPath': MAT}})
    except Exception as ex:
        errs.append(str(ex)[:1500])
    t(A + 'save_assets', {'asset_paths': []})
    res['errors'] = errs
    return res
