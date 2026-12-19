#include "fixture_builders.hpp"

#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "irrigation/contracts/layers.hpp"

namespace irrigation::fixtures {

namespace {

core::CatalogItemBase makeBaseItem(const std::string& id,
                                   const std::string& description,
                                   const std::string& warehouseCode,
                                   const std::string& supplierCode,
                                   const std::string& usageCode,
                                   double wholesale,
                                   double retail,
                                   int sortOrder,
                                   const std::string& symbol,
                                   core::ColorRgba color,
                                   int lineType = 1) {
    core::CatalogItemBase base;
    base.id = id;
    base.description = description;
    base.warehouseCode = warehouseCode;
    base.supplierCode = supplierCode;
    base.label = id;
    base.usageCode = usageCode;
    base.wholesaleCost = wholesale;
    base.retailPrice = retail;
    base.sortOrder = sortOrder;
    base.visual.plottingSymbol = symbol;
    base.visual.symbolSize = 5;
    base.visual.plottingColor = color;
    base.visual.plottingLineType = lineType;
    base.visual.useSymbolColors = false;
    return base;
}

core::PipeCatalogItem makePipe(const std::string& id,
                               const std::string& desc,
                               const std::string& pipeType,
                               const std::string& usage,
                               double nominalMm,
                               double actualMm,
                               double roughnessC,
                               double allowableM,
                               double cost,
                               core::ColorRgba color,
                               int sortOrder) {
    core::PipeCatalogItem p;
    p.base = makeBaseItem(id, desc, "WH-" + id, "REFP", usage, cost, cost * 1.4,
                          sortOrder, "", color, 1);
    p.pipeType = pipeType;
    p.nominalDiameterMm = nominalMm;
    p.actualDiameterMm = actualMm;
    p.roughnessC = roughnessC;
    p.allowablePressureM = allowableM;
    return p;
}

core::ConnectionPort makePort(const std::string& matchingCode,
                              core::ConnectionGender gender,
                              const std::string& connType,
                              double nominalMm) {
    core::ConnectionPort port;
    port.matchingCode = matchingCode;
    port.gender = gender;
    port.connectionType = connType;
    port.nominalDiameterMm = nominalMm;
    return port;
}

core::EntityBase makeEntityBase(core::EntityType type, const std::string& layerOverride = "") {
    core::EntityBase b;
    b.layer = layerOverride.empty() ? core::defaultLayerForEntityType(type) : layerOverride;
    return b;
}

std::string formatSupplierCode(int index) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "S%03d", index);
    return std::string(buf);
}

core::EntityId addSimplePipe(core::Project& project,
                             core::EntityId startId,
                             core::EntityId endId,
                             core::PipeNetworkRole role,
                             const std::string& catalogPipeId = "",
                             double lineWidth = 1.0) {
    core::PipeEntity pipe;
    pipe.base = makeEntityBase(core::EntityType::Pipe);
    pipe.startNodeId = startId;
    pipe.endNodeId = endId;
    pipe.catalogPipeId = catalogPipeId;
    pipe.computerSized = true;
    pipe.permanentJunctions = false;
    pipe.lineWidth = lineWidth;
    pipe.networkRole = role;
    return project.addEntity(pipe);
}

}  // namespace

