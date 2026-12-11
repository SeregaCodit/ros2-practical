#pragma once

#include <cstddef>
#include <semaphore>

namespace object_detector
{

template<std::ptrdiff_t MaxSlots>
class SemaphorePermit final
{
public:
    explicit SemaphorePermit(
        std::counting_semaphore<MaxSlots> & semaphore
    )
        : semaphore_(semaphore),
          acquired_(semaphore_.try_acquire())
    {
    }

    ~SemaphorePermit()
    {
        if (acquired_) {
            semaphore_.release();
        }
    }

    SemaphorePermit(const SemaphorePermit &) = delete;

    SemaphorePermit & operator=(
        const SemaphorePermit &
    ) = delete;

    explicit operator bool() const noexcept
    {
        return acquired_;
    }

private:
    std::counting_semaphore<MaxSlots> & semaphore_;
    const bool acquired_;
};

} // namespace object_detector