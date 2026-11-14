#include "drivers/uart.h"

#include "board/config.h"
#include "board/mcu.h"
#include "board/pins.h"

static StreamBufferHandle_t s_rx_stream;

void uart_init(StreamBufferHandle_t rx_stream)
{
    s_rx_stream = rx_stream;

#if defined(BOARD_BLUEPILL)
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN | RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;
    /* PA9 (TX) alternate push-pull, PA10 (RX) input with pull-up. */
    pin_cfg(GPIOA, 9, PIN_AF_PP);
    GPIOA->BSRR = (1u << 10);
    pin_cfg(GPIOA, 10, PIN_IN_PULL);
#else
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;

    /* PA9 (TX) and PA10 (RX) -> AF7, alternate-function mode. */
    GPIOA->MODER = (GPIOA->MODER & ~((3u << (9 * 2)) | (3u << (10 * 2)))) |
                   (2u << (9 * 2)) | (2u << (10 * 2));
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~((0xFu << ((9 - 8) * 4)) | (0xFu << ((10 - 8) * 4)))) |
                    (7u << ((9 - 8) * 4)) | (7u << ((10 - 8) * 4));
#endif

    /* Baud rate (oversampling by 16): BRR = fCK / baud. */
    USART1->BRR = (APB2_CLK_HZ + (UART_BAUD / 2u)) / UART_BAUD;

    /* Enable TX, RX, RX-not-empty interrupt, then the USART. */
    USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_UE;

    /* Priority must be numerically >= configMAX_SYSCALL_INTERRUPT_PRIORITY so
     * the ISR may call FreeRTOS "FromISR" APIs. */
    NVIC_SetPriority(USART1_IRQn, 6);
    NVIC_EnableIRQ(USART1_IRQn);
}

void uart_write(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        while (!(USART1->SR & USART_SR_TXE)) {
        }
        USART1->DR = data[i];
    }
    /* wait for the last byte to leave the shift register */
    while (!(USART1->SR & USART_SR_TC)) {
    }
}

void USART1_IRQHandler(void)
{
    uint32_t sr = USART1->SR;
    if (sr & (USART_SR_RXNE | USART_SR_ORE)) {
        /* Reading DR clears RXNE and (after reading SR above) ORE. */
        uint8_t b = (uint8_t)(USART1->DR & 0xFFu);
        BaseType_t higher_woken = pdFALSE;
        xStreamBufferSendFromISR(s_rx_stream, &b, 1, &higher_woken);
        portYIELD_FROM_ISR(higher_woken);
    }
}
