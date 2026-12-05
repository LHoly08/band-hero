#if BANDHERO_DEBUG_CONTRACTS
#include <contracts>
#include <iostream>
#include <meta>

void handle_contract_violation(
    const std::contracts::contract_violation &violation) noexcept {
  std::cout << "Contract Violated: " << violation.comment() << '\n';

  auto location = violation.location();

  template for (constexpr auto info :
                std::define_static_array(std::meta::members_of(
                    ^^decltype(location),
                    std::meta::access_context::current()))) {
    if constexpr (std::meta::is_function(info) && std::meta::is_const(info) &&
                  std::meta::parameters_of(info).empty()) {
      std::cout << std::meta::identifier_of(info) << ": "
                << location.[:info:]() << '\n';
    }
  }
}

#endif
