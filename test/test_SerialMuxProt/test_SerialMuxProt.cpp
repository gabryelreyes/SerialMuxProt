/* MIT License
 *
 * Copyright (c) 2023 - 2024 Gabryel Reyes <gabryelrdiaz@gmail.com>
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
 * @author  Gabryel Reyes <gabryelrdiaz@gmail.com>
 * @brief   This module contains the SerialMuxProt Server tests.
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <TestStream.h>
#include <SerialMuxProtServer.hpp>
#include <stdio.h>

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

static void setup();
static void loop();
static void testChannelCallback(const uint8_t* payload, uint8_t payloadSize, void* userData);
static void testCmdSync();
static void testCmdSyncRsp();
static void testCmdScrb();
static void testCmdScrbRsp();
static void testChannelCreation();
static void testDataSend();
static void testEventCallbacks();
static void testEventCallbacksOnStateChangeOnly();
static void testEventCallbackRegisteredWhileSynced();
static void testEmptyChannelName();
static void testRxOversizedDlc();
static void testRxChannelOutOfRange();
static void testSubscribeWhilePending();
static void testSubscribeWhileSynced();
static void testSubscribeWhileSyncedRequestsOnlyNewChannel();
static void testSubscribeInSyncedCallbackRequestsOnce();
static void testRxFrameSplitAfterHeader();
static void testRxFrameSplitAtEveryPosition();
static void testRxIncompletePayloadIsDiscardedAfterTimeout();
static void testRxPartialHeaderIsDiscardedAfterTimeout();
static void testRxTimeoutStartsWithFirstByte();
static void testRxAvailableBytesAreReadBeforeTimeout();
static void testRxTimeoutAcrossTimestampWrap();
static void processAndExpectSyncRsp(SerialMuxProtServer<1U>& server, uint32_t timestamp, const char* message);
static void pushControlFrame(uint8_t command, uint32_t timestamp, uint8_t channelNumber, const char* channelName);
static void testSendChecksum();
static void testSendWriteCalls();
static void testSendFailedWrite();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

static uint8_t       emptyOutputBuffer[MAX_FRAME_LEN];
static TestStream    gTestStream;
static const uint8_t controlChannelFrameLength = (HEADER_LEN + CONTROL_CHANNEL_PAYLOAD_LENGTH);
static const uint8_t testPayload[4U]           = {0x12, 0x34, 0x56, 0x78};
static bool          callbackCalled            = false;
static uint8_t       syncedEvents              = 0U;
static uint8_t       deSyncedEvents            = 0U;

/** SYNC with the timestamp 0x12345678. */
static const uint8_t syncFrame[controlChannelFrameLength] = {0x00, 0x10, 0x25, 0x00, 0x78, 0x56, 0x34, 0x12};

/** SYNC_RSP which answers the syncFrame. */
static const uint8_t syncRspFrame[controlChannelFrameLength] = {0x00, 0x10, 0x26, 0x01, 0x78, 0x56, 0x34, 0x12};

/** Number of calls of write() for one frame. */
#if (0U != SMP_SEND_HEADER_SEPARATELY)
static const uint32_t writesPerFrame = 2U;
#else
static const uint32_t writesPerFrame = 1U;
#endif /* (0U != SMP_SEND_HEADER_SEPARATELY) */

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
 * Tests main entry point.
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 */
int main(int argc, char** argv)
{
    setup(); /* Prepare test */
    loop();  /* Run test once */

    return 0;
}

/**
 * Program setup routine, which is called once at startup.
 */
static void setup()
{
    memset(emptyOutputBuffer, 0xA5, sizeof(emptyOutputBuffer));
#ifndef TARGET_NATIVE
    /* https://docs.platformio.org/en/latest/plus/unit-testing.html#demo */
    delay(2000);
#endif /* Not defined TARGET_NATIVE */
}

/**
 * Main entry point.
 */
static void loop()
{
    UNITY_BEGIN();

    RUN_TEST(testCmdSync);
    RUN_TEST(testCmdSyncRsp);
    RUN_TEST(testCmdScrb);
    RUN_TEST(testCmdScrbRsp);
    RUN_TEST(testChannelCreation);
    RUN_TEST(testDataSend);
    RUN_TEST(testEventCallbacks);
    RUN_TEST(testEventCallbacksOnStateChangeOnly);
    RUN_TEST(testEventCallbackRegisteredWhileSynced);
    RUN_TEST(testEmptyChannelName);
    RUN_TEST(testRxOversizedDlc);
    RUN_TEST(testRxChannelOutOfRange);
    RUN_TEST(testSubscribeWhilePending);
    RUN_TEST(testSubscribeWhileSynced);
    RUN_TEST(testSubscribeWhileSyncedRequestsOnlyNewChannel);
    RUN_TEST(testSubscribeInSyncedCallbackRequestsOnce);
    RUN_TEST(testRxFrameSplitAfterHeader);
    RUN_TEST(testRxFrameSplitAtEveryPosition);
    RUN_TEST(testRxIncompletePayloadIsDiscardedAfterTimeout);
    RUN_TEST(testRxPartialHeaderIsDiscardedAfterTimeout);
    RUN_TEST(testRxTimeoutStartsWithFirstByte);
    RUN_TEST(testRxAvailableBytesAreReadBeforeTimeout);
    RUN_TEST(testRxTimeoutAcrossTimestampWrap);
    RUN_TEST(testSendChecksum);
    RUN_TEST(testSendWriteCalls);
    RUN_TEST(testSendFailedWrite);

    UNITY_END();

#ifndef TARGET_NATIVE
    /* Don't exit on the robot to avoid a endless test loop.
     * If the test runs on the pc, it must exit.
     */
    for (;;)
    {
    }
#endif /* Not defined TARGET_NATIVE */
}

/**
 * Initialize the test setup.
 */
extern void setUp(void)
{
    /* Not used. */
}

/**
 * Clean up test setup.
 */
