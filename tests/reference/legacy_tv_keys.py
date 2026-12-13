"""Frozen legacy TV-key behavior for native migration tests; never installed."""
import hashlib
import json

def tv_key(channel):
    reference = str(channel.get('reference') or '').lower()
    if reference:
        return 'tv:' + reference
    identity = [channel.get(k,'') for k in ('name','frequency','polarization','symbol_rate','satellite')]
    return 'tv:pending:' + hashlib.sha256(json.dumps(identity,ensure_ascii=False).encode()).hexdigest()
