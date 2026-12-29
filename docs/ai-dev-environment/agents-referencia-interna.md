# AGENTS - referencia interna expandida

> Referencia interna de consulta bajo demanda. El contrato operativo diario está en [`../../AGENTS.md`](../../AGENTS.md); este documento conserva el texto completo y la numeración histórica (§0–§5) para cuando se necesite el detalle de una regla concreta o una referencia antigua a `AGENTS.md §1.x`.

Reglas operativas para agentes IA en este repositorio. Este documento contiene las
**reglas generales** (aplican a toda tarea) y un **índice que enruta a las reglas
específicas de cada dominio**, que viven en su documento canónico para no cargar de
contexto irrelevante a quien trabaja en otra cosa.

## Cómo usar este documento (orden de lectura único)

1. Leer este documento completo (reglas generales §1 y operación §3) y el mapa «voy a hacer X → documentación»: `docs/ai-dev-environment/DOC-MAP-PRINCIPAL.md` (su §3 es el router **completo** de tareas, con las demos/APIs de referencia; §4, efecto → demo/API; §5, referencia de hardware).
2. Localizar la tarea en el **router rápido** de abajo y leer los documentos indicados **antes** de escribir código; si la tarea cae en un dominio con regla propia, leer su documento (§4).
3. Documentar en el sitio canónico: destino de un documento nuevo, `docs/README.md`; hallazgo por tema, `DOC-MAP-PRINCIPAL.md` §3; regla de dominio, §4.
4. Al cerrar, repasar el **checklist de cierre de turno** (§5).

Este es el **único orden de lectura de arranque**: cualquier otro documento que mencione «lectura inicial» remite aquí.

### Router rápido (tareas más frecuentes)

| Tarea | Leer antes |
|---|---|
| **Crear o arreglar una demo/juego** (procedimiento completo, fases F0–F5 y gates) | `docs/guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md` |
| **Validación visual / demos atractivas** (visión Ollama, secuencias, gate de render) | `docs/guides/methodology/DEMO_VISUAL_DEBUG.md` + `docs/guides/methodology/VALIDACION_DINAMICA.md` |
| **Bug visual** (render que no cuadra sin causa de hardware clara) | **§1.17 (sonda mínima primero)** + `DEMO_VISUAL_DEBUG.md` + §1.5 (evidencia y alcance) |
| **Hardware no cuadra** (Copper, sprites, Blitter, DMA, colisión, timers) | **§1.17 (sonda mínima primero)** + §1.12 y `docs/reference/emulators/winuae/README.md` — **PARAR antes de experimentar** |
| **Optimizar o escribir código nuevo** (todo código tiene impacto en rendimiento) | `docs/guides/optimization/METODO_OPTIMIZACION.md` + §1.15 + **§0.1 (presupuesto A500 obligatorio)** |
| **Diseñar juego, fondo con scroll o efecto en A500** | **§0.1** + `docs/engine/architecture/PLAYFIELD_SCROLL_ARCHITECTURE.md` + `BUS_BUDGET.md` + `docs/guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md` |
| **Escribir/tocar API pública o lógica de demo** | `docs/engine/architecture/PUBLIC_API.md` + `CODING_STYLE.md` + §1.10/§1.11 |
| **Tests y verificación por demo** | `docs/testing/README.md` |
| **Coherencia de setup** (BPLCON0, regiones, WAITs, validadores) | `docs/engine/architecture/COHERENCIA_DE_SETUP.md` |
| **Efecto demoscene nuevo / ingesta de repo externo** | `DOC-MAP-PRINCIPAL.md` §4 y §6 + `docs/demos/effects/DEMOSCENE_EFFECT_REPLICATION_POLICY.md` |
| **Scroll/tiles/playfield, sprites/objetos, audio, mini-SO, GUI, recursos** | `DOC-MAP-PRINCIPAL.md` §3 (fila del dominio, con demos/APIs) |
| **Documentar un hallazgo o investigación** | §1.3 (indexar en README de carpeta + DOC-MAP §3) y §1.12 si es hardware |

---

## 0. Regla de oro (obligatoria)

- **Toda demo del repo debe demostrar el poderío del Amiga (regla del usuario, 2026-12-25):** Copper, Blitter a tope y scroll hardware cuando sea posible, con gráficos y presentación de demo real. **Prohibido dejar prototipos de mecánicas con rectángulos planos, fondo negro, render por CPU a 25 Hz o `Screen::fill` como sustituto de sprites/tiles/blitter/Copper.** Si un experimento de mecánica no alcanza ese nivel, no se versiona como demo (se borra o se convierte en una demo de verdad antes de commitear).
- **Usar SIEMPRE Ollama (modelo de visión local) para verificar que el resultado se corresponde
  con lo que se pretende.** No basta con que compile, pase tests host, dé los fps esperados o
  produzca una captura estática: hay que **mirar la salida con el modelo de visión** y comprobar que
  es lo que se buscaba (imagen correcta, movimiento suave, sin artefactos/huecos). Una captura única
  **no** muestra el movimiento: para demos animadas, capturar **secuencia** y validar la dinámica.
  **Sin límite**: el modelo es local y gratis; ante la duda, otra pregunta, otra pasada o más frames.
- Se aplica a toda demo/efecto/imagen: antes de dar algo por bueno, pasarlo por Ollama. Si el
  resultado no se corresponde con la intención, está **mal** aunque el resto pase.
- **Inspección visual obligatoria antes de documentar o cerrar (refuerzo de la regla Ollama):** abre el PNG/secuencia final y revisa el **marco completo**, no solo READY, fps o cobertura; comprueba **las cuatro esquinas, los bordes y en especial las filas inferiores**, huecos, basura, bandas o recortes. Un `VISION.md` que diga «sin artefactos» no exime de mirar la imagen: contrasta cada elemento con el `INTENT.md` (pase C) y registra el resultado en `VALIDATION.md`. Un patrón sintético de rayas, un placeholder o una escena que no se entiende de un vistazo **invalida la demo** aunque compile y pase tests. Con `TileScroll`/`StripComposer` de viewport < 256 exige HOST-245 y borde inferior limpio; con carga de ficheros y `App`, completa la E/S antes del takeover (`prestart()` de `run_demo`) o declara la deuda.
- Procedimiento y herramientas: [`DEMO_VISUAL_DEBUG.md`](docs/guides/methodology/DEMO_VISUAL_DEBUG.md).
- **Dinámica obligatoria y cuantitativa (regla del usuario, 2026-12-27):** toda demo/juego con elementos en movimiento declara `vision-dynamics.json` (tracks/expectativas) y pasa `node tools/analyze/motion-audit.mjs <seq> --spec ... --ollama --require-vlm` antes de VERIFICADA; no basta captura estática, VLM descriptivo ni fps. El tool mide diff entre frames, recorrido/velocidad/atasco/rebotes por color conectado y hace **una** llamada al VLM local con una hoja de contacto compacta (JSON corto, cero tokens de nube). El gate `node tools/check/demo-dynamics.mjs` exige el spec a toda demo/juego nuevo (los históricos están en baseline); el pipeline lo ejecuta en `analyze-sequence.sh`, `analyze-frame-sequence.sh` y `directed_capture.mjs`. Un fallo determinista bloquea; un aviso del VLM se confirma/refuta con las posiciones de `motion-audit.json` y se corrige el spec o el código, nunca se ignora. Guía: [`VALIDACION_DINAMICA.md`](docs/guides/methodology/VALIDACION_DINAMICA.md).
- **Procedimiento completo para crear y arreglar demos/juegos**: [`PROCEDIMIENTO_DEMOS_Y_JUEGOS.md`](docs/guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md) (fases F0–F5, gates, presupuesto 50 fps, reglas anti-basura y registro de errores del engine ajenos al turno). Instrucciones exactas de visión: `DEMO_VISUAL_DEBUG.md` §6.4.
- **Comportamiento de chipset que no cuadra → PARAR y leer la fuente ANTES de tocar nada.** Ante
  cualquier mecanismo de hardware que no se comporte como se espera (Copper, sprites, Blitter, DMA,
  colisión, timers…), **no experimentar a ciegas ni por prueba y error**: leer primero la
  implementación del emulador (`../WinUAE-DBG/`, fichero según el síntoma) y el AHRM, y **citar
  `fichero:línea`** en el comentario del código y en el commit. Un hallazgo de hardware **sin
  `file:line` está incompleto**. Índice «síntoma → fichero» y fichas en
  [`docs/reference/emulators/winuae/`](docs/reference/emulators/winuae/README.md); detalle en §1.12.
- **Toda demo se versiona y muestra su identidad en el HUD de depuración del host** (norma desde 2026-10): versión `major.minor.build` (`eng/debug/version.hpp`; el build lo inyecta `build-demo.sh` con contador persistente `out/.build-number`). **Obligatorio en todas las demos y juegos**: el **overlay de depuración del host** (`app.debug().text`) muestra **nombre + número de demo/juego + versión + contador de frames + fps**. El overlay lo compone WinUAE en el lado host (no consume bitplanes ni DMA del Amiga); se limpia antes de escribir para que los dígitos no se superpongan. La franja inferior de bitplanes/`VersionStrip` puede seguir existiendo como refuerzo visual, pero **no es la vía principal** del HUD. La lectura del HUD por el modelo de visión no se usa como medida de fps (alucina/degrada dígitos); la medida real es `measure-fps`.
- **Los lienzos que reserva el engine nacen limpios.** `CanvasPlayfield::begin` y `XlimitedScene::begin` dejan el HUD/lienzo a negro (índice 0); `HudStrip::bind` limpia su franja. La demo **no** limpia Chip RAM a mano con `fill_rect(0, 0, …, 0)` ni `fill_span`. Si necesita otro fondo inicial, llama una vez a `CanvasPlayfield::clear(color)` dentro del setup. `CanvasPlayfield::bind` sobre buffers externos conserva el contenido (es un buffer ajeno). Gate: `demo-ergonomics` regla `hud-manual-clear`.
- **Modelo de desarrollo preferido (2026-10):** la lógica de juegos/demos es **dirigida por mensajes**, no por polling. El VBlank se consume como mensaje por frame (`App::FrameSyncMode::Event` con `app.port()`, o `Latch` con `take_frame_tick()`), y el Blitter se usa de forma **asíncrona** (`set_async_present(true)`, jobs encadenados por la IRQ de fin de blit, avisos `MsgType::BlitDone`/`IntentDone` con ticket). El juego **no** sondea `VPOSR`, no escribe `INTENA` ni el vector de nivel 3: eso es fontanería del engine, que bajo AmigaDOS usa `AddIntServer` (exec sigue siendo el dueño de la interrupción). `VblankWait::Polling` es solo un fallback de validación/bare-metal, no el modelo de desarrollo.
- **Texto de HUD/diagnóstico:** se compone con `eng::util::TextLine<N>` + `operator<<` y los manipuladores `hex`/`dec`/`fixed` (por dentro `StaticString`/`to_chars`); prohibido `char buf[N]` + `char* p` + `append` local o cadenas de `(void)append(...)` (un desbordamiento de pila puede parar el bucle de VBlank). Gate: `tools/check/raw-text-buffer.mjs`; regla completa en `CODING_STYLE.md` §Texto formateado.

### 0.1 Presupuesto de máquina y diseño Amiga/OCS (obligatorio antes de diseñar)

