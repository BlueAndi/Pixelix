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
 * @file   View.cpp
 * @brief  BatteryPlugin view
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "View.h"

using namespace _BatteryPlugin;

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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void View::update(YAGfx& gfx)
{
    handleBlink();
    handleCharge();

    if (true == m_isDirty)
    {
        draw();
        m_isDirty = false;
    }

    CanvasTextViewBase::update(gfx);
}

void View::setStateOfCharge(uint8_t soc)
{
    uint8_t limitedSoc = (SOC_MAX < soc) ? SOC_MAX : soc;

    if ((false == m_isAvailable) || (limitedSoc != m_stateOfCharge))
    {
        m_isAvailable   = true;
        m_stateOfCharge = limitedSoc;
        m_isDirty       = true;
    }
}

void View::setStateOfChargeUnknown()
{
    if (true == m_isAvailable)
    {
        m_isAvailable = false;
        m_isDirty     = true;
    }
}

void View::setExternalPower(bool isExternalPower)
{
    if (isExternalPower != m_isExternalPower)
    {
        m_isExternalPower = isExternalPower;
        m_chargeStep      = 0U;
        m_isDirty         = true;
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void View::handleBlink()
{
    bool isCritical = (true == m_isAvailable) && (false == m_isExternalPower) && (SOC_CRITICAL >= m_stateOfCharge);

    if (false == isCritical)
    {
        /* Not critical, the border is shown permanent. */
        m_blinkTimer.stop();

        if (false == m_isBlinkOn)
        {
            m_isBlinkOn = true;
            m_isDirty   = true;
        }
    }
    else if (false == m_blinkTimer.isTimerRunning())
    {
        m_blinkTimer.start(BLINK_PERIOD);
    }
    else if (true == m_blinkTimer.isTimeout())
    {
        m_isBlinkOn = !m_isBlinkOn;
        m_isDirty   = true;
        m_blinkTimer.restart();
    }
    else
    {
        /* Wait for next blink phase. */
    }
}

void View::handleCharge()
{
    if (false == isChargeAnimated())
    {
        m_chargeTimer.stop();

        if (0U != m_chargeStep)
        {
            m_chargeStep = 0U;
            m_isDirty    = true;
        }
    }
    else if (false == m_chargeTimer.isTimerRunning())
    {
        m_chargeTimer.start(CHARGE_PERIOD);
    }
    else if (true == m_chargeTimer.isTimeout())
    {
        /* Grow the bar up to full, then start again at the state of charge. */
        if ((getBarLength() + m_chargeStep) >= BAR_LENGTH)
        {
            m_chargeStep = 0U;
        }
        else
        {
            ++m_chargeStep;
        }

        m_isDirty = true;
        m_chargeTimer.restart();
    }
    else
    {
        /* Wait for next animation step. */
    }
}

bool View::isChargeAnimated() const
{
    return (true == m_isAvailable) && (true == m_isExternalPower) && (BAR_LENGTH > getBarLength());
}

uint16_t View::getBarLength() const
{
    uint16_t length = static_cast<uint16_t>((static_cast<uint32_t>(BAR_LENGTH) * m_stateOfCharge + (SOC_MAX / 2U)) / SOC_MAX);

    /* A nearly empty battery shall not look like an empty one. */
    if ((0U == length) && (0U < m_stateOfCharge))
    {
        length = 1U;
    }

    return length;
}

void View::draw()
{
    const size_t TEXT_SIZE = 24U;
    char         text[TEXT_SIZE];

    m_canvasWidget.fillScreen(ColorDef::BLACK);

    if (false == m_isAvailable)
    {
        drawBorder(ColorDef::GRAY);
        (void)snprintf(text, sizeof(text), "{#%06X}{hc}--%%", static_cast<unsigned int>(ColorDef::GRAY));
    }
    else
    {
        Color socColor    = getSocColor(m_stateOfCharge);
        Color borderColor = ColorDef::WHITE;

        if ((false == m_isExternalPower) && (SOC_CRITICAL >= m_stateOfCharge))
        {
            borderColor = (true == m_isBlinkOn) ? ColorDef::RED : ColorDef::ULTRADARKGRAY;
        }

        drawBorder(borderColor);
        drawBar(socColor, getBarLength() + m_chargeStep);
        (void)snprintf(text, sizeof(text), "{#%06X}{hc}%u%%", static_cast<unsigned int>(static_cast<uint32_t>(socColor) & 0x00FFFFFFU), static_cast<unsigned int>(m_stateOfCharge));
    }

    setFormatText(text);
}

void View::drawBorder(const Color& color)
{
    uint16_t index = 0U;

    for (index = 0U; index < BORDER; ++index)
    {
        m_canvasWidget.drawRectangle(
            BODY_X + static_cast<int16_t>(index),
            BODY_Y + static_cast<int16_t>(index),
            BODY_WIDTH - 2U * index,
            BODY_HEIGHT - 2U * index,
            color);
    }

    m_canvasWidget.fillRect(POLE_X, POLE_Y, POLE_WIDTH, POLE_HEIGHT, color);
}

void View::drawBar(const Color& color, uint16_t length)
{
    const uint16_t LIMITED_LENGTH = (BAR_LENGTH < length) ? BAR_LENGTH : length;

    if (0U == LIMITED_LENGTH)
    {
        /* Nothing to draw. */
    }
    else if (true == IS_VERTICAL)
    {
        /* Fill from bottom to top (pole). */
        m_canvasWidget.fillRect(BAR_X, BAR_Y + static_cast<int16_t>(BAR_HEIGHT - LIMITED_LENGTH), BAR_WIDTH, LIMITED_LENGTH, color);
    }
    else
    {
        /* Fill from left to right (pole). */
        m_canvasWidget.fillRect(BAR_X, BAR_Y, LIMITED_LENGTH, BAR_HEIGHT, color);
    }
}

Color View::getSocColor(uint8_t soc)
{
    const uint8_t SOC_HALF = SOC_MAX / 2U;
    uint8_t       red      = UINT8_MAX;
    uint8_t       green    = UINT8_MAX;

    if (SOC_HALF >= soc)
    {
        /* Red to yellow */
        green = static_cast<uint8_t>((static_cast<uint32_t>(UINT8_MAX) * soc) / SOC_HALF);
    }
    else
    {
        /* Yellow to green */
        red = static_cast<uint8_t>((static_cast<uint32_t>(UINT8_MAX) * (SOC_MAX - soc)) / SOC_HALF);
    }

    return Color(red, green, 0U);
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
