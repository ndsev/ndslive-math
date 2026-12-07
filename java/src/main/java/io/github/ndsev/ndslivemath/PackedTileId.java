// SPDX-License-Identifier: BSD-3-Clause
package io.github.ndsev.ndslivemath;

/**
 * Represents a tile in the hierarchical NDS.Live tiling system.
 *
 * <p>
 * Per the NDS.Live standard, tile IDs are signed 32-bit integers. For levels
 * 0-14, values are positive. For level 15, values are negative
 * ({@code -2147483648} to {@code -1}) because the level bit (bit 31) is the
 * sign bit in signed int32 representation.
 * </p>
 *
 * <p>
 * Internally values are stored as unsigned 32-bit integers (in a {@code long}
 * masked to {@code 0xFFFFFFFF}) to enable clean bit operations. Conversion
 * between signed and unsigned happens only at the API boundary: the constructor
 * accepts both representations and {@link #value()} returns the signed int32
 * per the standard.
 * </p>
 *
 * <p>
 * Faithful port of {@code python/src/ndslive/math/tileid.py}.
 * </p>
 */
public final class PackedTileId {

	private static final long TWO_POW_32 = 1L << 32;
	private static final long TWO_POW_31 = 1L << 31;

	/** Internal unsigned 32-bit storage, held in a long masked to 0xFFFFFFFF. */
	private final long value;

	/** Construct from tile id value 0 (invalid; provided for symmetry only). */
	// No default constructor: a value of 0 is always invalid, so we omit it.

	/**
	 * Construct a PackedTileId from a tile ID value.
	 *
	 * <p>
	 * Accepts both signed and unsigned 32-bit integer representations. Level 15
	 * tiles have negative signed values ({@code -2147483648} to {@code -1}); levels
	 * 0-14 have positive values.
	 * </p>
	 *
	 * @param value
	 *            tile ID as signed int32 (negative for level 15) or unsigned
	 * @throws IllegalArgumentException
	 *             if the tile ID is invalid
	 */
	public PackedTileId(long value) {
		long v;
		if (value < 0) {
			// Convert signed int32 to unsigned (e.g. -2147483648 -> 2147483648).
			v = value + TWO_POW_32;
		} else if (value >= TWO_POW_32) {
			// Mask values outside 32-bit range to 32 bits.
			v = value & 0xFFFFFFFFL;
		} else {
			v = value;
		}
		this.value = v;
		validate();
	}

	/**
	 * Get the tile ID value as signed int32 per the NDS.Live standard. Level 15
	 * tiles return negative values; levels 0-14 return positive values.
	 *
	 * @return the signed int32 tile id value
	 */
	public int value() {
		if (this.value >= TWO_POW_31) {
			return (int) (this.value - TWO_POW_32);
		}
		return (int) this.value;
	}

	/**
	 * Create a PackedTileId from the signed NDS.Live public value.
	 *
	 * @param value
	 *            signed int32 tile id value
	 * @return the PackedTileId represented by {@code value}
	 */
	public static PackedTileId fromValue(int value) {
		return new PackedTileId(value);
	}

	/**
	 * Create a PackedTileId directly from a tile morton number and level, without
	 * any coordinate conversion.
	 *
	 * @param mortonNumber
	 *            the tile's morton number ({@code 0} to {@code 2^(2*level+1) - 1})
	 * @param level
	 *            tile level (0-15)
	 * @return the PackedTileId with the given morton number at the given level
	 * @throws IllegalArgumentException
	 *             if level or mortonNumber are out of range
	 */
	public static PackedTileId fromTileIndex(long mortonNumber, int level) {
		if (level < 0 || level > 15) {
			throw new IllegalArgumentException("Invalid level " + level + " (must be 0-15)");
		}
		long maxMorton = (1L << (2 * level + 1)) - 1;
		if (mortonNumber < 0 || mortonNumber > maxMorton) {
			throw new IllegalArgumentException("Invalid morton number " + mortonNumber + " for level " + level
					+ " (allowed: 0-" + maxMorton + ")");
		}
		long value = mortonNumber + (1L << (16 + level));
		return new PackedTileId(value);
	}

	/**
	 * Create a PackedTileId from tile-grid coordinates at the given level. X is in
	 * {@code [0, 2^(level+1)-1]}, Y is in {@code [0, 2^level-1]}. Coordinates use
	 * the NDS Morton tile-grid order and are inverse to {@link #x()} and
	 * {@link #y()}.
	 *
	 * @param x
	 *            tile-grid X coordinate
	 * @param y
	 *            tile-grid Y coordinate
	 * @param level
	 *            tile level (0-15)
	 * @return the PackedTileId for the given grid coordinate
	 */
	public static PackedTileId fromTileXY(long x, long y, int level) {
		if (level < 0 || level > 15) {
			throw new IllegalArgumentException("Invalid level " + level + " (must be 0-15)");
		}
		long maxX = (1L << (level + 1)) - 1;
		long maxY = (1L << level) - 1;
		if (x < 0 || x > maxX || y < 0 || y > maxY) {
			throw new IllegalArgumentException("Invalid tile coordinates (" + x + ", " + y + ") for level " + level
					+ " (allowed x: 0-" + maxX + ", y: 0-" + maxY + ")");
		}
		return fromTileIndex(interleaveCoords(x, y, level), level);
	}

