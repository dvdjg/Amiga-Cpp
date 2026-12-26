# Toolchain (compilador y ensamblador)

Defectos y particularidades **de las herramientas** (no del hardware ni del engine): compilador
`m68k-amiga-elf-g++`, ensamblador VASM, enlazador. Se documenta lo **observado** con un **caso mínimo**
reproducible, para **re-verificar al actualizar** las versiones. Mismo patrón que
`docs/reference/emulators/`.

| Herramienta | Versión auditada | Ficha |
|---|---|---|
| GNU m68k-amiga-elf (GCC) | 15.2.0 | [m68k-gcc.md](m68k-gcc.md) |

Contexto operativo completo (versión activa, sustituciones, candidatos y commits): [`../../debugging/investigaciones/toolchain-gcc-15-2-y-candidatos.md`](../../debugging/investigaciones/toolchain-gcc-15-2-y-candidatos.md).
