// JonssonicDSP - A Modular Realtime C++ Audio DSP Library
// Biquad filter class combining design and topology for multi-channel, multi-section filtering
// SPDX-License-Identifier: MIT

#pragma once
#include "jonssonic/core/common/control_rate_scheduler.h"
#include "jonssonic/core/filters/detail/bilinear_biquad_design.h"
#include "jonssonic/core/filters/detail/df1_biquad_topology.h"
#include "jonssonic/core/filters/detail/df2t_biquad_topology.h"
#include "jonssonic/core/filters/detail/filter_param_smoother.h"
#include "jonssonic/core/filters/routing.h"
#include <type_traits>

namespace jnsc {
/**
 * @brief BiquadFilter class that combines filter design and topology to implement a multi-channel,
 * multi-section biquad filter.
 * @tparam T Sample data type (e.g., float, double)
 * @tparam Topology Filter topology type (e.g., DF2TBiquadTopology<T>)
 * @tparam Design Filter design type (e.g., BilinearBiquadDesign<T>)
 * @tparam RoutingType Filter routing type (Series or Parallel)
 */
template <typename T,
          typename Topology = detail::DF2TBiquadTopology<T>,
          typename Design = detail::BilinearBiquadDesign<T>,
          Routing RoutingType = Routing::Series>
class BiquadFilter {
  public:
    /// Type alias for response types from the design
    using Response = typename Design::Response;

    /// Default constructor
    BiquadFilter() = default;

    /**
     * @brief Parameterized constructor that calls @ref prepare.
     * @param newNumChannels Number of channels
     * @param newSampleRate Sample rate in Hz
     * @param newNumSections Number of second-order sections (default is 1)
     */
    BiquadFilter(size_t newNumChannels, T newSampleRate, size_t newNumSections = 1) {
        prepare(newNumChannels, newSampleRate, newNumSections);
    }

    /// Default destructor
    ~BiquadFilter() = default;

    /// No copy semantics nor move semantics
    BiquadFilter(const BiquadFilter&) = delete;
    const BiquadFilter& operator=(const BiquadFilter&) = delete;
    BiquadFilter(BiquadFilter&&) = delete;
    const BiquadFilter& operator=(BiquadFilter&&) = delete;

    /// Reset the filter state
    void reset() {
        topology.reset();
        paramSmoother.reset();
        controlRateScheduler.reset();
    }

    /// Set the smoothing time for frequency, gain, and Q parameters.
    void setParameterSmoothingTime(Time<T> time) { paramSmoother.setSmoothingTime(time); }

    /**
     * Prepare the filter engine for processing.
     * @param newNumChannels Number of channels
     * @param newSampleRate Sample rate in Hz
     * @param newNumSections Number of second-order sections (default is 1)
     * @note Prepares both the topology and design components of the engine.
     */
    void prepare(size_t newNumChannels, T newSampleRate, size_t newNumSections = 1, T newControlRate = T(1000)) {

        // Prepare the topology and design components
        topology.prepare(newNumChannels, newNumSections);
        design.prepare(newNumChannels, newSampleRate, newNumSections);

        // Store the number of channels, sections, and sample rate for later use
        const size_t numChannels = topology.getNumChannels();
        const size_t numSections = topology.getNumSections();
        const T sampleRate = design.getSampleRate();

        // Prepare parameter smoothing and its control-rate scheduler.
        paramSmoother.prepare(numChannels, numSections, sampleRate, newControlRate);
        controlRateScheduler.prepare(sampleRate, newControlRate);

        // Initialize all filter parameters to their current design values and apply them to the topology.
        for (size_t ch = 0; ch < numChannels; ++ch) {
            for (size_t section = 0; section < numSections; ++section) {
                paramSmoother.setTargetFreq(ch, section, design.getFrequency(ch, section), true);
                paramSmoother.setTargetGain(ch, section, design.getGain(ch, section), true);
                paramSmoother.setTargetQ(ch, section, design.getQ(ch, section), true);
                applyFilter(ch, section);
            }
        }
    }

