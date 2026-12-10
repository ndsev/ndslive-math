// SPDX-License-Identifier: BSD-3-Clause
//! Closed polygon/rectangle intersection in raw coordinates, with open hole interiors.
use crate::polygon::ExactArea;
use crate::Vec2;

/// Relation of a closed rectangle to a valid polygon with holes.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum PolygonAreaRelation {
    Outside = 0,
    Inside = 1,
    Boundary = 2,
}
/// Ignore one repeated closing vertex.
fn size(r: &[Vec2]) -> usize {
    if r.len() > 1 && r.first() == r.last() {
        r.len() - 1
    } else {
        r.len()
    }
}
/// Orientation sign with an exact integer fallback for ambiguous determinants.
fn cross(a: Vec2, b: Vec2, c: Vec2) -> f64 {
    let left = (b.x - a.x) * (c.y - a.y);
    let right = (b.y - a.y) * (c.x - a.x);
    let determinant = left - right;
    if determinant.abs() > (left.abs() + right.abs()) * 8.0 * f64::EPSILON {
        return determinant;
    }
    if ![a.x, a.y, b.x, b.y, c.x, c.y]
        .iter()
        .all(|value| value.is_finite())
    {
        return f64::NAN;
    }
    let mut exact = ExactArea::new();
    exact.add_product(a.x, b.y, false);
    exact.add_product(a.y, b.x, true);
    exact.add_product(b.x, c.y, false);
    exact.add_product(b.y, c.x, true);
    exact.add_product(c.x, a.y, false);
    exact.add_product(c.y, a.x, true);
    f64::from(exact.sign())
}
/// Midpoint of ordered finite values without overflowing.
fn midpoint(minimum: f64, maximum: f64) -> f64 {
    if minimum <= 0.0 && maximum >= 0.0 {
        (minimum + maximum) * 0.5
    } else {
        minimum + (maximum - minimum) * 0.5
    }
}
/// Closed segment membership.
fn on(p: Vec2, a: Vec2, b: Vec2) -> bool {
    cross(a, b, p) == 0.0
        && p.x >= a.x.min(b.x)
        && p.x <= a.x.max(b.x)
        && p.y >= a.y.min(b.y)
        && p.y <= a.y.max(b.y)
}
/// Closed segment intersection, including collinear contact.
fn intersects(a: Vec2, b: Vec2, c: Vec2, d: Vec2) -> bool {
    let (ac, ad, ca, cb) = (
        cross(a, b, c),
        cross(a, b, d),
        cross(c, d, a),
        cross(c, d, b),
    );
    (((ac < 0.0 && ad > 0.0) || (ac > 0.0 && ad < 0.0))
        && ((ca < 0.0 && cb > 0.0) || (ca > 0.0 && cb < 0.0)))
        || on(a, c, d)
        || on(b, c, d)
        || on(c, a, b)
        || on(d, a, b)
}
/// Even/odd containment with boundary included.
fn contains(r: &[Vec2], p: Vec2) -> bool {
    let n = size(r);
    let mut inside = false;
    for i in 0..n {
        let (a, b) = (r[i], r[(i + 1) % n]);
        if on(p, a, b) {
            return true;
        }
        if (a.y > p.y) != (b.y > p.y) && (cross(a, b, p) > 0.0) == (b.y > a.y) {
            inside = !inside;
        }
    }
    inside
}
/// Detect contact between ring boundaries.
fn rings_intersect(a: &[Vec2], b: &[Vec2]) -> bool {
    let (na, nb) = (size(a), size(b));
    for i in 0..na {
        for j in 0..nb {
            if intersects(a[i], a[(i + 1) % na], b[j], b[(j + 1) % nb]) {
                return true;
            }
        }
    }
    false
}
/// Validate a finite nondegenerate simple ring, preserving winding.
fn valid_ring(r: &[Vec2]) -> bool {
    let n = size(r);
    if n < 3 {
        return false;
    }
    let mut noncollinear = false;
    for i in 0..n {
        let (a, b, previous) = (r[i], r[(i + 1) % n], r[(i + n - 1) % n]);
        if !a.x.is_finite() || !a.y.is_finite() || a == b {
            return false;
        }
        let turn = cross(previous, a, b);
        if !turn.is_finite() || (turn == 0.0 && !on(a, previous, b)) {
            return false;
        }
        // Simplicity plus a non-collinear turn avoids a cancelling area sum.
        noncollinear |= turn != 0.0;
        for j in i + 1..n {
            if j != i + 1 && !(i == 0 && j == n - 1) && intersects(a, b, r[j], r[(j + 1) % n]) {
                return false;
            }
        }
    }
    noncollinear
}
/// Validate a finite, simple, nondegenerate polygon area.
///
/// Holes must be disjoint and strictly inside the exterior. Rings may use either winding and may
/// repeat the first vertex once at the end. Validation neither normalizes nor mutates coordinates.
/// It compares boundary segments pairwise, so its worst-case running time is quadratic in the
/// total vertex count. Validate immutable rings once, then reuse them for classification and
/// intersection queries.
pub fn valid_polygon_area(exterior: &[Vec2], holes: &[Vec<Vec2>]) -> bool {
    if !valid_ring(exterior) {
        return false;
    }
    for (i, hole) in holes.iter().enumerate() {
        if !valid_ring(hole) || !contains(exterior, hole[0]) || rings_intersect(exterior, hole) {
            return false;
        }
        for other in &holes[..i] {
            if rings_intersect(hole, other) || contains(hole, other[0]) || contains(other, hole[0])
            {
                return false;
            }
        }
    }
    true
}
/// Intersect prevalidated areas in one plane, including all ring boundaries.
pub fn polygon_areas_intersect(
    a: &[Vec2],
    a_holes: &[Vec<Vec2>],
    b: &[Vec2],
    b_holes: &[Vec<Vec2>],
) -> bool {
    if a.is_empty() || b.is_empty() {
        return false;
    }
    for left in std::iter::once(a).chain(a_holes.iter().map(Vec::as_slice)) {
        for right in std::iter::once(b).chain(b_holes.iter().map(Vec::as_slice)) {
            if rings_intersect(left, right) {
                return true;
            }
        }
    }
    (contains(b, a[0]) && !b_holes.iter().any(|hole| contains(hole, a[0])))
        || (contains(a, b[0]) && !a_holes.iter().any(|hole| contains(hole, b[0])))
}
/// Classify a rectangle against prevalidated unwrapped rings; all boundary contact counts.
pub fn classify_polygon_rectangle(
    exterior: &[Vec2],
    holes: &[Vec<Vec2>],
    minimum: Vec2,
    maximum: Vec2,
) -> PolygonAreaRelation {
    if exterior.len() < 3
        || ![minimum.x, minimum.y, maximum.x, maximum.y]
            .iter()
            .all(|v| v.is_finite())
        || minimum.x > maximum.x
        || minimum.y > maximum.y
    {
        return PolygonAreaRelation::Outside;
    }
    let rectangle = [
        minimum,
        Vec2::new(maximum.x, minimum.y),
        maximum,
        Vec2::new(minimum.x, maximum.y),
    ];
    for ring in std::iter::once(exterior).chain(holes.iter().map(Vec::as_slice)) {
        if ring
            .iter()
            .any(|p| p.x >= minimum.x && p.x <= maximum.x && p.y >= minimum.y && p.y <= maximum.y)
            || rings_intersect(ring, &rectangle)
        {
            return PolygonAreaRelation::Boundary;
        }
    }
    let centre = Vec2::new(
        midpoint(minimum.x, maximum.x),
        midpoint(minimum.y, maximum.y),
    );
    if !contains(exterior, centre) || holes.iter().any(|hole| contains(hole, centre)) {
        return PolygonAreaRelation::Outside;
    }
    PolygonAreaRelation::Inside
}
