/* MIT License
 *
 * Copyright (c) 2023 - 2027 Gabryel Reyes <gabryelrdiaz@gmail.com>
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
 * @brief  Serial Multiplexer Protocol (SerialMuxProt) Server
 * @author Gabryel Reyes <gabryelrdiaz@gmail.com>
 *
 * @{
 */

#ifndef SERIALMUXPROT_SERVER_H
#define SERIALMUXPROT_SERVER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/

#include <SerialMuxProtCommon.hpp>
#include <Stream.h>
#include <string.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Class for the SerialMuxProt Server.
 * @tparam tMaxChannels Maximum number of channels
 */
template<uint8_t tMaxChannels>
class SerialMuxProtServer
{
public:
    /**
     * Construct the SerialMuxProt Server.
     *
     * @param[in] stream Stream for input and output of data.
     * @note The Stream is given as parameter to the constructor. This means, it cannot be used for other purposes.
     */
    SerialMuxProtServer(Stream& stream) : SerialMuxProtServer(stream, nullptr)
    {
    }

    /**
     * Construct the SerialMuxProt Server.
     *
     * @param[in] stream Stream for input and output of data.
     * @note The Stream is given as parameter to the constructor. This means, it cannot be used for other purposes.
     * @param[in] userData User object to be passed to the callbacks.
     */
    SerialMuxProtServer(Stream& stream, void* userData) :
        m_rxCallbacks{nullptr},
        m_isSynced(false),
        m_lastSyncCommand(0U),
        m_lastSyncResponse(0U),
        m_stream(stream),
        m_receiveFrame(),
        m_receivedBytes(0U),
        m_rxStartTimestamp(0U),
        m_numberOfTxChannels(0U),
        m_numberOfRxChannels(0U),
        m_numberOfPendingChannels(0U),
        m_userData(userData),
        m_onSynced(nullptr),
        m_onDeSynced(nullptr),
        m_isSyncNotificationActive(false)
    {
    }

    /**
     * Destroy the SerialMuxProt Server.
     */
    ~SerialMuxProtServer()
    {
    }

    /**
     * Manage the Server functions.
     * Call this function cyclic.
     * @param[in] currentTimestamp Time in milliseconds.
     */
    void process(const uint32_t currentTimestamp)
    {
        /* Periodic Heartbeat */
        heartbeat(currentTimestamp);

        /* Process RX data */
        processRxData(currentTimestamp);
    }

    /**
     * Send a frame with the selected bytes.
     * @param[in] channelNumber Channel to send frame to.
     * @param[in] payload Byte buffer to be sent.
     * @param[in] payloadSize Amount of bytes to send.
     * @returns If payload succesfully sent, returns true. Otherwise, false.
     */
    bool sendData(uint8_t channelNumber, const void* payload, uint8_t payloadSize) const
    {
        bool isSent = false;

        if ((CONTROL_CHANNEL_NUMBER != channelNumber) && (nullptr != payload) && (true == m_isSynced))
        {
            isSent = send(channelNumber, payload, payloadSize);
        }

        return isSent;
    }

    /**
     * Send a frame with the selected bytes.
     * @param[in] channelName Channel to send frame to.
     * @param[in] payload Byte buffer to be sent.
     * @param[in] payloadSize Amount of bytes to send.
     * @returns If payload succesfully sent, returns true. Otherwise, false.
     */
    bool sendData(const char* channelName, const uint8_t* payload, uint8_t payloadSize) const
    {
        bool isSent = false;

        if (nullptr != channelName)
        {
            isSent = sendData(getTxChannelNumber(channelName), payload, payloadSize);
        }

        return isSent;
    }

    /**
     * Get Number of a TX channel by its name.
     * @param[in] channelName Name of Channel
     * @returns Number of the Channel, or 0 if not channel with the name is present.
     */
    uint8_t getTxChannelNumber(const char* channelName) const
    {
        uint8_t idx = tMaxChannels;

        /* An empty name would match every unused channel. */
        if ((nullptr != channelName) && ('\0' != channelName[0U]))
        {
            for (idx = 0U; idx < tMaxChannels; idx++)
            {
                if (0U == strncmp(channelName, m_txChannels[idx].m_name, CHANNEL_NAME_MAX_LEN))
                {
                    break;
                }
            }
        }

        return (idx == tMaxChannels) ? 0U : (idx + 1U);
    }

