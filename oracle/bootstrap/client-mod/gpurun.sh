#!/usr/bin/env bash
# gpurun.sh NAME ORACLE_RUN [client keys]: one NVIDIA EGL client run under an overnight-compute gpu1 lease.
S=$(cd "$(dirname "$0")" && pwd)  # sources: oracle/bootstrap/client-mod in the repo
export S
HERE=${CLIENT_MOD_WORK:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/client-mod}  # work dir: tml copy, runs, logs
nvidia-smi --query-gpu=index,utilization.gpu,memory.used --format=csv,noheader
overnight-compute clear --agent luminite-client-mod >/dev/null 2>&1
BACKEND=nvegl EGL_DEVICE=${EGL_DEVICE:-1} exec overnight-compute run --agent luminite-client-mod --resource ${GPU_RES:-gpu1} --ttl ${TTL:-10m} --poll 10 -- $S/run.sh "$@"
