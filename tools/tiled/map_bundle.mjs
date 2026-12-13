#!/usr/bin/env node
// Formato `MapBundle` v1/v2 (host) y emisión de la cabecera C para el runtime.
//
// Formato big-endian (m68k), pensado para leerse sin heap en `eng::map::MapAssetView`.
// v2 añade catálogo `VisualId` y nombres/modos de capa; es la primera versión **baked**: un banco de tiles compartido + una o más capas de
// celdas u16 (índice de banco) + una paleta de palabras Amiga. Los IDs estables,
// catálogo de páginas y objetos llegarán en versiones posteriores; el header ya
// reserva flags y versión para evolucionar.
//
// Cabecera (40 B):
//   0  'EMAP'
//   4  u16 version
//   6  u16 flags
//   8  u8  tile_w
//   9  u8  tile_h
//   10 u8  planes
//   11 u8  chunk_log2 (0 = baked)
//   12 u16 layer_count
//   14 u16 palette_count
//   16 u16 tile_count
//   18 u16 reserved
//   20 u32 bank_bytes (banco externo)
//   24 u32 layers_offset
//   28 u32 palette_offset
//   32 u32 total_size
//   36 u32 reserved
// LayerDesc (32 B): id, mode, width, height, origin_x, origin_y, wrap_x, wrap_y,
//   empty_tile, reserved, cells_offset, cells_bytes, reserved.
// Paleta: palette_count palabras u16 0x0RGB. Celdas: u16 BE row-major.

export const MAP_BUNDLE_MAGIC = 'EMAP';
export const MAP_BUNDLE_VERSION = 1;
export const MAP_LAYER_DESC_SIZE = 32;
export const MAP_BUNDLE_HEADER_SIZE = 40;

export const LAYER_MODES = Object.freeze({
	Baked: 0,
	Base: 1,
	Overlay: 2,
	Occluder: 3,
	Parallax: 4,
	CollisionOnly: 5,
});

const toWord = (rgb) => ((((rgb[0] ?? 0) & 0xf0) << 4) | (((rgb[1] ?? 0) & 0xf0) << 0) | (((rgb[2] ?? 0) & 0xf0) >> 4));

