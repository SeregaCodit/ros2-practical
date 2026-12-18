#!/usr/bin/env bash

set -euo pipefail

export LC_ALL=C

DURATION="${1:-60}"
NAMESPACE="${2:-/robot_01/subsystem/cv}"
WINDOW=600

TMP_DIR=$(mktemp -d)
trap 'rm -rf "$TMP_DIR"' EXIT

DETECTOR_TOPIC="${NAMESPACE}/object_detector/result"
VISUALISER_TOPIC="${NAMESPACE}/visualiser/processed_image"

measure_fps() {
    local topic="$1"
    local output="$2"

    timeout --signal=INT "$DURATION" \
        python3 -u "$(command -v ros2)" topic hz "$topic" \
        --window "$WINDOW" > "$output" 2>&1 || true
}

measure_cpu() {
    mpstat 1 "$DURATION" | awk '
        /^Average:/ && $2 == "all" {
            printf "%.2f%%\n", 100 - $NF
        }
    '
}

measure_temperature() {
    awk '{
        printf "%.2f °C\n", $1 / 1000
    }' /sys/class/thermal/thermal_zone0/temp
}

measure_pss() {
    for file in /proc/[0-9]*/smaps_rollup; do
        awk '/^Pss:/ {print $2}' "$file" 2>/dev/null || true
    done | awk '
        {
            sum += $1
        }
        END {
            printf "%.2f MiB\n", sum / 1024
        }
    '
}

print_fps() {
    local file="$1"

    awk '
        /average rate:/ {
            rate = $3
        }
        END {
            if (rate != "")
                printf "%.2f FPS\n", rate
            else
                print "N/A (no data)"
        }
    ' "$file"
}

echo "Benchmark started"
echo "Duration: ${DURATION}s"
echo "Namespace: ${NAMESPACE}"
echo

TEMP_START=$(measure_temperature)
PSS_START=$(measure_pss)

# Start measurements concurrently.

measure_fps "$DETECTOR_TOPIC" \
    "$TMP_DIR/detector.txt" &
DETECTOR_PID=$!

measure_fps "$VISUALISER_TOPIC" \
    "$TMP_DIR/visualiser.txt" &
VISUALISER_PID=$!

measure_cpu > "$TMP_DIR/cpu.txt" &
CPU_PID=$!

# Wait for all measurements.

wait "$DETECTOR_PID"
wait "$VISUALISER_PID"
wait "$CPU_PID"

TEMP_END=$(measure_temperature)
PSS_END=$(measure_pss)

# Print benchmark report.

echo "========================================"
echo "          CV BENCHMARK REPORT"
echo "========================================"

printf "%-24s %s\n" "Duration:" "${DURATION}s"
printf "%-24s %s\n" "ObjectDetector:" \
    "$(print_fps "$TMP_DIR/detector.txt")"
printf "%-24s %s\n" "Visualiser:" \
    "$(print_fps "$TMP_DIR/visualiser.txt")"
printf "%-24s %s\n" "Average CPU usage:" \
    "$(cat "$TMP_DIR/cpu.txt")"
printf "%-24s %s\n" "CPU temp (start):" "$TEMP_START"
printf "%-24s %s\n" "CPU temp (end):" "$TEMP_END"
printf "%-24s %s\n" "Total PSS (start):" "$PSS_START"
printf "%-24s %s\n" "Total PSS (end):" "$PSS_END"

echo "========================================"