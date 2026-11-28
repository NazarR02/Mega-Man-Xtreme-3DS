# Mega Man Xtreme DS

Aplicación homebrew para Nintendo 3DS y 2DS basada en mGBA. La pantalla
superior muestra el juego y la pantalla táctil permite cambiar de arma,
usar Sub-Tanks, consultar la armadura y activar habilidades de Zero.
En Randomizer también muestra las llaves obtenidas.

## Instalación

1. Descarga `MegaManXtremeDS.3dsx` de GitHub Releases y cópialo a una
   carpeta dentro de `/3ds/` en la SD. Si usas el menú HOME, puedes
   instalar `MegaManXtremeDS.cia` en una consola compatible con homebrew.
2. Coloca tu ROM limpia de Mega Man Xtreme (USA, Europe) para Game Boy
   Color con CRC32 `3A4D94D5` en `/3ds/xtreme-emulator/vanilla.gbc`.
3. Abre la aplicación. Para el audio, usa el componente DSP que suministra
   Homebrew Launcher o el archivo `/3ds/dspfirm.cdc` de tu consola.

Ambos formatos usan la misma carpeta de datos. La descarga se distribuye
sin la ROM. El selector extrae el tema de Zero de tu ROM en el primer uso
y lo guarda en la SD para las siguientes sesiones.

La distribución incluye el parche obligatorio `Recarga-al-morir.bps` para
Vanilla. El parche se aplica a una copia de la ROM compatible y recarga
armas y Sub-Tanks al perder una vida.

## Jugar

- **Vanilla** abre la ROM limpia.
- **Randomizer** permite configurar objetos, jefes, progresión, equipo inicial
  y paletas. **Generar** escribe la ROM y la semilla MXT2 en la SD. Cuando
  aparezca **ROM generada**, toca **Jugar**. Cada semilla generada usa su
  propio archivo de partida.
- **Select** pausa o reanuda la emulación. **X** vuelve al selector.
- El botón de **checkpoints** permite regresar a un punto visitado sin
  consumir una vida. El historial se conserva por ROM.
- El guardado normal usa archivos `.sav`. Los estados rápidos están
  desactivados.

## Autoría y créditos

Los gráficos de la interfaz están hechos a mano. El sistema de control
táctil se apoya en las modificaciones del juego que **NazarR02** realizó
personalmente para **Mega Man Xtreme Randomizer**. En Mega Man Xtreme DS,
la IA se utilizó únicamente como apoyo para modificar y compilar mGBA.

El código de [mGBA 0.10.5](mgba-0.10.5/LICENSE) conserva la licencia MPL 2.0.
[QuickJS](quickjs-2025-09-13/LICENSE) y
[Mega Man Xtreme Randomizer](randomizer/LICENSE) conservan sus licencias MIT.

La [documentación técnica](docs.md) describe los cambios en mGBA. La
[guía de compilación y publicación](PUBLICACION.md) incluye las dependencias
y el empaquetado.


## Aviso sobre los gráficos

Los sprites recreados para la interfaz se dibujaron a mano tomando como
referencia elementos de Mega Man Xtreme, sin extraer esos sprites de la
ROM. El [inventario de recursos](docs.md#recursos-para-revisar-antes-de-publicar)
documenta por separado los gráficos procedentes de otros materiales.

Mega Man Xtreme 3DS es un proyecto de fans independiente. Mega Man,
sus personajes y los diseños originales pertenecen a sus respectivos
titulares. El proyecto carece de afiliación con Capcom o Nintendo.
