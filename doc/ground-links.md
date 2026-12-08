# Links de tierra: USART1 y USART3 (Blue Pill)

La Blue Pill (`-DBOARD=bluepill`) escucha telecomandos y publica telemetría por
**dos** UART a la vez, con el mismo protocolo (`simpleprotocol`, ver
[`protocol.md`](protocol.md)):

| UART | Pines Blue Pill | Del otro lado | Uso |
|---|---|---|---|
| USART1 | PA9 TX → / PA10 RX ← | ESP32-CAM (`ADEPCUR-ESP`) | link principal: comandos, TM, actualizaciones |
| USART3 | PB10 TX3 → / PB11 RX3 ← | ESP32-S3 "oído" (`ADEPCUR-ACUS`): S3 GPIO17 TX → PB11, S3 GPIO18 RX ← PB10 | comandos + TM |
| USART2 | PA2 / PA3 | hoverboard | link con el ESC, sin cambios ([`hover-link.md`](hover-link.md)) |

USART3: 115200 8N1, lógica de 3,3 V directa (sin adaptador de nivel), GND común.
PB11 tiene pull-up interno, así que con la S3 apagada o sin cable la línea
queda en reposo.

En el **Blackpill** USART3 no existe (el F411 tiene USART1/2/6): ahí sólo está
el link por USART1 (o USB-CDC). Lo decide `LINK_AUX_USART3` en `src/board/config.h`.

## Qué acepta cada link

- Los dos aceptan `TC_LED`, `TC_ARM`, `TC_SET_THROTTLE` con el mismo framing,
  y se despachan al mismo registry: un `TC_ARM` por un link vale para el otro.
- **La S3 manda (0.2.1):** mientras por USART3 llegan `TC_ARM` / `TC_SET_THROTTLE`
  (alguno en el último segundo), los mismos comandos por USART1 se descartan sin
  dejar rastro (`uplink_set_master`). La ESP32-CAM repite `TC_SET_THROTTLE 0 0`
  cada 100 ms aunque nadie maneje por ella y pisaba las órdenes de la S3: el
  rover andaba a los tirones. Un `TC_ARM 0` (desarmar) pasa siempre, venga de
  donde venga. Con la S3 callada 1 s, la cámara vuelve a poder manejar.
- **`TC_LINK_MASK` (0x04, u8; sólo desde USART3):** con 1, la placa ignora
  `TC_ARM(1)` y `TC_SET_THROTTLE` de USART1 aunque la S3 no esté manejando (la
  cámara como sensor y nada más); con 0 los vuelve a aceptar. Vence a los 3 s:
  la S3 lo repite cada segundo (parámetro `cam_ordenes` del oído). Desarmar pasa igual.
- **Sólo USART1** acepta `TC_BOOT_ENTER` (0x20) y `TC_HOVER_BRIDGE` (0x30). Por
  USART3 se rechazan con `last_cmd_status = 1` (comando desconocido): el
  bootloader de la Blue Pill y el bridge al hoverboard sólo hablan por USART1, y
  un `TC_BOOT_ENTER` desde la S3 dejaría la placa en un bootloader que no la oye.
- `TM_STATE` (1 Hz) sale idéntico por los dos. `last_cmd_status` es uno solo:
  el del último comando, venga de donde venga.

## Cómo está hecho

```
USART1 ISR → rx stream ─┐                      ┌→ decoder puerto 0 ─┐
                        ├→ tarea control ──────┤                    ├→ registry_dispatch
USART3 ISR → rx3 stream ┘   (único dueño)      └→ decoder puerto 1 ─┘   (filtro: sin 0x20/0x30)

downlink_publish → link_fanout ─┬→ tx stream  → tarea tx → USART1
                                └→ tx3 stream → ISR USART3 (TXEIE)
```

- Cada UART tiene su propio decodificador de frames (`uplink_feed_port`): los
  bytes de dos UART nunca se mezclan en un frame.
- Mismo diseño de un solo dueño y sin locks: cada ISR es la única que escribe su
  stream de RX; la tarea control es la única que los lee y la única que escribe
  los de TX. La USART3 no agrega tareas (TX por interrupción, como `hover_uart`).
- La tarea control espera bytes de USART1 hasta `CONTROL_TICK_MS` (20 ms) y
  después drena USART3 sin bloquear, así que un comando de la S3 se procesa con
  ≤ 20 ms de demora.
- TX: frame entero o nada por link. Si un link está trabado, se pierde su TM y
  el otro no se entera.

## Failsafe

No cambia: `SET_THROTTLE` de cualquiera de los dos links alimenta el mismo
`motion_control`. Si en `MOTION_FAILSAFE_MS` (1000 ms) no llega ningún
`SET_THROTTLE` válido por ningún link, las salidas van a cero (sigue armado).
Ojo: si los dos links mandan throttle a la vez, gana el último que llegó, y
mientras uno siga mandando el failsafe no salta aunque el otro se haya callado.
Coordinar entre la ESP32-CAM y la S3 quién maneja es cosa de ellas.

Código: `src/drivers/uart3.c`, `src/app/tasks.c`, `lib/rover_core/{uplink,link_fanout}.c`;
test de host: `tests/test_multilink.c`.
