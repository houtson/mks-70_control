#!/bin/bash
# Run in a normal macOS Terminal window, rather than a chat-managed session.
cd -- "$(dirname -- "$0")" || exit 1
if /usr/bin/curl -fsS --max-time 2 http://127.0.0.1:8765/api/display-captures >/dev/null 2>&1; then
    echo 'MKS-70 controller and capture server already running.'
    echo 'http://127.0.0.1:8765/capture/'
    exit 0
fi
printf '\nKeep this Terminal window open while using the controller. Press Ctrl-C to stop.\n\n'
exec python3 webmidi/serve.py
