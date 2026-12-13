#include <cstddef>
#include <new>
namespace std {
enum class __type_descriptor_t : unsigned long long;
}
typedef std::__type_descriptor_t c15_td_t;
__attribute__((weak)) void *operator new(std::size_t sz, c15_td_t) { return ::operator new(sz); }
__attribute__((weak)) void *operator new[](std::size_t sz, c15_td_t) { return ::operator new[](sz); }
__attribute__((weak)) void *operator new(std::size_t sz, c15_td_t, const std::nothrow_t &nt) noexcept { return ::operator new(sz, nt); }
__attribute__((weak)) void *operator new[](std::size_t sz, c15_td_t, const std::nothrow_t &nt) noexcept { return ::operator new[](sz, nt); }
__attribute__((weak)) void *operator new(std::size_t sz, c15_td_t, std::align_val_t al) { return ::operator new(sz, al); }
__attribute__((weak)) void *operator new[](std::size_t sz, c15_td_t, std::align_val_t al) { return ::operator new[](sz, al); }
__attribute__((weak)) void *operator new(std::size_t sz, c15_td_t, std::align_val_t al, const std::nothrow_t &nt) noexcept { return ::operator new(sz, al, nt); }
__attribute__((weak)) void *operator new[](std::size_t sz, c15_td_t, std::align_val_t al, const std::nothrow_t &nt) noexcept { return ::operator new[](sz, al, nt); }
__attribute__((weak)) void operator delete(void *p, c15_td_t) noexcept { ::operator delete(p); }
__attribute__((weak)) void operator delete[](void *p, c15_td_t) noexcept { ::operator delete[](p); }
__attribute__((weak)) void operator delete(void *p, c15_td_t, const std::nothrow_t &) noexcept { ::operator delete(p); }
__attribute__((weak)) void operator delete[](void *p, c15_td_t, const std::nothrow_t &) noexcept { ::operator delete[](p); }
__attribute__((weak)) void operator delete(void *p, c15_td_t, std::align_val_t al) noexcept { ::operator delete(p, al); }
__attribute__((weak)) void operator delete[](void *p, c15_td_t, std::align_val_t al) noexcept { ::operator delete[](p, al); }
__attribute__((weak)) void operator delete(void *p, c15_td_t, std::align_val_t al, const std::nothrow_t &) noexcept { ::operator delete(p, al); }
__attribute__((weak)) void operator delete[](void *p, c15_td_t, std::align_val_t al, const std::nothrow_t &) noexcept { ::operator delete[](p, al); }
__attribute__((weak)) void operator delete(void *p, c15_td_t, std::size_t) noexcept { ::operator delete(p); }
__attribute__((weak)) void operator delete[](void *p, c15_td_t, std::size_t) noexcept { ::operator delete[](p); }
__attribute__((weak)) void operator delete(void *p, c15_td_t, std::size_t, std::align_val_t al) noexcept { ::operator delete(p, al); }
__attribute__((weak)) void operator delete[](void *p, c15_td_t, std::size_t, std::align_val_t al) noexcept { ::operator delete[](p, al); }
