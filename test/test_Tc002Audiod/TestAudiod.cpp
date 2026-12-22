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
 * @brief  Tests of the audio helper protocol and the sine wave generator
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <AudiodProtocol.h>
#include <SineWave.h>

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
static void testReadyRoundTrip();
static void testAmplitudeFollowsLogarithmicCurve();
static void testDutyCycleIsClipped();
static void testSineWaveShape();
static void testToneFadesIn();
static void testStopFadesOut();
static void testSameToneKeepsSounding();
static void testRepeatedToneIsRetriggered();
static void testNewFrequencyStartsAfterFadeOut();
static void testDutyCycleZeroIsSilent();
static void testFrequencyAboveNyquistIsSilent();
static void fillSteadyTone(SineWave& wave, uint32_t frequency);
static void assertSine(const int16_t* samples, size_t count, uint32_t frequency, size_t startIdx);

extern void runAudiodStartPolicyTests();


/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Sample rate used by the sine wave tests in Hz. */
static const uint32_t TEST_SAMPLE_RATE = 48000U;

/** Samples of a fade in or out at the test sample rate (4 ms). */
static const size_t FADE_SAMPLES       = 192U;

/** Tolerated deviation of a sample from the ideal sine, caused by the table resolution. */
static const int16_t SINE_TOLERANCE    = 100;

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
    RUN_TEST(testReadyRoundTrip);
    RUN_TEST(testAmplitudeFollowsLogarithmicCurve);
    RUN_TEST(testDutyCycleIsClipped);
    RUN_TEST(testSineWaveShape);
    RUN_TEST(testToneFadesIn);
    RUN_TEST(testStopFadesOut);
    RUN_TEST(testSameToneKeepsSounding);
    RUN_TEST(testRepeatedToneIsRetriggered);
    RUN_TEST(testNewFrequencyStartsAfterFadeOut);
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
 * The amplitude follows a logarithmic curve: the full duty cycle is the full
 * scale and every fifth of the duty cycle is 6 dB less, down to silence at 0.
 */
static void testAmplitudeFollowsLogarithmicCurve()
{
    TEST_ASSERT_EQUAL_INT16(12000, AudiodProtocol::amplitude(125U));
    TEST_ASSERT_INT16_WITHIN(1, 6014, AudiodProtocol::amplitude(100U));
    TEST_ASSERT_INT16_WITHIN(1, 3014, AudiodProtocol::amplitude(75U));
    TEST_ASSERT_INT16_WITHIN(1, 1511, AudiodProtocol::amplitude(50U));
    TEST_ASSERT_INT16_WITHIN(1, 757, AudiodProtocol::amplitude(25U));
    TEST_ASSERT_INT16_WITHIN(1, 390, AudiodProtocol::amplitude(1U));
    TEST_ASSERT_EQUAL_INT16(0, AudiodProtocol::amplitude(0U));
}

/**
 * A duty cycle above the full scale (IBuzzerDrv allows up to 1023) is clipped.
 */
static void testDutyCycleIsClipped()
{
    TEST_ASSERT_EQUAL_INT16(12000, AudiodProtocol::amplitude(1023U));
}

/**
 * After the fade in a 1 kHz tone at 48 kHz is a sine of the full amplitude
 * with a period of 48 samples, which started at phase 0.
 */
static void testSineWaveShape()
{
    SineWave wave(TEST_SAMPLE_RATE);
    int16_t  samples[FADE_SAMPLES + 96U];

    wave.setTone(1000U, 125U);
    TEST_ASSERT_FALSE(wave.isSilent());
    wave.fill(samples, FADE_SAMPLES + 96U);

    assertSine(&samples[FADE_SAMPLES], 96U, 1000U, FADE_SAMPLES);
}

/**
 * A tone starts at 0 and its amplitude rises linearly within 4 ms.
 */
static void testToneFadesIn()
{
    SineWave wave(TEST_SAMPLE_RATE);
    int16_t  samples[FADE_SAMPLES];
    size_t   idx = 0U;

    wave.setTone(1000U, 125U);
    wave.fill(samples, FADE_SAMPLES);

    TEST_ASSERT_EQUAL_INT16(0, samples[0U]);

    for (idx = 0U; idx < FADE_SAMPLES; ++idx)
    {
        const int32_t limit = ((12000 * static_cast<int32_t>(idx)) / static_cast<int32_t>(FADE_SAMPLES)) + 1;

        TEST_ASSERT_TRUE_MESSAGE(limit >= abs(samples[idx]), "Fade in exceeded");
    }

    /* A quarter period after the start the envelope is at 12 / 192. */
    TEST_ASSERT_INT16_WITHIN(10, 750, samples[12U]);
}

/**
 * A stop lets the tone fade out within 4 ms, afterwards it is silent.
 */
