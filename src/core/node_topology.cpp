// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "node_topology.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <string>
#include <string_view>
#include <vector>

namespace irrigation::core::topology {

namespace {

std::string_view trimAscii(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool equalsIgnoreCaseAscii(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::toupper(static_cast<unsigned char>(x)) ==
                      std::toupper(static_cast<unsigned char>(y));
           });
}

std::optional<EntityId> parseIdStrict(std::string_view sv) {
    sv = trimAscii(sv);
    if (sv.empty() || sv.front() < '0' || sv.front() > '9') {
        return std::nullopt;
    }
    EntityId value = 0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);
    if (ec != std::errc{} || ptr != sv.data() + sv.size()) {
        return std::nullopt;
    }
    return value;
}

std::vector<std::string> splitOn(const std::string& s, char sep) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = s.find(sep, start);
        if (pos == std::string::npos) {
            parts.push_back(s.substr(start));
            break;
        }
        parts.push_back(s.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

struct TargetRewrite {
    bool changed = false;
    int targetsBefore = 0;
    int targetsAfter = 0;
};

// Maps the TARGET= ids of an "AUTO_LABEL;TARGET=a,b;..." attribute string: `from`
// becomes `to` (or is dropped). Duplicates produced by the mapping are collapsed;
// tokens that are not ids are kept verbatim.
TargetRewrite rewriteTargets(std::string& attrs, EntityId from, std::optional<EntityId> to) {
    TargetRewrite result;
    if (attrs.empty()) {
        return result;
    }
    std::vector<std::string> parts = splitOn(attrs, ';');
    if (!equalsIgnoreCaseAscii(trimAscii(parts[0]), "AUTO_LABEL")) {
        return result;
    }
    for (std::size_t i = 1; i < parts.size(); ++i) {
        const std::size_t eq = parts[i].find('=');
        if (eq == std::string::npos ||
            !equalsIgnoreCaseAscii(trimAscii(std::string_view(parts[i]).substr(0, eq)),
                                   "TARGET")) {
            continue;
        }
        bool touched = false;
        std::vector<std::string> kept;
        std::vector<EntityId> keptIds;
        for (const std::string& tok : splitOn(parts[i].substr(eq + 1), ',')) {
            const auto id = parseIdStrict(tok);
            if (!id.has_value()) {
                kept.push_back(tok);
                continue;
            }
            ++result.targetsBefore;
            if (*id != from) {
                keptIds.push_back(*id);
                kept.push_back(tok);
                ++result.targetsAfter;
                continue;
            }
            touched = true;
            if (!to.has_value() ||
                std::find(keptIds.begin(), keptIds.end(), *to) != keptIds.end()) {
                continue;  // dropped, or already a target
            }
            keptIds.push_back(*to);
            kept.push_back(std::to_string(*to));
            ++result.targetsAfter;
        }
        if (!touched) {
            continue;
        }
        std::string joined;
        for (std::size_t k = 0; k < kept.size(); ++k) {
            if (k > 0) {
                joined += ',';
            }
            joined += kept[k];
        }
        parts[i] = parts[i].substr(0, eq + 1) + joined;
        result.changed = true;
    }
    if (result.changed) {
        std::string out;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (i > 0) {
                out += ';';
            }
            out += parts[i];
        }
        attrs = std::move(out);
    }
    return result;
}

bool isAutoLabelPrimitive(const EntityVariant& ent) {
    const auto* geo = std::get_if<GeometricPrimitiveEntity>(&ent);
    return geo != nullptr && geo->styleName == "AUTO_LABEL";
}

}  // namespace

NodeReplaceCounts replaceNodeReferences(Project& project,
                                        EntityId from,
                                        EntityId to,
                                        const NodeReplaceOptions& options) {
    NodeReplaceCounts counts;
    if (from == to) {
        return counts;
    }
    for (auto& [id, ent] : project.entities) {
        (void)id;
        if (auto* pipe = std::get_if<PipeEntity>(&ent)) {
            if (pipe->startNodeId == from) {
                pipe->startNodeId = to;
                ++counts.pipeEnds;
            }
            if (pipe->endNodeId == from) {
                pipe->endNodeId = to;
                ++counts.pipeEnds;
            }
        } else if (auto* wire = std::get_if<WireEntity>(&ent)) {
            if (wire->startNodeId == from) {
                wire->startNodeId = to;
                ++counts.wireEnds;
            }
            if (wire->endNodeId == from) {
                wire->endNodeId = to;
                ++counts.wireEnds;
            }
        } else if (auto* tape = std::get_if<TapeEntity>(&ent)) {
            if (tape->startNodeId == from) {
                tape->startNodeId = to;
                ++counts.tapes;
            }
        }
    }
    if (options.remapLabelTargets) {
        counts.labels = remapLabelTarget(project, from, to);
    }
    return counts;
}

bool isTapeFeedNode(const Project& project, EntityId nodeId) {
    if (nodeId == kInvalidEntityId) {
        return false;
    }
    for (const auto& [id, ent] : project.entities) {
        (void)id;
        if (const auto* tape = std::get_if<TapeEntity>(&ent)) {
            if (tape->startNodeId == nodeId) {
                return true;
            }
        }
    }
    return false;
}

int remapLabelTarget(Project& project, EntityId from, std::optional<EntityId> to) {
    int changed = 0;
    std::vector<EntityId> orphans;
    for (auto& [id, ent] : project.entities) {
        const auto r = rewriteTargets(getEntityBaseMutable(ent).userAttributes, from, to);
        if (!r.changed) {
            continue;
        }
        ++changed;
        if (r.targetsBefore > 0 && r.targetsAfter == 0 && isAutoLabelPrimitive(ent)) {
            orphans.push_back(id);
        }
    }
    for (EntityId id : orphans) {
        project.entities.erase(id);
    }
    return changed;
}

}  // namespace irrigation::core::topology
