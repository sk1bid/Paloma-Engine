#include "Input.hpp"

extern "C" void setMouseCaptured(bool captured);
extern "C" bool isMouseCaptured();
extern "C" void triggerHapticFeedback();

namespace Paloma {

void Input::SetMouseCaptured(bool captured) {
    setMouseCaptured(captured);
}

bool Input::IsMouseCaptured() {
    return isMouseCaptured();
}

void Input::TriggerHapticFeedback() {
    triggerHapticFeedback();
}

} // namespace Paloma
