// sonar-override: psov3 .text:0x8024E400 portability
// Names the number's value, which the original writes at the console's offset 0x20. On a 64-bit host its color lies
// there: the bank's balance stayed 0 and was drawn in a transparent color, so the window looked empty.
#include "pso/ui/window/TWindowItemNumber.h"

void TWindowDeposit::set_meseta(s32 meseta) {
    static_cast<TWindowItemNumber*>(get_array_entry(1))->value = meseta;
}