export function packMapBundle({ tileWidth, tileHeight, planes, tileCount, bankBytes, palette, layers }) {
	if (tileWidth <= 0 || tileHeight <= 0 || planes < 1 || planes > 6) throw new Error('MapBundle: geometría inválida');
	if (!Array.isArray(palette) || palette.length !== 1 << planes) throw new Error('MapBundle: palette_count debe ser 2^planes');
	if (!Array.isArray(layers) || layers.length === 0 || layers.length > 0xffff) throw new Error('MapBundle: layer_count inválido');
	if (tileCount > 0xffff) throw new Error('MapBundle: tile_count > 65535 (v1)');
	const paletteOffset = MAP_BUNDLE_HEADER_SIZE + layers.length * MAP_LAYER_DESC_SIZE;
	const cellsStart = paletteOffset + palette.length * 2;
	let total = cellsStart;
	for (const layer of layers) {
		if (layer.width <= 0 || layer.height <= 0) throw new Error('MapBundle: capa sin dimensiones');
		if (!Array.isArray(layer.cells) || layer.cells.length !== layer.width * layer.height) throw new Error('MapBundle: celdas no cuadran');
		total += layer.cells.length * 2;
	}
	const buf = Buffer.alloc(total, 0);
	buf.write(MAP_BUNDLE_MAGIC, 0, 'ascii');
	buf.writeUInt16BE(MAP_BUNDLE_VERSION, 4);
	buf.writeUInt16BE(0, 6);
	buf[8] = tileWidth;
	buf[9] = tileHeight;
	buf[10] = planes;
	buf[11] = 0;
	buf.writeUInt16BE(layers.length, 12);
	buf.writeUInt16BE(palette.length, 14);
	buf.writeUInt16BE(tileCount, 16);
	buf.writeUInt16BE(0, 18);
	buf.writeUInt32BE(bankBytes >>> 0, 20);
	buf.writeUInt32BE(MAP_BUNDLE_HEADER_SIZE, 24);
	buf.writeUInt32BE(paletteOffset, 28);
	buf.writeUInt32BE(total, 32);
	buf.writeUInt32BE(0, 36);
	let cellsOffset = cellsStart;
	for (let i = 0; i < layers.length; ++i) {
		const layer = layers[i];
		const at = MAP_BUNDLE_HEADER_SIZE + i * MAP_LAYER_DESC_SIZE;
		buf.writeUInt16BE(layer.id ?? i, at + 0);
		buf.writeUInt16BE(layer.mode ?? 0, at + 2);
		buf.writeUInt16BE(layer.width, at + 4);
		buf.writeUInt16BE(layer.height, at + 6);
		buf.writeInt16BE(layer.originX ?? 0, at + 8);
		buf.writeInt16BE(layer.originY ?? 0, at + 10);
		buf.writeUInt16BE(layer.wrapX ?? 0, at + 12);
		buf.writeUInt16BE(layer.wrapY ?? 0, at + 14);
		buf.writeUInt16BE(layer.emptyTile ?? 0xffff, at + 16);
		buf.writeUInt16BE(0, at + 18);
		buf.writeUInt32BE(cellsOffset, at + 20);
		buf.writeUInt32BE(layer.cells.length * 2, at + 24);
		buf.writeUInt32BE(0, at + 28);
		for (let k = 0; k < layer.cells.length; ++k) buf.writeUInt16BE(layer.cells[k] & 0xffff, cellsOffset + k * 2);
		cellsOffset += layer.cells.length * 2;
	}
	for (let i = 0; i < palette.length; ++i) buf.writeUInt16BE(toWord(palette[i]), paletteOffset + i * 2);
	return buf;
}

export function bundleHeader(name, buffer) {
	const lines = [
		`// MapBundle v${buffer.readUInt16BE(4)} (${buffer.length} B) generado por tools/tiled/cook-map.mjs.`,
		`// Formato big-endian; consumir con eng::map::MapAssetView.`,
		'#pragma once',
		`#define TILED_MAP_PLANES ${buffer[10]}u`,
		`static const unsigned char ${name}[] = {`,
	];
	for (let i = 0; i < buffer.length; i += 16) {
		const row = [...buffer.subarray(i, i + 16)].map((value) => `0x${value.toString(16).padStart(2, '0')}`).join(', ');
		lines.push(`\t${row},`);
	}
	lines.push('};');
	lines.push(`static const unsigned int ${name}_size = ${buffer.length}u;`);
	lines.push('');
	return lines.join('\n');
}


export const MAP_BUNDLE_VERSION_V2 = 2;
export const MAP_BUNDLE_HEADER_SIZE_V2 = 56;
export const MAP_BUNDLE_VERSION_V3 = 3;
export const MAP_BUNDLE_HEADER_SIZE_V3 = 64;
export const MAP_BUNDLE_GAMEPLAY_OFFSET = 56;
export const MAP_BUNDLE_GAMEPLAY_BYTES = 60;
export const GAMEPLAY_CHUNK_VERSION = 1;
export const GAMEPLAY_CHUNK_VERSION_V2 = 2;
export const GAMEPLAY_HEADER_SIZE = 40;
export const GAMEPLAY_CHUNK_VERSION_V3 = 3;
export const GAMEPLAY_HEADER_SIZE_V3 = 56;
export const POLYGON_CHUNK_VERSION = 1;
export const POLYGON_HEADER_SIZE = 16;
export const POLYGON_RECORD_SIZE = 8;
export const GAMEPLAY_LOGIC_SIZE = 16;
export const GAMEPLAY_SHAPE_SIZE = 10;
export const OBJECT_CHUNK_VERSION = 1;
export const OBJECT_HEADER_SIZE = 40;
export const OBJECT_RECORD_SIZE = 16;
export const OBJECT_IMAGE_SIZE = 16;
export const OBJECT_ANIMATION_SIZE = 12;
const LOGIC_KIND = Object.freeze({
	Spawn: 2, Trigger: 3, Collider: 4, Door: 5, Mechanism: 6, Decor: 7,
});
export const MAP_BUNDLE_ANIM_OFFSET = 48;
export const MAP_BUNDLE_ANIM_BYTES = 52;
export const ANIM_CHUNK_HEADER_SIZE = 48;
export const ANIM_CHUNK_VERSION = 1;
export const ANIM_GROUP_SIZE = 40;
export const ANIM_LAYER_SIZE = 12;
export const ANIM_CELL_SIZE = 6;

