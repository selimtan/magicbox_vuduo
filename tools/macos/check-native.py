"""Run Linux host checks on the actual native sources, never target firmware."""
from datetime import datetime, timezone
import hashlib,json,subprocess,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
CONTAINER='magicbox-vuduo-native-check'
BASE='/tmp/magicbox-native-check'
def run(arguments):
    result=subprocess.run(arguments,cwd=ROOT,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    if result.returncode:
        print(result.stdout[-12000:]);raise RuntimeError('Native host check failed: '+str(arguments[:4]))
    return result.stdout

def source_rows():
    sources=[p for p in (ROOT/'enigma2').rglob('*') if p.is_file() and p.name!='.DS_Store' and p.suffix not in ('.pyc','.pyo')]
    sources += [p for p in (ROOT/'games').rglob('*') if p.is_file() and (p.suffix in ('.cpp','.h','.c','.json','.patch','.tsv','.gcda') or p.name=='Makefile')]
    sources += [ROOT/name for name in ('scripts/native-runtime-tests.cpp','scripts/native-backup-tests.cpp','scripts/native-resume-tests.cpp','scripts/native-model-tests.cpp','scripts/native-indexed-tests.cpp','scripts/native-game-fifo-tests.cpp','scripts/native-present-sequence-tests.cpp','scripts/native-scanlines-tests.cpp','scripts/native-gamepad-tests.cpp','scripts/native-quickstart-tests.cpp','scripts/native-ymclock-tests.cpp','scripts/test-native-model.py','tests/reference/legacy_tv_keys.py','tools/macos/check-native.py')]
    return [dict(path=p.relative_to(ROOT).as_posix(),sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in sorted(sources)]

def main():
    started=time.monotonic()
    files=source_rows()
    run(['docker','exec',CONTAINER,'bash','-lc',f'mkdir -p {BASE}; cp -a /src/enigma2 {BASE}/; cp -a /src/scripts {BASE}/'])
    run(['docker','cp',str(ROOT/'meta-magicbox'),CONTAINER+':'+BASE+'/'])
    run(['docker','cp',str(ROOT/'games'),CONTAINER+':'+BASE+'/'])
    run(['docker','cp',str(ROOT/'tests'),CONTAINER+':'+BASE+'/'])
    command=r'''
set -euo pipefail
cd /tmp/magicbox-native-check
includes=(-Ienigma2 -Ienigma2/lib -Ienigma2/include -I/tmp/libdvbsi/include)
read -r -a python_flags <<<"$(python3-config --includes)"
read -r -a flags <<<"$(pkg-config --cflags sigc++-3.0 freetype2 fribidi glib-2.0 libpng json-c libcurl libxml-2.0)"
sources=(enigma2/lib/gdi/grc.cpp enigma2/lib/gdi/gfbdc.cpp enigma2/main/enigma.cpp enigma2/lib/base/ebase.cpp enigma2/lib/base/estring.cpp enigma2/lib/python/python.cpp enigma2/lib/dvb/dvb.cpp enigma2/lib/dvb/db.cpp enigma2/lib/dvb_ci/dvbci.cpp enigma2/lib/mmi/mmi_ui.cpp enigma2/lib/dvb/magicboxtkgs.cpp enigma2/lib/gui/emagicbox.cpp enigma2/lib/gui/emagicboxgame.cpp enigma2/lib/gui/emagicboxgamepad.cpp enigma2/lib/driver/rcinput.cpp enigma2/lib/gui/emagicboxframe.cpp enigma2/lib/gui/emagicboxpanel.cpp enigma2/lib/gui/emagicboximages.cpp enigma2/lib/magicbox/*.cpp)
g++ -std=gnu++17 -fno-rtti -fexceptions -fsyntax-only -Wall -Wextra -Werror -Wformat=2 -Wno-unused-parameter -Wno-deprecated-declarations -Wno-ignored-qualifiers -DBOXTYPE='"vuduo"' "${includes[@]}" "${python_flags[@]}" "${flags[@]}" -include Python.h "${sources[@]}"
g++ -std=gnu++17 -Wall -Wextra -Werror -fsyntax-only -Igames -Ienigma2/lib/magicbox games/frontend.cpp
g++ -std=gnu++17 -Wall -Wextra -Werror -Wno-deprecated-declarations -fsyntax-only -Igames/computers -Igames -Ienigma2/lib/magicbox games/computers/frontend.cpp
g++ -std=gnu++17 -Wall -Wextra -Werror -Wno-deprecated-declarations -DMAGICBOX_STATIC_AMIGA -fsyntax-only -Igames/computers -Igames -Ienigma2/lib/magicbox games/computers/frontend.cpp
g++ -std=gnu++17 -Wall -Wextra -Werror -DMAGICBOX_SNES -fsyntax-only -Igames/computers -Igames -Ienigma2/lib/magicbox games/computers/frontend.cpp
for core in cps1 cps2 neogeo sega atari; do
 g++ -std=gnu++17 -Wall -Wextra -Werror -fsyntax-only -Igames -Ienigma2/lib/magicbox games/cores/$core-frontend.cpp
done
g++ -std=gnu++17 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Igames -Ienigma2/lib/magicbox scripts/native-indexed-tests.cpp -o /tmp/native-indexed-tests
/tmp/native-indexed-tests
g++ -std=gnu++17 -Wall -Wextra -Werror -O1 -g -pthread -fsanitize=address,undefined -Igames scripts/native-game-fifo-tests.cpp -o /tmp/native-game-fifo-tests
ASAN_OPTIONS=detect_leaks=0 /tmp/native-game-fifo-tests
g++ -std=gnu++17 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -Igames/presenter scripts/native-present-sequence-tests.cpp -o /tmp/native-present-sequence-tests
ASAN_OPTIONS=detect_leaks=0 /tmp/native-present-sequence-tests
g++ -std=gnu++17 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -Igames/presenter scripts/native-scanlines-tests.cpp $(pkg-config --cflags --libs libpng) -o /tmp/native-scanlines-tests
ASAN_OPTIONS=detect_leaks=0 /tmp/native-scanlines-tests enigma2/data/Scanlines75Dx4_j4.png
g++ -std=gnu++17 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -Ienigma2/lib/magicbox scripts/native-gamepad-tests.cpp -o /tmp/native-gamepad-tests
ASAN_OPTIONS=detect_leaks=0 /tmp/native-gamepad-tests
g++ -std=gnu++17 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -Igames/computers -Igames scripts/native-quickstart-tests.cpp -lcrypto -lz -o /tmp/native-quickstart-tests
ASAN_OPTIONS=detect_leaks=0 /tmp/native-quickstart-tests
g++ -std=gnu++17 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined -Igames/sega scripts/native-ymclock-tests.cpp -o /tmp/native-ymclock-tests
ASAN_OPTIONS=detect_leaks=0 /tmp/native-ymclock-tests
echo 'PASS native application, core entry, widgets, game runtime and DVB integration with real Linux headers'
g++ -std=c++17 -Wall -Wextra -Werror -pthread -Ienigma2 enigma2/lib/base/nconfig.cpp enigma2/lib/magicbox/config.cpp enigma2/lib/magicbox/frontpanel.cpp enigma2/lib/magicbox/playback.cpp scripts/native-runtime-tests.cpp $(pkg-config --cflags --libs glib-2.0) -o /tmp/native-runtime-tests
/tmp/native-runtime-tests
for test in backup resume;do
 g++ -std=c++17 -Wall -Wextra -Werror -pthread -Ienigma2 enigma2/lib/magicbox/config.cpp enigma2/lib/magicbox/$test.cpp scripts/native-$test-tests.cpp $(pkg-config --cflags --libs json-c libcrypto) -o /tmp/native-$test-tests
 /tmp/native-$test-tests
done
python3 scripts/test-native-model.py
'''
    output=run(['docker','exec',CONTAINER,'bash','-lc',command])
    print(output)
    if source_rows()!=files:raise RuntimeError('Sources changed during the host checks; rerun the checks before freezing inputs')
    record=dict(passed=True,scope='Real native C++ unit tests and Linux header compilation; not a MIPS build or receiver playback test',verified_at=datetime.now(timezone.utc).isoformat(),elapsed_seconds=time.monotonic()-started,files=files,output=output,checks=['application-core-header-integration','settings-playback-approval','encrypted-backup','media-resume','real-model-fixture'])
    directory=ROOT/'private/macos-nostalji';directory.mkdir(parents=True,exist_ok=True)
    (directory/'cpp-host-tests.json').write_text(json.dumps(record,indent=2)+'\n')
    print(json.dumps({key:value for key,value in record.items() if key not in ('files','output')}))
if __name__=='__main__':main()