    /**
     * Creates a new TX Channel on the server.
     * @param[in] channelName Name of the channel.
     * It will not be checked if the name already exists.
     * @param[in] dlc Length of the payload of this channel.
     * @returns The channel number if succesfully created, or 0 if not able to create new channel.
     */
    uint8_t createChannel(const char* channelName, uint8_t dlc)
    {
        /* Using strnlen in case the name is not null-terminated. */
        uint8_t nameLength = strnlen(channelName, CHANNEL_NAME_MAX_LEN);
        uint8_t idx        = 0U;

        if ((nullptr != channelName) && (0U != nameLength) && (MAX_DATA_LEN >= dlc) && (0U != dlc) &&
            (tMaxChannels > m_numberOfTxChannels))
        {
            /*
             * Number of TX Channels corresponds to idx in TX Channel Array
             * as these are ordered and Channels cannot be deleted.
             */
            memcpy(m_txChannels[m_numberOfTxChannels].m_name, channelName, nameLength);
            m_txChannels[m_numberOfTxChannels].m_dlc = dlc;

            /* Increase Channel Counter. */
            m_numberOfTxChannels++;

            /* Provide Channel Number. Could be summarized with operation above. */
            idx = m_numberOfTxChannels;
        }

        return idx;
    }

    /**
     * Suscribe to a Channel to receive the incoming data.
     * If the server is synced, the subscription request is written to the stream by this call.
     * If writing fails, the server is no longer synced and the DeSynced callback is called from this call.
     * Otherwise, and in case of a failure, the request is sent with the next SYNC_RSP.
     * Call it from the same context as process().
     * @param[in] channelName Name of the Channel to suscribe to.
     * @param[in] callback Callback to return the incoming data.
     */
    void subscribeToChannel(const char* channelName, ChannelCallback callback)
    {
        if ((nullptr != channelName) && (nullptr != callback) && (tMaxChannels > m_numberOfPendingChannels))
        {
            /* Save Name and Callback for channel creation after response */
            /* Using strnlen in case the name is not null-terminated. */
            uint8_t nameLength = strnlen(channelName, CHANNEL_NAME_MAX_LEN);

            /*
             * Pending Channels are answered in any order, so the Pending Channel Array may have gaps.
             * The first free entry is used.
             */
            for (uint8_t idx = 0U; idx < tMaxChannels; idx++)
            {
                if (nullptr == m_pendingSuscribeChannels[idx].m_callback)
                {
                    /* Remove the name of a previous subscription. */
                    memset(m_pendingSuscribeChannels[idx].m_name, 0, CHANNEL_NAME_MAX_LEN);
                    memcpy(m_pendingSuscribeChannels[idx].m_name, channelName, nameLength);
                    m_pendingSuscribeChannels[idx].m_callback = callback;

                    /* Increase Channel Counter. */
                    m_numberOfPendingChannels++;

                    /* If synced, the subscription is requested now instead of with the next SYNC_RSP. */
                    if ((true == m_isSynced) && (false == m_isSyncNotificationActive) &&
                        (false == requestSubscription(m_pendingSuscribeChannels[idx])))
                    {
                        /* Out-of-Sync on failed send. */
                        setSyncedState(false);
                    }

                    break;
                }
            }
        }
    }

    /**
     * Returns current Sync state of the SerialMuxProt Server.
     */
    bool isSynced()
    {
        return m_isSynced;
    }

    /**
     * Get the number of configured TX channels.
     * @returns Number of configured Data Channels. The Command Channel is ignored here.
     */
    uint8_t getNumberOfTxChannels()
    {
        return m_numberOfTxChannels;
    }

    /**
     * Get the number of configured RX channels.
     * @returns Number of configured Data Channels. The Command Channel is ignored here.
     */
    uint8_t getNumberOfRxChannels()
    {
        return m_numberOfRxChannels;
    }

