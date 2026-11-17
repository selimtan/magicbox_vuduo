"""Generate launchable game names from the three pinned FBA source archives."""
import ast
import hashlib
import json
from pathlib import Path
import re
import tarfile

ROOT = Path(__file__).resolve().parents[2]

def main():
    games = []
    for source in json.loads((ROOT / 'games/upstream.json').read_text()):
        core = source['name'].removeprefix('fbalpha2012_')
        archive = ROOT / '.local/games-sources' / (source['name'] + '.tar.gz')
        if hashlib.sha256(archive.read_bytes()).hexdigest() != source['archive_sha256']:
            raise RuntimeError('FBA source archive differs: ' + core)
        seen = set()
        with tarfile.open(archive) as bundle:
            for member in bundle.getmembers():
                if not member.isfile() or not member.name.endswith(('.cpp', '.c')):
                    continue
                text = bundle.extractfile(member).read().decode('utf-8', 'replace')
                # Driver declarations contain plain strings and flag expressions.
                for body in re.findall(r'^struct BurnDriver\w*\s+\w+\s*=\s*\{(.*?)^\};', text, re.M | re.S):
                    if 'BDF_GAME_WORKING' not in body or any(flag in body for flag in ('BDF_BOARDROM', 'BDF_SYSTEM_ONLY')):
                        continue
                    strings = re.findall(r'"(?:\\.|[^"\\])*"', body)
                    if len(strings) < 3:
                        continue
                    # Five comma-separated fields precede the English title.
                    name = ast.literal_eval(strings[0]).split('\0')[0]
                    title_line = body.strip().splitlines()[1]
                    title = ast.literal_eval(re.search(r'"(?:\\.|[^"\\])*"', title_line)[0]).split('\0')[0]
                    if not re.fullmatch(r'[a-zA-Z0-9_\-]+', name) or name in seen:
                        continue
                    seen.add(name)
                    games.append(dict(id=name, core=core, title=title))
    if not all(any(g['core'] == core for g in games) for core in ('cps1', 'cps2', 'neogeo')):
        raise RuntimeError('A core has no launchable catalogue entries')
    games.sort(key=lambda game: (game['core'], game['id']))
    output = ROOT / 'meta-magicbox/recipes-openpli/enigma2/files/magicbox/games.json'
    output.write_text(json.dumps(dict(version=1, games=games), ensure_ascii=False, separators=(',', ':')) + '\n')
    print(json.dumps(dict(games=len(games), by_core={core:sum(g['core']==core for g in games) for core in ('cps1','cps2','neogeo')})))

if __name__ == '__main__':
    main()
