#pragma once

#include <atomic>

namespace object_detector {

class InferenceActivity final
{
public:
    InferenceActivity(
        std::atomic<unsigned int> & active,
        std::atomic<unsigned int> & peak
    )
        : active_(active)
    {
        const auto current = 
            active_.fetch_add(
                1,
                std::memory_order_relaxed
            ) + 1;
        
        auto previous_peak = peak.load(std::memory_order_relaxed);

        while (
            current > previous_peak &&
            !peak.compare_exchange_weak(
                previous_peak,
                current,
                std::memory_order_relaxed,
                std::memory_order_relaxed
            )
        ) {
        }
    }

    ~InferenceActivity() noexcept
    {
        active_.fetch_sub(
            1,
            std::memory_order_relaxed
        );
    }

    InferenceActivity(const InferenceActivity &) = delete;

    InferenceActivity & operator=(
        const InferenceActivity &
    ) = delete;

private:
    std::atomic<unsigned int> & active_;
};

}