- **No hay un framebuffer que repintar.** En A500/OCS el presupuesto PAL es ~142.102 ciclos por frame a 50 Hz y el bus lo comparten CPU, DMA de bitplanes (~20.480 palabras/campo para 320×256×4), Blitter, Copper, sprites, audio y disco. La Chip RAM (~512 KB) es escasa: los fondos, tilesets y buffers de scroll se diseñan para caber y para moverse con **hardware**, no para copiarse por CPU/Blitter cada frame. XYLimited, sus variantes (DPF, corkscrew, anillos, staging, guards, `BPLCON1`/`BPLxMOD`/punteros) y los motores de tiles existen precisamente para ahorrar memoria y ancho de bus; no son complejidad gratuita.
- **Tabla de presupuesto antes de codificar:** toda feature de render/juego/efecto empieza con una estimación escrita en el turno: bytes de Chip, palabras DMA/campo, jobs y palabras de Blitter por frame, ciclos de CPU y peor caso, comparada con el perfil (`game_memory_a500`, `amiga500_bus_budget`, `analyze-fps`/`measure-fps`). Si no cabe, se cambia el diseño **antes** de escribir código; no se parchea con microoptimizaciones ni se sube el coste después.
- **Scroll y fondos:** usar la ruta de hardware/escenario del engine (`Xlimited`/DPF/`TilemapWorld`/`FlatScrollLayer`/`BitmapStage`/`run_stage_game`/`BackgroundLayer`/Copper/punteros/BPLCON1/BPLxMOD). Está **prohibido** en el bucle de juego copiar el playfield completo por frame con `Screen::bitmap`, hacer `clear_box`/`fill_box` de pantalla completa por frame o simular scroll con copias CPU/Blitter; ése es el fallo que esas estrategias existen para evitar. El scroll de un juego planar debe llegar por la ruta de escenario/DPF, no forzando el sustrato planar.
- **Fondo estático y objetos móviles:** pintar un fondo estático una vez es aceptable; los objetos móviles usan sprites HW/BOB cookie-cut agrupados, save-under o restauración de la caja mínima (p. ej. `Screen::bitmap(..., source_y)` con bitmap estático), nunca un `fill_box`/`clear_box` por plano por partícula/estrella. Contar **jobs** de Blitter: cada job tiene coste de arranque; evitar decenas de jobs diminutos por frame, agrupar BOBs/rachas y reutilizar estado de Blitter.
- **Efectos con mimo:** la paleta/Copper/Blitter/scroll se usan solo si el coste está medido y no rompen el color ni la estabilidad de otros elementos (sin pulsos globales que tiñan píxeles ajenos, sin parpadeo, sin restos, sin cajas opacas, sin actualizar animaciones a 25 Hz). El objetivo es **animación fluida a 50 Hz** con contorno limpio y fondo intacto; `motion-audit`, `scene-regions`, VLM local y revisión visual del marco completo (incluidas esquinas y filas inferiores) son gate obligatorio, no adorno.
- **Evidencia de movimiento:** no usar capturas GDB/monitor fallback para juzgar animación (devuelven frames parciales); usar captura **live por canal lateral** o step-frame determinista sobre build fresca. Si una captura falla o es ambigua, se arregla la herramienta antes de diagnosticar. Para juegos nuevos, `analyze-fps` 60 s con **6/6 ventanas ≥49 fps**, dispersión baja y `stable=true`; `VALIDATION.md` incluye la tabla de presupuesto y las medidas reales.
- **Un solo experimento por hipótesis:** medir/perfilar antes de relanzar (canal lateral, `winuae-profile`, ablaciones, DMA/Blitter), registrar el resultado y no encadenar lanzamientos a ciegas. Si una intención choca con la máquina, se declara el conflicto y se propone la ruta hardware correcta; no se degrada a un render software lento presentándolo como avance.

---

## 1. Reglas generales (aplican a toda tarea)

### 1.1 Idioma

- Toda documentación y texto en español debe escribirse con ortografía correcta: tildes, eñes y puntuación adecuadas.
- No introducir nuevas frases en español sin corregir (`ejecución`, `análisis`, `depuración`, `diseño`, etc.).

### 1.2 Formato de la documentación

- No poner saltos de línea a mitad de párrafo: cada párrafo es una línea lógica y el texto se adapta a la anchura del editor con *word wrap*. **Gate mecánico**: `tools/check/md-wrap.mjs` (suite) falla si un `.md` tiene hard-wrap nuevo o creciente (baseline con conteo por fichero, solo puede bajar). No se limita la anchura de las líneas jamás: une el párrafo/ítem en UNA línea.
- Se permiten saltos de línea explícitos solo para estructuras (listas, código, tablas, diagramas ASCII).
- Añadir diagramas ASCII para ilustrar conceptos (capas, flujos, geometrías de buffers, zonas del Copper, etc.) cuando aclaren el texto.
- **Escribir para un lector sin conocimiento histórico.** Los documentos de referencia describen el estado/objetivo **vigente**, no su evolución: no usar «antes/ahora/desaparece/hoy/ya no», no narrar el proceso ni las alternativas descartadas. Las notas de transición, decisiones descartadas, estado de fases y bitácoras van a `docs/debugging/` o `docs/guides/roadmap/`, nunca al documento de referencia.
- **Los comentarios del código sí recogen hallazgos, rarezas y restricciones**, pero para **justificar y blindar** ese código, no como bitácora. Su función es que una refactorización futura no rompa un comportamiento descubierto: explican **por qué** el mecanismo es así, **qué fallo evita** o **qué invariante respeta** (p. ej. un registro que hay que escribir en cierto orden, un `volatile` obligado porque una ISR comparte el estado, un bit que el emulador trata distinto que la doc). Por eso **no** narran el proceso (sin «antes/ahora», sin cronología) y **no duplican** la investigación: **citan la fuente** (doc canónico de `docs/`, o `fichero:línea` del emulador) y, si hay investigación abierta, el doc de `docs/debugging/`. Los intentos, descartes y dudas van a `docs/debugging/`, no al código.

- **Contratos de cabecera (obligatorio, todo el engine):** cada `template` documenta **uno a uno** sus parámetros de plantilla (qué controlan, rango/`static_assert`, default y efecto en huella/comportamiento); cada función/método documenta **todos** sus parámetros (unidades, rango, ownership/lifetime, in/out), retorno, pre/postcondiciones, efectos laterales y modo de rechazo; cada miembro/campo documenta qué guarda, unidades y capacidad. Un nombre genérico («capacidades», «opciones») no sustituye la lista. **El nombre de un parámetro o variable es una pista, nunca el contrato:** no se deduce unidad, espacio de coordenadas, nulabilidad ni ownership de `x`/`row`/`base`/`stats`/`saver`; todo parámetro y toda variable local con rol/unidad/efecto se documenta en su declaración, y si el nombre contradice la doc se renombra. Se aplica retroactivamente a cualquier cabecera que se toque. Regla detallada: `docs/engine/architecture/CODING_STYLE.md` §Documentación de código.

- **La documentación de un tipo no repite reglas transversales** (sin punteros crudos, sin heap/STL, sin excepciones, sin backend): eso es estilo global y vive en `CODING_STYLE.md`/este documento. La doc de la clase describe su contrato específico (unidades, rangos, lifetime, coste, pre/post, fallos) y solo menciona una restricción global si cambia **cómo se usa** ese tipo (p. ej. memoria Chip, buffer que debe sobrevivir).

### 1.3 Política de documentación y referencias

- **Preservar e indexar solo la mejor información**: ante un documento, manual o fuente que duplique contenido ya cubierto, comparar la calidad de ambos y quedarse solo con la mejor versión (o sintetizar en un único documento). No mantener dos fuentes que digan lo mismo.
- Al incorporar una referencia externa (manual, repo, curso, ficha), comprobar primero si ya existe algo equivalente en `docs/` y decidir: sustituir si la nueva es superior, componer solo si aporta algo distinto sin repetir, o descartar si es inferior o duplicada. Documentar el resultado final, no el proceso.
- **No incluir metainformación de proceso en los documentos de referencia**: fechas de edición/limpieza, «OCR corregido», «actualizado en <fecha>» o decisiones de ingesta no van en el contenido de la referencia ni de su índice; van en el mensaje de commit o, si procede, en una bitácora separada (`docs/guides/roadmap/`, `docs/debugging/`).
- Los índices y README de `docs/` deben apuntar solo a lo que existe y es canónico; si se elimina un documento, actualizar todos los enlaces en la misma pasada.
- **Todo documento de hallazgo o investigación queda indexado por tema en la misma pasada**, en dos niveles: (1) su README de carpeta (`docs/debugging/README.md`, `docs/reference/emulators/README.md`, …) con una fila descriptiva, y (2) si un programador lo buscaría por tema al tocar un dominio, una entrada en la tabla «tareas → documentación» de `docs/ai-dev-environment/DOC-MAP-PRINCIPAL.md` §3. Un hallazgo citado desde el código debe ser localizable por quien vaya a tocar ese código. El **nombre** del fichero es kebab-case, con prefijo `NNN_` solo si el doc es de una demo concreta; los documentos existentes con `MAYÚSCULAS_CON_GUIONES_BAJOS` conservan su nombre (son canónicos): la convención aplica a ficheros **nuevos** y no se renombra en masa. Se verifica con `node tools/check/doc-index.mjs` (áreas declaradas en `tools/check/doc-index-areas.txt`, sin tocar código; corre en `tools/run-host-tests.sh` y `tools/test-regression.sh`).
- **Los enlaces relativos de la documentación no deben quedar rotos**: `node tools/check/links.mjs` los valida y corre en `tools/test-regression.sh` y `tools/run-host-tests.sh`. La deuda histórica se acepta de forma explícita en `tools/check/links-baseline.txt`; regenerar con `--update-baseline` solo si se decide aceptar roturas nuevas.
- Protocolo detallado de ingesta de repos/referencias externas: §6 de `docs/ai-dev-environment/DOC-MAP-PRINCIPAL.md`.
- **Consultas a IA externa (Grok): preguntar SIEMPRE en inglés** (responde mejor en ese idioma). Si la consulta se redacta primero en castellano, guardar también la versión en inglés (`*-en.md`) y pasarle esa. Las consultas autocontenidas viven en `docs/debugging/investigaciones/consultas/` (`consulta-*.md`, con su README índice).

### 1.3.1 Persistencia de reglas importantes

- Una regla importante de diseño, seguridad o rendimiento **no queda vigente por estar solo en un README, `VALIDATION.md` o documento aislado**. Debe persistirse en el sitio que se consulta por defecto: `AGENTS.md`/router, la cabecera del tipo/API o, mejor, un `static_assert`, test o gate que falle. Si se desarrolla en un documento, se enlaza desde `AGENTS.md`/router y se añade la comprobación automática si es posible. Una regla que solo vive en la demo de turno se considera no persistida.

### 1.4 Encoding y finales de línea

- **Todos los archivos de texto del repo deben ser UTF-8 válido (sin mojibake).** Tildes, `ñ`, `—`, `→`, `≈`, `≤`, `∝`, `φ`, etc. deben quedar en UTF-8 correcto. Evitar añadir BOM.
- **NO editar archivos con `Get-Content`/`Set-Content` de PowerShell**: por defecto `Get-Content` lee UTF-8 y `Set-Content` escribe Windows-1252, lo que **re-encoda** el archivo y pierde los caracteres no representables (`→` → `?`, `≤` → `=`). Es la causa del mojibake (UTF-8 doblemente codificado) detectado en el repo.
  - Usar las herramientas de edición del agente (escriben UTF-8) o `sed -i` de Git Bash (preserva bytes).
  - Si hay que usar PowerShell, forzar `-Encoding utf8` en lectura **y** escritura (`Get-Content -Encoding utf8 … | Set-Content -Encoding utf8 …`) y verificar después con `node tools/check/encoding.mjs`.
