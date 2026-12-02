# Mega Man Xtreme DS · documentación técnica

## Base y archivos modificados

La base es mGBA 0.10.5. Este inventario se obtuvo comparando cada archivo
con el tarball original, ignorando diferencias de fin de línea.

| Archivo relativo a `mgba-0.10.5/` | Cambio |
| --- | --- |
| `src/core/core.c` | `mCorePreloadVFCB` limita cada lectura al espacio restante y termina al alcanzar el tamaño acordado. Esto protege el búfer fijo de ROM, incluso si el archivo contiene bytes adicionales. |
| `src/feature/gui/gui-runner.h` | Agrega el callback opcional `isPaused` y el indicador `disableSaveStates` a `mGUIRunner`. |
| `src/feature/gui/gui-config.c` | Oculta la configuración de guardado y carga automáticos de estados cuando el frontend los deshabilita. |
| `src/feature/gui/gui-runner.c` | Consulta `isPaused` en el bucle. Si está activo, vuelve a dibujar las pantallas sin avanzar el núcleo. Respeta `disableSaveStates` para omitir la carga al iniciar, el autoguardado de estados y las opciones manuales. |
| `src/platform/3ds/CMakeLists.txt` | Convierte las texturas del menú con Tex3DS y Raw2C. Ejecuta el empaquetador de recursos de Randomizer e incorpora QuickJS al ELF de 3DS. |
| `src/platform/3ds/ctru-heap.c` | Reduce la reserva fija de ROM de 32 MiB a 2 MiB. La ROM original ocupa 1 MiB y el Randomizer genera una de 2 MiB. El cambio libera memoria para la generación. |
| `src/platform/3ds/main.c` | Añade el selector, el menú táctil, la integración de memoria con Mega Man Xtreme, la pausa propia y la interfaz del Randomizer. |

Se añadieron cinco archivos bajo `src/platform/3ds/`. `embed-randomizer.mjs`
convierte módulos JavaScript y parches BPS en tablas estáticas.
`xtreme-randomizer.h` define las opciones, las paletas y la salida que
comparten la interfaz y el generador. `xtreme-randomizer.c` carga los
módulos, ejecuta la generación y escribe la ROM y su semilla.
`xtreme-selector-audio.c/.h` ejecutan el motor de audio original en un
núcleo de extracción y preparan el PCM que reproduce el selector.

Fuera de mGBA se incluyen QuickJS 2025-09-13 y los scripts de PC.
En QuickJS, `quickjs.c` usa las definiciones de asignación de memoria y la
ruta de zona horaria compatibles con 3DS. Las operaciones atómicas que
dependen de hilos del sistema se desactivan para este destino.

## Pantallas y entrada

- `main()` muestra **Jugar Vanilla** y **Randomizer**. Usa rectángulos
  compartidos para dibujar los botones y detectar el toque.
- `_drawFrame` presenta el juego arriba y llama al panel de inventario
  para la pantalla inferior. La barra táctil ocupa las filas 196–239.
  El panel usa texturas de `menu-assets/` compiladas en el ejecutable.
- `_running` procesa los toques y **Select**. El mapa que se envía al
  núcleo excluye Select. Mientras la emulación está pausada, el panel
  permanece activo.
- Los contadores de munición leen los dígitos de la ROM y los convierten a
  una textura reutilizable. La pantalla de Zero usa una barra de 28
  segmentos y los Sub-Tanks muestran su carga con un relleno amarillo.
- La pantalla de generación utiliza una animación de X que corre sobre
  la barra. La animación expresa actividad y no un porcentaje medido.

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

1. La interfaz recoge siete opciones, un modo de equipo inicial y nueve
   paletas RGB555. **Custom → Mod** guarda las 16 selecciones como una
   máscara y el generador las convierte en los IDs de las tablas del
   proyecto original.
2. El hilo principal abre `vanilla.gbc` y valida su tamaño. El hilo de
   trabajo recibe el búfer y ejecuta QuickJS. La preparación aplica el
   parche BPS correspondiente y valida la ROM de entrada mediante CRC.
3. El generador original produce una semilla MXT2, valida la progresión y
   escribe recompensas, opciones y paletas en una ROM de salida.
4. Al terminar, el hilo principal guarda `mxt-<id>.gbc` y
   `mxt-<id>.txt`. El aviso **ROM generada** aparece después de guardar
   ambos archivos. **Jugar** abre la generación más reciente. La ROM
   importada `randomizer.gbc` sirve como alternativa.

