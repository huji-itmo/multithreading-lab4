#!/usr/bin/env bash
set -u

cd "$(dirname "$0")"

SANITIZER_PATH="../sanitizer.so"
DETECTION_MARKER="DEADLOCK DETECTED"

make --no-print-directory all >/dev/null || exit 1

passed_count=0
failed_count=0

for test_source_file in [0-9]*.cpp; do
    test_binary="${test_source_file%.cpp}"

    case "$test_binary" in
        *deadlock* | *cycle*) expect_deadlock=1 ;;
        *) expect_deadlock=0 ;;
    esac

    echo "=== $test_binary ==="

    program_output="$(LD_PRELOAD="$SANITIZER_PATH" "./$test_binary" 2>&1)"
    echo "$program_output"
    echo

    if echo "$program_output" | grep -q "$DETECTION_MARKER"; then
        actual_deadlock=1
    else
        actual_deadlock=0
    fi

    if [ "$actual_deadlock" -eq "$expect_deadlock" ]; then
        echo "-> OK"
        passed_count=$((passed_count + 1))
    else
        echo "-> FAIL"
        failed_count=$((failed_count + 1))
    fi
done

echo "=== $passed_count/$((passed_count+failed_count)) passed ==="
[ "$failed_count" -eq 0 ]
