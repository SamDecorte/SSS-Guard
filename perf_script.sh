median_time() {
    local cmd=$1 runs=${2:-10} s e
    for i in $(seq 1 "$runs"); do
        s=$EPOCHREALTIME
        $cmd >/dev/null
        e=$EPOCHREALTIME
        echo $(( ${e/./} - ${s/./} ))
    done | sort -n | awk '{a[NR]=$1}
        END {m = (NR%2) ? a[(NR+1)/2] : (a[NR/2] + a[NR/2+1]) / 2
             printf "%.6f\n", m / 1e6}'
}

echo "plain: $(median_time ./build/perf_plain) s"
echo "forward_edge: $(median_time ./build/perf_forward_edge) s"
echo "backward_edge: $(median_time ./build/perf_backward_edge) s"