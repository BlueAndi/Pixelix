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
 * @file   View.h
 * @brief  BatteryPlugin view
 * @author Andreas Merkle <web@blue-andi.de>
 * @addtogroup PLUGIN
 *
 * @{
 */

#ifndef BATTERY_PLUGIN_VIEW_H
#define BATTERY_PLUGIN_VIEW_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <CanvasTextViewBase.hpp>
#include <SimpleTimer.hpp>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/** Internal plugin functionality. */
namespace _BatteryPlugin
{

/**
 * BatteryPlugin view.
 *
 * It shows a battery symbol in the canvas and the state of charge in percent
 * as text. The battery symbol is drawn horizontal with the pole on the right
 * side, except the canvas is higher than wide. Then it is drawn vertical with
 * the pole on the top.
 *
 * If the device is externally powered, the bar grows step by step from the
 * state of charge to full, to show that the battery is charging. A critical
 * state of charge then doesn't blink.
 */
class View : public CanvasTextViewBase
{
public:

    /**
     * Construct the view.
     */
    View() :
        CanvasTextViewBase(),
        m_isAvailable(false),
        m_stateOfCharge(0U),
        m_isBlinkOn(true),
        m_isDirty(true),
        m_blinkTimer(),
        m_isExternalPower(false),
        m_chargeStep(0U),
        m_chargeTimer()
    {
    }

    /**
     * Destroy the view.
     */
    ~View()
    {
    }

    /**
     * Initialize view, which will prepare the widgets and the default values.
     *
     * @param[in] width     Display width in pixel.
     * @param[in] height    Display height in pixel.
     */
    void init(uint16_t width, uint16_t height) final
    {
        CanvasTextViewBase::init(width, height);
        m_isDirty = true;
    }

    /**
     * Update the underlying canvas.
     *
     * @param[in] gfx   Graphic functionality to draw on the underlying canvas.
     */
    void update(YAGfx& gfx) final;

    /**
     * Set the state-of-charge in percent.
     * Values greater than 100 % are limited to 100 %.
     *
     * @param[in] soc   State-of-charge in percent [0; 100]
     */
    void setStateOfCharge(uint8_t soc);

    /**
     * Set the state-of-charge unknown, e.g. because no battery sensor is
     * available.
     */
    void setStateOfChargeUnknown();

    /**
     * Set whether the device is externally powered. If so, the charging is
     * animated.
     *
     * @param[in] isExternalPower   Is the device externally powered?
     */
    void setExternalPower(bool isExternalPower);

private:

    /**
     * Is the battery symbol drawn vertical?
     */
    static const bool IS_VERTICAL        = CANVAS_HEIGHT > CANVAS_WIDTH;

    /**
     * Canvas size in pixel along the battery axis (body to pole).
     */
    static const uint16_t CANVAS_LENGTH  = (true == IS_VERTICAL) ? CANVAS_HEIGHT : CANVAS_WIDTH;

    /**
     * Canvas size in pixel across the battery axis.
     */
    static const uint16_t CANVAS_CROSS   = (true == IS_VERTICAL) ? CANVAS_WIDTH : CANVAS_HEIGHT;

    /**
     * Free space in pixel along the battery axis.
     * It shall be about 8 % of the canvas, at least 1 pixel.
     */
    static const uint16_t MARGIN_LENGTH  = (12U > CANVAS_LENGTH) ? 1U : (CANVAS_LENGTH / 12U);

    /**
     * Battery pole length in pixel.
     * It shall be about 8 % of the canvas, at least 1 pixel.
     */
    static const uint16_t POLE_LENGTH    = (12U > CANVAS_LENGTH) ? 1U : (CANVAS_LENGTH / 12U);

    /**
     * Battery body length in pixel.
     */
    static const uint16_t BODY_LENGTH    = CANVAS_LENGTH - MARGIN_LENGTH - POLE_LENGTH;

    /**
     * Battery body size across the axis in pixel.
     * It is limited to 60 % of the body length to keep the battery shape.
     */
    static const uint16_t BODY_CROSS_MAX = (BODY_LENGTH * 6U) / 10U;

    /**
     * Battery body size across the axis in pixel.
     */
    static const uint16_t BODY_CROSS     = ((CANVAS_CROSS - 2U) < BODY_CROSS_MAX) ? (CANVAS_CROSS - 2U) : BODY_CROSS_MAX;

    /**
     * Battery pole size across the axis in pixel, a third of the body.
     */
    static const uint16_t POLE_CROSS_RAW = (BODY_CROSS + 1U) / 3U;

    /**
     * Battery pole size across the axis in pixel.
     * It has the same parity as the body to be centered exactly.
     */
    static const uint16_t POLE_CROSS     = ((POLE_CROSS_RAW % 2U) == (BODY_CROSS % 2U)) ? POLE_CROSS_RAW : (POLE_CROSS_RAW + 1U);

    /**
     * Battery border thickness in pixel.
     */
    static const uint16_t BORDER         = (16U > BODY_CROSS) ? 1U : 2U;

    /**
     * Gap in pixel between border and state of charge bar.
     */
    static const uint16_t BAR_GAP        = (1U == BORDER) ? 0U : 1U;

    /**
     * Battery body x-coordinate in pixel.
     */
    static const int16_t BODY_X          = (true == IS_VERTICAL) ? ((CANVAS_WIDTH - BODY_CROSS) / 2U) : (MARGIN_LENGTH / 2U);

    /**
     * Battery body y-coordinate in pixel.
     */
    static const int16_t BODY_Y          = (true == IS_VERTICAL) ? ((MARGIN_LENGTH / 2U) + POLE_LENGTH) : ((CANVAS_HEIGHT - BODY_CROSS) / 2U);

    /**
     * Battery body width in pixel.
     */
    static const uint16_t BODY_WIDTH     = (true == IS_VERTICAL) ? BODY_CROSS : BODY_LENGTH;

    /**
     * Battery body height in pixel.
     */
    static const uint16_t BODY_HEIGHT    = (true == IS_VERTICAL) ? BODY_LENGTH : BODY_CROSS;

    /**
     * Battery pole x-coordinate in pixel.
     */
    static const int16_t POLE_X          = (true == IS_VERTICAL) ? ((CANVAS_WIDTH - POLE_CROSS) / 2U) : (BODY_X + BODY_LENGTH);

    /**
     * Battery pole y-coordinate in pixel.
     */
    static const int16_t POLE_Y          = (true == IS_VERTICAL) ? (MARGIN_LENGTH / 2U) : ((CANVAS_HEIGHT - POLE_CROSS) / 2U);

    /**
     * Battery pole width in pixel.
     */
    static const uint16_t POLE_WIDTH     = (true == IS_VERTICAL) ? POLE_CROSS : POLE_LENGTH;

    /**
     * Battery pole height in pixel.
     */
    static const uint16_t POLE_HEIGHT    = (true == IS_VERTICAL) ? POLE_LENGTH : POLE_CROSS;

    /**
     * State of charge bar inset from the body in pixel.
     */
    static const uint16_t BAR_INSET      = BORDER + BAR_GAP;

    /**
     * State of charge bar x-coordinate in pixel.
     */
    static const int16_t BAR_X           = BODY_X + BAR_INSET;

    /**
     * State of charge bar y-coordinate in pixel.
     */
    static const int16_t BAR_Y           = BODY_Y + BAR_INSET;

    /**
     * State of charge bar width in pixel.
     */
    static const uint16_t BAR_WIDTH      = BODY_WIDTH - 2U * BAR_INSET;

    /**
     * State of charge bar height in pixel.
     */
    static const uint16_t BAR_HEIGHT     = BODY_HEIGHT - 2U * BAR_INSET;

    /**
     * State of charge bar length along the battery axis in pixel, at 100 %.
     */
    static const uint16_t BAR_LENGTH     = (true == IS_VERTICAL) ? BAR_HEIGHT : BAR_WIDTH;

    /**
     * Max. state of charge in %.
     */
    static const uint8_t SOC_MAX         = 100U;

    /**
     * Up to this state of charge in % the battery is critical and its border blinks.
     */
    static const uint8_t SOC_CRITICAL    = 10U;

    /**
     * Blink period half in ms (on or off phase).
     */
    static const uint32_t BLINK_PERIOD   = 500U;

    /**
     * Charging animation period in ms per step. A step grows the bar by one pixel.
     */
    static const uint32_t CHARGE_PERIOD  = 150U;

    bool                  m_isAvailable;     /**< Is the state of charge available? */
    uint8_t               m_stateOfCharge;   /**< Battery state of charge in %. */
    bool                  m_isBlinkOn;       /**< Blink phase: true for on, false for off. */
    bool                  m_isDirty;         /**< Shall the canvas and text be drawn again? */
    SimpleTimer           m_blinkTimer;      /**< Timer used for blinking in critical state. */
    bool                  m_isExternalPower; /**< Is the device externally powered? */
    uint16_t              m_chargeStep;      /**< Charging animation: additional bar length in pixel. */
    SimpleTimer           m_chargeTimer;     /**< Timer used for the charging animation. */

    View(const View& other);
    View& operator=(const View& other);

    /**
     * Handle the blink phase in critical state.
     */
    void handleBlink();

    /**
     * Handle the charging animation step, if externally powered.
     */
    void handleCharge();

    /**
     * Is the charging animated? That's the case if the device is externally
     * powered and the battery is not full.
     *
     * @return If animated, it will return true otherwise false.
     */
    bool isChargeAnimated() const;

    /**
     * Get the length of the state of charge bar along the battery axis.
     * A nearly empty battery has at least 1 pixel.
     *
     * @return Bar length in pixel [0; BAR_LENGTH]
     */
    uint16_t getBarLength() const;

    /**
     * Draw the battery symbol into the canvas and set the text.
     */
    void draw();

    /**
     * Draw the battery body border and the pole.
     *
     * @param[in] color Border and pole color
     */
    void drawBorder(const Color& color);

    /**
     * Draw the state of charge bar.
     *
     * @param[in] color     Bar color
     * @param[in] length    Bar length along the battery axis in pixel [0; BAR_LENGTH]
     */
    void drawBar(const Color& color, uint16_t length);

    /**
     * Get the color of the state of charge. It changes from red (0 %) over
     * yellow (50 %) to green (100 %).
     *
     * @param[in] soc   State of charge in percent [0; 100]
     *
     * @return Color
     */
    static Color getSocColor(uint8_t soc);
};

} // namespace _BatteryPlugin

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* BATTERY_PLUGIN_VIEW_H */

/** @} */