- **No pasar texto con tildes por un here-string de PowerShell a Node/Python**: la consola lo convierte a `?` antes de que el script lo vea. Escribir el script `.py`/`.mjs` en UTF-8 con la herramienta de edición y ejecutarlo, o editar el archivo directamente.
- **Finales de línea LF**: el repo usa LF. `Set-Content` de PowerShell también convierte LF→CRLF (diff de archivo completo). No introducir CRLF en fuentes/docs nuevos; el único archivo CRLF admitido es el manual AHRM ingerido (`docs/reference/ahrm/`).
- **Check obligatorio en CI**: `node tools/check/encoding.mjs` falla si algún `.cpp/.hpp/.md/.mjs/.sh/…` no es UTF-8 válido o contiene mojibake. Ya está integrado en `tools/test-regression.sh` y en la pasada completa de `tools/run-host-tests.sh`. Para reparar mojibake: decodificar el run de no-ASCII como cp1252 → UTF-8 (reversible, varias pasadas), nunca reescribir el archivo entero.

### 1.5 Evidencia

- No afirmar que una funcionalidad funciona sin evidencia reproducible de esa funcionalidad concreta.
- **El alcance de la afirmación no puede exceder el de la prueba.** Enumerar los grados de libertad del sistema (planos, ejes, buffers, regiones, fases temporales, caminos de código) y decir **qué cubre la medición y qué no**; lo no cubierto queda **SIN VERIFICAR**, nunca «correcto». Ejemplo real: medir que «la franja central traslada verticalmente de forma uniforme» **no** autoriza a decir «el scroll es correcto» (no cubre sincronía entre planos, eje X, ni la zona de la ventana que el screenshot recorta). Prohibido extrapolar de un subconjunto al todo o de un caso favorable al caso general; al informar, usar «correcto **en el alcance probado** (…), sin verificar (…)».
- Distinguir siempre entre indicios, validación parcial y evidencia concluyente; una compilación, un test host o una imagen que cambia no prueban por sí solos continuidad visual ni corrección del hardware.
- Si faltan herramientas para observar el comportamiento real (por ejemplo, registros Copper efectivos, punteros BPL por frame o ciclos del Blitter), declararlo explícitamente y no presentar una hipótesis como resultado. Si una herramienta de observación da resultados no fiables (p. ej. la captura de ventana del MCP), **arreglar la herramienta** antes de seguir diagnosticando con ella.
- Probar primero el caso límite relevante y solo después documentar o afirmar que el cambio está resuelto.
- **Reproducir el fallo en una sonda mínima antes de arreglarlo** (§1.17): si no está aislado, no hay evidencia de que el arreglo sea el correcto.

### 1.6 Próximos pasos al final de cada turno

- Al cerrar cada turno, incluir una sección **«Próximos pasos recomendados»** con entre 3 y 5 propuestas concretas, ordenadas por prioridad y orientadas al objetivo activo.
- Si el trabajo pertenece a un roadmap, indicar el siguiente paso verificable de ese roadmap y su valor; no proponer tareas genéricas ni repetir pasos ya completados.
- Si el roadmap queda cerrado, decirlo explícitamente y proponer el roadmap o frente de trabajo siguiente para que el usuario pueda elegir.
- Si hay un bloqueo que impide completar el objetivo, nombrarlo y proponer la acción mínima para resolverlo.

### 1.7 Buscar antes de implementar

- **Nunca implementar una utilidad o API del engine sin comprobar antes que no existe ya.** Antes de escribir `draw_text`, una fuente, un blit, un driver o cualquier ayuda reusable, buscar en `engine/include/`, `demos/` y `tools/` (grep por nombre y por concepto: «text», «font», «blit», «surface», «scene», «palette»…) y en los índices de `docs/` (`DOC-MAP-PRINCIPAL.md`, READMEs, roadmaps).
- Para **constantes, máscaras y valores mágicos**: `node tools/analyze/duplicate-constants.mjs` lista los valores ya declarados bajo **otro nombre** en otro fichero (evita duplicar; p. ej. cazó `kBlitterMintermCopyC`/`blt_minterm_copy_c` y `kMintermAOrB` en `blob.hpp`). Si ya existe, se **reutiliza o se aliasa**; no se redeclara.
- Si ya existe (incluso en una demo): **reutilizar, generalizar o subir al engine**, nunca duplicar. Una implementación local en una demo que sirve a otras debe promoverse a `engine/` como utilidad reutilizable.
- Antes de añadir un archivo nuevo en `engine/`, listar los helpers existentes del dominio y decidir explícitamente: ¿esto ya lo cubre `X`? ¿Puedo extender `X` en vez de crear `Y`?
- **Herramientas externas, assets y parámetros: buscar antes de pedirlos.** Antes de solicitar al usuario rutas, binarios, flags o assets (p. ej. `png2amiga`, una TMX o una paleta), buscar en `docs/tools/` (catálogo en `docs/tools/png2amiga-cli.md`), `docs/reference/`, `tools/`, `assets/`, los READMEs y los repos hermanos. Si está documentado, usarlo; solo pedir lo que no exista o esté fuera del workspace, citando la búsqueda realizada. Pedir un dato ya documentado es un error de proceso.
- Aplica también a **fuentes, tablas y glifos**: buscar si el carácter/glifo ya está antes de redibujarlo.
- Un commit que añade algo que ya existía como duplicado se considera un error de proceso.
- **Gate mecánico (no basta la buena intención)**: `tools/check/prior-art.mjs` (suite) exige que toda demo/juego que use un patrón de bajo nivel ya abstraído por el engine (reglas en `tools/check/prior-art-rules.txt`, p. ej. dibujo de objetos con `planar_band.hpp`/`blob_batch.hpp`/`add_world_bitmap*` frente a `eng/scene/actor.hpp`) **declare la búsqueda previa** en su README bajo `## Búsqueda previa`, citando el patrón y al menos un símbolo candidato del engine (se verifica que exista). El baseline solo admite demos históricas y puede encoger, no crecer. Ejecútalo antes de dar por buena una demo: `node tools/check/prior-art.mjs --list`.
- **Documentación de demo obligatoria (gate `demo-docs`)**: toda demo lleva, junto a sus fuentes (`src/`), un **`INTENT.md`** (qué hace, qué pretende demostrar, elementos en pantalla y su evolución temporal) y un **`VISION.md`** con la evaluación del modelo de visión. La evaluación final usa el **prompt canónico** (`tools/analyze/vision-prompt.txt`, idéntico para todas las demos y SIN pistas) vía `tools/analyze/vision-final.mjs`; las preguntas concretas por entidad son solo para depurar (`vision-run.mjs`) y no entran en `VISION.md`. El gate (`node tools/check/demo-docs.mjs --list`) exige secciones, contenido mínimo y el prompt verbatim; baseline solo para demos históricas.

### 1.8 Contexto técnico

- **Antes de implementar cualquier mecanismo técnico** (registro o comportamiento de hardware, protocolo, formato, peculiaridad del toolchain o del chipset), **localizar y leer la documentación de referencia relevante**. No inventar ni descubrir por prueba y error.
- Fuentes preferentes: `docs/reference/ahrm/` (AHRM 3.ª), el repo hermano `../amiga-bootcamp/` (p. ej. `01_hardware/common/cia_chips.md`, `video_timing.md`, `dma_architecture.md`), los headers del SDK (`…/opt/m68k-amiga-elf/sys-include/hardware/*.h`) y los datasheets.
- Si no existe doc en el repo, **traerla o crearla antes de programar** (regla de ingesta de referencias: buscar, comparar calidad, componer/sustituir).
- **Citar la referencia** (ruta del doc, datasheet, sección) en el comentario del código y en el commit.
- Ejemplo (2026-09): el timer de CIA no recargaba por poner `CRA bit3 RUNMODE=1` (one-shot); leer `cia_chips.md` lo documenta como «0 = continuo» y fue la corrección directa.

### 1.9 Commits por turno

El objetivo es que el usuario pueda **revisar** el trabajo antes de que se consolide en git.

- **Al comenzar un turno**, hacer commit de lo que quedó **sin commitear** del turno anterior (solo lo hecho en el hilo actual), ya revisado.
- El trabajo producido en el **turno en curso** no se commitea en ese mismo turno, aunque complete una tarea pendiente o un arreglo: se deja sin commitear para que el usuario lo repase, y se commitea al inicio del turno siguiente salvo que el usuario pida lo contrario.
- No incluir en ese commit cambios ajenos al hilo actual.

### 1.10 API pública y backends

- La lógica de demo/juego incluye la **fachada** `eng/api/api.hpp` (un solo include con la API estable) y, si es una demo Amiga, su backend. No acumular includes sueltos de `eng/core`, `eng/engine.hpp`, `eng/graphics/composition`… salvo lo que no cubra la fachada (3D, efectos, utilidades concretas).
- La lógica de demo **no nombra tipos del backend** (`AmigaBackend::C2p4State`, `…::OrBobEntry`, `…::LineEorParams`): usa el **tipo de dominio** (`eng::graphics::C2p4`/`OrBob`/`LineEor`) o la API del seam (`FramePlan`, `Rasterizer`, `DrawTarget`). El backend se instancia en `main()` y se pasa al `Engine`.
- El backend no expone registros ni punteros a la app; si una demo necesita un valor preparado por hardware, se declara en la capa de dominio y el backend lo **aliasa** (ver `docs/engine/architecture/ENGINE_STRUCTURE_REVIEW.md`).
- **API público final**: debe ser **lo más intuitivo y simple posible** y **no restringir funcionalidad** (ver §1.1 de `docs/engine/architecture/PUBLIC_API.md`). Las interfaces **intermedias** del engine pueden ser técnicas; lo que consume el juego, no. Mientras falten módulos, se escribe el API de lo que ya existe y se adapta después. Al tocar un módulo, preguntar «¿cómo lo pediría un juego?».
- **Menos recursos en runtime = mejor opción (prioridad de diseño).** Ante varias soluciones válidas, elegir la de **menor coste en CPU/DMA/memoria en ejecución**. Resolver en **compilación** lo que se pueda (`template`/`constexpr`/disposición fija; **cero heap, cero cola, cero despacho dinámico**) y dejar la sobrecarga de runtime solo como **último recurso** (cuando no hay otra). La opción elegida debe además **simplificar el uso** (ladrillos que encajan). Aplica a toda decisión de arquitectura (capas, colas de intenciones, drivers, efectos), no solo a la de este hilo.
- **Fast RAM**: los juegos detectan en **runtime** si hay Fast RAM (Agnus no la ve, CPU a plena velocidad) y la usan para tareas intensivas de CPU. **No** usar Slow RAM para eso (comparte el bus DMA pero Agnus no la ve: lo peor de ambos).
- **Memoria DMA = tipada por banco (Chip), y el compilador lo exige.** Ningún buffer que el hardware lea por **DMA** (Copper, `BPLxPT`, sprite `SPRxPT`/`DATA`, blitter, audio) puede llegar como `Span`/`TaggedSpan` **sin banco**: la API debe llevar el banco en el **tipo** (`Address<MemoryKind::Chip>`, `MemView<Tag, MemoryKind::Chip>`/`ChipView<Tag>`, `Block<Tag, MemoryKind::Chip>`) de modo que pasar RAM **Slow/Fast** (o una `Span` agnóstica) **no compile**. Un `Span<T>` suelto que termina en DMA es un **agujero de tipos**: la procedencia la garantiza la **fuente** (`Block<Tag, Chip>`, `as_chip`), nunca se inventa ni se reinterpreta. Ver `engine/include/eng/core/types/typed.hpp` y `docs/engine/architecture/INTERNAL_TYPE_SYSTEM.md`.
- **Operación de hardware acoplada = UNA API con TODOS los elementos (tipados); las formas parciales NO se exponen.** Si el hardware exige N cosas acopladas para que una técnica sea correcta, la firma las pide todas (o el tipo las contiene): una variante con un subconjunto es **incorrecta por construcción** y no debe existir en la API. Ejemplos: `BPLCON0` solo por `bplcon0_for` (constructor único, `COHERENCIA_DE_SETUP.md`); armar/rearmar un canal de sprite exige `POS`+`CTL`+**`SPRxPT`→estructura tipada** (`emit_sprite_horizontal_rearm(r, ChipView<SpriteTag>)` — una forma POS+CTL+DATA sin PT es incorrecta: el fetch del DMA pisa los registros, `winuae/sprite-dma.md` §Armado de un canal); la `SpriteLineLayer` no se configura sin su tabla de DATA (`configure` la exige y la valida). Señal de alarma al diseñar: «esta API permite configurar la operación a medias» → cerrar la forma parcial (tipo/argumento obligatorio) o añadir validador de setup (`eng::setup`). El coste de una API más verbosa se acepta a cambio de que el estado incorrecto **no sea representable**.

