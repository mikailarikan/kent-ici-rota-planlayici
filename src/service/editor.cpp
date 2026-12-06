// ============================================================================
// RotaİST — service/editor.cpp
// ============================================================================
#include "editor.hpp"
#include <stdexcept>

namespace rotaist {

// ------------------------------------------------------------------ Komutlar
namespace {

class CloseSegmentCmd : public Command {
public:
    CloseSegmentCmd(int ride, bool close, std::string desc)
        : ride_(ride), close_(close), desc_(std::move(desc)) {}
    void execute(Network& net) override {
        old_ = net.rides[ride_].closed;
        net.set_ride_closed(ride_, close_);
    }
    void revert(Network& net) override { net.set_ride_closed(ride_, old_); }
    std::string describe() const override { return desc_; }
private:
    int ride_;
    bool close_, old_ = false;
    std::string desc_;
};

class LineCongestionCmd : public Command {
public:
    LineCongestionCmd(int line, int level, std::string desc)
        : line_(line), level_(level), desc_(std::move(desc)) {}
    void execute(Network& net) override {
        old_ = net.line_congestion[line_];
        net.set_line_congestion(line_, level_);
    }
    void revert(Network& net) override { net.set_line_congestion(line_, old_); }
    std::string describe() const override { return desc_; }
private:
    int line_, level_, old_ = -1;
    std::string desc_;
};

class SegmentCongestionCmd : public Command {
public:
    SegmentCongestionCmd(int ride, int level, std::string desc)
        : ride_(ride), level_(level), desc_(std::move(desc)) {}
    void execute(Network& net) override {
        old_ = net.rides[ride_].congestion_override;
        net.set_ride_congestion(ride_, level_);
    }
    void revert(Network& net) override { net.set_ride_congestion(ride_, old_); }
    std::string describe() const override { return desc_; }
private:
    int ride_, level_, old_ = -1;
    std::string desc_;
};

} // namespace

// ------------------------------------------------------------------ Editor
int NetworkEditor::resolve_ride(const std::string& line_id, const std::string& a, const std::string& b) const {
    int line = net_.line_index(line_id);
    if (line < 0) throw std::runtime_error("Bilinmeyen hat: '" + line_id + "'");
    int sa = net_.resolve_stop(a), sb = net_.resolve_stop(b);
    if (sa < 0) throw std::runtime_error("Bilinmeyen durak: '" + a + "'");
    if (sb < 0) throw std::runtime_error("Bilinmeyen durak: '" + b + "'");
    int ride = net_.find_ride(line, sa, sb);
    if (ride < 0) throw std::runtime_error("Hat " + line_id + " üzerinde komşu segment değil: " + a + " ↔ " + b);
    return ride;
}

void NetworkEditor::apply(std::unique_ptr<Command> cmd) {
    cmd->execute(net_);
    undo_.push(std::move(cmd));
    while (!redo_.empty()) redo_.pop();   // yeni düzenleme redo geçmişini siler
}

std::string NetworkEditor::split_warning() const {
    if (net_.component_count() > 1)
        return "UYARI: Bu düzenleme ağı " + std::to_string(net_.component_count()) +
               " bağlantılı bileşene böldü — bazı duraklar artık erişilemez!";
    return "";
}

std::string NetworkEditor::close_segment(const std::string& line_id, const std::string& a, const std::string& b) {
    int ride = resolve_ride(line_id, a, b);
    apply(std::make_unique<CloseSegmentCmd>(ride, true, "Kapat: " + line_id + " " + a + "–" + b));
    return split_warning();
}

std::string NetworkEditor::reopen_segment(const std::string& line_id, const std::string& a, const std::string& b) {
    int ride = resolve_ride(line_id, a, b);
    apply(std::make_unique<CloseSegmentCmd>(ride, false, "Aç: " + line_id + " " + a + "–" + b));
    return split_warning();
}

void NetworkEditor::set_line_congestion(const std::string& line_id, int level) {
    int line = net_.line_index(line_id);
    if (line < 0) throw std::runtime_error("Bilinmeyen hat: '" + line_id + "'");
    if (level < -1 || level > 3) throw std::runtime_error("Yoğunluk kademesi -1..3 olmalı (-1 = otomatik)");
    apply(std::make_unique<LineCongestionCmd>(line, level, "Yoğunluk: " + line_id + " → " + std::to_string(level)));
}

void NetworkEditor::set_segment_congestion(const std::string& line_id, const std::string& a, const std::string& b, int level) {
    int ride = resolve_ride(line_id, a, b);
    if (level < -1 || level > 3) throw std::runtime_error("Yoğunluk kademesi -1..3 olmalı (-1 = otomatik)");
    apply(std::make_unique<SegmentCongestionCmd>(ride, level, "Segment yoğunluğu: " + line_id + " " + a + "–" + b + " → " + std::to_string(level)));
}

bool NetworkEditor::undo() {
    if (undo_.empty()) return false;
    auto cmd = undo_.pop();
    cmd->revert(net_);
    redo_.push(std::move(cmd));
    return true;
}

bool NetworkEditor::redo() {
    if (redo_.empty()) return false;
    auto cmd = redo_.pop();
    cmd->execute(net_);
    undo_.push(std::move(cmd));
    return true;
}

std::string NetworkEditor::last_undo_desc() const {
    return undo_.empty() ? "" : undo_.top()->describe();
}

ds::DynamicArray<std::string> NetworkEditor::closed_segments() const {
    ds::DynamicArray<std::string> out;
    for (const RideEdge& re : net_.rides) {
        if (!re.closed) continue;
        const Line& ln = net_.lines[re.line];
        out.push_back(ln.id + ": " + net_.stops[re.from_stop].name + "–" + net_.stops[re.to_stop].name);
    }
    ds::quicksort(out, [](const std::string& a, const std::string& b){ return a < b; });
    return out;
}

} // namespace rotaist
