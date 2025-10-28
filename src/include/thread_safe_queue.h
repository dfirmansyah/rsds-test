#ifndef THREAD_SAFE_QUEUE_H
#define THREAD_SAFE_QUEUE_H

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <queue>

/**
 * @brief High-Performance Thread-Safe Queue
 */
template <typename T>
class ThreadSafeQueue
{
private:
  std::queue<T> q_;
  mutable std::mutex m_;
  std::condition_variable cv_;
  std::atomic<bool> running_{true};

public:
  void stop()
  {
    running_ = false;
    cv_.notify_all(); // Wake up any waiting threads
  }

  void push(T item)
  {
    std::lock_guard<std::mutex> lock(m_);
    q_.push(std::move(item));
    cv_.notify_one();
  }

  // Blocking pop
  bool wait_and_pop(T &item)
  {
    std::unique_lock<std::mutex> lock(m_);
    cv_.wait(lock, [this]
             { return !q_.empty() || !running_; });
    if (!running_ && q_.empty())
    {
      return false; // Shutdown signal received
    }
    item = std::move(q_.front());
    q_.pop();
    return true;
  }

  // Non-blocking pop
  bool try_pop(T &item)
  {
    std::lock_guard<std::mutex> lock(m_);
    if (q_.empty())
    {
      return false;
    }
    item = std::move(q_.front());
    q_.pop();
    return true;
  }

  size_t size() const
  {
    std::lock_guard<std::mutex> lock(m_);
    return q_.size();
  }
};


#endif // THREAD_SAFE_QUEUE_H