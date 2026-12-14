#include "TravelState.h"

namespace FTTT
{
    std::optional<std::uint64_t> TravelState::Begin()
    {
        const auto terminal = current_.phase == TravelPhase::Completed ||
                              current_.phase == TravelPhase::Cancelled ||
                              current_.phase == TravelPhase::Failed;
        if (current_.phase != TravelPhase::Idle && !terminal) {
            return std::nullopt;
        }
        current_ = { nextId_++, TravelPhase::Requested };
        return current_.id;
    }

    bool TravelState::Transition(std::uint64_t a_id, TravelPhase a_next)
    {
        if (current_.id != a_id || a_next == current_.phase) {
            return false;
        }

        bool valid = false;
        switch (current_.phase) {
        case TravelPhase::Requested:
            valid = a_next == TravelPhase::Validating || a_next == TravelPhase::Cancelled || a_next == TravelPhase::Failed;
            break;
        case TravelPhase::Validating:
            valid = a_next == TravelPhase::AwaitingConfirmation || a_next == TravelPhase::Cancelled || a_next == TravelPhase::Failed;
            break;
        case TravelPhase::AwaitingConfirmation:
            valid = a_next == TravelPhase::Committed || a_next == TravelPhase::Cancelled || a_next == TravelPhase::Failed;
            break;
        case TravelPhase::Committed:
            valid = a_next == TravelPhase::Executing || a_next == TravelPhase::Failed;
            break;
        case TravelPhase::Executing:
            valid = a_next == TravelPhase::Completed || a_next == TravelPhase::Failed;
            break;
        case TravelPhase::Idle:
        case TravelPhase::Completed:
        case TravelPhase::Cancelled:
        case TravelPhase::Failed:
            break;
        }

        if (!valid) {
            return false;
        }
        current_.phase = a_next;
        return true;
    }

    void TravelState::Reset() noexcept
    {
        current_ = { 0, TravelPhase::Idle };
    }
}