core::CatalogSnapshot makeReferenceTestCatalog() {
    core::CatalogSnapshot cat;
    cat.workingCatalogPath = "reference_test_catalog.irrcat";
    cat.workingCatalogTimestampIso = "2026-01-01T00:00:00Z";

    // Mainline PVC pipes (Usage = M)
    cat.pipes.push_back(makePipe("pipe_pvc_m_20", "PVC Mainline 20mm (3/4in)", "PVC", "M",
                                 20.0, 21.4, 145.0, 120.0, 1.50, {0, 0, 200, 255}, 10));
    cat.pipes.push_back(makePipe("pipe_pvc_m_25", "PVC Mainline 25mm (1in)", "PVC", "M",
                                 25.0, 26.6, 145.0, 120.0, 2.10, {0, 80, 220, 255}, 20));
    cat.pipes.push_back(makePipe("pipe_pvc_m_32", "PVC Mainline 32mm (1-1/4in)", "PVC", "M",
                                 32.0, 35.1, 146.0, 120.0, 3.00, {0, 140, 255, 255}, 30));
    cat.pipes.push_back(makePipe("pipe_pvc_m_50", "PVC Mainline 50mm (2in)", "PVC", "M",
                                 50.0, 52.5, 148.0, 120.0, 5.20, {0, 180, 200, 255}, 40));

    // Zone PVC pipes (Usage = Z)
    cat.pipes.push_back(makePipe("pipe_pvc_z_15", "PVC Zone 15mm (1/2in)", "PVC", "Z",
                                 15.0, 15.8, 142.0, 100.0, 0.90, {0, 150, 0, 255}, 110));
    cat.pipes.push_back(makePipe("pipe_pvc_z_20", "PVC Zone 20mm (3/4in)", "PVC", "Z",
                                 20.0, 21.4, 145.0, 100.0, 1.30, {0, 180, 60, 255}, 120));
    cat.pipes.push_back(makePipe("pipe_pvc_z_25", "PVC Zone 25mm (1in)", "PVC", "Z",
                                 25.0, 26.6, 145.0, 100.0, 1.80, {60, 200, 80, 255}, 130));
    cat.pipes.push_back(makePipe("pipe_pvc_z_40", "PVC Zone 40mm (1-1/2in)", "PVC", "Z",
                                 40.0, 40.9, 147.0, 100.0, 3.20, {100, 220, 100, 255}, 140));

    // Zone Polyethylene pipes (Usage = L)
    cat.pipes.push_back(makePipe("pipe_ldp_l_15", "LDPE Lateral 15mm (1/2in)", "LDP", "L",
                                 15.0, 15.0, 137.2, 60.0, 0.65, {200, 100, 0, 255}, 210));
    cat.pipes.push_back(makePipe("pipe_ldp_l_20", "LDPE Lateral 20mm (3/4in)", "LDP", "L",
                                 20.0, 18.6, 138.0, 60.0, 0.95, {220, 130, 0, 255}, 220));
    cat.pipes.push_back(makePipe("pipe_ldp_l_25", "LDPE Lateral 25mm (1in)", "LDP", "L",
                                 25.0, 23.4, 140.0, 60.0, 1.35, {240, 160, 0, 255}, 230));
    cat.pipes.push_back(makePipe("pipe_ldp_l_32", "LDPE Lateral 32mm (1-1/4in)", "LDP", "L",
                                 32.0, 28.4, 140.0, 60.0, 1.90, {255, 190, 40, 255}, 240));

    // Control Valves
    {
        core::ValveCatalogItem v;
        v.base = makeBaseItem("valve_20mm", "3/4in (20mm) Electric Valve", "WH-V20", "REFV",
                              "Y", 24.00, 36.00, 10, "VALVE", {255, 0, 0, 255});
        v.inlet = makePort("THD", core::ConnectionGender::Female, "T", 20.0);
        v.outlet = makePort("THD", core::ConnectionGender::Female, "T", 20.0);
        v.headlossConstant = 0.45;
        v.headlossIndex = 1.90;
        v.headlossIntercept = 0.05;
        v.minFlowM3h = 0.1;
        v.maxFlowM3h = 5.0;
        cat.valves.push_back(v);
    }
    {
        core::ValveCatalogItem v;
        v.base = makeBaseItem("valve_25mm", "1in (25mm) Electric Valve", "WH-V25", "REFV",
                              "Y", 29.00, 44.00, 20, "VALVE", {220, 0, 0, 255});
        v.inlet = makePort("THD", core::ConnectionGender::Female, "T", 25.0);
        v.outlet = makePort("THD", core::ConnectionGender::Female, "T", 25.0);
        v.headlossConstant = 0.25;
        v.headlossIndex = 1.85;
        v.headlossIntercept = 0.02;
        v.minFlowM3h = 0.15;
        v.maxFlowM3h = 10.0;
        cat.valves.push_back(v);
    }

    // Nozzles
    {
        // Q = K * H^n; with n = 0.5 and +/-3.8% flow tolerance => 15.2% pressure variation.
        core::NozzleCatalogItem n;
        n.base = makeBaseItem("nozzle_16_9", "16/9 Nozzle", "WH-N169", "REFN",
                              "Y", 1.25, 2.00, 10, "", {0, 0, 0, 255});
        n.cov = 0.05;
        n.radiusEqA = 1.5;
        n.radiusEqB = 0.35;
        n.arcDeg = 360.0;
        n.flowConstant = 50.0;
        n.flowIndex = 0.5;
        n.minPressureM = 15.0;
        n.maxPressureM = 35.0;
        cat.nozzles.push_back(n);
    }
    {
        core::NozzleCatalogItem n;
        n.base = makeBaseItem("nozzle_4_9mm", "4.9mm Nozzle", "WH-N49", "REFN",
                              "Y", 2.10, 3.50, 20, "", {0, 0, 0, 255});
        n.cov = 0.04;
        n.radiusEqA = 2.5;
        n.radiusEqB = 0.38;
        n.arcDeg = 360.0;
        n.flowConstant = 95.0;
        n.flowIndex = 0.5;
        n.minPressureM = 20.0;
        n.maxPressureM = 45.0;
        cat.nozzles.push_back(n);
    }
    {
        // Q = K * H^n; with n = 0.5 and +/-3.2% flow tolerance => 12.8% pressure variation.
        core::NozzleCatalogItem n;
        n.base = makeBaseItem("nozzle_10_garden", "10 Garden Nozzle", "WH-N10G", "REFN",
                              "Y", 0.90, 1.50, 30, "", {0, 0, 0, 255});
        n.cov = 0.06;
        n.radiusEqA = 0.78;
        n.radiusEqB = 0.45;
        n.arcDeg = 90.0;
        n.flowConstant = 60.0;
        n.flowIndex = 0.5;
        n.minPressureM = 14.0;
        n.maxPressureM = 28.0;
        cat.nozzles.push_back(n);
    }

    // Outlets
    {
        core::OutletCatalogItem o;
        o.base = makeBaseItem("outlet_lawn_popup", "Lawn Pop-Up Sprinkler", "WH-OLP", "REFN",
                              "Y", 6.50, 10.50, 10, "POPUP", {0, 128, 255, 255});
        o.inlet = makePort("THD", core::ConnectionGender::Female, "T", 15.0);
        o.arcType = core::OutletArcType::Fixed;
        o.linkedNozzleIds = {"nozzle_16_9"};
        o.defaultNozzleId = "nozzle_16_9";
        o.defaultPressureM = 20.0;
        o.defaultFlowLh = 0.0;
        o.defaultArcDeg = 360.0;
        o.flowToleranceAbovePct = 3.8;
        o.flowToleranceBelowPct = 3.8;
        o.pressureToleranceAbovePct = 7.7444;
        o.pressureToleranceBelowPct = 7.4556;
        cat.outlets.push_back(o);
    }
    {
        core::OutletCatalogItem o;
        o.base = makeBaseItem("outlet_big_impact", "Big Impact Drive Sprinkler", "WH-OBI", "REFN",
                              "Y", 18.00, 29.00, 20, "IMPACT", {0, 100, 220, 255});
        o.inlet = makePort("THD", core::ConnectionGender::Female, "T", 20.0);
        o.arcType = core::OutletArcType::Fixed;
        o.linkedNozzleIds = {"nozzle_4_9mm"};
        o.defaultNozzleId = "nozzle_4_9mm";
        o.defaultPressureM = 30.0;
        o.defaultFlowLh = 0.0;
        o.defaultArcDeg = 360.0;
        o.flowToleranceAbovePct = 5.0;
        o.flowToleranceBelowPct = 5.0;
        o.pressureToleranceAbovePct = 10.25;
        o.pressureToleranceBelowPct = 9.75;
        cat.outlets.push_back(o);
    }
    {
        core::OutletCatalogItem o;
        o.base = makeBaseItem("outlet_garden_spray", "Garden Spray Sprinkler", "WH-OGS", "REFN",
                              "Y", 4.20, 6.80, 30, "SPRAY", {0, 160, 255, 255});
        o.inlet = makePort("THD", core::ConnectionGender::Female, "T", 15.0);
        o.arcType = core::OutletArcType::Variable;
        o.linkedNozzleIds = {"nozzle_10_garden"};
        o.defaultNozzleId = "nozzle_10_garden";
        o.defaultPressureM = 20.0;
        o.defaultFlowLh = 0.0;
        o.defaultArcDeg = 90.0;
        o.flowToleranceAbovePct = 3.2;
        o.flowToleranceBelowPct = 3.2;
        o.pressureToleranceAbovePct = 6.5024;
        o.pressureToleranceBelowPct = 6.2976;
        cat.outlets.push_back(o);
    }

    // Outlet Connector (Riser)
    {
        core::OutletConnectorCatalogItem r;
        r.base = makeBaseItem("riser_flex_swing_15", "1/2x1/2 Flexible Swing Joint", "WH-FSJ15",
                              "REFF", "Y", 2.40, 3.90, 10, "", {100, 100, 100, 255});
        r.inlet = makePort("THD", core::ConnectionGender::Male, "T", 15.0);
        r.outlet = makePort("THD", core::ConnectionGender::Male, "T", 15.0);
        r.heightAboveGroundM = 0.0;
        r.equivLengthDiameterMm = 15.0;
        r.hlEquivLengthM = 1.5;
        cat.outletConnectors.push_back(r);
    }

    // Fittings
    {
        core::LateralTakeOffCatalogItem lto;
        lto.base = makeBaseItem("lto_ldp_20_15", "LDP Lateral Take Off 20x15", "WH-LTO2015",
                                "REFF", "Y", 1.10, 1.80, 10, "", {128, 128, 128, 255});
        lto.majorPipeType = "LDP";
        lto.minorPort = makePort("BARB", core::ConnectionGender::Male, "B", 15.0);
        lto.minSubmainDiameterMm = 20.0;
        lto.lateralDiameterMm = 15.0;
        cat.lateralTakeOffs.push_back(lto);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_pvc_20_thd", "PVC Adapter 20mm SxM", "WH-CPL20",
                              "REFF", "Y", 0.75, 1.25, 10, "", {128, 128, 128, 255});
        c.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Male, "T", 20.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_ldp_25_thd", "LDP Adapter 25mm BxM", "WH-CPL25L",
                              "REFF", "Y", 0.95, 1.60, 20, "", {128, 128, 128, 255});
        c.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 25.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Male, "T", 25.0);
        cat.couplers.push_back(c);
    }
    {
        core::ElbowCatalogItem e;
        e.base = makeBaseItem("elb_pvc_20_90", "PVC 90deg Elbow 20mm", "WH-ELB20P",
                              "REFF", "Y", 0.85, 1.40, 10, "", {128, 128, 128, 255});
        e.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        e.minorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        e.bendAngleDeg = 90.0;
        cat.elbows.push_back(e);
    }
    {
        core::ElbowCatalogItem e;
        e.base = makeBaseItem("elb_ldp_15_90", "LDP 90deg Elbow 15mm", "WH-ELB15L",
                              "REFF", "Y", 0.65, 1.10, 20, "", {128, 128, 128, 255});
        e.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        e.minorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        e.bendAngleDeg = 90.0;
        cat.elbows.push_back(e);
    }
    {
        core::TeeCatalogItem t;
        t.base = makeBaseItem("tee_pvc_20", "PVC Tee 20mm", "WH-TEE20P",
                              "REFF", "Y", 1.15, 1.90, 10, "", {128, 128, 128, 255});
        t.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        t.minorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        cat.tees.push_back(t);
    }
    {
        core::TeeCatalogItem t;
        t.base = makeBaseItem("tee_ldp_20_15", "LDP Reducing Tee 20x15mm", "WH-TEE20L",
                              "REFF", "Y", 1.05, 1.75, 20, "", {128, 128, 128, 255});
        t.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 20.0);
        t.minorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        cat.tees.push_back(t);
    }
    // Additional mating fittings for AT-02 (L & Z) and DEC-17 Crosses
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_pvc_20_25thd", "PVC Adapter 20S x 25M", "WH-CPL2025",
                              "REFF", "Y", 0.90, 1.50, 30, "", {128, 128, 128, 255});
        c.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Male, "T", 25.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_pvc_15_25thd", "PVC Adapter 15S x 25M", "WH-CPL1525",
                              "REFF", "Y", 0.85, 1.40, 40, "", {128, 128, 128, 255});
        c.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Male, "T", 25.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_pvc_15_15thd_m", "PVC Adapter 15S x 15M", "WH-CPL15TM",
                              "REFF", "Y", 0.65, 1.10, 50, "", {128, 128, 128, 255});
        c.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Male, "T", 15.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_pvc_15_15thd_f", "PVC Adapter 15S x 15F", "WH-CPL15TF",
                              "REFF", "Y", 0.65, 1.10, 60, "", {128, 128, 128, 255});
        c.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Female, "T", 15.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_pvc_20_15", "PVC Reducer 20S x 15S", "WH-RED2015P",
                              "REFF", "Y", 0.70, 1.15, 70, "", {128, 128, 128, 255});
        c.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        c.minorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cap_pvc_15", "PVC End Cap 15S", "WH-CAP15P",
                              "REFF", "Y", 0.45, 0.75, 80, "", {128, 128, 128, 255});
        c.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_ldp_20_25thd", "LDP Adapter 20B x 25M", "WH-CPL2025L",
                              "REFF", "Y", 0.85, 1.45, 90, "", {128, 128, 128, 255});
        c.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 20.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Male, "T", 25.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_ldp_15_25thd", "LDP Adapter 15B x 25M", "WH-CPL1525L",
                              "REFF", "Y", 0.80, 1.35, 100, "", {128, 128, 128, 255});
        c.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Male, "T", 25.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_ldp_15_15thd_f", "LDP Adapter 15B x 15F", "WH-CPL15TFL",
                              "REFF", "Y", 0.60, 1.00, 110, "", {128, 128, 128, 255});
        c.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        c.minorPort = makePort("THD", core::ConnectionGender::Female, "T", 15.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cpl_ldp_20_15", "LDP Reducer 20B x 15B", "WH-RED2015L",
                              "REFF", "Y", 0.65, 1.10, 120, "", {128, 128, 128, 255});
        c.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 20.0);
        c.minorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        cat.couplers.push_back(c);
    }
    {
        core::CouplerCatalogItem c;
        c.base = makeBaseItem("cap_ldp_15", "LDP End Cap 15B", "WH-CAP15L",
                              "REFF", "Y", 0.40, 0.70, 130, "", {128, 128, 128, 255});
        c.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        cat.couplers.push_back(c);
    }
    // Mating nipples, bushes, and spigot/sleeve adapters for tees, risers, and two-tee crosses
    {
        auto addCpl = [&](const char* id, const char* desc, const char* wh,
                          double wholesale, double retail, int sortOrder,
                          core::ConnectionPort maj, core::ConnectionPort min) {
            core::CouplerCatalogItem c;
            c.base = makeBaseItem(id, desc, wh, "REFF", "Y", wholesale, retail,
                                  sortOrder, "", {128, 128, 128, 255});
            c.majorPort = std::move(maj);
            c.minorPort = std::move(min);
            cat.couplers.push_back(std::move(c));
        };
        addCpl("nip_pvc_15", "PVC Nipple 15S M x 15S M", "WH-NIP15P", 0.35, 0.60, 140,
               makePort("PVC", core::ConnectionGender::Male, "S", 15.0),
               makePort("PVC", core::ConnectionGender::Male, "S", 15.0));
        addCpl("nip_pvc_20", "PVC Nipple 20S M x 20S M", "WH-NIP20P", 0.40, 0.70, 150,
               makePort("PVC", core::ConnectionGender::Male, "S", 20.0),
               makePort("PVC", core::ConnectionGender::Male, "S", 20.0));
        addCpl("nip_pvc_25", "PVC Nipple 25S M x 25S M", "WH-NIP25P", 0.50, 0.85, 160,
               makePort("PVC", core::ConnectionGender::Male, "S", 25.0),
               makePort("PVC", core::ConnectionGender::Male, "S", 25.0));
        addCpl("bsh_pvc_20m_15f", "PVC Bush 20S M x 15S F", "WH-BSH20M15F", 0.55, 0.90, 170,
               makePort("PVC", core::ConnectionGender::Male, "S", 20.0),
               makePort("PVC", core::ConnectionGender::Female, "S", 15.0));
        addCpl("bsh_pvc_20f_15m", "PVC Bush 20S F x 15S M", "WH-BSH20F15M", 0.55, 0.90, 180,
               makePort("PVC", core::ConnectionGender::Female, "S", 20.0),
               makePort("PVC", core::ConnectionGender::Male, "S", 15.0));
        addCpl("bsh_pvc_25m_20f", "PVC Bush 25S M x 20S F", "WH-BSH25M20F", 0.65, 1.10, 190,
               makePort("PVC", core::ConnectionGender::Male, "S", 25.0),
               makePort("PVC", core::ConnectionGender::Female, "S", 20.0));
        addCpl("adp_pvc_15m_15tf", "PVC Spigot 15S M x 15T F", "WH-ADP15M15TF", 0.60, 1.00, 200,
               makePort("PVC", core::ConnectionGender::Male, "S", 15.0),
               makePort("THD", core::ConnectionGender::Female, "T", 15.0));
        addCpl("cpl_ldp_15_ff", "LDP Sleeve 15B F x 15B F", "WH-SLV15L", 0.35, 0.60, 210,
               makePort("LDP", core::ConnectionGender::Female, "B", 15.0),
               makePort("LDP", core::ConnectionGender::Female, "B", 15.0));
        addCpl("bsh_ldp_20m_15f", "LDP Reducer 20B M x 15B F", "WH-BSH20M15FL", 0.50, 0.85, 220,
               makePort("LDP", core::ConnectionGender::Male, "B", 20.0),
               makePort("LDP", core::ConnectionGender::Female, "B", 15.0));
        addCpl("adp_ldp_15f_15tf", "LDP Adapter 15B F x 15T F", "WH-ADP15F15TFL", 0.55, 0.95, 230,
               makePort("LDP", core::ConnectionGender::Female, "B", 15.0),
               makePort("THD", core::ConnectionGender::Female, "T", 15.0));
    }
    {
        core::ElbowCatalogItem e;
        e.base = makeBaseItem("elb_pvc_15_90", "PVC 90deg Elbow 15mm", "WH-ELB15P",
                              "REFF", "Y", 0.65, 1.10, 30, "", {128, 128, 128, 255});
        e.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        e.minorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        e.bendAngleDeg = 90.0;
        cat.elbows.push_back(e);
    }
    {
        core::TeeCatalogItem t;
        t.base = makeBaseItem("tee_pvc_15", "PVC Tee 15mm", "WH-TEE15P",
                              "REFF", "Y", 0.85, 1.40, 30, "", {128, 128, 128, 255});
        t.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        t.minorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        cat.tees.push_back(t);
    }
    {
        core::TeeCatalogItem t;
        t.base = makeBaseItem("tee_pvc_20_15", "PVC Reducing Tee 20x15mm", "WH-TEE2015P",
                              "REFF", "Y", 1.10, 1.80, 40, "", {128, 128, 128, 255});
        t.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        t.minorPort = makePort("PVC", core::ConnectionGender::Female, "S", 15.0);
        cat.tees.push_back(t);
    }
    {
        core::TeeCatalogItem t;
        t.base = makeBaseItem("tee_ldp_15", "LDP Tee 15mm", "WH-TEE15L",
                              "REFF", "Y", 0.75, 1.25, 50, "", {128, 128, 128, 255});
        t.majorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        t.minorPort = makePort("LDP", core::ConnectionGender::Male, "B", 15.0);
        cat.tees.push_back(t);
    }
    {
        core::CrossCatalogItem cr;
        cr.base = makeBaseItem("crs_pvc_25_20", "PVC Reducing Cross 25x20S", "WH-CRS2520P",
                               "REFF", "Y", 2.20, 3.60, 10, "", {128, 128, 128, 255});
        cr.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 25.0);
        cr.minorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        cat.crosses.push_back(cr);
    }
    {
        core::CrossCatalogItem cr;
        cr.base = makeBaseItem("crs_pvc_20", "PVC Cross 20S", "WH-CRS20P",
                               "REFF", "Y", 1.85, 3.00, 20, "", {128, 128, 128, 255});
        cr.majorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        cr.minorPort = makePort("PVC", core::ConnectionGender::Female, "S", 20.0);
        cat.crosses.push_back(cr);
    }

    // Pipe Fitting Matching Table
    {
        core::PipeFittingMatchEntry m;
        m.pipeType = "PVC";
        m.gender = core::ConnectionGender::Male;
        m.connectionType = "S";
        m.fittingType = "PVC";
        m.maxAngleDeg = 5.0;
        m.extraAllowancePct = 5.0;
        m.roundingM = 0.5;
        m.rollLengthM = 6.0;
        cat.pipeFittingMatches.push_back(m);
    }
    {
        core::PipeFittingMatchEntry m;
        m.pipeType = "LDP";
        m.gender = core::ConnectionGender::Female;
        m.connectionType = "B";
        m.fittingType = "LDP";
        m.maxAngleDeg = 15.0;
        m.extraAllowancePct = 5.0;
        m.roundingM = 1.0;
        m.rollLengthM = 100.0;
        cat.pipeFittingMatches.push_back(m);
    }

    // Supplier Multipliers
    for (const auto& [code, desc] : std::vector<std::pair<std::string, std::string>>{
             {"REFP", "Reference Pipe Supplier"},
             {"REFV", "Reference Valve Supplier"},
             {"REFN", "Reference Sprinkler Supplier"},
             {"REFF", "Reference Fittings Supplier"}}) {
        core::SupplierMultiplierEntry s;
        s.supplierCode = code;
        s.description = desc;
        s.basePrice = core::BasePriceType::Wholesale;
        s.multiplierA = 1.0;
        cat.supplierMultipliers.push_back(s);
    }

    return cat;
}

