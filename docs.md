# Mega Man Xtreme DS · documentación técnica

## Núcleo mGBA

Esta edición utiliza mGBA 0.10.5. La [edición para Old 3DS y Old 2DS](gambatte/README.md) utiliza Gambatte.

| Archivo relativo a `mgba-0.10.5/` | Función |
| --- | --- |
| `src/core/core.c` | `mCorePreloadVFCB` limita cada lectura al espacio restante y termina al alcanzar el tamaño acordado. Esto protege el búfer fijo de ROM, incluso si el archivo contiene bytes adicionales. |
| `src/feature/gui/gui-runner.h` | Declara el callback opcional `isPaused` y el indicador `disableSaveStates` de `mGUIRunner`. |
| `src/feature/gui/gui-config.c` | Oculta la configuración de guardado y carga automáticos de estados cuando el frontend los deshabilita. |
| `src/feature/gui/gui-runner.c` | Consulta `isPaused` en el bucle. Si está activo, vuelve a dibujar las pantallas sin avanzar el núcleo. Respeta `disableSaveStates` para omitir la carga al iniciar, el autoguardado de estados y las opciones manuales. |
| `src/platform/3ds/CMakeLists.txt` | Convierte las texturas del menú con Tex3DS y Raw2C. Ejecuta el empaquetador de recursos de Randomizer e incorpora QuickJS al ELF de 3DS. |
| `src/platform/3ds/ctru-heap.c` | Reserva 2 MiB para cargar una ROM de 1 MiB en Vanilla o una de 2 MiB del Randomizer. |
| `src/platform/3ds/main.c` | Gestiona el selector, el menú táctil, el acceso a la memoria del juego, la pausa de la emulación y la interfaz del Randomizer. |

Los archivos de `src/platform/3ds/` incluyen estos componentes.

- `embed-randomizer.mjs` convierte los módulos JavaScript y los parches BPS en tablas estáticas.
- `xtreme-randomizer.c/.h` definen las opciones y paletas, ejecutan el generador y guardan la ROM y su semilla.
- `xtreme-seeds.c/.h` gestionan la lista de semillas, la marca de última jugada y el borrado de sus archivos.
- `xtreme-selector-audio.c/.h` ejecutan el motor de audio del juego en un núcleo de extracción y preparan el PCM del selector.

QuickJS 2025-09-13 ejecuta el generador. En 3DS, `quickjs.c` usa la asignación de memoria y la ruta de zona horaria compatibles con la consola. Las operaciones atómicas que dependen de hilos del sistema están desactivadas para este destino.

## Pantallas y entrada

- `main()` muestra **Jugar Vanilla** y **Randomizer**. Usa rectángulos
  compartidos para dibujar los botones y detectar el toque.
- `_drawFrame` presenta el juego arriba y llama al panel de inventario
  para la pantalla inferior. La barra táctil ocupa las filas 196–239.
  El panel usa texturas de `menu-assets/` compiladas en el ejecutable.
- Pulsa **Select** para pausar o reanudar la emulación. `_running` procesa ese botón en la aplicación y mantiene activo el panel táctil durante la pausa.
- Los contadores de munición leen los dígitos de la ROM y los convierten a
  una textura reutilizable. La pantalla de Zero usa una barra de 28
  segmentos y los Sub-Tanks muestran su carga con un relleno amarillo.
- La animación de X sobre la barra indica que la generación sigue en curso.

## Integración con el juego

`_gameRead` y `_gameWrite` acceden a la memoria de trabajo del juego.
El código del inventario se activa para el identificador de cartucho
BM6E. Estas direcciones corresponden a la revisión compatible.

| Función o dato | Implementación |
| --- | --- |
| Arma equipada | `_equipWeapon` escribe el ID en `$D395` y los parámetros de disparo que toma de las tablas del banco 18. |
| Colores y proyectiles | `_applyPlayerWeaponPalette` copia la paleta del banco 15 a `$D38D` y a la paleta OBJ de X. `_equipWeapon` escribe el selector del arma en `$D398`. Durante la fase, la rutina original consume esa solicitud y carga los tiles y la paleta del proyectil. |
| Energía de armas | Los ocho pares empiezan en `$D36D`. Cada par guarda la energía y el indicador de desbloqueo. |
| Sub-Tanks | `$D368–$D36B` guarda los tanques. El bit 7 indica propiedad y los bits inferiores la carga. `_useTank` actualiza la vida, consume el tanque y reordena las cargas. |
| Armadura | `$D383` guarda los bits de casco, brazos, cuerpo y botas. Cada pieza se dibuja como una capa sobre la silueta. |
| Zero | `$D3A0` indica las habilidades, `$D37D` guarda la energía y `_useZeroSkill` cobra el coste y solicita el estado de ataque correspondiente. |
| Configuración | El selector Normal/Simple lee y actualiza `$D3A9`. El propio juego habilita el dash con Start en modo Simple. |
| Escape | En Vanilla requiere haber derrotado al jefe. En Randomizer permite salir con el jefe vivo, excepto en la fase introductoria. Si está permitido, escribe el motivo 3 en `$D3AC` y el juego procesa la salida. |
| Llaves | `$D3E2` y `$D3E3` contienen las llaves de jefes y Sigma. El color de cada jefe se lee de la tabla del menú de llaves de la ROM Randomizer. |

## Generación Randomizer

