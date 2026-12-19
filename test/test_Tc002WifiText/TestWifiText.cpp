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
 * @brief  Test the wpa_supplicant control protocol and the network config text generators.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <WpaCtrlProtocol.h>
#include <NetConfigText.h>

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
 * Local Functions
 *****************************************************************************/

/**
 * Hex encoding covers quotes, backslash, space, hash and UTF-8 bytes.
 */
static void testHexEncode()
{
    TEST_ASSERT_EQUAL_STRING("612262205c6323c3a4", WpaCtrlProtocol::hexEncode("a\"b \\c#\xC3\xA4").c_str());
    TEST_ASSERT_EQUAL_STRING("", WpaCtrlProtocol::hexEncode("").c_str());
    TEST_ASSERT_EQUAL_STRING("01ff", WpaCtrlProtocol::hexEncode("\x01\xFF").c_str());
}

/**
 * The SSID is sent as unquoted hex.
 */
static void testSetSsidIsHex()
{
    TEST_ASSERT_EQUAL_STRING("SET_NETWORK 0 ssid 4d79204e6574", WpaCtrlProtocol::buildSetSsid(0, "My Net").c_str());
    TEST_ASSERT_EQUAL_STRING("SET_NETWORK 12 ssid 616263", WpaCtrlProtocol::buildSetSsid(12, "abc").c_str());
}

/**
 * The passphrase is sent quoted.
 */
static void testSetPskQuoted()
{
    TEST_ASSERT_EQUAL_STRING("SET_NETWORK 0 psk \"pa ss#word\"", WpaCtrlProtocol::buildSetPsk(0, "pa ss#word").c_str());
}

/**
 * Open network command.
 */
static void testSetKeyMgmtNone()
{
    TEST_ASSERT_EQUAL_STRING("SET_NETWORK 3 key_mgmt NONE", WpaCtrlProtocol::buildSetKeyMgmtNone(3).c_str());
}

/**
 * Passphrase length and character validation.
 */
static void testPassphraseValidation()
{
    String sixtyThree;
    String sixtyFour;

    for (uint8_t idx = 0U; idx < 63U; ++idx)
    {
        sixtyThree += "x";
    }
    sixtyFour = sixtyThree + "x";

    TEST_ASSERT_FALSE(WpaCtrlProtocol::isValidPassphrase("1234567"));
    TEST_ASSERT_TRUE(WpaCtrlProtocol::isValidPassphrase("12345678"));
    TEST_ASSERT_TRUE(WpaCtrlProtocol::isValidPassphrase(sixtyThree));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::isValidPassphrase(sixtyFour));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::isValidPassphrase(""));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::isValidPassphrase("1234567\n8"));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::isValidPassphrase("12345678\x7F"));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::isValidPassphrase("1234567\xC3\xA4"));
    TEST_ASSERT_TRUE(WpaCtrlProtocol::isValidPassphrase("pa ss~word!"));
}

/**
 * Network id reply parsing.
 */
static void testParseNetworkId()
{
    int32_t networkId = -1;

    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseNetworkId("0\n", networkId));
    TEST_ASSERT_EQUAL_INT32(0, networkId);
    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseNetworkId("17\n", networkId));
    TEST_ASSERT_EQUAL_INT32(17, networkId);
    TEST_ASSERT_FALSE(WpaCtrlProtocol::parseNetworkId("FAIL\n", networkId));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::parseNetworkId("", networkId));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::parseNetworkId("1x\n", networkId));
}

/**
 * Status reply parsing.
 */
static void testParseStatusCompleted()
{
    bool   isCompleted = false;
    String ssid;

    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseStatus("wpa_state=COMPLETED\nssid=Home\n", isCompleted, ssid));
    TEST_ASSERT_TRUE(isCompleted);
    TEST_ASSERT_EQUAL_STRING("Home", ssid.c_str());

    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseStatus("bssid=aa:bb\nssid=Home\nwpa_state=SCANNING\n", isCompleted, ssid));
    TEST_ASSERT_FALSE(isCompleted);

    TEST_ASSERT_FALSE(WpaCtrlProtocol::parseStatus("FAIL\n", isCompleted, ssid));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::parseStatus("", isCompleted, ssid));
}

