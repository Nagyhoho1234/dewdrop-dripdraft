// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/catalog_store.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "utf8_text.hpp"

namespace irrigation::core {

namespace {

// ---------- Group dispatch helpers ----------

struct CatalogKey {
    CatalogGroup group;
    CatalogItemId id;

    bool operator==(const CatalogKey& other) const = default;
};

struct CatalogKeyHash {
    std::size_t operator()(const CatalogKey& k) const noexcept {
        const std::size_t h1 = std::hash<int>{}(static_cast<int>(k.group));
        const std::size_t h2 = std::hash<std::string>{}(k.id);
        return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
    }
};

template <typename Fn>
void forEachGroupMut(CatalogSnapshot& catalog, Fn&& fn) {
    fn(CatalogGroup::Pipes, catalog.pipes);
    fn(CatalogGroup::Tapes, catalog.tapes);
    fn(CatalogGroup::Valves, catalog.valves);
    fn(CatalogGroup::OtherHydraulics, catalog.otherHydraulics);
    fn(CatalogGroup::Pumps, catalog.pumps);
    fn(CatalogGroup::Outlets, catalog.outlets);
    fn(CatalogGroup::Nozzles, catalog.nozzles);
    fn(CatalogGroup::OutletConnectors, catalog.outletConnectors);
    fn(CatalogGroup::LateralTakeOffs, catalog.lateralTakeOffs);
    fn(CatalogGroup::Couplers, catalog.couplers);
    fn(CatalogGroup::Elbows, catalog.elbows);
    fn(CatalogGroup::Tees, catalog.tees);
    fn(CatalogGroup::Crosses, catalog.crosses);
    fn(CatalogGroup::Wires, catalog.wires);
    fn(CatalogGroup::Controllers, catalog.controllers);
    fn(CatalogGroup::Lights, catalog.lights);
    fn(CatalogGroup::OtherElectrics, catalog.otherElectrics);
    fn(CatalogGroup::Miscellaneous, catalog.miscellaneous);
}

template <typename Fn>
void forEachGroupConst(const CatalogSnapshot& catalog, Fn&& fn) {
    fn(CatalogGroup::Pipes, catalog.pipes);
    fn(CatalogGroup::Tapes, catalog.tapes);
    fn(CatalogGroup::Valves, catalog.valves);
    fn(CatalogGroup::OtherHydraulics, catalog.otherHydraulics);
    fn(CatalogGroup::Pumps, catalog.pumps);
    fn(CatalogGroup::Outlets, catalog.outlets);
    fn(CatalogGroup::Nozzles, catalog.nozzles);
    fn(CatalogGroup::OutletConnectors, catalog.outletConnectors);
    fn(CatalogGroup::LateralTakeOffs, catalog.lateralTakeOffs);
    fn(CatalogGroup::Couplers, catalog.couplers);
    fn(CatalogGroup::Elbows, catalog.elbows);
    fn(CatalogGroup::Tees, catalog.tees);
    fn(CatalogGroup::Crosses, catalog.crosses);
    fn(CatalogGroup::Wires, catalog.wires);
    fn(CatalogGroup::Controllers, catalog.controllers);
    fn(CatalogGroup::Lights, catalog.lights);
    fn(CatalogGroup::OtherElectrics, catalog.otherElectrics);
    fn(CatalogGroup::Miscellaneous, catalog.miscellaneous);
}

std::string duplicateKey(const CatalogItemBase& base) {
    std::string key;
    key.reserve(base.description.size() + 1 + base.warehouseCode.size());
    key.append(base.description);
    key.push_back('\0');
    key.append(base.warehouseCode);
    return key;
}

std::unordered_set<CatalogItemId> collectAllIds(const CatalogSnapshot& catalog) {
    std::unordered_set<CatalogItemId> ids;
    forEachGroupConst(catalog, [&](CatalogGroup, const auto& vec) {
        for (const auto& item : vec) {
            ids.insert(item.base.id);
        }
    });
    return ids;
}

CatalogItemId generateUniqueId(const CatalogItemId& preferred,
                               std::unordered_set<CatalogItemId>& usedIds) {
    const CatalogItemId base = preferred.empty() ? std::string("ITEM") : preferred;
    if (!usedIds.contains(base)) {
        usedIds.insert(base);
        return base;
    }
    for (int n = 1;; ++n) {
        CatalogItemId cand = base + "_" + std::to_string(n);
        if (!usedIds.contains(cand)) {
            usedIds.insert(cand);
            return cand;
        }
    }
}

std::unordered_set<std::string> collectDescriptionsInGroup(
    const CatalogSnapshot& catalog,
    CatalogGroup targetGroup) {
    std::unordered_set<std::string> descs;
    forEachGroupConst(catalog, [&](CatalogGroup g, const auto& vec) {
        if (g != targetGroup) {
            return;
        }
        for (const auto& item : vec) {
            descs.insert(item.base.description);
        }
    });
    return descs;
}

std::string makeUniqueDescription(const std::string& original,
                                  const std::unordered_set<std::string>& existing) {
    std::string candidate = original + "~";
    while (existing.contains(candidate)) {
        candidate.push_back('~');
    }
    // Respect catalog description length cap (40 code points, never split a UTF-8 sequence).
    constexpr std::size_t kMaxChars = 40;
    if (utf8::codePointCount(candidate) > kMaxChars) {
        std::size_t tildes = 0;
        for (auto it = candidate.rbegin(); it != candidate.rend() && *it == '~'; ++it) {
            ++tildes;
        }
        for (;;) {
            const std::size_t maxPrefix = (tildes < kMaxChars) ? (kMaxChars - tildes) : 0;
            candidate = utf8::truncateUtf8(original, maxPrefix) + std::string(tildes, '~');
            if (!existing.contains(candidate) || maxPrefix == 0) {
                break;
            }
            ++tildes;
        }
    }
    return candidate;
}

bool trimInPlace(std::string& s) {
    const auto isWs = [](unsigned char c) { return std::isspace(c) != 0; };
    const auto first = std::find_if_not(s.begin(), s.end(), isWs);
    if (first == s.end()) {
        if (s.empty()) {
            return false;
        }
        s.clear();
        return true;
    }
    const auto last = std::find_if_not(s.rbegin(), s.rend(), isWs).base();
    if (first == s.begin() && last == s.end()) {
        return false;
    }
    s.assign(first, last);
    return true;
}

ConnectionPort makePort(std::string code,
                        ConnectionGender gender,
                        std::string connType,
                        double nomDiaMm) {
    ConnectionPort p;
    p.matchingCode = std::move(code);
    p.gender = gender;
    p.connectionType = std::move(connType);
    p.nominalDiameterMm = nomDiaMm;
    return p;
}

CatalogItemBase makeBase(std::string id,
                         std::string desc,
                         std::string warehouse,
                         std::string usage,
                         double wholesale,
                         double retail,
                         int sortOrder,
                         ColorRgba color,
                         std::string symbol = "") {
    CatalogItemBase b;
    b.id = std::move(id);
    b.description = std::move(desc);
    b.warehouseCode = std::move(warehouse);
    b.supplierCode = "REF1";
    b.label = b.description;
    b.usageCode = std::move(usage);
    b.wholesaleCost = wholesale;
    b.retailPrice = retail;
    b.sortOrder = sortOrder;
    b.visual.plottingColor = color;
    b.visual.plottingSymbol = std::move(symbol);
    b.visual.symbolSize = 5;
    b.visual.plottingLineType = 1;
    return b;
}

// ---------- Deep-clone helper for copyPasteComponent ----------

CatalogItemBase* findItemBaseMut(CatalogSnapshot& catalog,
                                 CatalogGroup group,
                                 const CatalogItemId& id) {
    CatalogItemBase* found = nullptr;
    forEachGroupMut(catalog, [&](CatalogGroup g, auto& vec) {
        if (g != group || found != nullptr) {
            return;
        }
        for (auto& item : vec) {
            if (item.base.id == id) {
                found = &item.base;
                return;
            }
        }
    });
    return found;
}

Result<CatalogItemId> cloneComponentImpl(
    CatalogSnapshot& catalog,
    CatalogGroup group,
    const CatalogItemId& sourceId,
    std::unordered_set<CatalogItemId>& usedIds,
    std::unordered_map<CatalogKey, CatalogItemId, CatalogKeyHash>& memo,
    std::unordered_set<CatalogKey, CatalogKeyHash>& active) {
    const CatalogKey srcKey{group, sourceId};
    if (auto mit = memo.find(srcKey); mit != memo.end()) {
        return Result<CatalogItemId>::success(mit->second);
    }
    if (active.contains(srcKey)) {
        return Result<CatalogItemId>::failure(
            ErrorCode::TopologicalViolation,
            "Cyclic assembly reference encountered while cloning item '" + sourceId + "'.");
    }

    // Locate and copy the source item before mutating any vector.
    bool found = false;
    std::vector<AssemblyMember> sourceMembers;
    std::vector<CatalogItemId> sourceLinkedNozzles;
    CatalogItemId sourceDefaultNozzle;
    bool isOutlet = (group == CatalogGroup::Outlets);
    bool isAssembly = false;

    forEachGroupConst(catalog, [&](CatalogGroup g, const auto& vec) {
        if (g != group || found) {
            return;
        }
        for (const auto& item : vec) {
            if (item.base.id == sourceId) {
                found = true;
                sourceMembers = item.base.assemblyMembers;
                isAssembly = item.base.isAssembly;
                if constexpr (std::is_same_v<std::decay_t<decltype(item)>, OutletCatalogItem>) {
                    sourceLinkedNozzles = item.linkedNozzleIds;
                    sourceDefaultNozzle = item.defaultNozzleId;
                }
                return;
            }
        }
    });

    if (!found) {
        return Result<CatalogItemId>::failure(
            ErrorCode::NotFound,
            "Catalog item not found for copy/paste: " + sourceId);
    }

    active.insert(srcKey);

    // Clone linked nozzles for Outlets (DEC-16: unique catalog IDs).
    std::unordered_map<CatalogItemId, CatalogItemId> nozzleRemap;
    if (isOutlet) {
        auto cloneNozzleIfPresent = [&](const CatalogItemId& nzId) -> Status {
            if (nzId.empty() || nozzleRemap.contains(nzId)) {
                return Status::success();
            }
            const CatalogKey nzKey{CatalogGroup::Nozzles, nzId};
            if (findItemBaseMut(catalog, CatalogGroup::Nozzles, nzId) == nullptr) {
                return Status::success();
            }
            auto clonedNz = cloneComponentImpl(catalog, CatalogGroup::Nozzles, nzId,
                                               usedIds, memo, active);
            if (!clonedNz.ok()) {
                return Status::failure(clonedNz.error, clonedNz.message);
            }
            nozzleRemap[nzId] = *clonedNz.value;
            return Status::success();
        };

        for (const auto& nzId : sourceLinkedNozzles) {
            auto st = cloneNozzleIfPresent(nzId);
            if (!st.ok()) {
                active.erase(srcKey);
                return Result<CatalogItemId>::failure(st.error, st.message);
            }
        }
        if (!sourceDefaultNozzle.empty()) {
            auto st = cloneNozzleIfPresent(sourceDefaultNozzle);
            if (!st.ok()) {
                active.erase(srcKey);
                return Result<CatalogItemId>::failure(st.error, st.message);
            }
        }
    }

    // Clone referenced assembly members recursively.
    std::vector<AssemblyMember> newMembers = sourceMembers;
    if (isAssembly) {
        for (auto& member : newMembers) {
            if (findItemBaseMut(catalog, member.group, member.itemId) == nullptr) {
                continue;
            }
            auto clonedMember = cloneComponentImpl(catalog, member.group, member.itemId,
                                                   usedIds, memo, active);
            if (!clonedMember.ok()) {
                active.erase(srcKey);
                return Result<CatalogItemId>::failure(clonedMember.error,
                                                      clonedMember.message);
            }
            member.itemId = *clonedMember.value;
        }
    }

    active.erase(srcKey);

    const auto existingDescs = collectDescriptionsInGroup(catalog, group);
    const CatalogItemId newId = generateUniqueId(sourceId + "_COPY", usedIds);
    memo[srcKey] = newId;

    forEachGroupMut(catalog, [&](CatalogGroup g, auto& vec) {
        if (g != group) {
            return;
        }
        for (const auto& item : vec) {
            if (item.base.id == sourceId) {
                auto copy = item;
                copy.base.id = newId;
                copy.base.description = makeUniqueDescription(copy.base.description, existingDescs);
                copy.base.assemblyMembers = std::move(newMembers);
                if constexpr (std::is_same_v<std::decay_t<decltype(copy)>, OutletCatalogItem>) {
                    for (auto& nzId : copy.linkedNozzleIds) {
                        if (auto it = nozzleRemap.find(nzId); it != nozzleRemap.end()) {
                            nzId = it->second;
                        }
                    }
                    if (auto it = nozzleRemap.find(copy.defaultNozzleId);
                        it != nozzleRemap.end()) {
                        copy.defaultNozzleId = it->second;
                    }
                }
                vec.push_back(std::move(copy));
                return;
            }
        }
    });

    return Result<CatalogItemId>::success(newId);
}

// ---------- CatalogManager implementation ----------

class CatalogManager final : public ICatalogManager {
public:
    CatalogSnapshot createReferenceTestCatalog() const override {
        CatalogSnapshot cat;
        cat.workingCatalogPath = "reference_test_catalog.irrcat";
        cat.workingCatalogTimestampIso = "2026-01-01T00:00:00Z";

        // Supplier multiplier table
        SupplierMultiplierEntry sup;
        sup.supplierCode = "REF1";
        sup.description = "Reference Test Supplier";
        sup.basePrice = BasePriceType::Wholesale;
        sup.multiplierA = 1.0;
        cat.supplierMultipliers.push_back(sup);

        // Pipe fitting matching entries (ordered by pipeType to match SQLite ORDER BY pipe_type)
        PipeFittingMatchEntry pfmLdp;
        pfmLdp.pipeType = "LDP";
        pfmLdp.gender = ConnectionGender::Female;
        pfmLdp.connectionType = "B";
        pfmLdp.fittingType = "LDP";
        pfmLdp.maxAngleDeg = 15.0;
        pfmLdp.extraAllowancePct = 5.0;
        pfmLdp.roundingM = 0.5;
        pfmLdp.rollLengthM = 100.0;
        cat.pipeFittingMatches.push_back(pfmLdp);

        PipeFittingMatchEntry pfmPvc;
        pfmPvc.pipeType = "PVC";
        pfmPvc.gender = ConnectionGender::Male;
        pfmPvc.connectionType = "S";
        pfmPvc.fittingType = "PVC";
        pfmPvc.maxAngleDeg = 5.0;
        pfmPvc.extraAllowancePct = 2.0;
        pfmPvc.roundingM = 0.1;
        pfmPvc.rollLengthM = 6.0;
        cat.pipeFittingMatches.push_back(pfmPvc);

        // Pipes: enabled M (PVC), Z (PVC), L (LDP) from 15 mm (1/2") to 100 mm (4")
        struct PipeSpec {
            const char* labelInch;
            double nomMm;
            double pvcActualMm;
            double ldpActualMm;
            double cVal;  // Strictly within [137.2, 148.0]
            double pvcAllowM;
            double ldpAllowM;
            double costM;
            ColorRgba color;
        };
        const std::array<PipeSpec, 9> kSpecs = {{
            {"1/2\"", 15.0, 16.0, 15.0, 137.2, 120.0, 40.0, 1.10, {0, 102, 204, 255}},
            {"3/4\"", 20.0, 21.0, 18.0, 138.8, 120.0, 40.0, 1.45, {0, 153, 76, 255}},
            {"1\"", 25.0, 27.0, 22.6, 140.0, 120.0, 40.0, 1.90, {204, 102, 0, 255}},
            {"1-1/4\"", 32.0, 35.0, 28.8, 141.2, 120.0, 40.0, 2.55, {153, 51, 204, 255}},
            {"1-1/2\"", 40.0, 41.0, 35.2, 143.0, 120.0, 40.0, 3.20, {204, 0, 102, 255}},
            {"2\"", 50.0, 52.0, 44.0, 144.4, 120.0, 40.0, 4.40, {0, 153, 153, 255}},
            {"2-1/2\"", 65.0, 65.0, 56.0, 146.0, 120.0, 40.0, 6.10, {102, 102, 0, 255}},
            {"3\"", 80.0, 79.0, 68.0, 147.2, 120.0, 40.0, 8.20, {128, 0, 0, 255}},
            {"4\"", 100.0, 102.0, 88.0, 148.0, 120.0, 40.0, 12.50, {51, 51, 153, 255}},
        }};

        int sortIdx = 10;
        for (const auto& sp : kSpecs) {
            const std::string sz = std::to_string(static_cast<int>(sp.nomMm));
            // M (Mainline PVC)
            {
                PipeCatalogItem p;
                p.base = makeBase("PIPE-PVC-M-" + sz,
                                  std::string(sp.labelInch) + " (" + sz + " mm) PVC M",
                                  "PVCM" + sz, "M", sp.costM, sp.costM * 1.35, sortIdx++,
                                  sp.color);
                p.pipeType = "PVC";
                p.nominalDiameterMm = sp.nomMm;
                p.actualDiameterMm = sp.pvcActualMm;
                p.roughnessC = sp.cVal;
                p.allowablePressureM = sp.pvcAllowM;
                p.priceBasis = PriceBasis::PerLength;
                cat.pipes.push_back(std::move(p));
            }
            // Z (Zone PVC)
            {
                PipeCatalogItem p;
                p.base = makeBase("PIPE-PVC-Z-" + sz,
                                  std::string(sp.labelInch) + " (" + sz + " mm) PVC Z",
                                  "PVCZ" + sz, "Z", sp.costM * 0.95, sp.costM * 1.30, sortIdx++,
                                  sp.color);
                p.pipeType = "PVC";
                p.nominalDiameterMm = sp.nomMm;
                p.actualDiameterMm = sp.pvcActualMm;
                p.roughnessC = sp.cVal;
                p.allowablePressureM = sp.pvcAllowM;
                p.priceBasis = PriceBasis::PerLength;
                cat.pipes.push_back(std::move(p));
            }
            // L (Zone PE/LDPE)
            {
                PipeCatalogItem p;
                p.base = makeBase("PIPE-LDP-L-" + sz,
                                  std::string(sp.labelInch) + " (" + sz + " mm) LDP L",
                                  "LDPL" + sz, "L", sp.costM * 0.80, sp.costM * 1.15, sortIdx++,
                                  sp.color);
                p.pipeType = "LDP";
                p.nominalDiameterMm = sp.nomMm;
                p.actualDiameterMm = sp.ldpActualMm;
                p.roughnessC = sp.cVal;
                p.allowablePressureM = sp.ldpAllowM;
                p.priceBasis = PriceBasis::PerLength;
                cat.pipes.push_back(std::move(p));
            }
        }

        // Control Valves
        {
            ValveCatalogItem v;
            v.base = makeBase("VLV-20-EL", "3/4\" (20 mm) Electric Valve", "VLV20", "Y",
                              22.0, 34.0, 100, {220, 40, 40, 255}, "VALVE");
            v.inlet = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            v.outlet = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            v.headlossConstant = 0.08;
            v.headlossIndex = 1.9;
            v.headlossIntercept = 0.20;
            v.minFlowM3h = 0.1;
            v.maxFlowM3h = 10.0;
            cat.valves.push_back(std::move(v));
        }
        {
            ValveCatalogItem v;
            v.base = makeBase("VLV-25-EL", "1\" (25 mm) Electric Valve", "VLV25", "Y",
                              26.0, 40.0, 110, {200, 30, 30, 255}, "VALVE");
            v.inlet = makePort("PVC", ConnectionGender::Female, "S", 25.0);
            v.outlet = makePort("PVC", ConnectionGender::Female, "S", 25.0);
            v.headlossConstant = 0.05;
            v.headlossIndex = 1.9;
            v.headlossIntercept = 0.15;
            v.minFlowM3h = 0.2;
            v.maxFlowM3h = 15.0;
            cat.valves.push_back(std::move(v));
        }

        // M13 Reference Tape (FQHelp §3.8.2 Fig 3-8: Eurodrip 1.7 L/h @ 0.4 m spacing)
        {
            TapeCatalogItem tp;
            tp.base = makeBase("tape_eurodrip_16", "Eurodrip 1.7l/h at 0.4m spacing",
                               "euro1.7", "L", 0.35, 0.60, 190, {220, 180, 0, 255});
            tp.pipeType = "LDP";
            tp.cov = 0.0;
            tp.nominalDiameterMm = 16.0;
            tp.actualDiameterMm = 13.8;
            tp.roughnessC = 140.0;
            tp.allowablePressureM = 85.0;
            tp.defaultInletPressureM = 10.0;
            tp.minPressureM = 5.0;
            tp.maxPressureM = 45.0;
            tp.zonePressureTolAbovePct = 10.0;
            tp.zonePressureTolBelowPct = 10.0;
            tp.nominalSdrLphPer100m = 425.0;
            tp.useIterationMethod = true;
            tp.emitterConstantK = 0.469;
            tp.emitterIndexN = 0.56;
            tp.emitterBarbFactorKd = 0.5;
            tp.emitterSpacingM = 0.4;
            tp.priceBasis = PriceBasis::PerLength;
            cat.tapes.push_back(std::move(tp));
        }

        // Nozzles (DEC-16: unique catalog IDs)
        {
            // Lawn Pop-Up 16/9 Nozzle (n = 0.5 -> delta_Q = +/-3.8% => 15.2% allowable dP)
            NozzleCatalogItem nz;
            nz.base = makeBase("NZ-16-9", "16/9 Nozzle", "NZ169", "Y", 1.20, 2.00, 200,
                               {0, 128, 255, 255});
            nz.cov = 0.0;
            nz.radiusEqA = 6.0;
            nz.radiusEqB = 0.15;
            nz.arcDeg = 360.0;
            nz.flowConstant = 130.0;
            nz.flowIndex = 0.5;
            nz.minPressureM = 14.0;
            nz.maxPressureM = 35.0;
            cat.nozzles.push_back(std::move(nz));
        }
        {
            // Big Impact Drive 4.9 mm Nozzle
            NozzleCatalogItem nz;
            nz.base = makeBase("NZ-49MM", "4.9 mm Nozzle", "NZ49", "Y", 2.50, 4.00, 210,
                               {0, 100, 200, 255});
            nz.cov = 0.0;
            nz.radiusEqA = 10.0;
            nz.radiusEqB = 0.15;
            nz.arcDeg = 360.0;
            nz.flowConstant = 280.0;
            nz.flowIndex = 0.5;
            nz.minPressureM = 20.0;
            nz.maxPressureM = 45.0;
            cat.nozzles.push_back(std::move(nz));
        }
        {
            // 10 Garden Nozzle for Matched part-circle body:
            // Validator REQ-DOM-021 requires arcDeg == 360 for Matched outlet nozzles.
            // Q_360(20 m) = 214.6625258 * sqrt(20) = 960 L/h => Q_90 = 240 L/h = 4.0 L/min.
            // 4 * Q_outlet = 16.0 L/min <= 40 L/min (10 gpm).
            // R(20 m) = 2.2336 * 20^0.15 ~= 3.5 m.
            NozzleCatalogItem nz;
            nz.base = makeBase("NZ-10GARDEN", "10 Garden Nozzle", "NZ10G", "Y", 0.90, 1.50,
                               220, {0, 180, 120, 255});
            nz.cov = 0.0;
            nz.radiusEqA = 2.2336;
            nz.radiusEqB = 0.15;
            nz.arcDeg = 360.0;
            nz.flowConstant = 214.6625258;
            nz.flowIndex = 0.5;
            nz.minPressureM = 12.0;
            nz.maxPressureM = 28.0;
            cat.nozzles.push_back(std::move(nz));
        }

        // Outlets
        {
            // Lawn Pop-Up Sprinkler + 16/9:
            // With n=0.5 and flowToleranceAbovePct=belowPct=3.8%:
            // H_max/H_nom = 1.038^2 = 1.077444 (+7.7444%)
            // H_min/H_nom = 0.962^2 = 0.925444 (-7.4556%)
            // Allowable pressure variation = (H_max - H_min)/H_nom = 15.20% (exact).
            OutletCatalogItem o;
            o.base = makeBase("OUT-LAWN-POPUP", "Lawn Pop-Up Sprinkler", "OUTLP", "Y",
                              6.50, 10.50, 300, {0, 128, 255, 255}, "SPRINKLER");
            o.inlet = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            o.arcType = OutletArcType::Fixed;
            o.linkedNozzleIds = {"NZ-16-9"};
            o.defaultNozzleId = "NZ-16-9";
            o.defaultPressureM = 21.0;
            o.defaultArcDeg = 360.0;
            o.flowToleranceAbovePct = 3.8;
            o.flowToleranceBelowPct = 3.8;
            o.pressureToleranceAbovePct = 7.7444;
            o.pressureToleranceBelowPct = 7.4556;
            cat.outlets.push_back(std::move(o));
        }
        {
            OutletCatalogItem o;
            o.base = makeBase("OUT-BIG-IMPACT", "Big Impact Drive Sprinkler", "OUTBI", "Y",
                              18.00, 29.00, 310, {0, 80, 200, 255}, "IMPACT");
            o.inlet = makePort("PVC", ConnectionGender::Female, "T", 20.0);
            o.arcType = OutletArcType::Fixed;
            o.linkedNozzleIds = {"NZ-49MM"};
            o.defaultNozzleId = "NZ-49MM";
            o.defaultPressureM = 30.0;
            o.defaultArcDeg = 360.0;
            o.flowToleranceAbovePct = 5.0;
            o.flowToleranceBelowPct = 5.0;
            o.pressureToleranceAbovePct = 10.25;
            o.pressureToleranceBelowPct = 9.75;
            cat.outlets.push_back(std::move(o));
        }
        {
            // Garden Spray Sprinkler (Matched) + 10 Garden Nozzle:
            // Target 20.0 m (~28.4 psi); n=0.5, flowTolerance=3.2% =>
            // (1.032^2 - 0.968^2) = 12.80% (within 12.8% +/- 0.9% under any denominator).
            OutletCatalogItem o;
            o.base = makeBase("OUT-GARDEN-SPRAY", "Garden Spray Sprinkler", "OUTGS", "Y",
                              4.80, 8.20, 320, {0, 170, 90, 255}, "SPRAY");
            o.inlet = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            o.arcType = OutletArcType::Matched;
            o.linkedNozzleIds = {"NZ-10GARDEN"};
            o.defaultNozzleId = "NZ-10GARDEN";
            o.defaultPressureM = 20.0;
            o.defaultArcDeg = 90.0;
            o.flowToleranceAbovePct = 3.2;
            o.flowToleranceBelowPct = 3.2;
            o.pressureToleranceAbovePct = 6.5024;
            o.pressureToleranceBelowPct = 6.2976;
            cat.outlets.push_back(std::move(o));
        }

        // Outlet Connector (Riser)
        {
            OutletConnectorCatalogItem oc;
            oc.base = makeBase("OC-SWING-15", "1/2\" x 1/2\" Flexible Swing Joint",
                               "OCSW15", "Y", 2.40, 4.10, 400, {90, 90, 90, 255});
            oc.inlet = makePort("PVC", ConnectionGender::Male, "T", 15.0);
            oc.outlet = makePort("PVC", ConnectionGender::Male, "T", 15.0);
            oc.heightAboveGroundM = 0.0;
            oc.equivLengthDiameterMm = 13.0;
            oc.hlEquivLengthM = 1.2;
            cat.outletConnectors.push_back(std::move(oc));
        }

        // Fittings: Tees, LateralTakeOffs, Elbows, Couplers/Adapters, Cross (DEC-17)
        {
            TeeCatalogItem t;
            t.base = makeBase("TEE-PVC-20", "20 mm PVC Tee", "TPVC20", "Y", 0.85, 1.40, 500,
                              {100, 100, 100, 255});
            t.majorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            t.minorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            cat.tees.push_back(std::move(t));

            TeeCatalogItem tl;
            tl.base = makeBase("TEE-LDP-15", "15 mm LDP Barbed Tee", "TLDP15", "Y", 0.65,
                               1.10, 510, {100, 100, 100, 255});
            tl.majorPort = makePort("LDP", ConnectionGender::Male, "B", 15.0);
            tl.minorPort = makePort("LDP", ConnectionGender::Male, "B", 15.0);
            cat.tees.push_back(std::move(tl));

            TeeCatalogItem tl20;
            tl20.base = makeBase("TEE-LDP-20-15", "20x15 mm LDP Reducing Tee", "TLDP2015",
                                 "Y", 0.80, 1.35, 515, {100, 100, 100, 255});
            tl20.majorPort = makePort("LDP", ConnectionGender::Male, "B", 20.0);
            tl20.minorPort = makePort("LDP", ConnectionGender::Male, "B", 15.0);
            cat.tees.push_back(std::move(tl20));

            TeeCatalogItem tp15;
            tp15.base = makeBase("TEE-PVC-15", "15 mm PVC Tee", "TPVC15", "Y", 0.70, 1.20,
                                 502, {100, 100, 100, 255});
            tp15.majorPort = makePort("PVC", ConnectionGender::Female, "S", 15.0);
            tp15.minorPort = makePort("PVC", ConnectionGender::Female, "S", 15.0);
            cat.tees.push_back(std::move(tp15));

            TeeCatalogItem tp2015;
            tp2015.base = makeBase("TEE-PVC-20-15", "20x15 mm PVC Reducing Tee", "TPVC2015",
                                   "Y", 0.90, 1.50, 504, {100, 100, 100, 255});
            tp2015.majorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            tp2015.minorPort = makePort("PVC", ConnectionGender::Female, "S", 15.0);
            cat.tees.push_back(std::move(tp2015));

            TeeCatalogItem tp25;
            tp25.base = makeBase("TEE-PVC-25", "25 mm PVC Tee", "TPVC25", "Y", 1.15, 1.90,
                                 506, {100, 100, 100, 255});
            tp25.majorPort = makePort("PVC", ConnectionGender::Female, "S", 25.0);
            tp25.minorPort = makePort("PVC", ConnectionGender::Female, "S", 25.0);
            cat.tees.push_back(std::move(tp25));

            TeeCatalogItem tp2520;
            tp2520.base = makeBase("TEE-PVC-25-20", "25x20 mm PVC Reducing Tee", "TPVC2520",
                                   "Y", 1.25, 2.05, 508, {100, 100, 100, 255});
            tp2520.majorPort = makePort("PVC", ConnectionGender::Female, "S", 25.0);
            tp2520.minorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            cat.tees.push_back(std::move(tp2520));

            TeeCatalogItem tl20e;
            tl20e.base = makeBase("TEE-LDP-20", "20 mm LDP Barbed Tee", "TLDP20", "Y", 0.85,
                                  1.45, 512, {100, 100, 100, 255});
            tl20e.majorPort = makePort("LDP", ConnectionGender::Male, "B", 20.0);
            tl20e.minorPort = makePort("LDP", ConnectionGender::Male, "B", 20.0);
            cat.tees.push_back(std::move(tl20e));
        }
        {
            LateralTakeOffCatalogItem lto;
            lto.base = makeBase("LTO-PVC-15", "15 mm PVC Lateral Take Off", "LTOPVC15", "Y",
                                1.15, 1.90, 520, {110, 110, 110, 255});
            lto.majorPipeType = "PVC";
            lto.minorPort = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            lto.minSubmainDiameterMm = 20.0;
            lto.lateralDiameterMm = 15.0;
            cat.lateralTakeOffs.push_back(std::move(lto));

            LateralTakeOffCatalogItem ltol;
            ltol.base = makeBase("LTO-LDP-15", "15 mm LDP Lateral Take Off", "LTOLDP15", "Y",
                                 0.95, 1.60, 525, {110, 110, 110, 255});
            ltol.majorPipeType = "LDP";
            ltol.minorPort = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            ltol.minSubmainDiameterMm = 15.0;
            ltol.lateralDiameterMm = 15.0;
            cat.lateralTakeOffs.push_back(std::move(ltol));
        }
        {
            ElbowCatalogItem e1;
            e1.base = makeBase("ELB-PVC-20", "20 mm PVC 90 Elbow", "EPVC20", "Y", 0.65,
                               1.10, 530, {120, 120, 120, 255});
            e1.majorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            e1.minorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            e1.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e1));

