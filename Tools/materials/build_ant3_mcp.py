# Builds /Game/Leafline/Materials/M_Ant3 (the idle ant, P7) as a DUPLICATE of M_Ant2, so the look (AntLook) and the
# gait stay exactly M_Ant2's, and adds one Custom node, "AntIdle" (Tools/materials/ant_idle.hlsl), whose local offset is
# transformed to world space and ADDED to whatever fed M_Ant2's World Position Offset (the gait chain):
#   PreSkinnedPosition (Pre-Skinned Local Position) -> AntIdle.LP, TexCoord[0] -> UV0, TexCoord[1] -> UV1,
#   VectorParameters IdleAntL, IdleAntR, IdleHead, IdleLeg (default 0) -> the inputs of the same names,
#   AntIdle -> Transform (Local -> World, a vector) -> Add.B;  gait source -> Add.A;  Add -> World Position Offset.
# The game loads M_Ant3 by path and falls back to M_Ant2 (AAntPawn::ApplyLook, Leaf.AntIdle 0|1).
# It is the body of an unreal-mcp ProgrammaticToolset.execute_tool_script call (the main session pastes it; agents never
# write .uasset files). MODE='probe' changes nothing and returns what feeds M_Ant2's World Position Offset; MODE='build'
# once, under the new name only (never delete and recreate an asset of the same name in one editor session);
# MODE='code' replaces the AntIdle node's Code on an existing M_Ant3 and recompiles.
import json
MODE = 'build'
# The editor can only read files inside the main project: merge the HLSL into main first.
HLSL = 'D:/UnrealProjects/AntTreeGame/Tools/materials/ant_idle.hlsl'
SRC = '/Game/Leafline/Materials/M_Ant2.M_Ant2'
MAT = '/Game/Leafline/Materials/M_Ant3.M_Ant3'
# Fill by hand if the lookup fails: (expression path in M_Ant3, output name ('' = first)), e.g.
# ('/Game/Leafline/Materials/M_Ant3.M_Ant3:MaterialExpressionTransform_0', '')
WPO_SOURCE = None
PARAMS = ['IdleAntL', 'IdleAntR', 'IdleHead', 'IdleLeg']
M = 'editor_toolset.toolsets.material.MaterialTools.'
O = 'editor_toolset.toolsets.object.ObjectTools.'
A = 'editor_toolset.toolsets.asset.AssetTools.'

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
    # Same as build_bark2_mcp.py: struct arrays only take when existing elements go back exactly as read, one per call.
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

def custom(x, y, desc, n, inputs, outtype):
    e = add('Custom', x, y, {'Code': node_code(n), 'OutputType': outtype, 'Description': desc})
    grow(e, 'Inputs', [{'InputName': i} for i in inputs])
    return e

def con(a, ao, b, bi):
    t(M + 'connect_expressions', {'from_expression': {'refPath': a}, 'from_output_name': ao, 'to_expression': {'refPath': b}, 'to_input_name': bi})

def out(e, name, prop):
    t(M + 'connect_to_output', {'expression': {'refPath': e}, 'output_name': name, 'material_property': prop})

def dup():
    # AssetTools.duplicate(path, new_path), as the main session found on 14 Nov (build_bark3_mcp.py).
    return t(A + 'duplicate', {'path': '/Game/Leafline/Materials/M_Ant2', 'new_path': '/Game/Leafline/Materials/M_Ant3'})

def find_ref(v):
    # The expression path anywhere in a property value read back from an FExpressionInput.
    if isinstance(v, str):
        return v if 'MaterialExpression' in v else None
    if isinstance(v, dict):
        for k in ('Expression', 'expression'):
            if k in v:
                r = find_ref(v[k])
                if r:
                    return r
        for vv in v.values():
            r = find_ref(vv)
            if r:
                return r
    if isinstance(v, list):
        for vv in v:
            r = find_ref(vv)
            if r:
                return r
    return None

def field(v, name, default=None):
    if isinstance(v, dict):
        for k in (name, name[0].lower() + name[1:]):
            if k in v:
                return v[k]
    return default

def property_input(mat_path, prop):
    # As in build_ground2_mcp.py: MaterialTools.get_property_input, argument names tried in turn.
    for a in ({'material': {'refPath': mat_path}, 'material_property': prop}, {'material': {'refPath': mat_path}, 'property': prop},
              {'material_or_function': {'refPath': mat_path}, 'material_property': prop}):
        try:
            return t(M + 'get_property_input', a)['returnValue']
        except Exception:
            pass
    return None