1. Configura las siete opciones, el equipo inicial y las nueve paletas RGB555. **Custom → Mod** permite elegir 16 elementos, que el generador guarda en una máscara y convierte a los IDs del juego.
2. Toca **Generar**. La aplicación abre `vanilla.gbc`, comprueba su tamaño y CRC, y aplica el parche BPS correspondiente. QuickJS ejecuta la generación en segundo plano mientras ves la pantalla de carga.
3. El generador crea una semilla MXT2, valida la progresión y guarda las recompensas, opciones y paletas en `mxt-<id>.gbc`. El aviso **ROM generada** aparece cuando también queda guardado el código en `mxt-<id>.txt`.
4. Toca **Jugar** y selecciona una semilla. La lista marca la última jugada e incluye `randomizer.gbc` si copiaste esa ROM a la carpeta de la aplicación.

El hilo principal gestiona el acceso a la SD. QuickJS usa el búfer de entrada durante la generación y la aplicación lo libera cuando el hilo termina. Los módulos de 3DS calculan el CRC32 y la suma global de la ROM mediante código C.

Cada ROM usa un archivo `.sav` con el mismo nombre. Si confirmas **Borrar** en la lista, la aplicación elimina la ROM, el código de semilla y su partida. El historial de checkpoints desaparece cuando borras la última copia de esa ROM.

## Checkpoints visitados

Durante una fase, toca el botón de checkpoints en la barra inferior. El punto amarillo es el actual, los blancos son los visitados disponibles y los grises siguen bloqueados.

El menú lee la fase de `$D35F` y el checkpoint de `$D366`. El número de puntos procede de las tablas de reaparición en `1F:7498`. Al tocar un punto blanco, escribe el destino en `$D366`, suma una vida a `$D365` y marca la muerte con `$D3AC = $02`. El juego aplica su transición, descuenta esa vida y reaparece en el punto elegido.

Al llegar por primera vez a un punto, el emulador añade un byte al archivo `/3ds/xtreme-emulator/checkpoints-XXXXXXXX.bin`. El nombre usa el CRC32 de la ROM, así que Vanilla y las ROM de distintas semillas recuperan sus propios puntos. Una partida nueva con la misma ROM comparte el historial. El archivo contiene solo los puntos visitados.

## Capturas, partidas y parche de recarga

- En mGBA, pulsa **Y** para guardar una captura PPM. Usa el guardado normal del juego para conservar tu partida en un archivo `.sav`. Los estados rápidos están desactivados.
- Descarga `Recarga-al-morir.bps` desde la [release estable](https://github.com/NazarR02/Mega-Man-Xtreme-3DS/releases/latest) y aplícalo a una copia de la ROM compatible. Al perder una vida en Vanilla, el parche recarga las ocho armas y los Sub-Tanks adquiridos. La energía de Zero y el descuento de vida siguen las reglas del juego.
- Los CIA tienen identificadores separados. mGBA usa `000400000E58D100` y Gambatte usa `000400000E58D200`. Puedes instalar ambas ediciones en el menú HOME.

<a id="recursos-para-revisar-antes-de-publicar"></a>

## Recursos de la aplicación

| Recurso | Uso |
| --- | --- |
| `Fondo.png`, `encabezado-selector.png`, marcos, iconos y configuraciones | Texturas del selector y del menú táctil. |
| `x-corriendo.png` | Fotogramas de la animación que aparece durante la generación de una semilla. |
| `logo-sigma.png` | Emblema de Sigma en el panel de llaves del Randomizer de mGBA. |
| Banner e icono del menú HOME | Muestran el logo de Mega Man Xtreme DS. El banner es silencioso. |
| Parches BPS | El generador aplica un BPS a la ROM de entrada. `Recarga-al-morir.bps` se descarga por separado para Vanilla. |

## Música del selector

En mGBA, si falta el audio al abrir el selector, el emulador lee
`/3ds/xtreme-emulator/vanilla.gbc` y verifica el CRC32 `3A4D94D5`.
Un núcleo de extracción de GBC carga la rutina en HRAM, ejecuta el comando `$1A` del banco `$04` y actualiza el motor de audio una vez por VBlank. La ROM se abre en modo de solo lectura.

El emulador procesa varios fotogramas por iteración del selector y escribe
la pista en un archivo temporal. La pista completa queda en `/3ds/xtreme-emulator/tema-zero.pcm`, en PCM estéreo de 16 bits little-endian a 32 768 Hz. El selector reutiliza ese archivo al volver a abrirlo. Si inicias el juego durante la extracción, el emulador descarta el temporal y vuelve a intentar la extracción cuando regresas al selector.

La reproducción reutiliza los búferes de NDSP y lee en bloques desde la SD.
Se detiene al cambiar de pantalla o iniciar el juego. El selector sigue
funcionando en silencio si la extracción falla o falta una ROM compatible.

### Salida de audio NDSP

Si el selector muestra un código `Audio NDSP`, la inicialización del audio
falló. En consola, libctru usa `/3ds/dspfirm.cdc` de la SD o el componente
suministrado por Homebrew Launcher. En Azahar, comprueba este archivo en la
SD virtual del perfil que ejecuta el emulador.

El selector y el juego comparten cuatro búferes de NDSP. Al cambiar entre
ellos, el emulador limpia la cola y reinicia el índice antes de enviar audio.
