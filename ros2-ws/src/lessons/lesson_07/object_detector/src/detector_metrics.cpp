#include "object_detector/detector_metrics.hpp"

namespace object_detector {

void DetectorMetrics::record_success(
    const Timings & timings,
    double callback_ms
){
    std::lock_guard lock(mutex_);

    ++processed_frames_;
    ++window_frames_;

    preprocessing_sum_ms_ += timings.preprocessing_ms;
    inference_sum_ms_ += timings.inference_ms;
    postprocessing_sum_ms_ += timings.postprocessing_ms;

    callback_sum_ms_ += callback_ms;
}


void DetectorMetrics::record_failure()
{
    std::lock_guard lock(mutex_);
    ++failed_frames_;
}


void DetectorMetrics::record_drop()
{
    std::lock_guard lock(mutex_);
    ++dropped_frames_;
}


std::optional<MetricsSnapshot> DetectorMetrics::take_snapshot()
{
    std::lock_guard lock(mutex_);

    const auto now = Clock::now();

    const double elapsed_sec =
        std::chrono::duration<double>(
            now - window_started_
        ).count();

    if (elapsed_sec < 5.0) {
        return std::nullopt;
    }

    MetricsSnapshot snapshot;

    snapshot.processed_frames = processed_frames_;
    snapshot.failed_frames = failed_frames_;
    snapshot.dropped_frames = dropped_frames_;
    snapshot.window_frames = window_frames_;

    snapshot.fps =
        static_cast<double>(window_frames_) / elapsed_sec;

    if (window_frames_ > 0) {
        const auto frames =
            static_cast<double>(window_frames_);

        snapshot.preprocessing_ms =
            preprocessing_sum_ms_ / frames;

        snapshot.inference_ms =
            inference_sum_ms_ / frames;

        snapshot.postprocessing_ms =
            postprocessing_sum_ms_ / frames;

        snapshot.callback_ms =
            callback_sum_ms_ / frames;
    }

    window_frames_ = 0;

    preprocessing_sum_ms_ = 0.0;
    inference_sum_ms_ = 0.0;
    postprocessing_sum_ms_ = 0.0;
    callback_sum_ms_ = 0.0;

    window_started_ = now;

    return snapshot;
}

} // namespace object_detector