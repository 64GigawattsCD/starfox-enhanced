#pragma once
#include "starfox/simulation/flight_gates.hpp"
#include <string>
namespace starfox::app {
inline std::string flight_gate_status(const simulation::AuthoredFlightGates& objective) {
    const auto& gates=objective.gates();
    const auto phase=gates.state().failed?"MISSED ":gates.complete()?"CLEAR ":!objective.active()?"READY ":"";
    return std::string{"GATES "}+phase+std::to_string(gates.state().cleared)+"/"+std::to_string(gates.size());
}
}
