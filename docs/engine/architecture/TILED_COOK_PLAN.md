# Contrato del cook-plan y `TileLayerStack`

Este documento fija la frontera entre lo que se **cuece** en host y lo que se compone en runtime. Es la referencia para `tools/tiled/validate-cook-plan.mjs`, `compose-map.mjs`, `cook-map.mjs` y `eng::playfield::TileLayerStack`.

## 1. Principio

La base cocida es un **prefijo opaco**. Una capa viva no puede tener capas cocidas por encima: si el agua está viva, cualquier capa que se dibuje encima (Road, Shadows, Object Layer 1...) debe seguir siendo overlay/occluder. Si se funde en la base, taparía o sería tapada en el orden equivocado.

La regla se valida antes de cocinar:

```text
baked_through = última capa del prefijo cocido (inclusive)
capas <= baked_through : baked | base
capas >  baked_through : overlay | animated | occluder | parallax | skip
```

`base` es una capa opaca que se puede tratar como prefijo; no es una capa viva.

## 2. Modos de capa

| Modo | Runtime | Uso |
|---|---|---|
| `baked` | ya está en el bitmap base | estático, sin transparencia fuera de la base |
| `base` | copia opaca en la banda entrante | base viva opaca; no se parchea por frame |
| `overlay` | celda enmascarada encima de la base | transparencia estática o animada |
| `animated` | overlay con frame actual de `TileAnimator` | agua, flores, fuego |

| `live` | toda la capa se compone en runtime; las celdas estáticas se emiten como grupos de 1 frame | capas vivas completas, prototipos |
| `occluder` | solo tras actores y en dirty rects | copas, puentes, aleros |
| `parallax` | campo separado/DPF | no es una capa libre más |
| `skip`/`collision` | no se dibuja | colisión o datos auxiliares |

Una capa `live` estática no replica la **opacidad de capa** de Tiled: si la capa usa blending global (p. ej. sombras), se resuelve con un bitplane/índice de sombra o dithering; no se asume alpha blending general. La opción de cocinado declara `shadow_mode: baked|dither|bitplane|ehb`. `baked` compone la sombra contra el fondo con alpha al hornear; `dither` aproxima la cobertura con una matriz ordenada 2x2 a partir del alfa de origen (alfa 64 = 1 de cada 4 píxeles, 255 = opaco) y usa `render.shadow_color` (por defecto negro) como índice. `bitplane` emite una máscara keep 1bpp para sombra negra; `ehb` usa la misma máscara para **half-bright EHB** (OR en el plano 5, conserva los colores 0..4) y es el camino normal del perfil EHB. `bitplane`/`ehb` omiten la capa de sombra del bake y el runtime la aplica una vez.



El cooker no acepta un tile transparente “por convención”: una capa `overlay`, `animated` u `occluder` necesita datos de máscara. La base opaca no lee máscara.

## 3. JSON mínimo

```json
{
  "render": {
    "schema": 1,
    "baked_through": "RockSlopes_Auto",
    "modes": {
      "Ground": "baked",
      "Flowers": "baked",
      "Road": "baked",
      "Shadows": "baked",
      "Object Shadows": "baked",
      "RockSlopes_Auto": "baked",
      "Water": "animated",
      "Object Layer 1": "animated"
    },
    "opaque": ["Ground", "Road", "Shadows"],
    "occluders": []
  },
  "layers": {
    "Ground": "baked",
    "Flowers": "baked",
    "Road": "baked",
    "Shadows": "baked",
    "RockSlopes_Auto": "baked",
    "Water": "animated"
  },
  "objects": { "Object Layer 1": "animated" },
  "animations": {
    "mode": "live",
    "layers": ["Water"],
    "objects": ["Object Layer 1"],
    "max_visible_cells": 64,
    "fusion": { "max_cells": 8, "max_duplicate_bytes": 0 }
  },
  "animation_budget": {
    "policy": "preserve50",
    "target_fps": 50,
    "degrade_order": ["Water", "Flowers", "Object Layer 1"]
  }
}
```

