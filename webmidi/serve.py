#!/usr/bin/env python3
"""Loopback-only controller server with append-only display research captures."""
import argparse
import json
from datetime import datetime, timezone
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Lock
from uuid import UUID, uuid4

ROOT = Path(__file__).resolve().parent
LOG = ROOT.parent / 'docs' / 'display-captures.jsonl'
API = '/api/display-captures'
TEST_API = '/api/display-feedback-tests'
TEST_LOG = ROOT.parent / 'docs' / 'display-feedback-tests.jsonl'
LOCK = Lock()


def validate(payload):
    if not isinstance(payload, dict):
        raise ValueError('Expected an observation object')
    note = payload.get('note')
    source = payload.get('source')
    frames = payload.get('frames')
    if not isinstance(note, str) or not note.strip() or len(note) > 8000:
        raise ValueError('Enter an observation (up to 8000 characters)')
    if not isinstance(source, str) or not source or len(source) > 256:
        raise ValueError('Missing MIDI source')
    if not isinstance(frames, list) or not 1 <= len(frames) <= 200:
        raise ValueError('Expected 1–200 display frames')
    clean = []
    for frame in frames:
        if not isinstance(frame, dict):
            raise ValueError('Invalid frame')
        timestamp = frame.get('receivedAt')
        if not isinstance(timestamp, str) or len(timestamp) > 40:
            raise ValueError('Invalid timestamp')
        datetime.fromisoformat(timestamp.replace('Z', '+00:00'))
        raw = frame.get('hex')
        if not isinstance(raw, str) or len(raw) > 3072:
            raise ValueError('Invalid hex')
        data = bytes.fromhex(raw)
        if not data.startswith(bytes.fromhex('F0 7D 4D 4B 53')) or data[-1] != 0xF7:
            raise ValueError('Not a display SysEx frame')
        valid = (len(data) == 52 and data[5] == 1 and data[6] < 16 and data[7] == 1
                 and all(v < 128 for v in data[1:-1]) and all(v < 64 for v in data[40:50]) and data[50] < 16)
        item = {'receivedAt': timestamp, 'hex': data.hex(' ').upper(), 'valid': valid}
        if valid:
            item.update(channel=data[6]+1, characters=list(data[8:40]),
                        text=''.join(str(c) if c <= 9 else chr(c) if 32 <= c <= 126 else '·' for c in data[8:40]),
                        attributes=[(data[40+i//3] >> (2*(i%3))) & 3 for i in range(32)])
        clean.append(item)
    return {'id': uuid4().hex[:12], 'savedAt': datetime.now(timezone.utc).isoformat(),
            'source': source, 'note': note.strip(), 'frames': clean}


def validate_test(payload):
    """A bounded, versioned client test record; preserve raw TX/RX evidence."""
    if not isinstance(payload, dict) or payload.get('version') != 1:
        raise ValueError('Expected version 1 feedback test')
    if not isinstance(payload.get('id'), str) or str(UUID(payload['id'])) != payload['id']:
        raise ValueError('Invalid test ID')
    for key in ('startedAt', 'finishedAt'):
        if not isinstance(payload.get(key), str):
            raise ValueError('Missing timestamp')
        datetime.fromisoformat(payload[key].replace('Z', '+00:00'))
    if payload.get('channel') not in range(1, 17) or payload.get('tone') not in (1, 2):
        raise ValueError('Invalid MIDI channel or Tone')
    if payload.get('mode') not in ('basic', 'sweep', 'recall'):
        raise ValueError('Invalid test mode')
    for key, limit in (('note', 4000), ('input', 256), ('output', 256)):
        if not isinstance(payload.get(key), str) or len(payload[key]) > limit:
            raise ValueError(f'Invalid {key}')
    stages, frames = payload.get('stages'), payload.get('frames')
    if not isinstance(stages, list) or len(stages) > 8 or not isinstance(frames, list) or len(frames) > 2000:
        raise ValueError('Invalid stage or frame count')
    for stage in stages:
        if not isinstance(stage, dict) or stage.get('interval') not in (2500, 1200, 500, 250, 125, 100, 50, 25, 12):
            raise ValueError('Invalid test stage')
        if not isinstance(stage.get('edits'), list) or len(stage['edits']) > 10:
            raise ValueError('Invalid edit count')
    if not all(isinstance(frame, dict) and isinstance(frame.get('hex'), str) for frame in frames):
        raise ValueError('Invalid frame')
    result = dict(payload)
    result.pop('saved', None)
    result['savedAt'] = datetime.now(timezone.utc).isoformat()
    return result


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(ROOT), **kwargs)

    def respond_json(self, status, obj):
        data = json.dumps(obj, ensure_ascii=False).encode('utf-8')
        self.send_response(status)
        self.send_header('Content-Type', 'application/json; charset=utf-8')
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def local_request(self):
        port = self.server.server_port
        hosts = {f'127.0.0.1:{port}', f'localhost:{port}'}
        return (self.headers.get('Host') in hosts and
                self.headers.get('Origin') in {None, *(f'http://{host}' for host in hosts)})

    def do_GET(self):
        if self.path == TEST_API:
            if not self.local_request():
                return self.respond_json(403, {'error': 'Local origin only'})
            return self.respond_json(200, {'ready': True, 'version': 1, 'recall': True})
        if self.path != API:
            return super().do_GET()
        if not self.local_request():
            return self.respond_json(403, {'error': 'Local origin only'})
        with LOCK:
            observations = [json.loads(line) for line in LOG.read_text(encoding='utf-8').splitlines() if line] if LOG.exists() else []
        self.respond_json(200, observations[-100:][::-1])

    def do_POST(self):
        if self.path not in (API, TEST_API):
            return self.respond_json(404, {'error': 'Unknown route'})
        if not self.local_request() or self.headers.get('Origin') is None:
            return self.respond_json(403, {'error': 'Local browser origin required'})
        try:
            size = int(self.headers.get('Content-Length', '0'))
            limit = 2000000 if self.path == TEST_API else 512000
            if not 0 < size <= limit or self.headers.get_content_type() != 'application/json':
                raise ValueError(f'Expected JSON no larger than {limit} bytes')
            payload = json.loads(self.rfile.read(size))
            if self.path == TEST_API:
                observation = validate_test(payload)
                with LOCK:
                    # On a network failure after writing, retry the same UUID
                    # without duplicating the run or losing the original result.
                    existing = next((item for item in (json.loads(line) for line in TEST_LOG.read_text(encoding='utf-8').splitlines() if line) if item['id'] == observation['id']), None) if TEST_LOG.exists() else None
                    if existing is not None:
                        observation = existing
                    else:
                        with TEST_LOG.open('a', encoding='utf-8') as file:
                            file.write(json.dumps(observation, ensure_ascii=False, allow_nan=False) + '\n')
            else:
                observation = validate(payload)
                with LOCK, LOG.open('a', encoding='utf-8') as file:
                    file.write(json.dumps(observation, ensure_ascii=False) + '\n')
        except (ValueError, TypeError, OverflowError) as exc:
            return self.respond_json(400, {'error': str(exc)})
        except OSError:
            return self.respond_json(500, {'error': 'Could not write the research capture file'})
        self.respond_json(201, observation)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8765)
    args = parser.parse_args()
    with ThreadingHTTPServer(('127.0.0.1', args.port), Handler) as server:
        print(f'Controller: http://127.0.0.1:{args.port}/?theme=charcoal\nCapture notebook: http://127.0.0.1:{args.port}/capture/', flush=True)
        server.serve_forever()
