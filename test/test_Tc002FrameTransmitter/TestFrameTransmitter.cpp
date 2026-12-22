/* MIT License
 *
 * Copyright (c) 2019 - 2026 Andreas Merkle <web@blue-andi.de>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*******************************************************************************
    DESCRIPTION
*******************************************************************************/
/**
 * @brief  Test the TC002 frame transmitter.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <FrameTransmitter.h>
#include <FrameEncoder.h>
#include <Util.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/** Kind of a recorded call. */
enum CallType
{
    CALL_LATCH_LOW = 0, /**< Latch written low. */
    CALL_LATCH_HIGH,    /**< Latch written high. */
    CALL_DELAY,         /**< Delay. */
    CALL_SPI            /**< SPI write. */
};

/** A recorded call. */
struct Call
{
    CallType type;  /**< Call type. */
    uint32_t value; /**< Delay in ms or SPI size in bytes. */
};

/** Max. number of recorded calls. */
static const size_t MAX_CALLS = 32U;

/**
 * Fake hardware, which records all calls and simulates a clock.
 * The clock advances by the delays only.
 */
class FakeHw : public IGpioOut, public ISpiOut, public IDelay
{
public:

    Call     calls[MAX_CALLS]; /**< Recorded calls. */
    size_t   callCnt;          /**< Number of recorded calls. */
    uint32_t now;              /**< Fake time in ms. */
    bool     spiResult;        /**< Result of the SPI write. */

    FakeHw() :
        IGpioOut(),
        ISpiOut(),
        IDelay(),
        calls(),
        callCnt(0U),
        now(0U),
        spiResult(true)
    {
    }

    void write(bool level) final
    {
        record((true == level) ? CALL_LATCH_HIGH : CALL_LATCH_LOW, 0U);
    }

    bool write(const uint8_t* data, size_t size) final
    {
        UTIL_NOT_USED(data);
        record(CALL_SPI, static_cast<uint32_t>(size));
        return spiResult;
    }

    void delayMs(uint32_t ms) final
    {
        record(CALL_DELAY, ms);
        now += ms;
    }

    uint32_t nowMs() final
    {
        return now;
    }

private:

    void record(CallType type, uint32_t value)
    {
        if (MAX_CALLS > callCnt)
        {
            calls[callCnt].type  = type;
            calls[callCnt].value = value;
            ++callCnt;
        }
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testLatchSequence();
static void testMinimumFrameInterval();
static void testStopLeavesLatchHigh();
static void testSpiFailureIsReported();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Frame to transmit. */
static uint8_t gFrame[Tc002Frame::FRAME_SIZE];

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Main entry point
 *
 * @param[in] argc  Number of command line arguments
 * @param[in] argv  Command line arguments
 */
extern int main(int argc, char** argv)
{
    UTIL_NOT_USED(argc);
    UTIL_NOT_USED(argv);

    UNITY_BEGIN();

    RUN_TEST(testLatchSequence);
    RUN_TEST(testMinimumFrameInterval);
    RUN_TEST(testStopLeavesLatchHigh);
    RUN_TEST(testSpiFailureIsReported);

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    memset(gFrame, 0, sizeof(gFrame));
}

/**
 * Clean up test. This function will be called after every test by unity.
 */
extern void tearDown(void)
{
    /* Not used. */
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Verify one recorded call.
 *
 * @param[in] hw    Fake hardware
 * @param[in] idx   Call index
 * @param[in] type  Expected call type
 * @param[in] value Expected value
 */
static void expectCall(const FakeHw& hw, size_t idx, CallType type, uint32_t value)
{
    TEST_ASSERT_TRUE(idx < hw.callCnt);
    TEST_ASSERT_EQUAL_INT(type, hw.calls[idx].type);
    TEST_ASSERT_EQUAL_UINT32(value, hw.calls[idx].value);
}

/**
 * A transmission is: latch low, 1 ms, SPI frame, 1 ms, latch high.
 */
static void testLatchSequence()
{
    FakeHw           hw;
    FrameTransmitter transmitter(hw, hw, hw);

    TEST_ASSERT_TRUE(transmitter.transmit(gFrame));

    TEST_ASSERT_EQUAL_UINT32(5U, hw.callCnt);
    expectCall(hw, 0U, CALL_LATCH_LOW, 0U);
    expectCall(hw, 1U, CALL_DELAY, 1U);
    expectCall(hw, 2U, CALL_SPI, Tc002Frame::FRAME_SIZE);
    expectCall(hw, 3U, CALL_DELAY, 1U);
    expectCall(hw, 4U, CALL_LATCH_HIGH, 0U);
}

/**
 * The start of two transmissions is at least 15 ms apart.
 */
static void testMinimumFrameInterval()
{
    FakeHw           hw;
    FrameTransmitter transmitter(hw, hw, hw);

    TEST_ASSERT_TRUE(transmitter.transmit(gFrame));

    /* First transmission started at t = 0 and took 2 ms. Move to t = 5. */
    hw.now     = 5U;
    hw.callCnt = 0U;

    TEST_ASSERT_TRUE(transmitter.transmit(gFrame));

    /* 10 ms wait precedes the latch. */
    TEST_ASSERT_EQUAL_UINT32(6U, hw.callCnt);
    expectCall(hw, 0U, CALL_DELAY, 10U);
    expectCall(hw, 1U, CALL_LATCH_LOW, 0U);

    /* Second transmission started at t = 15. Move to t = 40. */
    hw.now     = 40U;
    hw.callCnt = 0U;

    TEST_ASSERT_TRUE(transmitter.transmit(gFrame));

    TEST_ASSERT_EQUAL_UINT32(5U, hw.callCnt);
    expectCall(hw, 0U, CALL_LATCH_LOW, 0U);
}

/**
 * Stopping leaves the latch high.
 */
static void testStopLeavesLatchHigh()
{
    FakeHw           hw;
    FrameTransmitter transmitter(hw, hw, hw);

    transmitter.stop();

    TEST_ASSERT_EQUAL_UINT32(1U, hw.callCnt);
    expectCall(hw, 0U, CALL_LATCH_HIGH, 0U);
}

/**
 * A failing SPI write is reported, but the latch is released anyway.
 */
static void testSpiFailureIsReported()
{
    FakeHw           hw;
    FrameTransmitter transmitter(hw, hw, hw);

    hw.spiResult = false;

    TEST_ASSERT_FALSE(transmitter.transmit(gFrame));

    TEST_ASSERT_EQUAL_UINT32(5U, hw.callCnt);
    expectCall(hw, 4U, CALL_LATCH_HIGH, 0U);
}
