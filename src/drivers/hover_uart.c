#include "drivers/hover_uart.h"

#include "task.h"

#include "board/config.h"
#include "board/mcu.h"
#include "board/pins.h"

static StreamBufferHandle_t s_rx_stream;
static StreamBufferHandle_t s_tx_stream;

void hover_uart_init(StreamBufferHandle_t rx_stream, StreamBufferHandle_t tx_stream)
{
    s_rx_stream = rx_stream;
    s_tx_stream = tx_stream;

#if defined(BOARD_BLUEPILL)
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;
    /* PA2 (TX) alternate push-pull; PA3 (RX) input with pull-up, so an unplugged
     * cable idles high (= UART idle) instead of producing garbage bytes. */
    pin_cfg(GPIOA, 2, PIN_AF_PP);
    GPIOA->BSRR = (1u << 3);
    pin_cfg(GPIOA, 3, PIN_IN_PULL);
#else
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

    /* PA2 (TX) and PA3 (RX) -> AF7, alternate-function mode. */
    GPIOA->MODER = (GPIOA->MODER & ~((3u << (2 * 2)) | (3u << (3 * 2)))) |
                   (2u << (2 * 2)) | (2u << (3 * 2));
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((0xFu << (2 * 4)) | (0xFu << (3 * 4)))) |
                    (7u << (2 * 4)) | (7u << (3 * 4));
    /* Pull-up on RX: an unplugged cable idles high (= UART idle) instead of
     * floating and producing garbage bytes. */
    GPIOA->PUPDR = (GPIOA->PUPDR & ~(3u << (3 * 2))) | (1u << (3 * 2));
#endif

    /* Baud rate (oversampling by 16): BRR = fCK / baud. */
    USART2->BRR = (APB1_CLK_HZ + (HOVER_UART_BAUD / 2u)) / HOVER_UART_BAUD;

    /* TX, RX, RX-not-empty interrupt, then enable. TXEIE is only set while
     * there is something queued (see hover_uart_write). */
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_UE;

    /* Numerically >= configMAX_SYSCALL_INTERRUPT_PRIORITY so the ISR may use
     * the FromISR APIs. Same level as USART1. */
    NVIC_SetPriority(USART2_IRQn, 6);
    NVIC_EnableIRQ(USART2_IRQn);
}

bool hover_uart_write(const uint8_t *data, size_t len)
{
    if (xStreamBufferSpacesAvailable(s_tx_stream) < len) {
        return false;
    }
    xStreamBufferSend(s_tx_stream, data, len, 0);
    /* Kick the transmitter. The ISR clears TXEIE with its own read-modify-write
     * of CR1, so mask interrupts around ours to keep the two from racing. */
    taskENTER_CRITICAL();
    USART2->CR1 |= USART_CR1_TXEIE;
    taskEXIT_CRITICAL();
    return true;
}

void USART2_IRQHandler(void)
{
    BaseType_t higher_woken = pdFALSE;
    uint32_t sr = USART2->SR;

    if (sr & (USART_SR_RXNE | USART_SR_ORE)) {
        /* Reading DR clears RXNE and (after reading SR above) ORE. */
        uint8_t b = (uint8_t)(USART2->DR & 0xFFu);
        xStreamBufferSendFromISR(s_rx_stream, &b, 1, &higher_woken);
    }

    if ((USART2->CR1 & USART_CR1_TXEIE) && (sr & USART_SR_TXE)) {
        uint8_t b;
        if (xStreamBufferReceiveFromISR(s_tx_stream, &b, 1, &higher_woken) == 1) {
            USART2->DR = b;
        } else {
            USART2->CR1 &= ~USART_CR1_TXEIE;   /* drained: stop interrupting */
        }
    }

    portYIELD_FROM_ISR(higher_woken);
}
