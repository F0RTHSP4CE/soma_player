"""Embed the panel, bundled Roboto, and the station catalog's covers in ESP32 flash."""
import json
from pathlib import Path
import sys

Import('env')

root = Path(env.subst('$PROJECT_DIR'))
sys.path.insert(0, str(root / 'scripts'))
from web_assets import asset_routes, load_stations

manifest = root / 'assets/stations/manifest.json'
assets = asset_routes(root, manifest.parent, load_stations(manifest))


def build_assets(target, source, env):
    # One C++ WebAsset per entry, with a null record at the end.
    table = ['.section .rodata.soma_web_assets,"a",@progbits', '.balign 4',
             '.global soma_web_assets', 'soma_web_assets:']
    data = []
    for index, (url, (kind, file)) in enumerate(assets.items()):
        label = f'.Lweb{index}'
        table.append(f'.long {label}_url, {label}_type, {label}_data, {label}_end - {label}_data')
        data.extend([
            f'{label}_url: .asciz {json.dumps(url)}',
            f'{label}_type: .asciz {json.dumps(kind)}',
            f'{label}_data: .incbin {json.dumps(str(file), ensure_ascii=False)}',
            f'{label}_end:',
        ])
    Path(str(target[0])).write_text('\n'.join(table + ['.long 0, 0, 0, 0'] + data) + '\n')


assembly = env.Command('$BUILD_DIR/web_assets.S',
                       [str(root / 'scripts' / name) for name in ('embed_web_assets.py', 'web_assets.py')] +
                       [str(manifest)],
                       env.VerboseAction(build_assets, 'Embedding SomaPlayer web assets'))
asset_object = env.Object(assembly)
# An asset can change while its .incbin directive stays identical.
env.Depends(asset_object, [str(file) for _, file in assets.values()])
env.Append(PIOBUILDFILES=asset_object)
