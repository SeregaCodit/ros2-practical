#pragma once

#include <condition_variable>
#include <mutex>
#include <optional>
#include <stop_token>
#include <utility>


namespace object_detector {

template<typename T>
class LatestFrameQueue final
{
public:
    enum class PushResult
    {
        ACCEPTED,
        REPLACED,
        CLOSED
    };

    PushResult push(T value){
        PushResult result;

        {
            std::lock_guard lock(mutex_);

            if (closed_) {
                return PushResult::CLOSED;
            }

            result = pending_.has_value()
                ? PushResult::REPLACED
                : PushResult::ACCEPTED;

            pending_ = std::move(value);
        }

        c_var_.notify_one();

        return result;
    }


std::optional<T> pop(std::stop_token stop_token)
{
    std::unique_lock lock(mutex_);

    c_var_.wait(
        lock,
        stop_token,
        [this]{
            return closed_ || pending_.has_value();
        }
    );

    if (closed_ || stop_token.stop_requested()){
        return std::nullopt;
    }

    auto val = std::move(pending_);
    pending_.reset();

    return val;
}


void close()
{
    {
        std::lock_guard lock(mutex_);

        closed_ = true;
        pending_.reset();
    }

    c_var_.notify_all();
}

void reopen()
{
    std::lock_guard lock(mutex_);
    pending_.reset();
    closed_ = false;
}

private:
    std::mutex mutex_;
    std::condition_variable_any c_var_;

    bool closed_{false};
    
    std::optional<T> pending_;
};

} // namespace object_detector