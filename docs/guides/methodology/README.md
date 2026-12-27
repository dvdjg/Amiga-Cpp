# Metodología y procesos

Metodología de desarrollo, runbooks de agentes IA, prompts y automatización. Esta carpeta
agrupa los procesos de trabajo, no el diseño del engine.

> **Procedencia:** la mayoría de estos documentos proceden del repo hermano `Cursor-Amiga-C`
> y se incorporan aquí por tema. El registro de desarrollo es propio de este repositorio.

## Documentos

> **Antes de tocar cualquier camino de render** (Blitter, Copper, playfields, BOBs, sprites, buffer de display, beam-safety), aplica [RENDER_CHANGE_PROTOCOL.md](RENDER_CHANGE_PROTOCOL.md). No se acepta un cambio por compilar o por una captura que "parece" correcta: primero debe existir una sonda mínima que falle, un invariante escrito, tests por capas y gates de secuencia/fps.

| Documento | Contenido |
|-----------|-----------|
| [DEVELOPMENT_LOG.md](DEVELOPMENT_LOG.md) | **Histórico**: registro de la fase inicial del engine (decisiones, descubrimientos y comandos de aquella etapa). No es estado vigente ni punto de entrada. |
| [RENDER_CHANGE_PROTOCOL.md](RENDER_CHANGE_PROTOCOL.md) | **Protocolo obligatorio para cambios de render**: invariante y sonda que falla antes del código, huella única, validación host/on-target/secuencia, evidencia de falsación, A/B y regla de parada, port seguro desde master y checklist de cierre. |
| [PR_CHECKLIST.md](PR_CHECKLIST.md) | Checklist operativo de commit/PR: sonda que falla, invariante, huella única, tests por capas, secuencia/fps y gate `render-gates.sh`. |
| [MERGE_RENDER_207_PLAN.md](MERGE_RENDER_207_PLAN.md) | Plan de fusi?n de `fix/render-207` con master: conflictos resueltos, validaci?n del ?rbol fusionado y bloqueo por cambios locales en el worktree master. |
| [PROCEDIMIENTO_DEMOS_Y_JUEGOS.md](PROCEDIMIENTO_DEMOS_Y_JUEGOS.md) | **Procedimiento único para crear y arreglar demos/juegos**: fases F0–F5, gates (build/run/analyze, 50 fps, flicker, tests), validación visual, reglas anti-basura y registro de errores del engine (aunque no sean del turno). |
| [development-methodology.md](development-methodology.md) | Metodología incremental general: fases verificables, no big-bang. |
| [PROTOCOLO_ETAPAS_GRAFICOS.md](PROTOCOLO_ETAPAS_GRAFICOS.md) | Protocolo de construcción por etapas para gráficos/hardware (CPU primero, luego Blitter/Copper) y reglas ante fallos. |
| [DEMO_VISUAL_DEBUG.md](DEMO_VISUAL_DEBUG.md) | Diseño de demos y depuración visual: secuencias, visión local (Ollama), protocolo de prompts (§6.4) y checklist de fallos. |
| [VALIDACION_DINAMICA.md](VALIDACION_DINAMICA.md) | **Validación dinámica obligatoria**: `vision-dynamics.json`, seguimiento cuantitativo con `motion-audit.mjs` (recorrido, atasco, rebotes, saltos), hoja de contacto + VLM local y gate `demo-dynamics` para demos/juegos nuevos. |
| [LECCION-CONTEXTO-DE-LA-FUENTE.md](LECCION-CONTEXTO-DE-LA-FUENTE.md) | El contexto de la fuente primero al portar/integrar código de terceros. |
| [agent-runbook.md](agent-runbook.md) | Runbook del agente IA: compilación, lanzamiento/depuración WinUAE, análisis y escalado al usuario. |
| [agent-system-roadmap.md](agent-system-roadmap.md) | Sistema de agentes G0-G5: roles, cola de trabajo y Definition of Done. |
| [agents/](agents/README.md) | Puntero al sistema de agentes (prompts y skills). |
| [amiga-lowlevel-agent-prompt.md](amiga-lowlevel-agent-prompt.md) | Prompt maestro para trabajo close-to-the-metal. |
| [amiga-lowlevel-technique-contract-template.md](amiga-lowlevel-technique-contract-template.md) | Plantilla de contrato técnico por fases. |
| [AI-AUTONOMY-IDEAS.md](AI-AUTONOMY-IDEAS.md) | Ideas para dar autonomía visual a la IA. |
| [cursor-sigue-automation-spec.md](cursor-sigue-automation-spec.md) | Especificación de automatización de "sigue" en Cursor. |
| [comfyui-integration.md](comfyui-integration.md) | Integración ComfyUI text-to-image (herramienta auxiliar). |
| [SKILL-amiga-engine-lowlevel.md](SKILL-amiga-engine-lowlevel.md) | Skill de agente para trabajo low-level Amiga (de `Cursor-Amiga-C`). |

## Regla de idioma

Según [AGENTS.md](../../../AGENTS.md), toda la documentación en español debe usar ortografía
correcta (tildes, eñes y puntuación). Los documentos nuevos deben cumplirla desde el primer
commit.