extern void tearDown(void)
{
    /* Not used. */
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Callback for incoming data from test channel.
 * @param[in] payload Byte buffer containing incoming data.
 * @param[in] payloadSize Number of bytes received.
 * @param[in] userData      User data provided by the application.
 */
static void testChannelCallback(const uint8_t* payload, uint8_t payloadSize, void* userData)
{
    callbackCalled = true;
    TEST_ASSERT_EQUAL_UINT8_ARRAY(testPayload, payload, payloadSize);
}

/**
 * Test SYNC Command of SerialMuxProt Server.
 */
static void testCmdSync()
{
    SerialMuxProtServer<2U> testSerialMuxProtServer(gTestStream);
    uint8_t                 expectedOutputBufferVector[6U][MAX_FRAME_LEN] = {
        {0x00, 0x10, 0xFB, 0x00, 0xE8, 0x03, 0x00, 0x00}, /* SYNC 1000ms*/
        {0x00, 0x10, 0xE7, 0x00, 0xD0, 0x07, 0x00, 0x00}, /* SYNC 2000ms*/
        {0x00, 0x10, 0x83, 0x00, 0x58, 0x1B, 0x00, 0x00}, /* SYNC 7000ms*/
        {0x00, 0x10, 0x1F, 0x00, 0xE0, 0x2E, 0x00, 0x00}, /* SYNC 12000ms*/
        {0x00, 0x10, 0xBA, 0x00, 0x68, 0x42, 0x00, 0x00}  /* SYNC 17000ms*/
    };
    uint8_t inputQueueVector[2U][MAX_FRAME_LEN] = {{0x00, 0x10, 0xE8, 0x01, 0xD0, 0x07, 0x00, 0x00},
                                                   {0x00, 0x10, 0x84, 0x01, 0x58, 0x1B, 0x00, 0x00}};

    /*
     * Case: Unsynced Heartbeat.
     */

    gTestStream.flushOutputBuffer();

    /* Unsynced Heartbeat at 0 milliseconds */
    testSerialMuxProtServer.process(0U);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, controlChannelFrameLength);
    gTestStream.flushOutputBuffer();

    /* Unsynced Heartbeat after 1000 milliseconds */
    testSerialMuxProtServer.process(1000U);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[0U], gTestStream.m_outputBuffer,
                                  controlChannelFrameLength);
    gTestStream.flushOutputBuffer();

    /* No Heartbeat expected */
    testSerialMuxProtServer.process(1500U);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, controlChannelFrameLength);
    gTestStream.flushOutputBuffer();

    /* Unsynced Heartbeat after 2000 milliseconds */
    testSerialMuxProtServer.process(2000U);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[1U], gTestStream.m_outputBuffer,
                                  controlChannelFrameLength);
    gTestStream.flushOutputBuffer();

    /*
     * Case: Sync
     */

    /* Put Data in RX Queue */
    gTestStream.pushToQueue(inputQueueVector[0], controlChannelFrameLength);

    /* Two process calls required */
    testSerialMuxProtServer.process(2500U); /* Read Frame Header */
    testSerialMuxProtServer.process(2700U); /* Read Frame Payload */
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    /* No output expected */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, controlChannelFrameLength);
    gTestStream.flushInputBuffer();

    /*
     * Case: Synced Heartbeat.
     * Last Sync = 2000 ms
     * isSynced = true
     * Next Sync = 7000 ms
     */

    /* No output expected. Would be Heartbeat if Unsynced. */
    testSerialMuxProtServer.process(3000U);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, controlChannelFrameLength);

    /* Synced Heartbeat. */
    testSerialMuxProtServer.process(7000U);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[2U], gTestStream.m_outputBuffer,
                                  controlChannelFrameLength);
    gTestStream.flushOutputBuffer();

    /**
     * Case: Maintain Sync
     */

    /* Put SYNC_RSP in RX Queue. Otherwise will fall out of Sync. */
    gTestStream.pushToQueue(inputQueueVector[1], controlChannelFrameLength);

    /* Two process calls required */
    testSerialMuxProtServer.process(9000U);  /* Read Frame Header */
    testSerialMuxProtServer.process(11000U); /* Read Frame Payload */
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, controlChannelFrameLength);

    /* Synced Heartbeat */
    testSerialMuxProtServer.process(12000U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[3U], gTestStream.m_outputBuffer,
                                  controlChannelFrameLength);
    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    /**
     * Case: Fall out of Sync.
     * No data passed to RX Queue.
     */

    /* Synced Heartbeat. Fall out fo sync, as last Heartbeat was not Acknowledged. */
    testSerialMuxProtServer.process(17000U);
    TEST_ASSERT_FALSE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[4U], gTestStream.m_outputBuffer,
                                  controlChannelFrameLength);
    gTestStream.flushOutputBuffer();
}

/**
 * Test SYNC_RSP Command of SerialMuxProt Server.
 */
static void testCmdSyncRsp()
{
    SerialMuxProtServer<2U> testSerialMuxProtServer(gTestStream);
    uint8_t                 testTime                                                 = 0U;
    uint8_t                 numberOfCases                                            = 3U;
    uint8_t                 expectedOutputBufferVector[numberOfCases][MAX_FRAME_LEN] = {
        {0x00, 0x10, 0x11, 0x01, 0x00, 0x00, 0x00, 0x00},
        {0x00, 0x10, 0x26, 0x01, 0x78, 0x56, 0x34, 0x12},
        {0x00, 0x10, 0x11, 0x01, 0xFF, 0xFF, 0xFF, 0xFF}};
    uint8_t inputQueueVector[numberOfCases][MAX_FRAME_LEN] = {{0x00, 0x10, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00},
                                                              {0x00, 0x10, 0x25, 0x00, 0x78, 0x56, 0x34, 0x12},
                                                              {0x00, 0x10, 0x10, 0x00, 0xFF, 0xFF, 0xFF, 0xFF}};

    /* Ignore SYNC */
    testSerialMuxProtServer.process(testTime++);
    gTestStream.flushOutputBuffer();

    /* Test for SYNC_RSP */
    for (uint8_t testCase = 0; testCase < numberOfCases; testCase++)
    {
        gTestStream.pushToQueue(inputQueueVector[testCase], controlChannelFrameLength);
        testSerialMuxProtServer.process(testTime++);
        testSerialMuxProtServer.process(testTime++);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[testCase], gTestStream.m_outputBuffer,
                                      controlChannelFrameLength);
        gTestStream.flushInputBuffer();
        gTestStream.flushOutputBuffer();
    }
}

