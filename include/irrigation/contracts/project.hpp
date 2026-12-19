// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

namespace irrigation::core {

// Largest entity UID that survives a JSON (IEEE double) round trip: 2^53 - 1.
inline constexpr EntityId kMaxEntityId = (EntityId{1} << 53) - 1;

inline constexpr std::uint32_t kCurrentProjectSchemaVersion = 1;

enum class DesignSize {
    Small,   // <= 100 m (330 ft)
    Medium,  // <= 500 m (1640 ft)
    Large    // > 500 m (1640 ft)
};

enum class PricingType {
    Wholesale,
    Retail,
    Multiplier
};

struct ClientDetails {
    std::string name;
    std::string address;
    std::string phone;
    std::string fax;
    std::string contact;
    UnknownData unknown;

    bool operator==(const ClientDetails& other) const = default;
};

struct CompanyDetails {
    std::string name;
    std::string address;
    std::string phone;
    std::string fax;
    std::string branch;
    UnknownData unknown;

    bool operator==(const CompanyDetails& other) const = default;
};

struct DesignDetails {
    std::string title;
    std::string description;
    std::string designer;
    std::string designDateIso;
    std::string startDateIso;          // #SDATE# (FQHelp §5.9.4.2)
    std::string endDateIso;            // #EDATE# (FQHelp §5.9.4.2)
    std::string approvalDateIso;       // #ADATE# (FQHelp §5.9.4.2)
    std::string representativeCompany; // #REPCO# (FQHelp §5.9.4.2)
    std::string representativeName;    // #REPNM# (FQHelp §5.9.4.2)
    std::string signatureName;         // #SIGNT# (FQHelp §5.9.4.2)
    std::string signatureTitle;        // #SIGTL# (FQHelp §5.9.4.2)
    std::string quoteNumber;
    std::string jobAddress;
    std::string notes;
    double laborHours = 0.0;  // #LHRS# (FQHelp §5.9.4.2)
    double mileage = 0.0;     // #MILE# (FQHelp §5.9.4.2)
    UnknownData unknown;

    bool operator==(const DesignDetails& other) const = default;
};

struct DesignParameters {
    double maxZonePipeVelocityMs = 2.0;      // FQHelp Fig 5-117/5-119 (REF-VER-05)
    double maxMainlinePipeVelocityMs = 1.5;  // FQHelp Fig 5-117/5-119 (REF-VER-05)
    int maxVelocityIterations = 1000;        // FQHelp Fig 5-117/5-119 (REF-VER-05)
    double mainlineAnalysisFactor = 0.001;
    double demGridSizeM = 0.0;  // 0 = auto
    int maxContoursForInterpolation = 20;
    double contourSimplificationToleranceM = 0.5;
    double autoheadMinSpacingPct = 40.0;
    double autoheadMaxSpacingPct = 60.0;
    PricingType defaultPricingType = PricingType::Wholesale;
    double wholesaleMarginPct = 0.0;
    double retailDiscountPct = 0.0;
    UnknownData unknown;

    bool operator==(const DesignParameters& other) const = default;
};

struct WorkspaceSettings {
    bool userOriginEnabled = false;
    Point2D userOrigin{0.0, 0.0};
    double baseDatabaseSymbolSizeM = 0.5;
    double defaultPipeLineWidth = 1.0;
    bool createWettedRadii = true;
    double gridSpacingX = 1.0;
    double gridSpacingY = 1.0;
    Point2D gridOrigin{0.0, 0.0};
    bool displayGridPoints = false;
    double orthoAngleDeg = 0.0;
    double snapTolerancePaperMm = 2.0;
    double minSnapToleranceM = 0.05;
    double maxSnapToleranceM = 2.0;
    UnknownData unknown;

    bool operator==(const WorkspaceSettings& other) const = default;
};

struct AutoBackupSettings {
    bool enabled = true;
    int intervalMinutes = 10;
    std::string backupDirectory;
    int retentionDays = 7;  // Valid range: 1..365
    UnknownData unknown;

    bool operator==(const AutoBackupSettings& other) const = default;
};

struct ProjectMetadata {
    std::string projectName = "Untitled";
    DesignSize designSize = DesignSize::Medium;
    ClientDetails client;
    CompanyDetails company;
    DesignDetails designDetails;
    UnknownData unknown;

    bool operator==(const ProjectMetadata& other) const = default;
};

struct Project {
    std::uint32_t schemaVersion = kCurrentProjectSchemaVersion;
    ProjectMetadata metadata;
    UnitSettings units = UnitSettings::fromPreset(UnitPreset::Metric);
    DesignParameters designParameters;
    WorkspaceSettings workspace;
    AutoBackupSettings autoBackup;

    std::vector<Layer> layers;
    std::vector<LayerGroup> layerGroups;
    std::vector<SavedView> savedViews;
    CurrentLayerOverrides currentLayerOverrides;

    CatalogSnapshot catalog;

    EntityId nextEntityUid = 1;
    std::map<EntityId, EntityVariant> entities;

    std::vector<Diagnostic> lastDesignDiagnostics;
    std::string persistedUiSettingsJson;  // Opaque JSON blob for UI workflow settings
    std::vector<std::string> unknownEntitiesJson;
    UnknownData unknown;

    // Runtime-only session flag (not required in saved schema).
    bool isBackupSession = false;

    static Project createNew(UnitPreset preset = UnitPreset::Metric,
                             DesignSize size = DesignSize::Medium);

    // Returns kInvalidEntityId when the UID space is exhausted (never wraps).
    EntityId allocateUid();
    // Returns kInvalidEntityId (entity not added) when uid space is exhausted or uid > kMaxEntityId.
    EntityId addEntity(EntityVariant entity);
    [[nodiscard]] const EntityVariant* findEntity(EntityId id) const;
    [[nodiscard]] EntityVariant* findEntityMutable(EntityId id);

    bool operator==(const Project& other) const = default;
};

}  // namespace irrigation::core