            ElbowCatalogItem e2;
            e2.base = makeBase("ELB-LDP-15", "15 mm LDP 90 Elbow", "ELDP15", "Y", 0.55,
                               0.95, 535, {120, 120, 120, 255});
            e2.majorPort = makePort("LDP", ConnectionGender::Male, "B", 15.0);
            e2.minorPort = makePort("LDP", ConnectionGender::Male, "B", 15.0);
            e2.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e2));

            ElbowCatalogItem e3;
            e3.base = makeBase("ELB-PVC-15", "15 mm PVC 90 Elbow", "EPVC15", "Y", 0.55,
                               0.95, 531, {120, 120, 120, 255});
            e3.majorPort = makePort("PVC", ConnectionGender::Female, "S", 15.0);
            e3.minorPort = makePort("PVC", ConnectionGender::Female, "S", 15.0);
            e3.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e3));

            ElbowCatalogItem e4;
            e4.base = makeBase("ELB-PVC-25", "25 mm PVC 90 Elbow", "EPVC25", "Y", 0.85,
                               1.40, 532, {120, 120, 120, 255});
            e4.majorPort = makePort("PVC", ConnectionGender::Female, "S", 25.0);
            e4.minorPort = makePort("PVC", ConnectionGender::Female, "S", 25.0);
            e4.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e4));

            ElbowCatalogItem e5;
            e5.base = makeBase("ELB-LDP-20", "20 mm LDP 90 Elbow", "ELDP20", "Y", 0.70,
                               1.20, 536, {120, 120, 120, 255});
            e5.majorPort = makePort("LDP", ConnectionGender::Male, "B", 20.0);
            e5.minorPort = makePort("LDP", ConnectionGender::Male, "B", 20.0);
            e5.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e5));

            ElbowCatalogItem e6;
            e6.base = makeBase("ELB-LDP-15-15T", "15B x 15T LDP Riser Elbow", "ELDP15T",
                               "Y", 0.80, 1.35, 537, {120, 120, 120, 255});
            e6.majorPort = makePort("LDP", ConnectionGender::Male, "B", 15.0);
            e6.minorPort = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            e6.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e6));

            ElbowCatalogItem e7;
            e7.base = makeBase("ELB-LDP-20-15T", "20B x 15T LDP Riser Elbow", "ELDP2015T",
                               "Y", 0.90, 1.50, 538, {120, 120, 120, 255});
            e7.majorPort = makePort("LDP", ConnectionGender::Male, "B", 20.0);
            e7.minorPort = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            e7.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e7));

            ElbowCatalogItem e8;
            e8.base = makeBase("ELB-PVC-15-15T", "15S x 15T PVC Riser Elbow", "EPVC15T",
                               "Y", 0.85, 1.40, 539, {120, 120, 120, 255});
            e8.majorPort = makePort("PVC", ConnectionGender::Female, "S", 15.0);
            e8.minorPort = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            e8.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e8));

            ElbowCatalogItem e9;
            e9.base = makeBase("ELB-PVC-20-15T", "20S x 15T PVC Riser Elbow", "EPVC2015T",
                               "Y", 0.95, 1.55, 539, {120, 120, 120, 255});
            e9.majorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            e9.minorPort = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            e9.bendAngleDeg = 90.0;
            cat.elbows.push_back(std::move(e9));
        }
        {
            CouplerCatalogItem c1;
            c1.base = makeBase("CPL-PVC-20", "20 mm PVC Coupler", "CPVC20", "Y", 0.45, 0.80,
                               540, {130, 130, 130, 255});
            c1.majorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            c1.minorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            cat.couplers.push_back(std::move(c1));

            CouplerCatalogItem c2;
            c2.base = makeBase("ADP-PVC-20-15T", "20S x 15T PVC Adapter", "APVC2015", "Y",
                               0.70, 1.20, 545, {130, 130, 130, 255});
            c2.majorPort = makePort("PVC", ConnectionGender::Male, "S", 20.0);
            c2.minorPort = makePort("PVC", ConnectionGender::Female, "T", 15.0);
            cat.couplers.push_back(std::move(c2));

            CouplerCatalogItem c3;
            c3.base = makeBase("ADP-PVC-25-LDP20", "25S x 20B PVC-LDP Adapter", "APVCLDP",
                               "Y", 1.10, 1.85, 550, {130, 130, 130, 255});
            c3.majorPort = makePort("PVC", ConnectionGender::Male, "S", 25.0);
            c3.minorPort = makePort("LDP", ConnectionGender::Male, "B", 20.0);
            cat.couplers.push_back(std::move(c3));

            CouplerCatalogItem c4;
            c4.base = makeBase("CAP-LDP-15", "15 mm LDP End Cap", "CAPLDP15", "Y", 0.35,
                               0.60, 555, {130, 130, 130, 255});
            c4.majorPort = makePort("LDP", ConnectionGender::Male, "B", 15.0);
            cat.couplers.push_back(std::move(c4));

            auto addCoupler = [&](const char* id, const char* desc, const char* wh,
                                  double w, double r, int sortOrd,
                                  ConnectionPort major, ConnectionPort minor) {
                CouplerCatalogItem c;
                c.base = makeBase(id, desc, wh, "Y", w, r, sortOrd,
                                  {130, 130, 130, 255});
                c.majorPort = std::move(major);
                c.minorPort = std::move(minor);
                cat.couplers.push_back(std::move(c));
            };

            // Standard couplers & end caps
            addCoupler("CPL-PVC-15", "15 mm PVC Coupler", "CPVC15", 0.35, 0.65, 541,
                       makePort("PVC", ConnectionGender::Female, "S", 15.0),
                       makePort("PVC", ConnectionGender::Female, "S", 15.0));
            addCoupler("CPL-PVC-25", "25 mm PVC Coupler", "CPVC25", 0.60, 1.00, 542,
                       makePort("PVC", ConnectionGender::Female, "S", 25.0),
                       makePort("PVC", ConnectionGender::Female, "S", 25.0));
            addCoupler("CPL-LDP-15", "15 mm LDP Coupler", "CLDP15", 0.35, 0.60, 543,
                       makePort("LDP", ConnectionGender::Male, "B", 15.0),
                       makePort("LDP", ConnectionGender::Male, "B", 15.0));
            addCoupler("CPL-LDP-20", "20 mm LDP Coupler", "CLDP20", 0.45, 0.75, 544,
                       makePort("LDP", ConnectionGender::Male, "B", 20.0),
                       makePort("LDP", ConnectionGender::Male, "B", 20.0));
            addCoupler("CAP-LDP-20", "20 mm LDP End Cap", "CAPLDP20", 0.40, 0.70, 556,
                       makePort("LDP", ConnectionGender::Male, "B", 20.0), {});
            addCoupler("CAP-PVC-15", "15 mm PVC End Cap", "CAPPVC15", 0.35, 0.60, 557,
                       makePort("PVC", ConnectionGender::Female, "S", 15.0), {});
            addCoupler("CAP-PVC-20", "20 mm PVC End Cap", "CAPPVC20", 0.45, 0.75, 558,
                       makePort("PVC", ConnectionGender::Female, "S", 20.0), {});
            addCoupler("CAP-PVC-25", "25 mm PVC End Cap", "CAPPVC25", 0.55, 0.90, 559,
                       makePort("PVC", ConnectionGender::Female, "S", 25.0), {});

            // Reducers (socket-to-socket & bushing spigot-to-socket)
            addCoupler("RED-PVC-20-15", "20x15 mm PVC Reducing Coupler", "RPVC2015",
                       0.55, 0.95, 546,
                       makePort("PVC", ConnectionGender::Female, "S", 20.0),
                       makePort("PVC", ConnectionGender::Female, "S", 15.0));
            addCoupler("RED-PVC-25-20", "25x20 mm PVC Reducing Coupler", "RPVC2520",
                       0.70, 1.15, 547,
                       makePort("PVC", ConnectionGender::Female, "S", 25.0),
                       makePort("PVC", ConnectionGender::Female, "S", 20.0));
            addCoupler("BUSH-PVC-20M-15F", "20Mx15F PVC Reducing Bush", "BPVC2015",
                       0.50, 0.85, 548,
                       makePort("PVC", ConnectionGender::Male, "S", 20.0),
                       makePort("PVC", ConnectionGender::Female, "S", 15.0));
            addCoupler("BUSH-PVC-25M-20F", "25Mx20F PVC Reducing Bush", "BPVC2520",
                       0.65, 1.05, 549,
                       makePort("PVC", ConnectionGender::Male, "S", 25.0),
                       makePort("PVC", ConnectionGender::Female, "S", 20.0));
            addCoupler("RED-LDP-20-15", "20x15 mm LDP Reducer", "RLDP2015",
                       0.50, 0.85, 550,
                       makePort("LDP", ConnectionGender::Male, "B", 20.0),
                       makePort("LDP", ConnectionGender::Male, "B", 15.0));

            // Valve adapters (20S/20B x 25T, 20S x 15B/20B, etc.)
            addCoupler("ADP-PVC-20S-25T", "20S x 25T PVC Valve Adapter", "APVC2025T",
                       1.05, 1.75, 551,
                       makePort("PVC", ConnectionGender::Male, "S", 20.0),
                       makePort("PVC", ConnectionGender::Female, "T", 25.0));
            addCoupler("ADP-LDP-20B-25T", "20B x 25T LDP Valve Adapter", "ALDP2025T",
                       1.10, 1.85, 551,
                       makePort("LDP", ConnectionGender::Male, "B", 20.0),
                       makePort("PVC", ConnectionGender::Female, "T", 25.0));
            addCoupler("ADP-PVC-20S-LDP20", "20S x 20B PVC-LDP Adapter", "APVC20L20",
                       0.95, 1.60, 552,
                       makePort("PVC", ConnectionGender::Male, "S", 20.0),
                       makePort("LDP", ConnectionGender::Male, "B", 20.0));
            addCoupler("ADP-PVC-20S-LDP15", "20S x 15B PVC-LDP Adapter", "APVC20L15",
                       0.90, 1.50, 552,
                       makePort("PVC", ConnectionGender::Male, "S", 20.0),
                       makePort("LDP", ConnectionGender::Male, "B", 15.0));
            addCoupler("ADP-PVC-25S-LDP15", "25S x 15B PVC-LDP Adapter", "APVC25L15",
                       1.15, 1.90, 552,
                       makePort("PVC", ConnectionGender::Male, "S", 25.0),
                       makePort("LDP", ConnectionGender::Male, "B", 15.0));
            addCoupler("ADP-PVC-15S-LDP15", "15S x 15B PVC-LDP Adapter", "APVC15L15",
                       0.85, 1.40, 552,
                       makePort("PVC", ConnectionGender::Male, "S", 15.0),
                       makePort("LDP", ConnectionGender::Male, "B", 15.0));

            // Riser / Outlet adapters (15B/15S/20B/20S x 15T) and threaded nipple
            addCoupler("ADP-LDP-15B-15TF", "15B x 15T LDP Riser Adapter", "ALDP15TF",
                       0.65, 1.10, 553,
                       makePort("LDP", ConnectionGender::Male, "B", 15.0),
                       makePort("PVC", ConnectionGender::Female, "T", 15.0));
            addCoupler("ADP-LDP-20B-15TF", "20B x 15T LDP Riser Adapter", "ALDP2015TF",
                       0.75, 1.25, 553,
                       makePort("LDP", ConnectionGender::Male, "B", 20.0),
                       makePort("PVC", ConnectionGender::Female, "T", 15.0));
            addCoupler("ADP-PVC-15FS-15FT", "15S x 15T PVC Riser Adapter", "APVC15TF",
                       0.60, 1.00, 553,
                       makePort("PVC", ConnectionGender::Female, "S", 15.0),
                       makePort("PVC", ConnectionGender::Female, "T", 15.0));
            addCoupler("ADP-PVC-20FS-15FT", "20S x 15T PVC Riser Adapter", "APVC2015TF",
                       0.70, 1.15, 553,
                       makePort("PVC", ConnectionGender::Female, "S", 20.0),
                       makePort("PVC", ConnectionGender::Female, "T", 15.0));
            addCoupler("ADP-PVC-15FS-15MT", "15S x 15TM PVC Outlet Adapter", "APVC15MT",
                       0.60, 1.00, 553,
                       makePort("PVC", ConnectionGender::Female, "S", 15.0),
                       makePort("PVC", ConnectionGender::Male, "T", 15.0));
            addCoupler("ADP-LDP-15B-15MT", "15B x 15TM LDP Outlet Adapter", "ALDP15MT",
                       0.65, 1.10, 553,
                       makePort("LDP", ConnectionGender::Male, "B", 15.0),
                       makePort("PVC", ConnectionGender::Male, "T", 15.0));
            addCoupler("NIP-PVC-15T", "15 mm PVC Threaded Nipple", "NIP15T",
                       0.30, 0.50, 554,
                       makePort("PVC", ConnectionGender::Male, "T", 15.0),
                       makePort("PVC", ConnectionGender::Male, "T", 15.0));
            addCoupler("NIP-PVC-20S", "20 mm PVC Spigot Nipple", "NIP20S",
                       0.35, 0.60, 554,
                       makePort("PVC", ConnectionGender::Male, "S", 20.0),
                       makePort("PVC", ConnectionGender::Male, "S", 20.0));
            addCoupler("NIP-PVC-25S", "25 mm PVC Spigot Nipple", "NIP25S",
                       0.45, 0.75, 554,
                       makePort("PVC", ConnectionGender::Male, "S", 25.0),
                       makePort("PVC", ConnectionGender::Male, "S", 25.0));
        }
        {
            // DEC-17: Reducing cross (major = collinear primary axis, minor = perpendicular axis)
            CrossCatalogItem cr;
            cr.base = makeBase("CRS-PVC-25-20", "25x20 mm PVC Reducing Cross", "CRSPVC",
                               "Y", 1.80, 3.00, 560, {140, 140, 140, 255});
            cr.majorPort = makePort("PVC", ConnectionGender::Female, "S", 25.0);
            cr.minorPort = makePort("PVC", ConnectionGender::Female, "S", 20.0);
            cat.crosses.push_back(std::move(cr));
        }

        // Sort every group identically to SQLite (ORDER BY sort_order, id) so
        // round-trips preserve exact vector equality.
        forEachGroupMut(cat, [](CatalogGroup, auto& vec) {
            std::sort(vec.begin(), vec.end(), [](const auto& a, const auto& b) {
                if (a.base.sortOrder != b.base.sortOrder) {
                    return a.base.sortOrder < b.base.sortOrder;
                }
                return a.base.id < b.base.id;
            });
        });

        return cat;
    }

    Result<CatalogMergeReport> mergeCatalog(
        CatalogSnapshot& target,
        const CatalogSnapshot& source) const override {
        CatalogMergeReport report;

        auto usedIds = collectAllIds(target);

        // Build per-group duplicate sets using (description + '\0' + warehouseCode).
        std::unordered_map<int, std::unordered_set<std::string>> existingDupKeys;
        forEachGroupConst(target, [&](CatalogGroup g, const auto& vec) {
            auto& set = existingDupKeys[static_cast<int>(g)];
            for (const auto& item : vec) {
                set.insert(duplicateKey(item.base));
            }
        });

        // Precompute ID remapping for every non-duplicate source item.
        // Keyed by (group, index) so source items sharing an ID do not shadow each other.
        struct SrcIdxKey {
            int group = 0;
            std::size_t index = 0;
            bool operator==(const SrcIdxKey& other) const = default;
        };
        struct SrcIdxKeyHash {
            std::size_t operator()(const SrcIdxKey& k) const noexcept {
                const std::size_t h1 = std::hash<int>{}(k.group);
                const std::size_t h2 = std::hash<std::size_t>{}(k.index);
                return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
            }
        };

        std::unordered_map<SrcIdxKey, CatalogItemId, SrcIdxKeyHash> srcNewIds;
        std::unordered_map<CatalogKey, CatalogItemId, CatalogKeyHash> idRemap;
        std::unordered_map<CatalogItemId, CatalogItemId> nozzleIdRemap;
        std::unordered_set<SrcIdxKey, SrcIdxKeyHash> skippedIndices;

        forEachGroupConst(source, [&](CatalogGroup g, const auto& vec) {
            const auto& dupSet = existingDupKeys[static_cast<int>(g)];
            for (std::size_t i = 0; i < vec.size(); ++i) {
                const auto& item = vec[i];
                const SrcIdxKey idxKey{static_cast<int>(g), i};
                const CatalogKey srcKey{g, item.base.id};
                if (dupSet.contains(duplicateKey(item.base))) {
                    skippedIndices.insert(idxKey);
                    // Map duplicate nozzles to the existing target nozzle ID when possible.
                    if (g == CatalogGroup::Nozzles) {
                        for (const auto& tn : target.nozzles) {
                            if (duplicateKey(tn.base) == duplicateKey(item.base)) {
                                nozzleIdRemap.try_emplace(item.base.id, tn.base.id);
                                break;
                            }
                        }
                    }
                    ++report.itemsSkippedDuplicate;
                    report.log.push_back("Skipped duplicate item: " + item.base.description +
                                         " (" + item.base.id + ")");
                    continue;
                }
                const CatalogItemId newId = generateUniqueId(item.base.id, usedIds);
                srcNewIds[idxKey] = newId;
                idRemap.try_emplace(srcKey, newId);
                if (g == CatalogGroup::Nozzles) {
                    nozzleIdRemap.try_emplace(item.base.id, newId);
                }
            }
        });

        // Insert non-duplicate items with remapped IDs and references.
        auto mergeGroup = [&](CatalogGroup g, auto& dstVec, const auto& srcVec) {
            auto& dupSet = existingDupKeys[static_cast<int>(g)];
            for (std::size_t i = 0; i < srcVec.size(); ++i) {
                const auto& srcItem = srcVec[i];
                const SrcIdxKey idxKey{static_cast<int>(g), i};
                if (skippedIndices.contains(idxKey)) {
                    continue;
                }
                auto copy = srcItem;
                if (auto it = srcNewIds.find(idxKey); it != srcNewIds.end()) {
                    copy.base.id = it->second;
                }
                for (auto& am : copy.base.assemblyMembers) {
                    const CatalogKey mKey{am.group, am.itemId};
                    if (auto mit = idRemap.find(mKey); mit != idRemap.end()) {
                        am.itemId = mit->second;
                    }
                }
                if constexpr (std::is_same_v<std::decay_t<decltype(copy)>, OutletCatalogItem>) {
                    for (auto& nzId : copy.linkedNozzleIds) {
                        if (auto nit = nozzleIdRemap.find(nzId); nit != nozzleIdRemap.end()) {
                            nzId = nit->second;
                        }
                    }
                    if (auto nit = nozzleIdRemap.find(copy.defaultNozzleId);
                        nit != nozzleIdRemap.end()) {
                        copy.defaultNozzleId = nit->second;
                    }
                }
                dupSet.insert(duplicateKey(copy.base));
                dstVec.push_back(std::move(copy));
                ++report.itemsAdded;
            }
        };

        mergeGroup(CatalogGroup::Pipes, target.pipes, source.pipes);
        mergeGroup(CatalogGroup::Tapes, target.tapes, source.tapes);
        mergeGroup(CatalogGroup::Valves, target.valves, source.valves);
        mergeGroup(CatalogGroup::OtherHydraulics, target.otherHydraulics,
                   source.otherHydraulics);
        mergeGroup(CatalogGroup::Pumps, target.pumps, source.pumps);
        mergeGroup(CatalogGroup::Outlets, target.outlets, source.outlets);
        mergeGroup(CatalogGroup::Nozzles, target.nozzles, source.nozzles);
        mergeGroup(CatalogGroup::OutletConnectors, target.outletConnectors,
                   source.outletConnectors);
        mergeGroup(CatalogGroup::LateralTakeOffs, target.lateralTakeOffs,
                   source.lateralTakeOffs);
        mergeGroup(CatalogGroup::Couplers, target.couplers, source.couplers);
        mergeGroup(CatalogGroup::Elbows, target.elbows, source.elbows);
        mergeGroup(CatalogGroup::Tees, target.tees, source.tees);
        mergeGroup(CatalogGroup::Crosses, target.crosses, source.crosses);
        mergeGroup(CatalogGroup::Wires, target.wires, source.wires);
        mergeGroup(CatalogGroup::Controllers, target.controllers, source.controllers);
        mergeGroup(CatalogGroup::Lights, target.lights, source.lights);
        mergeGroup(CatalogGroup::OtherElectrics, target.otherElectrics,
                   source.otherElectrics);
        mergeGroup(CatalogGroup::Miscellaneous, target.miscellaneous, source.miscellaneous);

        // Merge pipeFittingMatches by pipeType.
        std::unordered_set<std::string> existingPipeTypes;
        for (const auto& e : target.pipeFittingMatches) {
            existingPipeTypes.insert(e.pipeType);
        }
        for (const auto& e : source.pipeFittingMatches) {
            if (existingPipeTypes.contains(e.pipeType)) {
                report.log.push_back("Skipped duplicate pipe fitting match: " + e.pipeType);
                continue;
            }
            existingPipeTypes.insert(e.pipeType);
            target.pipeFittingMatches.push_back(e);
            ++report.matchingEntriesAdded;
        }

        // Merge supplierMultipliers by supplierCode.
        std::unordered_set<std::string> existingSuppliers;
        for (const auto& e : target.supplierMultipliers) {
            existingSuppliers.insert(e.supplierCode);
        }
        for (const auto& e : source.supplierMultipliers) {
            if (existingSuppliers.contains(e.supplierCode)) {
                report.log.push_back("Skipped duplicate supplier multiplier: " +
                                     e.supplierCode);
                continue;
            }
            existingSuppliers.insert(e.supplierCode);
            target.supplierMultipliers.push_back(e);
            ++report.supplierEntriesAdded;
        }

        // Append preserved unknown items verbatim.
        for (const auto& raw : source.unknownItemsJson) {
            target.unknownItemsJson.push_back(raw);
        }

        return Result<CatalogMergeReport>::success(std::move(report));
    }

    Result<CatalogItemId> copyPasteComponent(
        CatalogSnapshot& catalog,
        CatalogGroup group,
        const CatalogItemId& sourceId) const override {
        auto usedIds = collectAllIds(catalog);
        std::unordered_map<CatalogKey, CatalogItemId, CatalogKeyHash> memo;
        std::unordered_set<CatalogKey, CatalogKeyHash> active;
        return cloneComponentImpl(catalog, group, sourceId, usedIds, memo, active);
    }

    CleanFieldsReport cleanFields(CatalogSnapshot& catalog) const override {
        CleanFieldsReport report;
        forEachGroupMut(catalog, [&](CatalogGroup, auto& vec) {
            for (auto& item : vec) {
                int trimmed = 0;
                trimmed += trimInPlace(item.base.description) ? 1 : 0;
                trimmed += trimInPlace(item.base.warehouseCode) ? 1 : 0;
                trimmed += trimInPlace(item.base.supplierCode) ? 1 : 0;
                trimmed += trimInPlace(item.base.label) ? 1 : 0;
                trimmed += trimInPlace(item.base.usageCode) ? 1 : 0;
                if (trimmed > 0) {
                    ++report.itemsModified;
                    report.fieldsTrimmed += trimmed;
                }
            }
        });
        return report;
    }

    OrphanNozzleReport deleteOrphanNozzles(CatalogSnapshot& catalog) const override {
        std::unordered_set<CatalogItemId> referenced;
        for (const auto& outlet : catalog.outlets) {
            if (!outlet.defaultNozzleId.empty()) {
                referenced.insert(outlet.defaultNozzleId);
            }
            for (const auto& nzId : outlet.linkedNozzleIds) {
                if (!nzId.empty()) {
                    referenced.insert(nzId);
                }
            }
        }
        forEachGroupConst(catalog, [&](CatalogGroup, const auto& vec) {
            for (const auto& item : vec) {
                for (const auto& am : item.base.assemblyMembers) {
                    if (am.group == CatalogGroup::Nozzles && !am.itemId.empty()) {
                        referenced.insert(am.itemId);
                    }
                }
            }
        });

        OrphanNozzleReport report;
        std::vector<NozzleCatalogItem> kept;
        kept.reserve(catalog.nozzles.size());
        for (auto& nz : catalog.nozzles) {
            if (referenced.contains(nz.base.id)) {
                kept.push_back(std::move(nz));
            } else {
                ++report.removedCount;
                report.removedIds.push_back(nz.base.id);
            }
        }
        catalog.nozzles = std::move(kept);
        return report;
    }

    Result<int> applyBulkPriceUpdate(
        CatalogSnapshot& catalog,
        const BulkPriceUpdateCriteria& criteria) const override {
        if (!std::isfinite(criteria.wholesaleMultiplier) ||
            criteria.wholesaleMultiplier < 0.0) {
            return Result<int>::failure(
                ErrorCode::InvalidArgument,
                "Wholesale price multiplier must be finite and >= 0.");
        }
        if (!std::isfinite(criteria.retailMultiplier) ||
            criteria.retailMultiplier < 0.0) {
            return Result<int>::failure(
                ErrorCode::InvalidArgument,
                "Retail price multiplier must be finite and >= 0.");
        }

        int updated = 0;
        forEachGroupMut(catalog, [&](CatalogGroup g, auto& vec) {
            if (criteria.group.has_value() && *criteria.group != g) {
                return;
            }
            for (auto& item : vec) {
                if (criteria.supplierCode.has_value() &&
                    item.base.supplierCode != *criteria.supplierCode) {
                    continue;
                }
                if (item.base.isAssembly) {
                    continue;
                }
                item.base.wholesaleCost *= criteria.wholesaleMultiplier;
                item.base.retailPrice *= criteria.retailMultiplier;
                ++updated;
            }
        });

        const Status recalc = recalculateAssemblyPrices(catalog);
        if (!recalc.ok()) {
            return Result<int>::failure(recalc.error, recalc.message);
        }
        return Result<int>::success(updated);
    }

    Status recalculateAssemblyPrices(CatalogSnapshot& catalog) const override {
        std::unordered_map<CatalogKey, CatalogItemBase*, CatalogKeyHash> baseMap;
        std::unordered_map<CatalogItemId, const PipeCatalogItem*> pipeMap;

        forEachGroupMut(catalog, [&](CatalogGroup g, auto& vec) {
            for (auto& item : vec) {
                if (!item.base.id.empty()) {
                    baseMap.insert_or_assign(CatalogKey{g, item.base.id}, &item.base);
                }
                if constexpr (std::is_same_v<std::decay_t<decltype(item)>, PipeCatalogItem>) {
                    pipeMap.insert_or_assign(item.base.id, &item);
                }
            }
        });

        // 0 = unvisited, 1 = visiting, 2 = done
        std::unordered_map<CatalogKey, int, CatalogKeyHash> state;

        auto eval = [&](auto&& self, const CatalogKey& key) -> Status {
            auto it = baseMap.find(key);
            if (it == baseMap.end()) {
                return Status::success();
            }
            CatalogItemBase* base = it->second;
            if (!base->isAssembly) {
                state[key] = 2;
                return Status::success();
            }

            const int curState = state.contains(key) ? state[key] : 0;
            if (curState == 2) {
                return Status::success();
            }
            if (curState == 1) {
                return Status::failure(
                    ErrorCode::TopologicalViolation,
                    "Cyclic assembly reference detected at item '" + key.id + "'.");
            }

            state[key] = 1;
            double totalWholesale = 0.0;
            double totalRetail = 0.0;

            for (const auto& member : base->assemblyMembers) {
                const CatalogKey mKey{member.group, member.itemId};
                auto mIt = baseMap.find(mKey);
                if (mIt == baseMap.end()) {
                    continue;
                }
                Status childStatus = self(self, mKey);
                if (!childStatus.ok()) {
                    return childStatus;
                }
                double effectiveQty = member.quantity;
                if (member.group == CatalogGroup::Pipes &&
                    member.pipeLengthUnit.has_value()) {
                    auto pIt = pipeMap.find(member.itemId);
                    if (pIt == pipeMap.end() ||
                        pIt->second->priceBasis == PriceBasis::PerLength) {
                        effectiveQty =
                            convertLength(member.quantity, *member.pipeLengthUnit,
                                          LengthUnit::Meter);
                    }
                }
                totalWholesale += effectiveQty * mIt->second->wholesaleCost;
                totalRetail += effectiveQty * mIt->second->retailPrice;
            }

            base->wholesaleCost = totalWholesale;
            base->retailPrice = totalRetail;
            state[key] = 2;
            return Status::success();
        };

        for (const auto& [key, base] : baseMap) {
            if (base->isAssembly) {
                Status st = eval(eval, key);
                if (!st.ok()) {
                    return st;
                }
            }
        }
        return Status::success();
    }

    Result<CatalogSyncReport> syncEmbeddedCatalog(
        Project& project,
        const CatalogSnapshot& workingCatalog) const override {
        CatalogSyncReport report;
        report.previousTimestampIso = project.catalog.workingCatalogTimestampIso;
        report.newTimestampIso = workingCatalog.workingCatalogTimestampIso;

        const bool embeddedEmpty = project.catalog.workingCatalogTimestampIso.empty();
        const bool workingNonEmpty = !workingCatalog.workingCatalogTimestampIso.empty();

        if (!embeddedEmpty && workingNonEmpty) {
            if (workingCatalog.workingCatalogTimestampIso ==
                project.catalog.workingCatalogTimestampIso) {
                report.updated = false;
                report.newTimestampIso = report.previousTimestampIso;
                return Result<CatalogSyncReport>::success(std::move(report));
            }
            if (workingCatalog.workingCatalogTimestampIso <
                project.catalog.workingCatalogTimestampIso) {
                report.updated = false;
                report.newTimestampIso = report.previousTimestampIso;
                return Result<CatalogSyncReport>::success(std::move(report));
            }
        }

        auto refreshGroup = [&](auto& embeddedVec, const auto& workingVec) {
            using ItemT = typename std::decay_t<decltype(embeddedVec)>::value_type;
            std::unordered_map<CatalogItemId, const ItemT*> srcMap;
            srcMap.reserve(workingVec.size());
            for (const auto& item : workingVec) {
                srcMap.insert_or_assign(item.base.id, &item);
            }
            for (auto& dstItem : embeddedVec) {
                auto it = srcMap.find(dstItem.base.id);
                if (it != srcMap.end()) {
                    dstItem = *it->second;
                    ++report.itemsRefreshed;
                } else {
                    ++report.missingItems;
                }
            }
        };

        refreshGroup(project.catalog.pipes, workingCatalog.pipes);
        refreshGroup(project.catalog.tapes, workingCatalog.tapes);
        refreshGroup(project.catalog.valves, workingCatalog.valves);
        refreshGroup(project.catalog.otherHydraulics, workingCatalog.otherHydraulics);
        refreshGroup(project.catalog.pumps, workingCatalog.pumps);
        refreshGroup(project.catalog.outlets, workingCatalog.outlets);
        refreshGroup(project.catalog.nozzles, workingCatalog.nozzles);
        refreshGroup(project.catalog.outletConnectors, workingCatalog.outletConnectors);
        refreshGroup(project.catalog.lateralTakeOffs, workingCatalog.lateralTakeOffs);
        refreshGroup(project.catalog.couplers, workingCatalog.couplers);
        refreshGroup(project.catalog.elbows, workingCatalog.elbows);
        refreshGroup(project.catalog.tees, workingCatalog.tees);
        refreshGroup(project.catalog.crosses, workingCatalog.crosses);
        refreshGroup(project.catalog.wires, workingCatalog.wires);
        refreshGroup(project.catalog.controllers, workingCatalog.controllers);
        refreshGroup(project.catalog.lights, workingCatalog.lights);
        refreshGroup(project.catalog.otherElectrics, workingCatalog.otherElectrics);
        refreshGroup(project.catalog.miscellaneous, workingCatalog.miscellaneous);

        project.catalog.workingCatalogTimestampIso =
            workingCatalog.workingCatalogTimestampIso;
        if (!workingCatalog.workingCatalogPath.empty()) {
            project.catalog.workingCatalogPath = workingCatalog.workingCatalogPath;
        }
        report.updated = true;
        return Result<CatalogSyncReport>::success(std::move(report));
    }

    Status validatePipeTypeDeletion(const CatalogSnapshot& catalog,
                                    const std::string& pipeType) const override {
        for (const auto& pipe : catalog.pipes) {
            if (pipe.pipeType == pipeType) {
                return Status::failure(
                    ErrorCode::ValidationFailed,
                    "Cannot delete pipe type '" + pipeType +
                        "': referenced by pipe '" + pipe.base.id + "'.");
            }
        }
        for (const auto& lto : catalog.lateralTakeOffs) {
            if (lto.majorPipeType == pipeType) {
                return Status::failure(
                    ErrorCode::ValidationFailed,
                    "Cannot delete pipe type '" + pipeType +
                        "': referenced by lateral take-off '" + lto.base.id + "'.");
            }
        }
        return Status::success();
    }
};

