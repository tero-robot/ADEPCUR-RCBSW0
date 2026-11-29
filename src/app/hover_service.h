#ifndef APP_HOVER_SERVICE_H
#define APP_HOVER_SERVICE_H

#include "rover_core/service.h"

/**
 * Hover service (USE_HOVERBOARD builds): the actuator for the hoverboard ESC.
 *
 *   tick:     drain USART2 RX into hover_link (TM_HOVER_FB), then send
 *             TC_HOVER_DRIVE with motion_service's gated outputs. Sent every
 *             CONTROL_TICK_MS, or immediately when the command changes.
 *   publish:  hoverboard fields appended to TM_STATE (see protocol.md).
 *   commands: TC_HOVER_BRIDGE (see below).
 *
 * Must be registered AFTER motion_service so each tick sends outputs computed
 * in that same tick (registry ticks in registration order).
 */
service_t *hover_service(void);

/*
 * Bridge mode (TC_HOVER_BRIDGE): while active, the control task skips normal
 * work and calls hover_service_bridge_pump() instead, which shovels raw bytes
 * ground RX -> hoverboard UART and hoverboard UART -> ground TX. Used to update
 * the hoverboard's firmware from the ESP32 through the Blackpill. After
 * HOVER_BRIDGE_IDLE_MS without ground bytes the chip resets to normal operation.
 */
#include <stdbool.h>
#include "FreeRTOS.h"
#include "stream_buffer.h"

bool hover_service_bridge_active(void);
/** Escribe hacia tierra por el link que pidió el bridge (USART1 o USART3).
 *  Devuelve false si no entró (se reintenta). */
typedef bool (*hover_ground_write_t)(const uint8_t *data, size_t len);
void hover_service_bridge_pump(StreamBufferHandle_t ground_rx, hover_ground_write_t ground_write);

#endif /* APP_HOVER_SERVICE_H */
