// Build a position report, check it, write it, and read it back.
#include <tessera/cot.hpp>

#include <iostream>

int main() {
    using namespace tessera;

    auto report = cot::make_position_report("ANDROID-0001", "RAVEN-2", 34.7304, -86.5861);
    report.detail.remarks = "on the ridge";

    for (const auto& issue : cot::validate(report)) std::cerr << issue.field << ": " << issue.message << '\n';

    const std::string xml = cot::to_xml(report, /*pretty=*/true);
    std::cout << xml;

    const auto parsed = cot::parse(xml);
    if (!parsed.ok()) return 1;
    std::cout << "callsign: " << parsed.event->detail.contact->callsign.value_or("") << '\n';
}
