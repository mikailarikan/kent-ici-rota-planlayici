#pragma once
#include "nlohmann/json.hpp"
namespace rotaist::istanbul {
// A source-derived REVIEW bundle, never a route-ready Network.
struct ReviewBundle { nlohmann::json stations, lines, memberships, patterns, transfers, shapes, review; };
ReviewBundle prepare_review_bundle(const nlohmann::json& source,const nlohmann::json& mapping);
// Throws on cross-file errors; route_ready must always remain false.
void validate_review_bundle(const ReviewBundle& b);
}
