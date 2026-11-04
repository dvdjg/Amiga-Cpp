# INTENT - 214 Objetos animados Tiled genéricos

## Qué hace

## Qué pretende demostrar

- Seleccionar una animación fusionada por metadatos y no por nombre ni por un tamaño fijo.
- Mantener el fondo estático horneado mientras el objeto animado cambia de frame.
- Servir de banco para conectar después el índice espacial incremental sin rehacer el camino de dibujo.

## Qué debe verse

Un mapa rural de Beginning Fields con la base horneada, agua y flores en su primer frame y una **fogata animada** sobre el fondo estático. La cámara recorre el mapa y se detiene en la fogata (o en las paradas heredadas de la visita); el objeto no debe ser un hueco ni un rectángulo pegado: sus llamas cambian de frame manteniendo la base de piedra y la hierba.

## Elementos en pantalla

- Fondo Tiled horneado con caminos, agua, árboles, casa y objetos estáticos.
- Un grupo fusionado de 32×32 para la fogata, seleccionado por metadatos del grupo.
- HUD de host con `O` (objetos fusionados), `X/Y` de cámara, `A` (frame de arte) y geometría.
- Cursor de depuración de la escena.

## Evolución temporal

- Scroll de cámara con paso de 2 px por frame y paradas de 3 s.
- En la parada de fogata, el frame de arte del grupo cambia según su línea temporal; el fondo no se recompone.
- El HUD debe mostrar al menos `O=1`; el frame `A` debe avanzar mientras la fogata está visible.

## Criterio de éxito

La secuencia debe mostrar la fogata cambiando de llamas sin huecos ni bloques negros, con la base estática intacta. Si no hay fogata en el encuadre, el frame `A` y el HUD deben seguir siendo coherentes.