La pantalla de carga se dibuja antes de leer la ROM y sigue visible
mientras el hilo de generación trabaja. Los módulos de la edición 3DS
delegan CRC32 y la suma global de la ROM a código C.

El acceso a la SD permanece en el hilo principal. Durante la generación
el hilo de trabajo conserva un préstamo del búfer de entrada hasta cerrar
QuickJS. El emulador libera esos datos después de unir el hilo.
Cada ROM tiene su propio archivo de guardado normal según su nombre.

## Checkpoints visitados

El botón de puntos de la barra inferior aparece durante una fase. La barra muestra los puntos de reaparición de esa fase. El amarillo marca el actual, el blanco los visitados disponibles y el gris los que siguen bloqueados.

El menú lee la fase de `$D35F` y el checkpoint de `$D366`. El número de puntos procede de las tablas de reaparición en `1F:7498`. Al tocar un punto blanco, escribe el destino en `$D366`, suma una vida a `$D365` y marca la muerte con `$D3AC = $02`. El juego aplica su transición, descuenta esa vida y reaparece en el punto elegido.

Al llegar por primera vez a un punto, el emulador añade un byte al archivo `/3ds/xtreme-emulator/checkpoints-XXXXXXXX.bin`. El nombre usa el CRC32 de la ROM, así que Vanilla y las ROM de distintas semillas recuperan sus propios puntos. Una partida nueva con la misma ROM comparte el historial. El archivo contiene solo los puntos visitados.

## Diagnóstico y parche de recarga para Vanilla

- **Y** toma una captura PPM del juego. Mega Man Xtreme DS tiene desactivados los estados rápidos. Los archivos de estado previos quedan ignorados y el guardado normal del juego conserva su archivo `.sav`.
- `build-refill-patch.mjs` extrae la rutina de recarga del parche
  Randomizer y genera `Recarga-al-morir.bps`, un archivo obligatorio de la distribución para Vanilla. Adapta el hook
  para llenar las ocho armas y los Sub-Tanks adquiridos, conservando la
  energía de Zero y el descuento de vida. Se verificó ejecutando el hook
  en PyBoy.
- El CIA de prueba tiene Title ID `000400000E58D100`. El banner usa el
  logo entregado por el autor. Se verificó su estructura como paquete CIA.
  La instalación en la Old 2DS física sigue pendiente.

## Recursos para revisar antes de publicar

| Recurso compilado o empaquetado | Procedencia y revisión |
| --- | --- |
| `Fondo.png`, `encabezado-selector.png`, marcos, hojas de menú, iconos y configuraciones | Archivos editados en el proyecto. Confirmar el permiso sobre los elementos derivados de los gráficos originales del juego. |
| `x-corriendo.png` | Dos siluetas de capturas de movimiento del proyecto Randomizer. Confirmar permiso o sustituir el recurso para una release pública. |
| `logo-sigma.png` | Emblema del tracker de Randomizer, escalado y teñido en ejecución. Confirmar autorización de redistribución. |
| Banner e icono del menú HOME | Derivados del PNG proporcionado por el autor. Revisar los derechos de los elementos que incorpora el logo. El audio del banner es silencio generado. |
| Parches BPS de Randomizer y recarga | Verificar el contenido de las operaciones de copia y los bytes literales antes de la distribución. El código propio del parche y los recursos que este pueda incorporar requieren revisiones distintas. |

El análisis estructural de los BPS base encontró 18 234 bytes literales
en el parche estándar y 18 287 en el de textos de objetos. Este recuento
ayuda a delimitar la revisión, pero no determina el origen ni los
permisos de esos bytes.

Para el inventario de archivos que van a GitHub, consulta
[PUBLICACION.md](PUBLICACION.md).


## Música del selector

Al entrar al selector por primera vez, si falta el audio, el emulador lee
`/3ds/xtreme-emulator/vanilla.gbc` y verifica el CRC32 `3A4D94D5`.
Un núcleo de extracción de GBC ejecuta el comando `$1A` del banco `$04`
y actualiza el motor original una vez por VBlank. La rutina se instala
en HRAM y la ROM se abre en modo de solo lectura.

El emulador procesa varios fotogramas por iteración del selector y escribe
la pista en un archivo temporal. Tras capturar y cerrar correctamente
el bucle lo guarda como `/3ds/xtreme-emulator/tema-zero.pcm`, PCM estéreo
de 16 bits little-endian a 32 768 Hz. Los siguientes arranques reutilizan
ese archivo. Si el usuario inicia el juego durante la extracción, se
descarta el temporal y puede volver a intentarse al regresar al selector.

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
