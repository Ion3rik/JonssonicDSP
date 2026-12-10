// JonssonicDSP - A Modular Realtime C++ Audio DSP Library
// Unit tests for filter parameter smoothing
// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>
#include <jonssonic/core/filters/detail/filter_param_smoother.h>
#include <cmath>

using namespace jnsc;

TEST(FilterParamSmoother, SmoothsFrequencyGainAndQInTheirExpectedDomains) {
    detail::FilterParamSmoother<float> smoother;
    smoother.prepare(1, 1, 1000.0f);
    smoother.setSmoothingTime(Time<float>::Seconds(1.0f));
    smoother.setTargetFreq(0, 0, Frequency<float>::Hertz(100.0f), true);
    smoother.setTargetGain(0, 0, Gain<float>::Decibels(-12.0f), true);
    smoother.setTargetQ(0, 0, 0.5f, true);
    smoother.setTargetFreq(0, 0, Frequency<float>::Hertz(1000.0f));
    smoother.setTargetGain(0, 0, Gain<float>::Decibels(0.0f));
    smoother.setTargetQ(0, 0, 2.0f);

    for (size_t sample = 0; sample < 1000; ++sample) {
        smoother.getNextFreq(0, 0);
        smoother.getNextGain(0, 0);
        smoother.getNextQ(0, 0);
    }

    const float expectedLogProgress = 1.0f - std::exp(-1.0f);
    EXPECT_NEAR(100.0f * std::pow(10.0f, expectedLogProgress),
                smoother.getCurrentFreq(0, 0).toHertz(1000.0f),
                3.0e-2f);
    EXPECT_NEAR(-12.0f * std::exp(-1.0f), smoother.getCurrentGain(0, 0).toDecibels(), 2.0e-5f);
    EXPECT_NEAR(0.5f * std::pow(4.0f, expectedLogProgress), smoother.getCurrentQ(0, 0), 2.0e-4f);
    EXPECT_FLOAT_EQ(1000.0f, smoother.getTargetFreq(0, 0).toHertz(1000.0f));
    EXPECT_FLOAT_EQ(0.0f, smoother.getTargetGain(0, 0).toDecibels());
    EXPECT_FLOAT_EQ(2.0f, smoother.getTargetQ(0, 0));
}

TEST(FilterParamSmoother, KeepsChannelSectionAndParameterStatesIndependent) {
    detail::FilterParamSmoother<float> smoother;
    smoother.prepare(2, 2, 1000.0f);
    smoother.setSmoothingTime(Time<float>::Seconds(1.0f));
    smoother.setTargetFreq(0, 0, Frequency<float>::Hertz(100.0f), true);
    smoother.setTargetGain(0, 0, Gain<float>::Decibels(-12.0f), true);
    smoother.setTargetQ(0, 0, 0.5f, true);
    smoother.setTargetFreq(1, 1, Frequency<float>::Hertz(200.0f), true);
    smoother.setTargetGain(1, 1, Gain<float>::Decibels(6.0f), true);
    smoother.setTargetQ(1, 1, 1.0f, true);

    smoother.setTargetFreq(0, 0, Frequency<float>::Hertz(400.0f));
    smoother.setTargetGain(0, 0, Gain<float>::Decibels(0.0f));
    smoother.setTargetQ(0, 0, 2.0f);
    smoother.getNextFreq(0, 0);
    smoother.getNextGain(0, 0);
    smoother.getNextQ(0, 0);

    EXPECT_FLOAT_EQ(200.0f, smoother.getCurrentFreq(1, 1).toHertz(1000.0f));
    EXPECT_FLOAT_EQ(6.0f, smoother.getCurrentGain(1, 1).toDecibels());
    EXPECT_FLOAT_EQ(1.0f, smoother.getCurrentQ(1, 1));
    EXPECT_GT(smoother.getCurrentFreq(0, 0).toHertz(1000.0f), 100.0f);
    EXPECT_GT(smoother.getCurrentQ(0, 0), 0.5f);
    EXPECT_LT(smoother.getCurrentGain(0, 0).toDecibels(), 0.0f);
}

TEST(FilterParamSmoother, SupportsImmediateTargetsBroadcastAndReset) {
    detail::FilterParamSmoother<float> smoother;
    smoother.prepare(2, 2, 1000.0f);
    smoother.setSmoothingTime(Time<float>::Milliseconds(10.0f));
    smoother.setTargetFreq(Frequency<float>::Hertz(100.0f), true);
    smoother.setTargetGain(Gain<float>::Decibels(-6.0f), true);
    smoother.setTargetQ(0.5f, true);
    smoother.setTargetFreq(0, 0, Frequency<float>::Hertz(400.0f));
    smoother.setTargetGain(0, 0, Gain<float>::Decibels(0.0f));
    smoother.setTargetQ(0, 0, 2.0f);
    smoother.reset();

    EXPECT_FLOAT_EQ(400.0f, smoother.getCurrentFreq(0, 0).toHertz(1000.0f));
    EXPECT_FLOAT_EQ(0.0f, smoother.getCurrentGain(0, 0).toDecibels());
    EXPECT_FLOAT_EQ(2.0f, smoother.getCurrentQ(0, 0));
    EXPECT_FLOAT_EQ(100.0f, smoother.getCurrentFreq(1, 1).toHertz(1000.0f));
    EXPECT_FLOAT_EQ(-6.0f, smoother.getCurrentGain(1, 1).toDecibels());
    EXPECT_FLOAT_EQ(0.5f, smoother.getCurrentQ(1, 1));
}

TEST(FilterParamSmoother, ConvertsFrequencyQuantitiesUsingTheAudioSampleRate) {
    detail::FilterParamSmoother<float> smoother;
    smoother.prepare(1, 1, 48000.0f, 1000.0f);
    smoother.setTargetFreq(0, 0, Frequency<float>::Normalized(0.1f));

    EXPECT_FLOAT_EQ(4800.0f, smoother.getTargetFreq(0, 0).toHertz(48000.0f));
}

TEST(FilterParamSmoother, ClampsChannelsAndSectionsIndependently) {
    detail::FilterParamSmoother<float> smoother;
    smoother.prepare(JONSSONIC_MAX_CHANNELS + 1,
                     detail::FilterLimits<float>::MAX_SECTIONS + 1,
                     48000.0f);

    EXPECT_EQ(JONSSONIC_MAX_CHANNELS, smoother.getNumChannels());
    EXPECT_EQ(detail::FilterLimits<float>::MAX_SECTIONS, smoother.getNumSections());
}
