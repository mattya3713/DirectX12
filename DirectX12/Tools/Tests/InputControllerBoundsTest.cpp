#include "00_Game/50_Input/Input.h"
#include <type_traits>
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Profiling/Profiler.h"

Profiler::TraceScope::TraceScope(eTraceStage Stage) noexcept : m_Stage{ Stage } {}
Profiler::TraceScope::~TraceScope() noexcept = default;

static_assert(!std::is_copy_constructible_v<Input>);
static_assert(!std::is_copy_assignable_v<Input>);

int main()
{
    ServiceLocator::Provide<Input>(nullptr);
    Input::Update();
    Input::SethWnd(nullptr);
    if (Input::GetController(-1) || Input::GetController(4) || Input::GetController(0)) { return 1; }
    const auto check_empty = [](int id) {
        using S = XInput::StickState;
        const auto left = Input::GetLStickDirection(id);
        const auto right = Input::GetRStickDirection(id);
        return !Input::IsButtonDown(XInput::A, id) && !Input::IsButtonUp(XInput::A, id) &&
            !Input::IsButtonRepeat(XInput::A, id) && !Input::IsLStickDirectionDown(S::Up, false, id) &&
            !Input::IsRStickDirectionDown(S::Up, false, id) && !Input::IsLStickDirectionUp(id) &&
            !Input::IsRStickDirectionUp(id) && !Input::IsLStickDirectionRepeat(S::Up, id) &&
            !Input::IsRStickDirectionRepeat(S::Up, id) && !Input::IsLStickActive(0.0f, id) &&
            !Input::IsRStickActive(0.0f, id) && left.x == 0 && left.y == 0 && right.x == 0 && right.y == 0 &&
            Input::GetLTriggerRaw(id) == 0 && Input::GetRTriggerRaw(id) == 0 &&
            Input::GetLTrigger(id) == 0 && Input::GetRTrigger(id) == 0 &&
            Input::GetPastLTrigger(id) == 0 && Input::GetPastRTrigger(id) == 0;
    };
    if (!check_empty(-1) || !check_empty(4) || !check_empty(0)) { return 3; }
    Input input{};
    ServiceLocator::Provide(&input);
    if (Input::GetController(-1) || Input::GetController(4) || !Input::GetController(0) || !Input::GetController(3)) { return 2; }
    if (!check_empty(-1) || !check_empty(4) || !check_empty(0)) { return 4; }
    for (const auto key : { XInput::None, XInput::Max }) {
        if (Input::IsButtonDown(key, 0) || Input::IsButtonUp(key, 0) || Input::IsButtonRepeat(key, 0)) { return 5; }
    }
    ServiceLocator::Provide<Input>(nullptr);
    return 0;
}
