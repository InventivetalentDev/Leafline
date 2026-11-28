# Leaf material 2, final round (L1, 28 Nov night; docs/briefs/leaf-material-2.md, round 5): a small gain on M_Leaf2's
# Subsurface Color (the backlight), so leaves seen against the sky from below are not darker than with M_Leaf.
# Round 4 measured them at L 0.449 -> 0.444 at evening (noon 0.746 -> 0.745); the Leaf2 node cannot reach the backlight.
# Adds ONE node to the existing M_Leaf2: Multiply (A = the expression now wired to Subsurface Color, B = GAIN) and wires it
# to Subsurface Color. Nothing else changes; M_Leaf is untouched.
# Body of an unreal-mcp ProgrammaticToolset.execute_tool_script call (the main session pastes it; agents never write
# .uasset files). Helpers as build_leaf2_mcp.py.
# SSS_FROM: docs/plan.md (M_Leaf, spent brown) says LinearInterpolate_4 blends the backlight toward brown by vertex R, the
# last step of the backlight; CHECK in the editor that M_Leaf2's Subsurface Color comes from it, and change SSS_FROM if not.
# MODE='gain' only changes the Multiply's constant on an existing M_Leaf2 (never delete and recreate the asset).
import json
MODE = 'build'   # 'build' adds the Multiply; 'gain' sets its constant
GAIN = 1.06      # ~2.5% more transmitted light in linear terms covers the 1.1% display lightness lost; slightly over, never under
MAT = '/Game/Leafline/Materials/M_Leaf2.M_Leaf2'
SSS_FROM = 'MaterialExpressionLinearInterpolate_4'
DESC = 'Leaf2 backlight gain'
M = 'editor_toolset.toolsets.material.MaterialTools.'
O = 'editor_toolset.toolsets.object.ObjectTools.'
A = 'editor_toolset.toolsets.asset.AssetTools.'

def t(name, args):
    return execute_tool(name, json.dumps(args))

def rp(e):
    return e['refPath'] if isinstance(e, dict) else str(e)

def sp(path, vals):
    return t(O + 'set_properties', {'instance': {'refPath': path}, 'values': json.dumps(vals)})['returnValue']

def gp(path, prop):
    got = t(O + 'get_properties', {'instance': {'refPath': path}, 'properties': [prop]})['returnValue']
    return (json.loads(got) if isinstance(got, str) else got)[prop]

def exprs():
    return [rp(e) for e in t(M + 'get_expressions', {'material_or_function': {'refPath': MAT}})['returnValue']]

def find(suffix):
    for e in exprs():
        if e.endswith('.' + suffix) or e.endswith(':' + suffix):
            return e
    raise Exception('no %s in %s' % (suffix, MAT))

def find_desc(desc):
    for e in exprs():
        if 'MaterialExpressionMultiply' not in e:
            continue
        if gp(e, 'Desc') == desc:
            return e
    raise Exception('no Multiply "%s" in %s' % (desc, MAT))

def build():
    src = find(SSS_FROM)
    mul = rp(t(M + 'add_expression', {'material_or_function': {'refPath': MAT}, 'expression_class': {'refPath': '/Script/Engine.MaterialExpressionMultiply'}, 'x': -300, 'y': 900})['returnValue'])
    sp(mul, {'ConstB': GAIN, 'Desc': DESC})
    t(M + 'connect_expressions', {'from_expression': {'refPath': src}, 'from_output_name': '', 'to_expression': {'refPath': mul}, 'to_input_name': 'A'})
    # Connecting a new expression to an output replaces the old link; SSS_FROM keeps its other links.
    t(M + 'connect_to_output', {'expression': {'refPath': mul}, 'output_name': '', 'material_property': 'MP_SubsurfaceColor'})
    return {'multiply': mul, 'from': src, 'gain': GAIN}

def gain():
    mul = find_desc(DESC)
    sp(mul, {'ConstB': GAIN})
    clip = gp(MAT, 'OpacityMaskClipValue')
    sp(MAT, {'OpacityMaskClipValue': clip + 0.0001})
    sp(MAT, {'OpacityMaskClipValue': clip})
    return {'multiply': mul, 'gain': GAIN}

def run():
    res = build() if MODE == 'build' else gain()
    errs = []
    try:
        t(M + 'recompile', {'material_or_function': {'refPath': MAT}})
    except Exception as ex:
        errs.append(str(ex)[:1500])
    t(A + 'save_assets', {'asset_paths': []})
    res['errors'] = errs
    return res