    /**
     * @brief Process one sample through all sections in series.
     * @param ch Channel index.
     * @param input Input sample.
     * @return Cascaded output sample.
     * @note Must call @ref prepare first. Parameter smoothing is advanced by @ref processBlock.
     */
    template <Routing R = RoutingType, std::enable_if_t<R == RoutingType && R == Routing::Series, int> = 0>
    T processSample(size_t ch, T input) {
        T output = input;
        for (size_t s = 0; s < topology.getNumSections(); ++s)
            output = topology.processSample(ch, s, output);
        return output;
    }

    /**
     * @brief Process one sample independently through every parallel section.
     * @param ch Channel index.
     * @param input Input sample shared by all sections.
     * @param outputs Caller-provided array of getNumSections() output samples.
     * @note Must call @ref prepare first. Parameter smoothing is advanced by @ref processBlock.
     */
    template <Routing R = RoutingType, std::enable_if_t<R == RoutingType && R == Routing::Parallel, int> = 0>
    void processSample(size_t ch, T input, T* outputs) {
        for (size_t s = 0; s < topology.getNumSections(); ++s)
            outputs[s] = topology.processSample(ch, s, input);
    }

    /**
     * @brief Process a block through all sections in series.
     * @param input Input pointers [channel][sample].
     * @param output Output pointers [channel][sample].
     * @param numSamples Number of samples per channel.
     * @note Must call @ref prepare first. Filter updated at control rate.
     */
    template <Routing R = RoutingType, std::enable_if_t<R == RoutingType && R == Routing::Series, int> = 0>
    void processBlock(const T* const* input, T* const* output, size_t numSamples) {
        controlRateScheduler.process(
            numSamples,
            [this]() { updateAllFilters(); },
            [this, input, output](size_t offset, size_t count) {
                for (size_t ch = 0; ch < topology.getNumChannels(); ++ch)
                    for (size_t n = offset; n < offset + count; ++n)
                        output[ch][n] = processSample(ch, input[ch][n]);
            });
    }

    /**
     * @brief Process a block independently through every parallel section.
     * @param input Input pointers [channel][sample].
     * @param outputs Output pointers [section][channel][sample].
     * @param numSamples Number of samples per channel.
     * @note Available for parallel routing only. Must call @ref prepare first.
     * Provide distinct buffers for all outputs. Input may alias one section's
     * output for the same channel. Zero-length blocks may use null pointers.
     */
    template <Routing R = RoutingType, std::enable_if_t<R == RoutingType && R == Routing::Parallel, int> = 0>
    void processBlock(const T* const* input, T* const* const* outputs, size_t numSamples) {
        controlRateScheduler.process(
            numSamples,
            [this]() { updateAllFilters(); },
            [this, input, outputs](size_t offset, size_t count) {
                for (size_t ch = 0; ch < topology.getNumChannels(); ++ch) {
                    for (size_t n = offset; n < offset + count; ++n) {
                        const T sample = input[ch][n];
                        for (size_t section = 0; section < topology.getNumSections(); ++section)
                            outputs[section][ch][n] = topology.processSample(ch, section, sample);
                    }
                }
            });
    }

    /**
     * @brief Set the filter response type for all channels and sections.
     * @param newResponse Desired filter response type.
     */
    void setResponse(Response newResponse) {
        for (size_t ch = 0; ch < topology.getNumChannels(); ++ch) {
            for (size_t section = 0; section < topology.getNumSections(); ++section)
                setResponse(ch, section, newResponse);
        }
    }

    /**
     * @brief Set the filter frequency for all channels and sections.
     * @param newFreq Frequency struct.
     */
    void setFrequency(Frequency<T> newFreq, bool skipSmoothing = false) {
        for (size_t ch = 0; ch < topology.getNumChannels(); ++ch) {
            for (size_t section = 0; section < topology.getNumSections(); ++section)
                setFrequency(ch, section, newFreq, skipSmoothing);
        }
    }

