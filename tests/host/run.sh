#!/bin/sh
# Host tests: plain, address+undefined sanitizer, thread sanitizer. All at the same time, about 10 s.
cd "$(dirname "$0")/../.."
O=$(mktemp -d)
F="-std=c++17 -Wall -Wextra -Iplugins/MasterTap/src -Itests/host -Ideps/mpc-plugin-sdk/framework -Wno-unused-function"
one() { c++ $F $3 tests/host/test_$1.cpp -o $O/$1$2 > $O/$1$2.log 2>&1 && $O/$1$2 >> $O/$1$2.log 2>&1 || touch $O/failed; }
for T in link plugin helper; do
  one $T 1 "-O2" & one $T 2 "-O1 -g -fsanitize=address,undefined" & one $T 3 "-O1 -g -fsanitize=thread" &
done
wait
cat $O/*.log
[ -e $O/failed ] && R=1 || R=0
rm -rf "$O"
[ $R = 0 ] && echo "all passed" || echo "FAILED"
exit $R
