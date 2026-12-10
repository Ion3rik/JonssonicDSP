#pragma once

#include "jonssonic/core/common/quantities.h"
#include "jonssonic/core/filters/detail/filter_limits.h"
#include "jonssonic/utils/detail/config_utils.h"
#include <cassert>
#include <cmath>
#include <cstddef>
#include <vector>

namespace jnsc::detail {

/// Smooths frequency, gain, and Q independently across channels and sections.
template <typename T>
class FilterParamSmoother {
  public:
    /// Parameterized constructor that calls @ref prepare.
    FilterParamSmoother(size_t newNumChannels, size_t newNumSections, T newSampleRate)
        : FilterParamSmoother(newNumChannels, newNumSections, newSampleRate, newSampleRate) {}

    /// Parameterized constructor that calls @ref prepare.
    FilterParamSmoother(size_t newNumChannels, size_t newNumSections, T newSampleRate, T newControlRate) {
        prepare(newNumChannels, newNumSections, newSampleRate, newControlRate);
    }

    FilterParamSmoother() = default;

    /// Reset all initialized values to their targets.
    void reset() {
        for (auto& lane : lanes) {
            snapToTarget(lane.frequency);
            snapToTarget(lane.gain);
            snapToTarget(lane.q);
        }
    }

    /// Prepare parameter storage and smoothing for the given filter dimensions.
    void prepare(size_t newNumChannels, size_t newNumSections, T newSampleRate) {
        prepare(newNumChannels, newNumSections, newSampleRate, newSampleRate);
    }

    /// Prepare parameter storage with separate audio and control rates.
    void prepare(size_t newNumChannels, size_t newNumSections, T newSampleRate, T newControlRate) {
        utils::detail::requireSupportedType<T>();

        numChannels = utils::detail::clampChannels(newNumChannels);
        numSections = FilterLimits<T>::clampSections(newNumSections);
        sampleRate = utils::detail::clampSampleRate(newSampleRate);
        controlRate = utils::detail::clampSampleRate(newControlRate);
        lanes.assign(numChannels * numSections, Lane{});
        prepared = true;
        updateSmoothingTime();
    }

    /// Set the one-pole smoothing duration for all parameters.
    void setSmoothingTime(Time<T> time) {
        smoothingTime = time;
        if (prepared)
            updateSmoothingTime();
    }

    /// Set a frequency target in hertz for one channel and section.
    bool setTargetFreq(size_t ch, size_t section, Frequency<T> value, bool skipSmoothing = false) {
        return setTarget(state(ch, section).frequency, value.toHertz(sampleRate), true, skipSmoothing);
    }

    /// Set a gain target in decibels for one channel and section.
    bool setTargetGain(size_t ch, size_t section, Gain<T> value, bool skipSmoothing = false) {
        return setTarget(state(ch, section).gain, value.toDecibels(), false, skipSmoothing);
    }

    /// Set a Q target for one channel and section.
    bool setTargetQ(size_t ch, size_t section, T value, bool skipSmoothing = false) {
        return setTarget(state(ch, section).q, value, true, skipSmoothing);
    }

    /// Set the same frequency target for every channel and section.
    void setTargetFreq(Frequency<T> value, bool skipSmoothing = false) {
        for (size_t ch = 0; ch < numChannels; ++ch)
            for (size_t section = 0; section < numSections; ++section)
                setTargetFreq(ch, section, value, skipSmoothing);
    }

    /// Set the same gain target for every channel and section.
    void setTargetGain(Gain<T> value, bool skipSmoothing = false) {
        for (size_t ch = 0; ch < numChannels; ++ch)
            for (size_t section = 0; section < numSections; ++section)
                setTargetGain(ch, section, value, skipSmoothing);
    }

    /// Set the same Q target for every channel and section.
    void setTargetQ(T value, bool skipSmoothing = false) {
        for (size_t ch = 0; ch < numChannels; ++ch)
            for (size_t section = 0; section < numSections; ++section)
                setTargetQ(ch, section, value, skipSmoothing);
    }

    /// Get the next smoothed frequency in hertz.
    Frequency<T> getNextFreq(size_t ch, size_t section) {
        return Frequency<T>::Hertz(getNextValue(state(ch, section).frequency, true));
    }

