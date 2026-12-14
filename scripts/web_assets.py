"""Asset routes shared by the ESP32 build and the host simulator."""
import json


def load_stations(manifest):
    return json.loads(manifest.read_text(encoding='utf-8'))['stations']


def asset_routes(root, cover_directory, stations):
    routes = {
        '/': ('text/html; charset=utf-8', root / 'src/web/index.html'),
        '/panel.css': ('text/css; charset=utf-8', root / 'src/web/panel.css'),
        '/panel.js': ('text/javascript; charset=utf-8', root / 'src/web/panel.js'),
        '/roboto.ttf': ('font/ttf', root / 'assets/fonts/Roboto.ttf'),
        '/roboto-license.txt': ('text/plain; charset=utf-8', root / 'assets/fonts/OFL-Roboto.txt'),
    }
    cover_types = {'.png': 'image/png', '.jpg': 'image/jpeg'}
    for station in stations:
        cover = cover_directory / station['file']
        routes[f"/covers/{station['id']}"] = (cover_types[cover.suffix.lower()], cover)
    return routes
