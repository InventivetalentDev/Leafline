# Builds /Game/Leafline/Materials/M_Flies for the flies (N3, World/FlySystem.*): a duplicate of M_Exposure (unlit,
# translucent, vertex colour, soft ellipse from UV) drawn after depth of field, so the specks of a swarm 10 m away are
# not blurred away by the macro depth of field that focuses on the ant. Nothing else changes.
# It is the body of an unreal-mcp ProgrammaticToolset.execute_tool_script call (the main session pastes it; agents never
# write .uasset files). AFlySystem loads M_Flies by path at BeginPlay and falls back to M_Exposure when it is missing.
# Never delete and recreate an asset of the same name in one editor session (CLAUDE.md): if M_Flies exists, only the
# property step runs.
import json
SRC = '/Game/Leafline/Materials/M_Exposure'
DST = '/Game/Leafline/Materials/M_Flies'
MAT = DST + '.M_Flies'
M = 'editor_toolset.toolsets.material.MaterialTools.'
O = 'editor_toolset.toolsets.object.ObjectTools.'
A = 'editor_toolset.toolsets.asset.AssetTools.'

def t(name, args):
    return execute_tool(name, json.dumps(args))

def exists(path):
    try:
        r = t(A + 'exists', {'path': path})
        return bool(r.get('returnValue')) if isinstance(r, dict) else bool(r)
    except Exception:
        return False

if not exists(DST):
    # AssetTools.duplicate(path, new_path), as build_ant3_mcp.py and build_bark3_mcp.py use it.
    t(A + 'duplicate', {'path': SRC, 'new_path': DST})
# Translucency pass: after depth of field (the material's "Translucency Pass" setting in the Details panel).
t(O + 'set_properties', {'instance': {'refPath': MAT}, 'values': json.dumps({'TranslucencyPass': 'MTP_AfterDOF'})})
t(M + 'recompile', {'material_or_function': {'refPath': MAT}})
t(A + 'save_assets', {'asset_paths': []})
got = t(O + 'get_properties', {'instance': {'refPath': MAT}, 'properties': ['TranslucencyPass', 'BlendMode', 'MaterialDomain']})
print('M_Flies:', got)
