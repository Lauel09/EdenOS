extern "C" {
  void __libcxx_memrsc_init(void);
  void __libcxx_exp_memrsc_init(void);
  void __libcxx_ios_init(void) noexcept;
  // ravynOS: libSystem calls this weak import (Libraries/Libsystem/init.c),
  // so it must be exported from libc++.1.dylib like Apple's.
  __attribute__((visibility("default"))) void __libcxx_init(void);
}

// Initialize global statics. Called from libSystem's init.
void __libcxx_init(void)
{
    __libcxx_memrsc_init();
    __libcxx_exp_memrsc_init();
    __libcxx_ios_init();
}
