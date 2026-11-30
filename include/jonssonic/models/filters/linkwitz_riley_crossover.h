// JonssonicDSP - A Modular Realtime C++ Audio DSP Library
// LinkwitzRileyCrossover class header file
// SPDX-License-Identifier: MIT

#pragma once
#include <array>
#include <cassert>
#include <jonssonic/core/filters/biquad_filter.h>

namespace jnsc::models {
/**
 * @brief Two-band Linkwitz-Riley crossover.
 *
 * Supports second-order (12 dB/octave) and fourth-order (24 dB/octave)
 * crossovers. The second-order high output is polarity-inverted; the
 * fourth-order branches are naturally in phase. Their direct sum has unity
 * magnitude and an allpass phase response.
 * @tparam T Sample data type (e.g., float, double).
 * @tparam Order Filter order: 2 or 4.
 */
template <typename T, size_t Order = 2>
class LinkwitzRileyCrossover {
    static_assert(Order == 2 || Order == 4, "LinkwitzRileyCrossover supports only orders 2 and 4");

  public:
    /// Default constructor.
    LinkwitzRileyCrossover() = default;

    /**
     * @brief Parameterized constructor that calls @ref prepare.
     * @param newNumChannels Number of channels.
     * @param newSampleRate Sample rate in Hz.
     */
    LinkwitzRileyCrossover(size_t newNumChannels, T newSampleRate) { prepare(newNumChannels, newSampleRate); }

    /// Default destructor.
    ~LinkwitzRileyCrossover() = default;

    /// No copy nor move semantics.
    LinkwitzRileyCrossover(const LinkwitzRileyCrossover&) = delete;
    LinkwitzRileyCrossover& operator=(const LinkwitzRileyCrossover&) = delete;
    LinkwitzRileyCrossover(LinkwitzRileyCrossover&&) = delete;
    LinkwitzRileyCrossover& operator=(LinkwitzRileyCrossover&&) = delete;

    /**
     * @brief Prepare both branches and clear their state.
     * @param newNumChannels Number of channels, clamped to the library limits.
     * @param newSampleRate Sample rate in Hz, clamped to the library limits.
     * @note Allocates all processing state and initializes the crossover to 1000 Hz.
     */
    void prepare(size_t newNumChannels, T newSampleRate) {
        utils::detail::requireSupportedType<T>();
        using Response = typename BiquadFilter<T>::Response;
        constexpr size_t numSections = Order / 2;
        constexpr T q = Order == 2 ? T(0.5) : T(0.7071067811865475);
        lowpassFilter.prepare(newNumChannels, newSampleRate, numSections);
        highpassFilter.prepare(newNumChannels, newSampleRate, numSections);
        lowpassFilter.setResponse(Response::Lowpass);
        highpassFilter.setResponse(Response::Highpass);
        lowpassFilter.setQ(q);
        highpassFilter.setQ(q);
        setFrequency(Frequency<T>::Hertz(T(1000)));
        reset();
    }

    /// Clear both branches' state without changing the crossover frequency.
    void reset() {
        lowpassFilter.reset();
        highpassFilter.reset();
    }

    /**
     * @brief Set the shared crossover frequency for all channels.
     * @param newFrequency Frequency with units.
     * @note Must call @ref prepare first. Uses the biquad limits of
     * 0.0001 to 0.45 times the sample rate. Updates immediately without smoothing.
     */
    void setFrequency(Frequency<T> newFrequency) {
        assert(isPrepared() && "Crossover must be prepared before setting frequency");
        lowpassFilter.setFrequency(newFrequency);
        highpassFilter.setFrequency(newFrequency);
    }

    /**
     * @brief Split one sample into low and high outputs.
     * @param ch Channel index.
     * @param input Input sample.
     * @return Outputs in the order {low, high}. Add them directly to recombine.
     * The order-2 high output is polarity-inverted; order 4 is naturally in phase.
     * @note Must call @ref prepare before processing.
     */
    std::array<T, 2> processSample(size_t ch, T input) {
        std::array<T, 2> outputs = {lowpassFilter.processSample(ch, input), highpassFilter.processSample(ch, input)};
        if constexpr (Order == 2)
            outputs[1] = -outputs[1];
        return outputs;
    }

    /**
     * @brief Split a block for all channels.
     * @param input Input pointers, one per channel.
     * @param lowOutput Low-band output pointers, one per channel.
     * @param highOutput High-band output pointers, one per channel.
     * @param numSamples Number of samples per channel.
     * @note Must call @ref prepare first. Input may alias either output for the
     * same channel; the two output buffers must not overlap. Zero-length blocks
     * may use null pointers.
     */
    void processBlock(const T* const* input, T* const* lowOutput, T* const* highOutput, size_t numSamples) {
        for (size_t ch = 0; ch < getNumChannels(); ++ch) {
            for (size_t n = 0; n < numSamples; ++n) {
                const auto bands = processSample(ch, input[ch][n]);
                lowOutput[ch][n] = bands[0];
                highOutput[ch][n] = bands[1];
            }
        }
    }

    /// Check whether both branches are prepared.
    bool isPrepared() const { return lowpassFilter.isPrepared() && highpassFilter.isPrepared(); }
    /// Get the number of channels.
    size_t getNumChannels() const { return lowpassFilter.getNumChannels(); }
    /// Get the sample rate in Hz.
    T getSampleRate() const { return lowpassFilter.getSampleRate(); }
    /// Get the clamped crossover frequency.
    Frequency<T> getFrequency() const { return lowpassFilter.getDesign().getFrequency(); }

  private:
    BiquadFilter<T> lowpassFilter;
    BiquadFilter<T> highpassFilter;
};

} // namespace jnsc::models
