# EQ Perc v0.1: By Jezoar Martinez

**Estado:** el motor DSP está probado (`tests/test_dsp.cpp`). El plugin JUCE y la interfaz
todavía NO se han compilado ni probado en ningún DAW.

## Obtener el VST3 sin instalar nada
1. Crea una cuenta en github.com y un repositorio nuevo.
2. Sube TODO el contenido de esta carpeta, incluida la carpeta oculta `.github`
   (lo más fácil es con GitHub Desktop).
3. Abre la pestaña **Actions**, espera a que termine "Compilar EQ Perc" y descarga **EQ-Perc-Windows**.
4. Si falla, copia el mensaje de error y envíaselo a Claude.

## Compilar en tu PC
Instala Visual Studio 2022 (Desarrollo para escritorio con C++), CMake y Git:

    cmake -B build -A x64
    cmake --build build --config Release

## Instalar
Copia `EQ Perc.vst3` a `C:\Program Files\Common Files\VST3\` y vuelve a escanear plugins
en Ableton Live (Preferences > Plug-Ins) o FL Studio (Manage plugins > Find installed plugins).

## Uso
Doble clic en el gráfico: crear banda. Arrastrar: frecuencia/ganancia. Rueda: Q.
Clic derecho: tipo, pendiente, canal (Mid/Side, L/R), bypass, solo, dinámica, duplicar, eliminar.
Shift+clic: selección múltiple. Perillas: arrastrar, clic en el valor para escribirlo, doble clic para restaurar.

## Límites de esta versión
- 24 bandas (los DAW necesitan un número fijo de parámetros para automatizar).
- Pre/Post OFF muestra la entrada; ON superpone también la salida.
- Sin Auto Gain. No hay tema visual alternativo. Las formas de curva se ajustan con tipo, pendiente y Q.

## Dónde modificar
- `Source/Eq.h`: filtros y dinámica
- `Source/PluginProcessor.cpp`: parámetros y cadena de audio
- `Source/PluginEditor.cpp`: interfaz (coordenadas de la imagen, 1672x941)
- `Source/Presets.h`: presets de fábrica
- `assets/make.py`: genera el fondo a partir de `referencia.png`

JUCE tiene su propia licencia: revísala antes de vender el plugin.
