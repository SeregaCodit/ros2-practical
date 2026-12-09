#pragma once

#include <optional>
#include <string>
#include <chrono>
#include <vector>

#include <sys/types.h>

namespace process_manager 
{

struct ExitStatus{
    int exit_code{-1};
    int term_signal{0};
};

class ProcessFather final
{
public:
    using Milliseconds = std::chrono::milliseconds;

    ProcessFather(
        Milliseconds signit_timeout,
        Milliseconds sigterm_timeout,
        Milliseconds sigkill_timeout
    );
    ~ProcessFather() noexcept;
    ProcessFather(const ProcessFather &) = delete;
    ProcessFather & operator=(const ProcessFather &) = delete;

    void start(const std::vector<std::string> & command);
    void request_stop();
    std::optional<ExitStatus> poll();
    
    pid_t pid() noexcept{
        return pid_;
    };

    bool has_child() noexcept {
        return pid_ > 0;
    };

    bool ovnership_lost() noexcept{
        return ownership_lost_;
    }

private:
    using Clock = std::chrono::steady_clock;

    enum class StopPhase
    {
        NONE,
        SIGINT_SENT,
        SIGTERM_SENT,
        SIGKILL_SENT,
        TIMED_OUT
    };

    void send_signal(int signal, bool group);
    void request_stop();
    void advance_stop();
    void cleanup() noexcept;

    const Milliseconds sigint_timeout_;
    const Milliseconds sigterm_timeout_;
    const Milliseconds sigkill_timeout_;

    pid_t pid_{0};

    bool ownership_lost_{false};

    StopPhase stop_phase_{StopPhase::NONE};
    Clock::time_point stop_deadline_{};
};

} // namespace process_manager