    /**
     * Register a callback for the On-Synced event.
     * The callback will be called when the client is synced to the server.
     *
     * @param[in] callback Callback to be registered.
     *
     * @returns true if the callback was registered, false otherwise.
     */
    bool registerOnSyncedCallback(EventCallback callback)
    {
        bool registered = false;

        if (nullptr != callback)
        {
            m_onSynced = callback;
            registered = true;
        }

        return registered;
    }

    /**
     * Register a callback for the On-DeSynced event.
     * The callback will be called when the client is desynced from the server.
     *
     * @param[in] callback Callback to be registered.
     *
     * @returns true if the callback was registered, false otherwise.
     */
    bool registerOnDeSyncedCallback(EventCallback callback)
    {
        bool registered = false;

        if (nullptr != callback)
        {
            m_onDeSynced = callback;
            registered   = true;
        }

        return registered;
    }

    /**
     * Set user data to be passed to the callbacks.
     *
     * @param[in] userData User data to be passed to the callbacks.
     */
    void setUserData(void* userData)
    {
        m_userData = userData;
    }

private:
    /**
     * Control Channel Command: SYNC
     * @param[in] rcvTimestamp Incoming Timestamp from client.
     */
    void cmdSYNC(const uint32_t rcvTimestamp)
    {
        ControlChannelPayload output;
        output.commandByte = COMMANDS::SYNC_RSP;
        output.timestamp   = rcvTimestamp;

        /* Ignore return as SYNC_RSP can fail */
        (void)send(CONTROL_CHANNEL_NUMBER, &output, sizeof(ControlChannelPayload));
    }

    /**
     * Control Channel Command: SYNC_RSP
     * @param[in] rcvTimestamp Incoming Timestamp from client.
     */
    void cmdSYNC_RSP(const uint32_t rcvTimestamp)
    {
        /* Check Timestamp with m_lastSyncCommand */
        if (rcvTimestamp == m_lastSyncCommand)
        {
            m_lastSyncResponse = m_lastSyncCommand;

            /* A subscription made in the Synced callback is requested once, with the pending subscriptions. */
            m_isSyncNotificationActive = true;
            setSyncedState(true);
            m_isSyncNotificationActive = false;

            /* Manage Pending Subscriptions. */
            managePendingSubscriptions();
        }
        else
        {
            setSyncedState(false);
        }
    }

    /**
     * Control Channel Command: SCRB
     * @param[in] channelName Incoming Channel Name
     */
    void cmdSCRB(const char* channelName)
    {
        ControlChannelPayload output;
        output.commandByte   = COMMANDS::SCRB_RSP;
        output.channelNumber = getTxChannelNumber(channelName);

        /* Using strnlen in case the name is not null-terminated. */
        uint8_t nameLength = strnlen(channelName, CHANNEL_NAME_MAX_LEN);

        /* Name is always sent back. */
        memcpy(output.channelName, channelName, nameLength);

        if (false == send(CONTROL_CHANNEL_NUMBER, &output, sizeof(ControlChannelPayload)))
        {
            /* Fall out of sync if failed to send. */
            setSyncedState(false);
        }
    }

    /**
     * Control Channel Command: SCRB_RSP
     * @param[in] channelName Incoming Channel Name
     * @param[in] channelNumber Incoming Channel Number
     */
    void cmdSCRB_RSP(const char* channelName, const uint8_t channelNumber)
    {
        if ((tMaxChannels >= channelNumber) && (0U != channelNumber) && (nullptr != channelName) &&
            (0U < m_numberOfPendingChannels))
        {
            for (uint8_t idx = 0; idx < tMaxChannels; idx++)
            {
                /* Check if a SCRB is pending. */
                if (nullptr != m_pendingSuscribeChannels[idx].m_callback)
                {
                    /* Check if its the correct channel. */
                    if (0U == strncmp(channelName, m_pendingSuscribeChannels[idx].m_name, CHANNEL_NAME_MAX_LEN))
                    {
                        /* Channel is found in the Server. */
                        uint8_t channelArrayIndex = (channelNumber - 1U);

                        /* Channel is empty. Increase Counter*/
                        if (nullptr == m_rxCallbacks[channelArrayIndex])
                        {
                            /* Increase RX Channel Counter. */
                            m_numberOfRxChannels++;
                        }

                        m_rxCallbacks[channelArrayIndex] = m_pendingSuscribeChannels[idx].m_callback;

                        /* Channel is no longer pending. */
                        m_pendingSuscribeChannels[idx].m_callback = nullptr;

                        /* Decrease Pending Channel Counter. */
                        m_numberOfPendingChannels--;
                        break;
                    }
                }
            }
        }
    }

