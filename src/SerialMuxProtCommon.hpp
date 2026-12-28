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
 * @brief  Common Constants and Structures of SerialMuxProt.
 * @author Gabryel Reyes <gabryelrdiaz@gmail.com>
 *
 * @{
 */

#ifndef SERIALMUXPROT_COMMON_H_
#define SERIALMUXPROT_COMMON_H_

/******************************************************************************
 * Includes
 *****************************************************************************/

#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/** Packing macro for GNU Compiler. */
#ifdef __GNUC__
#define PACK(__Declaration__) __Declaration__ __attribute__((__packed__))
#endif

/** Packing macro for MSVC Compiler. */
#ifdef _MSC_VER
#define PACK(__Declaration__) __pragma(pack(push, 1)) __Declaration__ __pragma(pack(pop))
#endif

/** Check for pack macro being defined. */
#ifndef PACK
#error "Please define the PACK macro for your compiler."
#endif

/** Channel Field Length in Bytes */
#define CHANNEL_LEN (1U)

/** DLC Field Length in Bytes */
#define DLC_LEN (1U)

/** Checksum Field Length in Bytes */
#define CHECKSUM_LEN (1U)

/** Length of Complete Header Field */
#define HEADER_LEN (CHANNEL_LEN + DLC_LEN + CHECKSUM_LEN)

#ifndef MAX_DATA_LEN
/** Data Field Length in Bytes */
#define MAX_DATA_LEN (32U)
#endif /* MAX_DATA_LEN */

/** Total Frame Length in Bytes */
#define MAX_FRAME_LEN (HEADER_LEN + MAX_DATA_LEN)

#ifndef SMP_SEND_HEADER_SEPARATELY
/**
 * Selects how a frame is written to the stream.
 * 0: The complete frame is written with one call of write(). This is the default.
 * 1: The header and the payload are written with separate calls of write(). The payload is written
 *    directly from the buffer of the application, which saves a copy of the payload and the memory
 *    of a frame on the stack.
 *
 * Enable it only if the stream may split a frame, as a UART or USB CDC does. Do not enable it for
 * streams which send every write as one packet or message, or which can reject a single write.
 */
#define SMP_SEND_HEADER_SEPARATELY (0U)
#endif /* SMP_SEND_HEADER_SEPARATELY */

/** Max length of channel name */
#define CHANNEL_NAME_MAX_LEN (10U)

/** Number of Control Channel. */
#define CONTROL_CHANNEL_NUMBER (0U)

/** DLC of Control Channel Payload. */
#define CONTROL_CHANNEL_PAYLOAD_LENGTH (sizeof(ControlChannelPayload))

/** Period of Heartbeat when Synced. */
#define HEATBEAT_PERIOD_SYNCED (5000U)

/** Period of Heartbeat when Unsynced */
#define HEATBEAT_PERIOD_UNSYNCED (1000U)

/** Not used anymore, see SMP_RX_FRAME_TIMEOUT. Kept for compatibility. */
#define MAX_RX_ATTEMPTS (MAX_FRAME_LEN)

#ifndef SMP_RX_FRAME_TIMEOUT
/**
 * Time in milliseconds after which an incomplete frame is discarded.
 * It starts with the call of process() which reads the first byte of the frame.
 * It must be longer than the transmission of the longest frame plus the period of process().
 */
#define SMP_RX_FRAME_TIMEOUT (100U)
#endif /* SMP_RX_FRAME_TIMEOUT */

static_assert((0U < SMP_RX_FRAME_TIMEOUT) && (HEATBEAT_PERIOD_UNSYNCED > SMP_RX_FRAME_TIMEOUT),
              "SMP_RX_FRAME_TIMEOUT must be above 0 and below HEATBEAT_PERIOD_UNSYNCED.");

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Channel Notification Prototype Callback.
 * Provides the received data in the respective channel to the application.
 *
 * @param[in] payload       Received data.
 * @param[in] payloadSize   Size of the received data.
 * @param[in] userData      User data provided by the application.
 */
typedef void (*ChannelCallback)(const uint8_t* payload, uint8_t payloadSize, void* userData);

/**
 * Event Notification Prototype Callback.
 * Provides a notification to the application on the event it is registered to.
 *
 * @param[in] userData  User data provided by the application.
 */
typedef void (*EventCallback)(void* userData);

/**
 * Channel Definition.
 */
struct Channel
{
    char            m_name[CHANNEL_NAME_MAX_LEN]; /**< Name of the channel. */
    uint8_t         m_dlc;                        /**< Payload length of channel */
    ChannelCallback m_callback;                   /**< Callback to provide received data to the application. */

    /**
     * Channel Constructor.
     */
    Channel() : m_name{0U}, m_dlc(0U), m_callback(nullptr)
    {
    }
};

/** Data container of the Frame Fields */
PACK(typedef union _Frame {
    /** Frame Fields */
    PACK(struct _Fields {
        /** Header */
        PACK(union _Header {
            /** Header Fields Struct */
            PACK(struct _HeaderFields {
                /** Channel ID */
                uint8_t m_channel;

                /** Channel ID */
                uint8_t m_dlc;

                /** Frame Checksum */
                uint8_t m_checksum;
            })
            headerFields; /**< Header Fields */

            /** Raw Header Data*/
            uint8_t rawHeader[HEADER_LEN];
        })
        header; /**< Header */

        /** Payload */
        PACK(struct _Payload {
            /** Data of the Frame */
            uint8_t m_data[MAX_DATA_LEN];
        })
        payload; /**< Payload */
    })
    fields; /**< Frame Fields */

    /** Raw Frame Data */
    uint8_t raw[MAX_FRAME_LEN] = {0U};
})
Frame; /**< Frame */

/**
 * Enumeration of Commands of Control Channel.
 */
enum COMMANDS : uint8_t
{
    SYNC = 0x00, /**< SYNC Command */
    SYNC_RSP,    /**< SYNC Response */
    SCRB,        /**< Subscribe Command */
    SCRB_RSP,    /**< Subscribe Response */
};

/**
 * Control Channel Payload Structure.
 */
PACK(typedef struct _ControlChannelPayload {
    uint8_t  commandByte                       = 0U;   /**< Command Byte */
    uint32_t timestamp                         = 0U;   /**< Timestamp */
    uint8_t  channelNumber                     = 0U;   /**< Channel Number */
    char     channelName[CHANNEL_NAME_MAX_LEN] = {0U}; /**< Channel Name */
})
ControlChannelPayload; /**< ControlChannelPayload */

static_assert(MAX_DATA_LEN >= sizeof(ControlChannelPayload),
              "MAX_DATA_LEN must be >= sizeof(ControlChannelPayload) to avoid buffer overflows on control channel.");

static_assert(MAX_FRAME_LEN < UINT8_MAX,
              "MAX_DATA_LEN must be <= 251, frame lengths and receive attempts are counted in 8 bit.");

#endif /* SERIALMUXPROT_COMMON_H_ */
/** @} */
