#!/bin/bash
# Builds libquicksilver.so into an unpacked release. Usage: ./build.sh PATH/TO/quicksilver  (needs gcc)
set -e; Z=$(realpath "${1:?folder of the unpacked release}"); cd "$(dirname "$0")/src"
gcc -std=gnu11 -D_GNU_SOURCE -shared -fPIC -fvisibility=hidden -O1 -fno-strict-aliasing -w -Wl,-z,noexecstack -Wl,--no-undefined -o "$Z/libquicksilver.so" quicksilver.c -lpthread -ldl -lm
strip "$Z/libquicksilver.so"; echo "done: $Z/libquicksilver.so"
