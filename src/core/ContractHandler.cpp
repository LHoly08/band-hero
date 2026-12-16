#if BANDHERO_DEBUG_CONTRACTS
#include <contracts>
#include <cstdio>
#include <meta>

void handle_contract_violation(
    const std::contracts::contract_violation &violation) noexcept {
  std::printf("Contract Violated: %s\n", violation.comment());

  auto location = violation.location();

  template for (constexpr auto info :
                std::define_static_array(std::meta::members_of(
                    ^^decltype(location),
                    std::meta::access_context::current()))) {

    if constexpr (std::meta::has_identifier(info) &&
                  std::meta::is_function(info) && std::meta::is_const(info) &&
                  std::meta::parameters_of(info).empty()) {
      std::printf("%s: ", std::meta::identifier_of(info).data());

      if constexpr (std::meta::is_same_type(std::meta::return_type_of(info),
                                            ^^const char *)) {
        std::printf("%s\n", location.[:info:]());
      } else {
        std::printf("%d\n", location.[:info:]());
      }
    }
  }
}

#endif
