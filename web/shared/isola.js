// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

// Unity TextureSliceData for isolaSacra_ortho and isolaSacra_ortho_ptr:
// 8x8 tiles, 1732 m square, southwest corner (-443.5, -252).
// MapIsolaSacra keeps columns 1..4 and rows 3..0, including the black SE cell.
const tileSpan = 1732 / 8;
export const ISOLA_BOUNDS = Object.freeze({
  minX: -443.5 + tileSpan,
  maxZ: -252 + 4 * tileSpan,
  span: 4 * tileSpan,
  pixels: 4 * 512,
});

const { minX, maxZ, span, pixels } = ISOLA_BOUNDS;
export const ISOLA_MAP_PROJECTION = Object.freeze({
  mapWidth: pixels,
  mapHeight: pixels,
  kPx: pixels / span,
  offsetPxX: -minX * pixels / span,
  offsetPxY: maxZ * pixels / span,
  scale: 1 / span,
  scaleU: 1 / span,
  scaleV: -1 / span,
  offsetU: -minX / span,
  offsetV: maxZ / span,
});

export function worldToMapUV(x, z, proj = ISOLA_MAP_PROJECTION) {
  const fx = Number(x) || 0;
  const fz = Number(z) || 0;
  const s = Number(proj?.scale ?? proj?.scaleU ?? ISOLA_MAP_PROJECTION.scaleU);
  const ou = Number(proj?.offsetU ?? ISOLA_MAP_PROJECTION.offsetU);
  const ov = Number(proj?.offsetV ?? ISOLA_MAP_PROJECTION.offsetV);
  return { u: s * fx + ou, v: -s * fz + ov };
}

export function mapUVToWorld(u, v, proj = ISOLA_MAP_PROJECTION) {
  const s = Number(proj?.scale ?? proj?.scaleU ?? ISOLA_MAP_PROJECTION.scaleU) || ISOLA_MAP_PROJECTION.scaleU;
  const ou = Number(proj?.offsetU ?? ISOLA_MAP_PROJECTION.offsetU);
  const ov = Number(proj?.offsetV ?? ISOLA_MAP_PROJECTION.offsetV);
  return { x: (Number(u) - ou) / s, z: (ov - Number(v)) / s };
}
