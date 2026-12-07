// SPDX-License-Identifier: BSD-3-Clause
//
// Focused C++ unit tests for edge cases not fully covered by the golden-vector
// parity test (validity, level decoding, signed level-15 values, corners,
// antimeridian east/west wrap, bounding-box enumeration).
#include "test_harness.h"

#include "ndsmath/wgs84.h"
#include "ndsmath/mortoncode.h"
#include "ndsmath/packedtileid.h"
#include "ndsmath/ndsboundingbox.h"
#include "ndsmath/wgs84aabb.h"

#include <stdexcept>

#include <cstdint>
#include <limits>
#include <utility>

using ndsmath::MortonCode;
using ndsmath::PackedTileId;
using ndsmath::Wgs84;

int main()
{
    // Default-constructed id is not a valid tile.
    CHECK(!PackedTileId().isValid());

    // Both root tiles reach the north pole. The eastern one's exclusive
    // longitude, +2^31, is clamped to the largest int32.
    const auto west = ndsmath::NdsBoundingBox::fromTile(PackedTileId(65537));
    const auto east = ndsmath::NdsBoundingBox::fromTile(PackedTileId(65536));
    constexpr int32_t pole = int32_t{1} << 30;
    CHECK_EQ(west.minY, -pole);
    CHECK_EQ(west.maxY, pole);
    CHECK(west.contains({-pole, 0, -pole, 0}));
    CHECK_EQ(east.minY, -pole);
    CHECK_EQ(east.maxY, pole);
    CHECK_EQ(east.maxX, std::numeric_limits<int32_t>::max());

    // The box of the easternmost tile at every level is ordered, so it contains
    // and intersects itself and touches its western neighbour.
    for (int level = 0; level <= 15; ++level)
    {
        const auto tile = PackedTileId::fromWgs84(179.9999, 0.1, level);
        const auto box = ndsmath::NdsBoundingBox::fromTile(tile);
        CHECK(box.minX < box.maxX);
        CHECK_EQ(box.maxX, std::numeric_limits<int32_t>::max());
        CHECK(box.contains(box));
        CHECK(box.intersects(box));
        CHECK(box.contains({box.maxX - 1, box.minY, box.maxX, box.minY + 1}));
        CHECK(box.intersects(ndsmath::NdsBoundingBox::fromTile(tile.westNeighbour())));
    }

    // level() decodes every level 1..15.
    for (int level = 1; level <= 15; ++level)
    {
        uint32_t mask = 1u << (level + 16);
        CHECK_EQ(PackedTileId(mask).level(), level);
    }

    // Signed int32 value per NDS.Live spec: level 15 tiles are negative.
    CHECK_EQ(PackedTileId::fromTileIndex(0, 15).value(),
             std::numeric_limits<int32_t>::min()); // 0x80000000 -> -2147483648
    CHECK_EQ(PackedTileId::fromTileIndex((1u << 31) - 1, 15).value(),
             static_cast<int32_t>(-1)); // 0xFFFFFFFF -> -1
    CHECK_EQ(PackedTileId::fromTileIndex(0, 14).value(),
             static_cast<int32_t>(1u << 30)); // 1073741824 (positive)
    CHECK_EQ(PackedTileId::fromValue(std::numeric_limits<int32_t>::min()).value(),
             std::numeric_limits<int32_t>::min());

    // The explicit factory validates, while the raw constructor preserves the
    // legacy "construct then query isValid()" behavior.
    {
        bool threw = false;
        try
        {
            (void)PackedTileId::fromValue(0);
        }
        catch (const std::out_of_range &)
        {
            threw = true;
        }
        CHECK(threw);
    }

    // Added PackedTileId factories and tile-grid coordinate accessors.
    {
        auto tile = PackedTileId::fromTileXY(3, 1, 1);
        CHECK_EQ(tile.value(), static_cast<int32_t>(131079));
        CHECK_EQ(tile.x(), static_cast<uint32_t>(3));
        CHECK_EQ(tile.y(), static_cast<uint32_t>(1));
        CHECK_EQ(PackedTileId::fromValue(tile.value()).value(), tile.value());
        CHECK_NEAR(tile.centerWgs84().first, -45.0, 1e-12);
        CHECK_NEAR(tile.centerWgs84().second, -45.0, 1e-12);
        CHECK_NEAR(tile.southWestWgs84().first, -90.0, 1e-12);
        CHECK_NEAR(tile.southWestWgs84().second, -90.0, 1e-12);
        CHECK_NEAR(tile.northEastWgs84().first, 0.0, 1e-12);
        CHECK_NEAR(tile.northEastWgs84().second, 0.0, 1e-12);
        CHECK_NEAR(tile.wgs84Size().first, 90.0, 1e-12);
        CHECK_NEAR(tile.wgs84Size().second, 90.0, 1e-12);
        auto boundary = PackedTileId::wgs84FromNdsCoordinates(1LL << 31, 1LL << 30);
        CHECK_NEAR(boundary.first, 180.0, 1e-12);
        CHECK_NEAR(boundary.second, 90.0, 1e-12);

        auto fromNds = PackedTileId::fromNdsCoordinates(-65537, -65537, 15);
        auto fromWgs = PackedTileId::fromWgs84(-0.005493205972015858, -0.005493205972015858, 15);
        CHECK_EQ(fromNds.value(), static_cast<int32_t>(-4));
        CHECK_EQ(fromWgs.value(), static_cast<int32_t>(-4));
    }

    // Added factories reject invalid levels and grid coordinates.
    {
        bool threw = false;
        try
        {
            (void)PackedTileId::fromTileIndex(0, 16);
        }
        catch (const std::out_of_range &)
        {
            threw = true;
        }
        CHECK(threw);

        threw = false;
        try
        {
            (void)PackedTileId::fromTileXY(4, 0, 1);
        }
        catch (const std::out_of_range &)
        {
            threw = true;
        }
        CHECK(threw);

        threw = false;
        try
        {
            (void)PackedTileId::fromTileXY(0, 2, 1);
        }
        catch (const std::out_of_range &)
        {
            threw = true;
        }
        CHECK(threw);

        threw = false;
        try
        {
            (void)PackedTileId::fromNdsCoordinates(0, 0, 16);
        }
        catch (const std::out_of_range &)
        {
            threw = true;
        }
        CHECK(threw);

        threw = false;
        try
        {
            (void)PackedTileId::fromWgs84(0.0, 0.0, 16);
        }
        catch (const std::out_of_range &)
        {
            threw = true;
        }
        CHECK(threw);
    }

    // Corners of a level-13 tile at the SW origin.
    constexpr uint32_t L13 = 1u << (32 - 14); // tile length in NDS units
    {
        MortonCode m = MortonCode::fromNdsCoordinates(L13 / 2, L13 / 2);
        PackedTileId t(m, 13);
        int32_t sx, sy, nx, ny;
        t.southWestCorner().toNdsCoordinates(sx, sy);
        t.northEastCorner().toNdsCoordinates(nx, ny);
        CHECK_EQ(sx, 0);
        CHECK_EQ(sy, 0);
        CHECK_EQ(static_cast<uint32_t>(nx - sx), L13);
        CHECK_EQ(static_cast<uint32_t>(ny - sy), L13);
        CHECK_EQ(t.size(), L13);
    }

    // East/west neighbours wrap across the antimeridian and round-trip.
    {
        const int64_t offset = L13 / 2;
        MortonCode m1 = MortonCode::fromNdsCoordinates((1LL << 31) - offset, offset);
        MortonCode m2 = MortonCode::fromNdsCoordinates(-(1LL << 31) + offset, offset);
        PackedTileId t1(m1, 13);
        PackedTileId t2(m2, 13);
        CHECK(t1.eastNeighbour() == t2);
        CHECK(t2.westNeighbour() == t1);
        // Round-trip in both directions.
        CHECK(t1.eastNeighbour().westNeighbour() == t1);
        CHECK(t1.westNeighbour().eastNeighbour() == t1);
        CHECK(t1.neighbour(1, 0) == t1.eastNeighbour());
        CHECK(t1.neighbour(-1, 0) == t1.westNeighbour());
        CHECK(t1.neighbour(2, 0) == t1.eastNeighbour().eastNeighbour());
    }

    // Bounding-box enumeration: a 2x2 span yields four tiles.
    {
        constexpr int32_t tileSize = 1 << (31 - 13);
        auto tiles = ndsmath::getTileIdsForBoundingBox(0, 0, tileSize + 1, tileSize + 1, 13);
        CHECK_EQ(tiles.size(), static_cast<size_t>(4));
        for (const auto &t : tiles)
            CHECK_EQ(t.level(), 13);

        // boundingBoxFromTileIds over several tiles exercises the min/max
        // accumulation branch for the 2nd+ tile.
        auto bb = ndsmath::boundingBoxFromTileIds(tiles);
        CHECK_EQ(bb.minX, 0);
        CHECK_EQ(bb.minY, 0);
        CHECK_EQ(bb.maxX, 2 * tileSize - 1);
        CHECK_EQ(bb.maxY, 2 * tileSize - 1);
    }

    // boundingBoxFromTileIds rejects an empty list.
    {
        bool threw = false;
        try
        {
            ndsmath::boundingBoxFromTileIds(ndsmath::PackedTileIds{});
        }
        catch (const std::invalid_argument &)
        {
            threw = true;
        }
        CHECK(threw);
    }

    // MortonCode::fromWgs84Coordinates round-trips through NDS coordinates.
    {
        MortonCode m = MortonCode::fromWgs84Coordinates(Wgs84<double>(13.404954, 52.520008));
        int32_t x, y;
        m.toNdsCoordinates(x, y);
        CHECK(x > 0); // Berlin lies in the NE quadrant
        CHECK(y > 0);
        CHECK_EQ(MortonCode::fromNdsCoordinates(x, y).value(), m.value());
    }

    // Latitude normalisation finishes for any input. Folding over the poles
    // used to take one loop step per 180 degrees, and never ended for infinity.
    {
        const double inf = std::numeric_limits<double>::infinity();

        const Wgs84<double> huge(10.0, 1e300);
        CHECK(huge.latitude() >= -90.0 && huge.latitude() <= 90.0);
        CHECK(huge.longitude() >= -180.0 && huge.longitude() <= 180.0);

        // Infinite coordinates reset to the origin, as NaN does.
        CHECK_EQ(Wgs84<double>(10.0, inf).latitude(), 0.0);
        CHECK_EQ(Wgs84<double>(10.0, inf).longitude(), 0.0);
        CHECK_EQ(Wgs84<double>(10.0, -inf).latitude(), 0.0);
        CHECK_EQ(Wgs84<double>(10.0, -inf).longitude(), 0.0);

        // The result is unchanged: compare against the plain fold, one step at
        // a time, for inputs small enough to fold that way.
        const auto foldStepByStep = [](double lon, double lat)
        {
            using W = Wgs84<double>;
            while (true)
            {
                if (lat >= W::latMax && lat - W::latMax <= W::latNdsDelta)
                {
                    lat = W::latMax;
                    break;
                }
                if (lat > W::latMax)
                    lat = W::latMax - lat;
                else if (lat < W::latMin)
                    lat = W::latMin - lat;
                else
                    break;
                lon += lon > 0.0 ? -W::lonMax : W::lonMax;
            }
            return std::pair<double, double>(lon, lat);
        };
        for (const double lat :
             {100.0, -100.0, 200.0, 359.9999999, 400.0, -500.0, 3600.5, -7300.25})
        {
            const auto expected = foldStepByStep(10.0, lat);
            const Wgs84<double> folded(10.0, lat);
            CHECK_NEAR(folded.longitude(), expected.first, 1e-9);
            CHECK_NEAR(folded.latitude(), expected.second, 1e-9);
        }
        CHECK_NEAR(Wgs84<double>(10.0, 100.0).latitude(), -10.0, 1e-6);
        CHECK_NEAR(Wgs84<double>(10.0, 100.0).longitude(), -170.0, 1e-6);

        // Operators and the tile lookup share the same normalisation.
        const Wgs84<double> p(10.0, 10.0);
        const auto sum = p + Wgs84<double>::vec2_t(0.0, 1e300);
        CHECK(sum.latitude() >= -90.0 && sum.latitude() <= 90.0);
        const auto quotient = p / Wgs84<double>::vec2_t(1.0, 0.0); // latitude becomes infinite
        CHECK_EQ(quotient.latitude(), 0.0);
        CHECK(PackedTileId::fromWgs84(10.0, 1e300, 13).isValid());
        CHECK(PackedTileId::fromWgs84(10.0, inf, 13).isValid());
    }

    // Morton wrapping covers the whole int64 range without iterating.
    {
        const int64_t xPeriod = int64_t{1} << 32;
        const int64_t yPeriod = int64_t{1} << 31;
        const int64_t x = 123456789;
        const int64_t y = -98765432;
        const auto expected = MortonCode::fromNdsCoordinates(x, y).value();
        CHECK_EQ(MortonCode::fromNdsCoordinates(x + xPeriod, y - yPeriod).value(), expected);
        CHECK_EQ(MortonCode::fromNdsCoordinates(x - 5 * xPeriod, y + 7 * yPeriod).value(),
                 expected);
        CHECK_EQ(MortonCode::fromNdsCoordinates(x + 1000000007 * xPeriod, y).value(), expected);

        // INT64_MAX is -1 modulo both periods; INT64_MIN is 0.
        constexpr auto int64Max = std::numeric_limits<int64_t>::max();
        constexpr auto int64Min = std::numeric_limits<int64_t>::min();
        CHECK_EQ(MortonCode::fromNdsCoordinates(int64Max, int64Max).value(),
                 MortonCode::fromNdsCoordinates(-1, -1).value());
        CHECK_EQ(MortonCode::fromNdsCoordinates(int64Min, int64Min).value(),
                 MortonCode::fromNdsCoordinates(0, 0).value());

        // The first value past each range wraps to the opposite end.
        CHECK_EQ(MortonCode::fromNdsCoordinates(xPeriod / 2, yPeriod / 2).value(),
                 MortonCode::fromNdsCoordinates(-(xPeriod / 2), -(yPeriod / 2)).value());
    }

    // move() keeps the point normalized when it crosses the antimeridian. A
    // westward crossing used to leave the longitude below -180, and the tile
    // lookup that followed returned a tile on the wrong side of the world.
    {
        const Wgs84<double> startWest(-179.9, 10.0);
        Wgs84<double> movedWest = startWest;
        movedWest.move(100000.0, -glm::half_pi<double>()); // 100 km due west
        CHECK(movedWest.longitude() > 179.0 && movedWest.longitude() <= Wgs84<double>::lonMax);
        CHECK_NEAR(movedWest.distanceTo(startWest), 100000.0, 1.0);
        int32_t x = 0, y = 0;
        movedWest.toNdsCoordinates(x, y);
        CHECK(x > 0);
        CHECK_EQ(PackedTileId::fromNdsCoordinates(x, y, 13).value(),
                 PackedTileId::fromWgs84(movedWest.longitude(), movedWest.latitude(), 13).value());

        const Wgs84<double> startEast(179.9, 10.0);
        Wgs84<double> movedEast = startEast;
        movedEast.move(100000.0, glm::half_pi<double>()); // 100 km due east
        CHECK(movedEast.longitude() < -179.0 && movedEast.longitude() >= Wgs84<double>::lonMin);
        CHECK_NEAR(movedEast.distanceTo(startEast), 100000.0, 1.0);

        // A move that crosses nothing is unaffected.
        const Wgs84<double> startInland(10.0, 10.0);
        Wgs84<double> inland = startInland;
        inland.move(100000.0, glm::half_pi<double>());
        CHECK(inland.longitude() > 10.9 && inland.longitude() < 10.92);
        CHECK_NEAR(inland.distanceTo(startInland), 100000.0, 1.0);
    }

    // The tile-count helpers are defined for every level and every count.
    // Shifting by a level of 32 or more, and converting a count beyond uint32_t,
    // were both undefined.
    {
        using Box = ndsmath::Wgs84AABB<double>;
        constexpr auto maxCount = std::numeric_limits<uint32_t>::max();
        const Box box(Wgs84<double>(0.0, 0.0), {10.0, 10.0});
        CHECK_EQ(box.numTileIds(0), 1u);
        CHECK_EQ(box.numTileIds(4), 1u); // tiles are 11.25 degrees wide
        CHECK_EQ(box.numTileIds(5), 4u); // 5.625 degrees: two per side
        CHECK_EQ(box.numTileIds(15), 1821u * 1821u);
        CHECK_EQ(box.numTileIds(31), maxCount);
        CHECK_EQ(box.numTileIds(32), maxCount);
        CHECK_EQ(box.numTileIds(4000000000u), maxCount);
        CHECK_EQ(Box().numTileIds(4000000000u), 0u); // empty box, zero tile width
        CHECK_EQ(box.tileLevel(8), 6);

        const Wgs84<double> center(10.0, 20.0);
        const auto small = Box::fromCenterAndTileLimit(center, 4, 40);
        CHECK(small.valid());
        CHECK(small.size().x > 0 && small.size().x < 1e-6);
        const auto degenerate = Box::fromCenterAndTileLimit(center, 4, 65535);
        CHECK(degenerate.valid());
        CHECK_EQ(degenerate.size().x, 0.0);
    }

    // Antipodal points are half the circumference apart. Rounding used to make
    // the haversine term exceed 1 for about one latitude in 25, giving NaN.
    {
        const double halfCircumference = glm::pi<double>() * ndsmath::EARTH_RADIUS_IN_METERS;
        for (int i = 0; i < 1800; ++i)
        {
            const double lat = (i - 900) / 10.0 + 0.05;
            const double d = Wgs84<double>(10.0, lat).distanceTo(Wgs84<double>(-170.0, -lat));
            CHECK_NEAR(d, halfCircumference, 1.0);
        }
    }

    return TEST_SUMMARY();
}
