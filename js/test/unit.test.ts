// SPDX-License-Identifier: BSD-3-Clause

import { describe, it, expect } from 'vitest';
import {
  Wgs84,
  MortonCode,
  PackedTileId,
  NdsBoundingBox,
  boundingBoxFromTileIds,
  getTileIdsForBoundingBox,
} from '../src/index.js';

describe('Wgs84 constants', () => {
  it('matches the reference constants', () => {
    expect(Wgs84.EARTH_RADIUS_IN_METERS).toBe(6371000.8);
    expect(Wgs84.LON_NDS_DELTA).toBe(360 / (2 ** 32 - 1));
    expect(Wgs84.LAT_NDS_DELTA).toBe(180 / (2 ** 31 - 1));
  });
});

describe('Wgs84 normalization', () => {
  it('defaults to origin', () => {
    const p = new Wgs84();
    expect(p.x).toBe(0);
    expect(p.y).toBe(0);
    expect(p.z).toBe(0);
  });

  it('wraps longitude > 180', () => {
    const p = new Wgs84(360.5, 0);
    expect(p.x).toBeCloseTo(0.5, 9);
  });

  it('wraps longitude < -180', () => {
    const p = new Wgs84(-360.5, 0);
    expect(p.x).toBeCloseTo(-0.5, 9);
  });

  it('wraps a longitude that lands at/above 180 after fmod', () => {
    // 181 stays 181 after fmod(181,360); the snap does not apply, so the
    // >= 180 branch wraps it to -179.
    const p = new Wgs84(181, 0);
    expect(p.x).toBeCloseTo(-179, 9);
  });

  it('wraps a longitude just below -180 after fmod', () => {
    // -181 stays -181 after fmod; the < -180 branch wraps it to 179.
    const p = new Wgs84(-181, 0);
    expect(p.x).toBeCloseTo(179, 9);
  });

  it('clamps latitude to the max representable value', () => {
    const p = new Wgs84(0, 90);
    expect(p.y).toBe(90 - Wgs84.LAT_NDS_DELTA);
  });

  it('clamps a latitude well above the max', () => {
    // 95 is far outside the snap window, so the explicit > clamp fires.
    const p = new Wgs84(0, 95);
    expect(p.y).toBe(90 - Wgs84.LAT_NDS_DELTA);
  });

  it('clamps latitude to -90', () => {
    const p = new Wgs84(0, -100);
    expect(p.y).toBe(-90);
  });

  it('snaps longitude near the max representable value', () => {
    const target = 180 - Wgs84.LON_NDS_DELTA;
    const p = new Wgs84(target + Wgs84.LON_NDS_DELTA * 0.4, 0);
    expect(p.x).toBe(target);
  });

  it('re-normalizes after direct mutation', () => {
    const p = new Wgs84(0, 0);
    p.x = 370;
    p.normalize();
    expect(p.x).toBeCloseTo(10, 9);
  });

  it('preserves altitude', () => {
    const p = new Wgs84(10, 20, 123.5);
    expect(p.z).toBe(123.5);
  });
});

describe('Wgs84 arithmetic and equality', () => {
  it('adds and subtracts component-wise', () => {
    const a = new Wgs84(10, 20);
    const b = new Wgs84(5, 5);
    expect(a.add(b).x).toBeCloseTo(15, 9);
    expect(a.add(b).y).toBeCloseTo(25, 9);
    expect(a.sub(b).x).toBeCloseTo(5, 9);
    expect(a.sub(b).y).toBeCloseTo(15, 9);
  });

  it('multiplies and divides component-wise', () => {
    const a = new Wgs84(10, 20);
    const b = new Wgs84(2, 4);
    expect(a.mul(b).x).toBeCloseTo(20, 9);
    expect(a.mul(b).y).toBeCloseTo(80, 9);
    expect(a.div(b).x).toBeCloseTo(5, 9);
    expect(a.div(b).y).toBeCloseTo(5, 9);
  });

  it('compares with a tolerance', () => {
    expect(new Wgs84(10, 20).equals(new Wgs84(10, 20))).toBe(true);
    expect(new Wgs84(10, 20).equals(new Wgs84(10.0001, 20))).toBe(false);
  });

  it('has a readable string form', () => {
    expect(new Wgs84(1, 2).toString()).toBe('Wgs84(lon=1, lat=2)');
  });
});

describe('Wgs84.toDegreeMinutesSeconds', () => {
  it('formats north/east', () => {
    const [lat, lon] = new Wgs84(13.404954, 52.520008).toDegreeMinutesSeconds();
    expect(lat).toMatch(/N$/);
    expect(lon).toMatch(/E$/);
    expect(lat.startsWith('52°')).toBe(true);
    expect(lon.startsWith('13°')).toBe(true);
  });

  it('formats south/west', () => {
    const [lat, lon] = new Wgs84(-43.1729, -22.9068).toDegreeMinutesSeconds();
    expect(lat).toMatch(/S$/);
    expect(lon).toMatch(/W$/);
  });
});

