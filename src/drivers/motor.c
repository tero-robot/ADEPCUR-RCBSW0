#include "drivers/motor.h"

#include "board/config.h"
#include "stm32f4xx.h"

/* Direction pins on GPIOB. */
#define IN1_PIN 0u   /* left  */
#define IN2_PIN 1u
#define IN3_PIN 10u  /* right */
#define IN4_PIN 11u

static uint32_t duty_from_throttle(float throttle)
{
    if (throttle < 0.0f) {
        throttle = -throttle;
    }
    if (throttle > 1.0f) {
        throttle = 1.0f;
    }
    /* full range maps to ARR+1 so throttle == 1.0 gives 100 % duty */
    return (uint32_t)(throttle * (float)(MOTOR_PWM_ARR + 1u));
}

void motor_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN | RCC_APB1ENR_TIM3EN;

    /* PA0 -> TIM2_CH1 (AF1), PA7 -> TIM3_CH2 (AF2): alternate-function mode. */
    GPIOA->MODER = (GPIOA->MODER & ~((3u << (0 * 2)) | (3u << (7 * 2)))) |
                   (2u << (0 * 2)) | (2u << (7 * 2));
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((0xFu << (0 * 4)) | (0xFu << (7 * 4)))) |
                    (1u << (0 * 4)) | (2u << (7 * 4));
    GPIOA->OSPEEDR |= (3u << (0 * 2)) | (3u << (7 * 2));

    /* Direction pins as push-pull outputs, default low (coast). */
    const uint32_t dir_mask2 = (3u << (IN1_PIN * 2)) | (3u << (IN2_PIN * 2)) |
                               (3u << (IN3_PIN * 2)) | (3u << (IN4_PIN * 2));
    const uint32_t dir_out2 = (1u << (IN1_PIN * 2)) | (1u << (IN2_PIN * 2)) |
                              (1u << (IN3_PIN * 2)) | (1u << (IN4_PIN * 2));
    GPIOB->MODER = (GPIOB->MODER & ~dir_mask2) | dir_out2;
    GPIOB->BSRR = ((1u << IN1_PIN) | (1u << IN2_PIN) |
                   (1u << IN3_PIN) | (1u << IN4_PIN)) << 16;

    /* TIM2 CH1 PWM (left ENA). */
    TIM2->PSC = MOTOR_PWM_PSC;
    TIM2->ARR = MOTOR_PWM_ARR;
    TIM2->CCR1 = 0;
    TIM2->CCMR1 = (TIM2->CCMR1 & ~TIM_CCMR1_OC1M) |
                  (6u << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE; /* PWM mode 1 */
    TIM2->CCER |= TIM_CCER_CC1E;
    TIM2->CR1 |= TIM_CR1_ARPE;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 |= TIM_CR1_CEN;

    /* TIM3 CH2 PWM (right ENB). */
    TIM3->PSC = MOTOR_PWM_PSC;
    TIM3->ARR = MOTOR_PWM_ARR;
    TIM3->CCR2 = 0;
    TIM3->CCMR1 = (TIM3->CCMR1 & ~TIM_CCMR1_OC2M) |
                  (6u << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM3->CCER |= TIM_CCER_CC2E;
    TIM3->CR1 |= TIM_CR1_ARPE;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->CR1 |= TIM_CR1_CEN;
}

void motor_set_left(float throttle)
{
    if (throttle >= 0.0f) {
        GPIOB->BSRR = (1u << IN1_PIN) | (1u << (IN2_PIN + 16)); /* forward */
    } else {
        GPIOB->BSRR = (1u << (IN1_PIN + 16)) | (1u << IN2_PIN); /* reverse */
    }
    TIM2->CCR1 = duty_from_throttle(throttle);
}

void motor_set_right(float throttle)
{
    if (throttle >= 0.0f) {
        GPIOB->BSRR = (1u << IN3_PIN) | (1u << (IN4_PIN + 16)); /* forward */
    } else {
        GPIOB->BSRR = (1u << (IN3_PIN + 16)) | (1u << IN4_PIN); /* reverse */
    }
    TIM3->CCR2 = duty_from_throttle(throttle);
}

void motor_coast(void)
{
    TIM2->CCR1 = 0;
    TIM3->CCR2 = 0;
    GPIOB->BSRR = ((1u << IN1_PIN) | (1u << IN2_PIN) |
                   (1u << IN3_PIN) | (1u << IN4_PIN)) << 16;
}
