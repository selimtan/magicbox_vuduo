#!/bin/bash
set -eu
# Only the identified task invocation with the accidentally expanded layer paths.
if test -r /proc/3200/cmdline && tr '\0' ' ' </proc/3200/cmdline | grep -q 'magicbox-builder.*mnt/h/vuduo/meta-local'; then
    python3 - <<'PY'
import os, signal
root = 3200
parents = {}
for entry in os.listdir('/proc'):
    if entry.isdigit():
        try:
            stat = open('/proc/'+entry+'/stat').read().rsplit(')',1)[1].split()
            parents[int(entry)] = int(stat[1])
        except (OSError, ValueError): pass
targets = {root}
while True:
    added = {pid for pid, parent in parents.items() if parent in targets} - targets
    if not added: break
    targets |= added
for pid in sorted(targets, reverse=True):
    try: os.kill(pid, signal.SIGTERM)
    except ProcessLookupError: pass
PY
fi
