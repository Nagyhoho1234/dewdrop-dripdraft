#include <cmath>
#include <limits>
#include <string>

#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {
// Restores the process-wide display format when a test ends.
struct DisplayFormatGuard {
    DisplayNumberFormat saved = displayNumberFormat();
    explicit DisplayFormatGuard(char decimal) { setDisplayNumberFormat(makeDisplayNumberFormat(decimal)); }
    ~DisplayFormatGuard() { setDisplayNumberFormat(saved); }
};
}  // namespace

TEST_CASE("Display number format: list separator follows the decimal separator") {
    CHECK(makeDisplayNumberFormat('.').listSeparator == ',');
    CHECK(makeDisplayNumberFormat(',').listSeparator == ';');
    CHECK(makeDisplayNumberFormat('x').decimalSeparator == '.');
}

TEST_CASE("Display number format: formatting with '.' and ','") {
    {
        DisplayFormatGuard g('.');
        CHECK(formatDisplayFixed(2.5, 2) == "2.50");
        CHECK(formatDisplayFixed(-0.001, 2) == "0.00");
        CHECK(formatDisplayFixed(1234567.125, 3) == "1234567.125");
        CHECK(formatDisplayFixed(std::numeric_limits<double>::quiet_NaN(), 2) == "-");
        CHECK(formatDisplayFixed(std::numeric_limits<double>::infinity(), 2) == "-");
    }
    {
        DisplayFormatGuard g(',');
        CHECK(formatDisplayFixed(2.5, 2) == "2,50");
        CHECK(formatDisplayFixed(-12.345, 1) == "-12,3");
        CHECK(formatDisplayFixed(650123.5, 1) == "650123,5");  // no group separators
        CHECK(localizeDecimalPoint("3.14") == "3,14");
    }
}

TEST_CASE("Display number format: parsing accepts the display separator and '.'") {
    {
        DisplayFormatGuard g(',');
        REQUIRE(parseDisplayNumber("2,5").has_value());
        CHECK(*parseDisplayNumber("2,5") == 2.5);
        CHECK(*parseDisplayNumber(" -0,35 ") == -0.35);
        CHECK(*parseDisplayNumber("2.5") == 2.5);
        CHECK(*parseDisplayNumber("+1e-3") == 0.001);
        CHECK(*parseDisplayNumber("1,5E2") == 150.0);
        CHECK(!(parseDisplayNumber("1,2,3").has_value()));
        CHECK(!(parseDisplayNumber("1.2,3").has_value()));
        CHECK(!(parseDisplayNumber("1 000").has_value()));
        CHECK(!(parseDisplayNumber("0x10").has_value()));
        CHECK(!(parseDisplayNumber("").has_value()));
        CHECK(!(parseDisplayNumber("12abc").has_value()));
        CHECK(!(parseDisplayNumber("--1").has_value()));
        CHECK(!(parseDisplayNumber("1e999").has_value()));
    }
    {
        DisplayFormatGuard g('.');
        CHECK(*parseDisplayNumber("2.5") == 2.5);
        CHECK(!parseDisplayNumber("2,5").has_value());  // ',' is the list separator here
    }
}

TEST_CASE("Coordinate entry with decimal comma uses ';' between X and Y") {
    const UnitSettings metric = UnitSettings::fromPreset(UnitPreset::Metric);
    DisplayFormatGuard g(',');

    // "2,5" is a distance of 2.5 m, not the point (2, 5).
    auto d = parseDirectEntry("2,5", {1.0, 1.0}, 0.0, metric);
    REQUIRE(d.ok);
    CHECK(d.kind == DirectEntryKind::Distance);
    CHECK_NEAR(d.worldPoint.x, 3.5, 1e-12);
    CHECK_NEAR(d.worldPoint.y, 1.0, 1e-12);

    auto a = parseDirectEntry("650123,5; 5250000,25", {0.0, 0.0}, 0.0, metric);
    REQUIRE(a.ok);
    CHECK(a.kind == DirectEntryKind::AbsoluteCoords);
    CHECK_NEAR(a.worldPoint.x, 650123.5, 1e-9);
    CHECK_NEAR(a.worldPoint.y, 5250000.25, 1e-9);

    auto p = parseDirectEntry("10,5;<90", {0.0, 0.0}, 0.0, metric);
    REQUIRE(p.ok);
    CHECK(p.kind == DirectEntryKind::Polar);
    CHECK_NEAR(p.worldPoint.y, 10.5, 1e-9);

    auto pair = parseCoordinatePair("1,25;-3,5", metric);
    REQUIRE(pair.has_value());
    CHECK_NEAR(pair->x, 1.25, 1e-12);
    CHECK_NEAR(pair->y, -3.5, 1e-12);

    auto spaced = parseCoordinatePair("1,25 -3,5", metric);
    REQUIRE(spaced.has_value());
    CHECK_NEAR(spaced->y, -3.5, 1e-12);

    CHECK(!(parseCoordinatePair("1,25;2;3", metric).has_value()));
}

TEST_CASE("Coordinate entry with decimal point keeps ',' and ';' as pair separators") {
    const UnitSettings metric = UnitSettings::fromPreset(UnitPreset::Metric);
    DisplayFormatGuard g('.');
    auto a = parseCoordinatePair("2,5", metric);
    REQUIRE(a.has_value());
    CHECK_NEAR(a->x, 2.0, 1e-12);
    CHECK_NEAR(a->y, 5.0, 1e-12);
    auto b = parseCoordinatePair("2.5;5.5", metric);
    REQUIRE(b.has_value());
    CHECK_NEAR(b->x, 2.5, 1e-12);
}