describe('Wgs84.degreesToMeters', () => {
  it('shrinks longitude toward the poles', () => {
    const [wEq] = Wgs84.degreesToMeters(1, 0, 0);
    const [wHigh] = Wgs84.degreesToMeters(1, 0, 60);
    expect(wEq).toBeCloseTo(111320, 6);
    expect(wHigh).toBeCloseTo(111320 * Math.cos((60 * Math.PI) / 180), 6);
  });

  it('keeps latitude distance constant', () => {
    const [, hEq] = Wgs84.degreesToMeters(0, 1, 0);
    const [, hHigh] = Wgs84.degreesToMeters(0, 1, 60);
    expect(hEq).toBe(hHigh);
  });
});

describe('Wgs84 floor (not truncation) for NDS conversion', () => {
  it('uses floor for negative coordinates', () => {
    // -1e-06 deg => floor of a small negative number => -12, not 0
    const [x, y] = new Wgs84(-1e-6, -1e-6).toNdsCoordinates();
    expect(x).toBe(-12);
    expect(y).toBe(-12);
  });
});

describe('MortonCode', () => {
  it('masks off the high bit / 64-bit range', () => {
    const huge = (1n << 70n) + 5n;
    const m = new MortonCode(huge);
    expect(m.value()).toBe(huge & ((1n << 64n) - 1n));
  });

  it('accepts a number in the constructor', () => {
    expect(new MortonCode(42).value()).toBe(42n);
  });

  it('defaults to 0', () => {
    expect(new MortonCode().value()).toBe(0n);
  });

  it('has a readable string form', () => {
    expect(new MortonCode(7n).toString()).toBe('MortonCode(value=7)');
  });

  it('masks bit 63 in the encoder', () => {
    // The encoder always clears bit 63, so the result never has it set.
    const m = MortonCode.fromNdsCoordinates(-2147483648, -1073741824);
    expect((m.value() >> 63n) & 1n).toBe(0n);
  });

  it('wraps out-of-range coordinates before encoding', () => {
    // x below -2^31 and y below -2^30 must wrap into range and match the
    // equivalent in-range coordinates.
    const x = -2147483648 - 5; // < -2^31
    const y = -1073741824 - 7; // < -2^30
    const wrapped = MortonCode.fromNdsCoordinates(x, y);
    const inRange = MortonCode.fromNdsCoordinates(x + 2 ** 32, y + 2 ** 31);
    expect(wrapped.value()).toBe(inRange.value());
  });

  it('wraps coordinates above the upper bound before encoding', () => {
    const x = 2147483648 + 3; // >= 2^31
    const y = 1073741824 + 9; // >= 2^30
    const wrapped = MortonCode.fromNdsCoordinates(x, y);
    const inRange = MortonCode.fromNdsCoordinates(x - 2 ** 32, y - 2 ** 31);
    expect(wrapped.value()).toBe(inRange.value());
  });
});