- `render.modes` es la fuente de verdad si existe; `layers`/`objects` se mantienen por compatibilidad con el cooker actual.
- `baked_through` es inclusivo. Si no se declara, el validador lo infiere y avisa de capas cocidas por encima de una viva.
- `opaque` es una pista: permite copia directa en una capa viva. Si el arte tiene transparencia, el cooker debe rechazarla o el runtime debe usar máscara.
- `occluders` debe coincidir con las capas en modo `occluder`.
- `animations.mode: "patch"` es **legacy** (base con primer frame); se acepta con aviso para no romper assets antiguos, pero no es el camino recomendado.
- `animations.fusion` controla la fusión automática de clusters: `max_cells` limita la caja (8) y `max_duplicate_bytes` el banco extra si un gid se repite (0 = solo gids únicos). El coste que se compara es el banco duplicado frente a los jobs ahorrados (`2 × (celdas - 1)` por cambio); el informe `animations.json` lo registra por grupo.
- `animations.interleaved: true` (opcional, por defecto `false`) emite cada frame como pares `[fila][plano] = imagen+máscara` para dibujarlo con un solo blit sobre un destino interleaved. Duplica el tamaño de la hoja; en Beginning Fields no compensó frente al camino planar y el banco completo no cabe en el A500 de 512K, así que el defecto planar se mantiene.

## 4. Fallback y presupuesto

El objetivo por defecto es **preservar 50 fps**. El desarrollador puede elegir `preserve50`, `target` o `off`.

Cuando el frame se acerca al presupuesto:

1. Se mantiene el scroll y el dibujado de la base.
2. Se congela el reloj de animación de las capas de menor prioridad, empezando por `Water`, después `Flowers` y por último `Object Layer 1` (fuego).
3. **No se borra el dibujado**: la celda conserva el último frame válido. El siguiente frame que entre por scroll se pinta con ese frame, no con un hueco.
4. Si el presupuesto sigue sin llegar, se reduce el número de celdas vivas actualizadas por frame o se acepta 2 campos (25 fps) según la política.

La prioridad por defecto es:

```text
fondo/agua < decoración/flores < foreground/fuego
```

El fuego se degrada último porque es el elemento con más lectura de primer plano. La política es opcional en el cook-plan y activa por defecto si no se especifica.

### Base de respaldo

La base no debe contener el primer frame de una capa viva si el frame animado tiene transparencia: revelaría el frame viejo. El flujo correcto es:

- base cocida **sin** las celdas vivas (debajo queda hierba/suelo);
- al entrar una celda, se dibuja su frame actual (o congelado) sobre esa base;
- si la animación se congela, se sigue mostrando el último frame, no un hueco.

Así el fallback no necesita un segundo bitmap completo: la base limpia + un frame válido por celda viva es suficiente. Si el desarrollador quiere una variante totalmente estática, cuece otra selección con `baked_through` al final y sin `animations`.

### 4.1 Solape con sprites estáticos

Una celda animada puede quedar debajo de un objeto estático posterior (por ejemplo, la copa de un árbol sobre el agua o una banca junto a la fogata). El runtime pinta el overlay animado **después** del bake, así que ese objeto horneado desaparecería. El cooker resuelve el solape sin congelar la celda:

- `render.bake_animated_first_frame: true` incluye el primer frame de las capas animadas en la base; el overlay vivo se pinta encima y el objeto horneado quedaría debajo.
- Para cada celda viva, el cooker compara la cobertura real de **todos** los objetos estáticos de capas superiores (alfa > 0, con flips) con la unión de píxeles opacos de todos los frames de la celda. Si el solape supera el **75 %** de la silueta, la celda se cuece (primer frame) y no se anima.
- Para las celdas que sí se animan, el cooker **no inyecta píxeles de objetos estáticos** en sus frames: el overlay conserva su arte y su máscara originales. El cooker **no emite la capa `Covers`**; el runtime conserva ese camino solo como legacy para assets externos y una celda animada no se congela ni recibe píxeles ajenos al asset.
- Las **sombras estáticas** cuentan para la regla de visibilidad (si tapan la celda, se conserva su bake) pero **no se reestampan**: su sprite es sólido y reestamparlo convertía la sombra horneada (mezcla suave) en un bloque oscuro (la cuña de 196 px junto al tocón). La sombra se conserva en la base bajo los píxeles transparentes del overlay y por el save-under.
- Un solape de borde ≤2 px se tolera: cubrir un par de píxeles del sprite es menos grave que dejar una flor/ola sin animación.

En Beginning Fields, sin política de oclusión se animan 61 celdas de Flowers y 155 de Water sin cobertura inyectada; las celdas con <25 % de silueta visible se cuecen (sombras incluidas). El plan `beginning-fields.live-flowers` usa `skip_all` y conserva 43/137 celdas animadas; el resto queda con el primer frame del bake.

### 4.2 Fase visual por grupo

