#!/bin/bash
# tune.sh RUNS [1 = the riskier route]: whole voyages with every bot, on the current rules
cd "$(dirname "$0")/.." && mkdir -p build-pc
cc -std=c11 -O2 -Wall -Wextra -Werror -Icore core/*.c test/bots.c -o build-pc/bots || exit 1
seq 0 2 | xargs -P3 -I{} sh -c "timeout 55 build-pc/bots ${1:-100} {} ${2:-0} > build-pc/r{}.txt"; cat build-pc/r[0-2].txt