// ---------- Stateful CatalogSession with multi-step Undo/Redo (DEC-15) ----------

class CatalogSession final : public ICatalogSession {
public:
    CatalogSession(std::unique_ptr<ICatalogRepository> repo,
                   std::unique_ptr<ICatalogManager> mgr,
                   std::unique_ptr<IProjectValidator> validator)
        : repo_(std::move(repo)),
          mgr_(std::move(mgr)),
          validator_(std::move(validator)) {}

    Status newCatalog() override {
        catalog_ = {};
        filePath_.reset();
        undoStack_.clear();
        redoStack_.clear();
        savedCatalog_ = catalog_;
        hasSavedBaseline_ = true;
        dirty_ = false;
        return Status::success();
    }

    Status seedReferenceCatalog() override {
        pushUndoSnapshot("Seed Reference Catalog");
        catalog_ = mgr_->createReferenceTestCatalog();
        redoStack_.clear();
        updateDirtyFlag();
        return Status::success();
    }

    Status openCatalog(const std::filesystem::path& filePath,
                       const CatalogLoadOptions& options) override {
        auto res = repo_->loadFromFile(filePath, options);
        if (!res.ok()) {
            return Status::failure(res.error, res.message, res.diagnostics);
        }
        catalog_ = std::move(*res.value);
        filePath_ = filePath;
        undoStack_.clear();
        redoStack_.clear();
        savedCatalog_ = catalog_;
        hasSavedBaseline_ = true;
        dirty_ = false;
        return Status::success(res.diagnostics);
    }

