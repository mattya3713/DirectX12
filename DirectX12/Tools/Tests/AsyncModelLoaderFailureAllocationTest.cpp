#include "99_Utility/Async/AsyncModelLoader.h"
#include "99_Utility/Async/AsyncModelRequest.h"
#include <chrono>
#include <cstdlib>
#include <new>
#include <thread>

thread_local bool g_FailNextAllocation{};
void* operator new(std::size_t Size) { if (g_FailNextAllocation) { g_FailNextAllocation = false; throw std::bad_alloc{}; } if (void* p = std::malloc(Size)) return p; throw std::bad_alloc{}; }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
bool WaitForCompletion(const std::shared_ptr<AsyncModelRequest>& Request) {
 for (int i{}; i < 500; ++i) { if (Request->GetState() != eModelLoadState::Loading) return true; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
 return false;
}
int main() {
 AsyncModelLoader loader{}; loader.Initialize();
 auto failed{ loader.Request("fail_oom") };
 if (!WaitForCompletion(failed) || failed->GetState() != eModelLoadState::Failed || !failed->GetError().empty()) return 1;
 auto normal_failure{ loader.Request("fail_normal") };
 if (!WaitForCompletion(normal_failure) || normal_failure->GetState() != eModelLoadState::Failed || normal_failure->GetError().find("deliberately long") == std::string::npos) return 3;
 auto normal{ loader.Request("ok") };
 if (!WaitForCompletion(normal) || normal->GetState() != eModelLoadState::CpuParsed || !normal->GetResource()) return 2;
 loader.Shutdown(); return 0;
}
