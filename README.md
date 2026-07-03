# Firmware ROVER 2026

Firmware para la placa de control del ROVER, basada en un **STM32F411CE
("Blackpill")**. Procesa telecomandos y publica telemetría por UART, y controla
los dos pares de motores a través de un **L298N**.

> Documentación técnica y código en inglés; estas instrucciones en español.
> Proyecto hobby entre amigos 🙂

![Diagrama de bloques](./doc/assets/block-diagram.png)

## Qué hace

- **Telecomandos** (uplink): `LED_ON/OFF`, `ARM/DISARM`, `SET_THROTTLE(l, r)`.
- **Telemetría** (downlink, 1 Hz): OBT (segundos desde el arranque), estado del
  último comando, estado de armado y throttle de cada par.
- **Protocolo binario** compatible con
  [`nhorro/simpleprotocol`](https://github.com/nhorro/simpleprotocol) — se
  pueden reusar las herramientas de ground-control existentes. Detalle completo
  en [`doc/protocol.md`](./doc/protocol.md).
- **Arquitectura orientada a servicios** sobre **FreeRTOS**, pensada para
  agregar funciones a futuro (tacómetros + PID, IMU + Madgwick, batería, …).
  Ver [`doc/architecture.md`](./doc/architecture.md).

## Estructura del repo

```
lib/rover_core/   Núcleo independiente de hardware/RTOS (C11 puro, testeable en PC)
src/              Firmware del target: drivers a registro + FreeRTOS
  board/          reloj (96 MHz) y mapa de pines (config.h)
  drivers/        led, motor (L298N), uart (USART1 + ISR)
  app/            servicios (sys, motion) + tareas de FreeRTOS
  config/         FreeRTOSConfig.h
tests/            Tests unitarios del núcleo (se corren en la PC, no en el MCU)
cmake/            Toolchain arm-none-eabi
linker/           Linker script del STM32F411CE
doc/              Arquitectura y protocolo
```

## Requisitos

- **Firmware:** `arm-none-eabi-gcc` (recomendado 12+), `cmake` ≥ 3.20, y acceso a
  internet la primera vez (CMake baja FreeRTOS-Kernel y CMSIS con FetchContent).
- **Tests en PC:** `gcc`/`clang` y `cmake` (no hace falta el toolchain ARM).
- **Flasheo:** `st-flash` (ST-Link) o `dfu-util` (USB DFU con BOOT0).

## Compilar el firmware

```bash
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake
cmake --build build
```

Genera `build/rover-firmware.elf`, `.bin` y `.hex`, y muestra el uso de
flash/RAM al terminar.

### Flashear

Con ST-Link:

```bash
st-flash --reset write build/rover-firmware.bin 0x08000000
```

Con USB DFU (poné la placa en modo DFU: BOOT0 a 3V3 y reset):

```bash
dfu-util -a 0 -s 0x08000000:leave -D build/rover-firmware.bin
```

## Correr los tests (en la PC)

El núcleo (`lib/rover_core`) se testea de forma nativa, sin hardware:

```bash
cmake -S tests -B build-tests
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

Cubre el CRC/framing de `simpleprotocol`, el parser de comandos, el armado de
telemetría, el registry de servicios, la lógica de movimiento (armado,
saturación, failsafe) y el pipeline completo uplink → dispatch → downlink.

## Uso durante el desarrollo

1. Conectá `PA9 (TX)` y `PA10 (RX)` del STM32 a un adaptador USB-TTL (crossover:
   TX↔RX), a **115200 8N1**. En producción esos mismos pines van al ESP32.
2. Enviá telecomandos y leé la telemetría con las herramientas de
   `simpleprotocol` (o cualquier script que arme los frames de
   [`doc/protocol.md`](./doc/protocol.md)).
3. Secuencia típica: `LED_ON` (diagnóstico) → `ARM` → `SET_THROTTLE(l, r)`.
   Si no llegan comandos de throttle por 1 s, el failsafe frena los motores.

## Ground control y pruebas

En [`groundcontrol/`](./groundcontrol/) hay una herramienta en Python que se
conecta por serie, corre una **secuencia de prueba** y genera un **reporte +
CSV + gráficos**. Verifica todo desde la telemetría (LED, ARM, throttle), así
que **no hace falta el L298N ni las ruedas**: alcanza con la placa alimentada y
la UART conectada.

```bash
cd groundcontrol
python3 test_sequence.py --simulate                 # sin hardware (rover simulado)
python3 test_sequence.py --port /dev/ttyUSB0        # contra la placa real
```

La prueba estrella es una rampa de throttle de −1 a +1 que confirma que la
telemetría sigue al comando: es el mismo banco que vamos a reusar para validar
el PID de velocidad contra los tacómetros. Detalles en
[`groundcontrol/README.md`](./groundcontrol/README.md).

## Configuración

Casi todo lo específico de la placa está en
[`src/board/config.h`](./src/board/config.h): mapa de pines, reloj, baudrate,
frecuencia de PWM, ventana del failsafe y cadencias de las tareas.

## Estado

- ✅ Núcleo (`lib/rover_core`) implementado y **verificado con tests** en PC.
- ✅ Capa target (FreeRTOS + drivers a registro) implementada.
- ⚠️ La capa target todavía **no se compiló/flasheó en hardware** desde este
  entorno (falta toolchain ARM acá). Falta el primer `build` + prueba en la
  placa; ver notas en `doc/architecture.md`.

## Próximos pasos sugeridos

- Servicio de batería (ADC) y de odometría (tacómetros) + PID de velocidad.
- Backend de link por USB-CDC nativo (liberar la UART para el ESP32).
- Watchdog independiente (IWDG) además del failsafe de comunicaciones.
