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
 *   Hover UART     USART2  TX=PA2, RX=PA3   (to the hoverboard mainboard; by default
 *                          its LEFT sideboard cable = its USART2: PA2->PA3, PA3<-PA2,
 *                          GND. See doc/hover-link.md)
 *                          [USE_HOVERBOARD builds]
 *   Motors (L298N)         [non-USE_HOVERBOARD builds only]
 *     Left  pair   ENA=PA0 (TIM2_CH1)  IN1=PB0  IN2=PB1
 *     Right pair   ENB=PA7 (TIM3_CH2)  IN3=PB10 IN4=PB2
 */

/* ---- Clock tree -------------------------------------------------------- */
#if defined(BOARD_BLUEPILL)
/* Blue Pill (STM32F103C8 / CKS32F103C8): 8 MHz HSE -> 72 MHz, or 64 MHz from
 * the internal oscillator if the crystal does not start (see board_f103.c).
 * Same pins as the Blackpill: LED PC13, USART1 PA9/PA10, USART2 PA2/PA3,
 * plus USART3 PB10/PB11 (second ground link, ESP32-S3; see LINK_AUX_USART3). */
#include <stdint.h>
extern uint32_t g_apb1_hz;                /* set by board_clock_init()   */
extern uint32_t g_apb2_hz;
#define HSE_FREQ_HZ        8000000u
#define APB1_CLK_HZ        g_apb1_hz      /* USART2 lives on APB1         */
#define APB2_CLK_HZ        g_apb2_hz      /* USART1 lives on APB2         */
#else
#define HSE_FREQ_HZ        25000000u   /* Blackpill crystal            */
#define SYSCLK_HZ          96000000u   /* PLL output                   */
#define APB1_TIMER_CLK_HZ  96000000u   /* APB1 /2 -> timers x2         */
#define APB1_CLK_HZ        48000000u   /* USART2 lives on APB1         */
#define APB2_CLK_HZ        96000000u   /* USART1 lives on APB2         */
#endif

/* ---- Comms link -------------------------------------------------------- */
#define UART_BAUD          115200u

/* Segundo link de tierra (sólo Blue Pill): USART3 TX=PB10, RX=PB11 a la
 * ESP32-S3 ("oído"; S3 GPIO17 TX -> PB11, S3 GPIO18 RX <- PB10). Acepta los
 * mismos telecomandos que USART1 (salvo TC_BOOT_ENTER / TC_HOVER_BRIDGE) y
 * recibe el mismo TM_STATE. Ver doc/ground-links.md.
 * En el Blackpill queda apagado: el F411 no tiene USART3. */
#if defined(BOARD_BLUEPILL) && !defined(USE_USB_CDC)
#define LINK_AUX_USART3    1
#else
#define LINK_AUX_USART3    0
#endif
#define UART3_BAUD         115200u

/* ---- Hoverboard link (USE_HOVERBOARD) -------------------------------- */
/* Must match USART3_BAUD in ADEPCUR-HOVER's Inc/config.h. */
#define HOVER_UART_BAUD    115200u
/* Link considered down if no TM_HOVER_FB arrives within this window. The
 * hoverboard sends every 20 ms, so this tolerates ~10 lost frames. */
#define HOVER_LINK_TIMEOUT_MS 200u
/* TC_HOVER_BRIDGE: leave bridge mode (via reset) after this long with no bytes
 * from the ground side. The ESP32 never pauses that long mid-update. */
#define HOVER_BRIDGE_IDLE_MS  3000u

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
