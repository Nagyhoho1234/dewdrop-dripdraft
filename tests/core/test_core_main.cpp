#include "irrigation/contracts/project.hpp"
#include "test_harness.hpp"

TEST_CASE("Baseline core project creation stub") {
    auto proj = irrigation::core::Project::createNew(irrigation::core::UnitPreset::Metric);
    CHECK(proj.layers.size() == 16);
    CHECK(proj.entities.empty());
    CHECK(proj.units.preset == irrigation::core::UnitPreset::Metric);
}

int main() {
    return irrigation::test::runAllTests();
}
