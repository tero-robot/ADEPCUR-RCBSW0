#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

/**
 * Board configuration for the STM32F411CE "Blackpill".
 *
 * Everything that depends on the specific board wiring (from the block diagram
 * in doc/assets/block-diagram.png) lives here, so porting to another board or
 * pin map is a one-file change.
 *
 *   MCU            STM32F411CEU6  (25 MHz HSE crystal, 96 MHz SYSCLK)
 *   LED            PC13           (onboard, active-low)
 *   Comms UART     USART1  TX=PA9, RX=PA10  (to ESP32 bridge / USB-TTL)
 *   Motors (L298N)
 *     Left  pair   ENA=PA0 (TIM2_CH1)  IN1=PB0  IN2=PB1
 *     Right pair   ENB=PA7 (TIM3_CH2)  IN3=PB10 IN4=PB11
 */

/* ---- Clock tree -------------------------------------------------------- */
#define HSE_FREQ_HZ        25000000u   /* Blackpill crystal            */
#define SYSCLK_HZ          96000000u   /* PLL output                   */
#define APB1_TIMER_CLK_HZ  96000000u   /* APB1 /2 -> timers x2         */
#define APB2_CLK_HZ        96000000u   /* USART1 lives on APB2         */

/* ---- Comms link -------------------------------------------------------- */
#define UART_BAUD          115200u

/* ---- Motor PWM --------------------------------------------------------- */
/* Timer clock 96 MHz, PSC+1 = 5, ARR+1 = 1000  ->  ~19.2 kHz (inaudible),
 * with 1000 steps of duty resolution. Duty = |throttle| * (ARR + 1). */
#define MOTOR_PWM_PSC      4u
#define MOTOR_PWM_ARR      999u

/* ---- Motion safety ----------------------------------------------------- */
/* Coast if no SET_THROTTLE arrives within this window while armed (0 = off). */
#define MOTION_FAILSAFE_MS 1000u

/* ---- Task cadence ------------------------------------------------------ */
#define CONTROL_TICK_MS      20u   /* motor/control loop period          */
#define TELEMETRY_PERIOD_MS  1000u /* OBT increments + TM_STATE cadence   */

#endif /* BOARD_CONFIG_H */
