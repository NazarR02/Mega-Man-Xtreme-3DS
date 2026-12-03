# Mega Man Xtreme DS

Juega Mega Man Xtreme en Nintendo 3DS y 2DS. Usa la pantalla táctil para
cambiar de arma, usar Sub-Tanks, consultar la armadura y activar habilidades
de Zero. En Randomizer también puedes consultar las llaves obtenidas.

## Descarga los CIA

Escanea el QR de la edición que quieras instalar o abre el enlace de descarga.

| mGBA · New 3DS | Gambatte · Old 3DS y Old 2DS |
| :---: | :---: |
| ![QR de descarga del CIA de mGBA](empaquetado/qr-mgba-cia.png) | ![QR de descarga del CIA de Gambatte](empaquetado/qr-gambatte-cia.png) |
| [Descargar CIA de mGBA](https://github.com/NazarR02/Mega-Man-Xtreme-3DS/releases/download/v0.1.2/MegaManXtremeDS.cia) | [Descargar CIA de Gambatte](https://github.com/NazarR02/Mega-Man-Xtreme-3DS/releases/download/gambatte-v0.1.1/MegaManXtremeDS-Old2DS-Gambatte.cia) |

Puedes instalar ambos CIA en la misma consola. Para abrir el juego desde
Homebrew Launcher, descarga el `.3dsx` de [mGBA](https://github.com/NazarR02/Mega-Man-Xtreme-3DS/releases/tag/v0.1.2)
o de [Gambatte](https://github.com/NazarR02/Mega-Man-Xtreme-3DS/releases/tag/gambatte-v0.1.1)
y cópialo a una carpeta dentro de `/3ds/` en la SD.

## Instalación

1. Instala el `.cia` para abrir el juego desde el menú HOME o inicia el `.3dsx`
   desde Homebrew Launcher.
2. Coloca tu ROM limpia de Mega Man Xtreme (USA, Europe) para Game Boy Color
   con CRC32 `3A4D94D5` en `/3ds/xtreme-emulator/vanilla.gbc`.
3. **Opcional.** Descarga [`Recarga-al-morir.bps`](https://github.com/NazarR02/Mega-Man-Xtreme-3DS/releases/latest/download/Recarga-al-morir.bps)
   y cópialo junto a `vanilla.gbc` en `/3ds/xtreme-emulator/`. Al elegir
   **Jugar Vanilla**, ambas ediciones aplican el parche en memoria para
   recargar armas y Sub-Tanks al perder una vida. Con la ROM limpia puedes
   jugar Vanilla con las reglas originales o generar semillas.
4. Para el audio, usa el componente DSP que suministra Homebrew Launcher
   o el archivo `/3ds/dspfirm.cdc` de tu consola.

Las dos ediciones usan la misma carpeta de datos. La edición con mGBA
extrae el tema de Zero de tu ROM en el primer uso y lo guarda en la SD.

## Jugar

- **Vanilla** abre la ROM de `vanilla.gbc`.
- En **Randomizer**, elige tus [opciones, equipo inicial y paletas](docs.md#opciones-del-randomizer).
  Toca **Generar** para guardar la ROM y la semilla MXT2 en la SD.
  Cuando aparezca **ROM generada**, toca **Jugar** y selecciona una semilla.
  La lista marca la última que jugaste. Si confirmas **Borrar**, también se
  elimina la partida y el historial de checkpoints y objetos de esa semilla.
- En Randomizer, resalta una fase en el selector del juego y toca el icono de lista
  en el espacio de checkpoints de la barra inferior.
  El registro muestra las recompensas recogidas y marca con **?** las que faltan.
- Los checkpoints visitados se guardan por ranura de partida. Si empiezas una
  partida nueva, se conservan durante la sesión hasta que guardes en una ranura.
- Pulsa **Select** para pausar o reanudar. Pulsa **X** para volver al selector.
- Elige **Normal** o **Simple** en el menú **Option** del juego o en su pestaña de ajustes táctil.
  En **Simple**, pulsa **L** o **R** para hacer dash. En **Normal**,
  **L** selecciona el arma anterior y **R** la siguiente.
- Espera a que desaparezcan los proyectiles de X antes de cambiar de arma con
  los gatillos o con la pantalla táctil.
- Al editar una paleta del Randomizer, la pantalla superior muestra los colores
  aplicados a la silueta de X en tiempo real.
- Usa el botón de **checkpoints** para regresar a un punto visitado sin
  perder una vida. Cada ROM conserva su historial.
- El guardado normal usa archivos `.sav`. Los estados rápidos están
  desactivados.

## Documentación y licencias

Consulta la [documentación técnica](docs.md) para ver cómo funcionan las
funciones del juego o la [guía de Gambatte](gambatte/README.md) para compilar
la edición de Old 3DS y Old 2DS desde las fuentes.

- [mGBA 0.10.5](mgba-0.10.5/LICENSE) · MPL 2.0
- [Gambatte](gambatte/vendor/gambatte/COPYING) · GNU GPL v2
- [QuickJS](quickjs-2025-09-13/LICENSE) y [Mega Man Xtreme Randomizer](randomizer/LICENSE) · MIT

## Aviso sobre los gráficos

Los sprites de la interfaz son recreaciones de elementos de Mega Man Xtreme
independientes de los recursos de la ROM. Consulta los
[recursos de la aplicación](docs.md#recursos-de-la-aplicación).

Mega Man Xtreme 3DS es un proyecto de fans independiente. Mega Man,
sus personajes y los diseños originales pertenecen a sus respectivos
titulares. El proyecto carece de afiliación con Capcom o Nintendo.
