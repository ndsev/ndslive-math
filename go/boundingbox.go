// SPDX-License-Identifier: BSD-3-Clause

package ndslivemath

import "math"

// NdsBoundingBox is an axis-aligned bounding box in NDS coordinates.
//
// NDS coordinates use integers for fast comparisons:
//   - X (longitude): 32-bit signed integer
//   - Y (latitude):  31-bit signed integer
//
// MinX/MinY are the SW corner; MaxX/MaxY are the NE corner.
type NdsBoundingBox struct {
	MinX int32 // SW corner longitude (NDS coords)
	MinY int32 // SW corner latitude (NDS coords)
	MaxX int32 // NE corner longitude (NDS coords)
	MaxY int32 // NE corner latitude (NDS coords)
}

// Intersects reports whether this bounding box overlaps (shares any area with)
// other.
func (b NdsBoundingBox) Intersects(other NdsBoundingBox) bool {
	return !(b.MaxX < other.MinX ||
		b.MinX > other.MaxX ||
		b.MaxY < other.MinY ||
		b.MinY > other.MaxY)
}

// Contains reports whether other is completely inside this bounding box.
func (b NdsBoundingBox) Contains(other NdsBoundingBox) bool {
	return b.MinX <= other.MinX &&
		b.MaxX >= other.MaxX &&
		b.MinY <= other.MinY &&
		b.MaxY >= other.MaxY
}

// NdsBoundingBoxFromTile creates a bounding box covering the given tile's area.
//
// The NE corner is the tile's exclusive corner (SW + size). For the easternmost
// tile column that is +2^31, one past int32. It is clamped to the largest int32
// so that the box stays ordered and Contains and Intersects keep working at the
// antimeridian.
func NdsBoundingBoxFromTile(tile PackedTileId) NdsBoundingBox {
	swX, swY := tile.SouthWestCorner()
	neX, neY := tile.NorthEastCorner()
	if neX > math.MaxInt32 {
		neX = math.MaxInt32
	}
	return NdsBoundingBox{
		MinX: int32(swX),
		MinY: int32(swY),
		MaxX: int32(neX),
		MaxY: int32(neY),
	}
}

// NdsBoundingBoxFromWgs84Corners creates a bounding box from WGS84 corner
// coordinates (sw = min lon/lat, ne = max lon/lat), converting each corner to
// NDS coordinates.
func NdsBoundingBoxFromWgs84Corners(sw, ne Wgs84) NdsBoundingBox {
	minX, minY := sw.ToNdsCoordinates()
	maxX, maxY := ne.ToNdsCoordinates()
	return NdsBoundingBox{MinX: minX, MinY: minY, MaxX: maxX, MaxY: maxY}
}