def wpo_source(mat_path, mat_name, src_name):
    """(expression path in mat_path, output name) feeding World Position Offset, plus what was tried."""
    tried = []
    v = property_input(mat_path, 'MP_WorldPositionOffset')
    tried.append('get_property_input -> %s' % json.dumps(v)[:300])
    ref = find_ref(v)
    if not ref:
        for h in (mat_path, mat_path + ':' + mat_name + 'EditorOnlyData', mat_path + ':' + src_name + 'EditorOnlyData'):
            try:
                v = gp(h, 'WorldPositionOffset')
            except Exception as ex:
                tried.append('%s: %s' % (h, str(ex)[:160]))
                continue
            tried.append('%s -> %s' % (h, json.dumps(v)[:300]))
            ref = find_ref(v)
            if ref:
                break
    if not ref:
        return None, tried
    if field(v, 'Mask', 0):
        raise Exception('World Position Offset is fed through a channel mask from %s: set WPO_SOURCE by hand (%s)' % (ref, tried))
    idx = field(v, 'OutputIndex', 0) or 0
    if idx != 0:
        raise Exception('World Position Offset comes from output %d of %s: set WPO_SOURCE = (path, output name) by hand' % (idx, ref))
    return (ref, ''), tried

def build():
    log = []
    dup()
    src = WPO_SOURCE
    if not src:
        src, tried = wpo_source(MAT, 'M_Ant3', 'M_Ant2')
        log += tried
        if src:
            src = (src[0].replace('M_Ant2.M_Ant2:', 'M_Ant3.M_Ant3:'), src[1])
    if not src:
        return {'error': 'Nothing found feeding World Position Offset (the gait); M_Ant3 exists but is unchanged. Set WPO_SOURCE and run MODE=wire.', 'log': log}
    return wire(src, log)

def wire(src=None, log=None):
    log = log or []
    if src is None:
        src = WPO_SOURCE
        if not src:
            src, tried = wpo_source(MAT, 'M_Ant3', 'M_Ant2')
            log += tried
            if src:
                src = (src[0].replace('M_Ant2.M_Ant2:', 'M_Ant3.M_Ant3:'), src[1])
        if not src:
            return {'error': 'set WPO_SOURCE', 'log': log}
    X = -2600
    lp = add('PreSkinnedPosition', X, 1400)
    uv0 = add('TextureCoordinate', X, 1500, {'CoordinateIndex': 0})
    uv1 = add('TextureCoordinate', X, 1600, {'CoordinateIndex': 1})
    pe = []
    for k, nm in enumerate(PARAMS):
        e = add('VectorParameter', X, 1720 + 120 * k, {'ParameterName': nm})
        for v in ({'r': 0.0, 'g': 0.0, 'b': 0.0, 'a': 0.0}, {'R': 0.0, 'G': 0.0, 'B': 0.0, 'A': 0.0}, '(R=0.0,G=0.0,B=0.0,A=0.0)'):
            try:
                sp(e, {'DefaultValue': v})
                break
            except Exception:
                pass
        pe.append(e)
    node = custom(-2000, 1500, 'AntIdle', 1, ['LP', 'UV0', 'UV1'] + PARAMS, 'CMOT_Float3')
    xf = add('Transform', -1600, 1500, {'TransformSourceType': 'TRANSFORMSOURCE_Local', 'TransformType': 'TRANSFORM_World'})
    sm = add('Add', -1300, 1300)
    con(lp, '', node, 'LP')
    con(uv0, '', node, 'UV0')
    con(uv1, '', node, 'UV1')
    for e, nm in zip(pe, PARAMS):
        con(e, '', node, nm)     # '' = the parameter's first output, RGB (float3)
    con(node, '', xf, '')  # the Transform's one input is unnamed
    con(src[0], src[1], sm, 'A')
    con(xf, '', sm, 'B')
    # Connecting a new expression to an output replaces the old link; the gait chain now feeds Add.A.
    out(sm, '', 'MP_WorldPositionOffset')
    log.append('gait source: ' + json.dumps(src))
    return {'node': node, 'transform': xf, 'add': sm, 'log': log}

def update_code():
    exprs = [rp(e) for e in t(M + 'get_expressions', {'material_or_function': {'refPath': MAT}})['returnValue']]
    done = []
    for e in exprs:
        if 'MaterialExpressionCustom' not in e:
            continue
        got = t(O + 'get_properties', {'instance': {'refPath': e}, 'properties': ['Description']})['returnValue']
        desc = (json.loads(got) if isinstance(got, str) else got).get('Description')
        if desc == 'AntIdle':
            sp(e, {'Code': node_code(1)})
            done.append(desc)
    # Setting only Code did not always mark the package dirty (13 Nov): nudge a material property so it saves.
    sp(MAT, {'OpacityMaskClipValue': 0.3334})
    sp(MAT, {'OpacityMaskClipValue': 0.3333})
    return {'updated': done}

def run():
    if MODE == 'probe':
        src, tried = wpo_source(SRC, 'M_Ant2', 'M_Ant')
        return {'wpo_source': src, 'tried': tried}
    res = build() if MODE == 'build' else (wire() if MODE == 'wire' else update_code())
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