/**
 * wpa_supplicant printf-escaped SSIDs are decoded.
 */
static void testParseStatusDecodesSsid()
{
    bool   isCompleted = false;
    String ssid;

    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseStatus("wpa_state=COMPLETED\nssid=Caf\\xc3\\xa9 \\\"Net\\\"\n", isCompleted, ssid));
    TEST_ASSERT_EQUAL_STRING("Caf\xC3\xA9 \"Net\"", ssid.c_str());

    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseStatus("wpa_state=COMPLETED\nssid=a\\\\b\\xC3\\xA4\\t\\n\\r\\e\n", isCompleted, ssid));
    TEST_ASSERT_EQUAL_STRING("a\\b\xC3\xA4\t\n\r\x1B", ssid.c_str());

    /* Malformed sequences are kept literally. */
    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseStatus("wpa_state=COMPLETED\nssid=ab\\\n", isCompleted, ssid));
    TEST_ASSERT_EQUAL_STRING("ab\\", ssid.c_str());
    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseStatus("wpa_state=COMPLETED\nssid=a\\x4\n", isCompleted, ssid));
    TEST_ASSERT_EQUAL_STRING("a\\x4", ssid.c_str());
    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseStatus("wpa_state=COMPLETED\nssid=a\\xZZb\\q\n", isCompleted, ssid));
    TEST_ASSERT_EQUAL_STRING("a\\xZZb\\q", ssid.c_str());
}

/**
 * A missing wpa_state resets the output.
 */
static void testParseStatusResetsCompleted()
{
    bool   isCompleted = true;
    String ssid("old");

    TEST_ASSERT_FALSE(WpaCtrlProtocol::parseStatus("ssid=Home\n", isCompleted, ssid));
    TEST_ASSERT_FALSE(isCompleted);
}

/**
 * Risky passphrases are passed through unchanged.
 */
static void testRiskyPassphrases()
{
    TEST_ASSERT_EQUAL_STRING("SET_NETWORK 0 psk \"ab\"cdefgh\"", WpaCtrlProtocol::buildSetPsk(0, "ab\"cdefgh").c_str());
    TEST_ASSERT_EQUAL_STRING("SET_NETWORK 0 psk \"ab\\cdefgh\"", WpaCtrlProtocol::buildSetPsk(0, "ab\\cdefgh").c_str());
    TEST_ASSERT_TRUE(WpaCtrlProtocol::isValidPassphrase("ab\\cdefgh"));
    TEST_ASSERT_NOT_NULL(strstr(NetConfigText::hostapdConf("wlan0", "Pixe", " #pass word ", 6U).c_str(), "\nwpa_passphrase= #pass word \n"));
}

/**
 * Empty and too long SSIDs are rejected.
 */
static void testHostapdConfSsidLength()
{
    String ssid32("12345678901234567890123456789012");
    String ssid33 = ssid32 + "x";

    TEST_ASSERT_EQUAL_UINT32(0U, NetConfigText::hostapdConf("wlan0", "", "", 6U).length());
    TEST_ASSERT_EQUAL_UINT32(0U, NetConfigText::hostapdConf("wlan0", ssid33, "", 6U).length());
    TEST_ASSERT_NOT_EQUAL_UINT32(0U, NetConfigText::hostapdConf("wlan0", ssid32, "", 6U).length());
}

/**
 * Signal poll parsing.
 */
static void testParseSignalPoll()
{
    int32_t rssi = 0;

    TEST_ASSERT_TRUE(WpaCtrlProtocol::parseSignalPoll("RSSI=-61\nLINKSPEED=65\n", rssi));
    TEST_ASSERT_EQUAL_INT32(-61, rssi);
    TEST_ASSERT_FALSE(WpaCtrlProtocol::parseSignalPoll("FAIL\n", rssi));
    TEST_ASSERT_FALSE(WpaCtrlProtocol::parseSignalPoll("RSSI=\n", rssi));
}

