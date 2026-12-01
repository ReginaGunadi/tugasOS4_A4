#!/bin/bash
set -e

[ -f source.bin ] || head -c 1G /dev/urandom > source.bin

for i in 1 2 3 4 5; do
    for name in cp uring_cp; do

        # flush dan clear cache iterasi sebelumnya
        sync; echo 3 > /proc/sys/vm/drop_caches
        rm -f out.bin

        if [ $name = cp ]; then
            cmd="cp --reflink=never source.bin out.bin && sync out.bin"
        else
            cmd="./bin/uring_cp source.bin out.bin > /dev/null"
        fi

        perf stat -x, -o perf.tmp -e duration_time,context-switches -- sh -c "$cmd"
        cmp source.bin out.bin

        line=$(awk -F, -v n=$name '/duration_time/    {t=$1/1e9}
                                   /context-switches/ {c=$1}
                                   END {print n, t, c}' perf.tmp)
        echo "run $i: $line"
        results+="$line"$'\n'
    done
done
rm -f out.bin perf.tmp source.bin

echo
printf "%s" "$results" | awk '
    {
        n = $1; t = $2; c = $3
        if (!(n in runs)) { tmin[n] = tmax[n] = t; cmin[n] = cmax[n] = c }
        runs[n]++; tsum[n] += t; csum[n] += c
        if (t < tmin[n]) tmin[n] = t
        if (t > tmax[n]) tmax[n] = t
        if (c < cmin[n]) cmin[n] = c
        if (c > cmax[n]) cmax[n] = c
    }
    END {
        for (n in runs) {
            printf "%s time (s): total %.3f, avg %.3f, min %.3f, max %.3f\n",
                   n, tsum[n], tsum[n]/runs[n], tmin[n], tmax[n]
            printf "%s switches: total %d, avg %.1f, min %d, max %d\n",
                   n, csum[n], csum[n]/runs[n], cmin[n], cmax[n]
        }
    }'
