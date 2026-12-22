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
 * @brief  Test the TC002 thread-safe button driver.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <atomic>
#include <thread>
#include <ThreadSafeButtonDrv.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/**
 * Button observer, which counts the notifications. It may be called from
 * several threads at once.
 */
class CountingObserver : public IButtonObserver
{
public:

    std::atomic<uint32_t>    notifyCnt;   /**< Number of notifications. */
    std::atomic<ButtonId>    lastId;      /**< Button id of the last notification. */
    std::atomic<ButtonState> lastState;   /**< Button state of the last notification. */
    std::atomic<uint32_t>    releasedCnt; /**< Number of notifications with the released state. */

    CountingObserver() :
        IButtonObserver(),
        notifyCnt(0U),
        lastId(BUTTON_ID_CNT),
        lastState(BUTTON_STATE_UNKNOWN),
        releasedCnt(0U)
    {
    }

    void notify(ButtonId buttonId, ButtonState state) final
    {
        ++notifyCnt;
        lastId    = buttonId;
        lastState = state;

        if (BUTTON_STATE_RELEASED == state)
        {
            ++releasedCnt;
        }
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testInitialReleasedAndRegisterNotifies();
static void testUpdateNotifiesOnlyOnChange();
static void testUnregisterStopsNotifications();
static void testInvalidButtonId();
static void testConcurrentUpdateAndRegister();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Number of iterations of the concurrency test. */
static const uint32_t CONCURRENT_LOOPS = 1000U;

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
 * Main entry point.
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Test result
 */
int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(testInitialReleasedAndRegisterNotifies);
    RUN_TEST(testUpdateNotifiesOnlyOnChange);
    RUN_TEST(testUnregisterStopsNotifications);
    RUN_TEST(testInvalidButtonId);
    RUN_TEST(testConcurrentUpdateAndRegister);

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

/** All buttons are released initially and a registration notifies every button state. */
static void testInitialReleasedAndRegisterNotifies()
{
    ThreadSafeButtonDrv drv;
    CountingObserver    observer;
    uint8_t             buttonIdx = 0U;

    while (BUTTON_ID_CNT > buttonIdx)
    {
        TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, drv.getState(static_cast<ButtonId>(buttonIdx)));
        ++buttonIdx;
    }

    drv.registerObserver(observer);

    TEST_ASSERT_EQUAL_UINT32(BUTTON_ID_CNT, observer.notifyCnt.load());
    TEST_ASSERT_EQUAL_UINT32(BUTTON_ID_CNT, observer.releasedCnt.load());
}

/** Only a state change notifies the observer. */
static void testUpdateNotifiesOnlyOnChange()
{
    ThreadSafeButtonDrv drv;
    CountingObserver    observer;

    drv.registerObserver(observer);
    observer.notifyCnt = 0U;

    drv.updateButton(BUTTON_ID_LEFT, BUTTON_STATE_PRESSED);
    drv.updateButton(BUTTON_ID_LEFT, BUTTON_STATE_PRESSED);

    TEST_ASSERT_EQUAL_UINT32(1U, observer.notifyCnt.load());
    TEST_ASSERT_EQUAL(BUTTON_ID_LEFT, observer.lastId.load());
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, observer.lastState.load());
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, drv.getState(BUTTON_ID_LEFT));
}

/** After unregistering, the observer is no longer notified. */
static void testUnregisterStopsNotifications()
{
    ThreadSafeButtonDrv drv;
    CountingObserver    observer;

    drv.registerObserver(observer);
    drv.unregisterObserver();
    observer.notifyCnt = 0U;

    drv.updateButton(BUTTON_ID_OK, BUTTON_STATE_PRESSED);

    TEST_ASSERT_EQUAL_UINT32(0U, observer.notifyCnt.load());
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, drv.getState(BUTTON_ID_OK));
}

/** An invalid button id is ignored. */
static void testInvalidButtonId()
{
    ThreadSafeButtonDrv drv;
    CountingObserver    observer;

    drv.registerObserver(observer);
    observer.notifyCnt = 0U;

    drv.updateButton(BUTTON_ID_CNT, BUTTON_STATE_PRESSED);

    TEST_ASSERT_EQUAL_UINT32(0U, observer.notifyCnt.load());
    TEST_ASSERT_EQUAL(BUTTON_STATE_UNKNOWN, drv.getState(BUTTON_ID_CNT));
}

/** Updates and (un)registrations from two threads at once don't break the driver. */
static void testConcurrentUpdateAndRegister()
{
    ThreadSafeButtonDrv drv;
    CountingObserver    observer;
    ButtonState         finalState = BUTTON_STATE_RELEASED;
    std::thread         updater;
    std::thread         registrar;

    /* The updater toggles the button, the last update is pressed. */
    updater = std::thread(
        [&drv]() {
            uint32_t idx = 0U;

            for (idx = 0U; idx < CONCURRENT_LOOPS; ++idx)
            {
                drv.updateButton(BUTTON_ID_RIGHT, (0U == (idx % 2U)) ? BUTTON_STATE_RELEASED : BUTTON_STATE_PRESSED);
            }
        });

    registrar = std::thread(
        [&drv, &observer]() {
            uint32_t idx = 0U;

            for (idx = 0U; idx < CONCURRENT_LOOPS; ++idx)
            {
                drv.registerObserver(observer);
                drv.unregisterObserver();
            }
        });

    updater.join();
    registrar.join();

    /* The last update of the updater (odd index) is pressed. */
    finalState = (0U == ((CONCURRENT_LOOPS - 1U) % 2U)) ? BUTTON_STATE_RELEASED : BUTTON_STATE_PRESSED;
    TEST_ASSERT_EQUAL(finalState, drv.getState(BUTTON_ID_RIGHT));

    /* Every registration notifies every button at least. */
    TEST_ASSERT_TRUE((CONCURRENT_LOOPS * BUTTON_ID_CNT) <= observer.notifyCnt.load());

    /* A final registration reports the final state, the right button is notified last. */
    drv.registerObserver(observer);
    TEST_ASSERT_EQUAL(BUTTON_ID_RIGHT, observer.lastId.load());
    TEST_ASSERT_EQUAL(finalState, observer.lastState.load());
}