/// Empaqueta las tablas de animacion BE. Los frames/mascaras NO van aqui:
/// son bancos Chip externos (DMA); el chunk solo contiene grupos, mapas de
/// celdas y la lista dispersa.
/// \param {object|null} tables `{groups,cells,layers,frame_stride,mask_stride,tile,planes,frame_count}`.
/// \returns {Buffer} chunk `EANM` v1.
export function packAnimationChunk(tables) {
	if (tables == null) return null;
	const groups = tables.groups ?? [];
	const cells = tables.cells ?? [];
	const layers = tables.layers ?? [];
	if (groups.length > 0xffff || cells.length > 0xffff || layers.length > 0xffff) throw new Error('AnimationChunk: conteos > 65535');
	const groupsAt = ANIM_CHUNK_HEADER_SIZE;
	const layersAt = groupsAt + groups.length * ANIM_GROUP_SIZE;
	const cellsAt = layersAt + layers.length * ANIM_LAYER_SIZE;
	let cursor = cellsAt + cells.length * ANIM_CELL_SIZE;
	const layerOffsets = layers.map((layer) => {
		const at = cursor;
		cursor += layer.width * layer.height * 2;
		return at;
	});
	const buf = Buffer.alloc(cursor, 0);
	buf.write('EANM', 0, 'ascii');
	buf.writeUInt16BE(ANIM_CHUNK_VERSION, 4);
	buf.writeUInt16BE(groups.length, 6);
	buf.writeUInt16BE(layers.length, 8);
	buf.writeUInt16BE(cells.length, 10);
	buf.writeUInt32BE(tables.frame_stride >>> 0, 12);
	buf.writeUInt32BE(tables.mask_stride >>> 0, 16);
	buf.writeUInt16BE(tables.tile >>> 0, 20);
	buf[22] = tables.planes >>> 0;
	buf[23] = 0;
	buf.writeUInt32BE(groupsAt, 24);
	buf.writeUInt32BE(layersAt, 28);
	buf.writeUInt32BE(cellsAt, 32);
	buf.writeUInt32BE(cursor - (cellsAt + cells.length * ANIM_CELL_SIZE), 36);
	buf.writeUInt32BE(tables.frame_count >>> 0, 40);
	for (let i = 0; i < groups.length; ++i) {
		const g = groups[i];
		const at = groupsAt + i * ANIM_GROUP_SIZE;
		buf.writeUInt16BE(g.first_frame ?? 0, at + 0);
		buf[at + 2] = g.frame_count ?? 0;
		buf[at + 3] = g.flags ?? 0;
		buf.writeUInt16BE(g.first_cell ?? 0, at + 4);
		buf.writeUInt16BE(g.cell_count ?? 0, at + 6);
		for (let f = 0; f < 8; ++f) buf[at + 8 + f] = g.durations?.[f] ?? 0;
		buf.writeUInt16BE(g.pixel_width ?? 0, at + 16);
		buf.writeUInt16BE(g.pixel_height ?? 0, at + 18);
		buf.writeUInt32BE(g.sheet_offset ?? 0, at + 20);
		buf.writeUInt32BE(g.frame_stride ?? 0, at + 24);
		buf.writeUInt32BE(g.mask_offset ?? 0, at + 28);
		buf.writeUInt32BE(g.mask_stride ?? 0, at + 32);
		buf[at + 36] = g.opaque_mask ?? 0;
		// Byte reservado del grupo: desfase de fase para no sincronizar todas
		// las celdas de una capa. Mantiene ANIM_GROUP_SIZE=40 y compatibilidad
		// con bundles previos (byte 0 = sin desfase).
		buf[at + 37] = g.phase ?? 0;
		buf[at + 38] = g.priority ?? 64;
	}
	for (let i = 0; i < layers.length; ++i) {
		const layer = layers[i];
		const at = layersAt + i * ANIM_LAYER_SIZE;
		buf.writeUInt32BE(layerOffsets[i], at + 0);
		buf.writeUInt16BE(layer.width, at + 4);
		buf.writeUInt16BE(layer.height, at + 6);
		buf.writeUInt16BE(layer.wrap_x ?? layer.width, at + 8);
		buf.writeUInt16BE(layer.wrap_y ?? layer.height, at + 10);
		for (let k = 0; k < layer.cells.length; ++k) buf.writeUInt16BE(layer.cells[k] & 0xffff, layerOffsets[i] + k * 2);
	}
	for (let i = 0; i < cells.length; ++i) {
		const c = cells[i];
		const at = cellsAt + i * ANIM_CELL_SIZE;
		buf.writeUInt16BE(c.x, at + 0);
		buf.writeUInt16BE(c.y, at + 2);
		buf[at + 4] = c.layer;
	}
	return buf;
}

