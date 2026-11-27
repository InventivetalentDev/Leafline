# Builds /Game/Leafline/Materials/M_TreeBark4 (N1 shelter knots, 27 Nov) as a DUPLICATE of M_TreeBark3 (its cutaway,
# buried test, shadow pass, opacity chain and "Bark3" node stay exactly as they are) and adds a Custom node "Knot"
# (bark4_knot.hlsl) after Bark3: Bark3's colour, Rough, NormalW and AO feed it, plus fresh source nodes (world position,
# vertex normal, MPC_View CamPos) and three parameters set by ATreeActor::UpdateKnotMaterial on a dynamic instance:
# KnotTex (texture object: the knot data, a transient float texture), KnotCount (scalar, default 0 = no knots, the bark
# passes through unchanged) and KnotReach (scalar, cm). Base colour, roughness, normal and AO are reconnected to Knot.
# It is the body of an unreal-mcp ProgrammaticToolset.execute_tool_script call (the main session pastes it; agents never
# write .uasset files). With DUP = False the script expects M_TreeBark4 to exist already.
# MODE='code' only replaces the Knot node's Code on an existing M_TreeBark4 (after editing the HLSL): never delete and
# recreate an asset of the same name in one editor session (CLAUDE.md).
# Check after building: the material compiles (the result's 'errors' is empty), and in game the log has no
# "M_TreeBark4 not found" warning; Leaf.Knots 1 then Leaf.GoKnot shows the hollow at the ant.
import json
MODE = 'build'  # 'build' duplicates M_TreeBark3 and adds the Knot node; 'code' updates Knot's Code and recompiles
DUP = True
HLSL = 'D:/UnrealProjects/AntTreeGame/Tools/materials/bark4_knot.hlsl'  # main's checkout once the N1 branch is merged
MAT = '/Game/Leafline/Materials/M_TreeBark4.M_TreeBark4'
MPC = '/Game/Leafline/Materials/MPC_View.MPC_View'
# Any 2D texture: the material only needs a default; the game always sets KnotTex together with KnotCount > 0.
DEFAULT_TEX = '/Engine/EngineResources/Black.Black'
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
    # As build_bark3_mcp.py: struct arrays only take when the existing elements go back exactly as read and one element
    # is appended per call.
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

def dup():
    return t(A + 'duplicate', {'path': '/Game/Leafline/Materials/M_TreeBark3', 'new_path': '/Game/Leafline/Materials/M_TreeBark4'})

def custom(x, y, desc, inputs, outtype, extra=None):
    e = add('Custom', x, y, {'Code': code(), 'OutputType': outtype, 'Description': desc})
    grow(e, 'Inputs', [{'InputName': n} for n in inputs])
    if extra:
        grow(e, 'AdditionalOutputs', [{'OutputName': n, 'OutputType': ty} for (n, ty) in extra])
    return e

def custom_node(desc):
    exprs = [rp(e) for e in t(M + 'get_expressions', {'material_or_function': {'refPath': MAT}})['returnValue']]
    for e in exprs:
        if 'MaterialExpressionCustom' not in e:
            continue
        got = t(O + 'get_properties', {'instance': {'refPath': e}, 'properties': ['Description']})['returnValue']
        if (json.loads(got) if isinstance(got, str) else got).get('Description') == desc:
            return e
    raise Exception('no Custom node "%s" in %s' % (desc, MAT))

def out(e, name, prop):
    t(M + 'connect_to_output', {'expression': {'refPath': e}, 'output_name': name, 'material_property': prop})

def build():
    if DUP:
        dup()
    bark3 = custom_node('Bark3')
    X = -1700
    wp = add('WorldPosition', X, -300)
    nrm = add('VertexNormalWS', X, -180)
    cam = add('CollectionParameter', X, -60, {'Collection': MPC, 'ParameterName': 'CamPos'})
    tex = add('TextureObjectParameter', X, 60, {'ParameterName': 'KnotTex', 'Texture': DEFAULT_TEX})
    cnt = add('ScalarParameter', X, 220, {'ParameterName': 'KnotCount', 'DefaultValue': 0.0})
    rch = add('ScalarParameter', X, 320, {'ParameterName': 'KnotReach', 'DefaultValue': 40.0})
    # Input names differ from the output names (a Custom node's inputs and outputs share one namespace in the HLSL).
    knot = custom(-1100, -1000, 'Knot', ['BaseCol', 'BaseRough', 'BaseNormal', 'BaseAO', 'WP', 'N', 'KnotTex', 'Count', 'Reach', 'Cam'],
                  'CMOT_Float3', [('Rough', 'CMOT_Float1'), ('NormalW', 'CMOT_Float3'), ('AO', 'CMOT_Float1')])
    con(bark3, '', knot, 'BaseCol')
    con(bark3, 'Rough', knot, 'BaseRough')
    con(bark3, 'NormalW', knot, 'BaseNormal')
    con(bark3, 'AO', knot, 'BaseAO')
    for (src, pin) in [(wp, 'WP'), (nrm, 'N'), (tex, 'KnotTex'), (cnt, 'Count'), (rch, 'Reach'), (cam, 'Cam')]:
        con(src, '', knot, pin)
    # Connecting a new expression to a material output replaces the old link (Bark3's). The opacity mask is not touched.
    out(knot, '', 'MP_BaseColor')
    out(knot, 'Rough', 'MP_Roughness')
    out(knot, 'NormalW', 'MP_Normal')
    out(knot, 'AO', 'MP_AmbientOcclusion')
    ins = [i.get('InputName', i.get('inputName')) for i in gp(knot, 'Inputs')]
    outs = t(M + 'get_expression_output_names', {'expression': {'refPath': knot}})['returnValue']
    return {'knot': knot, 'inputs': ins, 'outputs': outs}

def update_code():
    knot = custom_node('Knot')
    sp(knot, {'Code': code()})
    # Setting only Code did not always mark the package dirty (13 Nov): nudge a material property so it saves.
    sp(MAT, {'OpacityMaskClipValue': 0.5001})
    sp(MAT, {'OpacityMaskClipValue': 0.5})
    return {'updated': knot}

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
