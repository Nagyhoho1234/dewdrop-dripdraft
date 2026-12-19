#pragma once

#include <string>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

namespace irrigation::fixtures {

// Exact SI conversion constants (independent of units.cpp implementation so
// acceptance tests do not validate conversion logic circularly).
inline constexpr double kFeetToMeters = 0.3048;
inline constexpr double kInchesToMillimeters = 25.4;
inline constexpr double kPsiToMetersHead = 0.703069579639159;
inline constexpr double kUsGpmToLitersPerSecond = 3.785411784 / 60.0;
inline constexpr double kUsGpmToLitersPerMinute = 3.785411784;

struct At01Result {
    core::Project project;
    core::EntityId waterSupplyId = core::kInvalidEntityId;
    core::EntityId mainlinePipeId = core::kInvalidEntityId;
    core::EntityId controlValveId = core::kInvalidEntityId;
    core::EntityId zonePipeId = core::kInvalidEntityId;
    core::EntityId outletId = core::kInvalidEntityId;
};

struct At02Result {
    core::Project project;
    core::EntityId rectangleId = core::kInvalidEntityId;
    core::EntityId waterSupplyId = core::kInvalidEntityId;
    core::EntityId controlValveId = core::kInvalidEntityId;
    core::EntityId midpointJunctionId = core::kInvalidEntityId;
    core::EntityId outletBL = core::kInvalidEntityId;
    core::EntityId outletTL = core::kInvalidEntityId;
    core::EntityId outletTR = core::kInvalidEntityId;
    core::EntityId outletBR = core::kInvalidEntityId;
    core::EntityId mainlinePipeId = core::kInvalidEntityId;
    core::EntityId zoneFeedPipeId = core::kInvalidEntityId;
};

struct At03aResult {
    At02Result base;
    core::EntityId unconnectedOutletId = core::kInvalidEntityId;
};

struct At03bResult {
    At01Result base;
};

struct At03cResult {
    core::Project project;
    core::EntityId waterSupplyId = core::kInvalidEntityId;
    core::EntityId pipeId = core::kInvalidEntityId;
    core::EntityId outletId = core::kInvalidEntityId;
};

struct JunctionBoundaryResult {
    core::Project project;
    core::EntityId centerJunctionId = core::kInvalidEntityId;
};

struct PumpBoundaryResult {
    core::Project project;
    core::EntityId pumpId = core::kInvalidEntityId;
};

struct DuplicatePipeResult {
    core::Project project;
    core::EntityId nodeA = core::kInvalidEntityId;
    core::EntityId nodeB = core::kInvalidEntityId;
    core::EntityId pipe1 = core::kInvalidEntityId;
    core::EntityId pipe2 = core::kInvalidEntityId;
};

struct ValveUnderHeadResult {
    core::Project project;
    core::EntityId valveId = core::kInvalidEntityId;
    core::EntityId outletId = core::kInvalidEntityId;
};

// Seeded Reference Test Catalog matching docs/ACCEPTANCE_TESTS.md Section 1.1.
[[nodiscard]] core::CatalogSnapshot makeReferenceTestCatalog();

// Empty valid project with 16 built-in layers and schema_version == 1.
[[nodiscard]] core::Project makeEmptyProject(
    core::UnitPreset preset = core::UnitPreset::Metric);

// AT-01: Very Basic Single-Outlet System.
[[nodiscard]] At01Result makeAt01SingleOutletProject(
    core::UnitPreset preset = core::UnitPreset::Metric);

// AT-02: Simple Four-Corner Turf System (supports ZonePipeType::L and ::Z).
[[nodiscard]] At02Result makeAt02FourCornerTurfProject(
    core::UnitPreset preset = core::UnitPreset::Metric,
    core::ZonePipeType zonePipeType = core::ZonePipeType::L);

// AT-03a: AT-02 plus unconnected 5th Garden Spray Sprinkler at (5.0 ft, 5.0 ft).
[[nodiscard]] At03aResult makeAt03aUnconnectedOutletProject(
    core::UnitPreset preset = core::UnitPreset::US);

// AT-03b: AT-01 with mainline pipe deleted (unconnected control valve).
[[nodiscard]] At03bResult makeAt03bUnconnectedValveProject(
    core::UnitPreset preset = core::UnitPreset::Metric);

// AT-03c: WaterSupply -> Pipe -> Outlet with no ControlValve.
[[nodiscard]] At03cResult makeAt03cDirectOutletToSupplyProject(
    core::UnitPreset preset = core::UnitPreset::US);

// AT-03d: AT-01 configured for testing blocked deletion of Zone no. 1 valve.
[[nodiscard]] At01Result makeAt03dValveDeletionTargetProject(
    core::UnitPreset preset = core::UnitPreset::Metric);

// Boundary & negative fixture builders.
[[nodiscard]] core::Project makeProjectWithControlValves(int valveCount);
[[nodiscard]] JunctionBoundaryResult makeProjectWithJunctionConnections(int pipeCount);
[[nodiscard]] core::Project makeProjectWithIrrigationAreaVertices(int vertexCount);
[[nodiscard]] core::CatalogSnapshot makeCatalogWithSupplierCodes(int supplierCount);
[[nodiscard]] PumpBoundaryResult makeProjectWithPumpConnections(int pipeCount);
[[nodiscard]] DuplicatePipeResult makeProjectWithDuplicateParallelPipe();
[[nodiscard]] ValveUnderHeadResult makeProjectWithValveUnderHeadException();
[[nodiscard]] core::Project makeProjectWithTwoCoincidentOutlets();
[[nodiscard]] core::Project makeProjectWithTwoWaterSupplies();
[[nodiscard]] core::CatalogSnapshot makeCatalogWithAssemblyCycle();
[[nodiscard]] core::CatalogSnapshot makeCatalogWithOutletAssemblyTwoOutlets();
[[nodiscard]] core::CatalogSnapshot makeCatalogWithForbiddenAssembly(
    core::CatalogGroup forbiddenGroup);
[[nodiscard]] core::Project makeProjectWithUserLayers();

}  // namespace irrigation::fixtures
