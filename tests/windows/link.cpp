// Link verification only. Never start this target or ship it.
#include <clipvionyx/core/store.hpp>
namespace clipvionyx {
Result<std::unique_ptr<Store>> open_store(const std::string &, Pictures *) {
  return Failure{Error::unsupported};
}
} // namespace clipvionyx