- **Sin punteros crudos ni aritmética de punteros en la lógica (obligatorio).** Un `Tipo*` que observa un objeto (miembro, parámetro, retorno o local) se sustituye por **`eng::Ref<T>`** (anulable), **`eng::NonNull<T>`** o una **referencia**; los buffers, por `Span`/`ChipView`/`MemView`/`Block`; las direcciones DMA, por `Address<Chip>`/`BlitPtr`. Un parámetro opcional de cache/telemetría va como `eng::Ref<T>` o referencia, **nunca** como `TilePatchStats*`/`MapCellSaveCache*`. **No se recorre memoria con `p++`, `p + n`, `p[i]` ni `&p[off]`**: el offset se calcula como entero y se aplica con `Address`/`BlitPtr`/`Span::subspan`/`MemView::subview`; el único `T*` admitido es un local transitorio de frontera hardware (`Address::ptr()`/`ChipView::raw()`), sin avanzarlo. El gate `tools/check/raw-pointer-members.mjs` vigila el engine; la frontera de hardware se cita en el comentario. Detalle: `CODING_STYLE.md` §Seguridad de tipos sobre punteros crudos.

- **Datos poli-layout = tipo/escritor, nunca `Span<u16>` ambiguo.** Si el consumidor interpreta los words de una imagen de forma distinta según el camino (p. ej. sprite HW simple con DAT/DATB intercalados frente a par *attached*/BOB con planos contiguos), el layout se declara en el dato (`Visual::layout`: `InterleavedDma` o `PlanarContiguous`) y el consumidor lo valida (`visual_is_attached_pair`, `cook_attached_pair(const Visual&, ...)`). El código nuevo escribe arte con los escritores tipados (`eng::graphics::HwSpriteWriter<2>`/`<4>`) que empaquetan el layout correcto y devuelven el `Visual` ya etiquetado; no se empaquetan words a mano ni se confía en que el llamador recuerde el formato. Un `Span<u16>` plano sin layout para datos que el hardware/consumidor interpreta es un agujero de tipos, igual que pasar RAM Slow/Fast a DMA.

### 1.10.1 Fachada de juego: intención, no motor (obligatorio al escribir juegos/demos)

- **El juego declara intención; el motor la materializa.** Un juego/demo nuevo usa `eng::amiga::run_demo`/`App` + `GameDisplay`, las fachadas del planner (`eng::TilemapWorld` o `app.bitmap_stage()` con `ScenePlan`/`ScrollPlan`, o `eng::TileScroll`/`LevelPresenter`), `SpriteDirectorPass` (`bind` diferido si el host lo posee el `App`; o `TilemapWorld::add_actor`), `App::audio_init`/`define_sfx`/`play_sfx`/`play_music` y HUD incremental con `eng::hud::HudTextRow`. **No** nombra `XlimitedDisplayComposer`, `FramePlan`, `Block<Tag>`, `CopperIntent`, `configure_memory`, `takeover`/`install`, planos, el backend ni los motores concretos (`DpfWorld`/`FlatScrollLayer`/`XlimitedScene`) en la lógica: los elige el planner (`apply_scene_plan`, `HOST-539`). Si algo obliga a bajar, falta una abstracción del engine: se añade al engine y se documenta; no se deja como plomería en el juego.
- **HUD caliente = delta.** Los valores que cambian (marcador, vidas, tiempo) se pintan con `HudTextRow` (solo las celdas de 16 px cuyo par de glifos cambió, `HOST-536`). `HudStrip::clear()`/`apply()` son de setup o cambio de escena; `clear()` es O(bytes) directo. Un `clear()`+`apply()` por evento cuesta ~1,4 M ciclos (medido en 227) y tumba el presupuesto de 50 fps. El **HUD de host** (`HostHud::tick` cada frame para la ventana de fps; `HostHud::draw` a baja cadencia, p. ej. cada 128 frames) no se redibuja cada 8 frames: `draw` cruza a UaeLib del host y puede costar un VBlank, y con audio activo tumba el presupuesto (DT-052: 44,4 → 49,65 fps en `500_caverna`).
- **Audio de juego = por nombre.** `app.audio_init()` (tras el takeover), `app.define_sfx(nombre, eng::audio::SfxSpec)` con muestras del manifiesto (`kind:"sample"`), `app.play_sfx(nombre)` y `app.play_music(nombre)`/`stop_music()`. El `GameAudio` del backend aplica cooldown/instancias/prioridad/ducking y el `App` lo poda por frame y avanza la música en VBlank; el juego no ve `SfxMixer`, `SfxDef`, canales ni `P61`. El mixer de Photon es de configuración fija y su coste se mide con la sonda `CAVERNA_CIA_PROBE` (`eng::os::ticks_now()`, CIA-A Timer B) en WinUAE, emulador de confianza; no requiere un A500 físico como criterio de cierre (ver `AUDIO_MIXER.md` §Rendimiento); OctaMED/AHX quedan fuera del cierre A500 (P61/Protracker).
- **Presupuesto consultable.** `app.frame_budget()` devuelve `FrameBudgetReport` (Blitter, bus A500, sprites, audio, Chip); `within_budget()`/`over_budget_flags()` son la lectura de juego para `eng::budget_degrade`/`actor_animation_state`. Las medidas de fps se aceptan por **mediana de ventanas** (`tools/debug/measure-fps.mjs`, PASS ≥49).
- **Validación de consumidores**: `games/500_caverna` (`eng::TilemapWorld` Dpf + App + assets por manifiesto + audio con `src/audio-gate.sh`; sonda opcional `CAVERNA_CIA_PROBE` con `os::ticks_now()`/CIA-A Timer B para coste de audio/HUD en ticks de invitado) y `227_platform_nav_level` (`eng::BitmapStage` + `SpriteDirectorPass` + `HudTextRow`).

### 1.11 Genericidad de las cabeceras

- Una cabecera del engine debe ser **genérica sobre lo que varía** (escalar, dimensión, capacidad, política) siempre que el algoritmo no dependa de un tipo concreto. **No** fijar `s16`/`float`/`u32` en la firma si el algoritmo vale para cualquier tipo con las operaciones requeridas.
- Usar el **patrón del repo**: `template <class S>` con `eng::math` (`Vec<2,S>`, `scalar_traits`, `scalar_sqrt`, `div_norm`/`mul_norm`) para el escalar; parámetros `constexpr` de plantilla para capacidades; `Span`/vistas para buffers. Ejemplos de referencia: `eng/ai/steering/steering.hpp`, `eng/core/math/linalg.hpp`, `eng/core/math/geometry.hpp`.
- Si una parte **no** puede ser genérica (p. ej. una fase amplia atada a `s16`), **decoplarla como política de plantilla** o recibirla como parámetro, en vez de hardcodear el tipo en el algoritmo. Ejemplo: `eng/ai/steering/crowd.hpp` (`Crowd<S, Broadphase>`).
- El test host de una cabecera genérica debe ejercitarla con **al menos dos escalares** cuando aplique (p. ej. `s32` y `float`), además de los casos límite.
- Al tocar una cabecera existente, preguntar «¿esto vale solo para este tipo?»; si la respuesta es sí y no hay motivo, generalizarla en la misma pasada.
- **Una cabecera de plantilla no impone el escalar ni arrastra su implementación.** El escalar (o cualquier representación concreta: `Fixed`, `MiniFloat16`, `float`…) es **parámetro de plantilla**; la cabecera usa solo el **vocabulario genérico** (`scalar_traits`, `scalar_const`, `mul_norm`/`div_norm`, `fbm2`, `worley2`…). Por tanto **no** debe `#include` la cabecera de un escalar concreto (`eng/core/math/fixed.hpp`, `eng/core/math/minifloat.hpp`) ni su soporte matemático (`fixed_math.hpp`, `minifloat_math.hpp`), ni fijar un alias interno del estilo `using MF = MiniFloat16;`. Un backend con `float` nativo debe poder instanciarla con `float` sin traerse `Fixed`/`MiniFloat16`, y viceversa. **Prevalece el algoritmo; el escalar lo elige el consumidor** (el host/test puede incluir el escalar que quiera y pasarlo como `Fx`).
- **Test negativo obligatorio**: instanciar la cabecera con **dos escalares distintos** (p. ej. `float` y `Fixed<s16,12>`) demuestra que no impone uno. El gate `tools/check/generic-headers.mjs` cierra el caso estático (tipo concreto o include de escalar en cabecera genérica → falla) y vigila con tope por fichero los tipos crudos en contexto genérico (`generic-headers-raw-baseline.txt`, solo puede bajar).
- **La plantilla no se ata a un tipo de dato concreto.** Un `template` cuyo algoritmo vale para varios tipos (`u8`, `s16`, `q12`/`Fixed`, `float`…) no fija el tipo en ningún punto —campos internos, `ct_array<s32,…>`, retornos, parámetros o alias `using T = s16`—: el tipo que varía (también la **representación de salida** de un generador o tabla) es **parámetro de plantilla** (con defecto si no debe romper los usos existentes) o **punto de extensión** (`scalar_traits`, `numeric_traits`, `scalar_const`…). Si un tipo concreto necesita comportamiento o representación propia, se aporta como **especialización explícita** del template para ese tipo (patrón del repo: `scalar_div<Fixed<…>>`, `scalar_sqrt<Fixed<…>>`, `FixedSineTable<R,E,Size,Iter>`), no con ramas internas que asuman el tipo. Ejemplo ya aplicado: `SineTable<Amp, Steps, T, Offset>` (con la conversión de muestra `sine_sample<T>` especializada por `Fixed`) y las ondas de `audio/wave_tables.hpp` (`wave_traits<T>` con `synth_tone<Len,T>`). El test negativo con dos tipos distintos es obligatorio también aquí. Detalle: `docs/engine/architecture/CODING_STYLE.md` §Reglas obligatorias de diseño.
- **Generalista primero; la optimización es una ruta interna, no una API.** Toda función o método nuevo se diseña para el **caso general** (p. ej. cualquier número de planos, cualquier color/valor, cualquier tamaño que el algoritmo permita) con **argumentos de función** o **parámetros de plantilla** — nunca con un caso concreto en el nombre o en la firma (`…_mono`, `…_1bpp`, `…_4planos`, `…_320`). Si hace falta una ruta rápida para un caso concreto, vive **dentro** de la misma función (rama sobre el argumento, `if constexpr`, **especialización de plantilla**): la API general no cambia y sirve también el caso rápido. Prueba al declarar: **«¿esto valdría igual con N planos / otro color / otro tamaño?»**; si no, decidir si la restricción es del **algoritmo** (va documentada en la firma, con la alternativa general citada) o de **implementación** (no debe verse desde fuera). El test cubre el caso general y contrasta la equivalencia si hay ruta especializada. Regla completa y ejemplo real (`store_mono_word`→`store_plane_word`, HOST-449): `CODING_STYLE.md` §Reglas obligatorias de diseño.
- **Las optimizaciones propias no deben OCULTAR defectos.** Sustituir una *libcall* (`__mulsi3`, `__divsf3`…) por una rutina propia quita la señal barata que delataba coste/incorrección. Regla: **nunca** hacerlo sin (a) un **test de equivalencia contra una referencia independiente** (operación nativa o algoritmo clásico; idealmente byte a byte) y (b) comprobar que el binario **sigue en 68000** con `node tools/analyze/asm-audit.mjs <elf>` (falla si hay **68020+/FPU**: `muls.l`, `fmove`, `extb.l`, `bf*`, `cas.l`…). El silencio de las libcalls no es prueba de corrección. Ver `docs/reference/toolchain/m68k-gcc.md` §3.