core::Project makeEmptyProject(core::UnitPreset preset) {
    core::Project p = core::Project::createNew(preset, core::DesignSize::Medium);
    p.metadata.projectName = "Empty Project";
    return p;
}

At01Result makeAt01SingleOutletProject(core::UnitPreset preset) {
    At01Result r;
    r.project = core::Project::createNew(preset, core::DesignSize::Medium);
    r.project.metadata.projectName =
        preset == core::UnitPreset::US ? "AT-01 Single Outlet (US)"
                                       : "AT-01 Single Outlet (Metric)";
    r.project.metadata.designDetails.title = "AT-01: Very Basic Single-Outlet System";
    r.project.catalog = makeReferenceTestCatalog();

    const bool isUs = (preset == core::UnitPreset::US);
    const double valveX = isUs ? 50.0 * kFeetToMeters : 15.0;
    const double outletX = isUs ? 100.0 * kFeetToMeters : 30.0;
    const double headM = isUs ? 42.0 * kPsiToMetersHead : 30.0;
    const double maxFlowLs = isUs ? 10.0 * kUsGpmToLitersPerSecond : 40.0 / 60.0;

    core::WaterSupplyEntity ws;
    ws.base = makeEntityBase(core::EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = headM;
    ws.staticHeadM = headM;
    ws.maxFlowLs = maxFlowLs;
    ws.symbolName = "WATER_SUPPLY";
    ws.symbolSize = 5;
    ws.color = {0, 0, 255, 255};
    r.waterSupplyId = r.project.addEntity(ws);

    core::ControlValveEntity cv;
    cv.base = makeEntityBase(core::EntityType::ControlValve);
    cv.position = {valveX, 0.0};
    cv.catalogValveId = "valve_20mm";
    cv.zoneName = "Zone no. 1";
    cv.downstreamPipeType = core::ZonePipeType::Z;
    cv.runTime = {1, 0};
    r.controlValveId = r.project.addEntity(cv);

    core::OutletEntity out;
    out.base = makeEntityBase(core::EntityType::Outlet);
    out.position = {outletX, 0.0};
    out.catalogOutletId = "outlet_lawn_popup";
    out.linkedNozzleId = "nozzle_16_9";
    out.targetPressureM = 20.0;
    out.flowLh = 50.0 * std::sqrt(20.0);
    out.arcDeg = 360.0;
    out.radiusM = 8.0;
    out.intensityMmh = 0.0;
    out.wettedRadius = core::WettedRadiusArc{8.0, 0.0, 360.0};
    r.outletId = r.project.addEntity(out);

    r.mainlinePipeId = addSimplePipe(r.project, r.waterSupplyId, r.controlValveId,
                                     core::PipeNetworkRole::Mainline);
    r.zonePipeId = addSimplePipe(r.project, r.controlValveId, r.outletId,
                                 core::PipeNetworkRole::Zone);

    return r;
}

At02Result makeAt02FourCornerTurfProject(core::UnitPreset preset,
                                        core::ZonePipeType zonePipeType) {
    At02Result r;
    r.project = core::Project::createNew(preset, core::DesignSize::Medium);
    r.project.metadata.projectName =
        preset == core::UnitPreset::US ? "AT-02 Four-Corner Turf (US)"
                                       : "AT-02 Four-Corner Turf (Metric)";
    r.project.metadata.designDetails.title = "AT-02: Simple Four-Corner Turf System";
    r.project.catalog = makeReferenceTestCatalog();
    r.project.workspace.defaultPipeLineWidth = 2.0;
    r.project.workspace.createWettedRadii = true;

    const bool isUs = (preset == core::UnitPreset::US);
    const double sideM = isUs ? 11.4 * kFeetToMeters : 3.5;
    const double midY = sideM * 0.5;
    const double wsX = isUs ? 32.8 * kFeetToMeters : 10.0;
    const double valveX = isUs ? 22.1 * kFeetToMeters : 6.75;
    const double wsHeadM = isUs ? 30.0 * kPsiToMetersHead : 21.0;
    const double wsFlowLs = isUs ? 10.0 * kUsGpmToLitersPerSecond : 40.0 / 60.0;
    const double targetPressureM = isUs ? 28.0 * kPsiToMetersHead : 20.0;
    const double symBaseM = isUs ? 1.5 * kFeetToMeters : 0.5;
    r.project.workspace.baseDatabaseSymbolSizeM = symBaseM;

    // Turf boundary rectangle
    core::GeometricPrimitiveEntity rect;
    rect.base = makeEntityBase(core::EntityType::GeometricPrimitive);
    rect.kind = core::GeometricPrimitiveKind::Rectangle;
    rect.points = {{0.0, 0.0}, {sideM, 0.0}, {sideM, sideM}, {0.0, sideM}};
    rect.closed = true;
    rect.color = {0, 128, 0, 255};
    rect.lineType = 1;
    rect.lineWidth = 1.0;
    r.rectangleId = r.project.addEntity(rect);

    // Water Supply
    core::WaterSupplyEntity ws;
    ws.base = makeEntityBase(core::EntityType::WaterSupply);
    ws.position = {wsX, midY};
    ws.name = "Water Supply";
    ws.headM = wsHeadM;
    ws.staticHeadM = wsHeadM;
    ws.maxFlowLs = wsFlowLs;
    ws.symbolName = "WATER_SUPPLY";
    ws.symbolSize = 5;
    ws.color = {0, 0, 255, 255};
    r.waterSupplyId = r.project.addEntity(ws);

    // Four corner Garden Spray Sprinklers with inward 90-degree wetted arcs
    auto addCornerOutlet = [&](core::Point2D pos, double startAngleDeg) {
        core::OutletEntity out;
        out.base = makeEntityBase(core::EntityType::Outlet);
        out.position = pos;
        out.catalogOutletId = "outlet_garden_spray";
        out.linkedNozzleId = "nozzle_10_garden";
        out.targetPressureM = targetPressureM;
        out.flowLh = 60.0 * std::sqrt(targetPressureM);
        out.arcDeg = 90.0;
        out.radiusM = 3.0;
        out.riserId = "riser_flex_swing_15";
        out.wettedRadius = core::WettedRadiusArc{3.0, startAngleDeg, 90.0};
        return r.project.addEntity(out);
    };

    r.outletBL = addCornerOutlet({0.0, 0.0}, 0.0);
    r.outletTL = addCornerOutlet({0.0, sideM}, 270.0);
    r.outletTR = addCornerOutlet({sideM, sideM}, 180.0);
    r.outletBR = addCornerOutlet({sideM, 0.0}, 90.0);

    // 3-pipe midpoint Hydraulic Junction
    core::HydraulicJunctionEntity jMid;
    jMid.base = makeEntityBase(core::EntityType::HydraulicJunction);
    jMid.position = {sideM, midY};
    jMid.permanent = false;
    jMid.symbolName = "JUNCTION";
    jMid.symbolSize = 5;
    jMid.color = {0, 0, 0, 255};
    r.midpointJunctionId = r.project.addEntity(jMid);

    // Control Valve "Zone no. 1"
    core::ControlValveEntity cv;
    cv.base = makeEntityBase(core::EntityType::ControlValve);
    cv.position = {valveX, midY};
    cv.catalogValveId = "valve_25mm";
    cv.zoneName = "Zone no. 1";
    cv.downstreamPipeType = zonePipeType;
    cv.runTime = {1, 0};
    r.controlValveId = r.project.addEntity(cv);

    // U-perimeter zone pipes split at midpoint junction + supply branch
    addSimplePipe(r.project, r.outletTL, r.outletTR, core::PipeNetworkRole::Zone, "", 2.0);
    addSimplePipe(r.project, r.midpointJunctionId, r.outletTR, core::PipeNetworkRole::Zone, "", 2.0);
    addSimplePipe(r.project, r.midpointJunctionId, r.outletBR, core::PipeNetworkRole::Zone, "", 2.0);
    addSimplePipe(r.project, r.outletBR, r.outletBL, core::PipeNetworkRole::Zone, "", 2.0);
    r.zoneFeedPipeId = addSimplePipe(r.project, r.controlValveId, r.midpointJunctionId,
                                     core::PipeNetworkRole::Zone, "", 2.0);
    r.mainlinePipeId = addSimplePipe(r.project, r.waterSupplyId, r.controlValveId,
                                     core::PipeNetworkRole::Mainline, "", 2.0);

    return r;
}

At03aResult makeAt03aUnconnectedOutletProject(core::UnitPreset preset) {
    At03aResult r;
    r.base = makeAt02FourCornerTurfProject(preset, core::ZonePipeType::L);

    core::OutletEntity extra;
    extra.base = makeEntityBase(core::EntityType::Outlet);
    extra.position = {5.0 * kFeetToMeters, 5.0 * kFeetToMeters};
    extra.catalogOutletId = "outlet_garden_spray";
    extra.linkedNozzleId = "nozzle_10_garden";
    extra.targetPressureM = 28.0 * kPsiToMetersHead;
    extra.flowLh = 60.0 * std::sqrt(extra.targetPressureM);
    extra.arcDeg = 90.0;
    extra.radiusM = 3.0;
    extra.riserId = "riser_flex_swing_15";
    extra.wettedRadius = core::WettedRadiusArc{3.0, 0.0, 90.0};
    r.unconnectedOutletId = r.base.project.addEntity(extra);

    return r;
}

At03bResult makeAt03bUnconnectedValveProject(core::UnitPreset preset) {
    At03bResult r;
    r.base = makeAt01SingleOutletProject(preset);
    r.base.project.entities.erase(r.base.mainlinePipeId);
    r.base.mainlinePipeId = core::kInvalidEntityId;
    return r;
}

At03cResult makeAt03cDirectOutletToSupplyProject(core::UnitPreset preset) {
    At03cResult r;
    r.project = core::Project::createNew(preset, core::DesignSize::Medium);
    r.project.metadata.projectName = "AT-03c Direct Outlet to Supply";
    r.project.catalog = makeReferenceTestCatalog();

    core::WaterSupplyEntity ws;
    ws.base = makeEntityBase(core::EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 10.0 * kUsGpmToLitersPerSecond;
    r.waterSupplyId = r.project.addEntity(ws);

    core::OutletEntity out;
    out.base = makeEntityBase(core::EntityType::Outlet);
    out.position = {20.0 * kFeetToMeters, 0.0};
    out.catalogOutletId = "outlet_lawn_popup";
    out.linkedNozzleId = "nozzle_16_9";
    out.targetPressureM = 20.0;
    out.flowLh = 50.0 * std::sqrt(20.0);
    out.arcDeg = 360.0;
    out.radiusM = 8.0;
    r.outletId = r.project.addEntity(out);

    r.pipeId = addSimplePipe(r.project, r.waterSupplyId, r.outletId,
                             core::PipeNetworkRole::Mainline);
    return r;
}

At01Result makeAt03dValveDeletionTargetProject(core::UnitPreset preset) {
    return makeAt01SingleOutletProject(preset);
}

core::Project makeProjectWithControlValves(int valveCount) {
    core::Project p = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Large);
    p.metadata.projectName = "Control Valve Limit Test";
    p.catalog = makeReferenceTestCatalog();

    core::WaterSupplyEntity ws;
    ws.base = makeEntityBase(core::EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = 40.0;
    ws.staticHeadM = 40.0;
    ws.maxFlowLs = 2.0;
    const core::EntityId wsId = p.addEntity(ws);

    // Build a valid daisy-chained mainline spine so every junction has degree <= 3
    // and the Water Supply has exactly 1 connected pipe.
    core::EntityId prevNodeId = wsId;
    for (int i = 1; i <= valveCount; ++i) {
        const double x = static_cast<double>(i) * 5.0;

        core::HydraulicJunctionEntity j;
        j.base = makeEntityBase(core::EntityType::HydraulicJunction);
        j.position = {x, 0.0};
        j.permanent = true;
        const core::EntityId jId = p.addEntity(j);

        addSimplePipe(p, prevNodeId, jId, core::PipeNetworkRole::Mainline);

        core::ControlValveEntity cv;
        cv.base = makeEntityBase(core::EntityType::ControlValve);
        cv.position = {x, 5.0};
        cv.catalogValveId = "valve_20mm";
        cv.zoneName = "Zone no. " + std::to_string(i);
        cv.downstreamPipeType = core::ZonePipeType::Z;
        cv.runTime = {0, 30};
        const core::EntityId cvId = p.addEntity(cv);

        addSimplePipe(p, jId, cvId, core::PipeNetworkRole::Mainline);

        core::OutletEntity out;
        out.base = makeEntityBase(core::EntityType::Outlet);
        out.position = {x, 12.0};
        out.catalogOutletId = "outlet_lawn_popup";
        out.linkedNozzleId = "nozzle_16_9";
        out.targetPressureM = 20.0;
        out.flowLh = 200.0;
        out.arcDeg = 360.0;
        out.radiusM = 5.0;
        const core::EntityId outId = p.addEntity(out);

        addSimplePipe(p, cvId, outId, core::PipeNetworkRole::Zone);
        prevNodeId = jId;
    }

    return p;
}

JunctionBoundaryResult makeProjectWithJunctionConnections(int pipeCount) {
    JunctionBoundaryResult r;
    r.project = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Medium);
    r.project.metadata.projectName = "Junction Connection Limit Test";
    r.project.catalog = makeReferenceTestCatalog();

    core::HydraulicJunctionEntity center;
    center.base = makeEntityBase(core::EntityType::HydraulicJunction);
    center.position = {10.0, 10.0};
    center.permanent = true;
    r.centerJunctionId = r.project.addEntity(center);

    for (int i = 0; i < pipeCount; ++i) {
        const double angle = (2.0 * std::numbers::pi * static_cast<double>(i)) /
                             static_cast<double>(pipeCount > 0 ? pipeCount : 1);
        core::HydraulicJunctionEntity outer;
        outer.base = makeEntityBase(core::EntityType::HydraulicJunction);
        outer.position = {10.0 + 5.0 * std::cos(angle), 10.0 + 5.0 * std::sin(angle)};
        outer.permanent = true;
        const core::EntityId outerId = r.project.addEntity(outer);

        addSimplePipe(r.project, r.centerJunctionId, outerId, core::PipeNetworkRole::Zone);
    }

    return r;
}

core::Project makeProjectWithIrrigationAreaVertices(int vertexCount) {
    core::Project p = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Medium);
    p.metadata.projectName = "Irrigation Area Vertex Limit Test";

    core::IrrigationAreaEntity area;
    area.base = makeEntityBase(core::EntityType::IrrigationArea);
    area.name = "Area 1";
    area.maxIntensityMmh = 25.0;
    area.requirementMode = core::WaterRequirementMode::Depth;
    area.requiredWaterValue = 0.01;
    area.vertices.reserve(static_cast<std::size_t>(vertexCount > 0 ? vertexCount : 0));

    for (int i = 0; i < vertexCount; ++i) {
        const double angle = (2.0 * std::numbers::pi * static_cast<double>(i)) /
                             static_cast<double>(vertexCount);
        area.vertices.push_back({20.0 + 10.0 * std::cos(angle),
                                 20.0 + 10.0 * std::sin(angle)});
    }
    p.addEntity(area);
    return p;
}

