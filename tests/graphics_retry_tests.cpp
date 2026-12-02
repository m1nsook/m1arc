#include "graphics_retry.hpp"
#include "check.hpp"

int main() {
    m1arc::GraphicsRetry gate;
    REQUIRE(gate.CanAttempt(0));
    gate.BeginAttempt();
    REQUIRE(gate.Attempts()==1);
    REQUIRE(gate.Failure(0, "PSO", 1));
    REQUIRE(!gate.CanAttempt(999));
    REQUIRE(gate.CanAttempt(1000));
    gate.BeginAttempt();
    REQUIRE(gate.Attempts()==2);
    REQUIRE(!gate.Failure(1000, "PSO", 1));
    REQUIRE(gate.Failure(2000, "PSO", 2));
    REQUIRE(gate.Failure(3000, "device", 2));
    REQUIRE(!gate.Failure(4000, "device", 2));
    REQUIRE(gate.Failure(13000, "device", 2));
    gate.Reset();
    REQUIRE(gate.Attempts()==0);
    REQUIRE(gate.CanAttempt(13000));
    REQUIRE(gate.Failure(13000, "device", 2));
}
