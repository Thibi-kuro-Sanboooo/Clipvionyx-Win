#pragma once
#include "store.hpp"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <map>
#include <thread>

namespace clipvionyx::policy {
// A ticket belongs to one opt-in interval. It travels with a capture, not the
// current panel selection. Nothing here has a clipboard, path or network API.
struct OcrPermit {
  const bool english;
  std::atomic_bool valid{true};
  std::atomic_uint saved{}, skipped{}, failed{};
  explicit OcrPermit(bool en) : english(en) {}
};
using Permission = std::shared_ptr<OcrPermit>;
struct IndexedText {
  Permission permit;
  Id id;
  std::string text;
  std::shared_ptr<std::atomic_bool> eligible;
  void commit(Store &db) const {
    if (!permit || !permit->valid) return;
    if (eligible && !*eligible) { ++permit->skipped; return; }
    if (id <= 0 || text.empty() || text.size() > 65536 ||
        text.find('\0') != text.npos) {
      ++permit->skipped;
      return;
    }
    // SQLite owns the primary key (AUTOINCREMENT); an erased or trimmed row
    // never gets recreated. A manual OCR result takes precedence.
    auto result = db.annotateCaptured(id, text);
    if (result.index()) ++permit->saved;
    else if (std::get<Failure>(result).code == Error::missing) ++permit->skipped;
    else ++permit->failed;
  }
};

class OcrIndex {
public:
  using Recognizer = std::function<std::string(const Image &, bool)>;
  using Deliver = std::function<bool(IndexedText)>;
  static constexpr std::size_t maxWaiting = 3;
  static constexpr std::size_t maxBytes = 32u * 1024 * 1024;
  static constexpr std::uint64_t maxPixels = 9000000;
private:
  struct Request {
    Permission permit;
    Id id;
    std::shared_ptr<const Event> original;
    std::shared_ptr<std::atomic_bool> eligible;
  };
  Recognizer recognize;
  Deliver deliver;
  mutable std::mutex lock;
  std::condition_variable changed;
  bool stopping = false;
  std::size_t waitingBytes = 0;
  std::deque<Request> waiting;
  // At most the bounded request and result lanes plus expired slots from
  // the previous offer. The weak references never prolong image ownership.
  std::map<Id, std::weak_ptr<std::atomic_bool>> pending;
  Permission current;
  std::thread consumer;

  void run() {
    for (;;) {
      Request job;
      {
        std::unique_lock guard(lock);
        changed.wait(guard,[this] { return stopping || !waiting.empty(); });
        if (stopping) return;
        job = std::move(waiting.front());
        waiting.pop_front();
        waitingBytes -= std::get<Image>(job.original->payload).bytes.size();
      }
      auto &token = job.permit;
      if (!token->valid) continue;
      try {
        auto text = recognize(std::get<Image>(job.original->payload), token->english);
        job.original.reset();
        if (!token->valid) continue;
        if (text.empty() || text.size() > 65536 || text.find('\0') != text.npos ||
            !deliver({token,job.id,std::move(text),job.eligible}))
          ++token->skipped;
      } catch (...) { ++token->failed; }
    }
  }
public:
  OcrIndex(Recognizer read, Deliver send)
      : recognize(std::move(read)), deliver(std::move(send)) {}
  ~OcrIndex() {
    {
      std::lock_guard guard(lock);
      if (current) current->valid = false;
      waiting.clear();
      stopping = true;
    }
    changed.notify_one();
    if (consumer.joinable()) consumer.join();
  }
  void reset(bool enabled, bool english) {
    std::lock_guard guard(lock);
    if (current) current->valid = false;
    current.reset();
    pending.clear();
    waiting.clear();
    waitingBytes = 0;
    if (enabled) current = std::make_shared<OcrPermit>(english);
  }
  void preferManual(Id id) {
    // Recognized content may literally equal the DB default label "PNG".
    std::lock_guard guard(lock);
    auto found = pending.find(id);
    if (found != pending.end())
      if (auto eligible = found->second.lock()) *eligible = false;
  }
  Permission capture() const {
    std::lock_guard guard(lock);
    return current;
  }
  // Only called *after* the original was durably accepted. Never hold a Store
  // lock or wait for the OCR engine here. Saturation drops OCR, not history.
  bool offer(const Permission &token, Id id, std::shared_ptr<const Event> e) noexcept {
    if (!token || !e || id <= 0) return false;
    auto image = std::get_if<Image>(&e->payload);
    if (!image || e->origin != Origin::clipboard) return false;
    try {
      std::lock_guard guard(lock);
      if (stopping || token != current || !token->valid) return false;
      auto bytes = image->bytes.size();
      if (e->source.empty() || !e->sequence || !bytes || !image->width || !image->height ||
          std::uint64_t(image->width) * image->height > maxPixels ||
          waiting.size() >= maxWaiting || bytes > maxBytes - waitingBytes) {
        ++token->skipped;
        return false;
      }
      if (!consumer.joinable()) consumer = std::thread([this] { run(); });
      std::erase_if(pending, [](auto &pair) { return pair.second.expired(); });
      auto eligible = std::make_shared<std::atomic_bool>(true);
      pending[id] = eligible;
      waiting.push_back({token,id,std::move(e),std::move(eligible)});
      waitingBytes += bytes;
      changed.notify_one();
      return true;
    } catch (...) { ++token->failed; return false; }
  }
};
} // namespace clipvionyx::policy
