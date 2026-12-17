#pragma once
#include <clipvionyx/core/runtime_policy.hpp>
#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
#include <windows.h>
#include <roapi.h>
#include <objbase.h>

namespace clipvionyx {
constexpr UINT done = WM_APP + 2;
using Action = std::function<void()>;
using Job = std::function<Action(Store &)>;
class Worker {
  std::mutex lock;
  std::condition_variable ready;
  policy::WorkLane<Job> tasks;
  std::deque<Action> results;
  bool stop = false;
  std::thread thread;
  std::future<void> operation;

public:
  void start(HWND window, std::unique_ptr<Store> db) {
    thread = std::thread([this, window, store = std::move(db)] {
      struct Finish {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Finish() { if (SUCCEEDED(result)) CoUninitialize(); }
      } finish;
      for (;;) {
        std::unique_lock guard(lock);
        ready.wait(guard, [&] { return stop || tasks.ready(); });
        if (stop && !tasks.writable())
          return;
        auto job = tasks.take();
        guard.unlock();
        Action action;
        try {
          action = job(*store);
        } catch (...) {
          PostMessage(window, WM_APP + 4, 0, 0);
        }
        guard.lock();
        results.push_back(std::move(action));
        PostMessage(window, done, 0, 0);
      }
    });
  }
  bool submit(Job job, bool write = false) {
    std::lock_guard guard(lock);
    if (stop || !tasks.submit(std::move(job), write))
      return false;
    ready.notify_one();
    return true;
  }
  bool defer(Job job) {
    std::lock_guard guard(lock);
    if (stop || !tasks.defer(std::move(job))) return false;
    ready.notify_one();
    return true;
  }
  bool list(Job job) {
    std::lock_guard guard(lock);
    if (stop)
      return false;
    tasks.latest(std::move(job));
    ready.notify_one();
    return true;
  }
  bool background(HWND window, std::function<Action()> work) {
    if (operation.valid() && operation.wait_for(std::chrono::seconds(0)) !=
                                 std::future_status::ready)
      return false;
    operation =
        std::async(std::launch::async, [this, window, work = std::move(work)] {
          auto hr = RoInitialize(RO_INIT_MULTITHREADED);
          Action next;
          try {
            next = work();
          } catch (...) {
            PostMessage(window, WM_APP + 4, 0, 0);
          }
          if (SUCCEEDED(hr))
            RoUninitialize();
          std::lock_guard guard(lock);
          if (!stop) {
            results.push_back(std::move(next));
            PostMessage(window, done, 0, 0);
          }
        });
    return true;
  }
  void complete() {
    std::deque<Action> out;
    {
      std::lock_guard guard(lock);
      out.swap(results);
    }
    for (auto &a : out)
      if (a)
        a();
  }
  ~Worker() {
    {
      std::lock_guard guard(lock);
      stop = true;
      ready.notify_one();
    }
    if (operation.valid())
      operation.wait();
    if (thread.joinable())
      thread.join();
  }
};
} // namespace clipvionyx
