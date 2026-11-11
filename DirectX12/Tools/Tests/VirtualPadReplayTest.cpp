#include "00_Game/50_Input/VirtualPad.h"
#include "99_Utility/Profiling/Profiler.h"

Profiler::TraceScope::TraceScope(eTraceStage Stage) noexcept : m_Stage{ Stage } {}
Profiler::TraceScope::~TraceScope() noexcept = default;

int main()
{
    using A = VirtualPad::eGameAction;
    VirtualPad pad{};
    pad.SetReplayInput(A::Attack, { 0.5f, -0.25f }, A::Dodge);
    if (!pad.IsActionDown(A::Attack) || !pad.IsActionPress(A::Dodge) || pad.IsActionUp(A::Attack)) { return 1; }
    auto move = pad.GetAxisInput(VirtualPad::eGameAxisAction::Move);
    if (move.x != 0.5f || move.y != -0.25f) { return 2; }
    pad.SetReplayInput(A::Dodge, {}, A::Attack);
    if (pad.IsActionDown(A::Attack) || pad.IsActionUp(A::Attack) || !pad.IsActionPress(A::Attack)) { return 3; }
    pad.SetReplayInput(A::None, {}, A::Dodge);
    if (!pad.IsActionUp(A::Attack) || pad.IsActionDown(A::Dodge) || !pad.IsActionPress(A::Dodge)) { return 4; }
    pad.SetReplayInput(A::None, {});
    if (!pad.IsActionUp(A::Dodge) || pad.IsActionPress(A::None)) { return 5; }
    if (pad.IsActionDown(A::None) || pad.IsActionUp(A::None)) { return 6; }
    pad.SetReplayInput(A::Parry, {}, A::Parry);
    if (!pad.IsActionPress(A::Parry) || !pad.IsActionDown(A::Parry) || pad.IsActionUp(A::Parry)) { return 7; }
    pad.SetReplayInput(A::None, {}, A::Parry);
    if (!pad.IsActionPress(A::Parry) || pad.IsActionDown(A::Parry) || pad.IsActionUp(A::Parry)) { return 8; }
    pad.ClearReplayInput();
    pad.SetReplayInput(A::Parry, {});
    if (!pad.IsActionDown(A::Parry) || pad.IsActionUp(A::Parry)) { return 9; }
    pad.ClearReplayInput();
    return 0;
}
