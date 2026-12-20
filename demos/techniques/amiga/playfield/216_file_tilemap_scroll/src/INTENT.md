# INTENT - 216 file tilemap scroll

## Qué hace

Genera un terreno top-down propio (32 tiles de 16x16 en 3 planos, mapa de 256x32 celdas y paleta de 32 palabras `0x0RGB`) y lo publica como tres ficheros en `DH1:`. El juego los carga con `eng::TilemapFile<3072, 16384>` y `eng::res::PaletteFile<32>`: arranca las lecturas asíncronas de banco, celdas y paleta, bombea `file_pump` y entrega los `FileDone` a `on_msg` antes de que `App::start()` tome el display. En `init` obtiene `TilemapView` con la paleta decodificada del fichero, lo liga a `eng::TileScroll` y el `App` compone la capa; el juego solo avanza la cámara X a 2 px por frame.

## Qué pretende demostrar

Que un juego A500 puede cargar contenido de tilemap y paleta desde disco con las APIs reutilizables `TilemapFile` (`FileBuffer` + `decode_tilemap_view`) y `PaletteFile` (`FileBuffer` + decodificación big-endian a `PaletteWords`) sin construir un manifiesto de compilación ni tocar `MapBundle`, Copper o registros. También fija dos correcciones necesarias para que el resultado sea coherente: el asset de la demo 215 era un patrón sintético de rayas y el `StripComposer` emitía un `DIWSTOP` de 256 líneas sobre un anillo de 208, dejando basura en las filas inferiores; la demo 216 usa arte propio y valida el `DIWSTOP` de 208 en HOST-245.

## Elementos en pantalla

Un campo de hierba con flores y arbustos; un camino de tierra horizontal con ensanchamiento frente a una casa de dos alturas (tejado a dos aguas, ventana y puerta); un lago con orilla de arena a la izquierda; árboles repartidos por el borde superior, la zona derecha y la fila inferior; y flores azules dispersas. La paleta de 8 colores usa verdes, marrones, azul de agua y crema. La captura del runner añade el HUD de host fuera del playfield.

## Evolución temporal

La cámara recorre horizontalmente el periodo toroidal de 40 tiles (640 px) a 2 px por frame y vuelve a empezar. El paisaje debe desplazarse de forma continua y sin cortes: el camino, la hierba y las flores entran por la derecha y salen por la izquierda; el lago y la casa se desplazan rígidamente con el mapa, sin huecos, columnas duplicadas ni basura en la última fila. No hay scroll vertical ni actores animados en esta demo.
