# Plan de autonomía — rover en un parque

Objetivo: que el rover ande solo en un parque con árboles y objetos en el piso.

## Principios (puntos clave)

1. **No copiar lo que ya se hizo.** Nada de ROS, Nav2, SLAM genérico ni frameworks
   pesados. Cada pieza es código propio, chico, hecho a medida de *este* rover y de
   *este* parque. Escribir software a medida ya no es caro (se escribe con IA), así
   que no hace falta adaptarse a herramientas genéricas: las herramientas se adaptan
   al rover.
2. **Sensores baratos, de a poco.** Sin RTK GPS ni lidar. Primero lo que ya tenemos
   (odometría del hoverboard, corriente de motor, cámara), después sensores de pocos
   dólares, y solo si hace falta.
3. **Datos primero.** Cada salida graba todo (comandos, odometría, corriente, IMU,
   imágenes). Los algoritmos se ajustan *offline* reproduciendo esas grabaciones en
   la PC; se le pasa la grabación a la IA, se mejora el código y se vuelve a probar.
   Iterar sobre datos reales es más rápido que adivinar en el campo.
4. **La seguridad es simple y está abajo.** El Blackpill frena solo ante cualquier
   duda, sin depender del "cerebro". El cerebro puede fallar; la capa de seguridad
   no.

## Ideas distintas a lo habitual

- **El pasto es el espacio libre.** En un parque, lo que no es pasto es un obstáculo
  (tronco, banco, mochila, persona) o un camino. En vez de medir distancias con un
  lidar, la cámara clasifica cada zona de la imagen como "pasto / no pasto": se
  avanza por pasto y se frena ante lo demás. Funciona con una cámara barata.
- **Los árboles son el mapa.** Los troncos no se mueven y se ven desde lejos. El mapa
  del parque es solo una lista de troncos con su posición; el rover se ubica mirando
  en qué dirección ve cada uno y triangulando. No hace falta GPS de precisión.
- **Choque "sentido" gratis.** El hoverboard ya informa velocidad real y corriente.
  Si la rueda pide velocidad, no gira y la corriente sube, hay un obstáculo o el
  rover está trabado: es un paragolpes virtual que no cuesta nada.
- **Enseñar y repetir.** La primera autonomía no necesita mapa: manejás el recorrido
  una vez, el rover graba imágenes y odometría, y después lo repite corrigiéndose
  con lo que ve.
- **Un celular viejo como cerebro (a evaluar).** Ya trae cámara, IMU, brújula, GPS
  común (3–5 m, alcanza para saber en qué zona del parque está), batería y un
  procesador con aceleración para IA. Es más barato que una Raspberry + cámara + IMU,
  y ya existe la app Android (ADEPCUR-AND0) donde agregar el modo autónomo. Se
  conectaría al Blackpill por USB (el firmware ya tiene backend USB-CDC), no por
  WiFi, para evitar los cortes de ~600 ms medidos en `/diag`.

## Arquitectura

```
Cerebro (celular o placa chica)  — ve, se ubica, decide hacia dónde ir
        │ USB/UART, simpleprotocol: "velocidad v, giro w"
Blackpill — capa de seguridad: failsafe, paragolpes, vuelco, trabado, límites
        │ hover link
Hoverboard — control de velocidad de rueda, odometría, corriente
ESP32 — control manual, cámara, OTA (como hoy)
```

## Etapas

| # | Etapa | Sensores nuevos | Costo aprox. |
|---|-------|-----------------|--------------|
| 0 | **Seguridad**: detección de trabado/choque por corriente y velocidad (gratis), paragolpes con microswitches, corte por vuelco, parada de emergencia física | microswitches, IMU (MPU-6050 / BNO085) | USD 5–25 |
| 1 | **Caja negra**: telemetría a 20–50 Hz (odometría, corriente, IMU) y grabación de cada salida; herramienta en la PC para reproducirla y graficarla | — | 0 |
| 2 | **Comando de velocidad** (m/s y rad/s en vez de throttle) y calibración de rueda/trocha; medir deriva de odometría + IMU haciendo cuadrados | — | 0 |
| 3 | **Cerebro a bordo**: elegir celular o placa, conectarlo al Blackpill, modo autónomo en la app | celular viejo | 0 si hay uno |
| 4 | **Enseñar y repetir** un recorrido | cámara (la del cerebro) | 0 |
| 5 | **Pasto = libre**: clasificador pasto/no pasto, frenar y después esquivar; ToF al frente si la cámara no alcanza de cerca | VL53L1X opcional | USD 5–10 |
| 6 | **Mapa de árboles**: ubicarse por troncos, recorrer zonas y cubrir superficie | — | 0 |
| 7 | **Personas y perros**: detección en cámara → frenar | — | 0 |

Cada etapa se prueba primero en el patio, con supervisión y velocidad baja, antes del parque.

## Pendiente de definir

- Objetivo: cortar pasto (cubrir toda la superficie) o ir de un punto a otro.
- ¿Hay un celular Android viejo disponible para usar de cerebro?
- Tamaño del parque y si hay gente, chicos y perros (cambia cuánta seguridad exige la etapa 0 y la 7).