static void testStopFadesOut()
{
    SineWave wave(TEST_SAMPLE_RATE);
    int16_t  samples[FADE_SAMPLES + 64U];
    int16_t  zeros[64U];
    size_t   idx = 0U;

    memset(zeros, 0, sizeof(zeros));

    fillSteadyTone(wave, 1000U);

    wave.setTone(0U, 0U);
    TEST_ASSERT_FALSE(wave.isSilent());
    wave.fill(samples, FADE_SAMPLES + 64U);

    for (idx = 0U; idx < FADE_SAMPLES; ++idx)
    {
        const int32_t limit = ((12000 * static_cast<int32_t>(FADE_SAMPLES - 1U - idx)) / static_cast<int32_t>(FADE_SAMPLES)) + 1;

        TEST_ASSERT_TRUE_MESSAGE(limit >= abs(samples[idx]), "Fade out exceeded");
    }

    TEST_ASSERT_EQUAL_INT16_ARRAY(zeros, &samples[FADE_SAMPLES], 64U);
    TEST_ASSERT_TRUE(wave.isSilent());
}

/**
 * Setting the playing tone again keeps it sounding without a fade.
 */
static void testSameToneKeepsSounding()
{
    SineWave wave(TEST_SAMPLE_RATE);
    int16_t  samples[48U];
    int16_t  peak = 0;
    size_t   idx  = 0U;

    fillSteadyTone(wave, 1000U);

    wave.setTone(1000U, 125U);
    wave.fill(samples, 48U);

    for (idx = 0U; idx < 48U; ++idx)
    {
        if (peak < samples[idx])
        {
            peak = samples[idx];
        }
    }

    TEST_ASSERT_INT16_WITHIN(SINE_TOLERANCE, 12000, peak);
}

/**
 * A stop followed by the same tone before the next fill, as the RTTTL player
 * sends it for repeated notes, fades the tone out and starts it again.
 */
static void testRepeatedToneIsRetriggered()
{
    SineWave wave(TEST_SAMPLE_RATE);
    int16_t  samples[(2U * FADE_SAMPLES) + 96U];

    fillSteadyTone(wave, 1000U);

    wave.setTone(0U, 0U);
    wave.setTone(1000U, 125U);
    wave.fill(samples, (2U * FADE_SAMPLES) + 96U);

    /* Faded out ... */
    TEST_ASSERT_EQUAL_INT16(0, samples[FADE_SAMPLES - 1U]);
    TEST_ASSERT_EQUAL_INT16(0, samples[FADE_SAMPLES]);

    /* ... and started again at phase 0 with a fade in. */
    TEST_ASSERT_INT16_WITHIN(10, 750, samples[FADE_SAMPLES + 12U]);
    assertSine(&samples[(2U * FADE_SAMPLES)], 96U, 1000U, FADE_SAMPLES);
}

/**
 * A new frequency starts at phase 0 after the old one faded out.
 */
static void testNewFrequencyStartsAfterFadeOut()
{
    SineWave wave(TEST_SAMPLE_RATE);
    int16_t  samples[(2U * FADE_SAMPLES) + 96U];

    fillSteadyTone(wave, 1000U);

    wave.setTone(2000U, 125U);
    wave.fill(samples, (2U * FADE_SAMPLES) + 96U);

    TEST_ASSERT_EQUAL_INT16(0, samples[FADE_SAMPLES - 1U]);
    TEST_ASSERT_EQUAL_INT16(0, samples[FADE_SAMPLES]);
    assertSine(&samples[(2U * FADE_SAMPLES)], 96U, 2000U, FADE_SAMPLES);
}

/**
 * A duty cycle of 0 is silence.
 */
static void testDutyCycleZeroIsSilent()
{
    SineWave wave(TEST_SAMPLE_RATE);
    int16_t  samples[16U];
    int16_t  zeros[16U];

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
    SineWave wave(TEST_SAMPLE_RATE);
    int16_t  samples[16U];
    int16_t  zeros[16U];

    memset(samples, 0x55, sizeof(samples));
    memset(zeros, 0, sizeof(zeros));

    wave.setTone(30000U, 125U);
    TEST_ASSERT_TRUE(wave.isSilent());
    wave.fill(samples, 16U);
    TEST_ASSERT_EQUAL_INT16_ARRAY(zeros, samples, 16U);
}

/**
 * Start a tone at full volume and play it until it faded in completely.
 *
 * @param[in] wave      Generator
 * @param[in] frequency Frequency in Hz
 */
static void fillSteadyTone(SineWave& wave, uint32_t frequency)
{
    int16_t samples[FADE_SAMPLES + 48U];

    wave.setTone(frequency, 125U);
    wave.fill(samples, FADE_SAMPLES + 48U);
}

/**
 * Assert that samples follow a full scale sine, which started at phase 0.
 *
 * @param[in] samples   Samples to check
 * @param[in] count     Number of samples
 * @param[in] frequency Frequency of the sine in Hz
 * @param[in] startIdx  Number of samples since the sine started at phase 0
 */
static void assertSine(const int16_t* samples, size_t count, uint32_t frequency, size_t startIdx)
{
    const double PI  = 3.14159265358979323846;
    size_t       idx = 0U;

    for (idx = 0U; idx < count; ++idx)
    {
        const double  angle    = (2.0 * PI * static_cast<double>(frequency) * static_cast<double>(startIdx + idx)) / static_cast<double>(TEST_SAMPLE_RATE);
        const int16_t expected = static_cast<int16_t>(lround(12000.0 * sin(angle)));

        TEST_ASSERT_INT16_WITHIN_MESSAGE(SINE_TOLERANCE, expected, samples[idx], "Sample is no sine");
    }
}