/**
 * Test SCRB Command of SerialMuxProt Server.
 */
static void testCmdScrb()
{
    SerialMuxProtServer<2U> testSerialMuxProtServer(gTestStream);
    uint8_t                 testTime                                                 = 0U;
    uint8_t                 numberOfCases                                            = 2U;
    uint8_t                 expectedOutputBufferVector[numberOfCases][MAX_FRAME_LEN] = {
        {0x00, 0x10, 0x54, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 'T', 'E', 'S', 'T'},
        {0x00, 0x10, 0x55, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01, 'T', 'E', 'S', 'T'}};
    uint8_t inputQueueVector[numberOfCases][MAX_FRAME_LEN] = {
        {0x00, 0x10, 0x53, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 'T', 'E', 'S', 'T', 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};

    /* Ignore SYNC */
    testSerialMuxProtServer.process(testTime++);
    gTestStream.flushOutputBuffer();

    /*
     * Case: Suscribe to Unknown Channel
     */
    gTestStream.pushToQueue(inputQueueVector[0], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[0], gTestStream.m_outputBuffer, controlChannelFrameLength);
    gTestStream.flushOutputBuffer();
    gTestStream.flushInputBuffer();

    /*
     * Case: Subscribe to Known Channel
     */
    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.createChannel("TEST", 8U));

    gTestStream.pushToQueue(inputQueueVector[0], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[1], gTestStream.m_outputBuffer, controlChannelFrameLength);
    gTestStream.flushOutputBuffer();
    gTestStream.flushInputBuffer();

    /*
     * Case: Subscribe to a Duplicate Channel
     */
    TEST_ASSERT_EQUAL_UINT8(2U, testSerialMuxProtServer.createChannel("TEST", 8U));

    gTestStream.pushToQueue(inputQueueVector[0], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[1], gTestStream.m_outputBuffer, controlChannelFrameLength);
    gTestStream.flushOutputBuffer();
    gTestStream.flushInputBuffer();
}

/**
 * Test SCRB_RSP Command of SerialMuxProt Server.
 */
static void testCmdScrbRsp()
{
    SerialMuxProtServer<2U> testSerialMuxProtServer(gTestStream);
    uint8_t                 testTime                                                 = 1U;
    uint8_t                 numberOfCases                                            = 3U;
    uint8_t                 expectedOutputBufferVector[numberOfCases][MAX_FRAME_LEN] = {
        {0x00, 0x10, 0x53, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 'T', 'E', 'S', 'T', 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};
    uint8_t inputQueueVector[numberOfCases][MAX_FRAME_LEN] = {
        {0x00, 0x10, 0x11, 0x01, 0x00, 0x00, 0x00, 0x00},
        {0x00, 0x10, 0x54, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 'T', 'E', 'S', 'T'},
        {0x00, 0x10, 0x55, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01, 'T', 'E', 'S', 'T'}};

    /*
     * Case: Suscribe to Unknown Channel
     */
    testSerialMuxProtServer.subscribeToChannel("TEST", testChannelCallback);

    /* Sync */
    gTestStream.pushToQueue(inputQueueVector[0U], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    /* Subscription sent. */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[0], gTestStream.m_outputBuffer, controlChannelFrameLength);

    /* Clear Subscription. */
    gTestStream.pushToQueue(inputQueueVector[1U], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.getNumberOfRxChannels());
    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    /* De-Sync */
    testTime += 5000U;
    testSerialMuxProtServer.process(testTime++);

    /*
     * Case: Suscribe to Known Channel
     */
    testSerialMuxProtServer.subscribeToChannel("TEST", testChannelCallback);

    /* Sync */
    gTestStream.pushToQueue(inputQueueVector[0U], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    /* Subscription sent. */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[0], gTestStream.m_outputBuffer, controlChannelFrameLength);

    /* Clear Subscription. */
    gTestStream.pushToQueue(inputQueueVector[2U], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.getNumberOfRxChannels());
    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    /* De-Sync */
    testTime += 5000U;
    testSerialMuxProtServer.process(testTime++);

    /*
     * Case: Suscribe again to Known Channel
     */
    testSerialMuxProtServer.subscribeToChannel("TEST", testChannelCallback);

    /* Sync */
    gTestStream.pushToQueue(inputQueueVector[0U], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    /* Subscription sent. */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[0], gTestStream.m_outputBuffer, controlChannelFrameLength);

    /* Clear Subscription. */
    gTestStream.pushToQueue(inputQueueVector[2U], controlChannelFrameLength);
    testSerialMuxProtServer.process(testTime++);
    testSerialMuxProtServer.process(testTime++);
    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.getNumberOfRxChannels());
    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test Channel Creation on a SerialMuxProt Server.
 */
static void testChannelCreation()
{
    const uint8_t                    maxChannels = 5U;
    SerialMuxProtServer<maxChannels> testSerialMuxProtServer(gTestStream);

    /* No Channels Configured on Start */
    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.getNumberOfTxChannels());

    /*
     * Case: Try to configure invalid channels.
     */

    /* Channel Name is empty */
    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.createChannel("", 1U));
    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.getNumberOfTxChannels());

    /* DLC = 0U */
    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.createChannel("TEST", 0U));
    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.getNumberOfTxChannels());

    /*
     * Case: Configure maximum valid channels.
     */
    for (uint8_t channelNumber = 0; channelNumber < maxChannels; channelNumber++)
    {
        TEST_ASSERT_EQUAL_UINT8(channelNumber, testSerialMuxProtServer.getNumberOfTxChannels());
        TEST_ASSERT_EQUAL_UINT8((channelNumber + 1U), testSerialMuxProtServer.createChannel("TEST", 1U));
        TEST_ASSERT_EQUAL_UINT8((channelNumber + 1U), testSerialMuxProtServer.getNumberOfTxChannels());
    }

    /*
     * Case: Try to configure more than the maximum number of channels.
     */

    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.createChannel("TEST", 1U));
    TEST_ASSERT_EQUAL_UINT8(maxChannels, testSerialMuxProtServer.getNumberOfTxChannels());
}

