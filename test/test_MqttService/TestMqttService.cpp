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
 * @file   TestMqttService.cpp
 * @brief  MQTT service tests
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <filesystem>
#include <MqttService.h>
#include <TopicHandlers.h>
#include <FileSystem.h>
#include <ArduinoJson.h>
#include <Util.h>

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
 * Test access to the broker connection internals. It checks the ownership of
 * the TLS certificates and keys.
 */
class MqttBrokerConnectionTest
{
public:

    /**
     * Get the connection's own copy of the root CA certificate.
     *
     * @param[in] connection    The broker connection.
     *
     * @return Root CA certificate copy
     */
    static const String& getRootCaCert(const MqttBrokerConnection& connection)
    {
        return connection.m_rootCaCert;
    }

    /**
     * Get the connection's own copy of the client certificate.
     *
     * @param[in] connection    The broker connection.
     *
     * @return Client certificate copy
     */
    static const String& getClientCert(const MqttBrokerConnection& connection)
    {
        return connection.m_clientCert;
    }

    /**
     * Get the connection's own copy of the client key.
     *
     * @param[in] connection    The broker connection.
     *
     * @return Client key copy
     */
    static const String& getClientKey(const MqttBrokerConnection& connection)
    {
        return connection.m_clientKey;
    }
};

/**
 * Topic handler double, which captures the set function of the MQTT
 * settings topic. It is the only topic handler in the test.
 */
class TestTopicHandler : public ITopicHandler
{
public:

    /**
     * Constructs the topic handler double.
     */
    TestTopicHandler() :
        ITopicHandler(),
        m_setTopicFunc(nullptr)
    {
    }

    /**
     * Destroys the topic handler double.
     */
    ~TestTopicHandler()
    {
    }

    /**
     * Start the topic handler.
     */
    void start() final
    {
        /* Not used. */
    }

    /**
     * Stop the topic handler.
     */
    void stop() final
    {
        /* Not used. */
    }

    /**
     * Register the topic. The set function of the MQTT settings topic is captured.
     *
     * @param[in] deviceId      The device id.
     * @param[in] entityId      The entity id.
     * @param[in] topic         The topic name.
     * @param[in] extra         Extra topic information.
     * @param[in] getTopicFunc  Function to get the topic content.
     * @param[in] setTopicFunc  Function to set the topic content.
     * @param[in] uploadReqFunc Function to request an upload.
     */
    void registerTopic(const String& deviceId, const String& entityId, const String& topic, JsonObjectConst& extra, GetTopicFunc getTopicFunc, SetTopicFunc setTopicFunc, UploadReqFunc uploadReqFunc) final
    {
        UTIL_NOT_USED(deviceId);
        UTIL_NOT_USED(extra);
        UTIL_NOT_USED(getTopicFunc);
        UTIL_NOT_USED(uploadReqFunc);

        if ((true == entityId.equals("mqttService")) &&
            (true == topic.equals("mqtt")))
        {
            m_setTopicFunc = setTopicFunc;
        }
    }

    /**
     * Unregister the topic.
     *
     * @param[in] deviceId  The device id.
     * @param[in] entityId  The entity id.
     * @param[in] topic     The topic name.
     * @param[in] purge     Purge the topic?
     */
    void unregisterTopic(const String& deviceId, const String& entityId, const String& topic, bool purge) final
    {
        UTIL_NOT_USED(deviceId);
        UTIL_NOT_USED(entityId);
        UTIL_NOT_USED(topic);
        UTIL_NOT_USED(purge);

        m_setTopicFunc = nullptr;
    }

    /**
     * Process the topic handler.
     */
    void process() final
    {
        /* Not used. */
    }

    /**
     * Notify about a topic change.
     *
     * @param[in] deviceId  The device id.
     * @param[in] entityId  The entity id.
     * @param[in] topic     The topic name.
     */
    void notify(const String& deviceId, const String& entityId, const String& topic) final
    {
        UTIL_NOT_USED(deviceId);
        UTIL_NOT_USED(entityId);
        UTIL_NOT_USED(topic);
    }

    /**
     * Get the captured set function of the MQTT settings topic.
     *
     * @return Set function or nullptr, if not registered.
     */
    SetTopicFunc getSetTopicFunc() const
    {
        return m_setTopicFunc;
    }

private:

    SetTopicFunc m_setTopicFunc; /**< Captured set function of the MQTT settings topic. */
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testSetTopicDefersReconnect(void);
static void testBrokerConnectionOwnsTlsMaterial(void);

static bool setMqttSettings(bool isEnabled);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** The topic handler double, which is the only topic handler. */
static TestTopicHandler gTopicHandler;

/** List of all topic handlers. */
static ITopicHandler* gTopicHandlerList[] = {
    &gTopicHandler
};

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
 * Get list of all topic handlers. In the application it is generated.
 *
 * @param[out] count    Number of topic handlers in the list
 *
 * @return List of topic handlers
 */
extern ITopicHandler** TopicHandlers::getList(uint8_t& count)
{
    count = UTIL_ARRAY_NUM(gTopicHandlerList);

    return gTopicHandlerList;
}

/**
 * Main entry point
 *
 * @param[in] argc  Number of command line arguments
 * @param[in] argv  Command line arguments
 */
extern int main(int argc, char** argv)
{
    const std::filesystem::path root    = std::filesystem::temp_directory_path() / "pixelix_test_mqttservice";
    const std::string           rootStr = root.generic_string();

    UTIL_NOT_USED(argc);
    UTIL_NOT_USED(argv);

    /* The service stores its settings in the filesystem. Provide the
     * directory the target would have, outside of the repository.
     */
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "configuration");
    (void)FILESYSTEM.begin(rootStr.c_str());

