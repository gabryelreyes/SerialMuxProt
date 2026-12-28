/* MIT License
 *
 * Copyright (c) 2023 - 2024 Andreas Merkle <web@blue-andi.de>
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
 *  @brief  Stream Module for uint testing
 *  @author Gabryel Reyes <gabryelrdiaz@gmail.com>
 */

#ifndef TEST_STREAM_H_
#define TEST_STREAM_H_

/******************************************************************************
 * Includes
 *****************************************************************************/

#include <queue>
#include <string.h>
#include <Stream.h>
#include <SerialMuxProtCommon.hpp>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Test Stream Class for Unit Testing
 */
class TestStream : public Stream
{
public:
    /**
     * Stream Constructor.
     */
    TestStream() :
        Stream(),
        m_outputBuffer{0xA5},
        m_rcvQueue(),
        m_outputLength(0U),
        m_writeCount(0U),
        m_writeLengths{0U},
        m_failingWrite(0U)
    {
    }

    /**
     * Stream Destructor.
     */
    ~TestStream()
    {
    }

    void print(const char str[])
    {
        /* Not implemented*/
        (void)str;
    }

    void print(uint8_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void print(uint16_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void print(uint32_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void print(int8_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void print(int16_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void print(int32_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void println(const char str[])
    {
        /* Not implemented*/
        (void)str;
    }

    void println(uint8_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void println(uint16_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void println(uint32_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void println(int8_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void println(int16_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    void println(int32_t value)
    {
        /* Not implemented*/
        (void)value;
    }

    /**
     * Write bytes to stream.
     * The output buffer holds the last frame. A write which follows an incomplete frame,
     * e.g. only its header, continues this frame. Any other write starts a new frame.
     * @param[in] buffer Byte Array to send.
     * @param[in] length Length of Buffer.
     * @returns Number of bytes written. 0 for the write selected with m_failingWrite.
     */
    size_t write(const uint8_t* buffer, size_t length) final
    {
        size_t idx = 0;

        if (MAX_LOGGED_WRITES > m_writeCount)
        {
            m_writeLengths[m_writeCount] = length;
        }

        m_writeCount++;

        if (m_failingWrite != m_writeCount)
        {
            if (false == isFrameIncomplete())
            {
                m_outputLength = 0U;
            }

            for (idx = 0; (idx < length) && (MAX_FRAME_LEN > m_outputLength); idx++)
            {
                m_outputBuffer[m_outputLength] = buffer[idx];
                m_outputLength++;
            }
        }

        return idx;
    }

    /**
     * Check if there are available bytes in the Stream.
     * @returns Number of available bytes.
     */
    int available() const final
    {
        return m_rcvQueue.size();
    }

    /**
     * Read bytes into a buffer.
     * @param[in] buffer Array to write bytes to.
     * @param[in] length number of bytes to be read.
     * @returns Number of bytes read from Stream.
     */
    size_t readBytes(uint8_t* buffer, size_t length) final
    {
        size_t count = 0;

        while ((!m_rcvQueue.empty()) && (count < length))
        {
            buffer[count] = m_rcvQueue.front();
            m_rcvQueue.pop();
            count++;
        }

        return count;
    }

    /**
     * Push a data Array to the receive Queue of the Stream.
     * Used to make data available for the "read" functions.
     */
    void pushToQueue(const uint8_t* payload, uint8_t payloadSize)
    {
        for (uint8_t idx = 0; idx < payloadSize; idx++)
        {
            m_rcvQueue.push(payload[idx]);
        }
    }

    /**
     * Flush output buffer, setting all values to 0x00
     */
    void flushOutputBuffer()
    {
        memset(m_outputBuffer, 0xA5, MAX_FRAME_LEN);
        m_outputLength = 0U;
    }

    /**
     * Clear the record of the write calls and let all following writes succeed.
     */
    void resetWriteLog()
    {
        m_writeCount   = 0U;
        m_failingWrite = 0U;
        memset(m_writeLengths, 0, sizeof(m_writeLengths));
    }

    /**
     * Flush input queue (buffer)
     */
    void flushInputBuffer()
    {
        while (!m_rcvQueue.empty())
        {
            m_rcvQueue.pop();
        }
    }

    /**
     * Buffer to write any output of the Stream
     */
    uint8_t m_outputBuffer[MAX_FRAME_LEN];

    /**
     * Byte Queue working as an RX Buffer.
     */
    std::queue<uint8_t> m_rcvQueue;

    /** Number of write calls whose length is recorded. */
    static const size_t MAX_LOGGED_WRITES = 8U;

    /**
     * Number of bytes of the last frame in the output buffer.
     */
    size_t m_outputLength;

    /**
     * Number of calls of write() since the last reset of the write log.
     */
    size_t m_writeCount;

    /**
     * Length of each of the first calls of write() since the last reset of the write log.
     */
    size_t m_writeLengths[MAX_LOGGED_WRITES];

    /**
     * Number of the write call which fails and writes nothing, counted from 1. 0: no write fails.
     */
    size_t m_failingWrite;

private:
    /**
     * Check if the output buffer holds the begin of a frame, whose rest is still to be written.
     * @returns true if the next write continues the frame in the output buffer.
     */
    bool isFrameIncomplete() const
    {
        bool isIncomplete = false;

        if ((0U < m_outputLength) && (HEADER_LEN > m_outputLength))
        {
            isIncomplete = true;
        }
        else if (HEADER_LEN <= m_outputLength)
        {
            /* The DLC is the second byte of the header. */
            isIncomplete = ((static_cast<size_t>(HEADER_LEN) + m_outputBuffer[1U]) > m_outputLength);
        }
        else
        {
            /* Empty buffer. */
        }

        return isIncomplete;
    }
};

#endif /* TEST_STREAM_H_ */