/**
 * Test data send on SerialMuxProt Server.
 */
static void testDataSend()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    uint8_t expectedOutputBufferVector[1U][MAX_FRAME_LEN] = {{0x01, 0x04, 0x1A, 0x12, 0x34, 0x56, 0x78}};
    uint8_t inputQueueVector[1U][MAX_FRAME_LEN]           = {{0x00, 0x10, 0x11, 0x01, 0x00, 0x00, 0x00, 0x00}};

    /* Flush Stream */
    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    /*
     * Case: Send data on Control Channel.
     */
    testSerialMuxProtServer.sendData((uint8_t)CONTROL_CHANNEL_NUMBER, testPayload, sizeof(testPayload));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, sizeof(testPayload));

    /*
     * Case: Send on non-existent channel while unsynced.
     */
    testSerialMuxProtServer.sendData("TEST", testPayload, sizeof(testPayload));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, sizeof(testPayload));

    /* Create a Channel */
    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.createChannel("TEST", sizeof(testPayload)));

    /*
     * Case: Send on existent channel while unsynced.
     */
    testSerialMuxProtServer.sendData("TEST", testPayload, sizeof(testPayload));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, sizeof(testPayload));

    /* Sync */
    gTestStream.pushToQueue(inputQueueVector[0U], controlChannelFrameLength);
    testSerialMuxProtServer.process(1U);
    testSerialMuxProtServer.process(2U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    /*
     * Case: Send on non-existent channel.
     */
    testSerialMuxProtServer.sendData("HELLO", testPayload, sizeof(testPayload));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, sizeof(testPayload));

    /*
     * Case: Send on existent channel.
     */
    testSerialMuxProtServer.sendData("TEST", testPayload, sizeof(testPayload));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedOutputBufferVector[0U], gTestStream.m_outputBuffer, sizeof(testPayload));
}

/**
 * Test Event Callbacks on SerialMuxProt Server.
 */
static void testEventCallbacks()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    uint8_t expectedOutputBufferVector[1U][MAX_FRAME_LEN] = {{0x01, 0x04, 0x1A, 0x12, 0x34, 0x56, 0x78}};
    uint8_t inputQueueVector[1U][MAX_FRAME_LEN]           = {{0x00, 0x10, 0x11, 0x01, 0x00, 0x00, 0x00, 0x00}};

    /* Register callbacks. */
    callbackCalled = false;

    TEST_ASSERT_TRUE(testSerialMuxProtServer.registerOnSyncedCallback([](void* userData) { callbackCalled = true; }));
    TEST_ASSERT_TRUE(testSerialMuxProtServer.registerOnDeSyncedCallback([](void* userData) { callbackCalled = true; }));

    /* Flush Stream */
    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    /* Sync */
    gTestStream.pushToQueue(inputQueueVector[0U], controlChannelFrameLength);
    testSerialMuxProtServer.process(1U);
    testSerialMuxProtServer.process(2U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_TRUE(callbackCalled);

    /* De-sync.*/
    callbackCalled = false;
    testSerialMuxProtServer.process(2000U);
    testSerialMuxProtServer.process(7000U);
    testSerialMuxProtServer.process(12000U);
    TEST_ASSERT_FALSE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_TRUE(callbackCalled);
}

/**
 * Test that event callbacks are called once per change of the sync state.
 */
