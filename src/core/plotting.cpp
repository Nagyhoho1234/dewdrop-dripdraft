// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/plotting.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "irrigation/contracts/units.hpp"

namespace irrigation::core {

namespace {

using json = nlohmann::json;

std::string toUpperAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char ch : sv) {
        out.push_back(static_cast<char>(std::toupper(ch)));
    }
    return out;
}

std::string toLowerAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

std::string formatNumberClean(double value, int decimals = 2) {
    if (!std::isfinite(value)) {
        return "0";
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(decimals) << value;
    std::string s = oss.str();
    const auto dot = s.find('.');
    if (dot != std::string::npos) {
        while (!s.empty() && s.back() == '0') {
            s.pop_back();
        }
        if (!s.empty() && s.back() == '.') {
            s.pop_back();
        }
    }
    if (s == "-0") {
        return "0";
    }
    return localizeDecimalPoint(std::move(s));  // plot text is user-facing
}

std::string formatCurrency(double value) {
    if (!std::isfinite(value)) {
        return localizeDecimalPoint("0.00");
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(2) << value;
    return localizeDecimalPoint(oss.str());
}

// ---------- Enum string conversions ----------

std::string toString(PaperSize s) {
    switch (s) {
        case PaperSize::A4: return "A4";
        case PaperSize::A3: return "A3";
        case PaperSize::A2: return "A2";
        case PaperSize::A1: return "A1";
        case PaperSize::Letter: return "Letter";
        case PaperSize::Legal: return "Legal";
        case PaperSize::Tabloid: return "Tabloid";
        case PaperSize::ArchD: return "ArchD";
    }
    return "A3";
}

PaperSize parsePaperSize(const std::string& s) {
    if (s == "A4") return PaperSize::A4;
    if (s == "A3") return PaperSize::A3;
    if (s == "A2") return PaperSize::A2;
    if (s == "A1") return PaperSize::A1;
    if (s == "Letter") return PaperSize::Letter;
    if (s == "Legal") return PaperSize::Legal;
    if (s == "Tabloid") return PaperSize::Tabloid;
    if (s == "ArchD") return PaperSize::ArchD;
    throw json::other_error::create(501, "Unknown paper size: " + s, nullptr);
}

std::string toString(PageOrientation o) {
    return o == PageOrientation::Portrait ? "Portrait" : "Landscape";
}

PageOrientation parsePageOrientation(const std::string& s) {
    if (s == "Portrait") return PageOrientation::Portrait;
    if (s == "Landscape") return PageOrientation::Landscape;
    throw json::other_error::create(501, "Unknown page orientation: " + s, nullptr);
}

std::string toString(LegendKind k) {
    switch (k) {
        case LegendKind::Pipe: return "Pipe";
        case LegendKind::Symbol: return "Symbol";
        case LegendKind::Combined: return "Combined";
    }
    return "Combined";
}

LegendKind parseLegendKind(const std::string& s) {
    if (s == "Pipe") return LegendKind::Pipe;
    if (s == "Symbol") return LegendKind::Symbol;
    if (s == "Combined") return LegendKind::Combined;
    throw json::other_error::create(501, "Unknown legend kind: " + s, nullptr);
}

std::string toString(LegendOrder o) {
    switch (o) {
        case LegendOrder::CatalogSortOrder: return "CatalogSortOrder";
        case LegendOrder::Alphabetical: return "Alphabetical";
        case LegendOrder::DiameterAscending: return "DiameterAscending";
    }
    return "CatalogSortOrder";
}

LegendOrder parseLegendOrder(const std::string& s) {
    if (s == "CatalogSortOrder") return LegendOrder::CatalogSortOrder;
    if (s == "Alphabetical") return LegendOrder::Alphabetical;
    if (s == "DiameterAscending") return LegendOrder::DiameterAscending;
    throw json::other_error::create(501, "Unknown legend order: " + s, nullptr);
}

// ---------- JSON serialization ----------

json rectToJson(const PlotRectMm& r) {
    return json{
        {"heightMm", r.heightMm},
        {"widthMm", r.widthMm},
        {"xMm", r.xMm},
        {"yMm", r.yMm}};
}

PlotRectMm rectFromJson(const json& j) {
    PlotRectMm r;
    r.xMm = j.value("xMm", 0.0);
    r.yMm = j.value("yMm", 0.0);
    r.widthMm = j.value("widthMm", 0.0);
    r.heightMm = j.value("heightMm", 0.0);
    return r;
}

json templateToJson(const PlotTemplate& tpl) {
    json legendsJson = json::array();
    for (const auto& lg : tpl.legends) {
        legendsJson.push_back(json{
            {"betweenLineSpacingPct", lg.betweenLineSpacingPct},
            {"boundsMm", rectToJson(lg.boundsMm)},
            {"kind", toString(lg.kind)},
            {"order", toString(lg.order)},
            {"orderIndex", lg.orderIndex},
            {"title", lg.title}});
    }

    json fieldsJson = json::array();
    for (const auto& f : tpl.titleBlockFields) {
        fieldsJson.push_back(json{
            {"boundsMm", rectToJson(f.boundsMm)},
            {"fontHeightMm", f.fontHeightMm},
            {"key", f.key},
            {"templateText", f.templateText}});
    }

    json fillsJson = json::array();
    for (const auto& fill : tpl.maskingFillsMm) {
        fillsJson.push_back(rectToJson(fill));
    }

    return json{
        {"activeAreaMm", rectToJson(tpl.activeAreaMm)},
        {"keepFills", tpl.keepFills},
        {"legends", legendsJson},
        {"maskingFillsMm", fillsJson},
        {"name", tpl.name},
        {"orientation", toString(tpl.orientation)},
        {"paperSize", toString(tpl.paperSize)},
        {"titleBlockFields", fieldsJson}};
}

PlotTemplate templateFromJson(const json& j) {
    if (!j.is_object()) {
        throw json::type_error::create(302, "PlotTemplate root must be a JSON object", &j);
    }
    PlotTemplate tpl;
    tpl.name = j.at("name").get<std::string>();
    tpl.paperSize = parsePaperSize(j.at("paperSize").get<std::string>());
    tpl.orientation = parsePageOrientation(j.at("orientation").get<std::string>());
    if (j.contains("activeAreaMm")) {
        tpl.activeAreaMm = rectFromJson(j.at("activeAreaMm"));
    }
    tpl.keepFills = j.value("keepFills", true);

    if (j.contains("legends")) {
        for (const auto& lj : j.at("legends")) {
            LegendSpec lg;
            lg.kind = parseLegendKind(lj.at("kind").get<std::string>());
            lg.order = parseLegendOrder(lj.at("order").get<std::string>());
            lg.betweenLineSpacingPct = lj.value("betweenLineSpacingPct", 120.0);
            if (lj.contains("boundsMm")) {
                lg.boundsMm = rectFromJson(lj.at("boundsMm"));
            }
            lg.title = lj.value("title", std::string("Legend"));
            lg.orderIndex = lj.value("orderIndex", 1);
            tpl.legends.push_back(std::move(lg));
        }
    }

    if (j.contains("titleBlockFields")) {
        for (const auto& fj : j.at("titleBlockFields")) {
            TitleBlockField f;
            f.key = fj.value("key", std::string{});
            f.templateText = fj.value("templateText", std::string{});
            if (fj.contains("boundsMm")) {
                f.boundsMm = rectFromJson(fj.at("boundsMm"));
            }
            f.fontHeightMm = fj.value("fontHeightMm", 3.5);
            tpl.titleBlockFields.push_back(std::move(f));
        }
    }

    if (j.contains("maskingFillsMm")) {
        for (const auto& rj : j.at("maskingFillsMm")) {
            tpl.maskingFillsMm.push_back(rectFromJson(rj));
        }
    }
    return tpl;
}

// ---------- File helpers ----------

bool isFileReadOnly(const std::filesystem::path& filePath) {
    std::error_code ec;
    if (!std::filesystem::exists(filePath, ec) || ec) {
        return false;
    }
    const auto st = std::filesystem::status(filePath, ec);
    if (ec) {
        return false;
    }
    const auto writeBits = std::filesystem::perms::owner_write |
                           std::filesystem::perms::group_write |
                           std::filesystem::perms::others_write;
    return (st.permissions() & writeBits) == std::filesystem::perms::none;
}

std::filesystem::path makeUniqueTempPath(const std::filesystem::path& targetPath) {
    static std::atomic<std::uint64_t> counter{0};
    const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto seq = counter.fetch_add(1, std::memory_order_relaxed);
    std::filesystem::path tmp = targetPath;
    tmp += ".tmp." + std::to_string(tick) + "." + std::to_string(seq);
    return tmp;
}

// ---------- Catalog lookups ----------

template <typename T>
const T* findCatalogById(const std::vector<T>& items, const CatalogItemId& id) {
    if (id.empty()) {
        return nullptr;
    }
    for (const auto& item : items) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

bool resolvePlotKeyword(const std::string& rawKeyword,
                        const Project& project,
                        const PlotContext& ctx,
                        std::string& outValue) {
    const std::string kw = toUpperAscii(rawKeyword);
    const auto& co = project.metadata.company;
    const auto& cl = project.metadata.client;
    const auto& dd = project.metadata.designDetails;

    // Company details
    if (kw == "FLAG" || kw == "CONA" || kw == "COLN" || kw == "COSN") {
        outValue = co.name;
        return true;
    }
    if (kw == "COAD") { outValue = co.address; return true; }
    if (kw == "COPH") { outValue = co.phone; return true; }
    if (kw == "COFA") { outValue = co.fax; return true; }

    // Branch details
    if (kw == "BRCO" || kw == "BRNM" || kw == "BRAP") { outValue = co.branch; return true; }
    if (kw == "BRCI") { outValue = co.address; return true; }
    if (kw == "BRPH") { outValue = co.phone; return true; }
    if (kw == "BRFX") { outValue = co.fax; return true; }
    if (kw == "BRCT") { outValue = co.name; return true; }

    // Project / plan details
    if (kw == "NUMB") {
        outValue = !ctx.projectFileName.empty() ? ctx.projectFileName : project.metadata.projectName;
        return true;
    }
    if (kw == "SCLE" || kw == "SCAL") {
        const double denom = ctx.printScaleDenominator > 0.0 ? ctx.printScaleDenominator : 100.0;
        // #SCLE# = numeric denominator only; #SCAL# = full formatted scale string.
        outValue = (kw == "SCLE") ? formatNumberClean(denom, 2)
                                  : "1:" + formatNumberClean(denom, 2);
        return true;
    }
    if (kw == "SITE") {
        outValue = !dd.title.empty() ? dd.title : project.metadata.projectName;
        return true;
    }
    if (kw == "DESC") { outValue = dd.description; return true; }
    if (kw == "REPN") { outValue = dd.representativeName; return true; }
    if (kw == "REPC") { outValue = dd.representativeCompany; return true; }
    if (kw == "JADR") { outValue = dd.jobAddress; return true; }
    if (kw == "LABR") { outValue = formatNumberClean(dd.laborHours, 2); return true; }
    if (kw == "ICOS") { outValue = formatCurrency(ctx.installCost); return true; }
    if (kw == "DSGN") { outValue = dd.designer; return true; }
    if (kw == "SIGN") { outValue = dd.signatureName; return true; }
    if (kw == "SIGT") { outValue = dd.signatureTitle; return true; }
    if (kw == "SYSD") { outValue = ctx.currentDateIso; return true; }
    if (kw == "FILE") { outValue = ctx.projectFileName; return true; }
    if (kw == "BRNA") { outValue = co.branch; return true; }
    if (kw == "CLCD") { outValue = cl.name.substr(0, 3); return true; }
    if (kw == "CLWP") { outValue = cl.phone; return true; }
    if (kw == "CLFX") { outValue = cl.fax; return true; }
    if (kw == "COFX") { outValue = co.fax; return true; }
    if (kw == "DATE" || kw == "XDTE") {
        outValue = !dd.designDateIso.empty() ? dd.designDateIso : ctx.currentDateIso;
        return true;
    }
    if (kw == "CDAT" || kw == "LDAT") {
        outValue = !ctx.currentDateIso.empty() ? ctx.currentDateIso : dd.designDateIso;
        return true;
    }
    if (kw == "DESG" || kw == "DESR") { outValue = dd.designer; return true; }
    if (kw == "TITL") {
        outValue = !dd.title.empty() ? dd.title : project.metadata.projectName;
        return true;
    }
    if (kw == "DDES") { outValue = dd.description; return true; }
    if (kw == "NOTE") { outValue = dd.notes; return true; }
    if (kw == "JOAD") { outValue = dd.jobAddress; return true; }
    if (kw == "QNUM") { outValue = dd.quoteNumber; return true; }

    // Client details
    if (kw == "CLNT" || kw == "CLNA" || kw == "CLSN") { outValue = cl.name; return true; }
    if (kw == "CLAD") { outValue = cl.address; return true; }
    if (kw == "CLHP" || kw == "CLPH") { outValue = cl.phone; return true; }
    if (kw == "CLFA") { outValue = cl.fax; return true; }
    if (kw == "CLCO") { outValue = cl.contact; return true; }

    // Schedule / representative / costing / signature fields
    if (kw == "SDATE") { outValue = dd.startDateIso; return true; }
    if (kw == "EDATE") { outValue = dd.endDateIso; return true; }
    if (kw == "ADATE") { outValue = dd.approvalDateIso; return true; }
    if (kw == "REPCO") { outValue = dd.representativeCompany; return true; }
    if (kw == "REPNM") { outValue = dd.representativeName; return true; }
    if (kw == "LHRS") { outValue = formatNumberClean(dd.laborHours, 2); return true; }
    if (kw == "MILE") { outValue = formatNumberClean(dd.mileage, 2); return true; }
    if (kw == "ICOST") { outValue = formatCurrency(ctx.installCost); return true; }
    if (kw == "LCOST") { outValue = formatCurrency(ctx.laborCost); return true; }
    if (kw == "MCOST") { outValue = formatCurrency(ctx.materialCost); return true; }
    if (kw == "TAXR") { outValue = formatCurrency(ctx.taxRatePct); return true; }
    if (kw == "SIGNT") { outValue = dd.signatureName; return true; }
    if (kw == "SIGTL") { outValue = dd.signatureTitle; return true; }

    return false;
}

std::vector<Point2D> makeRectCorners(const Point2D& origin,
                                     const PlotRectMm& rectMm,
                                     double scaleDenom) {
    const double s = scaleDenom / 1000.0;
    const double x0 = origin.x + rectMm.xMm * s;
    const double y0 = origin.y + rectMm.yMm * s;
    const double x1 = x0 + rectMm.widthMm * s;
    const double y1 = y0 + rectMm.heightMm * s;
    return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
}

// ---------- Concrete Plot Layout Engine ----------

class PlotLayoutEngine final : public IPlotLayoutEngine {
public:
    PlotTemplate createDefaultTemplate(PaperSize size,
                                       PageOrientation orientation) const override {
        const PaperDimensionsMm dims = paperDimensionsMm(size, orientation);
        PlotTemplate tpl;
        tpl.name = "Standard " + toString(size) + " " + toString(orientation);
        tpl.paperSize = size;
        tpl.orientation = orientation;

        const double margin = 10.0;
        const double gap = 5.0;
        const double titleH = std::min(40.0, dims.heightMm * 0.2);
        const double legendW = std::min(65.0, dims.widthMm * 0.25);

        const double activeX = margin;
        const double activeY = margin + titleH + gap;
        const double activeW = std::max(10.0, dims.widthMm - 2.0 * margin - legendW - gap);
        const double activeH = std::max(10.0, dims.heightMm - activeY - margin);
        tpl.activeAreaMm = PlotRectMm{activeX, activeY, activeW, activeH};

        LegendSpec legend;
        legend.kind = LegendKind::Combined;
        legend.order = LegendOrder::CatalogSortOrder;
        legend.betweenLineSpacingPct = 120.0;
        legend.title = "Legend";
        legend.boundsMm = PlotRectMm{
            activeX + activeW + gap,
            activeY,
            legendW,
            activeH};
        tpl.legends.push_back(std::move(legend));

        const PlotRectMm titleBand{margin, margin, dims.widthMm - 2.0 * margin, titleH};
        tpl.maskingFillsMm.push_back(titleBand);
        tpl.keepFills = true;

        const double colW = titleBand.widthMm / 4.0;
        const double rowH = titleBand.heightMm / 2.0;

        tpl.titleBlockFields = {
            TitleBlockField{
                "TITLE", "#TITL#",
                PlotRectMm{titleBand.xMm + 2.0, titleBand.yMm + rowH + 2.0, colW - 4.0, rowH - 4.0},
                4.5},
            TitleBlockField{
                "CLIENT", "#CLNA#",
                PlotRectMm{titleBand.xMm + colW + 2.0, titleBand.yMm + rowH + 2.0, colW - 4.0, rowH - 4.0},
                3.5},
            TitleBlockField{
                "COMPANY", "#CONA#",
                PlotRectMm{titleBand.xMm + 2.0 * colW + 2.0, titleBand.yMm + rowH + 2.0, colW - 4.0, rowH - 4.0},
                3.5},
            TitleBlockField{
                "DESIGNER", "#DESG#",
                PlotRectMm{titleBand.xMm + 3.0 * colW + 2.0, titleBand.yMm + rowH + 2.0, colW - 4.0, rowH - 4.0},
                3.5},
            TitleBlockField{
                "DATE", "#DATE#",
                PlotRectMm{titleBand.xMm + 2.0, titleBand.yMm + 2.0, colW - 4.0, rowH - 4.0},
                3.0},
            TitleBlockField{
                "SCALE", "#SCAL#",
                PlotRectMm{titleBand.xMm + colW + 2.0, titleBand.yMm + 2.0, colW - 4.0, rowH - 4.0},
                3.0},
            TitleBlockField{
                "NUMBER", "#NUMB#",
                PlotRectMm{titleBand.xMm + 2.0 * colW + 2.0, titleBand.yMm + 2.0, 2.0 * colW - 4.0, rowH - 4.0},
                3.0}};

        return tpl;
    }

    Status saveTemplateToFile(const PlotTemplate& tpl,
                                const std::filesystem::path& filePath) const override {
        if (isFileReadOnly(filePath)) {
            return Status::failure(
                ErrorCode::ReadOnlyFile,
                "Plot template file is read-only: " + filePath.string());
        }

        const std::string serialized = templateToJson(tpl).dump(2) + "\n";

        std::error_code ec;
        const auto parent = filePath.parent_path();
        if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
            std::filesystem::create_directories(parent, ec);
            if (ec) {
                return Status::failure(
                    ErrorCode::IoError,
                    "Failed to create directory '" + parent.string() + "': " + ec.message());
            }
        }

        const std::filesystem::path tmpPath = makeUniqueTempPath(filePath);
        {
            std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) {
                return Status::failure(
                    ErrorCode::IoError,
                    "Failed to open temporary file for writing: " + tmpPath.string());
            }
            ofs.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
            ofs.flush();
            if (!ofs.good()) {
                ofs.close();
                std::filesystem::remove(tmpPath, ec);
                return Status::failure(
                    ErrorCode::IoError,
                    "Failed to write plot template temporary file: " + tmpPath.string());
            }
            ofs.close();
        }

        std::filesystem::rename(tmpPath, filePath, ec);
        if (ec) {
            std::error_code rmEc;
            std::filesystem::remove(tmpPath, rmEc);
            return Status::failure(
                ErrorCode::IoError,
                "Failed to replace plot template file '" + filePath.string() +
                    "': " + ec.message());
        }

        return Status::success();
    }

    Result<PlotTemplate> loadTemplateFromFile(
        const std::filesystem::path& filePath) const override {
        std::error_code ec;
        if (!std::filesystem::exists(filePath, ec)) {
            return Result<PlotTemplate>::failure(
                ErrorCode::FileNotFound,
                "Plot template file not found: " + filePath.string());
        }

        std::ifstream ifs(filePath, std::ios::binary);
        if (!ifs.is_open()) {
            return Result<PlotTemplate>::failure(
                ErrorCode::IoError,
                "Failed to open plot template file: " + filePath.string());
        }

        std::ostringstream oss;
        oss << ifs.rdbuf();
        if (ifs.bad()) {
            return Result<PlotTemplate>::failure(
                ErrorCode::IoError,
                "Failed to read plot template file: " + filePath.string());
        }

        try {
            const json parsed = json::parse(oss.str());
            return Result<PlotTemplate>::success(templateFromJson(parsed));
        } catch (const std::exception& ex) {
            return Result<PlotTemplate>::failure(
                ErrorCode::ParseError,
                std::string("Failed to parse plot template JSON: ") + ex.what());
        }
    }

    std::vector<LegendEntry> collectLegendEntries(const Project& project,
                                                  const LegendSpec& spec) const override {
        std::vector<LegendEntry> entries;
        const bool wantPipes = (spec.kind == LegendKind::Pipe || spec.kind == LegendKind::Combined);
        const bool wantSymbols =
            (spec.kind == LegendKind::Symbol || spec.kind == LegendKind::Combined);

        std::set<std::string> seenPipes;
        std::set<std::string> seenSymbols;

        const std::string diaUnit = lengthUnitSymbol(project.units.diameter);

        for (const auto& [id, ent] : project.entities) {
            (void)id;
            if (wantPipes) {
                if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                    if (pipe->catalogPipeId.empty() ||
                        seenPipes.contains(pipe->catalogPipeId)) {
                        continue;
                    }
                    const auto* cat = findCatalogById(project.catalog.pipes, pipe->catalogPipeId);
                    if (!cat) {
                        continue;
                    }
                    seenPipes.insert(pipe->catalogPipeId);
                    LegendEntry le;
                    le.isPipe = true;
                    le.label = cat->base.description;
                    const double diaVal = convertLength(
                        cat->nominalDiameterMm, LengthUnit::Millimeter, project.units.diameter);
                    le.detail = formatNumberClean(diaVal, 2) + " " + diaUnit;
                    le.color = cat->base.visual.plottingColor;
                    le.lineType = cat->base.visual.plottingLineType;
                    le.diameterMm = cat->nominalDiameterMm;
                    le.sortOrder = cat->base.sortOrder;
                    entries.push_back(std::move(le));
                    continue;
                }
                if (const auto* tape = std::get_if<TapeEntity>(&ent)) {
                    const std::string dedupKey = "TAPE:" + tape->catalogTapeId;
                    if (tape->catalogTapeId.empty() || seenPipes.contains(dedupKey)) {
                        continue;
                    }
                    const auto* cat = findCatalogById(project.catalog.tapes, tape->catalogTapeId);
                    if (!cat) {
                        continue;
                    }
                    seenPipes.insert(dedupKey);
                    LegendEntry le;
                    le.isPipe = true;
                    le.label = cat->base.description;
                    const double diaVal = convertLength(
                        cat->nominalDiameterMm, LengthUnit::Millimeter, project.units.diameter);
                    le.detail = formatNumberClean(diaVal, 2) + " " + diaUnit;
                    le.color = cat->base.visual.plottingColor;
                    le.lineType = cat->base.visual.plottingLineType;
                    le.diameterMm = cat->nominalDiameterMm;
                    le.sortOrder = cat->base.sortOrder;
                    entries.push_back(std::move(le));
                    continue;
                }
            }

            if (wantSymbols) {
                auto addSymbol = [&](const std::string& dedupKey,
                                     const std::string& label,
                                     const std::string& symName,
                                     const ColorRgba& color,
                                     int sortOrder) {
                    if (seenSymbols.contains(dedupKey)) {
                        return;
                    }
                    seenSymbols.insert(dedupKey);
                    LegendEntry le;
                    le.isPipe = false;
                    le.label = label;
                    le.symbolName = symName;
                    le.color = color;
                    le.lineType = 1;
                    le.diameterMm = 0.0;
                    le.sortOrder = sortOrder;
                    entries.push_back(std::move(le));
                };

                if (const auto* ws = std::get_if<WaterSupplyEntity>(&ent)) {
                    const std::string sym =
                        ws->symbolName.empty() ? "WATER_SUPPLY" : ws->symbolName;
                    addSymbol("WS:" + sym,
                              ws->name.empty() ? "Water Supply" : ws->name,
                              sym,
                              ws->color,
                              100);
                } else if (const auto* cv = std::get_if<ControlValveEntity>(&ent)) {
                    const auto* cat = findCatalogById(project.catalog.valves, cv->catalogValveId);
                    const std::string key = "CV:" + (cat ? cat->base.id : cv->zoneName);
                    const std::string label =
                        cat ? cat->base.description : (cv->zoneName.empty() ? "Control Valve" : cv->zoneName);
                    const std::string sym =
                        (cat && !cat->base.visual.plottingSymbol.empty())
                            ? cat->base.visual.plottingSymbol
                            : "CONTROL_VALVE";
                    const ColorRgba col =
                        cat ? cat->base.visual.plottingColor : ColorRgba{0, 0, 0, 255};
                    const int sortOrd = cat ? cat->base.sortOrder : 10000;
                    addSymbol(key, label, sym, col, sortOrd);
                } else if (const auto* out = std::get_if<OutletEntity>(&ent)) {
                    const auto* cat = findCatalogById(project.catalog.outlets, out->catalogOutletId);
                    if (!cat) {
                        continue;
                    }
                    const std::string sym =
                        cat->base.visual.plottingSymbol.empty() ? "OUTLET"
                                                                : cat->base.visual.plottingSymbol;
                    addSymbol("OUT:" + cat->base.id,
                              cat->base.description,
                              sym,
                              cat->base.visual.plottingColor,
                              cat->base.sortOrder);
                } else if (const auto* pump = std::get_if<PumpEntity>(&ent)) {
                    const auto* cat = findCatalogById(project.catalog.pumps, pump->catalogPumpId);
                    if (!cat) {
                        continue;
                    }
                    const std::string sym =
                        cat->base.visual.plottingSymbol.empty() ? "PUMP"
                                                                : cat->base.visual.plottingSymbol;
                    addSymbol("PUMP:" + cat->base.id,
                              cat->base.description,
                              sym,
                              cat->base.visual.plottingColor,
                              cat->base.sortOrder);
                } else if (const auto* misc = std::get_if<MiscHydraulicEntity>(&ent)) {
                    const auto* cat =
                        findCatalogById(project.catalog.otherHydraulics, misc->catalogItemId);
                    if (!cat) {
                        continue;
                    }
                    const std::string sym =
                        cat->base.visual.plottingSymbol.empty() ? "MISC_HYDRAULIC"
                                                                : cat->base.visual.plottingSymbol;
                    addSymbol("MISC:" + cat->base.id,
                              cat->base.description,
                              sym,
                              cat->base.visual.plottingColor,
                              cat->base.sortOrder);
                } else if (const auto* ctrl = std::get_if<ControllerEntity>(&ent)) {
                    const auto* cat =
                        findCatalogById(project.catalog.controllers, ctrl->catalogControllerId);
                    const std::string key = "CTRL:" + (cat ? cat->base.id : ctrl->name);
                    const std::string label =
                        cat ? cat->base.description : (ctrl->name.empty() ? "Controller" : ctrl->name);
                    const std::string sym =
                        (cat && !cat->base.visual.plottingSymbol.empty())
                            ? cat->base.visual.plottingSymbol
                            : "CONTROLLER";
                    const ColorRgba col =
                        cat ? cat->base.visual.plottingColor : ColorRgba{0, 0, 0, 255};
                    const int sortOrd = cat ? cat->base.sortOrder : 10000;
                    addSymbol(key, label, sym, col, sortOrd);
                } else if (const auto* light = std::get_if<LightEntity>(&ent)) {
                    const auto* cat = findCatalogById(project.catalog.lights, light->catalogLightId);
                    if (!cat) {
                        continue;
                    }
                    const std::string sym =
                        cat->base.visual.plottingSymbol.empty() ? "LIGHT"
                                                                : cat->base.visual.plottingSymbol;
                    addSymbol("LIGHT:" + cat->base.id,
                              cat->base.description,
                              sym,
                              cat->base.visual.plottingColor,
                              cat->base.sortOrder);
                } else if (const auto* miscEl = std::get_if<MiscElectricalEntity>(&ent)) {
                    const auto* cat =
                        findCatalogById(project.catalog.otherElectrics, miscEl->catalogItemId);
                    if (!cat) {
                        continue;
                    }
                    const std::string sym =
                        cat->base.visual.plottingSymbol.empty() ? "MISC_ELECTRICAL"
                                                                : cat->base.visual.plottingSymbol;
                    addSymbol("MISCEL:" + cat->base.id,
                              cat->base.description,
                              sym,
                              cat->base.visual.plottingColor,
                              cat->base.sortOrder);
                }
            }
        }

        std::sort(entries.begin(), entries.end(), [&](const LegendEntry& a, const LegendEntry& b) {
            if (spec.order == LegendOrder::Alphabetical) {
                const std::string la = toLowerAscii(a.label);
                const std::string lb = toLowerAscii(b.label);
                if (la != lb) return la < lb;
                if (a.label != b.label) return a.label < b.label;
                if (a.isPipe != b.isPipe) return a.isPipe;
                return a.diameterMm < b.diameterMm;
            }
            if (spec.order == LegendOrder::DiameterAscending) {
                if (a.isPipe != b.isPipe) return a.isPipe;
                if (std::abs(a.diameterMm - b.diameterMm) > 1e-9) {
                    return a.diameterMm < b.diameterMm;
                }
                return toLowerAscii(a.label) < toLowerAscii(b.label);
            }
            // CatalogSortOrder
            if (a.sortOrder != b.sortOrder) return a.sortOrder < b.sortOrder;
            if (a.isPipe != b.isPipe) return a.isPipe;
            if (std::abs(a.diameterMm - b.diameterMm) > 1e-9) {
                return a.diameterMm < b.diameterMm;
            }
            return toLowerAscii(a.label) < toLowerAscii(b.label);
        });

        return entries;
    }

    Result<PlotLayoutInstance> placePlotLayout(Project& project,
                                               const PlotTemplate& tpl,
                                               const PlotContext& ctx,
                                               const Point2D& worldOrigin,
                                               bool applyToProject) const override {
        PlotLayoutInstance inst;
        const double scale =
            (ctx.printScaleDenominator > 0.0 && std::isfinite(ctx.printScaleDenominator))
                ? ctx.printScaleDenominator
                : 100.0;
        const PaperDimensionsMm dims = paperDimensionsMm(tpl.paperSize, tpl.orientation);
        inst.templateName = tpl.name;
        inst.paperSize = tpl.paperSize;
        inst.orientation = tpl.orientation;
        inst.printScaleDenominator = scale;
        inst.worldOrigin = worldOrigin;
        inst.worldWidthM = dims.widthMm * scale / 1000.0;
        inst.worldHeightM = dims.heightMm * scale / 1000.0;

        inst.resolvedTemplate = tpl;
        for (auto& field : inst.resolvedTemplate.titleBlockFields) {
            field.templateText = evaluateTitleBlockTemplate(field.templateText, project, ctx);
        }

        // Collect pipe & symbol legend entries from the template's legends.
        std::set<std::string> seenPipeKeys;
        std::set<std::string> seenSymKeys;
        std::vector<std::vector<LegendEntry>> perLegendEntries;
        perLegendEntries.reserve(tpl.legends.size());
        for (const auto& lg : tpl.legends) {
            auto entries = collectLegendEntries(project, lg);
            for (const auto& e : entries) {
                const std::string key = e.label + "|" + e.detail + "|" + e.symbolName;
                if (e.isPipe) {
                    if (seenPipeKeys.insert(key).second) {
                        inst.pipeLegendEntries.push_back(e);
                    }
                } else {
                    if (seenSymKeys.insert(key).second) {
                        inst.symbolLegendEntries.push_back(e);
                    }
                }
            }
            perLegendEntries.push_back(std::move(entries));
        }

        if (applyToProject) {
            const std::string layer = builtInLayerName(BuiltInLayerId::PlotTemplate);
            // GUI_LAYOUT_AND_TOOLBARS 2.4.1 #30: generating a plot layout wipes PLOT_TEMPLATE.
            std::vector<EntityId> stalePlotIds;
            for (const auto& [uid, ent] : project.entities) {
                if (getEntityBase(ent).layer == layer) {
                    stalePlotIds.push_back(uid);
                }
            }
            for (const EntityId staleId : stalePlotIds) {
                project.entities.erase(staleId);
            }
            const double mmToM = scale / 1000.0;

            // Paper border rectangle.
            {
                GeometricPrimitiveEntity border;
                border.base.layer = layer;
                border.kind = GeometricPrimitiveKind::Rectangle;
                border.closed = true;
                border.styleName = "PLOT_BORDER";
                border.points = makeRectCorners(
                    worldOrigin, PlotRectMm{0.0, 0.0, dims.widthMm, dims.heightMm}, scale);
                inst.createdEntityIds.push_back(project.addEntity(std::move(border)));
            }

            // Active area rectangle.
            if (tpl.activeAreaMm.widthMm > 0.0 && tpl.activeAreaMm.heightMm > 0.0) {
                GeometricPrimitiveEntity active;
                active.base.layer = layer;
                active.kind = GeometricPrimitiveKind::Rectangle;
                active.closed = true;
                active.styleName = "PLOT_ACTIVE_AREA";
                active.points = makeRectCorners(worldOrigin, tpl.activeAreaMm, scale);
                inst.createdEntityIds.push_back(project.addEntity(std::move(active)));
            }

            // Masking fill rectangles (sent behind linework with zOrder = -10 when keepFills).
            for (const auto& fillRect : tpl.maskingFillsMm) {
                if (fillRect.widthMm <= 0.0 || fillRect.heightMm <= 0.0) {
                    continue;
                }
                GeometricPrimitiveEntity fill;
                fill.base.layer = layer;
                fill.kind = GeometricPrimitiveKind::Fill;
                fill.closed = true;
                fill.filled = true;
                fill.styleName = "PLOT_MASK_FILL";
                fill.color = ColorRgba{255, 255, 255, 255};
                fill.zOrder = tpl.keepFills ? -10 : 0;
                fill.points = makeRectCorners(worldOrigin, fillRect, scale);
                inst.createdEntityIds.push_back(project.addEntity(std::move(fill)));
            }

            // Resolved title block text entities.
            for (const auto& field : inst.resolvedTemplate.titleBlockFields) {
                GeometricPrimitiveEntity txt;
                txt.base.layer = layer;
                txt.kind = GeometricPrimitiveKind::Text;
                txt.styleName = "PLOT_TITLE_BLOCK";
                txt.text = field.templateText;
                txt.textHeightM = std::max(0.05, field.fontHeightMm * mmToM);
                txt.points = {Point2D{
                    worldOrigin.x + field.boundsMm.xMm * mmToM,
                    worldOrigin.y + field.boundsMm.yMm * mmToM}};
                inst.createdEntityIds.push_back(project.addEntity(std::move(txt)));
            }

            // Legend entries with METHODS_AND_ALGORITHMS.md §10 #4 row pitch
            // (dy = h_text * (1 + p_space / 100)) and sequential Order-based spill
            // across legend boxes sharing the same LegendKind.
            std::map<LegendKind, std::vector<std::size_t>> legendGroups;
            for (std::size_t li = 0; li < tpl.legends.size(); ++li) {
                legendGroups[tpl.legends[li].kind].push_back(li);
            }
            for (auto& [kind, indices] : legendGroups) {
                (void)kind;
                std::stable_sort(indices.begin(), indices.end(), [&](std::size_t a, std::size_t b) {
                    return tpl.legends[a].orderIndex < tpl.legends[b].orderIndex;
                });
                // Legacy templates never had orderIndex (all default to 1): each
                // legend box of the same kind then lists its own entries in full
                // instead of splitting one list across boxes.
                const bool spill =
                    indices.size() > 1 &&
                    std::any_of(indices.begin(), indices.end(), [&](std::size_t i) {
                        return tpl.legends[i].orderIndex != 1;
                    });
                const auto* sharedEntries = &perLegendEntries[indices.front()];
                std::size_t entryIdx = 0;
                for (std::size_t boxPos = 0; boxPos < indices.size(); ++boxPos) {
                    const auto& lg = tpl.legends[indices[boxPos]];
                    const auto& entries =
                        spill ? *sharedEntries : perLegendEntries[indices[boxPos]];
                    if (!spill) {
                        entryIdx = 0;
                    }
                    constexpr double lineHeightMm = 3.5;  // title text height
                    constexpr double rowHeightMm = 3.0;   // entry text height
                    const double spacingFactor =
                        1.0 + std::max(0.0, lg.betweenLineSpacingPct) / 100.0;
                    const double titleStepMm = lineHeightMm * spacingFactor;
                    const double stepMm = rowHeightMm * spacingFactor;
                    double cursorYMm = lg.boundsMm.yMm + lg.boundsMm.heightMm - lineHeightMm;

                    if (!lg.title.empty()) {
                        GeometricPrimitiveEntity titleEnt;
                        titleEnt.base.layer = layer;
                        titleEnt.kind = GeometricPrimitiveKind::Text;
                        titleEnt.styleName = "PLOT_LEGEND";
                        titleEnt.text = lg.title;
                        titleEnt.textHeightM = lineHeightMm * mmToM;
                        titleEnt.points = {Point2D{
                            worldOrigin.x + lg.boundsMm.xMm * mmToM,
                            worldOrigin.y + cursorYMm * mmToM}};
                        inst.createdEntityIds.push_back(project.addEntity(std::move(titleEnt)));
                        cursorYMm -= titleStepMm;
                    }

                    const double minCursorY =
                        (lg.boundsMm.heightMm > 0.0)
                            ? (lg.boundsMm.yMm + 0.5 * lineHeightMm)
                            : -std::numeric_limits<double>::infinity();
                    const bool isLastBox = !spill || (boxPos + 1 >= indices.size());

                    while (entryIdx < entries.size()) {
                        // A non-last box without a height has no room for rows.
                        if (!isLastBox &&
                            (!(lg.boundsMm.heightMm > 0.0) || cursorYMm < minCursorY)) {
                            break;
                        }
                        const auto& entry = entries[entryIdx++];
                        GeometricPrimitiveEntity entryEnt;
                        entryEnt.base.layer = layer;
                        entryEnt.kind = GeometricPrimitiveKind::Text;
                        entryEnt.styleName = "PLOT_LEGEND";
                        entryEnt.color = entry.color;
                        entryEnt.text = entry.detail.empty()
                                            ? entry.label
                                            : (entry.label + " (" + entry.detail + ")");
                        entryEnt.textHeightM = rowHeightMm * mmToM;
                        entryEnt.points = {Point2D{
                            worldOrigin.x + lg.boundsMm.xMm * mmToM,
                            worldOrigin.y + cursorYMm * mmToM}};
                        inst.createdEntityIds.push_back(project.addEntity(std::move(entryEnt)));
                        cursorYMm -= stepMm;
                    }
                }
            }
        }

        return Result<PlotLayoutInstance>::success(std::move(inst));
    }
};

}  // namespace

