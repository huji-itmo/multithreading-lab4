#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"

CXX="${CXX:-g++}"
CXXFLAGS="-std=c++17 -g -O2 -Wall -Wextra -pthread"

MARKER="DEADLOCK DETECTED"

$CXX $CXXFLAGS 01_consistent_order.cpp -o 01_consistent_order
$CXX $CXXFLAGS 02_ab_ba_deadlock.cpp -o 02_ab_ba_deadlock
$CXX $CXXFLAGS 03_three_mutex_cycle.cpp -o 03_three_mutex_cycle

echo "=== 01_consistent_order ==="
out="$(LD_PRELOAD=../sanitizer.so ./01_consistent_order 2>&1)" || true; echo "$out"
if echo "$out" | grep -q "$MARKER"; then echo "FAIL: 01 false positive"; exit 1; fi
echo "01 OK"

echo "=== 02_ab_ba_deadlock ==="
out="$(LD_PRELOAD=../sanitizer.so ./02_ab_ba_deadlock 2>&1)" || true; echo "$out"
if ! echo "$out" | grep -q "$MARKER"; then echo "FAIL: 02 not detected"; exit 1; fi
echo "02 OK"

echo "=== 03_three_mutex_cycle ==="
out="$(LD_PRELOAD=../sanitizer.so ./03_three_mutex_cycle 2>&1)" || true; echo "$out"
if ! echo "$out" | grep -q "$MARKER"; then echo "FAIL: 03 not detected"; exit 1; fi
echo "03 OK"

echo "ALL PASSED"
