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
 * @file   ThreadSafeButtonDrv.h
 * @brief  Thread-safe button driver of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef THREAD_SAFE_BUTTON_DRV_H
#define THREAD_SAFE_BUTTON_DRV_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <mutex>
#include <IButtonDrv.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Button driver, which gets the button states pushed via updateButton().
 * It behaves like the button driver of the native environment, but it may be
 * used from several threads: the input poll thread updates the states, while
 * the application registers its observer and reads the states.
 *
 * The observer is called outside the lock. Therefore an observer may still be
 * notified once by an update, which runs concurrently to unregisterObserver().
 */
class ThreadSafeButtonDrv : public IButtonDrv
{
public:

    /**
     * Constructs the button driver. All buttons are released.
     */
    ThreadSafeButtonDrv();

    /**
     * Destroys the button driver.
     */
    virtual ~ThreadSafeButtonDrv()
    {
    }

    /**
     * Initialize the button driver.
     *
     * @param[in] buttonOkIn    Pin of the "ok" button.
     * @param[in] buttonLeftIn  Pin of the "left" button.
     * @param[in] buttonRightIn Pin of the "right" button.
     *
     * @return Always true, the button states are pushed via updateButton().
     */
    bool init(const DInPin& buttonOkIn, const DInPin& buttonLeftIn, const DInPin& buttonRightIn) final;

    /**
     * Get the state of the given button.
     *
     * @param[in] buttonId  Id of the button.
     *
     * @return Button state, which is set via updateButton(). Released after construction.
     */
    ButtonState getState(ButtonId buttonId) final;

    /**
     * Register an observer, which is notified about button state changes.
     * The observer is notified once about the current state of every button
     * right after registration.
     *
     * @param[in] observer  The observer.
     */
    void registerObserver(IButtonObserver& observer) final;

    /**
     * Unregister the observer.
     */
    void unregisterObserver() final;

    /**
     * Enable the wake up sources, used to wake up from deep sleep.
     *
     * @return Always false, there is no deep sleep.
     */
    bool enableWakeUpSources() final;

    /**
     * Update the state of the given button. The observer is notified, if the
     * state changed.
     *
     * @param[in] buttonId  Id of the button.
     * @param[in] state     New button state.
     */
    void updateButton(ButtonId buttonId, ButtonState state);

private:

    std::mutex       m_mutex;                /**< Guards all members. */
    IButtonObserver* m_observer;             /**< Observer, which is notified about button state changes. */
    ButtonState      m_state[BUTTON_ID_CNT]; /**< Current button states. */

    ThreadSafeButtonDrv(const ThreadSafeButtonDrv& drv);
    ThreadSafeButtonDrv& operator=(const ThreadSafeButtonDrv& drv);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* THREAD_SAFE_BUTTON_DRV_H */

/** @} */