    UNITY_BEGIN();

    RUN_TEST(testSetTopicDefersReconnect);
    RUN_TEST(testBrokerConnectionOwnsTlsMaterial);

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
 * Set the MQTT settings via the registered settings topic, like the REST API
 * or the MQTT API does it from their own context.
 *
 * @param[in] isEnabled Enable the broker connection?
 *
 * @return If successful, it will return true otherwise false.
 */
static bool setMqttSettings(bool isEnabled)
{
    bool                        isSuccessful = false;
    DynamicJsonDocument         jsonDoc(1024U);
    JsonArray                   jsonSettings = jsonDoc.createNestedArray("mqttSettings");
    JsonObject                  jsonSetting  = jsonSettings.createNestedObject();
    ITopicHandler::SetTopicFunc setTopicFunc = gTopicHandler.getSetTopicFunc();

    jsonSetting["enabled"]                   = isEnabled;
    jsonSetting["useTls"]                    = false;
    jsonSetting["broker"]                    = "127.0.0.1";
    jsonSetting["port"]                      = 1883U;
    jsonSetting["user"]                      = "";
    jsonSetting["password"]                  = "";
    jsonSetting["rootCaCert"]                = "";
    jsonSetting["clientCert"]                = "";
    jsonSetting["clientKey"]                 = "";

    if (nullptr != setTopicFunc)
    {
        isSuccessful = setTopicFunc("mqtt", jsonDoc.as<JsonObjectConst>());
    }

    return isSuccessful;
}

/**
 * Setting the MQTT settings must not touch the broker connections in the
 * context of the caller. The broker connections are set up again by the
 * service itself in its next process() cycle.
 */
static void testSetTopicDefersReconnect(void)
{
    MqttService& mqttService = MqttService::getInstance();

    TEST_ASSERT_TRUE(mqttService.start());

    /* The first process() call registers the settings topic. */
    mqttService.process();
    TEST_ASSERT_NOT_NULL(gTopicHandler.getSetTopicFunc());
    TEST_ASSERT_EQUAL(MqttTypes::STATE_IDLE, mqttService.getState(MqttService::PRIMARY_MQTT_INST));

    /* The caller context must not reconnect the broker. */
    TEST_ASSERT_TRUE(setMqttSettings(true));
    TEST_ASSERT_EQUAL(MqttTypes::STATE_IDLE, mqttService.getState(MqttService::PRIMARY_MQTT_INST));

    /* The service context reconnects the broker with the new settings. */
    mqttService.process();
    TEST_ASSERT_EQUAL(MqttTypes::STATE_DISCONNECTED, mqttService.getState(MqttService::PRIMARY_MQTT_INST));

    /* A disabled broker is disconnected by the service context too. */
    TEST_ASSERT_TRUE(setMqttSettings(false));
    TEST_ASSERT_EQUAL(MqttTypes::STATE_DISCONNECTED, mqttService.getState(MqttService::PRIMARY_MQTT_INST));

    mqttService.process();
    TEST_ASSERT_EQUAL(MqttTypes::STATE_IDLE, mqttService.getState(MqttService::PRIMARY_MQTT_INST));

    mqttService.stop();
}

/**
 * The secure client of the target only stores the pointers to the certificates
 * and the key and reads them on every connect. The connection must therefore
 * own copies, which stay valid if the source (the MQTT settings) is replaced.
 */
static void testBrokerConnectionOwnsTlsMaterial(void)
{
    MqttBrokerConnection connection;
    char*                rootCa     = strdup("ROOT-CA");
    char*                clientCert = strdup("CLIENT-CERT");
    char*                clientKey  = strdup("CLIENT-KEY");

    TEST_ASSERT_NOT_NULL(rootCa);
    TEST_ASSERT_NOT_NULL(clientCert);
    TEST_ASSERT_NOT_NULL(clientKey);

    TEST_ASSERT_TRUE(connection.setupClient(true, rootCa, clientCert, clientKey));

    /* The source is replaced, like the settings are on a settings change. */
    (void)memset(rootCa, 'x', strlen(rootCa));
    (void)memset(clientCert, 'x', strlen(clientCert));
    (void)memset(clientKey, 'x', strlen(clientKey));

    TEST_ASSERT_EQUAL_STRING("ROOT-CA", MqttBrokerConnectionTest::getRootCaCert(connection).c_str());
    TEST_ASSERT_EQUAL_STRING("CLIENT-CERT", MqttBrokerConnectionTest::getClientCert(connection).c_str());
    TEST_ASSERT_EQUAL_STRING("CLIENT-KEY", MqttBrokerConnectionTest::getClientKey(connection).c_str());
    TEST_ASSERT_TRUE(MqttBrokerConnectionTest::getRootCaCert(connection).c_str() != rootCa);

    free(rootCa);
    free(clientCert);
    free(clientKey);

    /* A new setup replaces the copies. */
    TEST_ASSERT_TRUE(connection.setupClient(true, "OTHER-CA", nullptr, nullptr));
    TEST_ASSERT_EQUAL_STRING("OTHER-CA", MqttBrokerConnectionTest::getRootCaCert(connection).c_str());
    TEST_ASSERT_TRUE(MqttBrokerConnectionTest::getClientCert(connection).isEmpty());
    TEST_ASSERT_TRUE(MqttBrokerConnectionTest::getClientKey(connection).isEmpty());
}
