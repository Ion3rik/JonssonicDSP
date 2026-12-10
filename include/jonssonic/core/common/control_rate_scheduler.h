#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>

namespace jnsc {

class ControlRateScheduler {
  public:
    /// Default constructor
    ControlRateScheduler() = default;

    /**
     * @brief Constructor that prepares the scheduler with the given sample rate and control rate.
     * @param sampleRate The sample rate in Hz.
     * @param controlRate The control rate in Hz.
     */
    ControlRateScheduler(double sampleRate, double controlRate) { prepare(sampleRate, controlRate); }

    /// No copy semantics nor move semantics
    ControlRateScheduler(const ControlRateScheduler&) = delete;
    const ControlRateScheduler& operator=(const ControlRateScheduler&) = delete;
    ControlRateScheduler(ControlRateScheduler&&) = delete;
    const ControlRateScheduler& operator=(ControlRateScheduler&&) = delete;

    /// Reset the scheduler to its initial state.
    void reset() { samplesUntilTick = interval; }

    /**
     * @brief Prepare the scheduler with the given sample rate and control rate.
     * @param sampleRate The sample rate in Hz.
     * @param controlRate The control rate in Hz.
     */
    void prepare(double sampleRate, double controlRate) {
        assert(sampleRate > 0.0);
        assert(controlRate > 0.0);
        assert(controlRate <= sampleRate);

        interval = static_cast<std::size_t>(std::round(sampleRate / controlRate));

        interval = std::max<std::size_t>(interval, 1);
        samplesUntilTick = interval;
    }

    /**
     * @brief Process a block of samples, calling the control callback at the specified control rate.
     * @tparam ControlCallback Type of the control callback function.
     * @tparam ProcessCallback Type of the process callback function.
     * @param numSamples The number of samples to process.
     * @param controlCallback The callback function to call at the control rate.
     * @param processCallback The callback function to call for processing samples.
     */
    template <typename ControlCallback, typename ProcessCallback>
    void process(std::size_t numSamples, ControlCallback&& controlCallback, ProcessCallback&& processCallback) {
        std::size_t offset = 0;

        while (offset < numSamples) {
            const auto count = std::min(samplesUntilTick, numSamples - offset);

            processCallback(offset, count);

            offset += count;
            samplesUntilTick -= count;

            if (samplesUntilTick == 0) {
                controlCallback();
                samplesUntilTick = interval;
            }
        }
    }

    /// Get the current control rate interval in samples.
    std::size_t getInterval() const { return interval; }

    /// Get the number of samples remaining until the next control tick.
    std::size_t getSamplesUntilTick() const { return samplesUntilTick; }

  private:
    std::size_t interval = 1;
    std::size_t samplesUntilTick = 1;
};

} // namespace jnsc