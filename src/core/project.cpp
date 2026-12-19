// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/project.hpp"

#include <utility>

namespace irrigation::core {

Project Project::createNew(UnitPreset preset, DesignSize size) {
    Project p;
    p.schemaVersion = kCurrentProjectSchemaVersion;
    p.metadata.projectName = "Untitled";
    p.metadata.designSize = size;
    p.units = UnitSettings::fromPreset(preset);
    p.layers = createBuiltInLayers();
    p.nextEntityUid = 1;
    return p;
}

EntityId Project::allocateUid() {
    if (nextEntityUid == kInvalidEntityId) {
        nextEntityUid = 1;
    }
    if (nextEntityUid > kMaxEntityId) {
        return kInvalidEntityId;
    }
    return nextEntityUid++;
}

EntityId Project::addEntity(EntityVariant entity) {
    EntityBase& base = getEntityBaseMutable(entity);
    if (base.uid == kInvalidEntityId) {
        base.uid = allocateUid();
        if (base.uid == kInvalidEntityId) {
            return kInvalidEntityId;
        }
    } else if (base.uid > kMaxEntityId) {
        return kInvalidEntityId;
    } else if (base.uid >= nextEntityUid) {
        nextEntityUid = base.uid + 1;
    }
    if (base.layer.empty()) {
        base.layer = defaultLayerForEntityType(getEntityType(entity));
    }
    const EntityId id = base.uid;
    entities.insert_or_assign(id, std::move(entity));
    return id;
}

const EntityVariant* Project::findEntity(EntityId id) const {
    auto it = entities.find(id);
    return it == entities.end() ? nullptr : &it->second;
}

EntityVariant* Project::findEntityMutable(EntityId id) {
    auto it = entities.find(id);
    return it == entities.end() ? nullptr : &it->second;
}

}  // namespace irrigation::core
