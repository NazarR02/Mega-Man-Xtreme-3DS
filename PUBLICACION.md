# Publicación de Mega Man Xtreme DS

La primera release pública necesita una compilación reproducible, un
inventario de recursos con permiso de redistribución y una prueba de
instalación y arranque en la consola objetivo. El banner local usa el
logo entregado por el autor. El CIA de prueba ya está empaquetado.

## Archivos que van al repositorio

| Elemento | Qué incluir |
| --- | --- |
| Documentación | Incluir `README.md`, `docs.md` y esta guía. Usar `NOTAS-DE-RELEASE.md` como descripción de la versión. |
| mGBA 0.10.5 | El árbol fuente usado para compilar, con sus cambios y su licencia MPL 2.0. Incluye `main.c`, el adaptador `xtreme-randomizer.c/.h`, el empaquetador de módulos y la configuración de 3DS. |
| QuickJS 2025-09-13 | Las fuentes necesarias, las adaptaciones para 3DS y la licencia MIT. Mantener la versión fijada. |
| Mega Man Xtreme Randomizer | Fijar una versión o commit público del proyecto. La compilación necesita los nueve módulos que enumera `embed-randomizer.mjs` y los dos parches BPS. Si se incorporan copias al repositorio, incluir su licencia y revisar también los recursos contenidos en los parches. |
| Imágenes de la interfaz | Incluir solo los PNG que usa la compilación y que se puedan redistribuir. Registrar su origen y los cambios realizados. |
| Banner e icono | Incluir los PNG finales autorizados y el archivo de configuración del CIA con la identidad propia de la aplicación. |
| Preparación en PC | Incluir `prepare-randomizer.mjs` como alternativa para preparar o reproducir una semilla fuera de la consola. |

Se debe conservar cada licencia original. La raíz del repositorio
debería explicar qué licencia corresponde al código propio y cuáles son
las licencias de terceros.

### Revisión de recursos antes de publicar

Revisar los sprites de armas, armadura y Zero, la silueta de X de la
pantalla de carga, el emblema de Sigma, los gráficos del menú y el
contenido de los parches BPS. Para cada recurso, registrar el archivo
de origen, su licencia o permiso y si termina dentro del ejecutable.
Los recursos sin permiso confirmado deben sustituirse por arte
distribuible o cargarse desde los archivos del usuario, según
corresponda. Aplicar el mismo criterio al icono, al banner y al audio
que pueda acompañarlo.

### Archivos locales que se excluyen

- ROMs limpias o generadas, como `*.gb` y `*.gbc`, y archivos de
  partida o estados, como `*.sav` y `*.ss0`.
- `build/`, `build-3ds/`, `build-host/`, perfiles de Azahar y
  copias de SD virtual.
- Archivos intermedios como `*.elf`, `*.obj`, volcados, logs,
  cachés y binarios de herramientas locales.
- Mockups, imágenes de referencia, hojas antiguas y otros archivos
  de edición que no formen parte de la fuente publicada.

## Compilación

La compilación usa devkitPro con devkitARM, libctru, Citro3D y las
herramientas de 3DS, además de CMake, Make y Node.js. Desde la raíz del
proyecto, en un shell con `DEVKITPRO` configurado:

```sh
cmake -S mgba-0.10.5 -B build-3ds \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/mgba-0.10.5/src/platform/3ds/CMakeToolchain.txt" \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_QT=OFF -DBUILD_SDL=OFF -DBUILD_GL=OFF \
  -DUSE_PNG=OFF -DUSE_ZLIB=OFF \
  -DXTREME_RANDOMIZER_PROJECT="$PWD/randomizer"
cmake --build build-3ds --target mgba.elf
```

El script `empaquetado/crear-paquetes.ps1` recibe el ELF y las rutas de
Bannertool, MakeROM, Strip y 3DSXTool. Usa el icono, el banner y el RSF de
`empaquetado/` para generar los dos formatos con el mismo SMDH. El CIA
usa `000400000E58D100` como Title ID propio.

```powershell
./empaquetado/crear-paquetes.ps1 -Elf ./build-3ds/3ds/mgba.elf `
  -BannerTool bannertool -MakeRom makerom -Strip arm-none-eabi-strip `
  -ThreeDsxTool 3dsxtool -Output ./dist
```

## Archivos de GitHub Releases

| Archivo | Uso |
| --- | --- |
| `MegaManXtremeDS.3dsx` | Descarga directa para Homebrew Launcher.  |
| `MegaManXtremeDS.cia` | Instalador para el menú HOME, con icono y banner incluidos. Agregarlo tras verificar una instalación y un arranque. |
| `SHA256SUMS.txt` | Hashes de ambos paquetes y del parche BPS. |
| `Recarga-al-morir.bps` | Componente obligatorio de la release para Vanilla. Recarga armas y Sub-Tanks al perder una vida. |

La release debe explicar la ruta de `vanilla.gbc`, los cambios, los
requisitos y qué formatos o consolas se probaron. Se puede probar el
generador con una ROM propia, comparar una semilla MXT2 con la salida del
generador original y verificar que el CIA y el 3DSX abran ambos modos
en una Old 2DS. Las pruebas de Azahar se registran por separado.

## Solicitudes de inclusión

- **Universal Updater.** Publicar primero las descargas directas. El
  autor puede usar el formulario de alta de Universal-DB y presentar
  su solicitud en GitHub. Debe declarar el uso de IA en el proyecto y
  redactar personalmente la solicitud, según la política del catálogo.
  [Formulario](https://db.universal-team.net/app-request) ·
  [Reglas](https://github.com/Universal-Team/db/blob/master/CONTRIBUTING.md)
- **Forge Store.** Cuando exista una release pública, consultar con su
  mantenedor si procede una entrada en el catálogo curado. La aplicación
  también cuenta con búsqueda opcional en Universal-DB.
  [Repositorio de Forge Store](https://github.com/EstebanPdN/forge.store)