PaperDimensionsMm paperDimensionsMm(PaperSize size, PageOrientation orientation) {
    double w = 297.0;
    double h = 420.0;
    switch (size) {
        case PaperSize::A4: w = 210.0; h = 297.0; break;
        case PaperSize::A3: w = 297.0; h = 420.0; break;
        case PaperSize::A2: w = 420.0; h = 594.0; break;
        case PaperSize::A1: w = 594.0; h = 841.0; break;
        case PaperSize::Letter: w = 215.9; h = 279.4; break;
        case PaperSize::Legal: w = 215.9; h = 355.6; break;
        case PaperSize::Tabloid: w = 279.4; h = 431.8; break;
        case PaperSize::ArchD: w = 609.6; h = 914.4; break;
    }
    if (orientation == PageOrientation::Landscape) {
        return PaperDimensionsMm{h, w};
    }
    return PaperDimensionsMm{w, h};
}

double calculateFitScaleDenominator(const BoundingBox2D& worldBounds,
                                    const PlotRectMm& activeAreaMm) {
    if (!worldBounds.valid || activeAreaMm.widthMm <= 0.0 || activeAreaMm.heightMm <= 0.0) {
        return 100.0;
    }
    const double worldWMm = worldBounds.width() * 1000.0;
    const double worldHMm = worldBounds.height() * 1000.0;
    if (worldWMm <= 1e-9 && worldHMm <= 1e-9) {
        return 100.0;
    }
    const double scaleX = worldWMm / activeAreaMm.widthMm;
    const double scaleY = worldHMm / activeAreaMm.heightMm;
    const double denom = std::max(scaleX, scaleY);
    if (!std::isfinite(denom) || denom <= 0.0) {
        return 100.0;
    }
    return denom;
}

std::string evaluateTitleBlockTemplate(const std::string& templateText,
                                       const Project& project,
                                       const PlotContext& ctx) {
    std::string out;
    out.reserve(templateText.size() + 16);

    std::size_t i = 0;
    while (i < templateText.size()) {
        if (templateText[i] != '#') {
            out.push_back(templateText[i]);
            ++i;
            continue;
        }
        const std::size_t endPos = templateText.find('#', i + 1);
        if (endPos == std::string::npos) {
            out.append(templateText.substr(i));
            break;
        }
        const std::string inner = templateText.substr(i + 1, endPos - i - 1);
        if (inner.empty()) {
            out.push_back('#');
            ++i;
            continue;
        }

        std::string resolved;
        if (resolvePlotKeyword(inner, project, ctx, resolved)) {
            out.append(resolved);
        } else {
            out.append(templateText.substr(i, endPos - i + 1));
        }
        i = endPos + 1;
    }
    return out;
}

std::unique_ptr<IPlotLayoutEngine> createPlotLayoutEngine() {
    return std::make_unique<PlotLayoutEngine>();
}

}  // namespace irrigation::core
