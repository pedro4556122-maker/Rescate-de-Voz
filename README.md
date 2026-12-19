# Rescate de Voz (VST3)

Plugin VST3 para REAPER (y cualquier DAW que use VST3) que toma una voz **saturada o distorsionada**
(por ejemplo, por Decapitator u otro saturador), la **repara en lo posible y la aclara**.
Incluye perillas de **Cuerpo** y **Saturación**, y botones de Modo, Anti-siseo y Bypass.

Funciona en mono y estéreo, y es compatible con Windows y macOS.

---

## Qué hace cada control

| Control | Qué hace |
|---|---|
| **Entrada** | Ganancia de entrada (−24 a +24 dB). Importa sobre todo para la Saturación. |
| **Reparar** | Expansor de picos que deshace parcialmente una saturación suave (tipo *tanh*, tape, Decapitator). Funciona igual a cualquier nivel de volumen. Sube hasta que la voz deje de sonar "apretada"; si te pasas, suena abierta y áspera. |
| **Limpiar** | Quita aspereza: corte dinámico en 2.5–6 kHz, corte suave fijo en 3.8 kHz y filtro de agudos "arenosos" (20 kHz → 11 kHz). |
| **Claridad** | Quita turbiedad (300 Hz), suma presencia (2.2 kHz) y aire (10 kHz). |
| **Cuerpo** | Sube los graves (shelf en 240 Hz, hasta +6 dB) y le añade armónicos graves para que la voz suene más llena. |
| **Saturación** | Saturación tipo cinta con sobremuestreo x2 (sin aliasing). Se aplica al final, después de reparar. |
| **Mezcla** | Mezcla entre voz original (0 %) y procesada (100 %). |
| **Salida** | Ganancia de salida (−24 a +24 dB). |
| **Modo** | *Suave / Normal / Fuerte*: multiplica la fuerza de Reparar y Limpiar (x0.6 / x1 / x1.5). |
| **Anti-siseo** | Reduce las "s" molestas (banda de 7.5 kHz). |
| **Bypass** | Desactiva el plugin. Es el mismo botón de bypass de REAPER. |

Ajustes de partida para una voz saturada con Decapitator: Modo *Normal*, Reparar 50–70 %,
Limpiar 30–40 %, Claridad 30 %, Cuerpo 20 %.
Para una voz delgada: Cuerpo entre 40 y 60 %.

## Lo que sí y lo que no puede hacer

Una distorsión no se puede "deshacer" por completo: cuando una voz se recorta mucho, esa información
ya se perdió. Este plugin **reduce** la distorsión y la aspereza y devuelve claridad; funciona mejor con
saturación suave que con recorte duro.

Pruebas automáticas con voces sintéticas (no con grabaciones reales, así que tu resultado puede variar):

- Un tono pasado por saturación *tanh*: Reparar bajó la distorsión armónica de −25 dB a −55 dB cuando
  se ajustó a la profundidad correcta (con Reparar al máximo se pasa y vuelve a distorsionar: ajusta de oído).
- Voz saturada suavemente: Reparar la acercó a la voz limpia entre 1.4 y 5.6 dB (SDR).
- Cuerpo: +4.4 dB en graves sin tocar los agudos. Saturación: sin aliasing apreciable (−99 dB).
- Latencia: 31 muestras (0.7 ms a 44.1 kHz); el plugin se la informa a REAPER para compensarla.

---

## Cómo obtener el plugin (compilándolo en GitHub, sin instalar nada)

No necesitas instalar compiladores: GitHub compila el plugin por ti en sus servidores.

1. Crea una cuenta gratuita en <https://github.com> y un repositorio nuevo (por ejemplo `rescate-de-voz`).
2. Sube **todo el contenido de esta carpeta** al repositorio. Incluye la carpeta oculta `.github`.
   - Por la web: *Add file → Upload files* y arrastra la carpeta. Si `.github` no aparece en el repositorio,
     crea el archivo a mano con *Add file → Create new file*, escribe `.github/workflows/build.yml` como nombre
     y pega el contenido del archivo `build.yml` incluido aquí.
   - O con Git:
     ```
     git init && git add . && git commit -m "Rescate de Voz"
     git branch -M main
     git remote add origin [https://github.com/TU_USUARIO/rescate-de-voz.git](https://github.com/TU_USUARIO/rescate-de-voz.git)
     git push -u origin main
     ```
3. Abre la pestaña **Actions** del repositorio. El flujo **Compilar VST3** empieza solo (tarda unos 10–15 minutos
   la primera vez porque descarga JUCE). También puedes lanzarlo con *Run workflow*.
4. Cuando termine con una marca verde, entra en esa ejecución y, abajo, en **Artifacts**, descarga
   `Rescate-de-Voz-VST3-Windows` (o `...-macOS`).

## Instalarlo en REAPER

**Windows:** descomprime el archivo descargado y copia la carpeta `Rescate de Voz.vst3` a
`C:\Program Files\Common Files\VST3\`.

**macOS:** descomprime `Rescate de Voz-macOS.zip` y copia `Rescate de Voz.vst3` a
`~/Library/Audio/Plug-Ins/VST3/`. Como no está firmado por Apple, si macOS lo bloquea abre Terminal y ejecuta:
`xattr -cr "$HOME/Library/Audio/Plug-Ins/VST3/Rescate de Voz.vst3"`

**En REAPER:** *Options → Preferences → Plug-ins → VST* y pulsa **Re-scan** (o *Clear cache and re-scan*).
Después, en la pista de la voz, abre *FX → Add* y busca **Rescate de Voz**. Colócalo **después** del
saturador que distorsionó la voz.

---

## Para desarrolladores

- `VoiceRescueDSP.h`: motor de audio, sin dependencias de JUCE.
- `PluginProcessor.*` y `PluginEditor.*`: plugin y interfaz (JUCE 8).
- `dsp_test.cpp`: pruebas del motor. Ejecutar:
  `g++ -O2 -std=c++17 dsp_test.cpp -o dsp_test && ./dsp_test`
- Compilar en local: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`.

**Licencia de JUCE:** el plugin usa JUCE, que es AGPLv3 o de pago. Para uso personal no hay problema;
si algún día lo distribuyes o lo vendes, tendrás que publicar el código bajo AGPLv3 o comprar una licencia de JUCE.