static void testEventCallbacksOnStateChangeOnly()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    /* SYNC_RSP frames for the SYNC commands sent at 3000 ms, 8000 ms and 19000 ms. */
    uint8_t syncRsp[3U][MAX_FRAME_LEN] = {{0x00, 0x10, 0xD4, 0x01, 0xB8, 0x0B, 0x00, 0x00},
                                          {0x00, 0x10, 0x70, 0x01, 0x40, 0x1F, 0x00, 0x00},
                                          {0x00, 0x10, 0x93, 0x01, 0x38, 0x4A, 0x00, 0x00}};

    syncedEvents   = 0U;
    deSyncedEvents = 0U;
    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    TEST_ASSERT_TRUE(testSerialMuxProtServer.registerOnSyncedCallback([](void* userData) { syncedEvents++; }));
    TEST_ASSERT_TRUE(testSerialMuxProtServer.registerOnDeSyncedCallback([](void* userData) { deSyncedEvents++; }));

    /* Never synced: unanswered heartbeats are no state change. */
    testSerialMuxProtServer.process(1000U);
    testSerialMuxProtServer.process(2000U);
    testSerialMuxProtServer.process(3000U);
    TEST_ASSERT_EQUAL_UINT8(0U, deSyncedEvents);

    /* First sync. */
    gTestStream.pushToQueue(syncRsp[0U], controlChannelFrameLength);
    testSerialMuxProtServer.process(3100U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_EQUAL_UINT8(1U, syncedEvents);
    TEST_ASSERT_EQUAL_UINT8(0U, deSyncedEvents);

    /* Answered heartbeat while synced is no state change. */
    testSerialMuxProtServer.process(8000U);
    gTestStream.pushToQueue(syncRsp[1U], controlChannelFrameLength);
    testSerialMuxProtServer.process(8100U);
    TEST_ASSERT_EQUAL_UINT8(1U, syncedEvents);

    /* Sync is lost once. Further unanswered heartbeats are no state change. */
    testSerialMuxProtServer.process(13000U);
    testSerialMuxProtServer.process(18000U);
    TEST_ASSERT_FALSE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_EQUAL_UINT8(1U, deSyncedEvents);
    testSerialMuxProtServer.process(19000U);
    TEST_ASSERT_EQUAL_UINT8(1U, deSyncedEvents);

    /* Second sync is a state change again. */
    gTestStream.pushToQueue(syncRsp[2U], controlChannelFrameLength);
    testSerialMuxProtServer.process(19100U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_EQUAL_UINT8(2U, syncedEvents);

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that a callback registered while synced is not called before the next state change.
 */
static void testEventCallbackRegisteredWhileSynced()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    /* SYNC_RSP frames for timestamp 0 ms and for the SYNC command sent at 5000 ms. */
    uint8_t syncRsp[2U][MAX_FRAME_LEN] = {{0x00, 0x10, 0x11, 0x01, 0x00, 0x00, 0x00, 0x00},
                                          {0x00, 0x10, 0xAC, 0x01, 0x88, 0x13, 0x00, 0x00}};

    syncedEvents = 0U;
    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    gTestStream.pushToQueue(syncRsp[0U], controlChannelFrameLength);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    TEST_ASSERT_TRUE(testSerialMuxProtServer.registerOnSyncedCallback([](void* userData) { syncedEvents++; }));

    testSerialMuxProtServer.process(5000U);
    gTestStream.pushToQueue(syncRsp[1U], controlChannelFrameLength);
    testSerialMuxProtServer.process(5100U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());
    TEST_ASSERT_EQUAL_UINT8(0U, syncedEvents);

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that an empty channel name does not resolve to an unused channel.
 */
static void testEmptyChannelName()
{
    SerialMuxProtServer<2U> testSerialMuxProtServer(gTestStream);
    uint8_t                 syncRsp[MAX_FRAME_LEN]         = {0x00, 0x10, 0x11, 0x01};
    uint8_t                 scrbEmptyName[MAX_FRAME_LEN]   = {0x00, 0x10, 0x12, 0x02};
    uint8_t                 expectedScrbRsp[MAX_FRAME_LEN] = {0x00, 0x10, 0x13, 0x03};

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.getTxChannelNumber(""));

    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.createChannel("TEST", 1U));
    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.getTxChannelNumber(""));
    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.getTxChannelNumber("TEST"));

    /* Sync */
    gTestStream.pushToQueue(syncRsp, controlChannelFrameLength);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());
    gTestStream.flushOutputBuffer();

    /* Sending on an empty channel name writes nothing. */
    TEST_ASSERT_FALSE(testSerialMuxProtServer.sendData("", testPayload, 0U));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, HEADER_LEN);

    /* A subscription to an empty channel name is answered with channel number 0. */
    gTestStream.pushToQueue(scrbEmptyName, controlChannelFrameLength);
    testSerialMuxProtServer.process(2U);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedScrbRsp, gTestStream.m_outputBuffer, controlChannelFrameLength);

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Push a Control Channel frame with valid checksum to the receive queue of the test stream.
 * @param[in] command       Command byte.
 * @param[in] timestamp     Timestamp field.
 * @param[in] channelNumber Channel number field.
 * @param[in] channelName   Channel name field. May be nullptr.
 */
static void pushControlFrame(uint8_t command, uint32_t timestamp, uint8_t channelNumber, const char* channelName)
{
    Frame                 frame;
    ControlChannelPayload payload;
    uint32_t              sum = 0U;

    payload.commandByte   = command;
    payload.timestamp     = timestamp;
    payload.channelNumber = channelNumber;

    if (nullptr != channelName)
    {
        memcpy(payload.channelName, channelName, strnlen(channelName, CHANNEL_NAME_MAX_LEN));
    }

    frame.fields.header.headerFields.m_channel = CONTROL_CHANNEL_NUMBER;
    frame.fields.header.headerFields.m_dlc     = CONTROL_CHANNEL_PAYLOAD_LENGTH;
    memcpy(frame.fields.payload.m_data, &payload, sizeof(payload));

    sum = frame.fields.header.headerFields.m_channel + frame.fields.header.headerFields.m_dlc;

    for (size_t idx = 0U; idx < sizeof(payload); idx++)
    {
        sum += frame.fields.payload.m_data[idx];
    }

    frame.fields.header.headerFields.m_checksum = (sum % UINT8_MAX);

    gTestStream.pushToQueue(frame.raw, controlChannelFrameLength);
}

/**
 * Test that a header announcing more payload than a frame can hold is discarded
 * instead of being read into the receive buffer.
 */