### 1.12 Si el hardware no funciona: fuente del emulador

- **Disparador (obligatorio, sin decidir «si consulto o no»)**: en cuanto un mecanismo de hardware **no cuadre** —píxel/color que no sale, sprite tapado, elemento desplazado, fila/columna con basura, parpadeo, etc.—, **PARAR** y leer la fuente **antes** de construir diagnósticos o experimentos. No se redescubre por prueba y error lo que está escrito en la referencia. Índice «síntoma → fichero» y fichas por tema: [`docs/reference/emulators/winuae/README.md`](docs/reference/emulators/winuae/README.md).
- Cuando un mecanismo del chipset **no se comporta como se espera** y la documentación de referencia (`docs/reference/ahrm/`, `../amiga-bootcamp/`, datasheets) no lo explica, la **implementación del emulador es la referencia de facto**: leer su **código fuente**.
- **Fuente local**: `../WinUAE-DBG/`. Ficheros clave: `custom.cpp` (registros custom: handlers de escritura/lectura, p. ej. `CLXCON`/`CLXDAT`), `drawing.cpp` (render por píxel/línea: colisión, sprites, playfield), `include/custom.h` (mapa de registros), `cfgfile.cpp` (preferencias como `collision_level`).
- **Procedimiento**: (1) localizar con `grep -rnE '<REG>|<término>'`; (2) leer el handler en `custom.cpp` y la lógica por píxel/línea en `drawing.cpp`; (3) comprobar **preferencias** que puedan desactivar la función (p. ej. `currprefs.collision_level`); (4) contrastar con el AHRM y **anotar la discrepancia**; (5) validar en emulador con una demo (caso positivo **y** negativo).
- Documentar el hallazgo en `docs/reference/emulators/<emulador>/<tema>.md` (índice en `docs/reference/emulators/README.md`), citando **fichero y línea** (sin `fichero:línea` el hallazgo **no está hecho**). Ficha de referencia por **tema**: mecanismo observado (tabla `registro/handler/fuente`), contraste con el AHRM, implicación para el engine y enlaces al código que la usa. Ejemplo: [`winuae/audio-irq.md`](docs/reference/emulators/winuae/audio-irq.md) (IRQ de audio: `setirq`/`event_audxdat_func`, `AUDxLEN`/`AUDxLCH`, contraste AHRM `:4378`, y por qué el servicio de nivel 4 es el sitio del *swap*).
- **Completar la referencia**: si el emulador aclara o corrige la doc del manual, añadir la aclaración a la copia local (`docs/reference/ahrm/ERRATA_Y_NOTAS.md` o la ficha de técnica), indicando **de dónde se obtuvo** (emulador + `fichero:línea`).

### 1.13 Las demos son tutoriales

- **Toda demo debe poder leerse como un tutorial de cómo se programa el engine**: enseña el camino correcto (la fachada estable) resolviendo un caso concreto, no solo «funciona». El código es material didáctico de primera clase.
- **Comentarios al nivel de la intención**: cada bloque explica **qué** se hace con el vocabulario del engine (`App`/`Screen`/`Scene`/`BobLayer`/`RasterLayout`/`CopperIntent`…), **por qué** es así y **qué haría mal un lector** si bajara a bajo nivel; las decisiones no obvias (alineación, orden de registros, `MEMF_*`, límites de hardware) citan la referencia canónica.
- **Sin bajo nivel gratuito**: la lógica de la demo usa la fachada (`eng/api/api.hpp` + tipos de dominio); no nombra registros del chipset, punteros crudos, `BlitJob`, bancos de memoria ni tipos del backend. Si algo obliga a bajar, es una abstracción que falta (§1.10) y se resuelve en el engine — no se deja crudo en la demo.
- **El comentario enseña la regla, no el paso a paso de la máquina**: nada de narrar cronología ni intentos descartados (eso va a `docs/debugging/`); el `README.md` de la demo presenta el efecto, la técnica (con su ficha en `docs/reference/`) y el contrato que ilustra.
- **Números y líneas no obvias, justificados**: todo literal en una llamada a la API o en una operación cuyo propósito **no sea evidente al leerlo** lleva **comentario** (misma línea o encima) o un `constexpr` con nombre; y cualquier sentencia que no se explique sola lleva un **comentario de línea** (ver §1.16).

### 1.14 No cerrar el turno por criterio propio

- **El turno se cierra cuando el trabajo pedido está terminado, no antes.** No se corta por longitud, cansancio, presupuesto percibido ni por «dejar margen»: se sigue trabajando hasta completar lo encomendado.
- **Única excepción —discrepancia técnica—:** se corta el turno (y se **pregunta al usuario**) solo cuando se cree que **no se puede resolver un punto por una discrepancia técnica** y se prefiere su decisión antes de continuar. En ese caso, se nombra el bloqueo y las opciones concretas.
- Entregar trabajo **parcial como si fuera el final** sin que medie (a) trabajo terminado o (b) un bloqueo técnico declarado se considera un **fallo de proceso**. Si algo queda a medias, se dice explícitamente qué falta y por qué, no se disfraza de cierre.

### 1.15 Disciplina de coste de la máquina (68000 / A500)

- **Toda tarea de optimización —y todo código nuevo con impacto en rendimiento (es decir, siempre)— empieza leyendo [`docs/guides/optimization/METODO_OPTIMIZACION.md`](docs/guides/optimization/METODO_OPTIMIZACION.md)**: presupuesto de bus y mapa de contención antes de diseñar, la referencia medida como oráculo con las mismas herramientas, experimentos de una sola variable con coste predicho y criterio de falsación, y hot-patch antes que rebuild. Es obligatorio también para hilos nuevos.
- **Cada operación de un bucle cuesta ciclos y compite** con el Blitter, el Copper, los bitplanes y el resto del frame. Antes de poner una operación en un bucle **por píxel/línea o en el bucle de juego**, calcular su coste y decidir si cabe.
- **Nada de `*`, `/` ni `%` en bucles por píxel/línea o en el bucle principal** sin justificarlo con medidas. Alternativas obligatorias: **desplazamientos** para potencias de 2; **`constexpr`** para precalcular en compilación lo que depende solo de constantes (figuras geométricas, perfiles, tablas de seno, mapas de color) e **indexar** en runtime; **sumas/restas acumuladas** para funciones lineales; **tablas ROM** para las no lineales. Recordar que `*`/`/`/`%` de **32 bits** son **libcalls** (`__mulsi3` ~50 ciclos, `__udivsi3`/`__modsi3` ~150) y `divu.w` ~140.
- **Datos de rendimiento con significado, nunca tiempo de espera disfrazado de trabajo.** `cycles/frame` incluye la espera a VBlank y no es presupuesto de CPU: para analizar hay que publicar **trabajo real** (`W`: inicio de `update` a fin de `render`) y **peor frame** (`M`), y desglosarlo (`P`, jobs, celdas, Blitter). Nunca se presenta el suelo de VBlank como consumo. Si `M` supera un campo (141.984 ciclos PAL), ese es el frame que pierde el VBlank y el objetivo de optimización; si `W` y `M` difieren >2×, hay que explicar el pico (HUD, parche, burst) antes de dar la cifra.
- **Las medidas se guardan y se reutilizan.** Registrar `demo + commit + config + W/M/P + jobs/celdas` en el `VALIDATION.md`/bitácora y reutilizarlas mientras no cambie el código o la configuración. No relanzar la suite o el emulador para contestar una pregunta ya cubierta por una medida válida; si se repite, indicar por qué (cambio de commit/config/build). Un dato aislado sin commit/config no es evidencia.
- **Sincronización por señal:** las demos usan el latido de VBlank por IRQ + `Wait()` (`Engine::run_frames`, con `takeover_system()` cuando el runner corre bajo AmigaDOS). `run_frames_polling` es solo fallback justificado; no se usa para medir presupuesto de CPU.
- La explicación detallada (ciclos por operación, alternativas, verificación con `nm`/`asm-audit`) está en [§Disciplina de coste](docs/guides/optimization/OPTIMIZACION_GPP_68000.md).

### 1.16 Literales numéricos semánticos y comentarios de línea

- Los literales con significado deben quedar explicados en el mismo uso o en un comentario inmediatamente anterior; si la explicación necesita contexto, enlazar/citar su fuente canónica. Se pueden dejar como literales cuando la constante nombrada añadiría ruido.
- Usar `constexpr` cuando el valor tenga un nombre de dominio claro, se reutilice o haga más legible la configuración. Mantener el conjunto pequeño y coherente; no crear una constante por cada número. Antes de declarar límites derivados del hardware, buscar y reutilizar los existentes.
- Ejemplo: `mark_failed(status, 0x00021303u)` debe documentar qué etapa de init representa o usar un identificador semántico si esos códigos se consultan en más de un sitio. En cambio, dimensiones y factores usados una sola vez pueden seguir literales si el comentario cercano explica su papel.
- **Números en operaciones y llamadas a la API**: si el propósito de un literal **no es evidente al leerlo**, **justificarlo con un comentario** (en la misma línea o justo encima) o darle un nombre `constexpr`. Aplica a llamadas de configuración y a operaciones aritméticas/bit a bit. Ej.:
  ```cpp
  // 384K chip (bitplanes + copper + sprites), 8K slow (Bogo), 8K fast.
  backend.configure_memory({ 384u * 1024u, 8u * 1024u, 8u * 1024u });
  ```
- **Comentario de línea cuando el código no se explica solo**: si una sentencia no deja claro **qué** hace o **por qué** usa ese valor, añadir un **comentario de línea** (en la misma línea o justo encima). Ej.:
  ```cpp
  // Registros de display: BPLCON0/BPLCON1/DIWSTRT/DIWSTOP; 40 B/fila, 4 planos, 320x256.
  sched.emit_planes_display(0x2c81, 0x2cc1, 0x0038, 0x00d0, kBytesPerRow, 0x4200,
                            kPlanes, m_bitplane.mem_view_chip(), kPlaneBytes);
  // `v` = valor 1..3 del pixel; bit 0 -> DAT, bit 1 -> DATB (bit 15 = pixel 0, a la izquierda).
  if ((v & 1u) != 0u) { dat = static_cast<eng::u16>(dat | (0x8000u >> px)); }
  ```
  Ver también §1.13 (comentarios didácticos: **qué**, **por qué** y **qué haría mal** un lector).

