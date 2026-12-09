"""Generate launchable names from pinned FBA archives and compiled driver sets."""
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
        titles = source.get('catalog_titles', {})
        driver_ids = source.get('driver_ids', titles)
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
                    if driver_ids and name not in driver_ids:
                        continue
                    title_line = body.strip().splitlines()[1]
                    title = ast.literal_eval(re.search(r'"(?:\\.|[^"\\])*"', title_line)[0]).split('\0')[0]
                    if not re.fullmatch(r'[a-zA-Z0-9_\-]+', name) or name in seen:
                        continue
                    seen.add(name)
                    games.append(dict(id=name, core=core, title=titles.get(name, title)))
        if driver_ids and seen != set(driver_ids):
            raise RuntimeError('FBA archive is missing drivers: ' + ', '.join(sorted(set(driver_ids) - seen)))
    cores=('cps1','cps2','cps3','neogeo','sega','atari')
    if not all(any(g['core'] == core for g in games) for core in cores):
        raise RuntimeError('A core has no launchable catalogue entries')
    games.sort(key=lambda game: (game['core'], game['id']))
    output = ROOT / 'meta-magicbox/recipes-openpli/enigma2/files/magicbox/games.json'
    output.write_text(json.dumps(dict(version=1, games=games), ensure_ascii=False, separators=(',', ':')) + '\n')
    print(json.dumps(dict(games=len(games), by_core={core:sum(g['core']==core for g in games) for core in cores})))

if __name__ == '__main__':
    main()