    Status saveCatalog(const CatalogSaveOptions& options) override {
        if (!filePath_.has_value()) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "No catalog file path assigned.");
        }
        return saveCopyAs(*filePath_, options);
    }

    Status saveCopyAs(const std::filesystem::path& filePath,
                      const CatalogSaveOptions& options) override {
        auto st = repo_->saveToFile(catalog_, filePath, options);
        if (st.ok()) {
            filePath_ = filePath;
            savedCatalog_ = catalog_;
            hasSavedBaseline_ = true;
            dirty_ = false;
        }
        return st;
    }

    Result<CatalogMergeReport> mergeFromFile(
        const std::filesystem::path& filePath) override {
        CatalogLoadOptions opts;
        opts.allowReadOnlyOpen = true;
        opts.validateOnLoad = false;
        auto loaded = repo_->loadFromFile(filePath, opts);
        if (!loaded.ok()) {
            return Result<CatalogMergeReport>::failure(
                loaded.error, loaded.message, loaded.diagnostics);
        }

        CatalogSnapshot candidate = catalog_;
        auto merged = mgr_->mergeCatalog(candidate, *loaded.value);
        if (!merged.ok()) {
            return Result<CatalogMergeReport>::failure(
                merged.error, merged.message, merged.diagnostics);
        }

        pushUndoSnapshot("Merge Catalog");
        catalog_ = std::move(candidate);
        redoStack_.clear();
        updateDirtyFlag();
        return merged;
    }

    Status applyMutation(
        const std::string& label,
        const std::function<Status(CatalogSnapshot&)>& mutator) override {
        if (!mutator) {
            return Status::failure(ErrorCode::InvalidArgument, "Null mutator.");
        }
        CatalogSnapshot candidate = catalog_;
        Status st = mutator(candidate);
        if (!st.ok()) {
            return st;
        }
        pushUndoSnapshot(label);
        catalog_ = std::move(candidate);
        redoStack_.clear();
        updateDirtyFlag();
        return st;
    }

    bool canUndo() const override { return !undoStack_.empty(); }
    bool canRedo() const override { return !redoStack_.empty(); }

    Status undo() override {
        if (undoStack_.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "Nothing to undo.");
        }
        redoStack_.push_back(HistoryEntry{"", std::move(catalog_)});
        catalog_ = std::move(undoStack_.back().snapshot);
        undoStack_.pop_back();
        updateDirtyFlag();
        return Status::success();
    }

    Status redo() override {
        if (redoStack_.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "Nothing to redo.");
        }
        undoStack_.push_back(HistoryEntry{"", std::move(catalog_)});
        catalog_ = std::move(redoStack_.back().snapshot);
        redoStack_.pop_back();
        updateDirtyFlag();
        return Status::success();
    }

    const CatalogSnapshot& currentCatalog() const override { return catalog_; }
    std::optional<std::filesystem::path> filePath() const override { return filePath_; }
    bool isDirty() const override { return dirty_; }
    ValidationReport validate() const override {
        return validator_->validateCatalog(catalog_);
    }

