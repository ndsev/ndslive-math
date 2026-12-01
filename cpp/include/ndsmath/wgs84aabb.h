// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) Navigation Data Standard e.V. - See "LICENSE" file.

#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <list>
#include <vector>
#include <functional>

#include "wgs84.h"
#include "packedtileid.h"

namespace ndsmath
{

//! Template class representing a WGS84 axis-aligned bounding box.
template <typename T> class Wgs84AABB
{
public:
    using vec2_t = typename Wgs84<T>::vec2_t;

    Wgs84AABB() = default;
    Wgs84AABB(Wgs84AABB const &other) = default;

    /// Construct an AABB from a south-west position and a size in degrees.
    /// For a valid box, clamp the height at the north pole. Invalid sizes are
    /// retained so that valid() can report them.
    Wgs84AABB(Wgs84<T> const &sw, vec2_t size) : sw_(sw), size_(size)
    {
        if (!valid())
            return;

        size_.y = std::min(size_.y, heightToNorthPole());
    }

    /// Construct an AABB from a PackedTileId.
    explicit Wgs84AABB(PackedTileId const &tileId)
        : Wgs84AABB(Wgs84<T>::fromMortonCode(tileId.southWestCorner()), angularSize(tileId))
    {
    }

    /// Construct an AABB from a center position, a soft tile-count limit and a tile level.
    /// The target area is softLimit times one tile's area at a level in [0, 15].
    /// Actual tile coverage may be larger; the pole clamp can also move the final center.
    static Wgs84AABB<T> fromCenterAndTileLimit(Wgs84<T> const &center, uint32_t softLimit,
                                               uint16_t level)
    {
        constexpr auto targetAspectRatio = .7; // height/width is this factor squared
        // ldexp is defined for every level; shifting 1u is not from 32 upwards.
        auto tileWidth = std::ldexp(180., -static_cast<int>(level));
        auto targetSize = glm::sqrt(softLimit) * tileWidth;
        auto targetSizeVec = typename Wgs84<T>::vec2_t{targetSize / targetAspectRatio,
                                                       targetSize * targetAspectRatio};
        return Wgs84AABB<T>(center - targetSizeVec * .5, targetSizeVec);
    }

    /// Check angular size only: width in [0, 360] and height in [0, 180] degrees.
    inline bool valid() const
    {
        return size_.x >= 0 && size_.y >= 0 && size_.x <= 360. && size_.y <= 180.;
    }

    /// Obtain the South-West corner of this AABB.
    inline Wgs84<T> const &sw() const { return sw_; }

    /// Obtain the North-East corner of this AABB.
    inline Wgs84<T> ne() const { return {sw_.longitude() + size_.x, northLatitude()}; }

    /// Obtain the North-West corner of this AABB.
    inline Wgs84<T> nw() const { return {sw_.longitude(), northLatitude()}; }

    /// Obtain the South-East corner of this AABB.
    inline Wgs84<T> se() const { return sw_ + vec2_t{size_.x, .0}; }

    /// Obtain all four vertices, one for each corner of the AABB.
    inline std::vector<Wgs84<T>> vertices() const { return {sw(), se(), ne(), nw()}; }

    /// Obtain the size of this bounding box.
    inline vec2_t const &size() const { return size_; }

    /// Determine whether the horizontal extent of this bounding rect
    /// crosses the anti-meridian (lon == +/- 180°).
    inline bool containsAntiMeridian() const
    {
        return sw_.longitude() + size_.x > Wgs84<T>::lonMax + Wgs84<T>::lonNdsDelta;
    }

    /// Obtain the center coordinate of this AABB.
    inline Wgs84<T> center() const { return sw_ + size_ * .5; }

    /// Note: Only call if containsAntiMeridian() is true.
    /// If this bounding rect crosses the anti-meridian, obtain two normalized bounding
    /// rects, one to the right and one to the left.
    std::pair<Wgs84AABB<T>, Wgs84AABB<T>> splitOverAntiMeridian() const
    {
        auto widthAfterAM = sw_.longitude() + size_.x - Wgs84<T>::lonMax;
        if (widthAfterAM > 0)
        {
            auto widthBeforeAM = size_.x - widthAfterAM;
            return {
                Wgs84AABB<T>{sw_, {widthBeforeAM, size_.y}},
                Wgs84AABB<T>{Wgs84<T>{Wgs84<T>::lonMin, sw_.latitude()}, {widthAfterAM, size_.y}},
            };
        }
        return {};
    }

    /// Calculate the Mercator-projection vertical stretch factor, averaged across
    /// the box's latitude span. A positive-height interval touching either pole diverges.
    /// A nonpositive or nonfinite height has no average and returns NaN.
    inline double avgMercatorStretch()
    {
        const double bottom = sw_.latitude(), height = size_.y;
        if (!std::isfinite(height) || height <= 0)
            return std::numeric_limits<double>::quiet_NaN();
        if (bottom <= -90 || size_.y >= heightToNorthPole())
            return std::numeric_limits<double>::infinity();

        const double halfSpan = glm::radians(height) / 2;
        // Difference of log(tan(pi/4 + latitude/2)), expressed as one log1p.
        // Measure from each pole in degrees before converting to radians.
        const double south = std::sin(glm::radians((90 + bottom) / 2));
        const double north = std::sin(glm::radians(((90 - bottom) - height) / 2));
        const double denominator = south * north;
        if (halfSpan < std::numeric_limits<double>::min())
            return 0.5 / denominator;
        return std::log1p(std::sin(halfSpan) / denominator) / (2 * halfSpan);
    }

    /// Obtain the number of tiles for the given level contained in this AABB.
    ///  Note: The number returned is approximate; the actual tile count returned
    ///  by an actual tile enumeration may be higher when the viewport is shifted
    ///  (one additional row/column + 1 corner).
    inline uint32_t numTileIds(uint32_t lv) const
    {
        // ldexp is defined for every level; shifting 1u is not from 32 upwards.
        // The cap only keeps the exponent within int.
        const int exponent = static_cast<int>(std::min<uint32_t>(lv, 4096));
        T const tileWidth = static_cast<T>(std::ldexp(180., -exponent));
        auto const tilesPerDim = glm::ceil(size_ / tileWidth);
        auto const count = tilesPerDim.x * tilesPerDim.y;
        // Converting a value uint32_t cannot hold is undefined behaviour:
        // compiler-dependent results included zero and huge wrapped values, also
        // corrupting tileLevel(). A negative-size box can yield a negative
        // count, and a degenerate one NaN: treat both as zero. A count beyond
        // uint32_t saturates. This does not validate the box: two negative
        // extents can still give a positive product.
        if (!(count > 0))
            return 0u;
        constexpr double limit = 4294967296.; // 2^32
        return count < limit ? static_cast<uint32_t>(count) : std::numeric_limits<uint32_t>::max();
    }

    /// Obtain the first tile level for this bounding box, for which
    /// a certain minimum number of tiles would be contained.
    inline uint8_t tileLevel(uint32_t minNumTiles = 8) const
    {
        for (uint8_t resultTileLevel = 0; resultTileLevel <= 15; ++resultTileLevel)
        {
            if (numTileIds(resultTileLevel) >= minNumTiles)
                return resultTileLevel;
        }
        return 15;
    }

    /// Determine whether this bounding rect contains the given point, including its edges.
    /// Split anti-meridian boxes first; longitude is not unwrapped here.
    inline bool contains(Wgs84<T> const &point) const
    {
        return point.longitude() >= sw_.longitude() &&
               point.longitude() <= sw_.longitude() + size_.x &&
               point.latitude() >= sw_.latitude() && point.latitude() <= sw_.latitude() + size_.y;
    }

    /// Determine whether this bounding rect intersects another, including touching edges.
    /// Split boxes at the anti-meridian before comparing; longitude is not unwrapped here.
    inline bool intersects(Wgs84AABB<T> const &other) const
    {
        // Axis-aligned interval-overlap test on longitude and latitude. The
        // previous version only compared corner containment, which (a) missed
        // cross-shaped overlaps where neither box holds a corner of the other,
        // and (b) for any such pair — including fully disjoint boxes — recursed
        // through `other.intersects(*this)` until the stack overflowed.
        const T aMaxX = sw_.longitude() + size_.x;
        const T aMaxY = sw_.latitude() + size_.y;
        const T bMaxX = other.sw().longitude() + other.size().x;
        const T bMaxY = other.sw().latitude() + other.size().y;
        return sw_.longitude() <= bMaxX && aMaxX >= other.sw().longitude() &&
               sw_.latitude() <= bMaxY && aMaxY >= other.sw().latitude();
    }

private:
    // Clamp and recognize the same stored height, including when T is float.
    T heightToNorthPole() const { return T{90} - sw_.latitude(); }

    T northLatitude() const
    {
        const T north = sw_.latitude() + size_.y;
        // Addition can round a valid clamped edge above 90 and trigger pole reflection.
        return north > T{90} && valid() ? T{90} : north;
    }

    static vec2_t angularSize(PackedTileId const &tileId)
    {
        const auto size = tileId.wgs84Size();
        return {static_cast<T>(size.first), static_cast<T>(size.second)};
    }

    Wgs84<T> sw_{.0, .0};
    vec2_t size_{.0, .0};
};

using HighPrecWgs84AABB = Wgs84AABB<double>;

} // namespace ndsmath
