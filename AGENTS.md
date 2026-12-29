# AGENTS - contrato operativo diario

Núcleo operativo para agentes IA en este repo. Es obligatorio leerlo al arrancar; el detalle completo y la numeración histórica (§0–§5) viven en [`docs/ai-dev-environment/agents-referencia-interna.md`](docs/ai-dev-environment/agents-referencia-interna.md) y se consultan **solo bajo demanda**. Las referencias antiguas a `AGENTS.md §1.x`/`§2`/`§3` se resuelven allí con la misma numeración.

## Cómo usar este documento

1. Leer este archivo (es corto) y elegir la tarea en el router; abrir solo el playbook y los 1–3 documentos canónicos indicados. No cargar la referencia expandida ni guías enteras si la tarea no lo exige.
2. Antes de codificar una feature de render/juego/optimización: escribir **plan + tabla de presupuesto + Definition of Done** en el turno y, si el usuario pide aprobación previa, esperar OK. Si el presupuesto no cabe, cambiar el diseño antes de tocar código.
3. Si el usuario pide auto-commit/push, se hace al cerrar cada lote verde; si no, aplicar la política de commits de la referencia §1.9 (no mezclar cambios ajenos).

### Router rápido

| Tarea | Leer primero (además de este archivo) |
|---|---|
| Crear/arreglar juego o demo D | [`playbooks-operativos.md`](docs/ai-dev-environment/playbooks-operativos.md) §A + `docs/guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md` |
| Migrar juego a D/escenario/DPF (500/206) | `playbooks-operativos.md` §B + `docs/engine/architecture/GAME_API_V1_SPEC.md` + `display-hosts.md` |
| Optimizar rendimiento / jobs / DMA | `playbooks-operativos.md` §C + `docs/guides/optimization/METODO_OPTIMIZACION.md` |
| Bug visual o de hardware | `playbooks-operativos.md` §D + `docs/guides/methodology/DEMO_VISUAL_DEBUG.md` + referencia de WinUAE/AHRM |
| Documentación, gates, cierre | `playbooks-operativos.md` §E + `docs/ai-dev-environment/DOC-MAP-PRINCIPAL.md` |
| Detalle de una regla histórica (§1–§5) | [`agents-referencia-interna.md`](docs/ai-dev-environment/agents-referencia-interna.md) (solo la sección necesaria) |

## 0. Regla de oro y presupuesto A500/OCS

- **Hardware primero, presupuesto manda.** En A500/OCS el frame PAL a 50 Hz son ~142.102 ciclos y la Chip RAM/bus/DMA son escasos (bitplanes ~20.480 palabras/campo en 320×256×4). Se usan las técnicas del engine (scroll hardware/DPF/`Xlimited`/`FlatScrollLayer`/`TilemapWorld`/Copper/Blitter/anillos/tiles) para ahorrar memoria y bus; no son complejidad gratuita.
- **Prohibido en el bucle de juego**: copiar el playfield completo con `Screen::bitmap`, `clear_box`/`fill_box` de pantalla completa por frame, o simular scroll con copias CPU/Blitter. Los juegos planares con scroll deben ir por la ruta de escenario/DPF (`run_stage_game`/`BackgroundLayer`/`StageTilemap`).
- **Objetos móviles**: sprites HW/BOB cookie-cut agrupados, save-under o restauración de la caja mínima; nunca un `fill_box` por plano por partícula/estrella. Contar jobs de Blitter y evitar decenas de jobs diminutos por frame.
- **Calidad visible**: animación fluida a 50 Hz (posición cada frame; arte puede ir a menos Hz), sin flicker, sin restos, sin cajas opacas, sin pulsos de paleta que alteren píxeles ajenos; fondo con estructura y actores diferenciados; no valen placeholders ni rectángulos planos como demo.
- **Evidencia real**: captura **live por canal lateral** o step-frame determinista sobre build fresca; **nunca** usar el fallback de monitor GDB para juzgar animación (devuelve frames parciales). Si la captura falla, se arregla la herramienta antes de diagnosticar.
- **Visión y dinámica**: abrir el PNG/secuencia final y revisar el marco completo (bordes, esquinas, filas inferiores), pasar VLM local (`vision-final.mjs`), `motion-audit --ollama --require-vlm` y `scene-regions` si aplica. Un “sin artefactos” del VLM no exime de mirar la imagen; un `VALIDATION.md` sin `VISION.md`/medidas no está VERIFICADO.
- **Referencia**: presupuesto y método detallados en [`agents-referencia-interna.md`](docs/ai-dev-environment/agents-referencia-interna.md) §0.1/§1.15/§3 y en `docs/guides/optimization/METODO_OPTIMIZACION.md`.