private:
    struct HistoryEntry {
        std::string label;
        CatalogSnapshot snapshot;
    };

    void pushUndoSnapshot(std::string label) {
        undoStack_.push_back(HistoryEntry{std::move(label), catalog_});
    }

    void updateDirtyFlag() {
        dirty_ = !hasSavedBaseline_ || !(catalog_ == savedCatalog_);
    }

    std::unique_ptr<ICatalogRepository> repo_;
    std::unique_ptr<ICatalogManager> mgr_;
    std::unique_ptr<IProjectValidator> validator_;
    CatalogSnapshot catalog_;
    CatalogSnapshot savedCatalog_;
    bool hasSavedBaseline_ = true;
    std::optional<std::filesystem::path> filePath_;
    std::vector<HistoryEntry> undoStack_;
    std::vector<HistoryEntry> redoStack_;
    bool dirty_ = false;
};

}  // namespace

std::unique_ptr<ICatalogManager> createCatalogManager() {
    return std::make_unique<CatalogManager>();
}

std::unique_ptr<ICatalogSession> createCatalogSession() {
    return createCatalogSession(createCatalogRepository(),
                                createCatalogManager(),
                                createProjectValidator());
}

std::unique_ptr<ICatalogSession> createCatalogSession(
    std::unique_ptr<ICatalogRepository> repository,
    std::unique_ptr<ICatalogManager> manager,
    std::unique_ptr<IProjectValidator> validator) {
    return std::make_unique<CatalogSession>(std::move(repository),
                                            std::move(manager),
                                            std::move(validator));
}

}  // namespace irrigation::core
