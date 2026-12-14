#pragma once

#include <cstdint>
#include <optional>

namespace FTTT
{
    enum class TravelPhase : std::uint8_t
    {
        Idle,
        Requested,
        Validating,
        AwaitingConfirmation,
        Committed,
        Executing,
        Completed,
        Cancelled,
        Failed
    };

    struct TravelRequest
    {
        std::uint64_t id{};
        TravelPhase phase{ TravelPhase::Idle };
    };

    class TravelState
    {
    public:
        [[nodiscard]] std::optional<std::uint64_t> Begin();
        [[nodiscard]] bool Transition(std::uint64_t a_id, TravelPhase a_next);
        void Reset() noexcept;
        [[nodiscard]] const TravelRequest& Current() const noexcept { return current_; }

    private:
        TravelRequest current_{};
        std::uint64_t nextId_{ 1 };
    };
}
