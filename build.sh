#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
tc=(aarch64-linux-gnu-gcc)
mkdir -p build dist results
for target in native dwarf; do
    cc=("${CC:-gcc}")
    if [[ $target == dwarf ]]; then cc=("${CC_ARM:-${tc[0]}}" -mcpu=cortex-a35); fi
    flags=(-std=gnu11 -O3 -Wall -Wextra -Werror -Isrc -ffp-contract=fast -fno-math-errno)
    dir=build/$target/Usva.lv2
    mkdir -p "$dir"
    cp COPYING DISCLAIMER.txt "$dir/"
    cp -R lv2/. "$dir"
    "${cc[@]}" "${flags[@]}" -fPIC -shared -fvisibility=hidden src/usva.c -Wl,--no-undefined -lm -o "$dir/usva.so"
    "${cc[@]}" "${flags[@]}" tests/host.c -ldl -lm -o "build/$target-host"
    tar --mode=u+rwX,go+rX,go-w --sort=name --mtime=@0 --owner=0 --group=0 -C "build/$target" -czf "dist/Deusva-$target.tar.gz" \
        Usva.lv2/{COPYING,DISCLAIMER.txt,manifest.ttl,default.ttl,modgui.ttl,usva.ttl,usva.so} \
        Usva.lv2/modgui/{icon.html,style.css,editor.js,screenshot.png,thumbnail.png}
done
python3 - <<'PY'
import zipfile
with zipfile.ZipFile('dist/Deusva-Dwarf.pyz','w') as archive:
    archive.write('DISCLAIMER.txt')
    archive.write('install.py','__main__.py')
    archive.write('dist/Deusva-dwarf.tar.gz','Deusva-dwarf.tar.gz')
PY
python3 dist/Deusva-Dwarf.pyz --check