core::CatalogSnapshot makeCatalogWithSupplierCodes(int supplierCount) {
    core::CatalogSnapshot cat = makeReferenceTestCatalog();
    cat.supplierMultipliers.clear();
    cat.supplierMultipliers.reserve(static_cast<std::size_t>(supplierCount > 0 ? supplierCount : 0));
    for (int i = 0; i < supplierCount; ++i) {
        core::SupplierMultiplierEntry entry;
        entry.supplierCode = formatSupplierCode(i);
        entry.description = "Supplier " + std::to_string(i);
        entry.basePrice = core::BasePriceType::Wholesale;
        entry.multiplierA = 1.0;
        cat.supplierMultipliers.push_back(std::move(entry));
    }
    return cat;
}

PumpBoundaryResult makeProjectWithPumpConnections(int pipeCount) {
    PumpBoundaryResult r;
    r.project = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Medium);
    r.project.metadata.projectName = "Pump Connection Limit Test";
    r.project.catalog = makeReferenceTestCatalog();

    core::PumpCatalogItem pumpItem;
    pumpItem.base = makeBaseItem("pump_test", "Test Booster Pump", "WH-PMP1", "REFP",
                                 "Y", 350.0, 500.0, 10, "PUMP", {160, 0, 160, 255});
    pumpItem.inlet = makePort("THD", core::ConnectionGender::Female, "T", 25.0);
    pumpItem.outlet = makePort("THD", core::ConnectionGender::Female, "T", 25.0);
    pumpItem.curveA = -0.05;
    pumpItem.curveB = 0.0;
    pumpItem.curveC = 25.0;
    pumpItem.minFlowM3h = 0.1;
    pumpItem.maxFlowM3h = 15.0;
    r.project.catalog.pumps.push_back(pumpItem);

    core::PumpEntity pump;
    pump.base = makeEntityBase(core::EntityType::Pump);
    pump.position = {10.0, 0.0};
    pump.catalogPumpId = "pump_test";
    r.pumpId = r.project.addEntity(pump);

    for (int i = 0; i < pipeCount; ++i) {
        const double angle = (2.0 * std::numbers::pi * static_cast<double>(i)) /
                             static_cast<double>(pipeCount > 0 ? pipeCount : 1);
        core::HydraulicJunctionEntity j;
        j.base = makeEntityBase(core::EntityType::HydraulicJunction);
        j.position = {10.0 + 5.0 * std::cos(angle), 5.0 * std::sin(angle)};
        j.permanent = true;
        const core::EntityId jId = r.project.addEntity(j);

        addSimplePipe(r.project, jId, r.pumpId, core::PipeNetworkRole::Mainline);
    }

    return r;
}

