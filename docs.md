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
| Colores y proyectiles | El cambio de arma, por toque o con los gatillos, espera a que los contadores de disparos de X `$D532` y `$D596` estén en cero. En mGBA, `_applyPlayerWeaponPalette` copia la paleta del banco 15 a `$D38D` y a la paleta OBJ de X. `_equipWeapon` escribe el selector del arma en `$D398`, que la rutina original consume para cargar los tiles y la paleta del proyectil. |
| Energía de armas | Los ocho pares empiezan en `$D36D`. Cada par guarda la energía y el indicador de desbloqueo. |
| Sub-Tanks | `$D368–$D36B` guarda los tanques. El bit 7 indica propiedad y los bits inferiores la carga. `_useTank` actualiza la vida, consume el tanque y reordena las cargas. |
| Armadura | `$D383` guarda los bits de casco, brazos, cuerpo y botas. Cada pieza se dibuja como una capa sobre la silueta. |
| Zero | `$D3A0` indica las habilidades, `$D37D` guarda la energía y `_useZeroSkill` cobra el coste y solicita el estado de ataque correspondiente. |
| Controles | Los gatillos consultan `$D3A9`, que guarda el modo elegido en **Option** del juego. En Simple, L y R envían el mismo input que Start para que el juego haga el dash. En Normal, L y R recorren las armas desbloqueadas y actualizan sus sprites y paletas con la misma ruta que el menú táctil. |
| Escape | En Vanilla requiere haber derrotado al jefe. En Randomizer permite salir con el jefe vivo, excepto en la fase introductoria. Si está permitido, escribe el motivo 3 en `$D3AC` y el juego procesa la salida. |
| Llaves | `$D3E2` y `$D3E3` contienen las llaves de jefes y Sigma. El color de cada jefe se lee de la tabla del menú de llaves de la ROM Randomizer. |

## Generación Randomizer

### Opciones del Randomizer

| Opción | Sí | No |
| --- | --- | --- |
| **Objetos** | Mezcla las recompensas de los lugares donde originalmente encuentras Heart Tanks, Sub-Tanks y habilidades de Zero. Las cápsulas de Zero pertenecen a este grupo. | Conserva las recompensas originales de esos lugares. Si ya empiezas con una recompensa, se sustituye por otra. |
| **Cápsulas** | Mezcla las cuatro cápsulas de armadura. Con **Recompensas de jefes** activado, sus recompensas se pueden intercambiar con las de otros grupos activados. | Conserva la pieza original de cada cápsula de armadura, salvo si ya la tienes como equipo inicial. |
| **Recompensas de jefes** | Mezcla las armas y las recompensas de los jefes con las ubicaciones habilitadas por **Objetos** y **Cápsulas**. Puedes encontrar un arma en una fase y recibir una pieza de armadura al derrotar a un jefe. | Mantiene las armas de jefe como recompensas de combate. El generador sigue barajando qué arma entrega cada jefe. |
| **Jefes bloqueados** | Reparte ocho llaves por las fases y exige la llave correspondiente para combatir a cada Maverick. | Empiezas con las ocho llaves de los Mavericks y puedes combatirlos sin buscarlas. Las dos llaves de Sigma se siguen buscando en ambos ajustes. |
| **Progresión completa** | Valida que puedas visitar todas las ubicaciones de recompensas, derrotar a los ocho Mavericks y conseguir toda la armadura. Si activas **Jefes bloqueados**, también comprueba que puedas obtener sus ocho llaves. | Valida que puedas llegar al final, con las dos llaves de Sigma y al menos un arma de jefe. Si aleatorizas debilidades, también comprueba que puedas obtener el arma efectiva contra Sigma. |
| **Textos de objetos** | Muestra un aviso al obtener una recompensa para identificar lo que acabas de conseguir. | Desactiva los avisos añadidos por el Randomizer. La distribución de recompensas sigue las demás opciones. |
| **Debilidades de jefes** | Reasigna las debilidades de los ocho Mavericks y de Sigma, ajusta el daño y puede cambiar la reacción especial de varios jefes al impacto. La validación reserva un Maverick que puedes combatir con el X-Buster. | Usa las debilidades originales de esos jefes. |

**Objetos**, **Cápsulas** y **Recompensas de jefes** vienen activadas al abrir la aplicación.

### Equipo inicial

| Modo | Con qué empiezas |
| --- | --- |
| **Ninguno** | X-Buster y el equipo base. El generador vuelve a intentar la distribución si la progresión requiere equipo adicional. |
| **Normal** | Dos recompensas al azar del grupo de piezas de armadura y armas. |
| **Generoso** | Cuatro recompensas al azar. La selección prioriza dos entre botas, casco, brazos, Speed Burner y Spin Wheel. |
| **Custom** | Toca **Mod** para elegir cualquiera de las cuatro piezas de armadura, ocho armas y cuatro habilidades de Zero. |

En **Normal**, **Generoso** y **Custom**, el generador puede añadir equipo inicial para resolver un bloqueo de progresión. Si desactivas **Jefes bloqueados**, también recibes las ocho llaves de los Mavericks, sea cual sea el modo de equipo.

### Paletas

Usa las flechas para elegir entre la paleta del X-Buster y las de las otras ocho armas. Toca un color y ajusta los deslizadores **Rojo**, **Verde** y **Azul**. La pantalla superior muestra la silueta de X con los cambios en los colores visibles. El primer color corresponde al índice transparente del sprite. **Restaurar paleta** recupera los colores originales de la paleta seleccionada.

### Crear y abrir una semilla