### 0.1 Presupuesto obligatorio antes de diseñar

Toda feature de render/juego/efecto empieza con una tabla escrita (en el turno y luego en `VALIDATION.md`): **bytes de Chip, palabras DMA/campo, jobs y palabras de Blitter por frame, ciclos CPU estimados y peor caso**, comparada con el perfil (`game_memory_a500`, `amiga500_bus_budget`, `analyze-fps`). Para juegos nuevos: `verify` con `tools/check/game-quality-gate.sh` (60 s, **6/6 ventanas ≥49 fps**, dispersión baja, `stable=true`, captura live, motion/VLM, `VISION.md`). Si no cabe, se cambia el diseño antes de codificar; no se parchea con microoptimizaciones ni se baja la calidad después.

## 1. Núcleo operativo (cómo trabajar)

### 1.1 Una slice vertical por turno

- Un objetivo cerrado por turno/hilo (p. ej. “migrar 500 a D: actores + colisiones”, no “avanzar el API”). Declarar **qué no entra**.
- Antes de codificar: plan de ficheros, presupuesto, riesgos, Definition of Done. Si el usuario pide plan primero, no editar código hasta su OK.
- **Máximo 2 lanzamientos de WinUAE por hipótesis**. Si falla, parar, perfilar/medir o escribir un test host mínimo antes de relanzar. No encadenar ejecuciones a ciegas.
- Un cambio por hipótesis; medir antes/después; si no mejora, revertir. No mezclar features.
- Si algo no se puede cerrar, declarar el bloqueo concreto y dos opciones; no presentar un parcial como terminado.

### 1.2 Definition of Done para juego/efecto D

1. Compila release y debug en `A500_release`/`A500_debug` con `build-demo.sh`; solo `#include <eng/api/game_api.hpp>` (o fachada D de escenario) en la lógica; `node tools/check/api-contract.mjs` OK.
2. Presupuesto documentado en `VALIDATION.md` con tabla de Chip/DMA/jobs/ciclos y medidas reales.
3. `bash tools/check/game-quality-gate.sh <juego>` **PASS** (60 s, 6/6 ventanas, live capture no vacía, motion/VLM, `VISION.md`), o `analyze-fps`/secuencia equivalente y aceptada por el usuario.
4. `VISION.md` regenerado, `INTENT.md`/`README.md`/`VALIDATION.md` al día, `vision-dynamics.json` y `quality.json` presentes si es juego nuevo.
5. Gates documentales verdes (`encoding`, `md-wrap`, `links`, `doc-index`, `entrypoints`, `api-contract`) y tests host/on-target que apliquen.
6. Sin regresiones en juegos/demos existentes; 700/701/702/703 y 500/206 no se rompen.
7. Commit/push si el usuario lo pidió; mensaje con evidencia y sin secretos.

### 1.3 Evidencia, alcance y errores

- Lo afirmado no excede lo probado; lo no cubierto se marca **SIN VERIFICAR**. Distinguir indicio, validación parcial y evidencia concluyente.
- Un bug de hardware/chipset no se prueba a ciegas: **parar y leer primero** `../WinUAE-DBG/` (fichero:línea) y AHRM (`docs/reference/ahrm/`) antes de experimentar; citar la fuente en código/commit.
- Buscar antes de implementar: revisar `engine/include/`, `demos/`, `games/`, `tools/` y `DOC-MAP-PRINCIPAL.md`; no duplicar utilidades, constantes ni menciones.
- Errores ajenos al hilo: registrarlos en `docs/debugging/` o `ROADMAP_DEUDA_TECNICA.md` aunque no se arreglen.
- Escalar al usuario solo con bloqueo técnico real, opciones concretas y lo ya verificado.

### 1.4 Documentación y formato

- UTF-8 sin BOM, LF, sin mojibake; **nunca** `Get-Content`/`Set-Content` de PowerShell para editar (usar herramientas de edición o Node/UTF-8 forzado); revisar con `node tools/check/encoding.mjs`.
- Markdown: cada párrafo/ítem en una sola línea lógica (sin hard-wrap; `md-wrap`), enlaces relativos válidos (`links`), documentos nuevos indexados en `docs/README.md`/README de carpeta (`doc-index`/`links`).
- Documento de referencia = estado vigente sin historia; decisiones/roadmap/bitácora van a `docs/guides/roadmap/` o `docs/debugging/`. No duplicar reglas: enlazar la fuente única.
- Código: cabeceras con contrato completo (parámetros, retorno, errores, unidades/lifetime), sin heap/RTTI/excepciones en motor, `[[nodiscard]]` y `-Werror=unused-result`; estilo en `CODING_STYLE.md`.
- **La información no se borra: se mueve.** Si una regla se compacta, el detalle queda en la referencia interna o doc canónico y se enlaza desde aquí.

