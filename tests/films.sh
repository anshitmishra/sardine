# Linux: broken old-style videos and archives with them, with memory checkers.
#   films.sh build      then      films.sh <seconds> video.mp4...
cd "$(dirname "$0")/.." && mkdir -p tests/work
if [ "$1" = build ]; then
  g++ -O1 -g -mavx2 -mbmi2 -mpopcnt -ffp-contract=off -fsanitize=address,undefined -fno-sanitize=shift,signed-integer-overflow,alignment -fno-sanitize-recover=all -std=c++20 -w tests/films.cpp -o tests/work/films -lpthread 2>&1 | grep error | head -5 | cut -c1-250
  exit
fi
s=$1; shift
for k in 1 2 3; do ASAN_OPTIONS=detect_leaks=0:allocator_may_return_null=1 timeout $((s * 6 + 60)) ./tests/work/films $s $k "$@" 2>&1 | tail -22 | cut -c1-260; [ ${PIPESTATUS[0]} = 0 ] || echo "FAILED or too slow: run $k" & done; wait