	/**
	 * Create the tile at {@code level} that contains the given NDS coordinate.
	 */
	public static PackedTileId fromNdsCoordinates(long x, long y, int level) {
		return fromMortonAndLevel(MortonCode.fromNdsCoordinates(x, y), level);
	}

	/**
	 * Create the tile at {@code level} that contains the given WGS84 coordinate. An
	 * infinite latitude is clamped to the nearest pole.
	 *
	 * @throws IllegalArgumentException
	 *             if {@code level} is not in 0-15, a coordinate is NaN, or the
	 *             longitude is infinite
	 */
	public static PackedTileId fromWgs84(double longitude, double latitude, int level) {
		// Normalization turns an infinite longitude into NaN, and NaN has no tile.
		if (Double.isNaN(longitude) || Double.isNaN(latitude) || Double.isInfinite(longitude)) {
			throw new IllegalArgumentException("Invalid coordinates (" + longitude + ", " + latitude
					+ "): longitude must be finite and latitude must not be NaN");
		}
		long[] xy = new Wgs84(longitude, latitude).toNdsCoordinates();
		return fromNdsCoordinates(xy[0], xy[1], level);
	}

	/**
	 * Create a PackedTileId for the tile at {@code level} that contains the
	 * full-precision NDS coordinates encoded in {@code mortonCode}.
	 *
	 * @param mortonCode
	 *            a MortonCode representing full-precision NDS coordinates
	 * @param level
	 *            tile level (0-15)
	 * @return the PackedTileId of the tile containing the encoded point
	 * @throws IllegalArgumentException
	 *             if level is out of range
	 */
	public static PackedTileId fromMortonAndLevel(MortonCode mortonCode, int level) {
		if (level < 0 || level > 15) {
			throw new IllegalArgumentException("Invalid level " + level + " (must be 0-15)");
		}

		long[] coords = mortonCode.toNdsCoordinates();
		long xCoord = coords[0];
		long yCoord = coords[1];

		if (xCoord < 0) {
			xCoord += TWO_POW_32;
		}
		if (yCoord < 0) {
			yCoord += TWO_POW_31;
		}

		int nLevel = 31 - level;
		long nX = xCoord >>> nLevel;
		long nY = yCoord >>> nLevel;

		MortonCode temp = MortonCode.fromNdsCoordinates(nX, nY);
		long value = temp.value() + (1L << (16 + level));
		return new PackedTileId(value);
	}

	/**
	 * @return the level of the tile (0-15)
	 */
	public int level() {
		int level = 0;
		long tileId = this.value >>> 16;
		while (tileId > 1) {
			tileId >>>= 1;
			level += 1;
		}
		return level;
	}

	/**
	 * @return the size of the tile in NDS coordinate units
	 */
	public long size() {
		return 1L << (31 - level());
	}

	/**
	 * Get tile dimensions in meters at the tile's center latitude.
	 *
	 * @return a {@code double[]} of {@code {width_meters, height_meters}}
	 */
	public double[] dimensionsInMeters() {
		long[] center = center();
		Wgs84 centerWgs = Wgs84.fromNdsCoordinates(center[0], center[1]);
		long tileSize = size();
		return Wgs84.ndsDistanceToMeters(tileSize, tileSize, centerWgs.y);
	}

	/**
	 * @return the center of the tile in NDS coordinates as {@code {x, y}}
	 */
	public long[] center() {
		long[] sw = southWestCorner();
		long halfSize = size() / 2;
		return new long[]{sw[0] + halfSize, sw[1] + halfSize};
	}

	/**
	 * Convert NDS integer coordinates to lon/lat degrees without normalizing edge
	 * maxima such as {@code +180} longitude or {@code +90} latitude.
	 *
	 * @return a {@code double[]} of {@code {longitude, latitude}}
	 */
	public static double[] wgs84FromNdsCoordinates(long x, long y) {
		return new double[]{x * 360.0 / TWO_POW_32, y * 180.0 / TWO_POW_31};
	}

	/**
	 * @return the center of the tile in lon/lat degrees as {@code {longitude,
	 *         latitude}}
	 */
	public double[] centerWgs84() {
		long[] center = center();
		return wgs84FromNdsCoordinates(center[0], center[1]);
	}

	/**
	 * @return the south-west tile corner in lon/lat degrees as {@code {longitude,
	 *         latitude}}
	 */
	public double[] southWestWgs84() {
		long[] sw = southWestCorner();
		return wgs84FromNdsCoordinates(sw[0], sw[1]);
	}

	/**
	 * @return the exclusive north-east tile corner in lon/lat degrees as
	 *         {@code {longitude, latitude}}
	 */
	public double[] northEastWgs84() {
		long[] ne = northEastCorner();
		return wgs84FromNdsCoordinates(ne[0], ne[1]);
	}

