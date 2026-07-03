#include "drivers/led.h"

#include "stm32f4xx.h"

#define LED_PIN 13u  /* PC13 */

void led_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN;
    /* general-purpose output, push-pull */
    GPIOC->MODER = (GPIOC->MODER & ~(3u << (LED_PIN * 2))) | (1u << (LED_PIN * 2));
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
