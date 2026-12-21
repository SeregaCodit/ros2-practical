#include "lifecycle_manager/lifecycle_client.hpp"

#include <utility>


namespace lifecycle_manager {

LifecycleClient::LifecycleClient(
    rclcpp::Node & node,
    std::string node_name,
    std::chrono::milliseconds timeout,
    CompletionCallback callback
)
    : logger_(node.get_logger()),
      ros_clock_(node.get_clock()),
      timeout_(timeout),
      callback_(std::move(callback))
{
    state_.node_name = std::move(node_name);

    state_.state.id =
        LifecycleState::PRIMARY_STATE_UNKNOWN;

    state_.state.label = "unknown";

    state_.reachable = false;

    get_state_client_ =
        node.create_client<GetState>(
            state_.node_name + "/get_state"
        );

    change_state_client_ =
        node.create_client<ChangeState>(
            state_.node_name + "/change_state"
        );
}


bool LifecycleClient::busy() const
{
    return pending_operation_.has_value();
}


bool LifecycleClient::observed() const
{
    return observed_;
}


auto LifecycleClient::state() const
    -> const ManagedState &
{
    return state_;
}


const std::string &
LifecycleClient::node_name() const
{
    return state_.node_name;
}


void LifecycleClient::request_state()
{
    if (busy()) {
        return;
    }

    const auto generation = ++generation_;

    pending_operation_ = Operation::GET_STATE;

    if (!get_state_client_->service_is_ready()) {
        finish(
            Operation::GET_STATE,
            Result::UNAVAILABLE
        );

        return;
    }

    try {
        auto request =
            std::make_shared<GetState::Request>();

        deadline_ = Clock::now() + timeout_;

        auto pending =
            get_state_client_->async_send_request(
                request,
                [this, generation](
                    GetStateClient::SharedFuture future
                ) {
                    on_get_state(
                        future,
                        generation
                    );
                }
            );

        request_id_ = pending.request_id;
    }
    catch (const std::exception & ex) {
        RCLCPP_ERROR(
            logger_,
            "GetState request failed for %s: %s",
            node_name().c_str(),
            ex.what()
        );

        finish(
            Operation::GET_STATE,
            Result::ERROR
        );
    }
}


void LifecycleClient::on_get_state(
    GetStateClient::SharedFuture future,
    std::uint64_t generation
)
{
    if (
        generation != generation_ ||
        pending_operation_ != Operation::GET_STATE
    ) {
        return;
    }

    Result result = Result::SUCCESS;

    try {
        const auto response = future.get();

        const bool changed =
            !state_.reachable ||
            state_.state.id !=
                response->current_state.id;

        state_.state = response->current_state;

        state_.reachable = true;

        state_.last_update = ros_clock_->now();

        if (changed) {
            RCLCPP_INFO(
                logger_,
                "%s: %s [%u]",
                node_name().c_str(),
                state_.state.label.c_str(),
                static_cast<unsigned>(
                    state_.state.id
                )
            );
        }
    }
    catch (const std::exception & ex) {
        RCLCPP_ERROR(
            logger_,
            "GetState response failed for %s: %s",
            node_name().c_str(),
            ex.what()
        );

        result = Result::ERROR;
    }

    finish(Operation::GET_STATE, result);
}


void LifecycleClient::change_state(
    std::uint8_t transition_id
)
{
    if (busy()) {
        return;
    }

    const auto generation = ++generation_;

    pending_operation_ = Operation::CHANGE_STATE;

    if (!change_state_client_->service_is_ready()) {
        finish(
            Operation::CHANGE_STATE,
            Result::UNAVAILABLE
        );

        return;
    }

    try {
        auto request =
            std::make_shared<ChangeState::Request>();

        request->transition.id = transition_id;

        deadline_ = Clock::now() + timeout_;

        auto pending =
            change_state_client_->async_send_request(
                request,
                [this, generation](
                    ChangeStateClient::SharedFuture future
                ) {
                    on_change_state(
                        future,
                        generation
                    );
                }
            );

        request_id_ = pending.request_id;
    }
    catch (const std::exception & ex) {
        RCLCPP_ERROR(
            logger_,
            "ChangeState request failed for %s: %s",
            node_name().c_str(),
            ex.what()
        );

        finish(
            Operation::CHANGE_STATE,
            Result::ERROR
        );
    }
}


void LifecycleClient::on_change_state(
    ChangeStateClient::SharedFuture future,
    std::uint64_t generation
)
{
    if (
        generation != generation_ ||
        pending_operation_ != Operation::CHANGE_STATE
    ) {
        return;
    }

    Result result = Result::ERROR;

    try {
        const auto response = future.get();

        result = response->success
            ? Result::SUCCESS
            : Result::REJECTED;
    }
    catch (const std::exception & ex) {
        RCLCPP_ERROR(
            logger_,
            "ChangeState response failed for %s: %s",
            node_name().c_str(),
            ex.what()
        );
    }

    finish(Operation::CHANGE_STATE, result);
}


void LifecycleClient::check_timeout()
{
    if (
        !busy() ||
        Clock::now() < deadline_
    ) {
        return;
    }

    const auto operation = *pending_operation_;

    if (operation == Operation::GET_STATE) {
        get_state_client_->remove_pending_request(
            request_id_
        );
    }
    else {
        change_state_client_->remove_pending_request(
            request_id_
        );
    }

    ++generation_;

    RCLCPP_WARN(
        logger_,
        "Service timeout: %s",
        node_name().c_str()
    );

    finish(operation, Result::TIMEOUT);
}


void LifecycleClient::finish(
    Operation operation,
    Result result
)
{
    pending_operation_.reset();

    if (operation == Operation::GET_STATE) {
        observed_ = true;
    }

    if (
        result == Result::TIMEOUT ||
        result == Result::UNAVAILABLE ||
        result == Result::ERROR
    ) {
        state_.reachable = false;
    }

    callback_(
        *this,
        operation,
        result
    );
}

}