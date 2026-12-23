#pragma once
/**
 * Memory block that comes from an exchangeable allocation function, e.g. to
 * place it in PSRAM.
 */

#include <stddef.h>

namespace tiny_traffic {

/// Array of `count` uninitialised values, released automatically.
template <typename T>
class TrafficBuffer {
 public:
  using Allocate = void *(*)(size_t size);
  using Release = void (*)(void *data);

  TrafficBuffer() = default;
  ~TrafficBuffer() { clear(); }

  TrafficBuffer(const TrafficBuffer &) = delete;
  TrafficBuffer &operator=(const TrafficBuffer &) = delete;

  /// Returns false if there is not enough memory.
  bool resize(size_t count, Allocate allocate, Release release) {
    clear();
    data_ = static_cast<T *>(allocate(count * sizeof(T)));
    release_ = release;  // the one that belongs to this block
    return data_ != nullptr;
  }

  void clear() {
    if (data_ != nullptr) release_(data_);
    data_ = nullptr;
  }

  T *get() const { return data_; }
  T &operator[](size_t index) const { return data_[index]; }
  explicit operator bool() const { return data_ != nullptr; }

 private:
  T *data_ = nullptr;
  Release release_ = nullptr;
};

}  // namespace tiny_traffic
