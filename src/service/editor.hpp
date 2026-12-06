// ============================================================================
// RotaİST — service/editor.hpp
// NetworkEditor — COMMAND deseni + iki Stack ile UNDO/REDO.
//
// Her düzenleme bir Command nesnesidir: execute() yeni durumu uygular ve eski
// durumu saklar; revert() eski duruma döner. apply → undoStack'e push, redo
// geçmişini temizler. undo → komutu geri alıp redoStack'e taşır. redo → tersi.
//
// Komutlar: segment kapat/aç, hat yoğunluğu ayarla, segment yoğunluğu ayarla.
// Kapatma sonrası ağ bölünürse Türkçe uyarı döner (BFS bileşen analizi).
// ============================================================================
#pragma once
#include "../model/network.hpp"
#include "../ds/stack.hpp"
#include <memory>
#include <string>

namespace rotaist {

class Command {
public:
    virtual ~Command() = default;
    virtual void execute(Network& net) = 0;
    virtual void revert(Network& net) = 0;
    virtual std::string describe() const = 0;
};

class NetworkEditor {
public:
    explicit NetworkEditor(Network& net) : net_(net) {}

    // Dönüş: uyarı metni (ağ bölündüyse) veya boş string.
    std::string close_segment(const std::string& line_id, const std::string& stop_a, const std::string& stop_b);
    std::string reopen_segment(const std::string& line_id, const std::string& stop_a, const std::string& stop_b);
    void set_line_congestion(const std::string& line_id, int level);
    void set_segment_congestion(const std::string& line_id, const std::string& stop_a, const std::string& stop_b, int level);

    bool undo();
    bool redo();
    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }
    std::string last_undo_desc() const;   // en son yapılan işin açıklaması
    std::size_t undo_depth() const { return undo_.size(); }
    std::size_t redo_depth() const { return redo_.size(); }

    ds::DynamicArray<std::string> closed_segments() const;

private:
    void apply(std::unique_ptr<Command> cmd);
    int resolve_ride(const std::string& line_id, const std::string& a, const std::string& b) const;
    std::string split_warning() const;

    Network& net_;
    ds::Stack<std::unique_ptr<Command>> undo_;
    ds::Stack<std::unique_ptr<Command>> redo_;
};

} // namespace rotaist
