#!/usr/bin/env python3
"""Check every compiled station's relay response and decode a short MP3 sample.

Requires ffmpeg on the host. Audio samples are held in memory, not saved.
"""
import concurrent.futures
import datetime
import json
from pathlib import Path
import shutil
import subprocess
import urllib.request
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[1]


def main():
    ffmpeg = shutil.which('ffmpeg')
    if not ffmpeg:
        raise RuntimeError('ffmpeg is required for the MP3 decode check')
    stations = json.loads((ROOT / 'assets/stations/manifest.json').read_text())['stations']

    def verify(station):
        failures = []
        for url in station['streams'][:4]:
            try:
                request = urllib.request.Request(url, headers={'User-Agent': 'SomaPlayer/0.3', 'Icy-MetaData': '0'})
                with urllib.request.urlopen(request, timeout=8) as response:
                    content_type = response.headers.get('Content-Type', '')
                    if response.status != 200 or not content_type.startswith('audio/mpeg'):
                        raise ValueError(f'HTTP {response.status}, {content_type}')
                    if int(response.headers.get('icy-metaint', '0')):
                        raise ValueError('Unexpected ICY metadata framing')
                    sample = response.read(8192)
                process = subprocess.run([ffmpeg, '-v', 'error', '-f', 'mp3', '-i', 'pipe:0',
                                          '-frames:a', '3', '-f', 's16le', '-acodec', 'pcm_s16le', 'pipe:1'],
                                         input=sample, capture_output=True, timeout=10)
                if process.returncode or len(process.stdout) < 1152:
                    raise ValueError(f'MP3 decode failed: {process.stderr.decode(errors="replace")[:160]}')
                print(f'{station["id"]}: HTTP 200, MP3 decoded', flush=True)
                return {'id': station['id'], 'status': 'passed', 'url': url,
                        'sample_bytes': len(sample), 'decoded_pcm_bytes': len(process.stdout),
                        'relay_failures': failures}
            except Exception as error:
                failures.append({'url': url, 'error': str(error)})
        print(f'{station["id"]}: unavailable on all published relays', flush=True)
        return {'id': station['id'], 'status': 'failed', 'relay_failures': failures}

    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        results = list(pool.map(verify, stations))
    record = {'captured_at': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
              'scope': 'Host HTTP stream response and three decoded MP3 frames; not ESP32 listening verification',
              'passed': sum(result['status'] == 'passed' for result in results),
              'total': len(results), 'stations': results}
    Path('/tmp/somaplayer-station-stream-checks.json').write_text(json.dumps(record, indent=2) + '\n')
    print(f'Passed {record["passed"]}/{record["total"]} station stream checks.', flush=True)
    if record['passed'] != record['total']:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
