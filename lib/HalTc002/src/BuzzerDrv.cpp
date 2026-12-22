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
 * @file   BuzzerDrv.cpp
 * @brief  Buzzer driver for the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "BuzzerDrv.h"

#include <AudiodProtocol.h>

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

BuzzerDrv::BuzzerDrv() :
    IBuzzerDrv(),
    m_client(),
    m_frequency(0U),
    m_dutyCycle(AudiodProtocol::MAX_DUTY_CYCLE)
{
}

BuzzerDrv::~BuzzerDrv()
{
}

void BuzzerDrv::init(const DOutPin& buzzerOut)
{
    (void)buzzerOut;

    m_client.begin();
}

void BuzzerDrv::stop()
{
    m_frequency = 0U;
    m_client.send(0U, 0U);
}

void BuzzerDrv::play(uint32_t freq)
{
    m_frequency = freq;
    m_client.send(m_frequency, m_dutyCycle);
}

void BuzzerDrv::play(uint32_t freq, uint16_t dc)
{
    m_dutyCycle = dc;
    play(freq);
}

void BuzzerDrv::changeDutyCycle(uint16_t dc)
{
    m_dutyCycle = dc;
    m_client.send(m_frequency, m_dutyCycle);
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
