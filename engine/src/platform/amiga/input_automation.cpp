/// \file input_automation.cpp
/// Definición **débil** del scancode sintético que lee `poll_keyboard`
/// (`eng/platform/amiga/input_poll.hpp`). El runner inyecta el scancode escribiendo esta variable
/// (`g_automation_keycode` en el `.map`); las demos que ya la declaran fuerte en su `main.cpp`
/// (056/107) la sobrescriben y un juego D no necesita declararla.

#include <eng/core/types/types.hpp>

extern "C" __attribute__((weak)) volatile eng::u8 g_automation_keycode = 0xffu;
