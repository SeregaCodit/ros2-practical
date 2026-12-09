#include "process_manager/process_father.hpp"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <stdexcept>
#include <system_error>
#include <thread>

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char ** environ;

namespace process_manager 
{

namespace{

void check_posix_result(
    int result,
    const char * operation
){
    if (result != 0){
        throw std::system_error(
            result,
            std::generic_category(),
            operation
        );
    }
}


struct SpawnAttributes
{
    posix_spawnattr_t value;

    SpawnAttributes()
    {
        check_posix_result(
            posix_spawnattr_init(&value),
            "posix_spawnattr_init"
        );
    }

    ~SpawnAttributes()
    {
        posix_spawnattr_destroy(&value);
    }

    SpawnAttributes(const SpawnAttributes &) = delete;

    SpawnAttributes & operator=(
        const SpawnAttributes &
    ) = delete;
};


} // namespace

ProcessFather::ProcessFather(
    Milliseconds signit_timeout,
    Milliseconds sigterm_timeout,
    Milliseconds sigkill_timeout
) 
    :   sigint_timeout_{signit_timeout},
        sigterm_timeout_{sigterm_timeout},
        sigkill_timeout_{sigkill_timeout}
{
    if (
        sigint_timeout_.count() <= 0 ||
        sigterm_timeout_.count() <= 0 ||
        sigkill_timeout_.count() <= 0
    ){
        throw std::invalid_argument(
            "Process stop timeouts must be positive"
        );
    }
}


ProcessFather::~ProcessFather() noexcept
{
    cleanup();
}


void ProcessFather::start(const std::vector<std::string> & command){
    // validate
    if (has_child() || ownership_lost_){
        throw std::logic_error(
            "Cannot start another process"
        );
    }

    if (command.empty() || command.front().empty()){
        throw std::invalid_argument(
            "Process command is empty"
        );
    }

    for (const auto & arg : command){
        if (arg.find("\0") != std::string::npos){
            throw std::invalid_argument(
                "Command contains an embedded NULL"
            );
        }
    }

    // command to argv 
    auto arguments = command;

    std::vector<char *> argv;

    argv.reserve(arguments.size() + 1);

    for (auto & arg : arguments){
        argv.push_back(arg.data());
    }

    argv.push_back(nullptr);


    SpawnAttributes attributes;
    // child process EMPTY signal mask
    sigset_t signal_mask;
    sigemptyset(&signal_mask);

    // restore default bechavior to child process signals
    sigset_t default_signals;
    sigemptyset(&default_signals);

    sigaddset(&default_signals, SIGINT);
    sigaddset(&default_signals, SIGTERM);
    sigaddset(&default_signals, SIGKILL);

    check_posix_result(
        posix_spawnattr_setsigmask(
            &attributes.value,
            &signal_mask
        ),
        "posix_spawnattr_setsigmask"
    );

    check_posix_result(
        posix_spawnattr_setsigdefault(
            &attributes.value,
            &default_signals
        ),
        "posix_spawnattr_setsigdefault"
    ),

    // Create separate PIDG
    check_posix_result(
        posix_spawnattr_setpgroup(
            &attributes.value,
            0
        ),
        "posix_spawnattr_setpgroup"
    );

    // activate settings
    constexpr short flags = 
        POSIX_SPAWN_SETPGROUP |
        POSIX_SPAWN_SETSIGMASK |
        POSIX_SPAWN_SETSIGDEF;

    check_posix_result(
        posix_spawnattr_setflags(
            &attributes.value,
            flags
        ),
        "posix_spawnattr_setflags"
    );

    // run PID
    pid_t child_pid{0};

    check_posix_result(
        posix_spawnp(
            &child_pid,
            argv.front(),
            nullptr,
            &attributes.value,
            argv.data(),
            environ
        ),
        "posix_spawnp"
    );

    pid_ = child_pid;
    stop_phase_ = StopPhase::NONE;
}


void ProcessFather::send_signal(int signal, bool group){
    if (pid_ <= 1 || ownership_lost_){
        return;
    }

    const pid_t target = group ? -pid_ : pid_;

    if (::kill(target, signal) == -1){
        const int error = errno;

        if (error == ESRCH){
            // process might be realised
            // final state will be defined by poll()
            return;
        }

        throw std::system_error(
            error,
            std::generic_category(),
            "kill"
        );
    }
}


void ProcessFather::request_stop(){
    // gracefull shutdown of main process of PIDG
    if (
        !has_child() ||
        stop_phase_ != StopPhase::NONE
    ){
        return;
    }

    stop_phase_ = StopPhase::SIGINT_SENT;

    stop_deadline_ = Clock::now() + sigint_timeout_;

    send_signal(SIGINT, false);
}


void ProcessFather::advance_stop(){
    if (
        !has_child() ||
        stop_phase_ == StopPhase::NONE ||
        stop_phase_ == StopPhase::TIMED_OUT
    ){
        return;
    }

    const auto now = Clock::now();

    if (now < stop_deadline_){
        return;
    }

    switch (stop_phase_){
        case StopPhase::SIGINT_SENT:
            stop_phase_ = StopPhase::SIGTERM_SENT;
            stop_deadline_ = now + sigterm_timeout_;
            send_signal(SIGTERM, true);
            break;
        
        case StopPhase::SIGTERM_SENT:
            stop_phase_ = StopPhase::SIGKILL_SENT;
            stop_deadline_ = now + sigkill_timeout_;
            send_signal(SIGKILL, true);
            break;

        case StopPhase::SIGKILL_SENT:
            stop_phase_ = StopPhase::TIMED_OUT;

            throw std::runtime_error(
                "HOLLY CRAP! Child PIDG did not exit after SIGKILL"
            );
            break;

        default:
            break;
    }
}


std::optional<ExitStatus> ProcessFather::poll(){
    if (!has_child()){
        return std::nullopt;
    }

    siginfo_t info{};
    int result;

    do {
        result = ::waitid(
            P_PID,
            static_cast<id_t>(pid_),
            &info,
            WEXITED | WNOHANG | WNOWAIT
        );
    } while (result == -1 && errno == EINTR);

    if (result == -1){

        const int error = errno;

        if (error == ECHILD) {
            ownership_lost_ = true;
            pid_ = 0;
        }

        throw std::system_error(
            error,
            std::generic_category(),
            "waitid"
        );
    }

    if (info.si_pid == 0){
        // child process not realised
        advance_stop();

        return std::nullopt;
    }

    // if we here - the main process is finished, but it's PID
    // has not yet ben realised because of waitpid()
    // Cleanup any remaining members of PIDG

    send_signal(SIGKILL, true);

    int status{0};
    pid_t waited_pid;

    do {
        waited_pid = ::waitpid(pid_, &status, 0);
    } while (waited_pid == -1 && errno == EINTR);

    if (waited_pid == -1) {

        const int error = errno;

        if (error == ECHILD) {
            ownership_lost_ = true;
            pid_ = 0;
        }

        throw std::system_error(
            error,
            std::generic_category(),
            "waitpid"
        );
    }

    ExitStatus exit_status;

    if (WIFEXITED(status)) {
        exit_status.exit_code =
            WEXITSTATUS(status);
    }

    if (WIFSIGNALED(status)) {
        exit_status.term_signal =
            WTERMSIG(status);
    }

    pid_ = 0;
    stop_phase_ = StopPhase::NONE;

    return exit_status;

}


void ProcessFather::cleanup() noexcept
{
    if (!has_child()) {
        return;
    }

    try {
        request_stop();
    } catch (const std::exception & ex) {
        std::fprintf(
            stderr,
            "Process shutdown error: %s\n",
            ex.what()
        );
    }

    const auto deadline =
        Clock::now() +
        sigint_timeout_ +
        sigterm_timeout_ +
        sigkill_timeout_ +
        Milliseconds(200);

    while (has_child() &&
           Clock::now() < deadline)
    {
        try {
            poll();
        } catch (const std::exception & ex) {
            std::fprintf(
                stderr,
                "Process cleanup error: %s\n",
                ex.what()
            );

            break;
        }

        if (has_child()) {
            std::this_thread::sleep_for(
                Milliseconds(20)
            );
        }
    }

    if (has_child()) {

        try {
            send_signal(SIGKILL, true);
            poll();
        } catch (const std::exception & ex) {
            std::fprintf(
                stderr,
                "Final cleanup error: %s\n",
                ex.what()
            );
        }
    }

    if (has_child()) {
        std::fprintf(
            stderr,
            "Unable to confirm termination of PID %d\n",
            static_cast<int>(pid_)
        );
    }
}

} // namespace process_manager 