# INTENT - 217 file mapbundle stream

## Qué hace

Carga `MapBundle` Beginning Fields por bandas horizontales desde `DH1:map.bundle` con `eng::LevelFile<8192>` y el banco de páginas desde `DH1:pages.bin`. Reparte las 5 páginas entre 4 slots Chip y una página de staging; el scroll horizontal a 2 px/frame recorre el mundo de 640 px en vaivén y va desalojando la página LRU cuando entra una banda nueva. El HUD de host muestra misses, evictions, páginas recargadas y KB transferidos.

## Qué pretende demostrar

Que un juego A500 puede cargar y validar un MapBundle real desde fichero, presentarlo con `PagedLevelPresenter` y mantener el banco de tiles en Chip con **eviction real** de páginas: la víctima sale del slot y de la caché lógica, y la página que estaba en staging se intercambia en sitio con ella en slices de 4096 B/frame. La ventana de prefetch incluye las bandas visibles y la banda de guarda con wrap toroidal para que el anillo nunca pinte un placeholder en el borde; HOST-507/515 cubren la coherencia del desalojo y la recarga.

## Elementos en pantalla

Un pueblo boscoso top-down de 6 planos: casas con tejados amarillos y muros de piedra, ventanas, puertas, macetas y escalinatas; muros de roca, árboles redondos y pinos, arbustos, flores rojas y blancas, camino de tierra, cajas, barriles, montones de heno, agua con orilla y vallas. En la franja superior se dibuja el HUD de depuración del host con número de demo, versión, frame, fps y contadores de páginas.

## Evolución temporal

La cámara avanza en horizontal a 2 px/frame entre 0 y 320 px y vuelve en sentido contrario. El terreno debe desplazarse de forma continua, con las costuras de banda alineadas y sin columnas de placeholder, rayas verticales, huecos ni basura en los bordes durante las recargas de página. El HUD debe ver incrementar `evict` y `pages` al cruzar bandas; cada recarga debe completarse sin dejar restos de la página desalojada.