/// Empaqueta el chunk `EOBJ`: metadatos de objetos de arte, imágenes y
/// animaciones. Los píxeles siguen en `object_sheet.bin`/`object_masks.bin`.
/// \param {object} objects `{ objects, images, animations, foreground_count }`.
/// \returns {Buffer} chunk completo, alineado a palabra.
export function packObjectChunk(objects) {
	const list = objects?.objects ?? [];
	const images = objects?.images ?? [];
	const animations = objects?.animations ?? [];
	const foreground = objects?.foreground_count ?? 0;
	if (list.length > 0xffff || images.length > 0xffff || animations.length > 0xffff) {
		throw new Error('ObjectChunk: conteos > 65535');
	}
	const objectsAt = OBJECT_HEADER_SIZE;
	const imagesAt = objectsAt + list.length * OBJECT_RECORD_SIZE;
	const animationsAt = imagesAt + images.length * OBJECT_IMAGE_SIZE;
	const pairsAt = animationsAt + animations.length * OBJECT_ANIMATION_SIZE;
	let total = pairsAt + images.length * 4;
	if (total & 1) ++total;
	const buf = Buffer.alloc(total, 0);
	buf.write('EOBJ', 0, 'ascii');
	buf.writeUInt16BE(OBJECT_CHUNK_VERSION, 4);
	buf.writeUInt16BE(list.length, 6);
	buf.writeUInt16BE(images.length, 8);
	buf.writeUInt16BE(animations.length, 10);
	buf.writeUInt16BE(foreground, 12);
	buf.writeUInt32BE(objectsAt, 16);
	buf.writeUInt32BE(imagesAt, 20);
	buf.writeUInt32BE(animationsAt, 24);
	buf.writeUInt32BE(pairsAt, 28);
	buf.writeUInt32BE(total, 32);
	for (let i = 0; i < list.length; ++i) {
		const o = list[i];
		const at = objectsAt + i * OBJECT_RECORD_SIZE;
		buf.writeInt16BE(Math.round(o.x ?? 0), at + 0);
		buf.writeInt16BE(Math.round(o.y ?? 0), at + 2);
		buf.writeInt16BE(Math.round(o.foot_y ?? (o.y ?? 0) + (o.h ?? 0)), at + 4);
		buf.writeUInt16BE(o.w ?? 0, at + 6);
		buf.writeUInt16BE(o.h ?? 0, at + 8);
		buf.writeUInt16BE(o.id ?? 0, at + 10);
		buf.writeUInt16BE(o.image ?? 0, at + 12);
		buf[at + 14] = o.kind === 'occluder' ? 1 : 0;
		buf[at + 15] = o.sort_y === 'top' ? 1 : 0;
	}
	for (let i = 0; i < images.length; ++i) {
		const image = images[i];
		const at = imagesAt + i * OBJECT_IMAGE_SIZE;
		buf.writeUInt32BE(image.sheet_word_offset ?? 0, at + 0);
		buf.writeUInt32BE(image.mask_word_offset ?? 0, at + 4);
		buf.writeUInt16BE(image.width ?? 0, at + 8);
		buf.writeUInt16BE(image.height ?? 0, at + 10);
		buf.writeUInt16BE(image.row_words ?? 0, at + 12);
		buf.writeUInt16BE(0, at + 14);
	}
	for (let i = 0; i < animations.length; ++i) {
		const anim = animations[i];
		const at = animationsAt + i * OBJECT_ANIMATION_SIZE;
		buf.writeUInt16BE(anim.frame_stride_words ?? 0, at + 0);
		buf[at + 2] = anim.frame_count ?? 1;
		buf[at + 3] = 0;
		for (let f = 0; f < 8; ++f) buf[at + 4 + f] = anim.durations?.[f] ?? 0;
	}
	for (let i = 0; i < images.length; ++i) {
		buf.writeUInt32BE(images[i].pair_word_offset ?? 0, pairsAt + i * 4);
	}
	return buf;
}