DuplicatePipeResult makeProjectWithDuplicateParallelPipe() {
    DuplicatePipeResult r;
    r.project = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Medium);
    r.project.metadata.projectName = "Duplicate Parallel Pipe Test";
    r.project.catalog = makeReferenceTestCatalog();

    core::WaterSupplyEntity ws;
    ws.base = makeEntityBase(core::EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 0.66;
    r.nodeA = r.project.addEntity(ws);

    core::HydraulicJunctionEntity j;
    j.base = makeEntityBase(core::EntityType::HydraulicJunction);
    j.position = {10.0, 0.0};
    j.permanent = true;
    r.nodeB = r.project.addEntity(j);

    r.pipe1 = addSimplePipe(r.project, r.nodeA, r.nodeB, core::PipeNetworkRole::Mainline);
    r.pipe2 = addSimplePipe(r.project, r.nodeA, r.nodeB, core::PipeNetworkRole::Mainline);
    return r;
}

ValveUnderHeadResult makeProjectWithValveUnderHeadException() {
    ValveUnderHeadResult r;
    r.project = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Medium);
    r.project.metadata.projectName = "Valve Under Head Exception Test";
    r.project.catalog = makeReferenceTestCatalog();

    core::WaterSupplyEntity ws;
    ws.base = makeEntityBase(core::EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 0.66;
    const core::EntityId wsId = r.project.addEntity(ws);

    core::ControlValveEntity cv;
    cv.base = makeEntityBase(core::EntityType::ControlValve);
    cv.position = {15.0, 0.0};
    cv.catalogValveId = "valve_20mm";
    cv.zoneName = "Zone no. 1";
    cv.downstreamPipeType = core::ZonePipeType::Z;
    cv.runTime = {0, 45};
    r.valveId = r.project.addEntity(cv);

    core::OutletEntity out;
    out.base = makeEntityBase(core::EntityType::Outlet);
    out.position = {15.0, 0.0};  // Deliberately coincident with ControlValve
    out.catalogOutletId = "outlet_lawn_popup";
    out.linkedNozzleId = "nozzle_16_9";
    out.targetPressureM = 20.0;
    out.flowLh = 200.0;
    out.arcDeg = 360.0;
    out.radiusM = 8.0;
    r.outletId = r.project.addEntity(out);

    addSimplePipe(r.project, wsId, r.valveId, core::PipeNetworkRole::Mainline);
    addSimplePipe(r.project, r.valveId, r.outletId, core::PipeNetworkRole::Zone);
    return r;
}

