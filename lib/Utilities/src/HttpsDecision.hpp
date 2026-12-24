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
 * @file   HttpsDecision.hpp
 * @brief  Decision whether the web pages are served over HTTPS
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup UTILITIES
 *
 * @{
 */

#ifndef HTTPS_DECISION_HPP
#define HTTPS_DECISION_HPP

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Decides once, whether the web pages and the REST API are served by the HTTPS
 * or by the HTTP web server. Every handler is registered on the server, which
 * serves them. Therefore the decision must be taken before the first handler is
 * registered and must never change afterwards.
 *
 * If the server is used before the decision, the decision is taken implicitly
 * for HTTP, because the already registered handlers are on the HTTP server.
 *
 * The decision is taken during the single threaded startup. Afterwards it is
 * only read, therefore no locking is required.
 */
class HttpsDecision
{
public:

    /**
     * Constructs an open decision.
     */
    HttpsDecision() :
        m_isDecided(false),
        m_isHttps(false),
        m_isImplicit(false)
    {
    }

    /**
     * Destroys the decision.
     */
    ~HttpsDecision()
    {
    }

    /**
     * Decide whether HTTPS is used. Only the first decision counts, further
     * calls keep it.
     *
     * @param[in] isHttpsPossible   Is HTTPS possible, e.g. usable TLS credentials available?
     *
     * @return If HTTPS is used, it will return true otherwise false.
     */
    bool decide(bool isHttpsPossible)
    {
        if (false == m_isDecided)
        {
            m_isHttps   = isHttpsPossible;
            m_isDecided = true;
        }

        return m_isHttps;
    }

    /**
     * Use the decision to select the server, e.g. to register a handler. If it
     * is not decided yet, HTTP is decided implicitly.
     *
     * @return If HTTPS is used, it will return true otherwise false.
     */
    bool use()
    {
        if (false == m_isDecided)
        {
            m_isHttps    = false;
            m_isDecided  = true;
            m_isImplicit = true;
        }

        return m_isHttps;
    }

    /**
     * Is the decision taken?
     *
     * @return If decided, it will return true otherwise false.
     */
    bool isDecided() const
    {
        return m_isDecided;
    }

    /**
     * Was the decision taken implicitly by using it before deciding?
     *
     * @return If implicitly decided, it will return true otherwise false.
     */
    bool isImplicit() const
    {
        return m_isImplicit;
    }

    /**
     * Is HTTPS used? An open decision results in HTTP.
     *
     * @return If HTTPS is used, it will return true otherwise false.
     */
    bool isHttps() const
    {
        return m_isHttps;
    }

private:

    bool m_isDecided;  /**< Is the decision taken? */
    bool m_isHttps;    /**< Is HTTPS used? */
    bool m_isImplicit; /**< Was HTTP decided implicitly by using the decision before? */

    HttpsDecision(const HttpsDecision& other);
    HttpsDecision& operator=(const HttpsDecision& other);
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* HTTPS_DECISION_HPP */

/** @} */
