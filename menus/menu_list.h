#pragma once

#include <string>
#include <vector>

#include "../graphics.h"

class MenuList {
   public:
    void Draw(SDL::Surface* surf) const;

    void MoveUp() {
        if (items_.empty()) return;
        for (int attempts = 0; attempts < static_cast<int>(items_.size()); ++attempts) {
            focused_ = (focused_ + static_cast<int>(items_.size()) - 1) % static_cast<int>(items_.size());
            if (enabled_[focused_]) return;
        }
    }

    void MoveDown() {
        if (items_.empty()) return;
        for (int attempts = 0; attempts < static_cast<int>(items_.size()); ++attempts) {
            focused_ = (focused_ + 1) % static_cast<int>(items_.size());
            if (enabled_[focused_]) return;
        }
    }

    int focused() const { return focused_; }

    void AddEntry(const std::string& entry, bool enabled = true) {
        items_.push_back(entry);
        enabled_.push_back(enabled);
    }
    void ChangeEntry(int idx, const std::string& entry) { items_[idx] = entry; }
    void SetLineSpacing(int pixels) { if (pixels > 0) lineSpacing_ = pixels; }

    int size() const { return static_cast<int>(items_.size()); }

   private:
    int ComputeWidth() const;
    void ShadeTextBox(SDL::Surface* surf) const;

    std::vector<std::string> items_;
    std::vector<bool> enabled_;
    int focused_ = 0;
    int lineSpacing_ = 30;
};
