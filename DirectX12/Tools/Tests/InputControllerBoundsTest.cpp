#include "00_Game/50_Input/Input.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Profiling/Profiler.h"

Profiler::TraceScope::TraceScope(eTraceStage Stage) noexcept : m_Stage{ Stage } {}
Profiler::TraceScope::~TraceScope() noexcept = default;

int main()
{
    ServiceLocator::Provide<Input>(nullptr);
    if (Input::GetController(-1) || Input::GetController(4) || Input::GetController(0)) { return 1; }
    Input input{};
    ServiceLocator::Provide(&input);
    if (Input::GetController(-1) || Input::GetController(4) || !Input::GetController(0) || !Input::GetController(3)) { return 2; }
    ServiceLocator::Provide<Input>(nullptr);
    return 0;
}
