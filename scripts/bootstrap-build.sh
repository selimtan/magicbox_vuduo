#!/bin/bash
set -euo pipefail
export GIT_TERMINAL_PROMPT=0 GIT_ASKPASS=/bin/false
cd /home/magicbox-builder/openpli-oe-core
layers=""
for layer in meta-local meta-openembedded/meta-oe meta-openembedded/meta-filesystems meta-openembedded/meta-multimedia meta-openembedded/meta-networking meta-openembedded/meta-python meta-openembedded/meta-webserver openembedded-core/meta meta-openpli meta-vuplus; do
    test -d "$PWD/$layer" || { echo "Missing layer: $layer"; exit 1; }
    layers+=" $PWD/$layer"
done
BBLAYERS="$layers" BB_NUMBER_THREADS=2 PARALLEL_MAKE="-j 2" make init
source /home/magicbox-builder/buildtools/environment-setup-x86_64-pokysdk-linux
source build/env.source
cd build
export MACHINE=vuduo
bitbake -p
