// JonssonicDSP - A Modular Realtime C++ Audio DSP Library
// Unit tests for control-rate scheduling
// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>
#include <jonssonic/core/common/control_rate_scheduler.h>
#include <utility>
#include <vector>

using namespace jnsc;

TEST(ControlRateScheduler, CallsControlCallbackAtIntervalAcrossBlockBoundaries) {
    ControlRateScheduler scheduler(12.0, 4.0);
    std::vector<std::pair<size_t, size_t>> processedRanges;
    size_t controlTicks = 0;

    scheduler.process(
        2,
        [&] { ++controlTicks; },
        [&](size_t offset, size_t count) { processedRanges.emplace_back(offset, count); });
    EXPECT_EQ(0u, controlTicks);

    scheduler.process(
        2,
        [&] { ++controlTicks; },
        [&](size_t offset, size_t count) { processedRanges.emplace_back(offset, count); });

    EXPECT_EQ(1u, controlTicks);
    ASSERT_EQ(3u, processedRanges.size());
    EXPECT_EQ(std::make_pair(0u, 2u), processedRanges[0]);
    EXPECT_EQ(std::make_pair(0u, 1u), processedRanges[1]);
    EXPECT_EQ(std::make_pair(1u, 1u), processedRanges[2]);
    EXPECT_EQ(3u, scheduler.getSamplesUntilTick());
}

TEST(ControlRateScheduler, ResetRestartsTheTickIntervalAndEmptyBlocksDoNothing) {
    ControlRateScheduler scheduler(10.0, 2.0);
    size_t controlTicks = 0;
    auto controlCallback = [&] { ++controlTicks; };
    auto processCallback = [](size_t, size_t) {};

    scheduler.process(3, controlCallback, processCallback);
    EXPECT_EQ(2u, scheduler.getSamplesUntilTick());
    scheduler.process(0, controlCallback, processCallback);
    EXPECT_EQ(0u, controlTicks);
    EXPECT_EQ(2u, scheduler.getSamplesUntilTick());

    scheduler.reset();
    EXPECT_EQ(5u, scheduler.getSamplesUntilTick());
    scheduler.process(5, controlCallback, processCallback);
    EXPECT_EQ(1u, controlTicks);
    EXPECT_EQ(5u, scheduler.getSamplesUntilTick());
}