core::Project makeProjectWithTwoCoincidentOutlets() {
    core::Project p = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Medium);
    p.metadata.projectName = "Two Coincident Outlets Test";
    p.catalog = makeReferenceTestCatalog();

    core::OutletEntity o1;
    o1.base = makeEntityBase(core::EntityType::Outlet);
    o1.position = {10.0, 10.0};
    o1.catalogOutletId = "outlet_lawn_popup";
    o1.linkedNozzleId = "nozzle_16_9";
    o1.targetPressureM = 20.0;
    o1.flowLh = 200.0;
    p.addEntity(o1);

    core::OutletEntity o2 = o1;
    p.addEntity(o2);
    return p;
}

core::Project makeProjectWithTwoWaterSupplies() {
    core::Project p = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Medium);
    p.metadata.projectName = "Two Water Supplies Invalid Test";
    p.catalog = makeReferenceTestCatalog();

    core::WaterSupplyEntity ws1;
    ws1.base = makeEntityBase(core::EntityType::WaterSupply);
    ws1.position = {0.0, 0.0};
    ws1.name = "Water Supply 1";
    ws1.headM = 30.0;
    ws1.staticHeadM = 30.0;
    ws1.maxFlowLs = 0.66;
    p.addEntity(ws1);

    core::WaterSupplyEntity ws2 = ws1;
    ws2.position = {10.0, 0.0};
    ws2.name = "Water Supply 2";
    p.addEntity(ws2);

    return p;
}

