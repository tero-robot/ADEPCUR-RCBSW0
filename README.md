# Firmware ROVER 2026

Firmware para la placa de control del ROVER, basada en un **STM32F411CE
("Blackpill")**. Procesa telecomandos y publica telemetría por UART, y controla
los motores a través del **controlador del hoverboard** (firmware FOC
[`ADEPCUR-HOVER`](../ADEPCUR-HOVER), por USART2) o, como alternativa, de un **L298N**.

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
  drivers/        led, hover_uart (USART2), motor (L298N), uart (USART1), usb_cdc (TinyUSB)
  app/            servicios (sys, motion, hover) + tareas de FreeRTOS
  config/         FreeRTOSConfig.h y tusb_config.h
  usb/            descriptores USB-CDC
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

El transporte de comandos/telemetría se elige al compilar. Para desarrollo el
recomendado es **USB-CDC nativo**: usa el **mismo cable USB del flasheo**, no
requiere soldar nada y aparece como `/dev/ttyACM*`.

```bash
# USB-CDC (recomendado para desarrollo) -> /dev/ttyACM0
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -DUSE_USB_CDC=ON
cmake --build build
```

### Backend de motores

Por defecto (`-DUSE_HOVERBOARD=ON`) el Blackpill comanda la placa del hoverboard
por **USART2** (PA2 TX → RX del hover, PA3 RX ← TX del hover, GND; por defecto el
cable del sideboard derecho del hover, **sin** el pin de 15 V) con el mismo `simpleprotocol` + CRC-8 del enlace de tierra.
El hover tiene que correr `ADEPCUR-HOVER` compilado con
`make -e VARIANT=VARIANT_ADEPCUR`. Formato, seguridad y checklist de banco:
[`doc/hover-link.md`](./doc/hover-link.md).

Para el chasis viejo con L298N: `-DUSE_HOVERBOARD=OFF`.

> El backend USB-CDC (TinyUSB, se baja solo con FetchContent) está implementado
> pero **todavía no se probó en hardware**. El host debe abrir el puerto con DTR
> (pyserial, y por ende el asistente de `groundcontrol/`, lo hace por defecto).

Alternativa: **USART1** (el default si omitís el flag). Requiere soldar
`PA9/PA10` + un adaptador USB-TTL y aparece como `/dev/ttyUSB*`; en producción
esos pines van al ESP32.

```bash
# USART1 (adaptador USB-TTL) -> /dev/ttyUSB0
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake
cmake --build build
```

Cualquiera de los dos genera `build/rover-firmware.elf`, `.bin` y `.hex`, y
muestra el uso de flash/RAM al terminar.

### Flashear (USB DFU, sin programador externo)

Poné la placa en modo DFU (mantené **BOOT0**, tocá **NRST**, soltá **BOOT0**) y:

```bash
dfu-util -a 0 -s 0x08000000:leave -D build/rover-firmware.bin
```

Alternativa con ST-Link (además habilita debug por SWD):

```bash
st-flash --reset write build/rover-firmware.bin 0x08000000
```

### Blue Pill en lugar del Blackpill (`-DBOARD=bluepill`)

El mismo firmware compila para una **Blue Pill**: STM32F103C8T6 o clones como el
CKS32F103C8T6. Los pines son los mismos que en el Blackpill, así que no se recablea nada:

| Función | Pines |
|---|---|
| ESP32 | USART1, PA9/PA10 |
| ESP32-S3 ("oído") | USART3, PB10 (TX3) / PB11 (RX3) — sólo Blue Pill |
| Hoverboard | USART2, PA2/PA3 |
| LED | PC13 |

Por USART1 y USART3 entran los mismos telecomandos y sale el mismo `TM_STATE`
(cada UART con su decodificador); ver [`doc/ground-links.md`](doc/ground-links.md).

```bash
cmake -S . -B build-bluepill -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
      -DCMAKE_BUILD_TYPE=Release -DBOARD=bluepill
cmake --build build-bluepill     # ~27 KB de flash, ~15,9 KB de 20 KB de RAM
```