describe('PackedTileId construction & validation', () => {
  it('accepts both signed and unsigned level-15 representations', () => {
    const signed = new PackedTileId(-2147483648);
    const unsigned = new PackedTileId(2147483648);
    expect(signed.value).toBe(-2147483648);
    expect(unsigned.value).toBe(-2147483648);
    expect(signed.level()).toBe(15);
    expect(signed.mortonNumber()).toBe(0);
  });

  it('max level-15 tile has value -1', () => {
    const tile = PackedTileId.fromTileIndex(2 ** 31 - 1, 15);
    expect(tile.value).toBe(-1);
  });

  it('constructs from signed values, tile grid, NDS coordinates, and WGS84', () => {
    const tile = PackedTileId.fromTileXY(3, 1, 1);
    expect(tile.value).toBe(131079);
    expect(tile.x()).toBe(3);
    expect(tile.y()).toBe(1);
    expect(PackedTileId.fromValue(tile.value).value).toBe(tile.value);
    expect(tile.centerWgs84()).toEqual([-45, -45]);
    expect(tile.southWestWgs84()).toEqual([-90, -90]);
    expect(tile.northEastWgs84()).toEqual([0, 0]);
    expect(tile.wgs84Size()).toEqual([90, 90]);
    expect(PackedTileId.wgs84FromNdsCoordinates(2 ** 31, 2 ** 30)).toEqual([180, 90]);

    const fromNds = PackedTileId.fromNdsCoordinates(-65537, -65537, 15);
    const fromWgs = PackedTileId.fromWgs84(-0.005493205972015858, -0.005493205972015858, 15);
    expect(fromNds.value).toBe(-4);
    expect(fromWgs.value).toBe(-4);
  });

  it('masks values outside 32 bits', () => {
    const tile = new PackedTileId(2 ** 32 + 65536);
    expect(tile.value).toBe(65536);
  });

  it('rejects values below the minimum', () => {
    expect(() => new PackedTileId(0)).toThrow();
    expect(() => new PackedTileId(65535)).toThrow();
  });

  it('rejects a value whose morton exceeds the level range', () => {
    // Level 0 allows morton 0..1; value 65538 => morton 2 (out of range).
    expect(() => new PackedTileId(65538)).toThrow(/morton number/);
  });

  it('rejects out-of-range level in fromTileIndex', () => {
    expect(() => PackedTileId.fromTileIndex(0, -1)).toThrow(RangeError);
    expect(() => PackedTileId.fromTileIndex(0, 16)).toThrow(RangeError);
  });

  it('rejects invalid inputs in added factories', () => {
    expect(() => PackedTileId.fromValue(0)).toThrow();
    expect(() => PackedTileId.fromTileXY(0, 0, -1)).toThrow(RangeError);
    expect(() => PackedTileId.fromTileXY(4, 0, 1)).toThrow(RangeError);
    expect(() => PackedTileId.fromTileXY(0, 2, 1)).toThrow(RangeError);
    expect(() => PackedTileId.fromNdsCoordinates(0, 0, 16)).toThrow(RangeError);
    expect(() => PackedTileId.fromWgs84(0, 0, 16)).toThrow(RangeError);
  });

  it('rejects out-of-range morton in fromTileIndex', () => {
    expect(() => PackedTileId.fromTileIndex(-1, 1)).toThrow(RangeError);
    // level 1 allows morton 0..7
    expect(() => PackedTileId.fromTileIndex(8, 1)).toThrow(RangeError);
  });

  it('rejects out-of-range level in fromMortonAndLevel', () => {
    const m = MortonCode.fromNdsCoordinates(0, 0);
    expect(() => PackedTileId.fromMortonAndLevel(m, 16)).toThrow(RangeError);
  });

  it('equals compares internal value', () => {
    const a = PackedTileId.fromTileIndex(4, 2);
    const b = new PackedTileId(262148);
    expect(a.equals(b)).toBe(true);
    expect(a.equals(PackedTileId.fromTileIndex(5, 2))).toBe(false);
  });

  it('has a readable string form', () => {
    expect(PackedTileId.fromTileIndex(0, 0).toString()).toBe('PackedTileId(value=65536)');
  });

  it('dimensionsInMeters returns positive width/height', () => {
    const tile = PackedTileId.fromTileIndex(0, 13);
    const [w, h] = tile.dimensionsInMeters();
    expect(w).toBeGreaterThan(0);
    expect(h).toBeGreaterThan(0);
  });
});

describe('neighbour wrapping', () => {
  it('east of the easternmost wraps to westernmost (level 0)', () => {
    const east = PackedTileId.fromTileIndex(1, 0); // morton 1 at level 0
    expect(east.eastNeighbour().mortonNumber()).toBe(0);
    expect(east.westNeighbour().mortonNumber()).toBe(0);
  });

  it('north/south are identical at level 0 (single row)', () => {
    const t = PackedTileId.fromTileIndex(0, 0);
    expect(t.northNeighbour().value).toBe(t.southNeighbour().value);
  });

  it('relative offsets support multi-step wrapping', () => {
    const tile = PackedTileId.fromTileXY(0, 0, 1);
    expect(tile.neighbour(1, 0).value).toBe(tile.eastNeighbour().value);
    expect(tile.neighbour(0, 1).value).toBe(tile.northNeighbour().value);
    expect(tile.neighbour(-1, -1).value).toBe(PackedTileId.fromTileXY(3, 1, 1).value);
    expect(tile.neighbour(4, 2).value).toBe(tile.value);
  });
});

describe('boundingBoxFromTileIds', () => {
  it('throws on an empty list', () => {
    expect(() => boundingBoxFromTileIds([])).toThrow();
  });

  it('accepts PackedTileId objects', () => {
    const tile = PackedTileId.fromTileIndex(0, 1);
    const bbox = boundingBoxFromTileIds([tile]);
    expect(bbox).toEqual([0, 0, 1073741823, 1073741823]);
  });

  it('unions multiple tiles', () => {
    const t0 = PackedTileId.fromTileIndex(0, 1);
    const t3 = PackedTileId.fromTileIndex(3, 1);
    const bbox = boundingBoxFromTileIds([t0, t3]);
    // t0 covers [0,0]..[2^30,2^30); t3 covers SE quadrant below.
    expect(bbox[0]).toBe(0);
    expect(bbox[2]).toBe(2147483647);
  });
});

