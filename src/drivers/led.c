#include "drivers/led.h"

#include "board/mcu.h"
#include "board/pins.h"

#define LED_PIN 13u  /* PC13, en las dos placas */

void led_init(void)
{
#if defined(BOARD_BLUEPILL)
    RCC->APB2ENR |= RCC_APB2ENR_IOPCEN;
    (void)RCC->APB2ENR;
    led_set(false);                       /* nivel antes de pasar a salida */
    pin_cfg(GPIOC, LED_PIN, PIN_OUT_PP);
#else
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN;
    /* general-purpose output, push-pull */
    GPIOC->MODER = (GPIOC->MODER & ~(3u << (LED_PIN * 2))) | (1u << (LED_PIN * 2));
#endif
    led_set(false);
}

void led_set(bool on)
{
    /* active-low: drive the pin low to light the LED */
    if (on) {
        GPIOC->BSRR = (uint32_t)(1u << (LED_PIN + 16)); /* reset -> low */
    } else {
        GPIOC->BSRR = (uint32_t)(1u << LED_PIN);        /* set   -> high */
    }
}

void led_toggle(void)
{
    GPIOC->ODR ^= (1u << LED_PIN);
}

/* Mode is written by the control task (via TC_LED) and read by the heartbeat
 * task. A single aligned word: plain volatile access is atomic on Cortex-M. */
static volatile led_mode_t s_mode = LED_MODE_HEARTBEAT;

void led_set_mode(led_mode_t mode)
{
    s_mode = mode;
}

void led_service_tick(void)
{
    switch (s_mode) {
    case LED_MODE_ON:
        led_set(true);
        break;
    case LED_MODE_OFF:
        led_set(false);
        break;
    case LED_MODE_HEARTBEAT:
    default:
        led_toggle();
        break;
    }
}
