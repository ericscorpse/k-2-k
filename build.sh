#!/bin/sh
# Builds the app folder dist/k-2-k and a desk simulator, on Linux. Needs g++, and Python 3 with numpy, scipy, Pillow and
# ziglang (pip install ziglang), and the Roboto (variable) and DejaVu Sans Mono fonts. DRM: the folder that holds drm/drm.h.
set -e
cd "$(dirname "$0")"; mkdir -p build dist/k-2-k/Factory dist/k-2-k/LICENSES
SRC="mpc/k2_app.cpp src/m68k/m68k_decode.cpp src/m68k/m68k_cpu.cpp src/m68k/m68k_ea.cpp src/m68k/m68k_ops_data.cpp src/m68k/m68k_alu.cpp src/m68k/m68k_ops_arith.cpp src/m68k/m68k_ops_logic.cpp src/m68k/m68k_ops_flow.cpp src/m68k/m68k_dis.cpp src/hobbes/*.cpp src/calvin/*.cpp src/fx/*.cpp src/k2/*.cpp src/app/image.cpp src/app/rom_id.cpp"
F="-O3 -std=c++17 -ffp-contract=off -fno-math-errno -Isrc -w"
O=dist/k-2-k
(cd factory && python3 build.py ../build/bank)                      # the programs and every waveform, made from nothing
cp build/bank_sounds $O/Factory/sounds.bin; cp build/bank_pcm $O/Factory/waves.bin; cp mpc/lcd_font.bin $O/Factory/font.bin
(cd mpc && python3 panel.py background.png ../$O/Factory/skin.bin panel_map.h && python3 fonts.py ../$O/Factory/fonts.bin)
g++ $F -DSIM -o build/k-2-k-sim $SRC -lpthread
python3 -m ziglang c++ -target aarch64-linux-gnu.2.31 -mcpu=generic+v8_2a $F -Wno-everything -s -idirafter "${DRM:-/usr/include}" -o $O/k-2-k $SRC -ldl -lpthread
python3 -m ziglang c++ -target aarch64-linux-gnu.2.31 -mcpu=generic+v8_2a $F -Wno-everything -DSIM -o build/k-2-k-sim-arm $SRC -lpthread
cp -r launcher/* $O/; chmod +x $O/launch.sh; cp LICENSE NOTICE.md $O/; cp LICENSES/* $O/LICENSES/