    /**
     * @brief Set the quality factor (Q) for all channels and sections.
     * @param newQ Quality factor.
     */
    void setQ(T newQ, bool skipSmoothing = false) {
        for (size_t ch = 0; ch < topology.getNumChannels(); ++ch) {
            for (size_t section = 0; section < topology.getNumSections(); ++section)
                setQ(ch, section, newQ, skipSmoothing);
        }
    }

    /**
     * @brief Set the gain for all channels and sections.
     * @param newGain Gain struct.
     */
    void setGain(Gain<T> newGain, bool skipSmoothing = false) {
        for (size_t ch = 0; ch < topology.getNumChannels(); ++ch) {
            for (size_t section = 0; section < topology.getNumSections(); ++section)
                setGain(ch, section, newGain, skipSmoothing);
        }
    }

    /// Get reference to the topology for direct access (e.g., for testing)
    const Topology& getTopology() const { return topology; }
    /// Get reference to the design for direct access (e.g., for testing)
    const Design& getDesign() const { return design; }
    /// Check if the filter is prepared
    bool isPrepared() const { return topology.isPrepared(); }
    /// Get the number of channels
    size_t getNumChannels() const { return topology.getNumChannels(); }
    /// Get the sample rate from the design
    T getSampleRate() const { return design.getSampleRate(); }
    /// Get the number of sections
    size_t getNumSections() const { return topology.getNumSections(); }

    /// Forward declaration of proxy classes for channel and section parameter setting.
    class ChannelSectionProxy;

    ///  Proxy class for setting parameters on a specific channel across all sections.
    class ChannelProxy {
      public:
        ChannelProxy(BiquadFilter& bqf, size_t ch) : bqf(bqf), ch(ch) {
            assert(ch < bqf.topology.getNumChannels() && "Channel index out of bounds");
        }

        // Access specific section of this channel
        ChannelSectionProxy section(size_t sectionIdx) { return ChannelSectionProxy(bqf, ch, sectionIdx); }

        void setResponse(Response newResponse) {
            for (size_t s = 0; s < bqf.topology.getNumSections(); ++s) {
                bqf.setResponse(ch, s, newResponse);
            }
        }

        void setFrequency(Frequency<T> newFreq, bool skipSmoothing = false) {
            for (size_t s = 0; s < bqf.topology.getNumSections(); ++s)
                bqf.setFrequency(ch, s, newFreq, skipSmoothing);
        }

        void setQ(T newQ, bool skipSmoothing = false) {
            for (size_t s = 0; s < bqf.topology.getNumSections(); ++s)
                bqf.setQ(ch, s, newQ, skipSmoothing);
        }

        void setGain(Gain<T> newGain, bool skipSmoothing = false) {
            for (size_t s = 0; s < bqf.topology.getNumSections(); ++s)
                bqf.setGain(ch, s, newGain, skipSmoothing);
        }

      private:
        BiquadFilter& bqf;
        size_t ch;
    };

    /// Proxy class for setting parameters on a specific section across all channels.
    class SectionProxy {
      public:
        SectionProxy(BiquadFilter& bqf, size_t section) : bqf(bqf), section(section) {}

        void setResponse(Response newResponse) {
            for (size_t ch = 0; ch < bqf.topology.getNumChannels(); ++ch)
                bqf.setResponse(ch, section, newResponse);
        }

        void setFrequency(Frequency<T> newFreq, bool skipSmoothing = false) {
            for (size_t ch = 0; ch < bqf.topology.getNumChannels(); ++ch)
                bqf.setFrequency(ch, section, newFreq, skipSmoothing);
        }

        // Access specific channel of this section
        ChannelSectionProxy channel(size_t channelIdx) { return ChannelSectionProxy(bqf, channelIdx, section); }

        void setQ(T newQ, bool skipSmoothing = false) {
            for (size_t ch = 0; ch < bqf.topology.getNumChannels(); ++ch)
                bqf.setQ(ch, section, newQ, skipSmoothing);
        }

        void setGain(Gain<T> newGain, bool skipSmoothing = false) {
            for (size_t ch = 0; ch < bqf.topology.getNumChannels(); ++ch)
                bqf.setGain(ch, section, newGain, skipSmoothing);
        }