/**
 * Unsolicited event parsing.
 */
static void testParseEvents()
{
    TEST_ASSERT_EQUAL(WpaCtrlProtocol::EVENT_CONNECTED, WpaCtrlProtocol::parseEvent("<3>CTRL-EVENT-CONNECTED - Connection to aa:bb completed"));
    TEST_ASSERT_EQUAL(WpaCtrlProtocol::EVENT_DISCONNECTED, WpaCtrlProtocol::parseEvent("<3>CTRL-EVENT-DISCONNECTED bssid=aa:bb reason=3"));
    TEST_ASSERT_EQUAL(WpaCtrlProtocol::EVENT_CONNECTED, WpaCtrlProtocol::parseEvent("CTRL-EVENT-CONNECTED - x"));
    TEST_ASSERT_EQUAL(WpaCtrlProtocol::EVENT_NONE, WpaCtrlProtocol::parseEvent("<3>CTRL-EVENT-SCAN-RESULTS"));
    TEST_ASSERT_EQUAL(WpaCtrlProtocol::EVENT_NONE, WpaCtrlProtocol::parseEvent(""));
    TEST_ASSERT_EQUAL(WpaCtrlProtocol::EVENT_NONE, WpaCtrlProtocol::parseEvent("<3>"));
}

/**
 * wpa_supplicant configuration.
 */
static void testWpaSupplicantConf()
{
    String conf = NetConfigText::wpaSupplicantConf("/tmp/pixelix/wpa_ctrl/");

    TEST_ASSERT_EQUAL_STRING("ctrl_interface=/tmp/pixelix/wpa_ctrl/\nupdate_config=0\n", conf.c_str());
}

/**
 * hostapd configuration with WPA2.
 */
static void testHostapdConfWpa2()
{
    String conf = NetConfigText::hostapdConf("wlan0", "Pixe", "secret12", 6U);

    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "interface=wlan0\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "driver=nl80211\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "ssid2=50697865\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "hw_mode=g\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "channel=6\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "wpa=2\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "wpa_key_mgmt=WPA-PSK\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "rsn_pairwise=CCMP\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "wpa_passphrase=secret12\n"));
}

/**
 * hostapd configuration of an open access point.
 */
static void testHostapdConfOpen()
{
    String conf = NetConfigText::hostapdConf("wlan0", "Pixe", "", 11U);

    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "ssid2=50697865\n"));
    TEST_ASSERT_NOT_NULL(strstr(conf.c_str(), "channel=11\n"));
    TEST_ASSERT_NULL(strstr(conf.c_str(), "wpa="));
    TEST_ASSERT_NULL(strstr(conf.c_str(), "wpa_passphrase"));
}

/**
 * Invalid passphrases yield an empty configuration, no line injection possible.
 */
static void testHostapdConfRejectsBadPassphrase()
{
    TEST_ASSERT_EQUAL_UINT32(0U, NetConfigText::hostapdConf("wlan0", "Pixe", "short", 6U).length());
    TEST_ASSERT_EQUAL_UINT32(0U, NetConfigText::hostapdConf("wlan0", "Pixe", "12345678\nwpa=0", 6U).length());
}

/**
 * dnsmasq argument vector.
 */
