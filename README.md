# JJAnamorphic Lens

*Anamorphic lens flares for OBS Studio: long blue streaks, ghosts and veiling glare, from the lights in your scene and from virtual lights off-screen.*

Filtro para **OBS Studio** que le da a cualquier escena el look de lente anamórfica del cine de ciencia ficción reciente: rayas horizontales largas y azules que salen de las luces, fantasmas ovalados de colores y un velo que lava la imagen cuando la luz pega de frente. Es un homenaje: JJA son solo tres letras.

Además de las luces que hay en la imagen, trae **luces virtuales**: luces que no están en la escena, como las linternas que se apuntan a la lente desde fuera de cuadro para que el destello cruce la toma. Así el efecto funciona aunque tu escena no tenga ninguna luz.

![Barrido: dos luces virtuales cruzan el cuadro con su raya azul, fantasmas ovalados y velo](images/sweep.jpg)

<sub>Captura de OBS sobre una escena de prueba: barrido con dos luces virtuales a la mitad. / Capture from OBS on a test scene: sweep with two virtual lights halfway through.</sub>

*[English below](#english)*

## Descarga e instalación

Descarga el último [release](https://github.com/hjmeneses/jjanamorphic-lens/releases/latest) (compilado para OBS 33):

- **Windows:** con OBS cerrado, descomprime el `.zip` en `C:\ProgramData\obs-studio\plugins`.
- **Ubuntu:** `sudo apt install ./jjanamorphic-lens-<versión>-x86_64-linux-gnu.deb`.
- **macOS:** instala el `.pkg` (compilado para macOS pero sin probar).

En la escena o fuente: **Filtros → + → JJAnamorphic Lens**. Ponlo en la escena completa (o en un grupo) para que los destellos cubran todo el cuadro; en una fuente sola quedan dentro de su tamaño.

## Cómo funciona

**Luces de la imagen.** Lo que pasa del umbral de brillo suelta su raya, resplandor, fantasmas y velo. Una raya que cruza media pantalla necesitaría leer cientos de píxeles por cada píxel; aquí se hace como en los motores de juegos, en varias pasadas a baja resolución:

1. **Brillo** (½ de resolución): solo lo que pasa del umbral, con una rodilla suave para que no haya borde duro.
2. **Raya** (¼ de ancho): 5 pasadas horizontales de 9 lecturas con paso 1, 3, 9, 27 y 81. Cada una cubre el hueco entre las lecturas de la siguiente, así la raya sale continua y llega a cruzar el cuadro con 45 lecturas.
3. **Resplandor** (⅛): desenfoque que da el bloom, los fantasmas (el reflejo de cada luz al otro lado del centro, con borde de colores) y el velo.

![Luces de la imagen: una barra y dos cuadros blancos sueltan rayas azules horizontales](images/image-lights.jpg)

**Luces virtuales.** Su posición, intensidad y parpadeo se calculan en el plugin cada cuadro, y el shader dibuja su raya, núcleo, fantasmas ovalados y velo sin leer la imagen. Por eso pueden estar fuera del cuadro y meter su raya desde el borde. Hay cuatro modos:

| Modo | Qué hace |
|---|---|
| Apagadas | Solo las luces de la imagen |
| Barrido | Las luces cruzan el cuadro de izquierda a derecha, en bucle o con *Progreso* (desde el dock, como una secuencia) |
| Linternas al azar | Entran por un lado a una altura al azar, cruzan en 0.6–1.6 s y se apagan, tantas veces por minuto como pidas |
| Fija | Se queda donde la pongas, también fuera del cuadro |

![Luz fija fuera de cuadro a la derecha: su raya entra desde el borde, con fantasmas de colores](images/offscreen.jpg)

## Propiedades

| Propiedad | Qué hace |
|---|---|
| **Luces de la imagen** | |
| Umbral de brillo / Suavidad del umbral | Qué tan brillante debe ser algo para soltar destello |
| Intensidad / Largo / Suavidad de la raya | La raya horizontal: cuánta luz, hasta dónde llega (% del ancho) y qué tan difusa |
| Color de la raya / Color de la luz original | 0 = todo del color de la raya (azul por defecto); 1 = conserva el color de cada luz |
| Resplandor / Fantasmas / Velo | Bloom alrededor de las luces, reflejos al otro lado del centro y cuánto lava la imagen |
| **Luces virtuales** | |
| Modo / Cantidad de luces | Ver la tabla de arriba; 1 a 3 luces |
| Reproducir en bucle / Duración / Progreso | Para el barrido, igual que los filtros de secuencia |
| Linternas por minuto | Para *Linternas al azar* |
| Posición X / Y | Dónde va la luz fija (fuera de 0–100 % = fuera de cuadro); Y también es la altura del barrido |
| Inclinación del barrido | El barrido sube o baja al cruzar |
| Intensidad / Color / Largo y grosor de la raya / Parpadeo | Cómo se ven las luces virtuales; el parpadeo imita una linterna en mano |

Con el [Shader Dock](https://github.com/hjmeneses/shader-dock) (o el [dock HTML](https://github.com/hjmeneses/obs-shader-dock)) el barrido se dispara con **Iniciar** como cualquier secuencia.

## Compilar

Con la [plantilla oficial de plugins de OBS](https://github.com/obsproject/obs-plugintemplate): `cmake --preset windows-x64` y `cmake --build build_x64 --config RelWithDebInfo`. El código está en `src/jjanamorphic-lens.c` y el efecto de GPU en `data/effects/jjanamorphic-lens.effect`.

## macOS y Linux

El plugin se compila en CI para macOS y Ubuntu con cada cambio. Su efecto de GPU se revisó sin abrir OBS con la misma traducción a GLSL que hace OBS en macOS y Linux, compilando el resultado con glslang (el compilador de referencia de OpenGL), y con el compilador de Direct3D: compila en los dos. Se probó en OBS 33 real en Windows (Direct3D). Falta probarlo en una Mac y en Linux; si algo se ve distinto ahí, abre un issue.

En Linux, el `.deb` instala en `/usr`, donde busca plugins el OBS del PPA de Ubuntu (`ppa:obsproject/obs-studio`). El `.deb` de OBS que se publica en GitHub instala en `/usr/local` y no busca en `/usr`. Con ese OBS, enlaza `/usr/lib/x86_64-linux-gnu/obs-plugins/jjanamorphic-lens.so` en `/usr/local/lib/x86_64-linux-gnu/obs-plugins/` y `/usr/share/obs/obs-plugins/jjanamorphic-lens` en `/usr/local/share/obs/obs-plugins/`.

## Transparencia y uso de IA

Siguiendo las [directrices de recursos de OBS](https://obsproject.com/forum/resources/) y la [política de IA de OBS Studio](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **Asistencia de IA:** Este plugin se desarrolló con apoyo de asistentes de programación de IA para la implementación en C y del shader, las pruebas, el CI multiplataforma y la documentación, bajo dirección, revisión y pruebas del autor.
- **Verificación y pruebas:** Compilación en CI para Windows, macOS y Ubuntu, revisión del efecto para Direct3D y OpenGL, y pruebas en vivo en OBS Studio 33 en Windows (paquetes de macOS y Linux compilados pero sin probar en esos sistemas).

---

## English

A filter for **OBS Studio** that gives any scene the anamorphic lens look of recent sci-fi movies: long blue horizontal streaks coming off the lights, colored oval ghosts, and a veiling glare that washes the image when the light hits the lens. It's a tribute: JJA is just three letters.

Besides the lights in the image, it has **virtual lights**: lights that aren't in the scene, like flashlights pointed at the lens from off-screen so the flare crosses the shot. That way the effect works even if your scene has no lights at all.

### Install

Download the latest [release](https://github.com/hjmeneses/jjanamorphic-lens/releases/latest) (built for OBS 33):

- **Windows:** with OBS closed, unzip the `.zip` into `C:\ProgramData\obs-studio\plugins`.
- **Ubuntu:** `sudo apt install ./jjanamorphic-lens-<version>-x86_64-linux-gnu.deb`.
- **macOS:** install the `.pkg` (built for macOS but untested).

On the scene or source: **Filters → + → JJAnamorphic Lens**. Put it on the whole scene (or a group) so the flares cover the full frame; on a single source they stay inside its size.

### How it works

**Lights in the image.** Anything above the brightness threshold gets a streak, glow, ghosts and veil. A streak across half the screen would need hundreds of reads per pixel; here it's done the way game engines do it, in several low-resolution passes: a bright pass at ½ resolution with a soft knee, a streak at ¼ width built from 5 horizontal passes of 9 reads with steps 1, 3, 9, 27 and 81 (continuous, frame-wide, 45 reads), and a ⅛ glow that gives the bloom, the ghosts (each light mirrored across the center, with colored fringes) and the veil.

**Virtual lights.** Their position, intensity and flicker are computed in the plugin every frame, and the shader draws their streak, core, oval ghosts and veil without reading the image, so they can sit off-screen and push their streak in from the edge. Modes: **Off**, **Sweep** (crosses left to right, looping or driven by *Progress* from the dock like a sequence), **Random flashlights** (enter from one side at a random height, cross in 0.6–1.6 s and fade, as many per minute as you ask), and **Fixed** (stays where you put it, including off-screen).

### Properties

- **Lights in the image:** brightness threshold and softness; streak intensity, length (% of width) and softness; streak color and how much of each light's original color to keep; glow, ghosts and veiling glare.
- **Virtual lights:** mode and number of lights (1–3); loop / duration / progress for the sweep; flashlights per minute; position X / Y (outside 0–100 % = off-screen; Y is also the sweep height); sweep tilt; intensity, color, streak length and thickness, and flicker (like a hand-held flashlight).

With [Shader Dock](https://github.com/hjmeneses/shader-dock) (or the [HTML dock](https://github.com/hjmeneses/obs-shader-dock)) the sweep starts with **Play** like any sequence.

### Build

With the [official OBS plugin template](https://github.com/obsproject/obs-plugintemplate): `cmake --preset windows-x64` and `cmake --build build_x64 --config RelWithDebInfo`.

### macOS and Linux

The plugin is built in CI for macOS and Ubuntu on every change. Its GPU effect was checked without opening OBS, using the same GLSL translation OBS performs on macOS and Linux and compiling the result with glslang (the OpenGL reference compiler), as well as with the Direct3D compiler: it compiles on both. It was tried in real OBS 33 on Windows (Direct3D). It still needs a try on a Mac and on Linux; if something looks different there, please open an issue.

On Linux, the `.deb` installs to `/usr`, where the OBS from the Ubuntu PPA (`ppa:obsproject/obs-studio`) looks for plugins. The OBS `.deb` published on GitHub installs to `/usr/local` and doesn't look in `/usr`. With that OBS, link `/usr/lib/x86_64-linux-gnu/obs-plugins/jjanamorphic-lens.so` into `/usr/local/lib/x86_64-linux-gnu/obs-plugins/` and `/usr/share/obs/obs-plugins/jjanamorphic-lens` into `/usr/local/share/obs/obs-plugins/`.

### Development Transparency & AI Disclosure

In compliance with the [OBS Project Resource Guidelines](https://obsproject.com/forum/resources/) and the [OBS AI/Machine Learning Policy](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **AI Assistance:** This plugin was developed with the assistance of AI coding tools for the C and shader implementation, tests, cross-platform CI, and documentation, under the author's direction, review, and testing.
- **Verification & Testing:** CI builds for Windows, macOS and Ubuntu, a Direct3D and OpenGL check of the effect, and live testing in OBS Studio 33 on Windows (macOS and Linux packages built but not tested on those systems).

## License

GPL-2.0, like OBS Studio.