**Diferencias con el Blackpill:**
- **Reloj:** cristal de 8 MHz → 72 MHz. Si el cristal no arranca, sigue con el oscilador interno a 64 MHz; las UART se ajustan solas.
- **FreeRTOS:** usa 12 KB de heap, contra 32 KB en el Blackpill.
- **Lo que no está portado:** el backend L298N y el USB-CDC. Para la Blue Pill van siempre `USE_HOVERBOARD=ON` y USART1 (+ USART3 a la S3).
- **La app va en `0x08004200`, igual que en el Blackpill.** El bootloader es `ADEPCUR-BOOT/ports/bluepill`, y se presenta como "Blackpill". Por eso el actualizador del ESP (`/update/blackpill`) sirve sin cambios.
- **La primera grabación es con ST-Link:** el F103 no tiene DFU por USB. Ver `ADEPCUR-BOOT/README.md`.

### Verificar el enlace USB-CDC

Después de flashear el build con `-DUSE_USB_CDC=ON`, en `dmesg` debería aparecer
el puerto CDC (en lugar de los errores de enumeración `error -71` que da un
firmware sin stack USB):

```
usb X-Y: New USB device found, idVendor=cafe, idProduct=4001
usb X-Y: Product: ROVER STM32F411 CDC
cdc_acm X-Y:1.0: ttyACM0: USB ACM device
```

El **LED (PC13)** es el indicador de vida, independiente del enlace:

- **Parpadea a ~2 Hz** → arrancaron el reloj, el startup y el scheduler de
  FreeRTOS. Si además no llega telemetría, el problema está en el enlace, no en
  el firmware.
- **Apagado o congelado** → hubo un fault en el arranque (reloj / startup / USB);
  es el punto por donde empezar a debuggear (acá un ST-Link vale oro).
- Con el enlace andando, mandar `LED_ON` corta el parpadeo y lo deja fijo:
  confirma que el uplink funciona de punta a punta.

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

1. Conectá el enlace serie: lo más simple es compilar con `-DUSE_USB_CDC=ON` y
   usar el **mismo cable USB del flasheo** (`/dev/ttyACM*`), sin soldar nada.
   Alternativa: `PA9 (TX)`/`PA10 (RX)` a un adaptador USB-TTL (crossover TX↔RX,
   **115200 8N1**, `/dev/ttyUSB*`). En producción los pines de USART1 van al ESP32.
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
el enlace (USB-CDC o UART) conectado.

```bash
cd groundcontrol
python3 test_sequence.py --simulate                 # sin hardware (rover simulado)
python3 test_sequence.py --port /dev/ttyACM0        # placa real por USB-CDC
python3 test_sequence.py --port /dev/ttyUSB0        # placa real por USB-TTL (USART1)
```

La prueba estrella es una rampa de throttle de −1 a +1 que confirma que la
telemetría sigue al comando: es el mismo banco que vamos a reusar para validar
el PID de velocidad contra los tacómetros. Detalles en
[`groundcontrol/README.md`](./groundcontrol/README.md).

## Documentación

- [`doc/ICD.md`](./doc/ICD.md) — **Documento de Interfaz**: protocolo TC/TM,
  referencia de telecomandos y telemetría, y tutorial para agregar servicios.
- [`doc/architecture.md`](./doc/architecture.md) — arquitectura del firmware.
- [`doc/protocol.md`](./doc/protocol.md) — referencia rápida del protocolo (inglés).
- [`doc/hover-link.md`](./doc/hover-link.md) — enlace Blackpill ↔ placa del hoverboard (inglés).

Generar el ICD en PDF (requiere `pandoc` + un motor LaTeX como `pdflatex`):

```bash
make -C doc                 # genera doc/ROVER-ICD-v1.0.pdf
make -C doc VERSION=1.1     # otra versión / motor: PDF_ENGINE=xelatex
```

## Configuración

Casi todo lo específico de la placa está en
[`src/board/config.h`](./src/board/config.h): mapa de pines, reloj, baudrate,
frecuencia de PWM, ventana del failsafe y cadencias de las tareas.

## Estado

- ✅ Núcleo (`lib/rover_core`) implementado y **verificado con tests** en PC.
- ✅ Capa target (FreeRTOS + drivers a registro): **compila, flashea y arranca en
  la placa** (LED heartbeat confirmado).
- ⚠️ Falta validar el enlace de comunicación en hardware: el backend USART1
  necesita soldar pines + adaptador; el backend USB-CDC (`-DUSE_USB_CDC=ON`) está
  implementado pero **sin probar en hardware** todavía.

## Próximos pasos sugeridos

- Validar el enlace por USB-CDC en hardware (`/dev/ttyACM0`).
- Servicio de batería (ADC) y de odometría (tacómetros) + PID de velocidad.
- Watchdog independiente (IWDG) además del failsafe de comunicaciones.
