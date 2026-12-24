#pragma once
// On the single-threaded wasm32-wasip1 target libc++ omits std::mutex and
// std::recursive_mutex. ICU is used only as a single-threaded scanner here,
// so provide no-op implementations; lock_guard/unique_lock/condition_variable
// come from libc++ itself.
#include <atomic>
namespace std {
struct mutex {
    constexpr mutex() noexcept {}
    ~mutex() {}
    mutex(const mutex&) = delete;
    mutex& operator=(const mutex&) = delete;
    void lock() {}
    bool try_lock() { return true; }
    void unlock() {}
};
struct recursive_mutex {
    constexpr recursive_mutex() noexcept {}
    ~recursive_mutex() {}
    void lock() {}
    bool try_lock() { return true; }
    void unlock() {}
};
struct condition_variable {
    void notify_all() noexcept {}
    void notify_one() noexcept {}
    template <class L>
    void wait(L&) {}
};
} // namespace std