describe('NdsBoundingBox.fromTile', () => {
  it('builds from an integer tile id', () => {
    const bbox = NdsBoundingBox.fromTile(131072);
    expect(bbox.minX).toBe(0);
    expect(bbox.minY).toBe(0);
    expect(bbox.maxX).toBe(1073741824);
    expect(bbox.maxY).toBe(1073741824);
  });

  it('builds from a PackedTileId object', () => {
    const tile = PackedTileId.fromTileIndex(0, 1);
    const bbox = NdsBoundingBox.fromTile(tile);
    expect(bbox.maxX).toBe(1073741824);
  });
});

describe('distance/bearing edge cases', () => {
  it('distance to self is zero', () => {
    const p = new Wgs84(10, 20);
    expect(p.distanceTo(p)).toBeCloseTo(0, 6);
  });

  it('antipodes are half the circumference apart', () => {
    // Rounding used to push the haversine term above 1 for about one latitude
    // in 25, which gave NaN.
    const halfCircumference = Math.PI * Wgs84.EARTH_RADIUS_IN_METERS;
    for (let i = 0; i < 1800; i++) {
      const lat = (i - 900) / 10 + 0.05;
      const distance = new Wgs84(10, lat).distanceTo(new Wgs84(-170, -lat));
      expect(Math.abs(distance - halfCircumference)).toBeLessThanOrEqual(1);
    }
  });
});

/** Reference wrap into a signed range of the given width. */
function wrapSigned(value: bigint, bits: bigint): bigint {
  const modulus = 1n << bits;
  const half = modulus >> 1n;
  return ((((value + half) % modulus) + modulus) % modulus) - half;
}

describe('MortonCode wrapping of out-of-range coordinates', () => {
  const x = 123456789n;
  const y = -98765432n;
  const expected = MortonCode.fromNdsCoordinates(x, y).value();

  it('is periodic in x and y', () => {
    for (const k of [1n, -1n, 5n, -7n, 10n ** 30n, -(10n ** 30n)]) {
      const shifted = MortonCode.fromNdsCoordinates(x + k * (1n << 32n), y - k * (1n << 31n));
      expect(shifted.value()).toBe(expected);
    }
  });

  it('handles values far beyond what a subtraction loop could reduce', () => {
    const huge = BigInt(1.7e40);
    const reference = MortonCode.fromNdsCoordinates(wrapSigned(huge, 32n), wrapSigned(-huge, 31n));
    expect(MortonCode.fromNdsCoordinates(1.7e40, -1.7e40).value()).toBe(reference.value());
  });

  it('wraps the first value past each range to the opposite end', () => {
    expect(MortonCode.fromNdsCoordinates(2 ** 31, 2 ** 30).value()).toBe(
      MortonCode.fromNdsCoordinates(-(2 ** 31), -(2 ** 30)).value(),
    );
  });
});

describe('Wgs84 normalization of very large longitudes', () => {
  it('keeps longitude within range', () => {
    for (const lon of [7.1e18, -7.1e18, 1.7e40, -1.7e40, 1e300]) {
      const p = new Wgs84(lon, 0);
      expect(p.x).toBeGreaterThanOrEqual(-180);
      expect(p.x).toBeLessThanOrEqual(180);
    }
  });

  it('resolves a tile', () => {
    expect(PackedTileId.fromWgs84(1.7e40, 48.1, 13).level()).toBe(13);
  });
});

describe('getTileIdsForBoundingBox input validation', () => {
  it('rejects a level that is not an integer in 0-15', () => {
    for (const level of [-1, 16, 31, 32, -64, 1.5, NaN, Infinity]) {
      expect(() => getTileIdsForBoundingBox(0, 0, 100, 100, level)).toThrow(RangeError);
    }
  });

  it('rejects coordinates outside the signed 32-bit range', () => {
    for (const bad of [2 ** 31, -(2 ** 31) - 1, 1e300, Infinity, -Infinity, NaN]) {
      for (let position = 0; position < 4; position++) {
        const args: [number, number, number, number] = [0, 0, 0, 0];
        args[position] = bad;
        expect(() => getTileIdsForBoundingBox(...args, 1)).toThrow(RangeError);
      }
    }
  });

  it('accepts the limits of the coordinate range', () => {
    expect(getTileIdsForBoundingBox(-(2 ** 31), 0, -(2 ** 31), 0, 1)).toHaveLength(1);
    expect(getTileIdsForBoundingBox(2 ** 31 - 1, 0, 2 ** 31 - 1, 0, 1)).toHaveLength(1);
    expect(getTileIdsForBoundingBox(0, 0, 100, 100, 15)).toHaveLength(1);
  });
});
