#include "board/config.h"

#if LINK_AUX_USART3

#include "drivers/uart3.h"

#include "task.h"

#include "board/mcu.h"
#include "board/pins.h"

static StreamBufferHandle_t s_rx_stream;
static StreamBufferHandle_t s_tx_stream;

void uart3_init(StreamBufferHandle_t rx_stream, StreamBufferHandle_t tx_stream)
{
    s_rx_stream = rx_stream;
    s_tx_stream = tx_stream;

    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART3EN;
    (void)RCC->APB1ENR;
    /* Mapeo por defecto de USART3 (AFIO_MAPR USART3_REMAP = 00): TX = PB10,
     * RX = PB11. PB10 función alternativa push-pull; PB11 entrada con pull-up,
     * así una S3 apagada o sin cable deja la línea en reposo (alto) en vez de
     * meter basura. */
    pin_cfg(GPIOB, 10, PIN_AF_PP);
    GPIOB->BSRR = (1u << 11);
    pin_cfg(GPIOB, 11, PIN_IN_PULL);

    /* USART3 cuelga de APB1 (36 MHz con cristal, 32 MHz sin él). */
    USART3->BRR = (APB1_CLK_HZ + (UART3_BAUD / 2u)) / UART3_BAUD;
    USART3->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_UE;

    /* Misma prioridad que USART1/USART2 (>= configMAX_SYSCALL_INTERRUPT_PRIORITY,
     * puede usar las APIs FromISR). */
    NVIC_SetPriority(USART3_IRQn, 6);
    NVIC_EnableIRQ(USART3_IRQn);
}

bool uart3_write(const uint8_t *data, size_t len)
{
    if (xStreamBufferSpacesAvailable(s_tx_stream) < len) {
        return false;   /* frame entero o nada: nunca un frame cortado */
    }
    xStreamBufferSend(s_tx_stream, data, len, 0);
    /* La ISR apaga TXEIE con su propio read-modify-write de CR1. */
    taskENTER_CRITICAL();
    USART3->CR1 |= USART_CR1_TXEIE;
    taskEXIT_CRITICAL();
    return true;
}

void USART3_IRQHandler(void)
{
    BaseType_t higher_woken = pdFALSE;
    uint32_t sr = USART3->SR;

    if (sr & (USART_SR_RXNE | USART_SR_ORE)) {
        /* Leer DR limpia RXNE y (tras leer SR) ORE. */
        uint8_t b = (uint8_t)(USART3->DR & 0xFFu);
        xStreamBufferSendFromISR(s_rx_stream, &b, 1, &higher_woken);
    }

    if ((USART3->CR1 & USART_CR1_TXEIE) && (sr & USART_SR_TXE)) {
        uint8_t b;
        if (xStreamBufferReceiveFromISR(s_tx_stream, &b, 1, &higher_woken) == 1) {
            USART3->DR = b;
        } else {
            USART3->CR1 &= ~USART_CR1_TXEIE;   /* vacío: dejar de interrumpir */
        }
    }

    portYIELD_FROM_ISR(higher_woken);
}

#endif /* LINK_AUX_USART3 */
