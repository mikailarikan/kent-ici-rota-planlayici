#pragma once
#include "nlohmann/json.hpp"

namespace rotaist::istanbul {
// Validates normalized Metro line-station records. This is an audit/catalog,
// never a routing graph. No merge occurs without explicit reviewed mapping.
struct CatalogResult { nlohmann::json catalog, review; };
CatalogResult audit_catalog(const nlohmann::json& source, const nlohmann::json& mapping);
}