/// Empaqueta el chunk `EPOL`: polígonos y vértices s16 BE.
export function packPolygonChunk(polygons) {
	const list = polygons ?? [];
	let vertexCount = 0;
	for (const polygon of list) vertexCount += polygon.points?.length ?? 0;
	if (list.length > 0xffff || vertexCount / 2 > 0xffff) throw new Error('PolygonChunk: conteos > 65535');
	const verticesAt = POLYGON_HEADER_SIZE + list.length * POLYGON_RECORD_SIZE;
	let total = verticesAt + vertexCount * 2;
	if (total & 1) ++total;
	const buf = Buffer.alloc(total, 0);
	buf.write('EPOL', 0, 'ascii');
	buf.writeUInt16BE(POLYGON_CHUNK_VERSION, 4);
	buf.writeUInt16BE(list.length, 6);
	buf.writeUInt16BE(vertexCount, 8);
	let vertexOffset = 0;
	for (let i = 0; i < list.length; ++i) {
		const points = list[i].points ?? [];
		const at = POLYGON_HEADER_SIZE + i * POLYGON_RECORD_SIZE;
		buf.writeUInt32BE(vertexOffset, at + 0);
		buf.writeUInt16BE(points.length, at + 4);
		buf[at + 6] = list[i].material ?? 1;
		for (const value of points) {
			buf.writeInt16BE(Math.round(value), verticesAt + vertexOffset * 2);
			++vertexOffset;
		}
	}
	return buf;
}

