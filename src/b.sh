#!/bin/bash
set -e

# setup bpftrace
mountpoint -q /sys/kernel/tracing || mount -t tracefs tracefs /sys/kernel/tracing

bash setup_lab.sh   # ini akan setup MOUNT_DIR ke /mnt/lab

# Cleanup setelah exit atau error
trace=""
trap '[ -n "$trace" ] && kill -INT $trace 2>/dev/null && wait $trace; bash teardown_lab.sh' EXIT

disk=$(findmnt -no SOURCE /mnt/lab) # sesuai dengan setup_lab.sh

dev=$(lsblk -dno MAJ:MIN "$disk" | tr -d ' ')

for i in 1 2 3 4 5; do
    for mode in seqwrite randwrite; do
        echo "== run $i: $mode"

        sync    # flush iterasi sebelumnya

        bpftrace trace_merge.bt ${dev%:*} ${dev#*:} > trace.txt &
        trace=$!
        sleep 5

        ./bin/workload --dir /mnt/lab --size 40 --bs 4 --ops 10000 \
            --mode $mode --fsync --dev $(basename "$disk")

        sleep 2
        kill -INT $trace
        wait $trace
        trace=""

        cat trace.txt

        line=$(awk -v m=$mode '/^@bio_count:/ {b=$2}
                              /^@rq_count:/  {r=$2}
                              END {print m, b+0, r+0}' trace.txt)

        results+="$line"$'\n'
 
        echo "$line" | awk '{
            if ($3) printf "Merge ratio: %.2f\n", $2/$3
            else    print  "Merge ratio: n/a (no requests traced)" }'
    done
done

rm -f trace.txt
 
echo
printf "%s" "$results" | awk '
    function add(k, x) {
        if (!(k in n)) min[k] = max[k] = x
        n[k]++; sum[k] += x
        if (x < min[k]) min[k] = x
        if (x > max[k]) max[k] = x
    }
    function show(k) {
        printf "%s: total %d, avg %.1f, min %d, max %d\n",
               k, sum[k], sum[k]/n[k], min[k], max[k]
    }
    $3 > 0 {
        add($1 " bio", $2)
        add($1 " request", $3)
        add($1 " ratio", $2/$3)
    }
    END {
        split("seqwrite randwrite", modes, " ")
        for (i = 1; i <= 2; i++) {
            m = modes[i]; k = m " ratio"
            if (!(k in n)) { print m ": no data"; continue }
            show(m " bio")
            show(m " request")

            printf "%s: avg %.2f, min %.2f, max %.2f (%d runs)\n",
                   k, sum[k]/n[k], min[k], max[k], n[k]
        }
    }'
