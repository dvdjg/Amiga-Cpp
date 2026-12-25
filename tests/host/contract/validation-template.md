# Plantilla de validación — `games/700_arkanoid` (API v1, R1/R2)

Plantilla reproducible para que H1 complete la evidencia de `VALIDATION.md` del juego de referencia en R1/R2 usando los scripts de H2. Sustituye `<CONFIG>` por la build medida (por defecto `A500_release`) y `<FECHA>`/`<COMMIT>` por los datos de la pasada; pega las salidas reales en los bloques de evidencia y no marques VERIFICADO nada sin salida reproducible.

## 1. Build release

```bash
bash tools/build/build-demo.sh games/700_arkanoid --release
```

Evidencia esperada: `[build-demo] 700_arkanoid` y `OK out/demos/700_arkanoid/A500_release/700_arkanoid.A500_release.exe`.

## 2. Contrato de API (solo `<eng/api/game_api.hpp>`)

```bash
node tools/check/api-contract.mjs games/700_arkanoid/src
bash tools/run-host-tests.sh tests/host/contract/540_api_v1_contract_gates
```

Evidencia esperada: `api-contract` sin violaciones (exit 0) y HOST-540 OK (incluye el clasificador fps y los ejemplos de contrato de H0 si existen). Adjuntar el resumen literal; si alguna dependencia de H0 aún no está, anotar el `SKIP` y la dependencia.

## 3. Medición de fps estable (49 fps PASS)

```bash
bash games/700_arkanoid/analyze-fps.sh games/700_arkanoid <CONFIG> --duration-ms 20000
```

Para el gate de partida con entrada sostenida, repetir con `--joy 1:right,1:fire` o el control que mueva paddle/bola y registrar los dos resultados. Evidencia esperada: `[analyze-fps] 700_arkanoid/<CONFIG>: PASS`, con mediana `>= 49,00`, al menos el 60 % de las ventanas del núcleo `>= 49,00`, dispersión `<= max(2; 10 % de la mediana)`, `stable=true` y sin cuantización `> 1` campo/frame. Guardar la ruta del JSON en `out/tmp/700_arkanoid/` y pegar la línea de resumen y las ventanas.

## 4. Secuencia y visión (`VISION.md`)

```bash
bash games/700_arkanoid/analyze-sequence.sh games/700_arkanoid --config <CONFIG> --frames 6 --interval-ms 150 --wait-ms 8000
```

Para probar sin pisar el `VISION.md` del juego, usar `--demo-dir out/tmp/vision-700_arkanoid`. Evidencia esperada: secuencia de al menos 6 frames no vacíos en `out/run/700_arkanoid/<CONFIG>/sequence/` y `VISION.md` generado con el prompt canónico en `games/700_arkanoid/src/VISION.md`. Revisar además el PNG a mano (bordes, cuatro esquinas, fila inferior) y contrastar cada elemento con `INTENT.md`; pegar la respuesta cruda del modelo o su referencia y anotar lo que quede SIN VERIFICAR.

## 5. Presupuesto de tamaño y carga A500 (error 103)

```bash
bash games/700_arkanoid/analyze-size.sh games/700_arkanoid <CONFIG> --load-check
```

Evidencia esperada: `.exe` dentro del presupuesto de 550.000 bytes (margen positivo frente a los 559.404 bytes que cargan y los 572.060 que fallan con error 103 en la evidencia de 213) y `--load-check` alcanzando READY por `run-demo.sh`. Pegar tamaños de `.exe`/`.elf`, porcentaje, margen y resultado de carga.

## 6. Evidencia de la pasada

- Fecha: `<FECHA>`.
- Commit: `<COMMIT>`.
- Configuración medida: `<CONFIG>`.
- Comandos ejecutados y códigos de salida: pegar los comandos exactos y los resúmenes literales de build, contrato, fps, secuencia/visión y tamaño/carga.
- Medidas: mediana, ventanas, dispersión, `stable`, cuantización, `cyclesPerFrame`, `fieldsPerFrame`, tamaño `.exe`/`.elf` y margen.
- Visión: frames analizados, modelo, referencia a `VISION.md` y resultado de la inspección manual del PNG/secuencia.
- Huecos o dependencias detectadas: anotar en `out/coordination/api_v1/GAPS.md` o `STATUS.md` según corresponda.

## 7. Conclusiones y alcance

- Veredicto por gate: G1/G2 PASS o FAIL con la evidencia anterior.
- Alcance verificado: enumerar qué cubre la pasada (build, contrato, fps estático/dinámico, secuencia, visión, tamaño/carga).
- SIN VERIFICAR: listar explícitamente lo no cubierto (p. ej. carga en A500 físico, audio audible, niveles no jugados, entradas no automatizadas) sin darlo por correcto.
- Pendientes y próximos pasos: acciones concretas ordenadas por prioridad para cerrar los huecos.
