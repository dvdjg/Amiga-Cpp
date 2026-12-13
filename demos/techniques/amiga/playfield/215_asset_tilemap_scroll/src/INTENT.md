# INTENT - 215 asset tilemap scroll

## Qué hace

Carga un tilemap registrado por `src/assets.manifest.json` (`kind:"tilemap"`) mediante `app.game_assets()` y `app.load<TilemapView>("terrain")`. Liga el resultado a una capa `eng::TileScroll` y deja que el `App` componga y presente el playfield; el juego solo avanza la cámara X. No usa `INCBIN`, no abre `MapBundle` y no toca `FramePlan`, Copper ni registros.

## Qué pretende demostrar

El mismo contrato de asset de la Caverna funciona en un consumidor distinto, esta vez por el camino de tiras (`TileScroll`) en lugar de DPF. Esto valida que el manifiesto genera header, `Assets::add_tilemap` copia banco/ids/paleta y `app.load<TilemapView>` entrega una vista ligable sin adaptadores de juego. También sirve para detectar regresiones del manifiesto y de `set_plan`/`set_tilemap`.

## Elementos en pantalla

Un único campo de terreno compuesto por tiles de 16×16 (tres planos). No hay actores, jugador, HUD propio ni sprites; el objetivo es ver el patrón de tiles y su desplazamiento horizontal. La captura del runner añade el HUD de host fuera del playfield.

## Evolución temporal

La cámara recorre el periodo del mapa a 2 px por frame y vuelve a empezar al alcanzar el periodo. El test busca continuidad: el terreno debe entrar por la derecha sin huecos, columnas duplicadas ni restos de la ventana anterior. No hay scroll vertical en esta demo; la variante vertical/omnidireccional vive en la Caverna.
