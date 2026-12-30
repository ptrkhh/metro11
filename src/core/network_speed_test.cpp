#include "check.h"
#include "network_speed.h"

int main() {
    CHECK(SpeedText(6'000'000, 1000) == L"48 Mbps");   // bytes in, bits out
    CHECK(SpeedText(3'000'000, 500) == L"48 Mbps");
    CHECK(SpeedText(0, 1000) == L"0.0 Mbps");
    CHECK(SpeedText(40'000, 1000) == L"0.3 Mbps");
    // a decimal below 10, none from there on; and never "10.0" or "1000 Mbps" by rounding
    CHECK(SpeedText(1'240'000, 1000) == L"9.9 Mbps");
    CHECK(SpeedText(1'245'000, 1000) == L"10 Mbps");
    CHECK(SpeedText(124'900'000, 1000) == L"999 Mbps");
    CHECK(SpeedText(124'950'000, 1000) == L"1.0 Gbps");
    CHECK(SpeedText(300'000'000, 1000) == L"2.4 Gbps");
    CHECK(SpeedText(1'250'000'000, 1000) == L"10 Gbps");
    CHECK(SpeedText(1000, 0).empty());   // no time between two readings: no speed
}
