# Binarios para flashear (dist/)

Acá está el **firmware más reciente listo para flashear**, para que cualquiera
del equipo pueda actualizar la placa **sin compilar nada**.

## Archivos

- `rover-firmware.bin` — binario para flashear por USB DFU (el que casi siempre
  vas a usar).
- `rover-firmware.elf` — el mismo firmware, para ST-Link / debug.

## Cómo flashear (por USB, sin programador externo)

1. Necesitás `dfu-util` instalado (`sudo apt install dfu-util`).
2. Conectá la placa por USB y ponela en modo **DFU**: mantené apretado **BOOT0**,
   tocá **NRST** una vez, y soltá **BOOT0**.
3. Desde esta carpeta, ejecutá:

   ```bash
   dfu-util -a 0 -s 0x08000000:leave -D rover-firmware.bin
   ```

4. Al terminar, la placa arranca sola. El **LED (PC13) debe parpadear** a ~2 Hz:
   es la señal de que el firmware está corriendo.

## Referencia de comandos y telemetría

Está en el Documento de Interfaz: [`../doc/ROVER-ICD-v1.0.pdf`](../doc/ROVER-ICD-v1.0.pdf).

---

> Nota para desarrolladores: estos binarios se actualizan con
> `cmake --build build --target dist` y se commitean. Corresponden a la última
> versión commiteada del código.
