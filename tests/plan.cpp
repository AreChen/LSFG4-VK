// SPDX-License-Identifier: GPL-3.0-only
#include <ff4/session.hpp>
#include "graph.hpp"
#include <cstdio>
#include <limits>
#include <stdexcept>
namespace {
void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Invariant failed");
}
template <class F> void rejects(F f) {
    try {
        f();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("Invalid argument accepted");
}
} // namespace
int main() {
    require(!ff4::accepts({}));
    require(!ff4::accepts(std::vector<uint8_t>(6267904)));
    require(!ff4::supports(VK_NULL_HANDLE));
    rejects([] { ff4::Session s({}, {{1280, 720}}, {}, {}); });
    rejects([] { fg4::Plan p({128, 128}, .5f, true); });
    rejects([] { fg4::Plan p({4097, 2160}, 1.f, true); });
    rejects([] { fg4::Plan p({1280, 720}, std::numeric_limits<float>::quiet_NaN(), true); });
    int checked = 0;
    for (auto e : {fg4::Extent{1280, 720}, {1920, 1080}, {2560, 1440}, {1281, 721}, {3840, 2160}}) {
        for (float q : {.70f, .85f, 1.f}) {
            fg4::Plan p(e, q, true);
            rejects([&] { p.build(2); });
            const auto size = p.images.size();
            for (int bank : {0, 1, 0}) {
                p.build(bank);
                require(p.images.size() == size && p.prepareEnd > 0 && p.prepareEnd < p.synthBegin);
                require(p.synthBegin + 1 == p.steps.size());
                auto& synth = p.steps.back();
                require(synth.id == 404 && synth.in.size() == 13 && synth.out == fg4::Ids{fg4::Plan::output});
                require(synth.in[0] == p.originals[bank ^ 1] && synth.in[1] == p.originals[bank]);
                for (auto& pass : p.steps) {
                    require(pass.groups.w > 0 && pass.groups.h > 0 && pass.id >= 401 && pass.id <= 432);
                    for (int x : pass.in)
                        require(x == fg4::Plan::source || size_t(x) < size);
                    for (int x : pass.out)
                        require(x == fg4::Plan::output || size_t(x) < size);
                }
                ++checked;
            }
        }
    }
    std::printf("Checked %d schedules, invalid input handling and file selection.\n", checked);
}