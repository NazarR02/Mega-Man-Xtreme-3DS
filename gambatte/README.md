# Mega Man Xtreme DS para Old 3DS y Old 2DS

Esta edición usa Gambatte para emular Game Boy Color. Mantiene el menú táctil para armas, Sub-Tanks, armadura, Zero, Escape y checkpoints, además del generador y selector de semillas del Randomizer.

## Instalación

Coloca el archivo `MegaManXtremeDS-Old2DS-Gambatte.3dsx` en una carpeta de `/3ds/` para abrirlo desde Homebrew Launcher. El archivo `MegaManXtremeDS-Old2DS-Gambatte.cia` se instala como aplicación del menú HOME. Su ID de título `000400000E58D200` permite tener instalada también la edición con mGBA.

Para generar semillas, coloca tu ROM limpia de Mega Man Xtreme (USA, Europe) con CRC32 `3A4D94D5` en `/3ds/xtreme-emulator/vanilla.gbc`. Las dos ediciones comparten esa carpeta y su historial de checkpoints por ROM. En **Randomizer → Jugar** puedes abrir una semilla, ver cuál jugaste por última vez y borrar su ROM, su código y su partida. Al borrar la última copia de una ROM se elimina también su historial de checkpoints.

La recarga al morir es opcional. Para activarla en Vanilla, guarda `Recarga-al-morir.bps` en esa misma carpeta. Gambatte lo aplica al cargar el juego y conserva la ROM limpia en la SD.

## Compilación

Desde la raíz del repositorio, en el entorno de devkitPro, instala el grupo `3ds-dev` y ten disponibles Node.js, Git, GNU Make, Bannertool y makerom. El script usa devkitARM, libctru, Citro2D, Citro3D, tex3ds, raw2c y 3dsxtool.

```sh
bash gambatte/build-3ds.sh
```

Si Bannertool y makerom están fuera de `PATH`, pasa sus rutas con las variables `BANNERTOOL` y `MAKEROM`. Los archivos instalables quedan en `gambatte/dist/`. La compilación genera las texturas y los datos del Randomizer a partir de los directorios `menu-assets/`, `empaquetado/`, `randomizer/`, `quickjs-2025-09-13/` y `mgba-0.10.5/` del mismo repositorio.

## Código y créditos

El núcleo vendorizado en `vendor/gambatte/` corresponde al commit `b14881d382d251c75dcf465ccc9e0f1e1bb39ca9` de [Gambatte Libretro](https://github.com/libretro/gambatte-libretro) y conserva su archivo [COPYING](vendor/gambatte/COPYING). La compilación aplica [el parche del núcleo](gambatte-display.patch) que permite actualizar los sprites y las paletas al cambiar de arma. El frontend, el manejo de RAM y los checkpoints están en este directorio. El código compartido del Randomizer y la lista de semillas están en `mgba-0.10.5/src/platform/3ds/`, con sus dependencias y licencias en el repositorio.

El logo y los gráficos de la interfaz corresponden al proyecto de NazarR02. Los créditos y el aviso sobre los gráficos se detallan en el [README principal](../README.md).