### 1.17 Depurar: aislar el fallo en una sonda mínima (obligatorio, antes de arreglar)

- **No se depura sobre la demo/juego compleja.** Un programa que anima, rota, usa doble buffer y varias capas mezcla demasiadas variables para distinguir causas: **simplifica y reproduce EXCLUSIVAMENTE lo que falla**, sin ruido de todo lo demás.
- **La sonda mínima** es una prueba pequeña, **estática y determinista** siempre que se pueda: una sola postura/instante, sin animación ni doble buffer si no es imprescindible, el menor número de elementos y una sola variable. Debe **fallar de la misma forma** que el caso real; si no reproduce el fallo, la sonda no es la correcta: se simplifica más, no se vuelve a la demo.
- **Analiza la salida real en cada paso**: framebuffer/planos (volcado o captura), variables del programa, registros, contadores, telemetría, un test host/on-target con veredicto. No se «razona» sobre registros cuando se pueden mirar los píxeles.
- **Arregla y verifica con A/B**: una sola constante o un pequeño cambio, y evidencia de que la sonda pasa (y de que **falla** con el comportamiento anterior, para demostrar que el test caza el fallo).
- **Sube de peldaño**: cuando la sonda pasa, escribe otra prueba **un poco más compleja** (también estática si es posible) y repite el ciclo, hasta cubrir el caso real. La demo compleja es el **veredicto final**, nunca el banco de depuración.
- **Cada experimento, una hipótesis y una variable.** Prohibido el prueba y error masivo sobre la demo: si un mismo error no se resuelve tras 3–4 iteraciones en la sonda, para y replantea (o pide orientación) en vez de seguir tocando la escena.
- **Aislar cada clase de fallo por separado antes de ampliar la escena.** Para polígonos, validar en este orden: winding/normales con una sola malla estática y caras de colores contrastantes; near y cada borde de viewport con una sola cara; clipping/culling de una primitiva bajo poses yaw, pitch y compuestas; oclusión con solo dos sólidos y una pose fija; por último trayectoria y movimiento. No usar una escena con varios objetos animados, doble buffer y varios ejes como primera sonda: conservar únicamente los elementos necesarios para reproducir el síntoma.
- **Separar el presupuesto de Fake del contador de Fakes.** El margen de guarda es desplazamiento acumulado desde el último Full. Calcular y probar el pan proyectado por actualización: el offset puede avanzar varios píxeles por Fake; si se agotaría la guarda, solicitar Full y mantener la imagen anterior clampada dentro del margen mientras se prepara/publica el doble buffer. K es un límite superior por coste, no una autorización para exceder la guarda. Probar al menos dos velocidades compuestas y verificar telemetry, offset y diff de píxeles.
- **No añadir complejidad solicitada hasta que las sondas parciales pasen.** Nuevas entidades móviles se integran después de tener evidencia separada de clipping/culling, winding exterior, oclusión y continuidad de Fake; asignar colores contrastantes a las caras para que un winding invertido o una oclusión incorrecta no quede oculto por el mismo color.
- **Documenta el fallo en la sonda**: deja el test/la sonda en el repo (host u on-target con `detail`), de modo que el siguiente lo repita sin pensar.
- Aplicación real (2026-10): el «residuo del borde derecho» de la 088 no se resolvió persiguiéndolo en la demo con deriva; se aisló con una sonda estática (`tests/amiga/l1_backend/003_plane_fill_bounds`: cinco caras sintéticas, una pasada), un modo «solo contornos» y un test CPU, y solo después se re-verificó la demo. Ver `PROTOCOLO_ETAPAS_GRAFICOS.md` §4 (primitiva aislada) y `DEMO_AND_DEBUG_LESSONS.md` §4.
### 1.17.1 Estado runtime: dirección y fase antes de diagnosticar

- **Nunca calcular `.data`/`.bss` como `baseText + offset ELF`.** Los segmentos se relocalizan por separado. Usar las bases de sección publicadas por el canal lateral (`state.sections`, `baseText`/`baseData`/`baseBss`) o cargar símbolos con `add-symbol-file` y la base correcta. Si una lectura no cuadra, comprobar primero la dirección antes de culpar al estado.
- **Verificar la dirección con un centinela/magic y vecinos conocidos.** Una sonda canónica deja un `magic` buscable y canarios antes/después del objeto; si el valor leído no está flanqueado por ellos, la dirección es sospechosa.
- **Toda observación debe registrar dirección, fase y frame.** Un `count == 0` sin `PC`, `frame`, `baseText`/`baseData` y si `init` ya ocurrió no es evidencia de corrupción. Es obligatorio distinguir “aún no inicializado” de “reiniciado”.
- **No sincronizar con retardos ciegos.** Para inspeccionar después de `init`, usar un flag de estado, `mark_ready`, un breakpoint o una espera por condición; nunca un bucle de millones de iteraciones que permita muestrear la fase equivocada.
- **Antes de afirmar que algo “se resetea”, enumerar los escritores al campo.** Desensamblar y localizar stores; usar un watchpoint con valor/máscara (`write == 0`) para capturar el `PC` exacto. Si solo aparecen incrementos y rollbacks, el 0 puede ser un estado previo, no una escritura.
- **Los tests de límites deben comprobar contenido, no solo ausencia de desbordamiento.** Para texto/HUD: prefijo conservado, longitud útil, terminador, `truncated()` y canarios. Un test que solo mira “no escribe fuera” puede pasar con la línea vacía.
- **Recompilar la sonda tras cambiar una estructura.** Un binario viejo con `SpriteDesc`/`Pool` de otro tamaño produce offsets falsos; validar `sizeof`/`offsetof` o usar símbolos del ELF recién construido.
- **Separar la observación de la hipótesis.** “Lee 0” es un hecho; “el contador se resetea por corrupción” es una hipótesis que exige un write capturado. Documentar la conclusión solo cuando ambas coincidan.

### 1.18 Elegancia, claridad y decisiones de diseño

- **Antes de escribir código, considera al menos dos opciones** y elige la **más simple, clara y legible** que cumpla el contrato. La elegancia no es estética: menos estados imposibles, menos plomería y menos conocimiento de bajo nivel en el llamador.
- **Prohibidos los literales opacos** (hexadecimales, números mágicos) en llamadas y APIs. Usa un `enum class`, un tipo, una constante con nombre o un parámetro de plantilla; documenta unidades, rango y significado. Ejemplo: `mark_failed(g_eng_run_status, Fail::SceneBegin)`, no `mark_failed(..., 0x00020102u)`.
- **Los campos/valores públicos se justifican con un consumidor o un test.** No se añaden placeholders «por si acaso» (ancho, presentación, banco de paleta, contadores que nadie lee): si no hay implementación y consumidor, no entra en el API. Revisar y retirar los que queden muertos.
- **Cero literales numéricos en llamadas de API y en tests de API.** Usa constantes con nombre (`kSpriteBlitWordsDefault`, `kPalVisibleFirstLine`) y, para agregados con más de dos campos, **designated initializers** o factorías; añade comentario de línea si un valor no se explica solo. Un ejemplo del API debe poder copiarse sin `60000u`/`0xffffu`.
- **La responsabilidad de inicializar memoria del engine es del engine.** Si un lienzo/HUD necesita un estado inicial, `begin`/`bind` lo dejan determinista; el desarrollador no limpia Chip RAM a mano. Si algo obliga a la app a hacer una operación de bajo nivel, es una abstracción que falta.
- **Si detectas un problema de arquitectura, usabilidad o funcionalidad, actúa:** si la corrección es clara, aplícala directamente y explica el cambio; si hay una disyuntiva de diseño o un coste relevante, plantéala antes de seguir. No dejes el problema oculto en un número o en un comentario.
- **Gate de no reincidencia:** `demo-ergonomics` (`hex-mark`, baseline histórico) y `magic-fail` (conteo por fichero) impiden añadir nuevos `mark_failed(..., 0x...)`; los códigos nuevos se declaran como enum/constante documentado.

### 1.19 Sugerencias y cambios: engine y pipeline de assets primero

- **Las propuestas de próximos pasos deben ser mejoras reutilizables del engine o de su pipeline de assets**, no ajustes cosméticos o de contenido de una demo. Dominios prioritarios: importador Tiled (mapas, tilesets, capas, objetos, colisión), scripts de adaptación al hardware (planos, paletas, tiles/atlas, profundidad, tamaños, alineación, DMA/Copper/Blitter, memoria), formatos de salida y validadores.
- **Cualquier cambio debe reducir el trabajo manual y las decisiones de hardware en el importador o script**, de forma que los assets entren ya adaptados al Amiga (número de planos, paleta, tileset, bit depth, límites de scroll, presupuesto, etc.). Si una demo revela una carencia, la corrección va al módulo, importador, script o abstracción del engine que la resuelve para todas las demos; un parche local en la demo se acepta solo como sonda temporal y debe declarar la deuda.
- **Cada propuesta debe nombrar el módulo o herramienta concreta, la restricción de hardware que resuelve y un gate medible** (test host, validador de assets, demo de referencia o presupuesto de ciclos/DMA). No proponer cambios de arte o de comportamiento de una demo sin impacto reutilizable.

---

### 1.20 Portabilidad C++23 de cabeceras

- **Estándar C++23, sin extensiones sin guardar.** Las cabeceras públicas (`engine/include/eng/**`) deben compilar con GCC/Clang `-std=c++23 -pedantic-errors` y MSVC `/std:c++23` (14.52+) o `/std:c++latest` (14.51); no se degrada a C++20 (`if consteval`/`consteval` son requisito). Las diferencias por compilador o arquitectura se encapsulan en `eng/core/types/types.hpp` (`ENG_*`) y `eng/core/util/type_traits.hpp`; no se dejan sueltos `__attribute__`, `__builtin_*`, `asm`, `typeof`, VLAs, statement expressions ni `__has_*`.
- **Subconjunto header-only.** El manifiesto `header_only.json` declara los módulos consumibles sin `engine/src/platform`, `support/`, `eng/platform`, `eng/os` ni `eng/api`; el consumidor CMake enlaza `AmigaCpp::headers`. Detalle, matriz de compiladores y límites en `docs/engine/architecture/HEADER_ONLY_SUBSET.md`.
- **Gate al tocar cabeceras.** `node tools/check/header-only.mjs`, `bash tools/check/cpp23-portability.sh` y `bash tools/run-host-tests.sh --strict --category core|ai|sim|rpg|adv` (MSVC: `bash tools/run-host-tests-msvc.sh`). CI: `.github/workflows/header-only.yml`.

---

## 2. El repositorio

- El repo mantiene un proyecto C Amiga legado en `legacy/` (`legacy/Makefile`, `legacy/out/a.exe`) y un flujo nuevo de demos del engine C++23 en `demos/` + `tools/`; no mezclarlos por error.
- Para trabajo del engine, usar los wrappers shell de `tools/` en vez de invocar el `legacy/Makefile`.

### 2.1 Estructura (obligatoria)

La organización de directorios es canónica y está especificada en **`docs/STRUCTURE.md`**. Antes de crear cualquier archivo o directorio, definir dónde debe vivir según esa especificación. Resumen de las áreas raíz:

