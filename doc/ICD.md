# Documento de Interfaz (ICD) - ROVER 2026

Este documento describe la **interfaz de comunicación** entre el ROVER (firmware
sobre STM32F411) y una estación de tierra (ground control). Cubre el protocolo,
la referencia de telecomandos, la telemetría, y un tutorial para extender el
sistema con nuevos servicios.

Está pensado como referencia estable para el grupo: cualquier herramienta que
respete lo que sigue puede comandar el rover y leer su estado.

## Control de versiones

| Versión | Fecha       | Firmware | Cambios                       | Autor  |
|--------:|-------------|----------|-------------------------------|--------|
| 1.0     | 2026-07-03  | 0.1.0    | Versión inicial del ICD.      | nhorro |

Documentos relacionados: `doc/protocol.md` (referencia rápida en inglés),
`doc/architecture.md` (arquitectura del firmware).

---

# 1. Protocolo de Telecomandos y Telemetría

## 1.1 Visión general

La comunicación es **binaria**, orientada a paquetes, y **full-duplex** sobre un
enlace serie (USB-CDC nativo durante el desarrollo, o USART1 hacia un puente
Wi-Fi ESP32 en producción). Hay dos flujos:

- **Uplink (telecomandos, TC):** de la estación de tierra al rover. Órdenes.
- **Downlink (telemetría, TM):** del rover a la estación de tierra. Estado.

