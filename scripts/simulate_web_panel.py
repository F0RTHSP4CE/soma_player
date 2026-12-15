#!/usr/bin/env python3
"""Run the SomaPlayer web panel locally with simulated playback state."""

import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
from threading import Lock
from time import monotonic

from web_assets import asset_routes, load_stations

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / 'assets/stations/manifest.json'
JSON_TYPE = 'application/json'


def integer_in_range(value, minimum, maximum):
    return type(value) is int and minimum <= value <= maximum


class PanelServer(ThreadingHTTPServer):
    def __init__(self, port):
        stations = load_stations(MANIFEST)
        self.stations = {station['id']: station for station in stations}
        self.catalog = [{key: station[key] for key in ('id', 'name', 'description')} for station in stations]
        self.assets = asset_routes(ROOT, MANIFEST.parent, stations)
        self.station = stations[0]['id']
        self.volume = 10
        self.eq = [0, 0, 0]
        self.buffer_until = 0
        self.state_lock = Lock()
        super().__init__(('127.0.0.1', port), PanelHandler)

    def state(self):
        station = self.stations[self.station]
        buffering = monotonic() < self.buffer_until
        return {
            'station': self.station,
            'name': station['name'],
            'description': station['description'],
            'volume': self.volume,
            'eq': self.eq.copy(),
            'status': 'buffering' if buffering else 'playing',
            'signal': 4,
            'metadata': 'loading' if buffering else 'fresh',
            'title': '' if buffering else 'Sample track',
            'artist': '' if buffering else 'SomaPlayer simulator',
        }

    def apply(self, command):
        if not isinstance(command, dict):
            raise ValueError('Invalid JSON.')
        if command.keys() == {'station'}:
            station = command['station']
            if not isinstance(station, str) or station not in self.stations:
                raise ValueError('Unknown station.')
            if station != self.station:
                self.station = station
                self.buffer_until = monotonic() + 0.6
        elif command.keys() == {'volume'}:
            if not integer_in_range(command['volume'], 0, 100):
                raise ValueError('Volume must be an integer from 0 to 100.')
            self.volume = command['volume']
        elif command.keys() == {'eq'}:
            eq = command['eq']
            if not isinstance(eq, list) or len(eq) != 3 or not all(integer_in_range(db, -12, 12) for db in eq):
                raise ValueError('EQ requires three integers from -12 to 12 dB.')
            self.eq = eq
        elif command.keys() == {'band', 'db'}:
            band, db = command['band'], command['db']
            if not integer_in_range(band, 0, 2) or not integer_in_range(db, -12, 12):
                raise ValueError('Invalid equalizer band or gain.')
            self.eq[band] = db
        else:
            raise ValueError('Invalid control request.')


class PanelHandler(BaseHTTPRequestHandler):
    timeout = 5

    def log_message(self, format, *args):
        # The panel polls every second.
        pass

    def send_body(self, status, content_type, body, cache='no-store'):
        self.send_response(status)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', cache)
        self.end_headers()
        self.wfile.write(body)

    def send_json(self, body, status=200):
        self.send_body(status, JSON_TYPE, json.dumps(body).encode('utf-8'))

    def do_GET(self):
        path = self.path.partition('?')[0]
        if path == '/api/state':
            with self.server.state_lock:
                state = self.server.state()
            self.send_json(state)
        elif path == '/api/stations':
            self.send_json(self.server.catalog)
        elif path in self.server.assets:
            content_type, file = self.server.assets[path]
            try:
                body = file.read_bytes()
            except FileNotFoundError:
                self.send_error(404)
                return
            self.send_body(200, content_type, body, cache='no-cache')
        else:
            self.send_error(404)

    def do_POST(self):
        if self.path.partition('?')[0] != '/api/state':
            self.send_error(404)
            return
        if self.headers.get('Content-Type') != JSON_TYPE:
            self.send_json({'error': 'Send application/json.'}, 415)
            return
        try:
            length = int(self.headers.get('Content-Length', '0'))
        except ValueError:
            length = 0
        if not 0 < length <= 128:
            self.send_json({'error': 'Invalid request length.'}, 400)
            return
        try:
            raw = self.rfile.read(length)
            if len(raw) != length:
                raise ValueError
            command = json.loads(raw.decode('utf-8'))
        except ValueError:
            self.send_json({'error': 'Invalid JSON.'}, 400)
            return
        try:
            with self.server.state_lock:
                self.server.apply(command)
                state = self.server.state()
        except ValueError as error:
            self.send_json({'error': str(error)}, 400)
            return
        self.send_json(state)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8080, help='local HTTP port (default: 8080)')
    args = parser.parse_args()
    if not 0 <= args.port <= 65535:
        parser.error('--port must be between 0 and 65535')
    try:
        with PanelServer(args.port) as server:
            print(f'SomaPlayer simulator at http://127.0.0.1:{server.server_port}/', flush=True)
            server.serve_forever()
    except KeyboardInterrupt:
        pass
    except OSError as error:
        parser.exit(1, f'Could not start simulator: {error}\n')


if __name__ == '__main__':
    main()