| Área | Contenido |
|---|---|
| `engine/` | Código del engine: `include/eng/` (API, algoritmos, librerías, capas de abstracción) + `src/platform/` (implementaciones backend por máquina). |
| `demos/` | Demos en dos raíces: `techniques/<familia>/<categoría>/NNN_<tema>/` (técnicas de hardware) y `features/<feature>/<plataforma>/NNN_<tema>/` (features portables con lógica en el engine). Variante de build (`A500`/`A1200`/`ST`/`STE`) por `TARGET_MACHINE`, no por directorio. Los assets no viven en la demo: fuente en `assets/`, generados en `out/assets/<pipeline>/`. Ver `docs/guides/roadmap/PLAN_ORGANIZACION_DEMOS.md`. |
| `assets/` | Assets fuente (raw, con licencia): `assets/<plataforma>/<dominio>/` (tiles-reference/, sprites/, audio/, maps/). Solo lectura por pipelines. |
| `tools/` | Herramientas host del pipeline (TypeScript/bash; el TS compila a `dist/`). |
| `scripts/`, `support/` | Scripts de entorno/instalación (`scripts/`) y código de apoyo al linkado incluido en builds (`support/`: ASM/C, depackers). |
| `tests/` | Tests host (`tests/host/<categoría>/NNN_<nombre>/`) y on-target (`tests/amiga/`); taxonomía y IDs HOST-NNN en `docs/testing/` (árbol en §12.1 de `docs/STRUCTURE.md`). |
| `config/` | Configuración del emulador/entorno (`.uae`). |
| `host-tools/` | Programas de apoyo independientes del engine (Go/C++ para PC). |
| `playground/` | Experimentos de algoritmos/calidad; salida siempre en `out/playground/<experimento>/`. |
| `games/` | Juegos generados con el engine (primeros en este repo, no en repos separados). |
| `docs/` | Documentación: `engine/` (arquitectura), `demos/` (efectos y tile-pipeline), `tools/`, `reference/<plataforma>/` (hardware/técnicas), `guides/` (roadmap, optimización, metodología), `debugging/`, `build/`, `emulation/`, `testing/`. |
| `out/` | Todo lo generado (gitignored); reglas canónicas en `out/README.md`. Prohibido crear directorios ad-hoc sueltos aquí. |
| `obj/`, `dist/` | Intermedios de compilación y TypeScript compilado (gitignored; regenerables). |
| `artifacts/` | Resultados/evidencia canónicos commiteados y congelados (no regenerables por defecto). |
| `legacy/` | Proyecto C Amiga congelado. |

Reglas críticas:

- Los assets **generados** por pipelines van a `out/assets/<pipeline>/…` (nunca a `assets/`), y cada tool debe aceptar `--out` con un defecto ya canónico.
- La salida de experimentos/medidas va a `out/playground/<experimento>/`.
- Los juegos en `games/` usan el mismo flujo build/run/analyze que las demos.
- Cualquier salida temporal va a `out/tmp/`; si ves un directorio suelto en `out/`, muévelo al área canónica correspondiente y corrige la tool que lo crea.
- **Nada de binarios/media en git**: no añadir archivos binarios ni media masiva (PNG/JPG/audio/vídeo/archivos compilados). `.gitignore` los excluye por defecto; solo se versionan los assets fuente de `assets/`. Si un pipeline o una IA genera imágenes/`.bin`, la salida va a `out/` (ignorado) y el resultado «canónico» de texto (informes/README) a `docs/` o `artifacts/`.

---

## 3. Operación (build / run / analyze)

### Objetivos de rendimiento y estabilidad visual de demos Amiga

- Objetivo de cierre: **un frame de juego completado por cada VBlank PAL** (frecuencia nominal Amiga de 50 Hz; WinUAE suele reportar aproximadamente 49,9–50,0 fps) y **cero flicker/tearing**. Una demo cuyo efecto principal sea relleno de polígonos debe alcanzar al menos **25 fps**. Al medir, registrar fps/ciclos por frame y comparar implementaciones A/B equivalentes para cuantificar el coste de la abstracción; una diferencia menor que la resolución/ruido del medidor se informa como «no medible», no como coste cero absoluto.
- **Atractivo, fluidez y variedad (obligatorio; un smoke test NO es una demo)**: toda demo/juego debe entrar por los sentidos y enseñar la capacidad de la máquina. El movimiento visible se actualiza **cada frame** a 50 Hz, o con paso fijo + **interpolación** en el render; **nunca** se limita la posición de un actor a un cambio cada 16 frames, ni se muestran saltos de 2 px como "movimiento". La IA o la simulación pueden ir a menor frecuencia si el render interpola, pero eso se documenta. La animación (frames de arte) se desacopla del movimiento: puede ir a 4-8 fps de arte, pero la posición se pinta cada frame. Prohibido como contenido principal: fondo negro liso, rectángulos macizos de un color, patrones de prueba tipo barra 0x03c0, un único actor o trayectorias en un solo eje. Cada demo debe incluir **fondo con estructura/color**, varios actores con **forma, animación y paleta diferenciadas**, trayectorias en **X e Y**, y variedad de elementos/transiciones; si la técnica lo permite, parallax, profundidad, partículas o cambios de fase. Todo ello **sin romper el presupuesto de 50 fps**. Un actor con actualización visible a 16 frames, arte de placeholder o una escena sin variedad deja la demo **NO VERIFICADA**, aunque los gates de fps/flicker estén verdes.
- **La técnica debe verse**: la demo debe exhibir algo que solo esa técnica habilita (sprites HW/multiplexado, Copper, Blitter, DPF/EHB, scroll, etc.) y hacerlo legible de un vistazo. Si el efecto solo existe en el código y en pantalla se ve un rectángulo, la demo no cumple.
- **Sin tirones y con CPU baja (obligatorio)**: verificar **siempre** que la animación mantiene **cadencia uniforme** (ningún frame que ocupe 2 VBlanks, sin picos de ciclos por frame) y que el **trabajo por frame es escaso** (CPU holgada, sin hotspots puntuales). Un **tirón** o un **pico de procesamiento** en ciertos momentos es señal de que **la técnica puede no ser válida**: perfilar ese instante (`.amigaprofile` + IA local) antes de dar la demo por buena y, si el pico es intrínseco al algoritmo, replantear la técnica en vez de maquillar la medida.
- **Sincronización de frame por señal, no por polling**: las demos sincronizan con el VBlank por el **latido del mini-SO en la IRQ** (`eng::os::init` + `Engine::run_frames`): la IRQ levanta una **señal Exec** y el bucle **duerme en `Wait()`** (CPU en el `STOP` de Exec) cuando no hay nada más que procesar. No usar sondeo de `VPOSR` (`run_frames_polling`) en demos nuevas salvo fallback justificado (backend sin servicio de VBlank).
- Medir, no inferir: usar `node tools/debug/measure-fps.mjs <demoId> A500_debug --json`; para diagnóstico, perfilar con `node tools/debug/profile.mjs <demoId> A500_debug` o `node tools/debug/winuae-profile.mjs <demoId> A500_debug <frames>`. Registrar medidas en `docs/guides/roadmap/BITACORA_SCROLL_TILES.md` con `tools/debug/record-fps.mjs`.
- **Excepciones de presupuesto, documentadas**: solo demos intrínsecamente cargantes, con suelo **25 fps**, motivo y medida en el `VALIDATION.md` de la demo (procedimiento: §1 de `docs/guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md`). Sin documentar, la demo queda NO VERIFICADA.
- **Presupuesto por elemento del bucle y peor caso**: desglosar el coste por elemento (scroll, composición, objetos, IA…) y medir las **rutas que no se ejecutan siempre** (spawn, wrap del scroll, cambio de fase). Un pico repetido (tirón) invalida la demo hasta replantear la técnica.
- **Informe de validación por demo**: `VALIDATION.md` en la carpeta de la demo con **prompts de visión + respuestas crudas + medidas** (fps/ciclos, `tools/analyze/check-elements.mjs`, band-diff) **+ conclusiones**; obligatorio antes de declarar VERIFICADA y se actualiza si cambia el render o el coste.
- Para flicker, ejecutar `tools/test-regression.sh --flicker --require-flicker-ok --demo <ruta>` y declarar `flicker-baseline.json` con `max_candidates: 0` y `max_blocks_low: 0` cuando la secuencia esté limpia. Pasar flicker no sustituye el contrato de movimiento de la demo.
- Si no cumple FPS/flicker, la demo queda **abierta/no verificada**; no relajar el umbral ni alterar telemetría/cadencia para simular cumplimiento. Perfilar el hotspot y optimizar el trabajo real del frame.
- Literales numéricos, comentarios de línea y `constexpr`: §1.16.

- **Revisión visual periódica con VLM y zoom.** Tras cualquier cambio de arte, layout, Copper o sprites, capturar una secuencia (al menos 4 frames), pasar `tools/analyze/vision-final.mjs` (Ollama local) para corroborar la imagen y revisar además un recorte ampliado 2x de al menos un frame. El VLM puede pasar por alto corrupción de layout que sí se ve al ampliar; ninguna de las dos comprobaciones sustituye a la otra.

### 3.1 Herramientas locales

Windows nativo + Git Bash + Node.js. **No usar WSL** ni un `bash` sin ruta absoluta para invocar binarios `.exe` del toolchain: puede resolver a WSL y no ejecutar el GCC de Windows. En este workspace, el toolchain está en `../vscode-amiga-debug/bin/win32`; exporta esa carpeta como `AMIGA_BIN_PATH`, comprueba `opt/bin/m68k-amiga-elf-g++.exe` y lanza build/run/analyze/regression desde PowerShell con `& 'C:\Program Files\Git\bin\bash.exe' <script> ...`. Los scripts también detectan las extensiones Bartman en `%USERPROFILE%\.cursor\extensions` y `%USERPROFILE%\.vscode\extensions`, y el build elige el GCC más reciente entre candidatos válidos. Receta y comandos completos: `docs/build/BUILD_AND_RUN.md` §Requisitos y §Compilar una demo.

### 3.2 Comandos canónicos

- Compilar una demo desde PowerShell: `& 'C:\Program Files\Git\bin\bash.exe' ./tools/build/build-demo.sh demos/techniques/amiga/setup/000_toolchain_cpp23 --debug --clean`
- Ejecutar una demo y capturar: `& 'C:\Program Files\Git\bin\bash.exe' ./tools/run/run-demo.sh demos/techniques/amiga/setup/000_toolchain_cpp23`
- Analizar una demo: `& 'C:\Program Files\Git\bin\bash.exe' ./tools/analyze/analyze-demo.sh demos/techniques/amiga/setup/000_toolchain_cpp23`
- Regresión completa: `& 'C:\Program Files\Git\bin\bash.exe' ./tools/test-regression.sh`
- Bucle de regresión de una demo: `& 'C:\Program Files\Git\bin\bash.exe' ./tools/test-regression.sh --demo demos/techniques/amiga/playfield/101_ehb_tile_scroll_driver --warp`

### 3.3 Orden de verificación (no saltar)

- Orden por defecto: `build -> run -> analyze`. `tools/test-regression.sh` impone ese orden por demo.
- La regresión usa build estilo debug por defecto (`--debug` interno). Usar `--release` solo cuando se necesite comportamiento de optimización release.
- Detalle operativo y reglas del runner/emulador: `docs/build/BUILD_AND_RUN.md`.

### 3.4 WinUAE concurrente: puertos y convivencia entre hilos

