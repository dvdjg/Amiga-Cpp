# INTENT - 215 asset tilemap scroll

## Qué hace

Carga un tilemap registrado por `src/assets.manifest.json` (`kind:"tilemap"`) mediante `app.game_assets()` y `app.load<TilemapView>("terrain")`. Liga el resultado a una capa `eng::TileScroll` y deja que el `App` componga y presente el playfield; el juego solo avanza la cámara X. No usa `INCBIN`, no abre `MapBundle` y no toca `FramePlan`, Copper ni registros.

## Qué pretende demostrar

El mismo contrato de asset de la Caverna funciona en un consumidor distinto, esta vez por el camino de tiras (`TileScroll`) en lugar de DPF. Esto valida que el manifiesto genera header, `Assets::add_tilemap` copia banco/ids/paleta y `app.load<TilemapView>` entrega una vista ligable sin adaptadores de juego. También sirve para detectar regresiones del manifiesto y de `set_plan`/`set_tilemap`.

## Elementos en pantalla

Un paisaje top-down de 3 planos y 8 colores formado por 32 tiles de 16x16: hierba con flores y arbustos, un camino de tierra horizontal, una casa de dos alturas con tejado, ventana y puerta, un lago azul con orilla clara a la izquierda, árboles repartidos por el borde superior, la zona derecha y la fila inferior, y flores azules dispersas. No hay actores, jugador, HUD propio ni sprites; la captura del runner añade el HUD de host fuera del playfield.

## Evolución temporal

La cámara recorre horizontalmente el periodo toroidal de 40 tiles (640 px) a 2 px por frame y vuelve a empezar. El paisaje debe desplazarse de forma continua y sin cortes: el camino, la hierba y las flores entran por la derecha y salen por la izquierda; el lago y la casa se mueven con el mapa, sin huecos, columnas duplicadas ni basura en la última fila. No hay scroll vertical en esta demo; la variante vertical/omnidireccional vive en la Caverna.