static void testRxOversizedDlc()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    const uint8_t           oversizedDlc                = 200U;
    const uint8_t           header[HEADER_LEN]          = {0x05, oversizedDlc, 0x00};
    const uint8_t           trailingBytes               = 250U;
    uint8_t                 trailingData[trailingBytes] = {0U};

    TEST_ASSERT_GREATER_THAN_UINT8(MAX_DATA_LEN, oversizedDlc);

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    gTestStream.pushToQueue(header, sizeof(header));
    gTestStream.pushToQueue(trailingData, trailingBytes);

    /* Only the header may be consumed. */
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_EQUAL_INT(trailingBytes, gTestStream.available());

    /* The invalid header was dropped by the call which read it. The server keeps receiving. */
    testSerialMuxProtServer.process(2U);
    gTestStream.flushInputBuffer();
    pushControlFrame(COMMANDS::SYNC_RSP, 0U, 0U, nullptr);
    testSerialMuxProtServer.process(3U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that a valid frame on a channel number above the configured maximum is ignored.
 */
static void testRxChannelOutOfRange()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    /* Channel 2 does not exist on a server with one channel. Checksum is valid. */
    const uint8_t frame[] = {0x02, 0x04, 0x1B, 0x12, 0x34, 0x56, 0x78};

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    /* A pending subscription occupies the memory behind the RX callback array. */
    testSerialMuxProtServer.subscribeToChannel("AAAAAAAAAA", testChannelCallback);

    callbackCalled = false;
    gTestStream.pushToQueue(frame, sizeof(frame));
    testSerialMuxProtServer.process(1U);
    testSerialMuxProtServer.process(2U);

    TEST_ASSERT_FALSE(callbackCalled);
    TEST_ASSERT_EQUAL_INT(0, gTestStream.available());
    TEST_ASSERT_EQUAL_UINT8(0U, testSerialMuxProtServer.getNumberOfRxChannels());

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that subscribing while an earlier subscription is still pending keeps both subscriptions.
 */
static void testSubscribeWhilePending()
{
    SerialMuxProtServer<3U> testSerialMuxProtServer(gTestStream);

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    testSerialMuxProtServer.subscribeToChannel("FIRST", testChannelCallback);
    testSerialMuxProtServer.subscribeToChannel("LATECHAN", testChannelCallback);

    /* Sync */
    pushControlFrame(COMMANDS::SYNC_RSP, 0U, 0U, nullptr);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    /* Only the first subscription is answered. The second one stays pending. */
    pushControlFrame(COMMANDS::SCRB_RSP, 0U, 1U, "FIRST");
    testSerialMuxProtServer.process(2U);
    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.getNumberOfRxChannels());

    /* New subscription with a shorter name than the pending one. */
    testSerialMuxProtServer.subscribeToChannel("NEW", testChannelCallback);

    pushControlFrame(COMMANDS::SCRB_RSP, 0U, 2U, "NEW");
    testSerialMuxProtServer.process(3U);
    TEST_ASSERT_EQUAL_UINT8(2U, testSerialMuxProtServer.getNumberOfRxChannels());

    pushControlFrame(COMMANDS::SCRB_RSP, 0U, 3U, "LATECHAN");
    testSerialMuxProtServer.process(4U);
    TEST_ASSERT_EQUAL_UINT8(3U, testSerialMuxProtServer.getNumberOfRxChannels());

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that a subscription made while synced is requested without waiting for the next heartbeat.
 */
static void testSubscribeWhileSynced()
{
    SerialMuxProtServer<2U> testSerialMuxProtServer(gTestStream);
    uint8_t expectedScrb[MAX_FRAME_LEN] = {0x00, 0x10, 0x53, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 'T', 'E', 'S', 'T'};

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    /* Not synced: the request waits for the sync. */
    testSerialMuxProtServer.subscribeToChannel("EARLY", testChannelCallback);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, controlChannelFrameLength);

    /* Sync and answer the first subscription. */
    pushControlFrame(COMMANDS::SYNC_RSP, 0U, 0U, nullptr);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());
    pushControlFrame(COMMANDS::SCRB_RSP, 0U, 1U, "EARLY");
    testSerialMuxProtServer.process(2U);
    gTestStream.flushOutputBuffer();

    /* Synced: the request is sent by the call. */
    testSerialMuxProtServer.subscribeToChannel("TEST", testChannelCallback);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedScrb, gTestStream.m_outputBuffer, controlChannelFrameLength);

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that a subscription made while synced requests only its own channel
 * and does not repeat the requests of the other pending subscriptions.
 */
static void testSubscribeWhileSyncedRequestsOnlyNewChannel()
{
    SerialMuxProtServer<2U> testSerialMuxProtServer(gTestStream);
    uint8_t expectedScrb[MAX_FRAME_LEN] = {0x00, 0x10, 0x0D, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 'T', 'W', 'O'};

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    /* Sync */
    pushControlFrame(COMMANDS::SYNC_RSP, 0U, 0U, nullptr);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    /* First subscription stays pending, as it is not answered. */
    testSerialMuxProtServer.subscribeToChannel("ONE", testChannelCallback);

    gTestStream.m_writeCount = 0U;
    testSerialMuxProtServer.subscribeToChannel("TWO", testChannelCallback);

    TEST_ASSERT_EQUAL_UINT32(writesPerFrame, gTestStream.m_writeCount);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedScrb, gTestStream.m_outputBuffer, controlChannelFrameLength);

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that a subscription made inside the Synced callback is requested once,
 * and not by the subscription and again by the handling of the SYNC_RSP.
 */
static void testSubscribeInSyncedCallbackRequestsOnce()
{
    SerialMuxProtServer<2U> testSerialMuxProtServer(gTestStream);
    uint8_t expectedScrb[MAX_FRAME_LEN] = {0x00, 0x10, 0xF4, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 'O', 'N', 'E'};

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    testSerialMuxProtServer.setUserData(&testSerialMuxProtServer);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.registerOnSyncedCallback(
        [](void* userData)
        {
            SerialMuxProtServer<2U>* server = static_cast<SerialMuxProtServer<2U>*>(userData);

            gTestStream.m_writeCount = 0U;
            server->subscribeToChannel("ONE", testChannelCallback);
        }));

    /* Sync */
    pushControlFrame(COMMANDS::SYNC_RSP, 0U, 0U, nullptr);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    TEST_ASSERT_EQUAL_UINT32(writesPerFrame, gTestStream.m_writeCount);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedScrb, gTestStream.m_outputBuffer, controlChannelFrameLength);

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that the checksum of a sent frame is the sum of channel, DLC and payload modulo 255.
 */
static void testSendChecksum()
{
    SerialMuxProtServer<3U> testSerialMuxProtServer(gTestStream);
    uint8_t                 syncRsp[MAX_FRAME_LEN] = {0x00, 0x10, 0x11, 0x01};
    const uint8_t           dlcs[3U]               = {1U, 2U, MAX_DATA_LEN};
    /* First payload byte of each round. 253, 252 and 254 give the sums 255, 254 and 256 on channel 1. */
    const uint8_t firstBytes[] = {0x00, 0x01, 0x7F, 0x80, 0xFC, 0xFD, 0xFE, 0xFF};
    /* Added to each following payload byte. 0x00 gives a payload of equal bytes. */
    const uint8_t steps[] = {0x00, 0x01, 0x25, 0xFF};

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.createChannel("ONE", dlcs[0U]));
    TEST_ASSERT_EQUAL_UINT8(2U, testSerialMuxProtServer.createChannel("TWO", dlcs[1U]));
    TEST_ASSERT_EQUAL_UINT8(3U, testSerialMuxProtServer.createChannel("MAX", dlcs[2U]));

    /* Sync */
    gTestStream.pushToQueue(syncRsp, controlChannelFrameLength);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    for (uint8_t channel = 1U; channel <= 3U; channel++)
    {
        const uint8_t dlc = dlcs[channel - 1U];

        for (size_t firstIdx = 0U; firstIdx < sizeof(firstBytes); firstIdx++)
        {
            for (size_t stepIdx = 0U; stepIdx < sizeof(steps); stepIdx++)
            {
                uint8_t  payload[MAX_DATA_LEN];
                uint8_t  expectedFrame[MAX_FRAME_LEN];
                uint32_t sum = static_cast<uint32_t>(channel) + dlc;

                for (uint8_t idx = 0U; idx < dlc; idx++)
                {
                    payload[idx] = static_cast<uint8_t>(firstBytes[firstIdx] + (idx * steps[stepIdx]));
                    sum += payload[idx];
                    expectedFrame[HEADER_LEN + idx] = payload[idx];
                }

                expectedFrame[0U] = channel;
                expectedFrame[1U] = dlc;
                expectedFrame[2U] = static_cast<uint8_t>(sum % 255U);

                gTestStream.flushOutputBuffer();
                TEST_ASSERT_TRUE(testSerialMuxProtServer.sendData(channel, payload, dlc));
                TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedFrame, gTestStream.m_outputBuffer, HEADER_LEN + dlc);
            }
        }
    }

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test the write calls of a sent frame: one write with the complete frame,
 * or the header and the payload in separate writes if SMP_SEND_HEADER_SEPARATELY is enabled.
 */