### 1.5 Commits y alcance

- No commitear cambios ajenos al hilo. Al inicio del turno se puede commitear lo revisado del turno anterior; si el usuario pide auto-commit/push, hacerlo al cerrar el lote con gates verdes.
- No commitear secretos, binarios/media no versionados ni `out/`.
- Antes de commit: `git status`, `git diff`, gates aplicables y evidencia real; el mensaje resume el porqué y la medida.

## 2. Repositorio y documentación

### 2.1 Estructura y fuentes canónicas

- Estructura y convenciones en `docs/STRUCTURE.md`: `engine/`, `demos/`, `games/`, `tests/{host,amiga}`, `tools/`, `assets/` (fuente/licencia), `docs/`; `out/` es generado/ignorado (temporales en `out/tmp/`, experimentos en `out/playground/<exp>/`). Sin binarios/media en git salvo assets fuente justificados.
- Navegación completa por tarea: `docs/ai-dev-environment/DOC-MAP-PRINCIPAL.md` §3; mapa de entorno: `docs/ai-dev-environment/README.md`; índice maestro: `docs/README.md`. Los documentos de dominio se consultan **solo cuando la tarea los toca**; reglas duras en la referencia §4 y guías canónicas.

### 2.2 Referencia interna y playbooks

- [`agents-referencia-interna.md`](docs/ai-dev-environment/agents-referencia-interna.md): texto completo histórico de AGENTS (§0–§5) para consulta puntual; no se carga por defecto.
- [`playbooks-operativos.md`](docs/ai-dev-environment/playbooks-operativos.md): recetas cortas por tipo de tarea (juego D, migración D, optimización, bug hardware/visual, docs/cierre).
- Si un tema crece, se crea un documento canónico en `docs/` y se enlaza desde este router; no se vuelve a engordar `AGENTS.md`.

## 3. Operación (build / run / analyze)

### 3.1 Herramientas locales

- Windows nativo + **Git Bash** + Node.js; **no WSL**. Invocar scripts desde PowerShell con `& 'C:\Program Files\Git\bin\bash.exe' <script> ...`; el toolchain está en `../vscode-amiga-debug/bin/win32` (o `AMIGA_BIN_PATH`). Detalle: `docs/build/BUILD_AND_RUN.md`.

### 3.2 Comandos canónicos y gate de calidad

- Build: `bash tools/build/build-demo.sh <ruta> --release|--debug`; run/captura: `bash tools/run/run-demo.sh <ruta> --config A500_release ...`; FPS: `bash games/700_arkanoid/analyze-fps.sh <juego> A500_release --no-build --duration-ms 60000 --json`.
- Gate de juego nuevo: `bash tools/check/game-quality-gate.sh <juego>` (build release, api-contract, prepara runner, 60 s 6/6, `live-capture.mjs`, `motion-audit --ollama --require-vlm`, `vision-final`, `scene-regions` opcional).
- Tests: `bash tools/run-host-tests.sh [test]` (suite completa si el cambio toca engine) y `bash tools/test-on-target.sh` para regresión Amiga cuando aplique; no declarar verde sin ejecutar al menos el test afectado.
- Captura de movimiento: `node tools/run/live-capture.mjs <juego> --config A500_release --out <dir> --settle-ms N --frames 6 --interval-ms M --no-prepare` tras preparar runner con `run-demo`; **no** usar `--sequence-frames` (fallback GDB) como evidencia de fluidez.

### 3.3 WinUAE concurrente

- Cada hilo elige su par de puertos (`WINUAE_GDB_PORT` por defecto 2345, `WINUAE_SIDE_CHANNEL_PORT` 2346) y lo mantiene; si están ocupados, usar otro par. Nunca matar procesos ajenos (`taskkill /IM` prohibido); cerrar solo los PIDs propios. Detalle en `docs/debugging/system/debug-winuae-v2-guide.md`.

## 4. Cierre de turno

1. Evidencia y alcance: lo no probado queda SIN VERIFICAR; bloqueo técnico declarado con opciones.
2. Juegos/demos: PNG/secuencia revisada a ojo + VLM + `motion-audit`; `VALIDATION.md` y presupuesto actualizados si cambió render/coste.
3. Gates: los de la tarea y los documentales base verdes; tests host/on-target ejecutados si toca.
4. Documentación: hallazgos indexados y enlaces válidos; nada de historia en referencias.
5. Cierre con **Próximos pasos recomendados** (3–5, concretos y priorizados) y commit/push si corresponde.