- **Los dos puertos son configurables** por entorno: el servidor GDB del fork lee **`WINUAE_GDB_PORT`** (por defecto 2345) y el canal lateral lee **`WINUAE_SIDE_CHANNEL_PORT`** (por defecto 2346). El runner pasa el puerto al proceso del emulador (el `spawn` lo hereda), así que **cliente y servidor coinciden**: cada hilo/agente puede depurar en paralelo con su **par de puertos propio** (p. ej. GDB 2355 + canal 2421) sin colisión. `WINUAE_GDB_PERSIST_LISTENER` mantiene el GDB escuchando tras desconectar. Requiere la build del fork con «GDB port configurable» (commit `6783d952`).
- **Regla de convivencia**: **cada hilo/agente elige al empezar su par de puertos** y lo usa siempre; **si un puerto está ocupado, no forzar: usar otro par** (no conectarse a una instancia ajena). Antes de lanzar, el runner comprueba con `netstat` si los puertos están ocupados y **falla con un mensaje claro**; `--wait-port <segundos>` espera a que se liberen y `--reset-emulator` libera **solo** los PIDs que los escuchan.
- **Nunca matar** procesos `winuae-gdb`/`winuae64` ajenos: solo cerrar los propios (por PID) al terminar. Nunca `taskkill /IM winuae-gdb.exe`, que mata a todas las instancias. Registrar los PIDs lanzados y limpiarlos al terminar (no dejar instancias huérfanas ocupando puertos).
- Detalle completo y bases de puertos: `docs/debugging/system/debug-winuae-v2-guide.md` §1.3–1.4.

Ejemplo: `WINUAE_GDB_PORT=2355 WINUAE_SIDE_CHANNEL_PORT=2421 bash ./tools/run/run-demo.sh demos/techniques/amiga/setup/000_toolchain_cpp23`.

---

## 4. Reglas específicas (leer el documento del dominio antes de trabajar en él)

Estas reglas son obligatorias, pero solo son relevantes cuando se toca su dominio. Cada una vive en su documento canónico (fuente única).

| Regla / dominio | Documento obligatorio |
|---|---|
| **Tests y verificación por demo** (toda API con test; NO VERIFICADA si no hay demo) | `docs/testing/README.md` |
| **Construcción por etapas de efectos gráficos/hardware** (CPU primero, luego Blitter/Copper; equivalencia CPU como referencia; parar tras 3–4 intentos) | `docs/guides/methodology/PROTOCOLO_ETAPAS_GRAFICOS.md` |
| **Crear o arreglar una demo/juego (procedimiento completo)** (fases F0–F5, gates, presupuesto 50 fps, visión y deuda) | `docs/guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md` |
| **Demos atractivas, validación visual (Ollama) y gate de optimizaciones de render** | `docs/guides/methodology/DEMO_VISUAL_DEBUG.md` |
| **Validación dinámica cuantitativa de demos/juegos animados** (`vision-dynamics.json`, `motion-audit`, VLM local, gate `demo-dynamics`) | `docs/guides/methodology/VALIDACION_DINAMICA.md` |
| **API del engine** (sin hardware, sin punteros, versátil, prueba de diseño) | `docs/engine/architecture/PUBLIC_API.md` |
| **Ergonomía del API y bootstrap de demos/juegos** (sin `SysBase`/soporte/números mágicos; `run_demo` + `GameDisplay` imperativo + `draw_hud`; gate `demo-ergonomics`) | `docs/engine/architecture/API_ERGONOMICS.md` |
| **Estilo y restricciones de diseño** (gnu++23, sin excepciones/RTTI/heap, APIs paramétricas, agnosticismo del backend, comentarios didácticos) | `docs/engine/architecture/CODING_STYLE.md` |
| **Coherencia de configuración en setup** (constructor único de `BPLCON0`, validadores `eng::setup`, `[[nodiscard]]`+`-Werror=unused-result`, regiones y WAITs) | `docs/engine/architecture/COHERENCIA_DE_SETUP.md` |
| **Rendimiento, comentario de optimizaciones y port de rutinas calientes a asm** | §12 de `docs/guides/optimization/OPTIMIZACION_GPP_68000.md` |
| **Optimizar (SIEMPRE: también al escribir código nuevo con impacto en rendimiento)** — campaña contra referencia, presupuesto de bus y mapa de contención, tabla de deltas, A/B con hot-patch y criterio de falsación, checklist de un solo cambio | `docs/guides/optimization/METODO_OPTIMIZACION.md` |
| **Análisis de rendimiento de una demo** (medir SIEMPRE con el perfil `.amigaprofile` + IA local; hotspots por rutina y defectos de pantalla con visión) | `docs/tools/PROFILING_FROM_AGENT.md` |
| **Copper y buffers de display** (`copper::Plan`, slots tipados `MoveSlot`/`WaitSlot`, doble buffer de copperlist, validadores `eng::setup::check_copper_list`) | §6 de `docs/engine/architecture/DISPLAY_COMPOSITION.md` |
| **Objetos: BOB ≠ polígono, transparencia, fondo, copper por objeto** | `docs/engine/architecture/OBJECT_SYSTEM.md` |
| **Juegos 3D y modelos poligonales** (renderer, assets, escena retenida, materiales, animación, visibilidad, colisiones y física) | `docs/guides/roadmap/ROADMAP_3D_GAME_API.md` + `docs/guides/roadmap/ROADMAP_3D_BLITTER.md` + `docs/engine/architecture/3D_GAME_ARCHITECTURE.md` + `MODEL3D_ASSET_FORMAT.md` + `3D_PHYSICS.md` |
| **Blitter / minterms / líneas y polígonos** | `docs/reference/amiga/techniques/README.md` y `blitter-line-subpixel-fill.md` |
| **Runner/emulador** (warp, READY, canvas, secuencias) | `docs/build/BUILD_AND_RUN.md` |
| **WinUAE: instancias múltiples y depuración avanzada (GDB/canal lateral/MCP)** | `docs/debugging/system/debug-winuae-v2-guide.md` |
| **Pipeline de tiles/EHB** (cuantizar antes de extraer, comparar al 100 %, etc.) | `docs/guides/roadmap/REGLAS_PIPELINE_TILES.md` |
| **Motores de tablero (ajedrez/Go), footprint 20 kB–1 MB y conocimiento en disquete** | `docs/engine/architecture/BOARD_GAME_AI.md` + `docs/guides/roadmap/ROADMAP_BOARD_GAMES.md` |
| **Capa RPG/CRPG** (`eng::rpg`: hechos persistentes, objetos tipo+instancia, inventario/equipo, stats derivadas, reloj, save por componente; motores de progreso/conflicto/sociedad/narrativa) | `docs/engine/architecture/RPG_LAYER.md` + `docs/guides/roadmap/ROADMAP_RPG.md` |
| **Aventura gráfica point & click** (`eng::adv`: sala y walkboxes, cámara de mundo, verbos/hotspots, diálogo y director, Stage Composer con Copper Score; reutiliza el kernel `eng::rpg`; guiones C++ AOT, sin VM) | `docs/engine/architecture/ADVENTURE_LAYER.md` + `docs/guides/roadmap/ROADMAP_ADVENTURE.md` |
| **Concurrencia y portabilidad multinúcleo (hilos/mutex/atómicos)** | `docs/engine/architecture/PARALLEL_AND_THREADS.md` |
| **Mini-SO de mensajes y UI reactiva** (`eng::os`/`eng::ui`: puerto, prioridad, VBlank latched, entrada por registros, timers, E/S asíncrona, tareas de fondo) | `docs/engine/architecture/MINI_OS_MESSAGE_LOOP.md` (+ `MINI_OS_INPUT.md`, `MINI_OS_TIME.md`, `MINI_OS_IO.md`, `MINI_OS_TASKS.md`, `GUI_LIBRARY.md`) |
| **HUD de juego** (`eng::hud`: regiones `Band`/`Overlay`/`Screen` con presupuesto, medidores/contadores/rejillas/slots, hit-test y drag & drop, presentación por franja/overlay/sprites) | `docs/engine/architecture/HUD_SYSTEM.md` + `docs/guides/roadmap/ROADMAP_HUD.md` |
| **Audio** (`eng::audio`: modos/canales, mixer, música P61/pt/OctaMED, streaming desde disquete y codecs) | `docs/engine/architecture/GAME_AUDIO.md` (+ `AUDIO_MIXER.md`, `MUSIC_PLAYER.md`, `AUDIO_STREAMING.md`, `ROADMAP_AUDIO.md`) |
| **Caché de assets y código dinámico** (`eng::res`: LRU/prioridad/refcount, presupuestos Chip/Fast, DynLoader `.englib`) | `docs/engine/architecture/RESOURCE_SYSTEM.md` (+ `ROADMAP_RESOURCES.md`, `MINI_OS_IO.md`) |
| **Inventario de hardware** (`eng::hw`: CPU/FPU, chipset, RAM por tipo, display, puertos) | `docs/engine/architecture/HARDWARE_INVENTORY.md` |
| **Estado vigente y próximas direcciones del engine** | `docs/guides/roadmap/ROADMAP_UNIFICADO.md` |
| **Numeración de demos/tests entre ramas** (anti-solape: bloques reservados) | `docs/ai-dev-environment/NUMBERING.md` |

> Esta tabla es solo para **reglas duras de dominio**. El router de tareas (con las demos/APIs de referencia de cada tipo de trabajo) es §3 de `docs/ai-dev-environment/DOC-MAP-PRINCIPAL.md`; el destino de un documento nuevo, `docs/README.md`; el estado de cada roadmap (activo/pausado/cerrado), `docs/guides/roadmap/README.md`.
> Navegación general y protocolo de ingesta: `docs/ai-dev-environment/DOC-MAP-PRINCIPAL.md`.
> Índice maestro de la documentación: `docs/README.md`.

---

## 5. Cierre de turno (checklist)

Antes de dar un turno por cerrado, repasar en orden; cada punto enlaza su regla completa:

1. **Evidencia y alcance** (§1.5): lo afirmado no excede lo probado; lo no cubierto queda **«SIN VERIFICAR»**, no «correcto».
2. **Visión Ollama e inspección del PNG** (§0 y `DEMO_VISUAL_DEBUG.md` §6.4): si hay demo/efecto/imagen, abre la captura y la **secuencia** reales, revisa el marco completo (bordes y filas inferiores incluidos) y mira la salida con el modelo de visión. Contrasta cada elemento con el `INTENT.md` (pase C) y déjalo en `VALIDATION.md`; un «sin artefactos» del modelo no sustituye tu inspección. Si hay capas vivas sobre sombras u objetos, pasa además el **pase de artefactos oscuros base-vs-vivo** (§6.4.4) con `tools/analyze/dark-clusters.mjs` y una captura `DEMO_NO_LIVE=1` de referencia.
3. **Presupuesto y estabilidad** (§3): fps, cadencia sin tirones y flicker medidos; `VALIDATION.md` de la demo actualizado si cambió el render o el coste.
4. **HUD de depuración del host** (§0): la demo muestra en `app.debug().text` nombre + número + versión + contador de frames + fps; el viewport/`VersionStrip` no sustituye esa obligación.
5. **Docs en regla**: hallazgos indexados en su README de carpeta y en `DOC-MAP` §3; `node tools/check/doc-index.mjs`, `links.mjs`, `encoding.mjs` y `entrypoints.mjs` en verde (§1.3, §1.4).
6. **Errores del engine ajenos al hilo**: registrados donde toca (`docs/debugging/`, `ROADMAP_DEUDA_TECNICA.md` o `DOC-MAP`), aunque no se hayan arreglado (§1.3).
7. **«Próximos pasos recomendados»** (§1.6): 3–5, concretos, ordenados por prioridad.
8. **Commits** (§1.9): el trabajo del turno **no** se commitea en el mismo turno; al inicio del siguiente se commitea lo revisado.