/// por celda y shapes rectangulares. Todo va en BE para que `MapGameplayView`
/// lo lea sin heap tanto en host como en 68000.
/// \param {object} gameplay `{ logic, collision }`; `collision` lo emite
///        `cook-collision.mjs` con `cells`, `width`, `height`, `shapes`.
/// \returns {Buffer} chunk completo.
export function packGameplayChunk(gameplay) {
	if (gameplay == null) return null;
	const collision = gameplay.collision ?? null;
	const logic = gameplay.logic ?? [];
	const shapes = collision?.shapes ?? [];
	const width = collision?.width ?? 0;
	const height = collision?.height ?? 0;
	const cells = collision?.cells ?? new Uint8Array(0);
	const shadow = gameplay.shadow ?? null;
	const polygons = gameplay.polygons ?? [];
	if (width > 0xffff || height > 0xffff || logic.length > 0xffff || shapes.length > 0xffff) {
		throw new Error('GameplayChunk: conteos > 65535');
	}
	if (width > 0 && cells.length < width * height) throw new Error('GameplayChunk: celdas incompletas');
	const version = polygons.length > 0 ? GAMEPLAY_CHUNK_VERSION_V3 :
		(shadow == null ? GAMEPLAY_CHUNK_VERSION : GAMEPLAY_CHUNK_VERSION_V2);
	const headerSize = version === GAMEPLAY_CHUNK_VERSION_V3 ? GAMEPLAY_HEADER_SIZE_V3 :
		(version === GAMEPLAY_CHUNK_VERSION_V2 ? GAMEPLAY_HEADER_SIZE_V2 : GAMEPLAY_HEADER_SIZE);
	const logicAt = headerSize;
	const cellsAt = logicAt + logic.length * GAMEPLAY_LOGIC_SIZE;
	const shapesAt = cellsAt + width * height;
	let total = shapesAt + shapes.length * GAMEPLAY_SHAPE_SIZE;
	if (total & 1) ++total; // palabra para el siguiente chunk
	const objectChunk = gameplay.objects == null ? null : packObjectChunk(gameplay.objects);
	const objectsAt = objectChunk == null ? 0 : total;
	total += objectChunk?.length ?? 0;
	const polygonChunk = polygons.length === 0 ? null : packPolygonChunk(polygons);
	const polygonsAt = polygonChunk == null ? 0 : total;
	total += polygonChunk?.length ?? 0;
	const buf = Buffer.alloc(total, 0);
	buf.write('EGMP', 0, 'ascii');
	buf.writeUInt16BE(version, 4);
	buf.writeUInt16BE(logic.length, 6);
	buf.writeUInt16BE(width, 8);
	buf.writeUInt16BE(height, 10);
	buf.writeUInt16BE(shapes.length, 12);
	buf.writeUInt16BE(gameplay.wrapX ?? width, 14);
	buf.writeUInt16BE(gameplay.wrapY ?? height, 16);
	if (shadow != null) {
		buf.writeUInt16BE(shadow.width ?? 0, 40);
		buf.writeUInt16BE(shadow.height ?? 0, 42);
		buf.writeUInt16BE(shadow.rowBytes ?? 0, 44);
		buf.writeUInt16BE(gameplay.pageTiles ?? 0, 46);
	}
	buf.writeUInt32BE(logicAt, 20);
	buf.writeUInt32BE(cellsAt, 24);
	buf.writeUInt32BE(shapesAt, 28);
	for (let i = 0; i < logic.length; ++i) {
		const o = logic[i];
		const at = logicAt + i * GAMEPLAY_LOGIC_SIZE;
		buf.writeInt16BE(Math.round(o.x ?? 0), at + 0);
		buf.writeInt16BE(Math.round(o.y ?? 0), at + 2);
		buf.writeUInt16BE(Math.max(1, Math.round(o.w ?? 1)), at + 4);
		buf.writeUInt16BE(Math.max(1, Math.round(o.h ?? 1)), at + 6);
		buf.writeUInt16BE(o.id ?? 0, at + 8);
		buf[at + 10] = o.layer ?? 0;
		buf[at + 11] = o.kindNumeric ?? LOGIC_KIND[o.kind] ?? 2;
		buf[at + 12] = o.flags ?? 0;
		buf.writeUInt16BE(0, at + 14);
	}
	buf.set(cells.subarray(0, width * height), cellsAt);
	for (let i = 0; i < shapes.length; ++i) {
		const s = shapes[i];
		const at = shapesAt + i * GAMEPLAY_SHAPE_SIZE;
		buf.writeInt16BE(Math.round(s.x ?? 0), at + 0);
		buf.writeInt16BE(Math.round(s.y ?? 0), at + 2);
		buf.writeUInt16BE(Math.max(1, Math.round(s.w ?? 1)), at + 4);
		buf.writeUInt16BE(Math.max(1, Math.round(s.h ?? 1)), at + 6);
		buf[at + 8] = s.material ?? 1;
		buf[at + 9] = 0;
	}
	if (objectChunk != null) {
		buf.writeUInt32BE(objectsAt, 32);
		buf.writeUInt32BE(objectChunk.length, 36);
		objectChunk.copy(buf, objectsAt);
	}
	if (polygonChunk != null) {
		buf.writeUInt32BE(polygonsAt, 48);
		buf.writeUInt32BE(polygonChunk.length, 52);
		polygonChunk.copy(buf, polygonsAt);
	}
	return buf;
}

