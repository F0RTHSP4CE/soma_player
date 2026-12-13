#!/usr/bin/env python3
"""Snapshot SomaFM's official catalog, MP3 playlists, and original station covers."""
import concurrent.futures
import datetime
import hashlib
import json
from pathlib import Path
import re
import time
import urllib.request
import urllib.error
from urllib.parse import urlsplit
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / 'assets/stations'


def fetch(url):
    for attempt in range(3):
        try:
            request = urllib.request.Request(url, headers={'User-Agent': 'SomaPlayer/0.3'})
            with urllib.request.urlopen(request, timeout=25) as response:
                return response.read()
        except Exception:
            if attempt == 2:
                raise
            time.sleep(1)


def main():
    DEST.mkdir(exist_ok=True)
    previous = {}
    if (DEST / 'manifest.json').exists():
        previous = {item['id']: item for item in json.loads((DEST / 'manifest.json').read_text())['stations']}
    source = 'https://somafm.com/channels.json'
    raw = fetch(source)
    catalog = json.loads(raw)['channels']
    if len(catalog) != 51 or len({item['id'] for item in catalog}) != 51:
        raise ValueError('Expected 51 unique stations; review catalog changes before regenerating')
    # Preserve the original presets/default; append the remaining official order.
    original = ['groovesalad', 'dronezone', 'secretagent', 'deepspaceone']
    by_id = {item['id']: item for item in catalog}
    catalog = [by_id[key] for key in original] + [item for item in catalog if item['id'] not in original]

    def download(channel):
        station = channel['id']
        if not re.fullmatch('[a-z0-9]+', station):
            raise ValueError(f'Unexpected station ID: {station}')
        playlists = [p for p in channel['playlists'] if p['format'] == 'mp3']
        playlists.sort(key=lambda p: {'highest': 0, 'high': 1, 'low': 2}.get(p['quality'], 3))
        if not playlists:
            raise ValueError(f'No MP3 playlist: {station}')
        # Standard station playlists retain the existing 128 kbps playback path.
        # Fall back to the catalog's advertised MP3 quality if not published.
        playlist_url = f'https://somafm.com/{station}.pls'
        try:
            playlist = fetch(playlist_url)
        except urllib.error.HTTPError as error:
            if error.code != 404:
                raise
            playlist_url = playlists[0]['url']
            playlist = fetch(playlist_url)
        streams = re.findall(r'^File\d+=(https?://[^\s]+)', playlist.decode(), re.M | re.I)
        if not streams:
            raise ValueError(f'Empty MP3 playlist: {station}')
        urls = []
        for stream in streams:
            parts = urlsplit(stream)
            if not parts.hostname.endswith('.somafm.com') or not parts.path.endswith('-mp3'):
                raise ValueError(f'Unexpected MP3 stream: {stream}')
            # Raw HTTP source deliberately requests unchunked, metadata-free MP3.
            stream = 'http://' + parts.netloc + parts.path
            if stream not in urls:
                urls.append(stream)
        image_url = channel.get('largeimage') or channel['image']
        filename = station + Path(urlsplit(image_url).path).suffix.lower()
        old = previous.get(station, {})
        cached = (DEST / filename).read_bytes() if (DEST / filename).exists() else None
        if cached is not None and old.get('source') == image_url and hashlib.sha256(cached).hexdigest() == old.get('sha256'):
            picture = cached
        else:
            picture = fetch(image_url)
        (DEST / filename).write_bytes(picture)
        (DEST / (station + '.pls')).write_bytes(playlist)
        print(f'{station}: cover {len(picture)} bytes, {len(urls)} MP3 relays', flush=True)
        return {'id': station, 'name': channel['title'], 'description': channel['description'].strip(), 'file': filename,
                'source': image_url, 'sha256': hashlib.sha256(picture).hexdigest(),
                'playlist_source': playlist_url, 'streams': urls}

    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        stations = list(pool.map(download, catalog))
    (DEST / 'channels.json').write_bytes(raw)
    manifest = {'downloaded_on': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
                'catalog_source': source, 'role': 'station_cover', 'runtime_fetch': False,
                'stations': stations}
    (DEST / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(f'Saved {len(stations)} stations and covers.')


if __name__ == '__main__':
    main()