El *framing* (delimitación de paquetes) es compatible con
[`nhorro/simpleprotocol`](https://github.com/nhorro/simpleprotocol), de modo que
se puede reutilizar el herramental de ground-control existente. El **contenido**
de cada paquete (opcodes y campos) es específico del rover y se define en este
documento.

## 1.2 Formato de trama (framing)

Cada paquete, en cualquier dirección, tiene esta estructura:

```
+-------+-------+-------+---------------+-------+------------+
| SYNC0 | SYNC1 |  LEN  |    PAYLOAD    | CRC8  | TERMINADOR |
| 0x40  | 0x3C  | 1..255|   LEN bytes   |  1B   |    0x0A    |
| '@'   | '<'   |       |               |       |    '\n'    |
+-------+-------+-------+---------------+-------+------------+
```

| Campo       | Tamaño     | Descripción                                        |
|-------------|------------|----------------------------------------------------|
| SYNC0/SYNC1 | 2 bytes    | Marca de inicio: `0x40 0x3C` (`@<`).               |
| LEN         | 1 byte     | Longitud del PAYLOAD en bytes (1 a 255).           |
| PAYLOAD     | LEN bytes  | Contenido de aplicación (opcode + campos).         |
| CRC8        | 1 byte     | Checksum, cubre **solo el PAYLOAD**.               |
| TERMINADOR  | 1 byte     | Fin de trama: `0x0A` (`\n`).                        |

- El tamaño total de la trama es `LEN + 5` bytes.
- Tamaño máximo de trama: 261 bytes (PAYLOAD de 255).

## 1.3 Checksum (CRC8)

- Algoritmo: **CRC-8/NRSC-5**.
- Polinomio `0x31`, valor inicial `0xFF`, sin reflexión de entrada/salida, sin
  XOR final. Se calcula MSB primero.
- Se computa **sobre el PAYLOAD únicamente** (no incluye sync, len ni
  terminador).
- Valor de verificación: el CRC8 de la cadena ASCII `"123456789"` es `0xF7`.

Pseudocódigo de referencia:

```
crc = 0xFF
para cada byte b del payload:
    crc = crc XOR b
    repetir 8 veces:
        si (crc AND 0x80): crc = (crc << 1) XOR 0x31
        si no:             crc = (crc << 1)
    crc = crc AND 0xFF
```

## 1.4 Codificación de campos

- Todos los enteros multi-byte van en **little-endian**.
- `payload[0]` es siempre el **opcode** (identificador del mensaje).
- `payload[1..]` son los campos específicos del opcode.

## 1.5 Escalado de throttle

La potencia de cada par de motores es un `float` en `[-1.0, +1.0]`. En el enlace
se transmite como `int16` en **mili-unidades**, es decir multiplicado por 1000:

- rango `-1000 .. +1000` (resolución 0.001),
- ejemplo: `+0.5 -> 500`, `-0.25 -> -250`.

## 1.6 Decodificador (máquina de estados)

El receptor implementa una máquina de 6 estados que resincroniza ante cualquier
error, de modo que ráfagas de basura nunca corrompen un comando:

```
IDLE --SYNC0--> SYNC1 --SYNC1--> LEN --len!=0--> PAYLOAD
   ^                                                 |
   |                                          (LEN bytes)
   |                                                 v
   +---- (terminador OK) <-- TERM <-- (CRC OK) <-- CRC
```

Cualquier fallo (sync inválido, LEN=0, CRC incorrecto o terminador incorrecto)
descarta la trama y vuelve a `IDLE` a buscar un nuevo `SYNC0`.

---

# 2. Referencia de Telecomandos (uplink)

Resumen:

| Opcode | Nombre             | Campos (después del opcode)          |
|-------:|--------------------|--------------------------------------|
| `0x01` | `TC_LED`           | `u8 estado`                          |
| `0x02` | `TC_ARM`           | `u8 estado`                          |
| `0x03` | `TC_SET_THROTTLE`  | `i16 izquierda`, `i16 derecha`       |

## 2.1 `TC_LED` (0x01) - LED de diagnóstico

**Propósito:** encender o apagar el LED de a bordo (PC13). Sirve para verificar
de forma visible que el uplink funciona: al recibir el comando, el LED deja de
parpadear (heartbeat) y queda fijo.

**Payload:**

| Offset | Tamaño | Campo   | Valores                     |
|-------:|-------:|---------|-----------------------------|
| 0      | 1      | opcode  | `0x01`                      |
| 1      | 1      | estado  | `0` = apagar, `1` = encender |

**Ejemplo (encender):** payload `01 01` -> trama `40 3C 02 01 01 <crc> 0A`.

**Respuesta:** `LAST_CMD_STATUS = OK`.

## 2.2 `TC_ARM` (0x02) - Armar / desarmar motores

**Propósito:** habilitar o inhabilitar la actuación de los motores. Con los
motores **desarmados**, todo `TC_SET_THROTTLE` se rechaza y las salidas valen 0.
Al desarmar, el throttle se pone en 0.

**Payload:**

| Offset | Tamaño | Campo   | Valores                      |
|-------:|-------:|---------|------------------------------|
| 0      | 1      | opcode  | `0x02`                       |
| 1      | 1      | estado  | `0` = desarmar, `1` = armar  |

**Ejemplo (armar):** payload `02 01` -> trama `40 3C 02 02 01 <crc> 0A`.

**Respuesta:** `OK`.

## 2.3 `TC_SET_THROTTLE` (0x03) - Potencia de cada par

**Propósito:** fijar la potencia del par izquierdo y derecho. Requiere estar
armado. Los valores fuera de rango se rechazan.

**Payload:**

| Offset | Tamaño | Campo       | Descripción                        |
|-------:|-------:|-------------|------------------------------------|
| 0      | 1      | opcode      | `0x03`                             |
| 1      | 2      | izquierda   | `i16`, mili-unidades `-1000..1000` |
| 3      | 2      | derecha     | `i16`, mili-unidades `-1000..1000` |

**Ejemplo (`izq=+0.5`, `der=-0.25`):** payload `03 F4 01 06 FF`
(`500 = 0x01F4`, `-250 = 0xFF06`) -> trama `40 3C 05 03 F4 01 06 FF <crc> 0A`.

**Respuestas posibles:** `OK`; `NOT_ARMED` si está desarmado; `RANGE` si algún
valor excede `±1000`; `ARGS` si el payload está incompleto.

> **Seguridad (failsafe):** si estando armado no llega ningún `TC_SET_THROTTLE`
> durante 1 s, el firmware pone el throttle en 0 (el rover queda armado, listo
> para retomar). Por eso, para mantener el vehículo en movimiento hay que
> **re-enviar** el setpoint periódicamente (p. ej. a 5 Hz).

## 2.4 Estados de ejecución (`LAST_CMD_STATUS`)

Cada telecomando produce un estado, reportado en la telemetría (campo `CMD`):

| Valor  | Nombre        | Significado                                  |
|-------:|---------------|----------------------------------------------|
| `0`    | `OK`          | Ejecutado con éxito.                         |
| `1`    | `UNKNOWN_CMD` | Opcode no reconocido por ningún servicio.    |
| `2`    | `ARGS`        | Argumentos faltantes o mal formados.         |
| `3`    | `RANGE`       | Argumento fuera de rango.                    |
| `4`    | `NOT_ARMED`   | Actuación con los motores desarmados.        |
| `5`    | `INTERNAL`    | Error interno inesperado.                    |
| `0xFF` | `NONE`        | Todavía no se ejecutó ningún comando.        |

---

# 3. Telemetría (downlink)

| Opcode | Nombre     | Cadencia |
|-------:|------------|----------|
| `0x80` | `TM_STATE` | 1 Hz     |

## 3.1 `TM_STATE` (0x80) - Estado consolidado

El rover emite una trama `TM_STATE` por segundo con el estado completo. El
payload combina campos de "housekeeping" (owner: el downlink) con los campos que
aporta cada servicio, en **orden de registración**.

**Payload (13 bytes, little-endian):**

| Offset | Tamaño | Campo             | Unidad / rango           | Origen           |
|-------:|-------:|-------------------|--------------------------|------------------|
| 0      | 1      | opcode            | `0x80`                   | downlink         |
| 1      | 4      | OBT               | `u32`, segundos desde boot | downlink       |
| 5      | 1      | last_cmd_status   | ver tabla 2.4            | downlink         |
| 6      | 1      | LED               | `0` / `1`                | `sys_service`    |
| 7      | 1      | ARM               | `0` / `1`                | `motion_service` |
| 8      | 1      | failsafe          | `0` / `1`                | `motion_service` |
| 9      | 2      | throttle_l        | `i16`, mili `-1000..1000`| `motion_service` |
| 11     | 2      | throttle_r        | `i16`, mili `-1000..1000`| `motion_service` |

**Significado de las variables:**

- **OBT** (On-Board Time): contador de segundos que arranca en 0 al energizar la
  placa. Que incremente confirma que el firmware está vivo.
- **last_cmd_status:** resultado del último telecomando ejecutado (tabla 2.4).
- **LED:** estado lógico comandado del LED de diagnóstico.
- **ARM:** `1` si los motores están armados.
- **failsafe:** `1` si el failsafe por pérdida de comunicación está activo (se
  dejó de recibir throttle y se frenó por seguridad).
- **throttle_l / throttle_r:** potencia aplicada a cada par (0 si desarmado).

**Ejemplo decodificado:** payload `80 2A 00 00 00 00 01 01 00 F4 01 06 FF` ->
`OBT=42 s`, `status=OK`, `LED=1`, `ARM=1`, `failsafe=0`, `throttle_l=+0.5`,
`throttle_r=-0.25`.

> Los campos son posicionales. **Agregar** telemetría se hace *añadiendo campos
> al final* (ver tutorial), de modo que un decodificador viejo que lee los
> primeros 13 bytes sigue funcionando.

---

# 4. Tutorial: agregar un servicio nuevo

Ejemplo completo: un **monitor de batería** que agrega un telecomando (fijar el
umbral de batería baja) y dos telemetrías (tensión y bandera de batería baja).

## 4.0 El modelo de servicios (recordatorio)

Un servicio implementa hasta cuatro *hooks* (`rover_core/service.h`):

| Hook         | Cuándo                         | Puede tocar            |
|--------------|--------------------------------|------------------------|
| `init`       | al arrancar                    | su estado, drivers     |
| `tick`       | en cada ciclo de control       | su estado, drivers     |
| `on_command` | ante un telecomando            | su estado, drivers     |
| `publish`    | al armar la telemetría         | el escritor de TM      |

El *registry* despacha comandos, corre los `tick` y arma la telemetría llamando
a todos los servicios registrados. Agregar una función = agregar un servicio.

## 4.1 Definir IDs y formato (`lib/rover_core/include/rover_core/protocol.h`)

Asignar el opcode del nuevo telecomando y documentar los nuevos campos de TM:

```c
/* Telecomando nuevo */
#define TC_BATT_SET_THRESHOLD 0x04  /* data: u16 umbral_mv (milivolts) */
```

Y extender el layout de `TM_STATE` **al final** (ver 4.5):

```
 13     2    voltage_mv (u16)   battery_service   -> tensión de batería en mV
 15     1    batt_flags (u8)    battery_service   -> bit0 = batería baja
```

El nuevo largo de payload de `TM_STATE` pasa a ser 16 bytes.

## 4.2 (Opcional) Lógica independiente de hardware

Si el servicio tiene lógica no trivial (filtros, PID, máquinas de estado),
conviene ponerla en `lib/rover_core/` para poder **testearla en la PC**, como
hace `motion_control`. Para este ejemplo la lógica es mínima y va directa en el
servicio.

## 4.3 Implementar el servicio (`src/app/battery_service.{h,c}`)

`battery_service.h`:

```c
#ifndef APP_BATTERY_SERVICE_H
#define APP_BATTERY_SERVICE_H
#include "rover_core/service.h"
service_t *battery_service(void);
#endif
```

`battery_service.c`:

```c
#include "app/battery_service.h"

#include "rover_core/command.h"
#include "rover_core/protocol.h"
#include "rover_core/status.h"
/* #include "drivers/adc.h"  // para la lectura real */

typedef struct {
    uint16_t voltage_mv;     /* última medición            */
    uint16_t threshold_mv;   /* umbral de batería baja     */
    uint32_t last_sample_ms;
} battery_state_t;

static battery_state_t s_batt;

/* Placeholder: reemplazar por una lectura real del ADC. */
static uint16_t battery_read_mv(void) { return 11100; }

static void batt_init(service_t *self) {
    (void)self;
    s_batt.voltage_mv = 0;
    s_batt.threshold_mv = 9900;   /* 3S ~3.3 V/celda */
    s_batt.last_sample_ms = 0;
}

static int batt_on_command(service_t *self, const command_t *cmd, uint32_t now_ms) {
    (void)self; (void)now_ms;
    if (cmd->opcode != TC_BATT_SET_THRESHOLD) {
        return ROVER_NOT_HANDLED;             /* no es nuestro: seguir buscando */
    }
    uint16_t mv;
    if (!command_read_u16(cmd, 0, &mv)) {
        return ROVER_ERR_ARGS;
    }
    s_batt.threshold_mv = mv;
    return ROVER_OK;
}

static void batt_tick(service_t *self, uint32_t now_ms) {
    (void)self;
    if (now_ms - s_batt.last_sample_ms >= 500) {  /* muestrear a 2 Hz */
        s_batt.voltage_mv = battery_read_mv();
        s_batt.last_sample_ms = now_ms;
    }
}

static void batt_publish(service_t *self, tlm_writer_t *w) {
    (void)self;
    uint8_t flags = (s_batt.voltage_mv < s_batt.threshold_mv) ? 0x01 : 0x00;
    tlm_put_u16(w, s_batt.voltage_mv);   /* debe respetar el orden del ICD */
    tlm_put_u8(w, flags);
}

service_t *battery_service(void) {
    static const service_vtable_t vt = {
        .init = batt_init, .tick = batt_tick,
        .on_command = batt_on_command, .publish = batt_publish,
    };
    static service_t svc = { .name = "battery", .vt = &vt, .state = &s_batt };
    return &svc;
}
```

## 4.4 Registrar el servicio (`src/app/tasks.c`)

Agregarlo al arreglo de servicios. El **orden importa**: los campos de TM salen
en orden de registración, así que lo agregamos **al final** para no correr los
offsets existentes.

```c
static service_t *s_services[3];   /* antes: [2] */
...
s_services[0] = sys_service();
s_services[1] = motion_service();
s_services[2] = battery_service();     /* nuevo, al final */
registry_init(&s_registry, s_services, 3);
registry_init_all(&s_registry);
```

No hace falta tocar nada más del firmware: el registry lo despacha solo.

## 4.5 Actualizar el ICD y la versión

1. Actualizar la tabla de `TM_STATE` (sección 3.1) con los nuevos campos.
2. Documentar `TC_BATT_SET_THRESHOLD` en la sección 2.
3. Incrementar `ROVER_FW_VERSION` en
   `lib/rover_core/include/rover_core/version.h`.
4. Agregar una fila a **Control de versiones** al principio de este documento.

## 4.6 Actualizar la estación de tierra (`groundcontrol/rover_protocol.py`)

Extender el parser de telemetría para leer los campos nuevos:

```python
# opcode(1) ya consumido; el resto:
_TM_STRUCT = struct.Struct("<IBBBBhhHB")   # + H voltage_mv, + B batt_flags

@dataclass
class TmState:
    obt: int; status: int; led: int; arm: int; failsafe: int
    throttle_l: float; throttle_r: float
    voltage_mv: int; batt_flags: int        # nuevos

def parse_tm(payload: bytes):
    if len(payload) < 1 + _TM_STRUCT.size or payload[0] != TM_STATE:
        return None
    (obt, status, led, arm, fs, l, r,
     voltage_mv, batt_flags) = _TM_STRUCT.unpack(payload[1:1 + _TM_STRUCT.size])
    return TmState(obt, status, led, arm, fs,
                   l / THROTTLE_SCALE, r / THROTTLE_SCALE,
                   voltage_mv, batt_flags)
```

Y para enviar el nuevo comando:

```python
def cmd_batt_set_threshold(mv: int) -> bytes:
    return bytes([0x04]) + struct.pack("<H", mv)
```

## 4.7 Probar

1. **En la PC:** `ctest` para el núcleo, y `python3 test_sequence.py --simulate`
   (agregando el manejo del nuevo comando al rover simulado si se quiere).
2. **En hardware:** compilar, flashear y correr `groundcontrol/` contra la placa;
   verificar que la tensión aparece en la telemetría y que el umbral responde al
   comando.

---

*Fin del documento.*
