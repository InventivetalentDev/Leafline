# Builds /Game/Leafline/Materials/M_Ground3 (L4 worn paths, Game Off 28 Nov) as a DUPLICATE of M_Ground2, and puts one
# Custom node, "GroundPath" (Tools/materials/ground3_path.hlsl), between GroundFar's three outputs (Base Colour, Rough, Nrm)
# and the material's Base Colour / Roughness / Normal. Everything else stays as in M_Ground2. With PathCount 0 the node
# passes GroundFar through unchanged. The game loads M_Ground3 by path only while the floor's worn paths are on
# (ATreeActor::SetGroundPaths, Leaf.FloorL4 / Leaf.Tune floor bWornPaths) and sets PathCount, Path0..Path15 and the scalars
# on its dynamic instance; off, the ground is M_Ground2 as before; without the asset the paths show in the litter only.
# It is the body of an unreal-mcp ProgrammaticToolset.execute_tool_script call (the main session pastes it; agents never
# write .uasset files). MODE='build' once, under the new name only (never delete and recreate an asset of the same name in
# one editor session); MODE='code' replaces the GroundPath node's Code on an existing M_Ground3.
# Tool names and argument forms are the ones build_ground2_mcp.py used on 14 Nov (AssetTools.duplicate(path, new_path),
# MaterialTools.add_expression / connect_expressions / connect_to_output / get_expressions / recompile).
import json
MODE = 'build'
# The editor can only read files inside the main project: merge the HLSL into main first.
HLSL = 'D:/UnrealProjects/AntTreeGame/Tools/materials/ground3_path.hlsl'
SRC = '/Game/Leafline/Materials/M_Ground2'
DST = '/Game/Leafline/Materials/M_Ground3'
MAT = DST + '.M_Ground3'
M = 'editor_toolset.toolsets.material.MaterialTools.'
O = 'editor_toolset.toolsets.object.ObjectTools.'
A = 'editor_toolset.toolsets.asset.AssetTools.'
NPATH = 16

def t(name, args):
    return execute_tool(name, json.dumps(args))

def rp(e):
    return e['refPath'] if isinstance(e, dict) else str(e)

def node_code(n):
    with open(HLSL, 'r') as f:
        src = f.read()
    b = src.index('---- BEGIN NODE %d' % n)
    b = src.index('\n', b) + 1
    e = src.index('// ---- END NODE %d' % n, b)
    return src[b:e]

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
    # As in build_ground2_mcp.py: struct arrays only take when existing elements go back exactly as read, one per call.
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

def custom(x, y, desc, n, inputs, outtype, extra=None):
    e = add('Custom', x, y, {'Code': node_code(n), 'OutputType': outtype, 'Description': desc})
    grow(e, 'Inputs', [{'InputName': i} for i in inputs])
    if extra:
        grow(e, 'AdditionalOutputs', [{'OutputName': nm, 'OutputType': ty} for (nm, ty) in extra])
    return e

def con(a, ao, b, bi):
    t(M + 'connect_expressions', {'from_expression': {'refPath': a}, 'from_output_name': ao, 'to_expression': {'refPath': b}, 'to_input_name': bi})

def out(e, name, prop):
    t(M + 'connect_to_output', {'expression': {'refPath': e}, 'output_name': name, 'material_property': prop})

def find_custom(desc):
    for e in [rp(x) for x in t(M + 'get_expressions', {'material_or_function': {'refPath': MAT}})['returnValue']]:
        if 'MaterialExpressionCustom' not in e:
            continue
        got = t(O + 'get_properties', {'instance': {'refPath': e}, 'properties': ['Description']})['returnValue']
        if (json.loads(got) if isinstance(got, str) else got).get('Description') == desc:
            return e
    return None

def build():
    t(A + 'duplicate', {'path': SRC, 'new_path': DST})
    far = find_custom('GroundFar')
    if not far:
        return {'error': 'GroundFar node not found in M_Ground3 (the copy of M_Ground2); M_Ground3 exists but is unchanged'}
    X = -1100
    wp = add('WorldPosition', X, 900)
    scal = [('PathCount', 0.0), ('PathHalf', 90.0), ('PathEdge', 80.0), ('PathWobble', 50.0), ('PathWave', 700.0), ('PathAmount', 0.8)]
    se = [add('ScalarParameter', X, 1000 + 90 * k, {'ParameterName': nm, 'DefaultValue': dv}) for k, (nm, dv) in enumerate(scal)]
    ve = [add('VectorParameter', X - 300, 900 + 90 * i, {'ParameterName': 'Path%d' % i}) for i in range(NPATH)]
    names = ['Col', 'Rough', 'Nrm', 'WP', 'PathCount'] + ['Path%d' % i for i in range(NPATH)] + [nm for (nm, _) in scal[1:]]
    node = custom(-700, 400, 'GroundPath', 1, names, 'CMOT_Float3', [('Rough2', 'CMOT_Float1'), ('Nrm2', 'CMOT_Float3')])
    con(far, '', node, 'Col')
    con(far, 'Rough', node, 'Rough')
    con(far, 'Nrm', node, 'Nrm')
    con(wp, '', node, 'WP')
    for e, (nm, _) in zip(se, scal):
        con(e, '', node, nm)
    for i, e in enumerate(ve):
        con(e, 'RGBA', node, 'Path%d' % i)   # the default output is RGB (float3); float4 segs[16] needs RGBA (main, 28 Nov)
    out(node, '', 'MP_BaseColor')
    out(node, 'Rough2', 'MP_Roughness')
    out(node, 'Nrm2', 'MP_Normal')
    return {'node': node, 'far': far}

def update_code():
    e = find_custom('GroundPath')
    if not e:
        return {'error': 'GroundPath node not found'}
    sp(e, {'Code': node_code(1)})
    # Setting only Code did not always mark the package dirty (13 Nov): nudge a material property so it saves.
    sp(MAT, {'OpacityMaskClipValue': 0.3334})
    sp(MAT, {'OpacityMaskClipValue': 0.3333})
    return {'updated': e}

def run():
    res = build() if MODE == 'build' else update_code()
    if 'error' in res:
        return res
    errs = []
    try:
        t(M + 'recompile', {'material_or_function': {'refPath': MAT}})
    except Exception as ex:
        errs.append(str(ex)[:1500])
    t(A + 'save_assets', {'asset_paths': []})
    res['errors'] = errs
    return res
