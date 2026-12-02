# CristianVocalSuite

Plugin todo en uno para voz (macOS, AU + VST3):
- PITCH: autotune con tono/escala, Retune Speed y rango de voz, con indicador de nota.
- EQ: 8 bandas con analizador de espectro y nodos arrastrables (estilo Pro-Q).
- REVERB / DELAY: reverb con pre-delay y delay sincronizado al tempo de Logic (ping-pong).
- TIMING: mueve el inicio de cada frase a la rejilla del tempo (1/4, 1/8, 1/16).

Cadena: Input -> Timing -> Pitch -> EQ -> Delay -> Reverb -> Output.
Compila con GitHub Actions (pestana Actions). Instalacion: .component en
~/Library/Audio/Plug-Ins/Components/ (Logic) y .vst3 en ~/Library/Audio/Plug-Ins/VST3/.
