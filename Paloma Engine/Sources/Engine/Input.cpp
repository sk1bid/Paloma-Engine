#include "Input.hpp"

extern "C" void setMouseCaptured(bool captured);
extern "C" bool isMouseCaptured();

namespace Paloma {

void Input::SetMouseCaptured(bool captured) {
    setMouseCaptured(captured);
}

bool Input::IsMouseCaptured() {
    return isMouseCaptured();
}

} // namespace Paloma
