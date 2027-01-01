/* MIT License
 *
 * Copyright (c) 2019 - 2027 Andreas Merkle <web@blue-andi.de>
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
 * @file   SensorMcuBattery.cpp
 * @brief  Battery sensor of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SensorMcuBattery.h"
#include "Board.h"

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

uint32_t McuBatteryChannelSoC::getValue()
{
    uint8_t stateOfCharge = 0U;

    /* If the pixel MCU did not report yet, it stays 0 %. */
    if (nullptr != m_pixelMcu)
    {
        (void)m_pixelMcu->getStateOfCharge(stateOfCharge);
    }

    return static_cast<uint32_t>(stateOfCharge) + m_offset;
}

bool McuBatteryChannelExternalPower::getValue()
{
    bool isExternalPower = false;

    /* If the pixel MCU did not report yet, it stays false. */
    if (nullptr != m_pixelMcu)
    {
        (void)m_pixelMcu->getExternalPower(isExternalPower);
    }

    return isExternalPower;
}

void SensorMcuBattery::begin()
{
    /* The board is resolved here and not during the static initialization,
     * so it is not constructed before the application starts.
     */
    const PixelMcu* pixelMcu = &Board::getInstance().getPixelMcu();

    m_socChannel.setPixelMcu(pixelMcu);
    m_externalPowerChannel.setPixelMcu(pixelMcu);
    m_isAvailable = true;
}

ISensorChannel* SensorMcuBattery::getChannel(uint8_t index)
{
    ISensorChannel* channel = nullptr;

    if (true == m_isAvailable)
    {
        switch (index)
        {
        case CHANNEL_ID_SOC:
            channel = &m_socChannel;
            break;

        case CHANNEL_ID_EXTERNAL_POWER:
            channel = &m_externalPowerChannel;
            break;

        default:
            break;
        }
    }

    return channel;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