static void testSendWriteCalls()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    uint8_t                 syncRsp[MAX_FRAME_LEN]       = {0x00, 0x10, 0x11, 0x01};
    uint8_t                 expectedFrame[MAX_FRAME_LEN] = {0x01, 0x04, 0x1A, 0x12, 0x34, 0x56, 0x78};

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.createChannel("TEST", sizeof(testPayload)));

    /* Sync */
    gTestStream.pushToQueue(syncRsp, controlChannelFrameLength);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    gTestStream.flushOutputBuffer();
    gTestStream.resetWriteLog();
    TEST_ASSERT_TRUE(testSerialMuxProtServer.sendData("TEST", testPayload, sizeof(testPayload)));

#if (0U != SMP_SEND_HEADER_SEPARATELY)
    TEST_ASSERT_EQUAL_UINT32(2U, gTestStream.m_writeCount);
    TEST_ASSERT_EQUAL_UINT32(HEADER_LEN, gTestStream.m_writeLengths[0U]);
    TEST_ASSERT_EQUAL_UINT32(sizeof(testPayload), gTestStream.m_writeLengths[1U]);
#else
    TEST_ASSERT_EQUAL_UINT32(1U, gTestStream.m_writeCount);
    TEST_ASSERT_EQUAL_UINT32(HEADER_LEN + sizeof(testPayload), gTestStream.m_writeLengths[0U]);
#endif /* (0U != SMP_SEND_HEADER_SEPARATELY) */

    /* The bytes on the stream are the same in both cases. */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedFrame, gTestStream.m_outputBuffer, HEADER_LEN + sizeof(testPayload));

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
    gTestStream.resetWriteLog();
}

/**
 * Test that a frame is reported as not sent if a write to the stream fails.
 */
static void testSendFailedWrite()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    uint8_t                 syncRsp[MAX_FRAME_LEN] = {0x00, 0x10, 0x11, 0x01};

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();

    TEST_ASSERT_EQUAL_UINT8(1U, testSerialMuxProtServer.createChannel("TEST", sizeof(testPayload)));

    /* Sync */
    gTestStream.pushToQueue(syncRsp, controlChannelFrameLength);
    testSerialMuxProtServer.process(1U);
    TEST_ASSERT_TRUE(testSerialMuxProtServer.isSynced());

    /* The first write fails. Nothing else is written. */
    gTestStream.flushOutputBuffer();
    gTestStream.resetWriteLog();
    gTestStream.m_failingWrite = 1U;
    TEST_ASSERT_FALSE(testSerialMuxProtServer.sendData("TEST", testPayload, sizeof(testPayload)));
    TEST_ASSERT_EQUAL_UINT32(1U, gTestStream.m_writeCount);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(emptyOutputBuffer, gTestStream.m_outputBuffer, MAX_FRAME_LEN);

#if (0U != SMP_SEND_HEADER_SEPARATELY)
    /* The header is written, the write of the payload fails. */
    gTestStream.flushOutputBuffer();
    gTestStream.resetWriteLog();
    gTestStream.m_failingWrite = 2U;
    TEST_ASSERT_FALSE(testSerialMuxProtServer.sendData("TEST", testPayload, sizeof(testPayload)));
    TEST_ASSERT_EQUAL_UINT32(2U, gTestStream.m_writeCount);
#endif /* (0U != SMP_SEND_HEADER_SEPARATELY) */

    /* The following frame is sent. */
    gTestStream.flushOutputBuffer();
    gTestStream.resetWriteLog();
    TEST_ASSERT_TRUE(testSerialMuxProtServer.sendData("TEST", testPayload, sizeof(testPayload)));

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
    gTestStream.resetWriteLog();
}

/**
 * Process the server once and expect it to answer the syncFrame with the syncRspFrame.
 *
 * @param[in] server    Server under test.
 * @param[in] timestamp Timestamp of the process call.
 * @param[in] message   Message of a failed expectation.
 */
static void processAndExpectSyncRsp(SerialMuxProtServer<1U>& server, uint32_t timestamp, const char* message)
{
    gTestStream.flushOutputBuffer();
    server.process(timestamp);
    TEST_ASSERT_EQUAL_UINT8_ARRAY_MESSAGE(syncRspFrame, gTestStream.m_outputBuffer, controlChannelFrameLength, message);
}

/**
 * Test that a frame is received, however many process calls lie between its header and its payload.
 * All calls use the same timestamp.
 */
static void testRxFrameSplitAfterHeader()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);

    gTestStream.flushInputBuffer();

    gTestStream.pushToQueue(syncFrame, HEADER_LEN);

    for (uint8_t call = 0U; call < 100U; call++)
    {
        testSerialMuxProtServer.process(10U);
    }

    gTestStream.pushToQueue(&syncFrame[HEADER_LEN], controlChannelFrameLength - HEADER_LEN);
    processAndExpectSyncRsp(testSerialMuxProtServer, 10U, "payload after 100 calls");

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that a frame is received if it reaches the stream in two pieces, split at any position.
 */