core::CatalogSnapshot makeCatalogWithAssemblyCycle() {
    core::CatalogSnapshot cat = makeReferenceTestCatalog();

    core::MiscellaneousCatalogItem a;
    a.base = makeBaseItem("asm_cycle_a", "Cyclic Assembly A", "WH-ASMA", "REFF",
                          "Y", 10.0, 15.0, 100, "", {0, 0, 0, 255});
    a.base.isAssembly = true;
    a.base.assemblyMembers.push_back({core::CatalogGroup::Miscellaneous, "asm_cycle_b", 1.0, std::nullopt});

    core::MiscellaneousCatalogItem b;
    b.base = makeBaseItem("asm_cycle_b", "Cyclic Assembly B", "WH-ASMB", "REFF",
                          "Y", 12.0, 18.0, 110, "", {0, 0, 0, 255});
    b.base.isAssembly = true;
    b.base.assemblyMembers.push_back({core::CatalogGroup::Miscellaneous, "asm_cycle_a", 1.0, std::nullopt});

    cat.miscellaneous.push_back(a);
    cat.miscellaneous.push_back(b);
    return cat;
}

core::CatalogSnapshot makeCatalogWithOutletAssemblyTwoOutlets() {
    core::CatalogSnapshot cat = makeReferenceTestCatalog();

    core::OutletCatalogItem asmOutlet;
    asmOutlet.base = makeBaseItem("outlet_asm_two", "Double Outlet Assembly", "WH-OA2", "REFN",
                                  "Y", 15.0, 24.0, 100, "SPRAY", {0, 128, 255, 255});
    asmOutlet.base.isAssembly = true;
    asmOutlet.base.assemblyMembers.push_back(
        {core::CatalogGroup::Outlets, "outlet_lawn_popup", 1.0, std::nullopt});
    asmOutlet.base.assemblyMembers.push_back(
        {core::CatalogGroup::Outlets, "outlet_garden_spray", 1.0, std::nullopt});
    asmOutlet.inlet = makePort("THD", core::ConnectionGender::Female, "T", 15.0);
    asmOutlet.defaultNozzleId = "nozzle_16_9";
    asmOutlet.linkedNozzleIds = {"nozzle_16_9"};
    asmOutlet.defaultPressureM = 20.0;
    cat.outlets.push_back(asmOutlet);
    return cat;
}

