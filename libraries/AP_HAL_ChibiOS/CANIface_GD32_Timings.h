/*
 * The MIT License (MIT)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

/* GD32H73x/75x CAN bit timing solver. */
#pragma once

#include <stdint.h>

/*
 * Header only and free of any ChibiOS/AP_HAL dependency so that the solver
 * can be unit tested on the host, see
 * libraries/AP_HAL/tests/test_gd32_can_timings.cpp
 */
namespace GD32CAN {

// CAN_BT field limits, real values before the encoder subtracts one
static const uint16_t BT_MAX_PRESCALER = 1024;
static const uint8_t BT_MAX_SJW = 32;
static const uint8_t BT_MAX_PTS = 64;
static const uint8_t BT_MAX_PBS1 = 32;
static const uint8_t BT_MAX_PBS2 = 32;

// CAN_FDBT field limits, DPTS is the only one that is written raw
static const uint16_t FDBT_MAX_PRESCALER = 1024;
static const uint8_t FDBT_MAX_SJW = 8;
static const uint8_t FDBT_MAX_DPTS = 31;
static const uint8_t FDBT_MAX_DPBS1 = 8;
static const uint8_t FDBT_MAX_DPBS2 = 8;

/*
 * All members are real quanta counts, not the register encoding.
 * pts+pbs1 is the equivalent of the STM32 TSEG1, pbs2 of TSEG2.
 */
struct Timings {
    uint16_t prescaler;
    uint8_t sjw;
    uint8_t pts;
    uint8_t pbs1;
    uint8_t pbs2;
    uint16_t sample_point_permill;
};

inline uint32_t quanta_per_bit(const Timings &t)
{
    return 1U + t.pts + t.pbs1 + t.pbs2;
}

inline uint16_t sample_point_permill(const Timings &t)
{
    return uint16_t((1000U * (1U + t.pts + t.pbs1)) / quanta_per_bit(t));
}

// true when the timing reproduces target_bitrate with no rounding at all
inline bool exact_for(uint32_t core_clock, uint32_t target_bitrate, const Timings &t)
{
    const uint64_t got = uint64_t(target_bitrate) * t.prescaler * quanta_per_bit(t);
    return got == uint64_t(core_clock);
}

inline uint32_t encodeBT(const Timings &t)
{
    return (uint32_t((t.pbs2 - 1) & 0x1F) << 0) |
           (uint32_t((t.pbs1 - 1) & 0x1F) << 5) |
           (uint32_t((t.pts - 1) & 0x3F) << 10) |
           (uint32_t((t.sjw - 1) & 0x1F) << 16) |
           (uint32_t((t.prescaler - 1) & 0x3FF) << 21);
}

// DPTS carries its real value, every other FDBT field is real value - 1
inline uint32_t encodeFDBT(const Timings &t)
{
    return (uint32_t((t.pbs2 - 1) & 0x7) << 0) |
           (uint32_t((t.pbs1 - 1) & 0x7) << 5) |
           (uint32_t(t.pts & 0x1F) << 10) |
           (uint32_t((t.sjw - 1) & 0x7) << 16) |
           (uint32_t((t.prescaler - 1) & 0x3FF) << 20);
}

/*
 * Arbitration phase solver. This deliberately mirrors the search in
 * CANFDIface.cpp so that a mixed GD32/STM32 DroneCAN bus converges on the
 * same sample point, the only GD32 specific part is splitting TSEG1.
 */
inline bool computeTimings(uint32_t core_clock, uint32_t target_bitrate, Timings &out)
{
    if (core_clock == 0 || target_bitrate == 0) {
        return false;
    }
    if ((core_clock % target_bitrate) != 0) {
        return false;
    }

    const uint8_t max_quanta_per_bit = (target_bitrate >= 1000000) ? 10 : 17;
    const uint16_t max_sample_point_permill = 900;
    const uint8_t max_bs1 = 16;
    const uint8_t max_bs2 = 8;

    const uint32_t prescaler_bs = core_clock / target_bitrate;

    uint8_t bs1_bs2_sum = uint8_t(max_quanta_per_bit - 1);
    while ((prescaler_bs % (1U + bs1_bs2_sum)) != 0) {
        if (bs1_bs2_sum <= 2) {
            return false;
        }
        bs1_bs2_sum--;
    }

    const uint32_t prescaler = prescaler_bs / (1U + bs1_bs2_sum);
    if (prescaler < 1 || prescaler > BT_MAX_PRESCALER) {
        return false;
    }

    /*
     * Aim for a 7/8 sample point, rounding to nearest. If that overshoots
     * the permitted window fall back to rounding towards zero.
     */
    uint8_t bs1 = uint8_t(((7 * bs1_bs2_sum - 1) + 4) / 8);
    uint8_t bs2 = uint8_t(bs1_bs2_sum - bs1);
    if ((1000U * (1U + bs1)) / (1U + bs1 + bs2) > max_sample_point_permill) {
        bs1 = uint8_t((7 * bs1_bs2_sum - 1) / 8);
        bs2 = uint8_t(bs1_bs2_sum - bs1);
    }

    // GD32 needs at least one quantum in each of PTS and PBS1
    if (bs1 < 2 || bs1 > max_bs1 || bs2 < 1 || bs2 > max_bs2) {
        return false;
    }

    out.prescaler = uint16_t(prescaler);
    out.pbs1 = uint8_t(bs1 / 2);
    out.pts = uint8_t(bs1 - out.pbs1);
    out.pbs2 = bs2;
    out.sjw = 1;
    out.sample_point_permill = sample_point_permill(out);

    if (out.pts < 1 || out.pts > BT_MAX_PTS ||
        out.pbs1 < 1 || out.pbs1 > BT_MAX_PBS1 ||
        out.pbs2 < 1 || out.pbs2 > BT_MAX_PBS2 ||
        out.sjw > BT_MAX_SJW || out.sjw > out.pbs1 || out.sjw > out.pbs2) {
        return false;
    }

    return exact_for(core_clock, target_bitrate, out);
}

/*
 * Data phase solver. DPBS1/DPBS2 are only three bits wide, which leaves a
 * generic search almost no room, so use a table validated against the
 * caller supplied clock instead.
 */
inline bool computeFDTimings(uint32_t core_clock, uint32_t target_bitrate, Timings &out)
{
    struct Entry {
        uint32_t bitrate;
        uint16_t prescaler;
        uint8_t pts;
        uint8_t pbs1;
        uint8_t pbs2;
        uint8_t sjw;
    };

    // sized for a 300MHz CAN kernel clock, all entries sit at an 80% sample point
    static const Entry table[] = {
        { 1000000, 15, 7, 8, 4, 4 },
        { 2000000, 15, 2, 5, 2, 2 },
        { 4000000,  5, 3, 8, 3, 3 },
        { 5000000,  4, 3, 8, 3, 3 },
    };

    for (uint8_t i = 0; i < sizeof(table)/sizeof(table[0]); i++) {
        if (table[i].bitrate != target_bitrate) {
            continue;
        }
        Timings t;
        t.prescaler = table[i].prescaler;
        t.pts = table[i].pts;
        t.pbs1 = table[i].pbs1;
        t.pbs2 = table[i].pbs2;
        t.sjw = table[i].sjw;
        t.sample_point_permill = sample_point_permill(t);

        if (t.pts > FDBT_MAX_DPTS ||
            t.pbs1 < 1 || t.pbs1 > FDBT_MAX_DPBS1 ||
            t.pbs2 < 1 || t.pbs2 > FDBT_MAX_DPBS2 ||
            t.sjw < 1 || t.sjw > FDBT_MAX_SJW ||
            t.sjw > t.pbs1 || t.sjw > t.pbs2 ||
            t.prescaler < 1 || t.prescaler > FDBT_MAX_PRESCALER) {
            return false;
        }

        // reject silently running off target if the board clocks CAN differently
        if (!exact_for(core_clock, target_bitrate, t)) {
            return false;
        }
        out = t;
        return true;
    }
    return false;
}

} // namespace GD32CAN