static void testRxFrameSplitAtEveryPosition()
{
    for (uint8_t split = 1U; split < controlChannelFrameLength; split++)
    {
        SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
        char                    message[32U];

        snprintf(message, sizeof(message), "split after %u bytes", static_cast<unsigned int>(split));

        gTestStream.flushInputBuffer();

        gTestStream.pushToQueue(syncFrame, split);

        for (uint8_t call = 0U; call < 100U; call++)
        {
            testSerialMuxProtServer.process(10U);
        }

        gTestStream.pushToQueue(&syncFrame[split], controlChannelFrameLength - split);
        processAndExpectSyncRsp(testSerialMuxProtServer, 11U, message);
    }

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that an incomplete payload is kept below the timeout and discarded at the timeout.
 */
static void testRxIncompletePayloadIsDiscardedAfterTimeout()
{
    const uint8_t firstBytes = 10U;

    /*
     * Case: The rest of the frame arrives 1 ms before the timeout.
     */
    {
        SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);

        gTestStream.flushInputBuffer();

        gTestStream.pushToQueue(syncFrame, firstBytes);
        testSerialMuxProtServer.process(10U);
        testSerialMuxProtServer.process(10U + SMP_RX_FRAME_TIMEOUT - 1U);

        gTestStream.pushToQueue(&syncFrame[firstBytes], controlChannelFrameLength - firstBytes);
        processAndExpectSyncRsp(testSerialMuxProtServer, 10U + SMP_RX_FRAME_TIMEOUT - 1U, "kept below the timeout");
    }

    /*
     * Case: The frame is still incomplete at the timeout. The next frame is received.
     */
    {
        SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);

        gTestStream.flushInputBuffer();

        gTestStream.pushToQueue(syncFrame, firstBytes);
        testSerialMuxProtServer.process(10U);
        testSerialMuxProtServer.process(10U + SMP_RX_FRAME_TIMEOUT);

        gTestStream.pushToQueue(syncFrame, controlChannelFrameLength);
        processAndExpectSyncRsp(testSerialMuxProtServer, 11U + SMP_RX_FRAME_TIMEOUT, "discarded at the timeout");
    }

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that stale bytes, which are less than a header, are discarded at the timeout.
 */
static void testRxPartialHeaderIsDiscardedAfterTimeout()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    const uint8_t           staleBytes[2U] = {0x00, 0x10};

    gTestStream.flushInputBuffer();

    gTestStream.pushToQueue(staleBytes, sizeof(staleBytes));
    testSerialMuxProtServer.process(10U);
    testSerialMuxProtServer.process(10U + SMP_RX_FRAME_TIMEOUT);

    gTestStream.pushToQueue(syncFrame, controlChannelFrameLength);
    processAndExpectSyncRsp(testSerialMuxProtServer, 11U + SMP_RX_FRAME_TIMEOUT, "frame after stale bytes");

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that the timeout starts with the first byte of a frame and is not restarted by its following bytes.
 */
static void testRxTimeoutStartsWithFirstByte()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);
    const uint8_t           laterBytes = 5U;

    gTestStream.flushInputBuffer();

    /* First bytes at 10 ms. */
    gTestStream.pushToQueue(syncFrame, HEADER_LEN);
    testSerialMuxProtServer.process(10U);

    /* More bytes at 60 ms. The frame is still incomplete. */
    gTestStream.pushToQueue(&syncFrame[HEADER_LEN], laterBytes);
    testSerialMuxProtServer.process(60U);

    /* The timeout counts from 10 ms. */
    testSerialMuxProtServer.process(10U + SMP_RX_FRAME_TIMEOUT);

    gTestStream.pushToQueue(syncFrame, controlChannelFrameLength);
    processAndExpectSyncRsp(testSerialMuxProtServer, 11U + SMP_RX_FRAME_TIMEOUT, "discarded by the first byte");

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that a frame, whose bytes have arrived, is received even if process is called less often than the timeout.
 */
static void testRxAvailableBytesAreReadBeforeTimeout()
{
    SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);

    gTestStream.flushInputBuffer();

    gTestStream.pushToQueue(syncFrame, HEADER_LEN);
    testSerialMuxProtServer.process(10U);

    gTestStream.pushToQueue(&syncFrame[HEADER_LEN], controlChannelFrameLength - HEADER_LEN);
    processAndExpectSyncRsp(testSerialMuxProtServer, 10U + (5U * SMP_RX_FRAME_TIMEOUT), "call after the timeout");

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}

/**
 * Test that the timeout is not affected by the wrap of the timestamp.
 */
static void testRxTimeoutAcrossTimestampWrap()
{
    const uint32_t start      = UINT32_MAX - 5U;
    const uint8_t  firstBytes = 10U;

    /*
     * Case: The frame is completed after the wrap, within the timeout.
     */
    {
        SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);

        gTestStream.flushInputBuffer();

        gTestStream.pushToQueue(syncFrame, HEADER_LEN);
        testSerialMuxProtServer.process(start);

        /* A call after the wrap, without new bytes, keeps the frame. */
        testSerialMuxProtServer.process(start + 10U);

        gTestStream.pushToQueue(&syncFrame[HEADER_LEN], controlChannelFrameLength - HEADER_LEN);
        processAndExpectSyncRsp(testSerialMuxProtServer, start + 11U, "received across the wrap");
    }

    /*
     * Case: The frame is still incomplete at the timeout, which lies after the wrap.
     */
    {
        SerialMuxProtServer<1U> testSerialMuxProtServer(gTestStream);

        gTestStream.flushInputBuffer();

        gTestStream.pushToQueue(syncFrame, firstBytes);
        testSerialMuxProtServer.process(start);
        testSerialMuxProtServer.process(start + SMP_RX_FRAME_TIMEOUT);

        gTestStream.pushToQueue(syncFrame, controlChannelFrameLength);
        processAndExpectSyncRsp(testSerialMuxProtServer, start + SMP_RX_FRAME_TIMEOUT + 1U, "discarded after the wrap");
    }

    gTestStream.flushInputBuffer();
    gTestStream.flushOutputBuffer();
}