	/**
	 * @return the tile width/height in lon/lat degrees as {@code {width, height}}
	 */
	public double[] wgs84Size() {
		long tileSize = size();
		return new double[]{tileSize * 360.0 / TWO_POW_32, tileSize * 180.0 / TWO_POW_31};
	}

	/**
	 * @return the south-west corner of the tile in NDS coordinates as {@code {x,
	 *         y}}
	 */
	public long[] southWestCorner() {
		long mortonNumber = mortonNumber();
		int tileLevel = level();
		long shifted = mortonNumber << (63 - (2 * tileLevel + 1));
		long[] corner = new MortonCode(shifted).toNdsCoordinates();
		// Level 0 has no latitude bit, so zero-filling the Morton suffix would
		// anchor its only row at the equator instead of the south pole.
		if (tileLevel == 0) {
			corner[1] = -(1L << 30);
		}
		return corner;
	}

	/**
	 * Returns the north-east corner of the tile in NDS coordinates. This corner is
	 * <em>exclusive</em> (the first point outside the tile).
	 *
	 * @return the north-east corner as {@code {x, y}}
	 */
	public long[] northEastCorner() {
		long[] sw = southWestCorner();
		long size = size();
		return new long[]{sw[0] + size, sw[1] + size};
	}

	/**
	 * @return the Morton number of the tile (the value minus the level offset)
	 */
	public long mortonNumber() {
		int tileLevel = level();
		return this.value - (1L << (16 + tileLevel));
	}

	/**
	 * @return the tile-grid X coordinate at this tile's level
	 */
	public long x() {
		return deinterleaveMorton(mortonNumber(), level())[0];
	}

	/**
	 * @return the tile-grid Y coordinate at this tile's level
	 */
	public long y() {
		return deinterleaveMorton(mortonNumber(), level())[1];
	}

	private void validate() {
		long minPackedTileId = 1L << 16;
		if (this.value < minPackedTileId) {
			throw new IllegalArgumentException("Invalid PackedTileId(" + value() + "): value must be >= "
					+ minPackedTileId + " or negative for level 15");
		}

		int tileLevel = level();
		long morton = mortonNumber();
		long maxMorton = (1L << (2 * tileLevel + 1)) - 1;

		if (morton < 0 || morton > maxMorton) {
			throw new IllegalArgumentException("Invalid PackedTileId(" + value() + "): morton number " + morton
					+ " exceeds valid range for level " + tileLevel + " (allowed: 0-" + maxMorton + ")");
		}
	}

	private static long[] deinterleaveMorton(long morton, int level) {
		long x = 0;
		long y = 0;
		for (int i = 0; i < level; i++) {
			if ((morton & (1L << (2 * i))) != 0) {
				x |= (1L << i);
			}
			if ((morton & (1L << (2 * i + 1))) != 0) {
				y |= (1L << i);
			}
		}
		if ((morton & (1L << (2 * level))) != 0) {
			x |= (1L << level);
		}
		return new long[]{x, y};
	}

	private static long interleaveCoords(long x, long y, int level) {
		long morton = 0;
		for (int i = 0; i < level; i++) {
			if ((x & (1L << i)) != 0) {
				morton |= (1L << (2 * i));
			}
			if ((y & (1L << i)) != 0) {
				morton |= (1L << (2 * i + 1));
			}
		}
		if ((x & (1L << level)) != 0) {
			morton |= (1L << (2 * level));
		}
		return morton;
	}

	private static long wrappedOffset(long coordinate, long offset, long modulo) {
		long shifted = (coordinate + offset) % modulo;
		return shifted < 0 ? shifted + modulo : shifted;
	}

	/**
	 * Return the same-level tile at a relative grid offset, wrapping at the
	 * respective limits.
	 */
	public PackedTileId neighbour(long offsetX, long offsetY) {
		int level = level();
		long[] xy = deinterleaveMorton(mortonNumber(), level);
		long x = wrappedOffset(xy[0], offsetX, 1L << (level + 1));
		long y = wrappedOffset(xy[1], offsetY, 1L << level);
		return fromTileIndex(interleaveCoords(x, y, level), level);
	}

	/**
	 * @return the tile to the west at the same level, wrapping at the antimeridian
	 */
	public PackedTileId westNeighbour() {
		return neighbour(-1, 0);
	}

	/**
	 * @return the tile to the east at the same level, wrapping at the antimeridian
	 */
	public PackedTileId eastNeighbour() {
		return neighbour(1, 0);
	}

	/**
	 * @return the tile to the south at the same level, wrapping at the south pole
	 */
	public PackedTileId southNeighbour() {
		return neighbour(0, -1);
	}

	/**
	 * @return the tile to the north at the same level, wrapping at the north pole
	 */
	public PackedTileId northNeighbour() {
		return neighbour(0, 1);
	}

	@Override
	public boolean equals(Object obj) {
		if (this == obj) {
			return true;
		}
		if (!(obj instanceof PackedTileId)) {
			return false;
		}
		return this.value == ((PackedTileId) obj).value;
	}

	@Override
	public int hashCode() {
		return Long.hashCode(this.value);
	}

	@Override
	public String toString() {
		return "PackedTileId(value=" + value() + ")";
	}
}
