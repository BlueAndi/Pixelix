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
 * @file   TestAudiod.cpp
 * @brief  Tests of the audio helper protocol and the square wave generator
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <AudiodProtocol.h>
#include <SquareWave.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testCommandRoundTrip();
static void testDecodeRejectsWrongSize();
static void testDecodeRejectsReserved();
static void testDecodeKeepsLatest();
static void testReadyRoundTrip();
static void testAmplitudeScales();
static void testDutyCycleIsClipped();
static void testSquareWavePeriod();
static void testPhaseResetsOnNewFrequency();
static void testDutyCycleZeroIsSilent();
static void testFrequencyAboveNyquistIsSilent();

extern void runAudiodStartPolicyTests();


/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Sample rate used by the square wave tests in Hz. */
static const uint32_t TEST_SAMPLE_RATE = 48000U;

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
    (void)argc;
    (void)argv;

    UNITY_BEGIN();

    RUN_TEST(testCommandRoundTrip);
    RUN_TEST(testDecodeRejectsWrongSize);
    RUN_TEST(testDecodeRejectsReserved);
    RUN_TEST(testDecodeKeepsLatest);
    RUN_TEST(testReadyRoundTrip);
    RUN_TEST(testAmplitudeScales);
    RUN_TEST(testDutyCycleIsClipped);
    RUN_TEST(testSquareWavePeriod);
    RUN_TEST(testPhaseResetsOnNewFrequency);
    RUN_TEST(testDutyCycleZeroIsSilent);
    RUN_TEST(testFrequencyAboveNyquistIsSilent);

    runAudiodStartPolicyTests();

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    /* Not used. */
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
 * A command is encoded little endian with a zero reserved field and decodes to the same values.
 */