core::CatalogSnapshot makeCatalogWithForbiddenAssembly(core::CatalogGroup forbiddenGroup) {
    core::CatalogSnapshot cat = makeReferenceTestCatalog();
    core::AssemblyMember dummyMember{core::CatalogGroup::Miscellaneous, "misc_dummy", 1.0, std::nullopt};

    core::MiscellaneousCatalogItem dummy;
    dummy.base = makeBaseItem("misc_dummy", "Dummy Part", "WH-DMY", "REFF",
                              "Y", 1.0, 2.0, 1, "", {0, 0, 0, 255});
    cat.miscellaneous.push_back(dummy);

    switch (forbiddenGroup) {
        case core::CatalogGroup::Pipes: {
            core::PipeCatalogItem p = makePipe("pipe_asm_bad", "Bad Pipe Assembly", "PVC", "Z",
                                               20.0, 21.4, 145.0, 100.0, 2.0, {0, 0, 0, 255}, 999);
            p.base.isAssembly = true;
            p.base.assemblyMembers.push_back(dummyMember);
            cat.pipes.push_back(p);
            break;
        }
        case core::CatalogGroup::Wires: {
            core::WireCatalogItem w;
            w.base = makeBaseItem("wire_asm_bad", "Bad Wire Assembly", "WH-WBAD", "REFF",
                                  "Y", 1.0, 2.0, 999, "", {0, 0, 0, 255});
            w.wireType = "CU";
            w.nominalSize = 1.5;
            w.base.isAssembly = true;
            w.base.assemblyMembers.push_back(dummyMember);
            cat.wires.push_back(w);
            break;
        }
        case core::CatalogGroup::Nozzles: {
            core::NozzleCatalogItem n;
            n.base = makeBaseItem("nozzle_asm_bad", "Bad Nozzle Assembly", "WH-NBAD", "REFN",
                                  "Y", 1.0, 2.0, 999, "", {0, 0, 0, 255});
            n.flowConstant = 10.0;
            n.flowIndex = 0.5;
            n.base.isAssembly = true;
            n.base.assemblyMembers.push_back(dummyMember);
            cat.nozzles.push_back(n);
            break;
        }
        default:
            break;
    }

    return cat;
}

core::Project makeProjectWithUserLayers() {
    core::Project p = core::Project::createNew(core::UnitPreset::Metric, core::DesignSize::Medium);
    p.metadata.projectName = "User Layer Deletion Test";

    core::Layer emptyLayer;
    emptyLayer.name = "USER_EMPTY";
    emptyLayer.isBuiltIn = false;
    p.layers.push_back(emptyLayer);

    core::Layer occupiedLayer;
    occupiedLayer.name = "USER_OCCUPIED";
    occupiedLayer.isBuiltIn = false;
    p.layers.push_back(occupiedLayer);

    core::GeometricPrimitiveEntity g;
    g.base = makeEntityBase(core::EntityType::GeometricPrimitive, "USER_OCCUPIED");
    g.kind = core::GeometricPrimitiveKind::Point;
    g.points = {{1.0, 2.0}};
    p.addEntity(g);

    return p;
}

}  // namespace irrigation::fixtures