    /// Get the next smoothed gain in decibels.
    Gain<T> getNextGain(size_t ch, size_t section) {
        return Gain<T>::Decibels(getNextValue(state(ch, section).gain, false));
    }

    /// Get the next smoothed Q value.
    T getNextQ(size_t ch, size_t section) { return getNextValue(state(ch, section).q, true); }

    Frequency<T> getCurrentFreq(size_t ch, size_t section) const {
        return Frequency<T>::Hertz(getCurrentValue(state(ch, section).frequency, true));
    }
    Gain<T> getCurrentGain(size_t ch, size_t section) const {
        return Gain<T>::Decibels(getCurrentValue(state(ch, section).gain, false));
    }
    T getCurrentQ(size_t ch, size_t section) const { return getCurrentValue(state(ch, section).q, true); }

    Frequency<T> getTargetFreq(size_t ch, size_t section) const {
        return Frequency<T>::Hertz(getTargetValue(state(ch, section).frequency, true));
    }
    Gain<T> getTargetGain(size_t ch, size_t section) const {
        return Gain<T>::Decibels(getTargetValue(state(ch, section).gain, false));
    }
    T getTargetQ(size_t ch, size_t section) const { return getTargetValue(state(ch, section).q, true); }

    size_t getNumChannels() const { return numChannels; }
    size_t getNumSections() const { return numSections; }
    bool isPrepared() const { return prepared; }

  private:
    struct ParameterState {
        T current = T(0);
        T target = T(0);
        bool initialized = false;
    };

    struct Lane {
        ParameterState frequency;
        ParameterState gain;
        ParameterState q;
    };

    size_t numChannels = 0;
    size_t numSections = 0;
    T sampleRate = T(0);
    T controlRate = T(0);
    T smoothingTimeSeconds = T(0);
    Time<T> smoothingTime = Time<T>::Seconds(T(0));
    bool prepared = false;
    std::vector<Lane> lanes;

    void updateSmoothingTime() { smoothingTimeSeconds = smoothingTime.toSeconds(controlRate); }

    size_t index(size_t ch, size_t section) const {
        assert(ch < numChannels && "Channel index out of bounds");
        assert(section < numSections && "Section index out of bounds");
        return ch * numSections + section;
    }

    Lane& state(size_t ch, size_t section) { return lanes[index(ch, section)]; }
    const Lane& state(size_t ch, size_t section) const { return lanes[index(ch, section)]; }

    bool setTarget(ParameterState& parameter, T value, bool logarithmic, bool skipSmoothing) {
        assert(prepared && "FilterParamSmoother must be prepared before setting targets");
        assert(std::isfinite(value) && "Filter parameter target must be finite");
        const T transformedValue = transform(value, logarithmic);
        parameter.target = transformedValue;

        const bool applyImmediately =
            skipSmoothing || !parameter.initialized || smoothingTimeSeconds == T(0);
        if (applyImmediately)
            parameter.current = transformedValue;
        parameter.initialized = true;
        return applyImmediately;
    }

    T getNextValue(ParameterState& parameter, bool logarithmic) {
        assert(parameter.initialized && "Filter parameter target has not been set");
        if (smoothingTimeSeconds == T(0)) {
            parameter.current = parameter.target;
        } else {
            const T alpha = -std::expm1(-T(1) / (smoothingTimeSeconds * controlRate));
            parameter.current += alpha * (parameter.target - parameter.current);
        }
        return inverseTransform(parameter.current, logarithmic);
    }

    T getCurrentValue(const ParameterState& parameter, bool logarithmic) const {
        assert(parameter.initialized && "Filter parameter target has not been set");
        return inverseTransform(parameter.current, logarithmic);
    }

    T getTargetValue(const ParameterState& parameter, bool logarithmic) const {
        assert(parameter.initialized && "Filter parameter target has not been set");
        return inverseTransform(parameter.target, logarithmic);
    }

    static void snapToTarget(ParameterState& parameter) {
        if (parameter.initialized)
            parameter.current = parameter.target;
    }

    static T transform(T value, bool logarithmic) {
        if (!logarithmic)
            return value;
        assert(value > T(0) && "Logarithmic filter parameters must be positive");
        return std::log(value);
    }

    static T inverseTransform(T value, bool logarithmic) { return logarithmic ? std::exp(value) : value; }
};

} // namespace jnsc::detail