/// Empaqueta un MapBundle v2/v3: cabecera de 56/64 B, capas con nombre/modo,
/// catalogo VisualId -> tile del banco y blob de nombres UTF-8. Las celdas
/// guardan VisualId, no indices de banco; con un catalogo identidad el
/// resultado es equivalente al v1, pero el runtime ya no confunde ambas cosas.
/// Con `gameplay` emite v3 y añade el chunk `EGMP` al final.
export function packMapBundleV2({ tileWidth, tileHeight, planes, tileCount, bankBytes, palette, layers, catalog, names, animations = null, gameplay = null }) {
	if (tileWidth <= 0 || tileHeight <= 0 || planes < 1 || planes > 6) throw new Error('MapBundle v2: geometria invalida');
	if (!Array.isArray(palette) || palette.length !== 1 << planes) throw new Error('MapBundle v2: palette_count debe ser 2^planes');
	if (!Array.isArray(layers) || layers.length === 0 || layers.length > 0xffff) throw new Error('MapBundle v2: layer_count invalido');
	if (tileCount > 0xffff) throw new Error('MapBundle v2: tile_count > 65535');
	const visualCount = catalog?.length ?? tileCount;
	if (visualCount > 0xffff) throw new Error('MapBundle v2: visual_count > 65535');
	if (catalog != null && catalog.length !== visualCount) throw new Error('MapBundle v2: catalogo incompleto');
	const encodedNames = layers.map((layer, i) => Buffer.from(layer.name ?? names?.[i] ?? `layer_${i}`, 'utf8'));
	const namesBlob = Buffer.concat(encodedNames.map((name) => Buffer.concat([name, Buffer.from([0])])));
	const nameOffsets = [];
	let nameCursor = 0;
	for (const name of encodedNames) { nameOffsets.push(nameCursor); nameCursor += name.length + 1; }

	const gameplayChunk = packGameplayChunk(gameplay);
	const version = gameplayChunk == null ? MAP_BUNDLE_VERSION_V2 : MAP_BUNDLE_VERSION_V3;
	const headerSize = gameplayChunk == null ? MAP_BUNDLE_HEADER_SIZE_V2 : MAP_BUNDLE_HEADER_SIZE_V3;
	const layersOffset = headerSize;
	const paletteOffset = layersOffset + layers.length * MAP_LAYER_DESC_SIZE;
	const cellsStart = paletteOffset + palette.length * 2;
	let cellsOffset = cellsStart;
	for (const layer of layers) {
		if (layer.width <= 0 || layer.height <= 0) throw new Error('MapBundle v2: capa sin dimensiones');
		if (!Array.isArray(layer.cells) || layer.cells.length !== layer.width * layer.height) throw new Error('MapBundle v2: celdas no cuadran');
		for (const cell of layer.cells) if (cell !== 0xffff && cell >= visualCount) throw new Error('MapBundle v2: VisualId fuera de catalogo');
		cellsOffset += layer.cells.length * 2;
	}
	const catalogOffset = cellsOffset;
	const namesOffset = catalogOffset + visualCount * 2;
	const animation = packAnimationChunk(animations);
	const animationOffset = animation == null ? 0 : namesOffset + namesBlob.length;
	const gameplayOffset = gameplayChunk == null ? 0 :
		(namesOffset + namesBlob.length + (animation?.length ?? 0));
	const total = namesOffset + namesBlob.length + (animation?.length ?? 0) +
		(gameplayChunk?.length ?? 0);
	const buf = Buffer.alloc(total, 0);
	buf.write(MAP_BUNDLE_MAGIC, 0, 'ascii');
	buf.writeUInt16BE(version, 4);
	buf.writeUInt16BE(0, 6);
	buf[8] = tileWidth;
	buf[9] = tileHeight;
	buf[10] = planes;
	buf[11] = 0;
	buf.writeUInt16BE(layers.length, 12);
	buf.writeUInt16BE(palette.length, 14);
	buf.writeUInt16BE(tileCount, 16);
	buf.writeUInt16BE(visualCount, 18);
	buf.writeUInt32BE(bankBytes >>> 0, 20);
	buf.writeUInt32BE(layersOffset, 24);
	buf.writeUInt32BE(paletteOffset, 28);
	buf.writeUInt32BE(total, 32);
	buf.writeUInt32BE(catalogOffset, 36);
	buf.writeUInt32BE(namesOffset, 40);
	buf.writeUInt32BE(namesBlob.length, 44);
	buf.writeUInt32BE(animationOffset, MAP_BUNDLE_ANIM_OFFSET);
	buf.writeUInt32BE(animation?.length ?? 0, MAP_BUNDLE_ANIM_BYTES);
	if (version === MAP_BUNDLE_VERSION_V3) {
		buf.writeUInt32BE(gameplayOffset, MAP_BUNDLE_GAMEPLAY_OFFSET);
		buf.writeUInt32BE(gameplayChunk?.length ?? 0, MAP_BUNDLE_GAMEPLAY_BYTES);
	}
	cellsOffset = cellsStart;
	for (let i = 0; i < layers.length; ++i) {
		const layer = layers[i];
		const at = layersOffset + i * MAP_LAYER_DESC_SIZE;
		buf.writeUInt16BE(layer.id ?? i, at + 0);
		buf.writeUInt16BE(layer.mode ?? 0, at + 2);
		buf.writeUInt16BE(layer.width, at + 4);
		buf.writeUInt16BE(layer.height, at + 6);
		buf.writeInt16BE(layer.originX ?? 0, at + 8);
		buf.writeInt16BE(layer.originY ?? 0, at + 10);
		buf.writeUInt16BE(layer.wrapX ?? 0, at + 12);
		buf.writeUInt16BE(layer.wrapY ?? 0, at + 14);
		buf.writeUInt16BE(layer.emptyTile ?? 0xffff, at + 16);
		buf.writeUInt16BE(0, at + 18);
		buf.writeUInt32BE(cellsOffset, at + 20);
		buf.writeUInt32BE(layer.cells.length * 2, at + 24);
		buf.writeUInt32BE(nameOffsets[i], at + 28);
		for (let k = 0; k < layer.cells.length; ++k) buf.writeUInt16BE(layer.cells[k] & 0xffff, cellsOffset + k * 2);
		cellsOffset += layer.cells.length * 2;
	}
	for (let i = 0; i < palette.length; ++i) buf.writeUInt16BE(toWord(palette[i]), paletteOffset + i * 2);
	for (let i = 0; i < visualCount; ++i) buf.writeUInt16BE((catalog?.[i] ?? i) & 0xffff, catalogOffset + i * 2);
	namesBlob.copy(buf, namesOffset);
	if (animation != null) animation.copy(buf, animationOffset);
	if (gameplayChunk != null) gameplayChunk.copy(buf, gameplayOffset);
	return buf;
}
