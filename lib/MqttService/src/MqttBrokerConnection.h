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
 * @file   MqttBrokerConnection.h
 * @brief  MQTT broker connection handler
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup MQTT_SERVICE
 *
 * @{
 */

#ifndef MQTT_BROKER_CONNECTION_H
#define MQTT_BROKER_CONNECTION_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <IService.hpp>
#include <PubSubClient.h>
#include <KeyValueString.h>
#include <vector>
#include <SimpleTimer.hpp>
#include <WiFiClient.h>
#include <Mutex.hpp>
#include "MqttTypes.h"

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * The MQTT broker connection handler. It manages the connection to a MQTT broker.
 * Provides publish and subscribe functionality. The subscribe functionality
 * supports one subscriber per topic.
 *
 * The MQTT service task, which is the task calling MqttService::process(),
 * calls process(), setupClient(), connect() and disconnect(). The subscriber
 * callbacks are called in its context too.
 * publish(), subscribe() and unsubscribe() may be called from any task.
 * They wait only a short time for a busy MQTT client, e.g. during a
 * connection establishment, and never block the caller for long. A
 * subscription change, which could not be sent in the caller context, is
 * sent later by the MQTT service task.
 */
class MqttBrokerConnection
{
public:

    /** Test access to the internals. */
    friend class MqttBrokerConnectionTest;

    /**
     * Constructs the MqttBrokerConnection instance.
     */
    MqttBrokerConnection() :
        m_clientId(),
        m_url(),
        m_user(),
        m_password(),
        m_port(MQTT_PORT),
        m_willTopic(),
        m_birthPayload(),
        m_lastWillPayload(),
        m_rootCaCert(),
        m_clientCert(),
        m_clientKey(),
        m_wifiClient(nullptr),
        m_mqttClient(),
        m_state(MqttTypes::STATE_IDLE),
        m_clientMutex(),
        m_subscriberMutex(),
        m_subscriberList(),
        m_pendingUnsubscriptions(),
        m_reconnectTimer()
    {
        (void)m_clientMutex.create();
        (void)m_subscriberMutex.create();
    }

    /**
     * Destroys the MqttBrokerConnection instance.
     */
    ~MqttBrokerConnection()
    {
        disconnect();

        if (nullptr != m_wifiClient)
        {
            delete m_wifiClient;
            m_wifiClient = nullptr;
        }
    }

    /**
     * Process the connection by calling periodically this method.
     */
    void process();

    /**
     * Set will topic and payloads for the MQTT birth and last will message.
     * Must be set before connect() is called.
     *
     * @param[in] willTopic         Will topic.
     * @param[in] birthPayload      Birth payload.
     * @param[in] lastWillPayload   Last will payload.
     */
    void setLastWillTopic(const String& willTopic, const String& birthPayload, const String& lastWillPayload)
    {
        m_willTopic       = willTopic;
        m_birthPayload    = birthPayload;
        m_lastWillPayload = lastWillPayload;
    }

    /**
     * Setup the MQTT client with TLS configuration.
     * Must be called before connect() is called.
     * If a connection is already established, it will be disconnected.
     * The certificates and the key are copied, because the secure client of
     * the target only references them.
     *
     * @param[in] useTls        Use TLS connection.
     * @param[in] rootCaCert    Root CA certificate.
     * @param[in] clientCert    Client certificate.
     * @param[in] clientKey     Client key.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool setupClient(bool useTls, const char* rootCaCert, const char* clientCert, const char* clientKey);

    /**
     * Connect to the MQTT broker.
     *
     * @param[in] clientId      The MQTT client identifier.
     * @param[in] broker        The MQTT broker host.
     * @param[in] port          The MQTT broker port. Default is 1883.
     * @param[in] user          The user name. Default is empty.
     * @param[in] password      The password. Default is empty.
     *
     * @return If successful connected, it will return true otherwise false.
     */
    bool connect(const String& clientId, const String& broker, uint16_t port = MQTT_PORT, const String& user = "", const String& password = "");

    /**
     * Disconnect from the MQTT broker.
     */
    void disconnect();

    /**
     * Get current MQTT connection state.
     *
     * @return MQTT connection state
     */
    MqttTypes::State getState() const;

    /**
     * Publish a message for a topic.
     *
     * @param[in] topic     Message topic
     * @param[in] msg       Message itself
     * @param[in] retained  Retained message? Default is false.
     *
     * @return If successful published, it will return true otherwise false.
     */
    bool publish(const String& topic, const String& msg, bool retained = false);

    /**
     * Publish a message for a topic.
     *
     * @param[in] topic     Message topic
     * @param[in] msg       Message itself
     * @param[in] retained  Retained message? Default is false.
     *
     * @return If successful published, it will return true otherwise false.
     */
    bool publish(const char* topic, const char* msg, bool retained = false);

    /**
     * Subscribe for a topic. The callback will be called every time a message
     * is received for the topic.
     *
     * @param[in] topic     The topic which to subscribe for.
     * @param[in] callback  The callback which to call for any received topic message.
     *
     * @return If successful subscribed, it will return true otherwise false.
     */
    bool subscribe(const String& topic, MqttTypes::TopicCallback callback);

    /**
     * Subscribe for a topic. The callback will be called every time a message
     * is received for the topic.
     *
     * If the broker is connected and the MQTT client is available, the
     * subscription is sent immediately. Otherwise it is sent by the MQTT
     * service task as soon as possible. This applies to a not yet configured
     * broker too.
     *
     * @param[in] topic     The topic which to subscribe for.
     * @param[in] callback  The callback which to call for any received topic message.
     *
     * @return If successful subscribed or the subscription is pending, it will
     *         return true. If the topic is already subscribed or the broker
     *         refused the immediate subscription, it will return false.
     */
    bool subscribe(const char* topic, MqttTypes::TopicCallback callback);

    /**
     * Unsubscribe topic.
     *
     * @param[in] topic The topic which to unsubscribe.
     */
    void unsubscribe(const String& topic);

    /**
     * Unsubscribe topic.
     *
     * The subscriber callback is removed immediately. If the MQTT client is
     * busy, the unsubscription is sent by the MQTT service task later.
     *
     * Note, if it is called from another task, a callback, which the MQTT
     * service task already started, may still run after it returned.
     *
     * @param[in] topic The topic which to unsubscribe.
     */
    void unsubscribe(const char* topic);

private:

    /**
     * Subscriber information
     */
    struct Subscriber
    {
        String                   topic;        /**< The subscriber topic */
        MqttTypes::TopicCallback callback;     /**< The subscriber callback */
        bool                     isSubscribed; /**< Was the subscription sent to the broker in the current session? */

        /**
         * Constructs the Subscriber instance.
         *
         * @param[in] topic         The subscriber topic.
         * @param[in] callback      The subscriber callback.
         * @param[in] isSubscribed  Was the subscription sent to the broker in the current session?
         */
        Subscriber(const String& topic, MqttTypes::TopicCallback callback, bool isSubscribed) :
            topic(topic),
            callback(callback),
            isSubscribed(isSubscribed)
        {
        }

        /**
         * Default constructor is not supported.
         */
        Subscriber() = delete;
    };

    /**
     * This type defines a list of subscribers.
     */
    typedef std::vector<Subscriber> SubscriberList;

    /**
     * This type defines a list of topics.
     */
    typedef std::vector<String> TopicList;

    /** MQTT port */
    static const uint16_t MQTT_PORT             = 1883U;

    /**
     * MQTT socket timeout in s. Keep it low to improve systems responsiveness.
     * Otherwise a reconnect may take a while and blocks any other activities.
     * The same for reading and writing to the socket.
     */
    static const uint16_t MQTT_SOCK_TIMEOUT     = 1U;

    /**
     * TLS connect timeout in s, which limits the TCP connect and the socket
     * receive/transmit during connection establishment. The framework default
     * of 30 s would block the calling task longer than the task watchdog
     * timeout. The sum of TLS_CONNECT_TIMEOUT and TLS_HANDSHAKE_TIMEOUT shall
     * be lower than the task watchdog timeout (see TASK_WDT_TIMEOUT_S).
     */
    static const uint16_t TLS_CONNECT_TIMEOUT   = 4U;

    /**
     * TLS handshake timeout in s. The framework default of 120 s would block
     * the calling task longer than the task watchdog timeout. The sum of
     * TLS_CONNECT_TIMEOUT and TLS_HANDSHAKE_TIMEOUT shall be lower than the
     * task watchdog timeout (see TASK_WDT_TIMEOUT_S).
     */
    static const uint16_t TLS_HANDSHAKE_TIMEOUT = 4U;

    /**
     * Reconnect period in ms.
     */
    static const uint32_t RECONNECT_PERIOD      = SIMPLE_TIMER_SECONDS(10U);

    /**
     * Max. MQTT client buffer size in byte.
     * Received MQTT messages greather than this will be skipped.
     */
    static const size_t MAX_BUFFER_SIZE         = 2048U;

    /**
     * Max. time in ms, which publish(), subscribe() and unsubscribe() wait
     * for a busy MQTT client. Keep it short, because the caller may be the
     * web server or the display manager.
     */
    static const uint32_t CLIENT_LOCK_TIMEOUT   = 50U;


    String                m_clientId;               /**< MQTT client identifier */
    String                m_url;                    /**< URL of the MQTT broker */
    String                m_user;                   /**< MQTT authentication: user name */
    String                m_password;               /**< MQTT authentication: password */
    uint16_t              m_port;                   /**< MQTT port */
    String                m_willTopic;              /**< Will topic */
    String                m_birthPayload;           /**< Birth payload */
    String                m_lastWillPayload;        /**< Last will payload */
    String                m_rootCaCert;             /**< Own copy of the root CA certificate, referenced by the secure client. */
    String                m_clientCert;             /**< Own copy of the client certificate, referenced by the secure client. */
    String                m_clientKey;              /**< Own copy of the client key, referenced by the secure client. */
    WiFiClient*           m_wifiClient;             /**< WiFi client */
    PubSubClient          m_mqttClient;             /**< MQTT client */
    MqttTypes::State      m_state;                  /**< Connection state */
    MutexRecursive        m_clientMutex;            /**< Protects the MQTT client, the WiFi client and the connection state. Recursive, because a subscriber callback runs inside. */
    Mutex                 m_subscriberMutex;        /**< Protects the subscriber list and the pending unsubscriptions. Never held during MQTT client access or a callback. */
    SubscriberList        m_subscriberList;         /**< List of subscribers */
    TopicList             m_pendingUnsubscriptions; /**< Topics, which shall be unsubscribed at the broker by the MQTT service task. */
    SimpleTimer           m_reconnectTimer;         /**< Timer used for periodically reconnecting. */

    /* An instance shall not be copied. */
    MqttBrokerConnection(const MqttBrokerConnection& service);
    MqttBrokerConnection& operator=(const MqttBrokerConnection& service);

    /**
     * Handles the DISCONNECTED state.
     */
    void disconnectedState();

    /**
     * Handles the CONNECTED state.
     */
    void connectedState();

    /**
     * MQTT receive callback.
     *
     * @param[in] topic     The topic name.
     * @param[in] payload   The payload of the topic.
     * @param[in] length    Payload length in byte.
     */
    void rxCallback(char* topic, uint8_t* payload, uint32_t length);

    /**
     * Resubscribe all topics after a connection establishment. Pending
     * unsubscriptions are obsolete, because the broker session is new.
     * The client mutex must be taken.
     */
    void resubscribe();

    /**
     * Send the pending unsubscriptions and subscriptions to the broker, if
     * it is connected. The client mutex must be taken.
     */
    void syncSubscriptions();

    /**
     * Send the pending unsubscriptions to the broker. The client mutex must
     * be taken and the broker must be connected.
     */
    void sendPendingUnsubscriptions();

    /**
     * Send the pending subscriptions to the broker. Every subscription is
     * sent only once per broker session. The client mutex must be taken and
     * the broker must be connected.
     */
    void sendPendingSubscriptions();

    /**
     * Add a subscriber.
     *
     * @param[in] topic         The topic.
     * @param[in] callback      The subscriber callback.
     * @param[in] isSubscribed  Will the subscription be sent to the broker by the caller?
     *
     * @return If added, it will return true. If a subscriber for the topic already exists, it will return false.
     */
    bool addSubscriber(const char* topic, MqttTypes::TopicCallback callback, bool isSubscribed);

    /**
     * Remove a subscriber.
     *
     * @param[in]  topic         The topic.
     * @param[out] isSubscribed  Was the subscription sent to the broker in the current session?
     *
     * @return If removed, it will return true. If no subscriber for the topic exists, it will return false.
     */
    bool removeSubscriber(const char* topic, bool& isSubscribed);

    /**
     * Get the callback of a subscriber.
     *
     * @param[in]  topic     The topic.
     * @param[out] callback  The subscriber callback.
     *
     * @return If a subscriber for the topic exists, it will return true otherwise false.
     */
    bool getSubscriberCallback(const char* topic, MqttTypes::TopicCallback& callback);

    /**
     * Add a pending unsubscription, which the MQTT service task sends later.
     *
     * @param[in] topic The topic.
     */
    void addPendingUnsubscription(const char* topic);

    /**
     * Log the current MQTT client state.
     */
    void logMqttClientState();
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MQTT_BROKER_CONNECTION_H */

/** @} */