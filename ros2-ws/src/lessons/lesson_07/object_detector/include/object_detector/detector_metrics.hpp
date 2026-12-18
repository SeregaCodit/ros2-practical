#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>

#include "object_detector/ncnn_detector.hpp"

namespace object_detector
{

struct MetricsSnapshot
{
    std::uint64_t processed_frames{};
    std::uint64_t failed_frames{};
    std::uint64_t dropped_frames{};
    std::uint64_t window_frames{};

    double fps{};
    double preprocessing_ms{};
    double inference_ms{};
    double postprocessing_ms{};
    double processing_ms{};
    double queue_wait_ms{};

    std::uint32_t active_inference{};
    std::uint32_t peak_inference{};
};

class DetectorMetrics final
{
public:
    void record_success(
        const Timings & timings,
        double processing_ms,
        double queue_wait_ms
    );

    void record_failure();
    void record_drop();
    void reset_window();

    std::optional<MetricsSnapshot> take_snapshot();

private:
    using Clock = std::chrono::steady_clock;

    std::mutex mutex_;

    std::uint64_t processed_frames_{0};
    std::uint64_t failed_frames_{0};
    std::uint64_t dropped_frames_{0};
    std::uint64_t window_frames_{0};

    double preprocessing_sum_ms_{0.0};
    double inference_sum_ms_{0.0};
    double postprocessing_sum_ms_{0.0};
    double processing_sum_ms_{0.0};
    double queue_wait_sum_ms_{0.0};

    Clock::time_point window_started_{Clock::now()};
};

} // namespace object_detector