    /**
     * Callback for the Control Channel
     * @param[in] payload Payload of received frame.
     * @param[in] payloadSize Length of Payload
     */
    void callbackControlChannel(const uint8_t* payload, const uint8_t payloadSize)
    {
        if ((nullptr != payload) && (CONTROL_CHANNEL_PAYLOAD_LENGTH == payloadSize))
        {
            const ControlChannelPayload* parsedPayload = reinterpret_cast<const ControlChannelPayload*>(payload);

            switch (parsedPayload->commandByte)
            {
            case COMMANDS::SYNC:
                cmdSYNC(parsedPayload->timestamp);
                break;

            case COMMANDS::SYNC_RSP:
                cmdSYNC_RSP(parsedPayload->timestamp);
                break;

            case COMMANDS::SCRB:
                cmdSCRB(parsedPayload->channelName);
                break;

            case COMMANDS::SCRB_RSP:
                cmdSCRB_RSP(parsedPayload->channelName, parsedPayload->channelNumber);
                break;

            default:
                break;
            }
        }
    }

    /**
     * Receive and process RX Data.
     * The available bytes of the current frame are read. A frame, which is still incomplete
     * SMP_RX_FRAME_TIMEOUT milliseconds after its first byte was read, is discarded.
     * @param[in] currentTimestamp Time in milliseconds.
     */
    void processRxData(const uint32_t currentTimestamp)
    {
        uint8_t dlc = 0U;

        if (HEADER_LEN > m_receivedBytes)
        {
            /* Header must be read. */
            readAvailableBytes(static_cast<uint8_t>(HEADER_LEN - m_receivedBytes), currentTimestamp);

            if (HEADER_LEN == m_receivedBytes)
            {
                /* Header has been read. Get DLC of Rx Channel using Header. */
                dlc = m_receiveFrame.fields.header.headerFields.m_dlc;

                /* DLC = 0 means that the channel does not exist. A DLC above the maximum cannot be received. */
                if ((0U == dlc) || (MAX_DATA_LEN < dlc))
                {
                    /* Invalid header. Delete Frame. */
                    dlc = 0U;
                    clearLocalRxBuffers();
                }
                else
                {
                    readAvailableBytes(dlc, currentTimestamp);
                }
            }
        }
        else
        {
            /* Header has been read in a previous call. Its DLC is valid. */
            dlc = m_receiveFrame.fields.header.headerFields.m_dlc;
            readAvailableBytes(static_cast<uint8_t>(dlc - (m_receivedBytes - HEADER_LEN)), currentTimestamp);
        }

        if ((0U != dlc) && ((HEADER_LEN + dlc) == m_receivedBytes))
        {
            /* Frame has been received. */
            if (true == isFrameValid(m_receiveFrame))
            {
                uint8_t channelNumber     = m_receiveFrame.fields.header.headerFields.m_channel;
                uint8_t channelArrayIndex = (channelNumber - 1U);

                /* Differenciate between Control and Data Channels. */
                if (CONTROL_CHANNEL_NUMBER == channelNumber)
                {
                    callbackControlChannel(m_receiveFrame.fields.payload.m_data, CONTROL_CHANNEL_PAYLOAD_LENGTH);
                }
                else if (tMaxChannels < channelNumber)
                {
                    /* Channel number is out of range. Frame is ignored. */
                    ;
                }
                else if (nullptr != m_rxCallbacks[channelArrayIndex])
                {
                    /* Callback */
                    m_rxCallbacks[channelArrayIndex](m_receiveFrame.fields.payload.m_data, dlc, m_userData);
                }
            }

            /* Frame received. Cleaning! */
            clearLocalRxBuffers();
        }
        else if ((0U < m_receivedBytes) && ((currentTimestamp - m_rxStartTimestamp) >= SMP_RX_FRAME_TIMEOUT))
        {
            /* Incomplete frame timed out. Delete Frame. */
            clearLocalRxBuffers();
        }
        else
        {
            /* Nothing to do. */
            ;
        }
    }

