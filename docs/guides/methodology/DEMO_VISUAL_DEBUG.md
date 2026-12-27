# Diseño de demos y depuración visual (lecciones)

> **Cambios de render**: antes de tocar Blitter, Copper, playfields, BOBs, sprites, display o beam-safety, aplica [RENDER_CHANGE_PROTOCOL.md](RENDER_CHANGE_PROTOCOL.md). Exige sonda mínima que falle antes del cambio, invariante de huella/haz, tests por capas y secuencia; una captura suelta o una respuesta de IA no son validación.

Reglas prácticas para que una demo **muestre claramente** lo que demuestra y para **cazarlo**
cuando no lo hace. Nace de la demo 112 (RoboCod): el efecto parecía funcionar en una captura
y estaba roto en plena animación (el fondo desaparecía al scrollear).

## 1. Cómo plantear una demo para que se entienda

- **Muestra TODAS las características de golpe y sin ambigüedad.** Si la demo es "fondo que
  scrollea lento tras un primer plano", se deben ver **las dos capas** y **el movimiento
  relativo** entre ellas en cualquier instante.
- **Separa con contraste.** Capas con **colores contrastados** (p. ej. FG cálido sobre BG frío)
  y **cobertura desigual** para que se distingan. Un patrón uniforme/busy oculta la frontera.
- **Objetos singulares para ver la evolución temporal.** Para validar **movimiento**, incluye
  **objetos de color único** (no un patrón uniforme/periódico) cuya trayectoria se siga frame a
  frame (a ojo y con el modelo de visión). Un patrón uniforme o de alta frecuencia da resultados
  **ambiguos**: no permite decidir si el algoritmo está bien. Además, un **marcador de color
  irrepetible** permite medir el paso exacto de forma determinista
  (`tools/vision-review/motion-check.py --track R,G,B`). Ejemplo: la demo 128 con bloques de
  colores distintos sobre fondo tenue.
- **Usa áreas amplias para el efecto protagonista.** Si la técnica es el fondo, deja que **domine**
  la imagen (como el RoboCod original: zonas grandes del plano de fondo). Si el FG tapa el 90%,
  el fondo no se aprecia.
- **Anima en los ejes que importan.** "Área mayor que la pantalla" ⇒ **movimiento en ese eje**
  (o rebote) para que se note; un scroll en un solo eje no lo demuestra.
- **Objetos reconocibles.** Mejor un motivo/forma legible (plataformas, un personaje) que un
  ruido de píxeles: comúnica la capacidad del chipset de un vistazo.
- **Lo especial, visible.** Si hay un truco (parallax, bitplane extra, raster colors), que se vea
  **sin explicación**; si solo se ve en el código, la demo falla.

## 2. Cómo depurar a nivel visual (no basta una captura)

- **Antes de capturar la demo, aísla el fallo en una sonda mínima.** Si el fallo no está reproducido fuera de la demo (postura/instante fijo, sin animación ni doble buffer si se puede), las capturas de la secuencia no te dirán la causa: estarás adivinando entre varias variables. Regla operativa: [AGENTS.md §1.17](../../../AGENTS.md); método: [DEMO_AND_DEBUG_LESSONS.md §4](DEMO_AND_DEBUG_LESSONS.md).
- **Captura una SECUENCIA, no un frame.** Muchos fallos (desaparición de contenido, costuras,
  cortes al envolver) solo ocurren en **ciertas fases** de la animación. Una captura suelta
  puede caer en un frame "bueno" y dar falso OK.
  - `run-demo.sh <demo> --sequence-frames N --sequence-interval-ms M`
  - Mira **frames tardíos** (rebotes, extremos del scroll), no solo el primero.
  - **Elige los instantes: cubre las transiciones internas.** Una rejilla uniforme puede caer siempre en la fase «cómoda». Captura además los puntos de cambio del efecto (primer frame tras el arranque, rebote/extremo del recorrido, envoltura o cruce del bucle, cambio de frame/paleta/modo, final de cada fase) y anota qué instante representa cada captura: la continuidad se rompe ahí. Si el runner no permite fijar el instante, añade una variable/fase de depuración o repite capturas hasta cubrirlo.
- **Inspecciona los frames tú mismo**, además de con visión artificial. La IA de visión
  **alucina y es amable**: con una pregunta genérica dirá "limpio y geométrico" aunque haya
  defectos.
