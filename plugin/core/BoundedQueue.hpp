#pragma once

#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <optional>
#include <utility>
#include <deque>

namespace xpt {

template <typename T>
class BoundedQueue {
 public:
  explicit BoundedQueue(std::size_t capacity) : capacity_(capacity) {}

  bool tryPush(T value) {
    std::scoped_lock lock(mutex_);
    if (closed_ || queue_.size() >= capacity_) return false;
    queue_.push_back(std::move(value));
    ready_.notify_one();
    return true;
  }

  bool pushLatest(T value) {
    std::scoped_lock lock(mutex_);
    if (closed_ || capacity_ == 0) return false;
    if (queue_.size() >= capacity_) queue_.pop_front();
    queue_.push_back(std::move(value));
    ready_.notify_one();
    return true;
  }

  std::optional<T> tryPop() {
    std::scoped_lock lock(mutex_);
    if (queue_.empty()) return std::nullopt;
    T value = std::move(queue_.front());
    queue_.pop_front();
    return value;
  }

  void close() {
    std::scoped_lock lock(mutex_);
    closed_ = true;
    ready_.notify_all();
  }

  [[nodiscard]] std::size_t size() const {
    std::scoped_lock lock(mutex_);
    return queue_.size();
  }

 private:
  const std::size_t capacity_;
  mutable std::mutex mutex_;
  std::condition_variable ready_;
  std::deque<T> queue_;
  bool closed_{false};
};

}