static void testCommandRoundTrip()
{
    const uint8_t           expected[AudiodProtocol::COMMAND_SIZE] = { 0xB8U, 0x01U, 0x00U, 0x00U, 0x7DU, 0x00U, 0x00U, 0x00U };
    uint8_t                 buffer[AudiodProtocol::COMMAND_SIZE + 2U];
    AudiodProtocol::Command cmd     = { 440U, 125U };
    AudiodProtocol::Command decoded = { 0U, 0U };

    TEST_ASSERT_EQUAL_UINT32(AudiodProtocol::COMMAND_SIZE, AudiodProtocol::encodeCommand(cmd, buffer, sizeof(buffer)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, buffer, AudiodProtocol::COMMAND_SIZE);
    TEST_ASSERT_TRUE(AudiodProtocol::decodeCommand(buffer, AudiodProtocol::COMMAND_SIZE, decoded));
    TEST_ASSERT_EQUAL_UINT32(440U, decoded.frequency);
    TEST_ASSERT_EQUAL_UINT16(125U, decoded.dutyCycle);

    /* A buffer which is too small is not written. */
    TEST_ASSERT_EQUAL_UINT32(0U, AudiodProtocol::encodeCommand(cmd, buffer, AudiodProtocol::COMMAND_SIZE - 1U));
}

/**
 * A packet of another size than a command is dropped.
 */
static void testDecodeRejectsWrongSize()
{
    uint8_t                 buffer[AudiodProtocol::COMMAND_SIZE + 1U];
    AudiodProtocol::Command cmd = { 440U, 125U };

    (void)AudiodProtocol::encodeCommand(cmd, buffer, sizeof(buffer));
    TEST_ASSERT_FALSE(AudiodProtocol::decodeCommand(buffer, AudiodProtocol::COMMAND_SIZE - 1U, cmd));
    TEST_ASSERT_FALSE(AudiodProtocol::decodeCommand(buffer, AudiodProtocol::COMMAND_SIZE + 1U, cmd));
    TEST_ASSERT_FALSE(AudiodProtocol::decodeCommand(nullptr, AudiodProtocol::COMMAND_SIZE, cmd));
}

/**
 * A command with a non-zero reserved field is dropped.
 */
static void testDecodeRejectsReserved()
{
    uint8_t                 buffer[AudiodProtocol::COMMAND_SIZE];
    AudiodProtocol::Command cmd = { 440U, 125U };

    (void)AudiodProtocol::encodeCommand(cmd, buffer, sizeof(buffer));
    buffer[6U] = 1U;
    TEST_ASSERT_FALSE(AudiodProtocol::decodeCommand(buffer, sizeof(buffer), cmd));
}

/**
 * Of several queued packets the last valid command wins.
 */
static void testDecodeKeepsLatest()
{
    uint8_t                 first[AudiodProtocol::COMMAND_SIZE];
    uint8_t                 junk[3U] = { 1U, 2U, 3U };
    uint8_t                 last[AudiodProtocol::COMMAND_SIZE];
    AudiodProtocol::Command cmdFirst   = { 440U, 125U };
    AudiodProtocol::Command cmdLast    = { 880U, 50U };
    AudiodProtocol::Command result     = { 0U, 0U };
    const uint8_t* const    packets[3] = { first, junk, last };
    const size_t            lengths[3] = { sizeof(first), sizeof(junk), sizeof(last) };

    (void)AudiodProtocol::encodeCommand(cmdFirst, first, sizeof(first));
    (void)AudiodProtocol::encodeCommand(cmdLast, last, sizeof(last));

    TEST_ASSERT_TRUE(AudiodProtocol::decodeLatest(packets, lengths, 3U, result));
    TEST_ASSERT_EQUAL_UINT32(880U, result.frequency);
    TEST_ASSERT_EQUAL_UINT16(50U, result.dutyCycle);

    /* Only junk: nothing valid. */
    TEST_ASSERT_FALSE(AudiodProtocol::decodeLatest(&packets[1], &lengths[1], 1U, result));
}

/**
 * The ready packet is "RDY1" and only that is recognized.
 */
static void testReadyRoundTrip()
{
    uint8_t       buffer[AudiodProtocol::READY_SIZE];
    const uint8_t other[AudiodProtocol::READY_SIZE] = { 'R', 'D', 'Y', '0' };

    TEST_ASSERT_EQUAL_UINT32(AudiodProtocol::READY_SIZE, AudiodProtocol::encodeReady(buffer, sizeof(buffer)));
    TEST_ASSERT_EQUAL_MEMORY("RDY1", buffer, AudiodProtocol::READY_SIZE);
    TEST_ASSERT_TRUE(AudiodProtocol::isReady(buffer, sizeof(buffer)));
    TEST_ASSERT_FALSE(AudiodProtocol::isReady(other, sizeof(other)));
    TEST_ASSERT_FALSE(AudiodProtocol::isReady(buffer, AudiodProtocol::READY_SIZE - 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, AudiodProtocol::encodeReady(buffer, AudiodProtocol::READY_SIZE - 1U));
}

/**
 * The amplitude scales linearly with the duty cycle.
 */
static void testAmplitudeScales()
{
    TEST_ASSERT_EQUAL_INT16(12000, AudiodProtocol::amplitude(125U));
    TEST_ASSERT_EQUAL_INT16(0, AudiodProtocol::amplitude(0U));
    TEST_ASSERT_EQUAL_INT16(4800, AudiodProtocol::amplitude(50U));
}

/**
 * A duty cycle above the full scale (IBuzzerDrv allows up to 1023) is clipped.
 */
static void testDutyCycleIsClipped()
{
    TEST_ASSERT_EQUAL_INT16(12000, AudiodProtocol::amplitude(1023U));
}

/**
 * At 48 kHz a 1 kHz tone has a period of 48 samples: 24 high, 24 low.
 */
static void testSquareWavePeriod()
{
    SquareWave wave(TEST_SAMPLE_RATE);
    int16_t    samples[96U];
    size_t     idx = 0U;

    wave.setTone(1000U, 125U);
    TEST_ASSERT_FALSE(wave.isSilent());
    wave.fill(samples, 96U);

    for (idx = 0U; idx < 96U; ++idx)
    {
        int16_t expected = (24U > (idx % 48U)) ? 12000 : -12000;

        TEST_ASSERT_EQUAL_INT16_MESSAGE(expected, samples[idx], "Sample mismatch");
    }
}

/**
 * A new frequency starts at phase 0, i.e. with the high half period.
 */
static void testPhaseResetsOnNewFrequency()
{
    SquareWave wave(TEST_SAMPLE_RATE);
    int16_t    samples[30U];

    wave.setTone(1000U, 125U);
    wave.fill(samples, 30U); /* Ends in the low half period. */
    TEST_ASSERT_EQUAL_INT16(-12000, samples[29U]);

    wave.setTone(2000U, 125U);
    wave.fill(samples, 1U);
    TEST_ASSERT_EQUAL_INT16(12000, samples[0U]);
}

/**
 * A duty cycle of 0 is silence.
 */
static void testDutyCycleZeroIsSilent()
{
    SquareWave wave(TEST_SAMPLE_RATE);
    int16_t    samples[16U];
    int16_t    zeros[16U];

    memset(samples, 0x55, sizeof(samples));
    memset(zeros, 0, sizeof(zeros));

    wave.setTone(1000U, 0U);
    TEST_ASSERT_TRUE(wave.isSilent());
    wave.fill(samples, 16U);
    TEST_ASSERT_EQUAL_INT16_ARRAY(zeros, samples, 16U);
}

/**
 * A frequency above half the sample rate can not be represented and is silence.
 */
static void testFrequencyAboveNyquistIsSilent()
{
    SquareWave wave(TEST_SAMPLE_RATE);
    int16_t    samples[16U];
    int16_t    zeros[16U];

    memset(samples, 0x55, sizeof(samples));
    memset(zeros, 0, sizeof(zeros));

    wave.setTone(30000U, 125U);
    TEST_ASSERT_TRUE(wave.isSilent());
    wave.fill(samples, 16U);
    TEST_ASSERT_EQUAL_INT16_ARRAY(zeros, samples, 16U);
}