    /**
     * Read bytes of the current frame, as far as they are available.
     * The timestamp of the call, which reads the first byte of a frame, is stored for the timeout.
     * @param[in] expectedBytes Number of bytes, which the current part of the frame still needs.
     * @param[in] currentTimestamp Time in milliseconds.
     */
    void readAvailableBytes(const uint8_t expectedBytes, const uint32_t currentTimestamp)
    {
        const int availableBytes = m_stream.available();

        if ((0U < expectedBytes) && (0 < availableBytes))
        {
            size_t bytesToRead = expectedBytes;
            size_t readBytes   = 0U;

            /* The stream is never asked for more bytes than it has available. */
            if (availableBytes < static_cast<int>(expectedBytes))
            {
                bytesToRead = static_cast<size_t>(availableBytes);
            }

            readBytes = m_stream.readBytes(&m_receiveFrame.raw[m_receivedBytes], bytesToRead);

            if ((0U == m_receivedBytes) && (0U < readBytes))
            {
                m_rxStartTimestamp = currentTimestamp;
            }

            m_receivedBytes += static_cast<uint8_t>(readBytes);
        }
    }

    /**
     * Clear RX Buffer.
     */
    void clearLocalRxBuffers()
    {
        m_receivedBytes = 0U;
    }

    /**
     * Periodic heartbeat.
     * Sends SYNC Command depending on the current Sync state.
     * @param[in] currentTimestamp Time in milliseconds.
     */
    void heartbeat(const uint32_t currentTimestamp)
    {
        uint32_t heartbeatPeriod = HEATBEAT_PERIOD_UNSYNCED;

        if (true == m_isSynced)
        {
            heartbeatPeriod = HEATBEAT_PERIOD_SYNCED;
        }

        if ((currentTimestamp - m_lastSyncCommand) >= heartbeatPeriod)
        {
            /* Timeout. */
            if (m_lastSyncCommand != m_lastSyncResponse)
            {
                setSyncedState(false);
            }

            /* Send SYNC Command. */
            ControlChannelPayload payload;
            payload.commandByte = COMMANDS::SYNC;
            payload.timestamp   = currentTimestamp;

            if (true == send(CONTROL_CHANNEL_NUMBER, &payload, sizeof(ControlChannelPayload)))
            {
                m_lastSyncCommand = currentTimestamp;
            }
        }
    }

    /**
     * Subscribe to any pending Channels if synced to server.
     */
    void managePendingSubscriptions()
    {
        if ((true == m_isSynced) && (0U < m_numberOfPendingChannels))
        {
            for (uint8_t idx = 0; idx < tMaxChannels; idx++)
            {
                if (nullptr != m_pendingSuscribeChannels[idx].m_callback)
                {
                    /* Suscribe to channel. */
                    if (false == requestSubscription(m_pendingSuscribeChannels[idx]))
                    {
                        /* Out-of-Sync on failed send. */
                        setSyncedState(false);
                        break;
                    }
                }
            }
        }
    }

    /**
     * Send the SCRB command for a pending channel.
     * @param[in] pendingChannel Pending channel to subscribe to.
     * @returns If the command was succesfully sent, returns true. Otherwise, false.
     */
    bool requestSubscription(const Channel& pendingChannel) const
    {
        /* Using strnlen in case the name is not null-terminated. */
        uint8_t               nameLength = strnlen(pendingChannel.m_name, CHANNEL_NAME_MAX_LEN);
        ControlChannelPayload output;

        output.commandByte = COMMANDS::SCRB;
        memcpy(output.channelName, pendingChannel.m_name, nameLength);

        return send(CONTROL_CHANNEL_NUMBER, &output, sizeof(ControlChannelPayload));
    }