Los grupos que comparten la misma línea temporal (por ejemplo, las celdas de agua o los grupos de flores) no deben cambiar de frame exactamente en el mismo tick: se percibe como una capa que pulsa en bloque. El cooker emite `phase` (0..255 ticks) a partir de la posición de la primera celda, la capa y el `gid`; el runtime evalúa el ciclo en `tick + phase`. El periodo y la duración de Tiled no cambian, y una animación que deba ir sincronizada puede dejar `phase = 0`. Es una regla del cooker genérica: no conoce nombres como `Water` ni `Flowers`. El campo viaja en el byte reservado del grupo EANM (40 B) y en `TileAnimationGroupView`, por lo que un `MapBundle` y una cabecera generada usan el mismo contrato. HOST-500 cubre el desplazamiento del primer cambio con `phase=1`.

## 4.2 Máscara solo si hace falta

## 4.3 Máscara solo si hace falta

El cooker inspecciona todas las máscaras de un grupo: `TileAnimationGroupView.flags & kTileAnimationFlagMasked` solo se activa si algún frame tiene un bit transparente. Un grupo opaco usa CopyRect, no cookie-cut, y el parche no captura/restaura save-under para sus celdas. Si además la máscara es **idéntica en todos los frames** (`kTileAnimationFlagStableMask`), el cookie-cut conserva por sí solo el fondo de los píxeles transparentes: no hace falta save-under ni `restore` y la celda se repinta con 1 blit. En Beginning Fields, los grupos de agua cumplen la silueta fija; flores y fogata tienen máscara variable y conservan save-under; no se inyectan píxeles de objetos estáticos en las celdas vivas. La decisión se registra en `animations.json` (flags) y se prueba en HOST-500.

## 4.4 Oclusión superior: animar o congelar

Cuando una celda viva queda debajo de una capa superior (copa de árbol, prop, tejado), animarla sin repintar la capa superior la borra y produce flicker. Repintar esa capa en cada frame es caro; el cook-plan ofrece una política explícita en `animations.occlusion`:

- `"threshold"` (por defecto): anima si la silueta visible supera el 25 %; las celdas restantes se cuecen. Mantiene la compatibilidad con los assets anteriores.
- `"skip"`: no anima celdas con **cualquier sprite/objeto estático superior** (las sombras no cuentan como copa opaca). La celda queda con el primer frame del bake y la capa superior no se recompone por frame; elimina el flicker a costa de congelar esas celdas.
- `"skip_all"`: como `skip`, pero también considera capas de tiles estáticas superiores. Es la variante más conservadora para mapas con overlays de tiles opacos.

`skip` y `skip_all` requieren `render.bake_animated_first_frame: true` para que la celda congelada conserve una imagen; el validador avisa si falta. La decisión es por celda y genérica: no depende del nombre de la capa ni del tileset. En Beginning Fields, el plan `live-flowers` usa `"skip_all"`: el asset actual conserva 34 celdas de Flowers y 137 de Water animadas (frente a 61/155 antes), y `verify.mjs` pasa sin flicker de copas.

### 4.5 Prioridad de animación

El cook-plan puede declarar `animations.priorities` como un mapa nombre de capa → prioridad (0..255):

```json
"priorities": { "Flowers": 0, "Water": 0, "Object Layer 1": 128 }
```

El cooker copia ese valor a `TileAnimationGroupView::priority`; `TileAnimator` construye una vez `priority_order()` (descendente) y `XLimitedPlayfield` recorre ese orden al parchear. Cuando el `FramePlan` se llena, primero se atienden foreground/personajes y el fondo queda diferido. El valor 64 es el defecto (`Decor`); 0 es fondo y 128 foreground. No es una prioridad de dibujo (el orden de capas no cambia), sino de **qué animación se actualiza** cuando el presupuesto no permite todas. El campo viaja en el byte reservado del grupo EANM (40 B) y no depende de nombres del tileset en runtime.

## 5. Objetos en una sola capa

Tiled solo tiene `Object Layer 1`; no hace falta separar capas para cocer casas y mantener props en primer plano. Lo recomendable es **no tocar el TMX original** y trabajar con una **copia de cocina** (`*.cook.tmx`) donde cada objeto declare su rol mediante clase/propiedades:

```xml
<object id="12" class="Building" ...>
  <properties>
    <property name="cook" value="baked"/>
  </properties>
</object>

<object id="37" class="Prop" ...>
  <properties>
    <property name="cook" value="foreground"/>
    <property name="sort_y" value="base"/>
  </properties>
</object>

<object id="50" class="Tree" ...>
  <properties>
    <property name="cook" value="foreground"/>
    <property name="sort_y" value="base"/>
    <property name="occluder" value="canopy"/>
  </properties>
</object>
```

