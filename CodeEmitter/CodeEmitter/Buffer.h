// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#ifdef __APPLE__
#include <pthread.h>
#include <signal.h>
#endif

namespace ARMEmitter {
class Buffer {
public:
  Buffer() {
    SetBuffer(nullptr, 0);
  }

  Buffer(uint8_t* Base, uint64_t BaseSize) {
    SetBuffer(Base, BaseSize);
  }

  void SetBuffer(uint8_t* Base, uint64_t BaseSize) {
    BufferBase = Base;
    CurrentOffset = BufferBase;
    Size = BaseSize;
  }

  template<typename T>
  requires (std::is_trivially_copyable_v<T>)
  void dcn(const T& Data) {
    std::memcpy(CurrentOffset, &Data, sizeof(Data));
    CurrentOffset += sizeof(Data);
  }
  void dc8(uint8_t Data) {
    dcn(Data);
  }
  void dc16(uint16_t Data) {
    dcn(Data);
  }
  void dc32(uint32_t Data) {
    dcn(Data);
  }
  void dc64(uint64_t Data) {
    dcn(Data);
  }

  void EmitString(const char* String) {
    const auto StringLength = strlen(String);
    memcpy(CurrentOffset, String, StringLength);
    CurrentOffset += StringLength;
  }

  void Align(size_t Size = 4) {
    // Align the buffer to provided size.
    auto CurrentAlignment = reinterpret_cast<uint64_t>(CurrentOffset) & (Size - 1);
    if (!CurrentAlignment) {
      return;
    }
    std::memset(CurrentOffset, 0, Size - CurrentAlignment);
    CurrentOffset += Size - CurrentAlignment;
  }

  template<typename T>
  T GetCursorAddress() const {
    return reinterpret_cast<T>(CurrentOffset);
  }

  static void ClearICache(void* Begin, std::size_t Length) {
    __builtin___clear_cache(static_cast<char*>(Begin), static_cast<char*>(Begin) + Length);
  }

  // Darwin MAP_JIT pages are either writable or executable for the current thread (W^X).
  // Hold this while writing executable memory; nesting is allowed. No-op elsewhere.
  class ScopedCodeWrite final {
  public:
#ifdef __APPLE__
    // Asynchronous signals stay blocked from before the first switch to write mode until execute mode is back, so a
    // handler never runs (or runs JIT code) with this thread's MAP_JIT pages writable; the kernel delivers them after.
    ScopedCodeWrite() {
      if (Depth == 0) {
        sigset_t Async;
        sigfillset(&Async);
        for (int Sync : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP}) {
          sigdelset(&Async, Sync);
        }
        pthread_sigmask(SIG_BLOCK, &Async, &SavedMask);
      }
      if (Depth++ == 0) {
        pthread_jit_write_protect_np(0);
      }
    }
    ~ScopedCodeWrite() {
      if (--Depth == 0) {
        pthread_jit_write_protect_np(1);
        pthread_sigmask(SIG_SETMASK, &SavedMask, nullptr);
      }
    }
    // Call on each thread before it can run JIT code or take a signal: allocates the lazily created Darwin TLV block
    // (tlv_get_addr is not async-signal-safe on first use) and puts the thread in execute mode.
    static void PrepareThread() {
      Depth = 0;
      sigemptyset(&SavedMask);
      pthread_jit_write_protect_np(1);
    }
    static uint32_t CurrentDepth() {
      return Depth;
    }
#else
    ScopedCodeWrite() = default;
#endif

    ScopedCodeWrite(const ScopedCodeWrite&) = delete;
    ScopedCodeWrite& operator=(const ScopedCodeWrite&) = delete;
#ifdef __APPLE__
  private:
    static inline thread_local uint32_t Depth = 0;
    static inline thread_local sigset_t SavedMask {};
#endif
  };


  size_t GetCursorOffset() const {
    return static_cast<size_t>(CurrentOffset - BufferBase);
  }

  uint8_t* GetBufferBase() const {
    return BufferBase;
  }

  void CursorIncrement(size_t Size) {
    CurrentOffset += Size;
  }

  void SetCursorOffset(size_t Offset) {
    CurrentOffset = BufferBase + Offset;
  }

  uint64_t GetBufferSize() const {
    return Size;
  }

  template<typename T>
  size_t GetCursorOffsetFromAddress(const T* Address) const {
    return static_cast<size_t>(reinterpret_cast<const uint8_t*>(Address) - BufferBase);
  }

protected:

  uint8_t* BufferBase;
  uint8_t* CurrentOffset;
  uint64_t Size;
};
} // namespace ARMEmitter