    /**
     * Send a frame with the selected bytes.
     * @param[in] channelNumber Channel to send frame to.
     * @param[in] payload Byte buffer to be sent.
     * @param[in] payloadSize Amount of bytes to send.
     * @returns If payload succesfully sent, returns true. Otherwise, false.
     */
    bool send(uint8_t channelNumber, const void* payload, uint8_t payloadSize) const
    {
        bool    frameSent  = false;
        uint8_t channelDLC = getTxChannelDLC(channelNumber);

        if ((nullptr != payload) && (channelDLC == payloadSize) &&
            (true == m_isSynced || (CONTROL_CHANNEL_NUMBER == channelNumber)))
        {
            const uint8_t* data = static_cast<const uint8_t*>(payload);

            /* The sum fits in 16 bit: 255 (channel) + 255 (DLC) + 255 * 255 (payload) = 65535. */
            uint16_t sum = static_cast<uint16_t>(channelNumber) + static_cast<uint16_t>(channelDLC);

#if (0U != SMP_SEND_HEADER_SEPARATELY)

            /* Only the header. The payload is written from the buffer of the application. */
            Frame::_Fields::_Header header;

            for (uint8_t idx = 0U; idx < channelDLC; ++idx)
            {
                sum += data[idx];
            }

            header.headerFields.m_channel  = channelNumber;
            header.headerFields.m_dlc      = channelDLC;
            header.headerFields.m_checksum = reduceChecksum(sum);

            /* The payload is not written, if the stream did not take the header. */
            if (HEADER_LEN == m_stream.write(header.rawHeader, HEADER_LEN))
            {
                if ((0U == channelDLC) || (channelDLC == m_stream.write(data, channelDLC)))
                {
                    frameSent = true;
                }
            }

#else /* (0U != SMP_SEND_HEADER_SEPARATELY) */

            const uint8_t frameLength = HEADER_LEN + channelDLC;

            /* Only the fields of the frame. A Frame is cleared completely by its default initializer. */
            Frame::_Fields newFrame;

            static_assert(MAX_FRAME_LEN == sizeof(newFrame), "The frame fields must be packed.");

            /* Copy the payload and sum it up for the checksum in one pass. */
            for (uint8_t idx = 0U; idx < channelDLC; ++idx)
            {
                newFrame.payload.m_data[idx] = data[idx];
                sum += data[idx];
            }

            newFrame.header.headerFields.m_channel  = channelNumber;
            newFrame.header.headerFields.m_dlc      = channelDLC;
            newFrame.header.headerFields.m_checksum = reduceChecksum(sum);

            if (frameLength == m_stream.write(reinterpret_cast<const uint8_t*>(&newFrame), frameLength))
            {
                frameSent = true;
            }

#endif /* (0U != SMP_SEND_HEADER_SEPARATELY) */
        }

        return frameSent;
    }

    /**
     * Reduce the sum of the channel, the DLC and the payload bytes to the checksum of the frame.
     * The result is equal to (sum % UINT8_MAX). It is calculated without a division,
     * which is slow on targets without a hardware divider.
     * @param[in] sum Sum of the bytes.
     * @returns checksum value
     */
    uint8_t reduceChecksum(uint16_t sum) const
    {
        /* 256 is congruent to 1 modulo 255, so the high byte is added to the low byte. */
        uint16_t reduced = static_cast<uint16_t>((sum & 0x00FFU) + (sum >> 8U));

        /* The first step gives up to 510, the second one up to 255. */
        reduced = static_cast<uint16_t>((reduced & 0x00FFU) + (reduced >> 8U));

        return (UINT8_MAX == reduced) ? 0U : static_cast<uint8_t>(reduced);
    }

    /**
     * Check if a Frame is valid using its checksum.
     * @param[in] frame Frame to be checked.
     * @returns true if the Frame's checksum is correct.
     */
    bool isFrameValid(const Frame& frame)
    {
        /* Frame is valid when both checksums are the same. */
        return (checksum(frame) == frame.fields.header.headerFields.m_checksum);
    }

