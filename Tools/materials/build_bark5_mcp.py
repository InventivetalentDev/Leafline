# Builds /Game/Leafline/Materials/M_TreeBark5 (N1 step 2, knot dents, 27 Nov) as a DUPLICATE of M_TreeBark4 and gives its
# Custom node "Knot" the step-2 code: bark4_knot.hlsl with "#define KNOT_DENTS 1" in front, two more inputs (DentDepth,
# DentRim: new ScalarParameters, defaults 6 and 2; the game sets both on its instance) and one more output, PDO, wired to the material's Pixel Depth Offset.
# Everything else is M_TreeBark4's. The game uses M_TreeBark5 (a dynamic instance) only while the knot dents are on
# (Leaf.KnotDents 1, FTreeParams::bKnotDents); with them off it keeps M_TreeBark4, so step 1 is exactly as it was.
# It is the body of an unreal-mcp ProgrammaticToolset.execute_tool_script call (the main session pastes it; agents never
# write .uasset files). With DUP = False the script expects M_TreeBark5 to exist already.
# MODE='code' only replaces the Knot node's Code on an existing M_TreeBark5 (after editing bark4_knot.hlsl; the define is
# put in front again): never delete and recreate an asset of the same name in one editor session (CLAUDE.md).
# The editor's script sandbox reads files only inside D:/UnrealProjects/AntTreeGame: copy bark4_knot.hlsl there first.
import json
MODE = 'build'  # 'build' duplicates M_TreeBark4 and adds the inputs, the output and the define; 'code' updates the Code
DUP = True
HLSL = 'D:/UnrealProjects/AntTreeGame/Tools/materials/bark4_knot.hlsl'
MAT = '/Game/Leafline/Materials/M_TreeBark5.M_TreeBark5'
DEFINE = '#define KNOT_DENTS 1\n'
M = 'editor_toolset.toolsets.material.MaterialTools.'
O = 'editor_toolset.toolsets.object.ObjectTools.'
A = 'editor_toolset.toolsets.asset.AssetTools.'

def t(name, args):
    return execute_tool(name, json.dumps(args))

def rp(e):
    return e['refPath'] if isinstance(e, dict) else str(e)

def code():
    with open(HLSL, 'r') as f:
        return DEFINE + f.read()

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
    # is appended per call. Existing inputs keep their names and links; new ones are linked below.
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
    return t(A + 'duplicate', {'path': '/Game/Leafline/Materials/M_TreeBark4', 'new_path': '/Game/Leafline/Materials/M_TreeBark5'})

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
    knot = custom_node('Knot')
    sp(knot, {'Code': code()})
    X = -1700
    depth = add('ScalarParameter', X, 440, {'ParameterName': 'DentDepth', 'DefaultValue': 6.0})
    rim = add('ScalarParameter', X, 540, {'ParameterName': 'DentRim', 'DefaultValue': 2.0})
    # The existing inputs first, exactly as M_TreeBark4 has them, then the two new ones.
    grow(knot, 'Inputs', [{'InputName': n} for n in ['BaseCol', 'BaseRough', 'BaseNormal', 'BaseAO', 'WP', 'N', 'KnotTex', 'Count', 'Reach', 'Cam', 'DentDepth', 'DentRim']])
    grow(knot, 'AdditionalOutputs', [{'OutputName': n, 'OutputType': ty} for (n, ty) in
                                     [('Rough', 'CMOT_Float1'), ('NormalW', 'CMOT_Float3'), ('AO', 'CMOT_Float1'), ('PDO', 'CMOT_Float1')]])
    con(depth, '', knot, 'DentDepth')
    con(rim, '', knot, 'DentRim')
    out(knot, 'PDO', 'MP_PixelDepthOffset')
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
