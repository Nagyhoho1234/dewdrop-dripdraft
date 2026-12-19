// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

// Internal (core-only) helpers that keep entity references consistent when one node
// takes over from another ("replace node A by node B"), and when an entity that labels
// or tapes refer to disappears.
//
// References covered: pipe and wire endpoints, a tape's feed node (startNodeId) and the
// TARGET= id list of auto-label attributes ("AUTO_LABEL;TARGET=a,b;ORIG=x,y").

#pragma once

#include <optional>

#include "irrigation/contracts/project.hpp"

namespace irrigation::core::topology {

struct NodeReplaceOptions {
    // Rewrite auto-label TARGET= ids too. Off when `to` is a different kind of entity
    // that the labels' templates do not describe (e.g. a junction standing in for a
    // deleted outlet).
    bool remapLabelTargets = true;
};

struct NodeReplaceCounts {
    int pipeEnds = 0;
    int wireEnds = 0;
    int tapes = 0;
    int labels = 0;
};

// Redirects every reference to `from` onto `to`. Never erases anything; the caller
// erases `from` afterwards (when it should go). No-op when from == to.
NodeReplaceCounts replaceNodeReferences(Project& project,
                                        EntityId from,
                                        EntityId to,
                                        const NodeReplaceOptions& options = {});

// True when a tape uses `nodeId` as its feed node. Such a node must never be erased
// automatically (it would leave the tape's startNodeId dangling).
[[nodiscard]] bool isTapeFeedNode(const Project& project, EntityId nodeId);

// Rewrites auto-label targets equal to `from`: to `*to`, or dropped when `to` is
// nullopt. Labels left without any target are erased. Returns the number of labels
// changed (including erased ones).
int remapLabelTarget(Project& project, EntityId from, std::optional<EntityId> to);

}  // namespace irrigation::core::topology
