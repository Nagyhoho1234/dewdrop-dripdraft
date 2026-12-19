// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/catalog.hpp"

#include <cmath>

namespace irrigation::core {

bool portsCanMate(const ConnectionPort& a, const ConnectionPort& b) {
    if (a.isNone() || b.isNone() || a.isEmpty() || b.isEmpty()) {
        return false;
    }
    if (a.matchingCode.empty() || b.matchingCode.empty()) {
        return false;
    }
    if (std::abs(a.nominalDiameterMm - b.nominalDiameterMm) > 1e-6) {
        return false;
    }
    if (a.matchingCode != b.matchingCode || a.connectionType != b.connectionType) {
        return false;
    }
    return (a.gender == ConnectionGender::Male && b.gender == ConnectionGender::Female) ||
           (a.gender == ConnectionGender::Female && b.gender == ConnectionGender::Male);
}

}  // namespace irrigation::core