- **Pregunta crítica y específica.** Pregunta por **defectos concretos** y por su **zona**
  ("¿hay huecos negros abajo? ¿tiles cortados? ¿costuras? ¿capas incoherentes? di el frame y la
  zona"). Comparar **frames consecutivos** ayuda ("¿qué cambia entre el 2 y el 3?").
  - `node tools/analyze/ollama-desc.mjs <dir_seq> <idx0,idx1,...> "<pregunta>"`
- **Histograma de color** para cazar paletas erróneas: `node out/tmp/fullcheck.mjs <png>`.
  Ejemplo real: un **teal `#007777`** delató que el "oscurecido" del grid no preservaba el tono.
- **Análisis de movimiento**: `analyze_frame_sequence.js --expect-animated` (la secuencia debe
  cambiar) y un `analyze-sequence.sh` propio que además compruebe **telemetría** (p. ej. la
  cámara avanza) leyendo `g_eng_run_status.detail`.
- **Analizador de captura propio** (`analyze-screenshot.sh` de la demo) cuando la paleta no
  encaja con el genérico (que exige overlay verde/amarillo/blanco).

### 2.1 Parpadeo/glitch: enfoque híbrido (determinista + visión)

Los modelos de visión son **poco fiables** en glitches **temporales** (parpadeo de 1–2 frames,
tearing, corrupción de copperlist) y **alucinan** coordenadas si se les pide buscarlos a ciegas.
El flujo fiable es de **dos capas**:

1. **Determinista** (`tools/vision-review/temporal-detect.py`, OpenCV): diferencia + *optical flow*
   (Farneback) + análisis por bloques. Localiza candidatos (`flicker`/`tearing`/`corruption`) y
   **descarta el movimiento coherente** (objetos/scroll). Es la **referencia**.
2. **Visión** (`flicker-check.mjs`, Ollama): solo sobre la **región candidata** con frames de
   referencia+contexto, con respuesta **estructurada** (sí/no + tipo + **zona relativa**, sin
   píxeles, + confianza). El modelo confirma/descarta una sospecha ya localizada.

Además, el **frame-diff determinista** (`out/tmp/framediff.cjs <seq>`) es la forma directa de
distinguir movimiento de glitch: cuenta píxeles cambiados y su bbox entre frames consecutivos. Si
una **zona estable** cambia erráticamente, es glitch; si solo cambian las zonas que se mueven, es
movimiento. Ante discrepancia con el modelo, prevalece el frame-diff. Modelo recomendado:
**Qwen3-VL** (evitar LLaVA clásico). Regla: nunca pedir coordenadas en píxeles al modelo.

## 3. Fallos típicos a buscar (checklist)

- **Huecos negros** donde debería haber contenido (fondo que "desaparece" en una zona/altura).
- **Contenido que solo está arriba/abajo** (indicio de que el ring/bitmap no cubre el rango).
- **Costuras o tiles cortados** al envolver (X/Y) o en los rebotes.
- **Incoherencia entre capas** (se mueven igual cuando deberían ir a distinta velocidad; o una
  se "arrastra").
- **Colores que cambian de tono** (paleta mal mapeada; contrastes que se pierden).
- **Artefactos del Blitter** en zona visible (contenido que no debería estar).
- **Frame estático** (la animación no avanza) o **parpadeo**.

## 4. Lección de la 112 (caso real)

- **Síntoma**: la captura inicial se veía bien; en un **frame tardío (011)** el **fondo
  desaparecía en la mitad inferior** (negro) al scrollear en Y.
- **Causa**: single-playfield de 5 planos: el **blit interleaved del FG escribe el plano de
  fondo a 0** y lo borra en las filas entrantes (el Blitter no salta un plano intermedio).
- **Fix correcto**: emitir el blit del FG **por-planos** (`bitplane_count = planes-1`), de modo
  que cubra solo los 4 planos del FG y **no pise el 5.º** (el plano RoboCod). Así se tiene el
  RoboCod **fiel de 5 planos** (ver `docs/reference/amiga/techniques/robocod-layered-scroll.md`).
  (Alternativa: DPF de 2 capas con bitmaps separados.)
- **Cómo se cazó**: secuencia + frame tardío (no la captura inicial) + pregunta crítica a
  Ollama + histograma de color. La pregunta genérica de Ollama NO lo detectó.

## 5. Lección de la 116 (caso real): el `verify-*` puede dar PASS con la imagen rota


- **Síntoma**: el port asm de `flatshade-convex` daba `verify-116` **PASS**
  (`balon convexo flat-shaded (15 tonos, 512x498)`) pero la imagen era un amasijo de bandas
  y triángulos. Señal de alarma: el balón C++ usa **7-8 tonos** y el roto **15** (más tonos,
  no "mejor": son regiones incoherentes).
- **Por qué el verify no lo cazó**: comprobaba cobertura, bbox, ratio de aspecto, centroide y
  `tonos >= 4`. Un relleno XOR desmadrado mantiene esos números dentro de rango.
  **Cobertura y nº de tonos no miden la forma.**
- **Cómo se cazó**: (1) mirar la captura y compararla con la referencia; (2) **Ollama**
  pidiendo anomalías concretas (devolvió banda horizontal, contorno desalineado, triángulos
  sueltos); (3) wireframe (`-DFLATSHADE_SKIP_FILL=1`) **al mismo ángulo**: si el objeto gira,
  hay que **congelar el ángulo** antes de comparar, o cada captura cae en otra fase y el diff
  no significa nada.
- **Gate añadido**: `verify-116` ahora exige **silueta convexa** (salto máximo del borde
  izquierdo/derecho entre filas consecutivas `< 0.08 · ancho`): balón correcto ~14 px, roto
  ~378 px. Un objeto convexo no puede dar saltos de contorno grandes.
- **Regla**: ante cualquier cambio de **render**, no fiar el resultado a `verify-*`; pasar
  **Ollama** (preguntando por anomalías concretas) o comparar con una referencia por fase
  (IoU + MAD). Y si el objeto se mueve, comparar **al mismo ángulo**.

## 5.1 Lección de la 080 (caso real): el eval describe el síntoma y nadie lo marca como defecto

- **Síntoma**: la sala 3D de la 080 se renderizó bien al principio y luego salió partida en triángulos/bandas (patrón en X). La evaluación de visión **no lo señaló como fallo**: ya en el primer eval describía «una ventana con un **triángulo verde** (pared izquierda), suelo marrón…» — el síntoma, leído como descripción. El agente (yo) tampoco lo contrastó con el `INTENT.md` («sala en tubo con paredes/suelo/techo»), y las validaciones de la demo comprobaban el **mecanismo** (contrato de desplazamiento de ventana con cámara congelada), no la corrección de la escena.
- **Por qué el flujo no lo cazó**: el eval canónico final (prompt único, sin pistas) **describe**; mirar contornos de objetos en movimiento no valida la **estructura**. La fase C (contraste contra la intención) del §6.4 existía como «depuración» pero no era obligatoria para declarar VERIFICADA.
- **Cómo se acotó y cerró**: (1) captura **estática** con la cámara congelada (`-DK080_PAN_FREEZE=0`, sin tearing) → rotura inequívoca; (2) **referencia CPU** de la misma escena en host (`fill_polygons_by_plane_cpu`) → túnel correcto ⇒ la geometría/proyección/paridad están bien y el problema está en el camino Blitter **o en su entrada**; (3) **bisección por commits con `git worktree`** (árbol aparte, sin tocar el de trabajo compartido): el commit original renderiza limpio y el commit que añadió `-O3` rompe; mismo código a `-O2` limpio ⇒ **miscompilación** (DT-038), no lógica. Arreglo: `DEMO_OPT=-O2` y verificación visual del túnel con patrón.
- **Reglas que quedan**: (a) el **pase C contra el `INTENT.md` es obligatorio** antes de VERIFICADA, y «triángulo/bandas» donde el INTENT dice «túnel/superficie» es un **fallo**; (b) para verificar un render, captura **estática con la escena congelada** cuando el mecanismo lo permita (elimina el tearing y las lecturas ambiguas); (c) ante una regresión sospechosa, **bisección barata con `git worktree`** antes de teorizar; (d) un `-O3` local (`DEMO_OPT`) es una variable de render: si cambia algo visible, es sospechoso de miscompilación (verificar con el asm o bajar a `-O2`).

## 6. Reglas obligatorias (demos y validación visual)

Estas reglas son de obligado cumplimiento y `AGENTS.md` enruta aquí. Complementan las lecciones de las secciones anteriores.

### 6.1 Demo atractiva

- **Una demo no es un test.** Su objetivo es **entrar por los sentidos** y hacer evidente la capacidad que demuestra. Una demo nueva (o al reescribir una existente) debe cumplir estas condiciones; si no, no se considera terminada.
- **Requisito de técnica exclusiva**: debe mostrar algo que **solo se puede hacer con la técnica que implementa** y que **se vea de un vistazo** por qué esa técnica lo habilita (p. ej. chunky → efecto por píxel que en planar puro no podrías pagar; sprites → multiplexado; copper → split/rasters; blitter → rellenos y máscaras; EHB → degradados de 64 tonos). No vale un patrón plano ni un rectángulo de color sobre negro.
- **Objetivos de rendimiento**: las demos Amiga deben completar **un frame de juego por cada VBlank PAL** (frecuencia nominal 50 Hz; WinUAE suele medir ~49,9–50,0 fps); las demos cuyo efecto principal sea relleno de polígonos deben alcanzar al menos **25 fps**. Medir en `A500_debug` con `tools/debug/measure-fps.mjs` y contrastar ciclos de CPU por frame con el control de VBlank. Si hay pérdida real de campo, perfilar con `tools/debug/profile.mjs`/`tools/debug/winuae-profile.mjs` y optimizar el coste; no cambiar el ritmo del runner ni omitir trabajo visual para inflar la cifra.
- **Sin tirones y con CPU baja (obligatorio)**: verificar **siempre** que la animación mantiene **cadencia uniforme** (ningún frame que ocupe 2 VBlanks, sin picos de ciclos por frame) y que el **trabajo por frame es escaso** (CPU holgada, sin hotspots puntuales). Un **tirón** o un **pico de procesamiento** en ciertos momentos es señal de que **la técnica puede no ser válida**: perfilar ese instante (`.amigaprofile` + IA local) antes de dar la demo por buena y, si el pico es intrínseco al algoritmo, replantear la técnica en vez de maquillar la medida.
- **Animación obligatoria y fluida**: movimiento continuo dentro del presupuesto de FPS, sin tearing ni flicker. La suavidad forma parte de la demostración. **Nunca** una demo de efecto por píxel puede quedarse en un único frame convertido en `init`.
- **Color y contexto**: paletas ricas (degradados reales, EHB, transparencias) y un fondo con contexto; no un par de colores planos ni una rampa de grises «de test».
- **Legibilidad**: debe verse de un vistazo qué efecto se está implementando (plasma, fuego, rotozoom, túnel, scroll, etc.) y, si procede, un rótulo/texto que lo nombre.
- Estas condiciones **sustituyen** al antiguo criterio de aceptación «compila, llega a Ready y el pixel-assert pasa»: ese gate sigue siendo necesario, pero **no suficiente**.

### 6.1.1 Fluidez, variedad y capacidad (reglas duras)

- **El movimiento visible se actualiza cada frame.** La posición de un actor se pinta en todos los frames de 50 Hz, con velocidad fija o subpíxel. Actualizar una posición visible solo cada 16 frames y mover 2 px de golpe **no es una optimización aceptable** para un juego ni para una demo: es un tirón. Si la simulación o la IA van a menor frecuencia, el render debe **interpolar** y se documenta.
- **La animación de arte se desacopla del movimiento.** Cambiar el frame de dibujo cada 4-8 frames es correcto; cambiar la posición solo en ese instante, no. Un sprite puede cambiar de pose a 6-12 fps y desplazarse suavemente a 50 fps.
- **Prohibido el arte de placeholder como contenido.** Un rectángulo macizo, una barra `0x03c0`, un fondo negro liso o un único color no son una demo; son un smoke test interno. Se permite el placeholder solo en una sonda explícita y marcada, nunca en una demo candidata a VERIFICADA.
- **Variedad mínima**: fondo con estructura/color, varios actores con silueta/paleta distintas, animación, trayectorias en X e Y, y al menos una transición o cambio de fase. Si la técnica lo permite, parallax, profundidad, partículas o cambios de paleta. Una escena con un solo elemento o un solo eje no demuestra la capacidad de la máquina.
- **La técnica debe verse**: sprites/multiplexado, Copper, Blitter, DPF/EHB, scroll, etc. deben ser identificables de un vistazo; si solo existen en el código, la demo falla.
- **Todo en 50 fps**: la variedad y la fluidez no autorizan a salir del presupuesto de un field; si no cabe, se reduce el trabajo real, no la cadencia visible.
- **Gate**: una secuencia por paso de frame debe mostrar movimiento continuo (diff/bbox/visión) y el arte debe ser legible. Un actor que solo cambia cada 16 frames, o una escena de rectángulos de un color, deja la demo **NO VERIFICADA**.

### 6.2 Validación visual con visión local

- **Ninguna demo o efecto se da por terminado sin pasar Ollama con modelo de visión** (`qwen3-vl:8b-instruct-q8_0`). Los gates automáticos (cobertura, nº de tonos, rampa, `analyze-demo`) **no ven glitches**: costuras, saltos de 16 px, filas duplicadas, planos descolocados, parpadeos o geometrías deformes pasan como «OK». El feedback humano llega tarde o no llega.
- **Validar secuencias, no solo una imagen**: analizar **varios frames** del efecto (`tools/profile/ai-analyze.mjs <out> <n> --demo <demo> --prompt "..."`), porque hay fallos que solo aparecen en movimiento (cruces de tile, flip de buffer, tearing, parpadeo entre frames). Una sola captura **no** es evidencia suficiente.
- **Análisis por elementos y evolución temporal (demos con carga gráfica).** Con capturas repartidas por la animación y que cubran sus **transiciones internas** (§2), pide al modelo que analice **cada elemento** de la escena: forma, composición, tamaño y color, y cómo evoluciona **a lo largo del tiempo** —si cambia de posición, tamaño, forma o color—, su **relación con los demás** (orden, solapes, capas) y si su **trayectoria es coherente** o muestra **glitches o parpadeos**. Pregunta explícitamente por el elemento esperado y su cuenta (p. ej. «¿cuántas chispas hay, de qué colores, y alguna está quieta o parpadea?»); una descripción genérica no es veredicto. Herramienta: `node tools/analyze/ollama-desc.mjs <dir_seq> <idx0,idx1,…> "<pregunta>"` sobre la secuencia de `run-demo.sh` (o `tools/profile/ai-analyze.mjs --mode montage`). Como todo veredicto de visión, es **filtro de sospecha**: confírmalo con un gate objetivo (MD5/diff de frames, frame-scope, pixel-contract) y nunca pidas coordenadas en píxeles.
- Las demos estables declaran `flicker-baseline.json` con `max_candidates: 0` y `max_blocks_low: 0`; el gate es `tools/test-regression.sh --flicker --require-flicker-ok`. FPS, flicker y contrato de movimiento son criterios independientes.
- El prompt debe pedir explícitamente **anomalías** y lo que **se pretendía** ver (`--prompt "scroll horizontal fino; ¿hay saltos de 16 px o costuras entre tiles?"`), no una descripción genérica.
- Guardar el veredicto como evidencia (salida del informe) y, si hay glitch, **no dar la demo por hecha**: anotarlo y arreglarlo o marcarla como pendiente.
- **El veredicto de visión es un filtro de sospecha, no una prueba**: puede sobre-reportar en texturas de alta frecuencia (caso real: `qwen3-vl` acusó «permutación de planos» en la 061 y un gate objetivo de 7 estados —rotación/zoom/paneo— la descartó) y también **dar falsos negativos** (dijo «los frames son idénticos, no hay movimiento» en la 083, cuyos 3 frames tenían MD5 distintos). Toda anomalía señalada **y toda afirmación de «no se mueve»** se confirma o refuta con un gate objetivo (gate de estados, diff de frames/MD5, comparación por fase); si el gate no cubre ese estado (p. ej. la 061 solo comparaba la identidad), **ampliarlo** antes de dar nada por bueno. Ojo también con el **ritmo de captura**: si la demo va a menos fps que el intervalo de captura, los frames salen iguales por muestreo, no por falta de animación (083: 2,3 fps → capturar cada 1,5 s).
- **Un aviso de visión sobre el CONTENIDO es bloqueante** (falta un elemento, algo se corrompe o parpadea): se confirma o refuta **mirando los frames y con conteo objetivo** (color/región, `band-diff`, MD5/diff) — jamás con un gate de movimiento/flicker, que miden cambio, no corrección. Protocolo de prompts: §6.4.
- Herramientas: `tools/profile/ai-analyze.mjs` (`--mode frames|montage|all`), `tools/analyze/verify-scroll-directions.mjs`, `tools/amiga-tiles/run-vision-verify.mjs`. Ollama en `127.0.0.1:11434`; alternativa por MCP: `winuae_profile_ollama`. Nota: el camino `--demo` de `ai-analyze.mjs` no levanta el canal lateral; hoy lo fiable es `run-demo.sh <demo> --sequence-frames N` (deja `out/run/<demo>/<cfg>/sequence/`) y analizar esos frames con el modelo de visión.

### 6.2.1 Validación dinámica cuantitativa (obligatoria en demos animadas)

- **Un VLM describiendo frames no valida una trayectoria.** Caso real 700_arkanoid: la bola quedaba pegada a los muros por subpasos con velocidad vieja y el impacto en la pala no seguía la curva pedida; pasaron fps, capturas y varias pasadas de visión porque ninguna medía posiciones entre frames. Regla: toda demo/juego animado declara `vision-dynamics.json` y pasa `node tools/analyze/motion-audit.mjs <seq> --spec <spec> --ollama --require-vlm`.
- **Capa cuantitativa (`motion-audit.mjs`):** diff por pares (congelado/duplicado/salto de contenido) y tracking por color conectado con ROI/tamaño: exige visibilidad mínima, recorrido, paso máximo, no atasco (`max_stuck_frames`), no permanecer pegado al borde (`edge`) y rebotes con reversión (`bounces`). Los colores del spec deben cubrir todos los frames de animación/paleta del elemento (en 700 la bola alterna dos juegos de colores) y evitar colores compartidos con HUD/ladrillos; `pick:"nearest"` + `max_jump_px` evita que un decorado estático suplante a la entidad cuando falta una captura.
- **Capa semántica local:** el tool crea una hoja de contacto compacta etiquetada y hace **una sola llamada** a Ollama local (`qwen3-vl:8b-instruct-q8_0`) pidiendo un JSON corto (`escena_animada`, `movimiento_coherente`, `objetos_atascados`, `saltos_o_parpadeos`, `rebote_o_cambio_direccion`, `motivo`). Es local y gratis: no gasta tokens de nube. El crudo queda en `motion-vlm.md`; con `--require-vlm` un veredicto sospechoso o inválido falla.
- **Pipeline:** `analyze-sequence.sh` y `analyze-frame-sequence.sh` autodetectan `vision-dynamics.json` y ejecutan la auditoría antes de la visión canónica; `directed_capture.mjs` la ejecuta sobre la secuencia dirigida (wall/level) y falla si no pasa; `node tools/check/demo-dynamics.mjs` exige el spec a toda demo/juego nuevo (baseline histórico solo puede encoger). Guía completa, esquema del spec y manejo de falsos positivos: [VALIDACION_DINAMICA.md](VALIDACION_DINAMICA.md).

### 6.3 Validación de optimizaciones de render

- Una optimización que toque el **render** (registros/blits/orden de operaciones) **NO se da por buena con `verify-*` de cobertura/tonos**: hay que validarla **visual o estructuralmente** contra la referencia.
- Gate mínimo con el emulador: capturar una **secuencia** y compararla con el original por **fase** (mejor IoU + MAD de color; ver `tools/analyze/bestphase.mjs` o `tools/analyze/phasecmp.mjs`) o pedir una descripción a Ollama preguntando explícitamente por **anomalías** (caras deformes, aristas que no cierran). `verify-116` pasó con el sólido deformado: cobertura y nº de tonos no bastan.
- **Secuencia de ≥8 frames a paso regular — OBLIGATORIA al cerrar una optimización de render** (`run-demo.sh --settle-ms 3000 --sequence-frames 8 --sequence-interval-ms 700/800`): hay fallos que dependen de la FASE de la animación y no aparecen ni en el `freeze-diff` de un único ángulo ni en la visión sobre 2-3 capturas. Caso real (2026-10-17): el hoist de `BLTDPT` en el preludio de líneas de la 116 producía **rayas horizontales de ancho completo solo en ciertas fases de rotación**; un `freeze-diff` a un ángulo dio 0 diferencias en el balón y dos pasadas de visión sobre 2-3 fases dijeron «sin anomalías» — la secuencia de 8 frames lo cazó a la primera. Un artefacto legítimo de malla (arista cuasi-horizontal del wireframe) puede confundirse con el fallo: si la supuesta raya está **acotada dentro del objeto** y coincide con aristas de la malla, es legítima; un fallo de paridad cruza **fuera** del objeto o su región.
- Ejecutar el gate **después de cada** cambio de render y **revertir** si empeora, aunque el cambio parezca inocuo (p. ej. fijar los comunes del Blitter 1×/frame rompió flatshade-convex).

### 6.4 Protocolo de interrogatorio al modelo de visión (prompts exactos)

Herramienta: `node tools/analyze/ollama-desc.mjs <dir_seq> <idx0,idx1,...> "<prompt>"` (modelo `qwen3-vl:8b-instruct-q8_0`, Ollama local). Estructura en **tres pases, en este orden**:

1. **A · Inventario SIN contexto** (el modelo no sabe qué pretende la demo; no condicionar).
2. **B · Dinámica/seguimiento** de un elemento concreto del inventario.
3. **C · Verificación dirigida** con la intención y los elementos esperados.

Reglas del interrogatorio:

- Si A y C se contradicen, **manda A** (C puede inducir complacencia).
- **Una imagen por llamada** o **hoja de contacto etiquetada** (una sola imagen con paneles rotulados `FRAME_nnn.PNG`). El modelo **no atiende de forma fiable varias imágenes en un mensaje**: en la 110, con 4 imágenes declaró «ambos frames» y con 2 declaró «un único frame» (evidencia en su `VALIDATION.md`). El montaje etiquetado sí se compara panel a panel, pero **pierde resolución**: úsalo para inventario/presencia de elementos **grandes** (en la 085 el disco desapareció en la hoja; en la 110 sirvió para el inventario); para detalle, **una imagen por llamada**.
- **Prohibido pedir coordenadas en píxeles** (alucina columnas: respondió «columna 14/15»); zona relativa: arriba/centro/abajo, izquierda/centro/derecha.
- Guardar la **respuesta cruda** como evidencia junto a los frames (y en el `VALIDATION.md` de la demo).
- **Un aviso de contenido es bloqueante**: el agente abre los frames y aporta conteo objetivo (por color/región, `tools/analyze/check-elements.mjs`, bbox/traslación) antes de concluir. Los gates de movimiento/flicker **no** refutan contenido.
- **Si el modelo degenera** (respuesta tipo `0000…` o repeticiones sin sentido, incluso con imágenes limpias y con pocos frames): **la instancia está atascada, no son las imágenes**. Arreglo verificado (2026-10-18, demo 080): `ollama stop <modelo>` (p. ej. `qwen3-vl:8b-instruct-q8_0`) y reintentar; el siguiente prompt recarga el modelo y responde normal. No registrar la degeneración como «límite del modelo» sin haber reiniciado la instancia.
- Límites medidos (sesiones 085/110): detecta parpadeo/pérdida de un elemento cuando se pregunta por anomalías concretas (dijo «parpadeo», «zonas corrompidas» en 110 y era cierto); describe elementos y su presencia si se le pregunta por elementos; **falsos negativos en movimiento lento y patrones periódicos** (dijo «nave estática» y «fondo fijo» cuando la bbox y la traslación demuestran que se mueven); sobre-reporta en texturas de alta frecuencia; no sustituye la mirada del agente. **Falso negativo con bandas alternas (110):** ante una hoja de 100 frames con una banda horizontal negra en uno de cada dos frames, respondió «sin parpadeo» — la cazó el agente al mirar la hoja; con patrones periódicos, **el agente mira siempre la hoja** antes de aceptar el «no veo nada raro».

**Prompt A (rellenar N):**
```text
Vas a analizar N capturas consecutivas (frames 0..N-1) de la misma animación. No conoces el programa ni lo que pretende mostrar; describe SOLO lo que observas.
1) Inventario: enumera los elementos distintos que ves (forma, color, tamaño relativo) y cuántos hay de cada tipo.
2) Dinámica: para cada elemento, ¿cambia de posición, tamaño, forma o color entre frames? ¿cómo se relaciona con los demás (orden, solapes, capas)?
3. ¿Algún elemento aparece o desaparece en algún frame? ¿alguno parpadea (está en unos frames y en otros no)?
4) ¿Ves discontinuidades, cortes, zonas incoherentes o "basura" (ruido, bloques, texto raro)? Indica zona relativa (arriba/centro/abajo, izquierda/centro/derecha) y en qué frames.
5) ¿El conjunto se mueve de forma coherente? ¿hay algo que debería moverse y no se mueve?
6) ¿Las formas grandes (superficies, fondos, paredes, siluetas) se ven **bien formadas y continuas**, o alguna aparece **partida, invertida o cubierta de bandas/triángulos** que no parecen parte del dibujo? Responde solo lo que ves.
Responde en español con observaciones concretas. No inventes coordenadas en píxeles.
```

**Prompt B (rellenar {ELEMENTO} y {LO QUE DEBERÍA HACER}):**
```text
Céntrate en "{ELEMENTO}". Sigue su evolución frame a frame: posición (zona relativa), tamaño y aspecto; di si su trayectoria es suave y continua o si da saltos, se para o desaparece. ¿Es coherente con "{LO QUE DEBERÍA HACER}"?
Responde en español.
```

**Prompt C (rellenar {INTENCIÓN} y {LISTA DE ELEMENTOS}):**
```text
Esta animación PRETENDE mostrar: {INTENCIÓN}. Los elementos esperados son: {LISTA: p. ej. fondo de N filas de tiles que scrollea hacia arriba; 1 nave abajo; balas blancas subiendo; 1 torreta verde que apunta a la nave}.
Para CADA elemento esperado indica en cada frame: presente / ausente / a medias, y si su posición y forma son coherentes. Después responde: ¿el movimiento es continuo o hay saltos o costuras? ¿algo parpadea o se corrompe? Señala zona relativa y frames. No des por bueno nada; si algo es ambiguo, dilo.
Responde en español.
```

La fase C no sustituye a A/B: es la comprobación contra la intención, no la fuente de la verdad.

**El pase C es OBLIGATORIO antes de declarar una demo VERIFICADA** (lección 080, §5.1): la lista de elementos sale del `src/INTENT.md` de la demo y el modelo debe confirmar **presencia y coherencia de CADA uno**. Si C dice «ausente», «a medias» o «incoherente» para un elemento esperado, la demo queda **ABIERTA** aunque A/B y los gates mecánicos pasen. El prompt canónico de `vision-final.mjs` (mínimo común, sin pistas) **no acredita la estructura de la escena**: una descripción fiel puede estar describiendo un fallo («un triángulo verde (pared izquierda)» era el síntoma de un render roto) — solo el contraste C contra la intención lo distingue. Regla práctica: **toda frase del eval que describa geometría debe poder mapearse a un elemento del INTENT**; si el eval dice «triángulo/bandas/abstracto» donde el INTENT dice «sala/túnel/superficie», es un FALLO, no una descripción.

**Informe por demo.** Cada demo mantiene un `VALIDATION.md` en su carpeta con: prompts exactos enviados (A/B/C), **respuestas crudas** del modelo, medidas objetivas (fps/ciclos, `tools/analyze/check-elements.mjs`, band-diff) y conclusiones. Es la evidencia de F4/F5 del `PROCEDIMIENTO_DEMOS_Y_JUEGOS.md` y se actualiza en cada pasada que cambie el render o el coste.

### 6.4.1 Secuencias temporales con ventanas deslizantes (evaluación del modelo)

Evaluación de `qwen3-vl:8b-instruct-q8_0` (2026-10, demo 110) pasando **ventanas de 12 frames consecutivos** (misma resolución) en **una sola llamada** con la leyenda de orden temporal de `vision-run.mjs` y un prompt pixel-a-pixel (plantilla abajo). Resultados medidos:

| Prueba | Respuesta del modelo | Veredicto |
|---|---|---|
| Ventana con vaivén X (f0010–f0021) | Evolución **frame a frame con etiquetas** (nave x=38→46, proyectil y=57→46, torreta fija), «sin glitches ni artefactos» | **Sí trata la secuencia como temporal**; útil para continuidad y evolución |
| Ventana con reversión X (f0030–f0041) | Frame a frame, sin discontinuidades | No detectó nada en la reversión (no había fallo) |
| Ventana tras el reinicio del mundo (f0016–f0027) | «El fondo cambia abruptamente en f0018… reemplazo total» | **Detecta transiciones bruscas** (el teleport del reinicio, real) |
| Ventana tardía (f0070–f0081) | Frame a frame | — |

Límites confirmados con este prompt: **direcciones/coordenadas no fiables** (dijo «derecha» con la nave moviéndose a la izquierda; el §6.4 prohíbe pedir píxeles), **falso negativo con fondo periódico** («completamente estático» con scroll de 2 px/frame) y **no cazó la banda alterna** de la 110 sin este prompt (la cazó el agente en la hoja). Conclusión operativa: las ventanas de 12-24 frames sirven para **continuidad, aparición/desaparición y transiciones**, no para dirección ni para movimiento periódico lento; el agente mira siempre la hoja de contacto además de la respuesta.

Plantilla del prompt (usada y verificada):

```text
Analiza esta secuencia de frames consecutivos (N imágenes en orden temporal, misma resolución) de un juego de arcade retro pixel-art. Compara frame a frame de forma precisa: 1) Detecta cualquier parpadeo, cambio de un solo píxel, sprite que aparece/desaparece incorrectamente o cambia de forma anómala. 2) Señala glitches, discontinuidades en animaciones, artefactos de captura o emulación. 3) Describe la evolución exacta de cada entidad (nave, proyectiles, torreta, fondo) indicando en qué frames ocurre cada cambio. Sé extremadamente literal y pixel-oriented. Si algo parpadea o tiene un fallo de 1-2 frames, indícalo claramente. Responde en español.
```

Protocolo recomendado: **ventanas deslizantes** de 12-24 frames consecutivos (avance ~50% del tamaño), `--prompt` de arriba; la hoja de contacto del mismo tramo la revisa el agente; los hallazgos van al `<demoId>_report.md` (§6.5).

### 6.4.2 Discontinuidades de movimiento fino (1-2 px): desplazamiento por par + escena simplificada

Caso medido (2026-10, demo 218): una costura de 1-2 px en el scroll del fondo **una vez cada 32 frames** pasaba desapercibida al modelo. Dos cambios la hacen detectable:

1. **Simplificar la escena quitando distractores** (sin recompilar la app): el runner puede apagar canales de *render* parcheando la copperlist (`--hide bpl,spr,blt,cop`; ver `BUILD_AND_RUN.md`), o se recorta una zona limpia del frame (la mayor caja sin texto/sprite, ampliada x2-x3 con vecino más cercano): el detalle de 1 px **no sobrevive al reescalado del modelo** si la imagen es ancha y está llena de elementos.
2. **Prompt genérico de desplazamiento por par** (sin nombrar el error ni el elemento): el modelo estima el avance entre cada par consecutivo y localiza el par que difiere del patrón. Ejemplo verificado (frames consecutivos 1 update aparte, `--sequence-step-frames`):

```text
The attached images are consecutive frames of an animation, in chronological order (image 1 is the first). The scenery scrolls horizontally. Go pair by pair (1-2, 2-3, 3-4, ...) and estimate the horizontal displacement of the scenery texture between each pair, in pixels. Then answer: is the displacement the same in every pair, or does any pair differ from the rest? If a pair differs, say which one and describe exactly what the scenery does in that pair. Be precise and concise.
```

Con el recorte limpio x2, `qwen3-vl:8b-instruct-q8_0` respondió: «Pair 3-4 (frames f0031 to f0032) differs… in every other pair the scenery moves a consistent 1 pixel to the left. However, in pair 3-4, the scenery moves 2 pixels to the left… the white, jagged edge of the lower grey terrain has moved two distinct pixel positions…». Reglas que quedan: **frames consecutivos de verdad** (1 update aparte; con `--sequence-interval-ms` los pares no son comparables), **zona limpia ampliada**, y el agente confirma con la correlación/band-diff antes de dar por bueno el hallazgo.

**Trampas de medida confirmadas con ese caso** (y método objetivo que las evita):

- **Contenido periódico = alias**: el tramado de una capa (dithers de 2-4 px) hace que cualquier correlación de paso 2 encuentre mínimos falsos a desplazamientos múltiplos del período (`+28`, `+30`, `-8`… con coste bajo). El texto y los BOBs pertenecen al *playfield* y contaminan las máscaras «de fondo». Para medir movimiento de una capa: correlacionar **solo contenido no periódico de esa capa** (cuerpo/bordes con contraste) y, si se mide medio píxel, buscar con paso 1.
- **La captura por *probe* muestrea a resolución de frame**, no de update: pares aparentemente idénticos («congelados») pueden ser dos stops del mismo frame mostrado. Para series a resolución de update con fase fija: **watchpoint de escritura en `COP1LC`** (`0xDFF080`) → una captura por update en el mismo punto del bucle, comparable 1:1 entre builds y contra el original.
- **A/B contra la referencia con el mismo método antes de tocar código**: en este caso el patrón del port mostraba un `+8` cada 16 updates que la referencia no tenía, y el A/B de un solo cambio (el selector de buffer del playfield) lo atribuyó con certeza. Ver `VALIDATION.md` §3.6 de la 218.

**Comparativa de modelos (misma ventana, f0024–f0035):** `qwen3-vl:8b-instruct-q8_0` da evolución frame a frame y señala cambios concretos (p. ej. el detalle amarillo de la torreta que cambia de forma); `gemma3:12b` es más verboso pero **inventa movimientos** (dice que la torreta se desplaza, siendo estática) y sus «anomalías» son vagas («posible variación de color… difícil determinar»). **Preferido: qwen3-vl**; gemma3 queda como segunda opinión. Además: para el flicker 1-de-cada-2 frames (bandas alternas) existe el check objetivo `node tools/analyze/check-alternating-bands.mjs <dirSeq>` (por bandas de 16 filas y alternancias de luminancia), que no depende del modelo.

### 6.4.3 Seguimiento de entidades y evolución temporal (evitar falsos negativos globales)

Un prompt sobre la escena completa tiende a describir solo el elemento más contrastado. En la demo 208 una pasada de ese tipo dijo que el explorador era estático y que solo cambiaba el fuego, aunque el actor se desplazaba y cruzaba ocultadores; el fallo no era del render sino del **alcance de la pregunta**. El procedimiento que sí funciona es **entidad primero**:

1. **Declarar las entidades en `src/INTENT.md`** con nombre estable y apariencia distintiva (por ejemplo `explorador móvil`, `explorador guardia`, `cartel`, `árbol`, `fogata`). Si dos entidades comparten arte o color, la pregunta debe diferenciarlas por posición y rol, no por píxel.
2. **Capturar una secuencia que cubra las transiciones**, no solo el reposo: `run-demo.sh <demo> --sequence-frames 40 --sequence-interval-ms 120`. Para movimiento fino, usar frames consecutivos (`flicker-highfreq.mjs --no-run` o `--sequence-step-frames`), porque un intervalo mayor muestrea fases distintas.
3. **Analizar por ventanas** de 8–16 frames y, si hace falta, **recortar la zona de la entidad** y ampliarla con vecino más cercano. El modelo no debe recibir una escena llena de textura si la pregunta es sobre un actor de 16x24.
4. **Preguntar explícitamente por cada entidad y por su evolución**, no por «si hay algún problema»:

```text
Analiza esta secuencia temporal de N frames consecutivos (imagen 1 = primer frame, misma resolución).
Entidades: (A) explorador móvil rojo/azul; (B) guardia rojo/azul estático junto a la casa; (C) cartel de madera; (D) árbol; (E) fogata.
Para CADA frame indica, en una tabla: qué entidades son visibles, zona relativa (izquierda/centro/derecha, arriba/medio/abajo), si alguna queda total o parcialmente oculta y por cuál, y si su posición cambia respecto al frame anterior.
Después responde: ¿el explorador A aparece o desaparece de golpe en algún frame? ¿La desaparición se explica por un ocultador opaco o es un fallo? ¿Hay parpadeo, salto de posición, cambio de tamaño o de color entre frames consecutivos?
No inventes coordenadas en píxeles; usa zonas relativas. Sé literal y señala los frames exactos.
```

5. **Cerrar con un gate objetivo**: un `frame-diff`/crop de la zona, el contador `ActorDraws`/`ActorRestores`/`GuardOverlays` de `g_eng_metrics`, y `flicker-highfreq` para alternancias. La respuesta del modelo es un **filtro de sospecha**, nunca la prueba final: si dice «desaparece» o «no se mueve», comprobar el frame y la métrica antes de tocar el render; si dice «no hay nada», revisar que la entidad esté en la ventana y que la secuencia tenga frames suficientes.
6. **Registrar el prompt crudo y la respuesta** en `<demoId>_report.md` (§6.5) y resumir en `VALIDATION.md` solo lo confirmado. Un falso negativo del modelo no se convierte en «fallo del render» ni en «diseño válido»: se documenta el alcance (qué entidad, qué frames y qué gate lo cubre).

La lección operativa es que **la pregunta debe nombrar la entidad y la transición**. «¿Ves algún parpadeo?» sobre una escena completa produce respuestas genéricas y a veces falsas; «¿en qué frames A queda oculto por C y la transición es continua?» sobre un recorte temporal es verificable.

### 6.4.4 Pase de artefactos oscuros: base frente a vivo (obligatorio con capas vivas sobre sombras u objetos)

Cuando una capa viva (flores, agua, objetos animados) se repinta **encima de una sombra u objeto estático**, la pasada de visión puede describir la escena como correcta y no ver una cuña/bloque oscuro de 16 px. Caso real (207, 2026-10-29): una flor junto a un tocón mostraba una **cuña de 196 px con luminancia 44** (34,51,34, casi negra a 2×) que la pasada canónica no marcó y que una pregunta amplia sobre las flores tampoco. La cuña era la capa de cobertura reestampando la sombra horneada como un sprite sólido.

Procedimiento obligatorio cuando haya solape con sombras/objetos:

1. **Referencia base**: capturar la misma parada con las capas vivas desactivadas (`DEMO_NO_LIVE=1` en 207; la base cocida, sin overlays ni coberturas) y la misma cámara.
2. **Detector objetivo**: `node tools/analyze/dark-clusters.mjs <frame.png> --reference <base.png> --region x,y,w,h` busca clusters de píxeles con luminancia < `--max-luma` (48 por defecto; calibrar con el color legítimo más oscuro de la referencia, p. ej. 59 en 207) que **no estaban** en la base. Un cluster ≥12 px es un candidato.
3. **Visión dirigida**: recorte 4–10× del candidato (no la escena completa) + pregunta concreta («¿hay una cuña/triángulo/bloque oscuro entre X e Y? ¿la sombra es continua o está a bloques?»). El modelo es un filtro de sospecha: en 207 confirmó la cuña antes del arreglo y después dio un **falso positivo** (dijo que seguía) mientras el píxel más oscuro de la zona era marrón (85,51,34); manda el píxel, no la respuesta.
4. **Registro**: guardar en `VALIDATION.md` el bbox/tamaño del cluster, el comando, el recorte y la respuesta cruda. Sin el detector y la referencia, un «no veo nada raro» no acredita ausencia de artefactos oscuros.

Regla de origen: las **sombras horneadas** cuentan para decidir si una celda queda mayormente tapada (se cuece para conservarlas), pero **no se reestampan** en la cobertura; la cobertura es solo para objetos opacos. Reestampar una sombra con su sprite la convierte en un bloque sólido.

### 6.4.5 Invariantes de píxeles por regiones (`scene-regions.mjs`)

El VLM puede describir como «contornos limpios» un frame con huecos de 16 px en un muro o con estelas de un sprite mal restaurado (caso real: 700_arkanoid, DT-059, dos pasadas consecutivas). Para reglas estáticas y de fondo se usa un gate determinista: `tools/analyze/scene-regions.mjs <dir_seq> --spec <vision-regions.json>`.

- La demo/juego declara `vision-regions.json` en su carpeta (`content` = origen y escala del framebuffer Amiga dentro del PNG; `rules` = `allowed_colors` sobre un rect, p. ej. muros que solo admiten sus colores, o `sparse` con `background` y límites de píxeles/componentes/bbox/área para detectar estelas y fantasmas).
- `games/700_arkanoid/analyze-sequence.sh` lo ejecuta antes de Ollama; `tools/analyze/analyze-frame-sequence.sh` lo autodetecta por `demo_id` (`out/run/<demo_id>/<config>/sequence` → `games|demos/**/<demo_id>/vision-regions.json`) o con `VISION_REGIONS_SPEC=<ruta>` (vacío lo desactiva).
- Un fallo del gate (`bad>max_bad` o `sparse` fuera de límites) es bloqueante aunque el VLM diga que todo está bien. Las reglas se validan con un frame sintético con el defecto inyectado antes de confiar en ellas.

### 6.5 Artefactos de una pasada de visión: nombres y ubicación

Toda pasada de visión deja **dos artefactos** con nombre canónico, **en la propia carpeta de la demo** (junto a su `src/`), ignorados por git (reglas `demos/**/vision/` y `demos/**/*_report.md` del `.gitignore`; **nunca** se copian a `docs/`):

| Artefacto | Ruta | Nombre |
|---|---|---|
| Capturas analizadas | `<demoDir>/vision/` | `<demoId>_fNNNN.png` (NNNN = frame real; si el índice de la secuencia no es el frame, `<demoId>_sNNN.png`) |
| Informe de ejecución | `<demoDir>/` | `<demoId>_report.md` — **idéntico al nombre del directorio de la demo** |

El informe (`<demoId>_report.md`) contiene: comando exacto, tramo de secuencia y frames analizados, medidas de la pasada, **prompts crudos y respuestas crudas** y la conclusión con el alcance probado y lo SIN VERIFICAR. Es el crudo de la pasada; el `VALIDATION.md` de la demo (commiteado) es el resumen canónico.

Herramienta: `node tools/analyze/vision-run.mjs <demoId> <dirSeq> <idx…> --prompt "…" [--prompt "…"] [--model …] [--demo-dir ruta] [--per-frame] [--conclusion "…"]`.

- **Modo por defecto: SECUENCIA** — todas las imágenes en **una sola llamada**, precedidas de la leyenda `imagen k = frame fNNNN` en orden temporal. Es el modo para preguntas de **movimiento, continuidad, saltos y parpadeo**; sin la leyenda el modelo tiende a describir «un único frame» o a confundir el orden.
- `--per-frame`: una imagen por llamada (detalle de una captura concreta; §6.4).
- El índice `idx` es el número de la secuencia (`frame_<idx>_*.png`); de ahí sale el frame real para el nombre.
