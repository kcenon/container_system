#!/usr/bin/env bash
# Continuous soak driver for container_system (Tier A CI diagnostic & Tier B 24h Docker soak).
# Cycles memory_pool_tests, thread_safety_tests, msgpack_tests, and deserialization_limits_tests
# until SIGTERM/SIGINT.
set -euo pipefail
trap '' PIPE

BUILD_DIR="${1:-build-soak}"
TEST_DIR="${BUILD_DIR}/bin"

BINS=(
  "${TEST_DIR}/memory_pool_tests"
  "${TEST_DIR}/thread_safety_tests"
  "${TEST_DIR}/msgpack_tests"
  "${TEST_DIR}/deserialization_limits_tests"
)

for bin in "${BINS[@]}"; do
  if [[ ! -x "${bin}" ]]; then
    echo "Error: soak binary not found: ${bin}" >&2
    exit 2
  fi
done

STOP=0
CHILD_PID=""
handle_stop() {
  STOP=1
  if [[ -n "${CHILD_PID}" ]]; then
    kill -TERM "${CHILD_PID}" 2>/dev/null || true
  fi
}
trap handle_stop TERM INT

run_step() {
  "$@" > /dev/null &
  CHILD_PID=$!
  local rc=0
  wait "${CHILD_PID}" || rc=$?
  CHILD_PID=""
  if [[ "${STOP}" -ne 0 ]]; then
    return 0
  fi
  return "${rc}"
}

ITER=0
while [[ "${STOP}" -eq 0 ]]; do
  ITER=$((ITER + 1))
  for bin in "${BINS[@]}"; do
    run_step "${bin}"
    [[ "${STOP}" -ne 0 ]] && break
  done
  if (( ITER % 10 == 0 )); then
    echo "[soak] completed ${ITER} iterations"
  fi
done

echo "[soak] clean shutdown after ${ITER} iterations"
exit 0