    /**
     * Get the Payload Length of a TX channel
     * @param[in] channel Channel number to check
     * @returns DLC of the channel, or 0 if channel is not found.
     */
    uint8_t getTxChannelDLC(uint8_t channel) const
    {
        uint8_t channelDLC = 0U;

        if (CONTROL_CHANNEL_NUMBER == channel)
        {
            channelDLC = CONTROL_CHANNEL_PAYLOAD_LENGTH;
        }
        else if (tMaxChannels >= channel)
        {
            uint8_t channelIdx = channel - 1U;
            channelDLC         = m_txChannels[channelIdx].m_dlc;
        }
        else
        {
            /* Invalid channel, nothing to do. */
            ;
        }

        return channelDLC;
    }

    /**
     * Performs the checksum of a Frame.
     * @param[in] frame Frame to calculate checksum
     * @returns checksum value
     */
    uint8_t checksum(const Frame& frame) const
    {
        uint32_t sum = frame.fields.header.headerFields.m_channel;
        sum += frame.fields.header.headerFields.m_dlc;

        for (size_t idx = 0U; idx < frame.fields.header.headerFields.m_dlc; idx++)
        {
            sum += frame.fields.payload.m_data[idx];
        }

        return (sum % UINT8_MAX);
    }

    /**
     * Change the current sync state.
     * The event callbacks are called if the state changes.
     *
     * @param[in] isSynced New sync state.
     */
    void setSyncedState(bool isSynced)
    {
        const bool hasChanged = (m_isSynced != isSynced);

        /* Set new synced state. */
        m_isSynced = isSynced;

        /* Notify the user is callback is registered. Only a change of the state is an event. */
        if (false == hasChanged)
        {
            /* Nothing to notify. */
            ;
        }
        else if (true == m_isSynced)
        {
            if (nullptr != m_onSynced)
            {
                m_onSynced(m_userData);
            }
        }
        else
        {
            if (nullptr != m_onDeSynced)
            {
                m_onDeSynced(m_userData);
            }
        }
    }

private:
    /**
     * Array of tx Data Channels.
     * Server publishes to these channels.
     */
    Channel m_txChannels[tMaxChannels];

    /**
     * Array of rx channel Callbacks.
     * Server is subscribed to these channels.
     */
    ChannelCallback m_rxCallbacks[tMaxChannels];

    /**
     * Array of pending rx Data Channels.
     * Server subscribes to these channels but no response has been received.
     */
    Channel m_pendingSuscribeChannels[tMaxChannels];

    /**
     * Current Sync state.
     */
    bool m_isSynced;

    /**
     * Last Heartbeat timestamp.
     */
    uint32_t m_lastSyncCommand;

    /**
     * Last sync response timestamp.
     */
    uint32_t m_lastSyncResponse;

    /**
     * Stream for input and output of data.
     */
    Stream& m_stream;

    /**
     * Frame buffer for received Bytes.
     * Allows direct access to Frame Fields once bytes are in the raw buffer.
     */
    Frame m_receiveFrame;

    /**
     * Number of bytes that have been correctly received.
     */
    uint8_t m_receivedBytes;

    /**
     * Timestamp of the process call, which received the first byte of the current Frame.
     */
    uint32_t m_rxStartTimestamp;

    /**
     * Number of TX Channels configured.
     */
    uint8_t m_numberOfTxChannels;

    /**
     * Number of RX Channels configured.
     */
    uint8_t m_numberOfRxChannels;

    /**
     * Number of Pending Channels to subscribe.
     */
    uint8_t m_numberOfPendingChannels;

    /**
     * User data to be passed to the callbacks.
     */
    void* m_userData;

    /**
     * On-synced callback.
     */
    EventCallback m_onSynced;

    /**
     * On-desynced callback.
     */
    EventCallback m_onDeSynced;

    /**
     * True while the SYNC_RSP command notifies the sync state.
     * Subscriptions made in this time are requested with the other pending subscriptions.
     */
    bool m_isSyncNotificationActive;

private:
    /* Not allowed. */
    SerialMuxProtServer();                                          /**< Default Constructor */
    SerialMuxProtServer(const SerialMuxProtServer& avg);            /**< Copy Constructor */
    SerialMuxProtServer& operator=(const SerialMuxProtServer& avg); /**< Assignment Operator */
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SERIALMUXPROT_SERVER_H */
/** @} */