      private:
        BiquadFilter& bqf;
        size_t section;
    };

    /// Proxy class for setting parameters on a specific channel and section.
    class ChannelSectionProxy {
      public:
        ChannelSectionProxy(BiquadFilter& bqf, size_t ch, size_t section) : bqf(bqf), ch(ch), section(section) {
            assert(ch < bqf.topology.getNumChannels() && "Channel index out of bounds");
            assert(section < bqf.topology.getNumSections() && "Section index out of bounds");
        }

        void setResponse(Response newResponse) { bqf.setResponse(ch, section, newResponse); }

        void setFrequency(Frequency<T> newFreq, bool skipSmoothing = false) {
            bqf.setFrequency(ch, section, newFreq, skipSmoothing);
        }

        void setQ(T newQ, bool skipSmoothing = false) { bqf.setQ(ch, section, newQ, skipSmoothing); }

        void setGain(Gain<T> newGain, bool skipSmoothing = false) { bqf.setGain(ch, section, newGain, skipSmoothing); }

      private:
        BiquadFilter& bqf;
        size_t ch;
        size_t section;
    };

    /**
     * @brief Access a specific channel proxy for setting parameters across all sections of that channel.
     * @param ch Channel index.
     * @return ChannelProxy instance for the specified channel.
     */
    ChannelProxy channel(size_t ch) { return ChannelProxy(*this, ch); }

    /**
     * @brief Access a specific section proxy for setting parameters across all channels of that section.
     * @param section Section index.
     * @return SectionProxy instance for the specified section.
     */
    SectionProxy section(size_t section) { return SectionProxy(*this, section); }

  private:
    // Topology and design instances
    Topology topology;
    Design design;

    // Filter parameter smoother
    detail::FilterParamSmoother<T> paramSmoother;

    // Control rate scheduler for updating filter parameters at the control rate
    ControlRateScheduler controlRateScheduler;

    void setResponse(size_t ch, size_t section, Response newResponse) {
        design.setResponse(ch, section, newResponse);
        applyFilter(ch, section);
    }

    void setFrequency(size_t ch, size_t section, Frequency<T> newFreq, bool skipSmoothing) {
        if (paramSmoother.setTargetFreq(ch, section, newFreq, skipSmoothing))
            applyFilter(ch, section);
    }

    void setGain(size_t ch, size_t section, Gain<T> newGain, bool skipSmoothing) {
        if (paramSmoother.setTargetGain(ch, section, newGain, skipSmoothing))
            applyFilter(ch, section);
    }

    void setQ(size_t ch, size_t section, T newQ, bool skipSmoothing) {
        if (paramSmoother.setTargetQ(ch, section, newQ, skipSmoothing))
            applyFilter(ch, section);
    }

    void updateAllFilters() {
        for (size_t ch = 0; ch < topology.getNumChannels(); ++ch)
            for (size_t section = 0; section < topology.getNumSections(); ++section)
                updateFilter(ch, section);
    }

    // Advance parameter smoothing and apply the resulting coefficients.
    void updateFilter(size_t ch, size_t section) {
        design.setFrequency(ch, section, paramSmoother.getNextFreq(ch, section));
        design.setGain(ch, section, paramSmoother.getNextGain(ch, section));
        design.setQ(ch, section, paramSmoother.getNextQ(ch, section));
        applyCoefficients(ch, section);
    }

    // Apply current parameter values without advancing smoothing.
    void applyFilter(size_t ch, size_t section) {
        design.setFrequency(ch, section, paramSmoother.getCurrentFreq(ch, section));
        design.setGain(ch, section, paramSmoother.getCurrentGain(ch, section));
        design.setQ(ch, section, paramSmoother.getCurrentQ(ch, section));
        applyCoefficients(ch, section);
    }

    void applyCoefficients(size_t ch, size_t section) {
        T b0, b1, b2, a1, a2;
        design.computeCoeffs(ch, section, b0, b1, b2, a1, a2);
        topology.setCoeffs(ch, section, b0, b1, b2, a1, a2);
    }
};

} // namespace jnsc
