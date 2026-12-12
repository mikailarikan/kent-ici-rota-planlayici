// ============================================================================
// RotaİST — service/batch.hpp
// BatchProcessor — FIFO GÖREV KUYRUĞU (ds::Queue'nun ikinci gerçek senaryosu).
// requests.json'daki sorgular sırayla çözülür; hatalar kuyruğu durdurmaz,
// sonuçta status alanıyla raporlanır. Özet, süreye göre quicksort ile sıralanır.
// ============================================================================
#pragma once
#include "planner.hpp"
#include "../io/loader.hpp"
#include "../ds/queue.hpp"

namespace rotaist {

class BatchProcessor {
public:
    struct Result {
        RouteRequest req;
        Route route;
    };

    explicit BatchProcessor(Network& net) : net_(net), pl_(net) {}

    ds::DynamicArray<Result> run(const ds::DynamicArray<RouteRequest>& requests) {
        ds::Queue<RouteRequest> q;
        for (const RouteRequest& r : requests) q.enqueue(r);   // FIFO'ya al
        ds::DynamicArray<Result> out;
        while (!q.empty()) {
            RouteRequest req = q.dequeue();                     // sıradaki görev
            Result res;
            res.req = req;
            QueryMode mode = QueryMode::Fast;
            try { mode = parse_mode(req.mode); }
            catch (const std::exception& e) {
                res.route.status = RouteStatus::UnknownStop;
                res.route.message = e.what();
                out.push_back(std::move(res));
                continue;
            }
            int depart = req.depart.empty() ? -1 : parse_hhmm(req.depart);
            if (depart >= 0) net_.set_hour(depart);   // saat profili + seferli mod
            res.route = pl_.plan(req.from, req.to, mode, depart);
            out.push_back(std::move(res));
        }
        return out;
    }

    // Süreye göre sıralı özet. Eşit durum/sürede istek sırası korunmalı:
    // kararlı mergesort gerçek kullanım (quicksort diğer raporlarda kullanılır).
    static ds::DynamicArray<Result> sorted_by_time(ds::DynamicArray<Result> results) {
        ds::mergesort(results, [](const Result& a, const Result& b) {
            if (a.route.status != b.route.status) return a.route.status < b.route.status;
            return a.route.total_min < b.route.total_min;
        });
        return results;
    }

private:
    Network& net_;
    RoutePlanner pl_;
};

} // namespace rotaist
