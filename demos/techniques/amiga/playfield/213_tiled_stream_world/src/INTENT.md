# INTENT - 213_tiled_stream_world

## Qué hace

Convierte Beginning Fields en un mapa paginado por bandas de 8 filas. Cada banda tiene su propia página de tiles; los tiles compartidos se duplican para que una ventana de 16 filas use como máximo dos páginas. El banco fuente vive en `dh1:pages.bin` y se lee con `FileTilePageSource`; solo dos slots están en Chip. `PagedLevelView` traduce `VisualId` a página y slot, mientras `PagedLevelPresenter` conduce el scroll vertical.

## Qué pretende demostrar

- Que el cooker puede agrupar y duplicar tiles por localidad espacial.
- Que una página se puede cargar desde fichero sin bloquear el render: si falta, se usa placeholder y el prefetch la sustituye.
- Que `TilePageCache`, `TilePageSlots`, `TilePageFence` y `PagedLayerView` funcionan en un A500 de 512 KB Chip + 512 KB Slow.
- Que el mapa se ve igual que la base cocida, sin huecos ni tiles equivocados.

## Elementos en pantalla

- Beginning Fields a 320×256, con el terreno, caminos, agua, flores, edificios y props de la base cocida.
- Scroll vertical continuo; al cruzar una banda de 8 celdas se precarga la siguiente página.
- Sin HUD: la pantalla debe mostrar solo el mapa para evaluar continuidad y placeholders.

## Evolución temporal

1. Init: se abren bundle, páginas y slots; se precargan las páginas 0 y 1 desde `dh1:pages.bin` antes de arrancar la escena.
2. Scroll: la cámara baja 2 px/frame. Al entrar en una banda nueva se solicita la página siguiente; el prefetcher la copia al slot disponible y el LRU puede reutilizar el slot de una banda ya no visible.
3. Cierre: al llegar al final se vuelve al principio; las páginas se vuelven a pedir y el mapa debe mantener la continuidad sin errores.