- `cook=baked`: el objeto se funde en la base, como una casa de fondo.
- `cook=foreground`: el objeto no se hornea; se emite como `MapObject`/sprite (o grupo de tiles) y participa en el orden por Y.
- `sort_y=base`: la clave es `object.y + object.height` (el pie del objeto). El actor usa la misma clave (`foot_y`). Los objetos con clave menor se dibujan antes del actor; los mayores, después.
- `occluder=canopy`: separa la parte que debe tapar al actor (copa, tejado) y mantén el tronco/base en el fondo o en el objeto ordenado. Sin esta separación, un árbol grande no puede ser a la vez fondo y primer plano.
- Si una casa se puede rodear y el personaje puede pasar por detrás, **no se hornea entera**: se cuece la fachada de fondo y se deja tejado/pared delantera como `foreground`/`occluder`. Si es un decorado no atravesable, `baked` es correcto.

El cook-plan puede llevar reglas de respaldo para una copia aún sin propiedades:

```json
"objects": {
  "Object Layer 1": {
    "default": "foreground",
    "sort_y": "base",
    "rules": [
      { "gid": [477, 478, 479, 480], "mode": "baked" },
      { "class": "Building", "mode": "baked" }
    ]
  }
}
```

Las reglas por `gid` son una muleta para el fixture; para producción, clases y propiedades en la copia de cocina son la fuente de verdad. Los nombres de los objetos están vacíos, así que no son una clave fiable.

`map-objects.mjs` resuelve cada objeto así: propiedades del objeto (`cook`, `sort_y`, `occluder`) → reglas de `objects.<capa>.rules` en orden (gana la primera coincidencia por `id`/`gid`/`class`/`type`/`name`) → `default`. Los modos son `baked`, `foreground`, `occluder`, `collision` y `skip`; `sort_y` es `base` (pie = `y + h`) o `top`; un `foreground` con `occluder=canopy` pasa a `occluder` y se dibuja después de los actores. El cooker emite `objects.h` con `MapObjectView` (posición de mundo, `foot_y`, `sort_key`, imagen y rol) ordenado por profundidad, `object_sheet.bin` (planos con guarda por fila) y `object_masks.bin` (1bpp). El runtime consume `eng::map::MapObjectsView` y `upper_bound_foreground(foot_y)` para intercalar props y actores; los objetos escalados, rotados o sin `gid` se rechazan en host. La demo 208 es el consumidor de referencia. Los objetos con animación de Tiled conservan sus frames contiguos en el mismo sheet y una tabla `MapObjectAnimationView` por objeto; `map_object_sprite` + `MapSpriteCache` los dibujan en píxeles arbitrarios, sin exigir alineación a tile.

## 6. Orden y occluders

```text
base cocida (opaca)
  -> overlays vivos, de abajo arriba
    -> actores
      -> occluders (solo dirty rects)
        -> HUD
```

Un `Occluder` no se pinta en el pase normal. Se redibuja después de los actores solo si su celda intersecta un rectángulo sucio. Un occluder estático puede estar también en la base para el caso normal; el parche de occlusión es la copia de primer plano que se usa cuando un actor pasa por detrás.

## 7. Optimización de dibujo

- Base: escritura directa, sin leer destino, sin máscara, sin save-under.
- Overlay transparente: cookie-cut solo si hace falta conservar el fondo.
- Overlay opaco (`opaque: true`): copia directa, sin máscara.
- Actor: save-under del engine, no del tile.
- Objeto compuesto: `cook-animations` fusiona automáticamente clusters rectangulares de celdas animadas con la misma cadencia en un grupo de un sprite (un blit y un save-under para toda la caja); es una regla general, no una excepción por objeto. Si un gid se repite, solo se fusiona dentro del presupuesto `animations.fusion.max_duplicate_bytes` para no duplicar el banco sin control.
- Occluder: solo dirty rects, nunca la capa completa por frame.
- El scroll compone la **banda entrante**, no la pantalla completa.

## 8. Presupuesto

El presupuesto se declara, no se estima:

- coste de base por banda: `blits = celdas_banda`;
- coste de overlay: `celdas_banda * planos` si es enmascarado, `celdas_banda` si es opaco;
- coste de animación: `celdas_visibles_que_cambian * planos`;
- coste de occluder: solo celdas que intersectan dirty rects.

`TileLayerStack` expone modos y prioridad; el contador de trabajos y el reloj de frame son la señal para congelar capas.
