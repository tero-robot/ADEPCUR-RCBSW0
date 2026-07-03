Firmware para ROVER (2026)
==========================

Este repositorio contiene el firmware para la placa de control basada en STM32F4 (Blackpill) de un ROVER como el que se muestra en el diagrama.

![Diagrama de bloques](./doc/assets/block-diagram.png)


El firmware se encarga de:

- Procesar comandos y enviar telemetría para control y reporte de estado del vehículo por UART. 
- Controlar la salida de cada par de motores a través del L298N.


Comandos
------------

- Comando de diagnóstico: LED_ON, LED_OFF.
- Armar / desarmar motores: ARM, DISARM.
- Establecer potencia de cada par: SET_THROTTLE(l,r). De -1.0 a 1.0.


Telemetría
----------

- OBT (On Board Time): contador que inicia en cero cuando inicia la placa y se incrementa cada 1 segundo.
- LAST_CMD_STATUS: estado de ejecución del último comando enviado (éxito/fallido y en caso de falla identificador del error)
- THROTTLE_L, THROTTLE_R: potencia de cada par.


Criterios de diseño
-------------------

- Mantener diseño modular, orientado a servicios, como para poder incorporar comandos, telemetrías, y funciones a futuro. Ejemplos: agregar tacómetros para control de velocidad con PID, IMU con filtro de Madwick, etc. Cada servicio debería poder:
    - Ejecutar su lazo de control
    - Reaccionar a comandos
    - Publicar su telemetría de estado.
- Considerar separar comandos recibidos (uplink) de enviados (downlink) para que los servicios puedan desentenderse de la lógica de validación de paquetes recibidos y del arbitraje para publicar telemetría.
- Considerar que durante el desarrollo en laptop, se usará la UART USB que es más cómoda, pero en producción se conectará a otra placa (por ejemplo una ESP32CAM) que hará de puente UART-WiFI, y puede ser útil liberar el USB para debugging.