1. Elige las opciones, el equipo inicial y las paletas para la nueva semilla.
2. Toca **Generar**. La aplicación abre `vanilla.gbc`, comprueba su tamaño y CRC, y aplica el parche BPS correspondiente. QuickJS ejecuta la generación en segundo plano mientras ves la pantalla de carga.
3. El generador crea una semilla MXT2, valida la progresión y guarda las recompensas, opciones y paletas en `mxt-<id>.gbc`. El aviso **ROM generada** aparece cuando también queda guardado el código en `mxt-<id>.txt`.
4. Toca **Jugar** y selecciona una semilla. La lista marca la última jugada e incluye `randomizer.gbc` si copiaste esa ROM a la carpeta de la aplicación.

El hilo principal gestiona el acceso a la SD. QuickJS usa el búfer de entrada durante la generación y la aplicación lo libera cuando el hilo termina. Los módulos de 3DS calculan el CRC32 y la suma global de la ROM mediante código C.

Cada ROM usa un archivo `.sav` con el mismo nombre. Si confirmas **Borrar** en la lista, la aplicación elimina la ROM, el código de semilla y su partida. Los archivos de checkpoints y objetos desaparecen al borrar la última copia de esa ROM.

## Checkpoints visitados

Durante una fase, toca el botón de checkpoints en la barra inferior. El punto amarillo es el actual, los blancos son los visitados disponibles y los grises siguen bloqueados.

El menú lee la fase de `$D35F` y el checkpoint de `$D366`. El número de puntos procede de las tablas de reaparición en `1F:7498`. Al tocar un punto blanco, escribe el destino en `$D366`, suma una vida a `$D365` y marca la muerte con `$D3AC = $02`. El juego aplica su transición, descuenta esa vida y reaparece en el punto elegido.

Al llegar a un punto nuevo, el emulador añade un byte a `/3ds/xtreme-emulator/checkpoints-XXXXXXXX-slotN.bin`. El nombre identifica la ROM por su CRC32 y las ranuras visibles por un número del 1 al 3. La ranura temporal interna del juego queda fuera de esa numeración. Antes del primer guardado, los puntos se acumulan en memoria y pasan a la ranura elegida al guardar. Los historiales anteriores sin ranura se conservan en la SD porque el formato antiguo no permite asignarlos a una partida concreta.

`xtreme-slots.h` sigue el modo del juego en `$CFA1`, la ranura confirmada en `$CAE4` y los registros de SRAM del banco 32. Los registros de usuario ocupan tres bloques de 64 bytes y tienen un duplicado a partir de `$A100`. Se espera a que las dos copias coincidan antes de aplicar un cambio de guardado.

## Registro de objetos por fase

En Randomizer, resalta una fase en el selector del juego y toca el icono de lista en el espacio de checkpoints de la barra inferior. Toca el mismo icono para cerrar la lista y volver a **Armas**. Al elegir una fase en cualquiera de los dos modos, se abre **Armas** y el espacio vuelve a mostrar los checkpoints cuando están disponibles. La lista sigue la fase resaltada y muestra **?** por cada ubicación pendiente. Una ubicación puede mostrar varias recompensas si el generador las agrupó.

`xtreme-stage-log.h` reconoce los bucles de selección de fases del banco 11 y convierte la posición del cursor en el identificador de fase. El registro lee las recompensas de la semilla en el banco 3F y registra los eventos de recompensa de los bancos 1C, 1E y 37. El equipo inicial no desbloquea entradas del registro. Las cápsulas y jefes obtenidos con una versión anterior aparecen como **?** si el emulador todavía no tiene un evento registrado para ellos.

## Capturas, partidas y parche de recarga

- En mGBA, pulsa **Y** para guardar una captura PPM. Usa el guardado normal del juego para conservar tu partida en un archivo `.sav`. Los estados rápidos están desactivados.
- Si quieres activar la recarga en Vanilla, guarda [`Recarga-al-morir.bps`](https://github.com/NazarR02/Mega-Man-Xtreme-3DS/releases/latest/download/Recarga-al-morir.bps) junto a `vanilla.gbc`. Ambas ediciones lo aplican al iniciar Vanilla. La recarga afecta a las ocho armas y a los Sub-Tanks adquiridos. La energía de Zero y el descuento de vida siguen las reglas del juego.
- `xtreme-refill-patch.c` valida las sumas CRC32 del BPS, de la ROM base y del resultado antes de escribir los cambios en el búfer del emulador. Si el BPS falta, está dañado o corresponde a otra ROM, Vanilla carga el cartucho tal cual. También acepta una ROM ya parcheada. La ROM en la SD sigue disponible para generar semillas y la partida conserva el nombre `vanilla.sav`.
- Los CIA tienen identificadores separados. mGBA usa `000400000E58D100` y Gambatte usa `000400000E58D200`. Puedes instalar ambas ediciones en el menú HOME.

<a id="recursos-para-revisar-antes-de-publicar"></a>

## Recursos de la aplicación

| Recurso | Uso |
| --- | --- |
| `Fondo.png`, `encabezado-selector.png`, marcos, iconos y configuraciones | Texturas del selector y del menú táctil. |
| `x-corriendo.png` | Fotogramas de la animación que aparece durante la generación de una semilla. |
| `logo-sigma.png` | Emblema de Sigma en el panel de llaves del Randomizer de mGBA. |
| Banner e icono del menú HOME | Muestran el logo de Mega Man Xtreme DS. El banner es silencioso. |
| Parches BPS | El generador aplica su propio BPS a la ROM de entrada. Guarda `Recarga-al-morir.bps` junto a la ROM si quieres aplicar automáticamente la recarga en Vanilla. |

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