static void testDnsmasqArgs()
{
    const char* argv[16];
    char        storage[512];
    size_t      count      = NetConfigText::dnsmasqArgs("wlan0", 0xC0A80401U, "/tmp/pixelix/dnsmasq.leases", argv, 16U, storage, sizeof(storage));
    bool        hasAddress = false;
    bool        hasLease   = false;
    bool        hasUser    = false;
    bool        hasPidFile = false;

    TEST_ASSERT_EQUAL_size_t(12U, count);
    TEST_ASSERT_EQUAL_STRING("/bin/dnsmasq", argv[0]);
    TEST_ASSERT_NULL(argv[count]);
    for (size_t idx = 0U; idx < count; ++idx)
    {
        TEST_ASSERT_NOT_NULL(argv[idx]);
        if (0 == strcmp(argv[idx], "--address=/#/192.168.4.1"))
        {
            hasAddress = true;
        }
        if (0 == strcmp(argv[idx], "--dhcp-leasefile=/tmp/pixelix/dnsmasq.leases"))
        {
            hasLease = true;
        }
        /* dnsmasq drops to "nobody" by default, which the device may lack. */
        if (0 == strcmp(argv[idx], "--user=root"))
        {
            hasUser = true;
        }
        /* The default /var/run does not exist on the device (measured). */
        if (0 == strcmp(argv[idx], "--pid-file=/tmp/pixelix/dnsmasq.pid"))
        {
            hasPidFile = true;
        }
    }
    TEST_ASSERT_TRUE(hasAddress);
    TEST_ASSERT_TRUE(hasLease);
    TEST_ASSERT_TRUE(hasUser);
    TEST_ASSERT_TRUE(hasPidFile);
    TEST_ASSERT_EQUAL_STRING("--interface=wlan0", argv[4]);
    TEST_ASSERT_EQUAL_STRING("--dhcp-range=192.168.4.10,192.168.4.100,255.255.255.0,1h", argv[7]);
}

/**
 * The DHCP range and the DNS answer follow the access point address.
 */
static void testDnsmasqArgsFollowApAddress()
{
    const char* argv[16];
    char        storage[512];
    size_t      count      = NetConfigText::dnsmasqArgs("wlan0", 0xC0A90401U, "/l", argv, 16U, storage, sizeof(storage));
    bool        hasAddress = false;

    TEST_ASSERT_EQUAL_size_t(12U, count);
    for (size_t idx = 0U; idx < count; ++idx)
    {
        if (0 == strcmp(argv[idx], "--address=/#/192.169.4.1"))
        {
            hasAddress = true;
        }
    }
    TEST_ASSERT_TRUE(hasAddress);
    TEST_ASSERT_EQUAL_STRING("--dhcp-range=192.169.4.10,192.169.4.100,255.255.255.0,1h", argv[7]);
}

/**
 * Too small buffers yield 0.
 */
static void testDnsmasqArgsTooSmall()
{
    const char* argv[16];
    char        storage[512];

    TEST_ASSERT_EQUAL_size_t(0U, NetConfigText::dnsmasqArgs("wlan0", 0xC0A80401U, "/l", argv, 12U, storage, sizeof(storage)));
    TEST_ASSERT_EQUAL_size_t(0U, NetConfigText::dnsmasqArgs("wlan0", 0xC0A80401U, "/l", argv, 16U, storage, 40U));
}

/******************************************************************************
 * External functions
 *****************************************************************************/

/**
 * Set up a test. This function will be called before every test by unity.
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

/**
 * Main entry point
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Test result
 */
int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(testHexEncode);
    RUN_TEST(testSetSsidIsHex);
    RUN_TEST(testSetPskQuoted);
    RUN_TEST(testSetKeyMgmtNone);
    RUN_TEST(testPassphraseValidation);
    RUN_TEST(testParseNetworkId);
    RUN_TEST(testParseStatusCompleted);
    RUN_TEST(testParseStatusDecodesSsid);
    RUN_TEST(testParseStatusResetsCompleted);
    RUN_TEST(testRiskyPassphrases);
    RUN_TEST(testHostapdConfSsidLength);
    RUN_TEST(testParseSignalPoll);
    RUN_TEST(testParseEvents);
    RUN_TEST(testWpaSupplicantConf);
    RUN_TEST(testHostapdConfWpa2);
    RUN_TEST(testHostapdConfOpen);
    RUN_TEST(testHostapdConfRejectsBadPassphrase);
    RUN_TEST(testDnsmasqArgs);
    RUN_TEST(testDnsmasqArgsFollowApAddress);
    RUN_TEST(testDnsmasqArgsTooSmall);

    return UNITY_END();
}
