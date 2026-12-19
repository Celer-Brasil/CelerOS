#include <driver/gpio.h>
#define LGFX_V1_IMPLEMENTATION
#include <lgfx/v1/panel/Panel_Device.inl>
#include <lgfx/v1/panel/Panel_FrameBufferBase.inl>

namespace lgfx { inline namespace v1 {
void pinMode(int_fast16_t pin, pin_mode_t mode) {
    if (!GPIO_IS_VALID_GPIO(pin)) return;
    gpio_config_t c = {};
    c.pin_bit_mask = 1ULL << pin;
    c.mode = mode == output ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT;
    if (mode == input_pullup) c.pull_up_en = GPIO_PULLUP_ENABLE;
    if (mode == input_pulldown) c.pull_down_en = GPIO_PULLDOWN_ENABLE;
    gpio_config(&c);
}
}}
