#pragma once

#include "store.hpp"
#include <deque>
#include <utility>

namespace clipvionyx::policy {
// Read permission belongs to a clipboard notification, never to the retry timer.
// On a privacy boundary, suppress the current sequence even if its Windows
// notification is still queued. Sequence zero means "cannot verify".
enum class Storage { stopped, ram, history };
struct Ticket {
  std::uint32_t sequence;
  std::uint64_t generation;
  Storage storage;
  bool operator==(const Ticket &) const = default;
};
class CaptureSession {
  Storage storage = Storage::stopped;
  std::uint32_t last{};
  std::uint64_t generation{};
  std::optional<Ticket> current;
  bool rebasing = false;

public:
  void reset(Storage mode, std::uint32_t baseline) {
    current.reset();
    ++generation;
    storage = mode;
    last = baseline;
    rebasing = !baseline;
  }
  bool observe(std::uint32_t sequence) {
    if (storage == Storage::stopped || !sequence || last == sequence)
      return false;
    last = sequence;
    if (std::exchange(rebasing, false))
      return false;
    current = Ticket{sequence, ++generation, storage};
    return true;
  }
  std::optional<Ticket> pending() const { return current; }
  bool active(const Ticket &t) const { return current && t == *current; }
  Storage finish(const Ticket &t, std::uint32_t captured) {
    if (!active(t))
      return Storage::stopped;
    current.reset();
    return t.sequence == captured ? t.storage : Storage::stopped;
  }
};

// Only unstarted searches may be superseded. Never evict explicit actions.
// Ownership and locking are external (single Store worker).
template <typename Job> class WorkLane {
  std::deque<Job> writes, reads, maintenance;
  std::optional<Job> search;
public:
  bool submit(Job job, bool write) {
    auto &q = write ? writes : reads;
    if (q.size() >= 8)
      return false;
    q.push_back(std::move(job));
    return true;
  }
  // Indexing must not consume queue capacity for saves or user actions.
  bool defer(Job job) {
    if (maintenance.size()>=4) return false;
    maintenance.push_back(std::move(job));
    return true;
  }
  void latest(Job job) { search = std::move(job); }
  bool writable() const { return !writes.empty(); }
  bool ready() const { return writable() || search || !reads.empty() || !maintenance.empty(); }
  Job take() {
    if (writes.empty() && search) {
      Job job = std::move(*search);
      search.reset();
      return job;
    }
    auto &q = writable() ? writes : !reads.empty() ? reads : maintenance;
    auto job = std::move(q.front());
    q.pop_front();
    return job;
  }
};

// Do not commit FIFO/LIFO consumption until SendInput accepted all events.
// A partial or ambiguous delivery stays pending; never retry automatically.
class PasteQueue {
  std::deque<std::wstring> items;
  std::uint64_t generation{};
public:
  struct Request {
    std::uint64_t generation;
    std::wstring value;
  };
  auto size() const { return items.size(); }
  bool empty() const { return items.empty(); }
  void clear() {
    items.clear();
    ++generation;
  }
  void replace(std::vector<std::wstring> values) {
    clear();
    for (auto &s : values)
      items.push_back(std::move(s));
  }
  Request reserve() const { return {generation, items.front()}; }
  bool valid(const Request &r) const {
    return !empty() && r.generation == generation;
  }
  bool settle(const Request &r, bool delivered) {
    if (!delivered || !valid(r))
      return false;
    items.pop_front();
    ++generation;
    return true;
  }
};

enum class Area { outside, tab, monitor, close, button, row };
struct Hit {
  Area area = Area::outside;
  int index = -1;
  bool operator==(const Hit &) const = default;
};
struct Intent {
  Hit hit;
  int tab{}, page{};
  bool detail{};
  Id record{};
  std::uint64_t revision{};
  bool operator==(const Intent &) const = default;
  bool matches(const Intent &next) const {
    return hit.area != Area::outside && *this == next;
  }
};
inline bool queueShortcut(int tab, int page, bool detail, bool temporary) {
  return tab == 0 && page == 0 && !detail && !temporary;
}
inline int directKey(int key, bool ctrl, bool detail, int count) {
  if (ctrl || detail)
    return -1;
  int index = key == '0' ? 9 : key >= '1' && key <= '9' ? key - '1'
                           : key >= 'A' && key <= 'Z' ? key - 'A' + 10 : -1;
  return index < count ? index : -1;
}
inline bool validPreview(Id selected, Id working) {
  return selected != 0 && selected == working;
}
} // namespace clipvionyx::policy
