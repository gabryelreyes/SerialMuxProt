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
 * @brief  Python binding of the SerialMuxProt Server
 * @author Gabryel Reyes <gabryelrdiaz@gmail.com>
 *
 * The library takes plain function pointers as callbacks, which cannot carry a
 * Python callable. The binding therefore owns a wrapper object per server. The
 * wrapper is handed to the library as user data and one static function per
 * subscription slot forwards the call to the Python callable stored in it.
 */

/******************************************************************************
 * Includes
 *****************************************************************************/

#include <pybind11/pybind11.h>
#include <array>
#include <cstring>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <Stream.h>
#include <SerialMuxProtServer.hpp>

/******************************************************************************
 * Macros
 *****************************************************************************/

#ifndef SMP_MAX_CHANNELS
/** Maximum number of channels of the server. Fixed at build time. */
#define SMP_MAX_CHANNELS (10U)
#endif /* SMP_MAX_CHANNELS */

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

namespace py = pybind11;

namespace
{

    static_assert((1U <= SMP_MAX_CHANNELS) && (UINT8_MAX >= SMP_MAX_CHANNELS), "SMP_MAX_CHANNELS must be in 1..255.");

    /** Number of channels of the server. */
    const size_t MAX_CHANNELS = SMP_MAX_CHANNELS;

    /** SerialMuxProt Server with the number of channels of the module. */
    typedef SerialMuxProtServer<SMP_MAX_CHANNELS> SMPServer;

    /**
     * Keeps the first exception raised while the library is running.
     *
     * Python code is called from inside the library (stream and callbacks). An
     * exception must not unwind through the library, as it would skip its
     * bookkeeping. It is kept here and raised once the library has returned.
     */
    class ErrorLatch
    {
    public:
        /**
         * Keep the exception which is currently handled, unless one is kept already.
         */
        void capture() noexcept
        {
            if (nullptr == m_error)
            {
                m_error = std::current_exception();
            }
        }

        /**
         * Raise the kept exception, if any.
         */
        void rethrow()
        {
            if (nullptr != m_error)
            {
                std::exception_ptr error = m_error;

                m_error = nullptr;
                std::rethrow_exception(error);
            }
        }

    private:
        std::exception_ptr m_error; /**< First exception since the last rethrow. */
    };

    /**
     * Read-only view of the bytes of a Python object which supports the buffer protocol.
     */
    class ByteView
    {
    public:
        /**
         * Get the bytes of the object.
         *
         * @param[in] object bytes, bytearray, memoryview or similar.
         * @throws py::error_already_set (TypeError) if the object is not bytes-like.
         */
        explicit ByteView(py::handle object) : m_view()
        {
            if (0 != PyObject_GetBuffer(object.ptr(), &m_view, PyBUF_SIMPLE))
            {
                throw py::error_already_set();
            }
        }

        /**
         * Release the bytes.
         */
        ~ByteView()
        {
            PyBuffer_Release(&m_view);
        }

        /** @returns the first byte. */
        const uint8_t* data() const
        {
            return static_cast<const uint8_t*>(m_view.buf);
        }

        /** @returns the number of bytes. */
        size_t size() const
        {
            return static_cast<size_t>(m_view.len);
        }

    private:
        Py_buffer m_view; /**< Buffer of the object. */

        ByteView(const ByteView&);            /**< Not allowed. */
        ByteView& operator=(const ByteView&); /**< Not allowed. */
    };

    /**
     * Stream of the library which forwards to a Python object with the methods
     * available(), read_bytes(length) and write(payload).
     */
    class PyStreamAdapter final : public Stream
    {
    public:
        /**
         * Construct the adapter.
         *
         * @param[in] stream Python stream object. The adapter keeps a reference to it.
         * @param[in] errors Receives the exceptions raised by the Python object.
         */
        PyStreamAdapter(py::object stream, ErrorLatch& errors) : Stream(), m_stream(std::move(stream)), m_errors(errors)
        {
        }

        /**
         * @returns the number of bytes which can be read, or 0 on error.
         */
        int available() const final
        {
            int count = 0;

            try
            {
                count = m_stream.attr("available")().cast<int>();

                if (0 > count)
                {
                    count = 0;
                }
            }
            catch (...)
            {
                m_errors.capture();
            }

            return count;
        }

        /**
         * Read bytes from the Python stream.
         * read_bytes() may return the data, or the tuple (count, data).
         * Never more than the requested number of bytes is copied.
         *
         * @param[out] buffer Buffer to write the bytes to.
         * @param[in]  length Number of bytes to read.
         * @returns the number of bytes written to the buffer, or 0 on error.
         */
        size_t readBytes(uint8_t* buffer, size_t length) final
        {
            size_t count = 0U;

            try
            {
                py::object result = m_stream.attr("read_bytes")(length);
                size_t     limit  = length;

                if (py::isinstance<py::tuple>(result))
                {
                    py::tuple countAndData = result.cast<py::tuple>();

                    if (2U != countAndData.size())
                    {
                        throw py::type_error("read_bytes() must return bytes or the tuple (count, bytes)");
                    }

                    limit  = countAndData[0].cast<size_t>();
                    result = countAndData[1];
                }

                {
                    ByteView view(result);

                    count = view.size();

                    if (limit < count)
                    {
                        count = limit;
                    }

                    if (length < count)
                    {
                        count = length;
                    }

                    if (0U < count)
                    {
                        memcpy(buffer, view.data(), count);
                    }
                }
            }
            catch (...)
            {
                count = 0U;
                m_errors.capture();
            }

            return count;
        }

        /**
         * Write bytes to the Python stream.
         *
         * @param[in] buffer Bytes to write.
         * @param[in] length Number of bytes.
         * @returns the number of bytes written, or 0 on error.
         */
        size_t write(const uint8_t* buffer, size_t length) final
        {
            size_t written = 0U;

            try
            {
                py::bytes payload(reinterpret_cast<const char*>(buffer), length);

                written = m_stream.attr("write")(payload).cast<size_t>();
            }
            catch (...)
            {
                written = 0U;
                m_errors.capture();
            }

            return written;
        }

        /* The text output of the Print interface is not used by the protocol. */

        /** Not used. */
        void print(const char[]) final
        {
        }

        /** Not used. */
        void print(uint8_t) final
        {
        }

        /** Not used. */
        void print(uint16_t) final
        {
        }

        /** Not used. */
        void print(uint32_t) final
        {
        }

        /** Not used. */
        void print(int8_t) final
        {
        }

        /** Not used. */
        void print(int16_t) final
        {
        }

        /** Not used. */
        void print(int32_t) final
        {
        }

        /** Not used. */
        void println(const char[]) final
        {
        }

        /** Not used. */
        void println(uint8_t) final
        {
        }

        /** Not used. */
        void println(uint16_t) final
        {
        }

        /** Not used. */
        void println(uint32_t) final
        {
        }

        /** Not used. */
        void println(int8_t) final
        {
        }

        /** Not used. */
        void println(int16_t) final
        {
        }

        /** Not used. */
        void println(int32_t) final
        {
        }

        /** @returns the Python stream object. */
        py::object& object()
        {
            return m_stream;
        }

    private:
        py::object  m_stream; /**< Python stream object. */
        ErrorLatch& m_errors; /**< Exceptions raised by the Python stream. */
    };

    /**
     * Server exposed to Python. Owns the stream adapter, the library server and
     * the Python callables.
     */
    class PyServer
    {
    public:
        /**
         * Construct the server.
         *
         * @param[in] stream Python stream object.
         * @throws py::type_error if the object does not have the stream methods.
         */
        explicit PyServer(py::object stream) :
            m_errors(),
            m_stream(checkStream(std::move(stream)), m_errors),
            m_server(m_stream, this),
            m_callbacks(),
            m_names(),
            m_usedSlots(0U),
            m_onSynced(),
            m_onDeSynced()
        {
            (void)m_server.registerOnSyncedCallback(&PyServer::syncedThunk);
            (void)m_server.registerOnDeSyncedCallback(&PyServer::deSyncedThunk);
        }

        /**
         * Construct the server with the arguments of the pure Python server.
         *
         * @param[in] maxConfiguredChannels Number of channels needed. Must not exceed the built maximum.
         * @param[in] stream                Python stream object.
         */
        static std::unique_ptr<PyServer> create(size_t maxConfiguredChannels, py::object stream)
        {
            if ((0U == maxConfiguredChannels) || (MAX_CHANNELS < maxConfiguredChannels))
            {
                throw py::value_error("max_configured_channels must be in 1.." + std::to_string(MAX_CHANNELS) +
                                      " (MAX_CHANNELS of this build). Build the module with a higher "
                                      "SMP_MAX_CHANNELS to get more channels.");
            }

            return std::unique_ptr<PyServer>(new PyServer(std::move(stream)));
        }

        /**
         * Manage the server functions. Raises the first exception of the stream or of a callback.
         *
         * @param[in] currentTimestamp Time in milliseconds. Wraps around at 32 bit.
         */
        void process(uint64_t currentTimestamp)
        {
            m_server.process(static_cast<uint32_t>(currentTimestamp & UINT32_MAX));
            m_errors.rethrow();
        }

        /**
         * Send a payload on a channel.
         *
         * @param[in] channelName Name of the channel.
         * @param[in] payload     bytes-like object with the length of the channel.
         * @returns true if the frame was written to the stream.
         */
        bool sendData(const std::string& channelName, const py::object& payload)
        {
            ByteView view(payload);
            bool     isSent = false;

            if ((true == isValidName(channelName)) && (MAX_DATA_LEN >= view.size()))
            {
                isSent = m_server.sendData(channelName.c_str(), view.data(), static_cast<uint8_t>(view.size()));
            }

            m_errors.rethrow();

            return isSent;
        }

        /**
         * Create a channel to send data on.
         *
         * @param[in] channelName Name of the channel.
         * @param[in] dlc         Payload length of the channel.
         * @returns the channel number, or 0 if the channel was not created.
         */
        uint8_t createChannel(const std::string& channelName, int64_t dlc)
        {
            uint8_t channelNumber = 0U;

            if ((true == isValidName(channelName)) && (0 < dlc) && (static_cast<int64_t>(MAX_DATA_LEN) >= dlc))
            {
                channelNumber = m_server.createChannel(channelName.c_str(), static_cast<uint8_t>(dlc));
            }

            return channelNumber;
        }

        /**
         * Subscribe to a channel of the other server.
         * Subscribing again to the same channel replaces the callback.
         * If the server is synced, the request is written to the stream by this call
         * and an exception of the stream is rethrown here. The subscription is kept
         * in this case and requested again with the next sync.
         *
         * @param[in] channelName Name of the channel.
         * @param[in] callback    Called with the payload as bytes.
         */
        void subscribeToChannel(const std::string& channelName, py::function callback)
        {
            size_t slot = 0U;

            if (false == isValidName(channelName))
            {
                throw py::value_error("channel name must have 1.." + std::to_string(CHANNEL_NAME_MAX_LEN) +
                                      " characters");
            }

            while ((slot < m_usedSlots) && (m_names[slot] != channelName))
            {
                ++slot;
            }

            if (slot < m_usedSlots)
            {
                m_callbacks[slot] = std::move(callback);
            }
            else if (MAX_CHANNELS <= m_usedSlots)
            {
                throw std::runtime_error("all " + std::to_string(MAX_CHANNELS) +
                                         " subscriptions of the server are in use");
            }
            else
            {
                m_names[slot]     = channelName;
                m_callbacks[slot] = std::move(callback);
                ++m_usedSlots;

                m_server.subscribeToChannel(channelName.c_str(), thunks()[slot]);

                /* If synced, the library has written the subscription request to the stream. */
                m_errors.rethrow();
            }
        }

        /**
         * @param[in] channelName Name of the channel.
         * @returns the number of the channel, or 0 if there is no channel with the name.
         */
        uint8_t getTxChannelNumber(const std::string& channelName) const
        {
            return (true == isValidName(channelName)) ? m_server.getTxChannelNumber(channelName.c_str()) : 0U;
        }

        /** @returns true if the server is synced with the other server. */
        bool isSynced()
        {
            return m_server.isSynced();
        }

        /** @returns the number of created channels. */
        uint8_t getNumberOfTxChannels()
        {
            return m_server.getNumberOfTxChannels();
        }

        /** @returns the number of channels the server is subscribed to. */
        uint8_t getNumberOfRxChannels()
        {
            return m_server.getNumberOfRxChannels();
        }

        /**
         * @param[in] callback Called without arguments when the server gets synced.
         */
        void registerOnSyncedCallback(py::function callback)
        {
            m_onSynced = std::move(callback);
        }

        /**
         * @param[in] callback Called without arguments when the server loses the sync.
         */
        void registerOnDeSyncedCallback(py::function callback)
        {
            m_onDeSynced = std::move(callback);
        }

        /**
         * Report the Python objects held by the server to the garbage collector.
         *
         * @param[in] visit Visit function of the collector.
         * @param[in] arg   Argument of the visit function.
         * @returns 0, or the first non-zero result of the visit function.
         */
        int traverse(visitproc visit, void* arg)
        {
            Py_VISIT(m_stream.object().ptr());
            Py_VISIT(m_onSynced.ptr());
            Py_VISIT(m_onDeSynced.ptr());

            for (size_t slot = 0U; slot < MAX_CHANNELS; ++slot)
            {
                Py_VISIT(m_callbacks[slot].ptr());
            }

            return 0;
        }

        /**
         * Drop the Python objects held by the server to break reference cycles.
         */
        void clear()
        {
            py::object stream     = std::move(m_stream.object());
            py::object onSynced   = std::move(m_onSynced);
            py::object onDeSynced = std::move(m_onDeSynced);

            m_stream.object() = py::none();

            for (size_t slot = 0U; slot < MAX_CHANNELS; ++slot)
            {
                py::object callback = std::move(m_callbacks[slot]);
            }
        }

    private:
        /**
         * Check that the object has the methods of a stream.
         *
         * @param[in] stream Python object.
         * @returns the object.
         */
        static py::object checkStream(py::object stream)
        {
            if ((false == py::hasattr(stream, "available")) || (false == py::hasattr(stream, "read_bytes")) ||
                (false == py::hasattr(stream, "write")))
            {
                throw py::type_error("stream must have the methods available(), read_bytes(length) and write(payload)");
            }

            return stream;
        }

        /**
         * @param[in] channelName Name to check.
         * @returns true if the name can be the name of a channel.
         */
        static bool isValidName(const std::string& channelName)
        {
            return (false == channelName.empty()) && (CHANNEL_NAME_MAX_LEN >= channelName.size()) &&
                   (std::string::npos == channelName.find('\0'));
        }

        /**
         * Call a Python callable. Exceptions are kept for process().
         *
         * @param[in] callable Python callable. May be empty.
         * @param[in] args     Arguments of the call.
         */
        template<typename... tArgs>
        void call(const py::object& callable, tArgs&&... args) noexcept
        {
            try
            {
                /* Own reference: the callable may replace itself while it runs. */
                py::object target = callable;

                if ((target) && (false == target.is_none()))
                {
                    target(std::forward<tArgs>(args)...);
                }
            }
            catch (...)
            {
                m_errors.capture();
            }
        }

        /**
         * Channel callback given to the library for one subscription slot.
         *
         * @tparam tSlot Subscription slot.
         * @param[in] payload     Received data.
         * @param[in] payloadSize Size of the received data.
         * @param[in] userData    The PyServer.
         */
        template<size_t tSlot>
        static void channelThunk(const uint8_t* payload, uint8_t payloadSize, void* userData)
        {
            PyServer* self = static_cast<PyServer*>(userData);

            self->call(self->m_callbacks[tSlot], py::bytes(reinterpret_cast<const char*>(payload), payloadSize));
        }

        /**
         * Build the table of channel callbacks.
         */
        template<size_t... tSlots>
        static const std::array<ChannelCallback, sizeof...(tSlots)>& makeThunks(std::index_sequence<tSlots...>)
        {
            static const std::array<ChannelCallback, sizeof...(tSlots)> table = {{&PyServer::channelThunk<tSlots>...}};

            return table;
        }

        /**
         * @returns the channel callback of each subscription slot.
         */
        static const std::array<ChannelCallback, SMP_MAX_CHANNELS>& thunks()
        {
            return makeThunks(std::make_index_sequence<SMP_MAX_CHANNELS>());
        }

        /**
         * On-Synced callback given to the library.
         *
         * @param[in] userData The PyServer.
         */
        static void syncedThunk(void* userData)
        {
            PyServer* self = static_cast<PyServer*>(userData);

            self->call(self->m_onSynced);
        }

        /**
         * On-DeSynced callback given to the library.
         *
         * @param[in] userData The PyServer.
         */
        static void deSyncedThunk(void* userData)
        {
            PyServer* self = static_cast<PyServer*>(userData);

            self->call(self->m_onDeSynced);
        }

        ErrorLatch                                m_errors;     /**< Exceptions raised while the library runs. */
        PyStreamAdapter                           m_stream;     /**< Stream of the library server. */
        SMPServer                                 m_server;     /**< Library server. */
        std::array<py::object, SMP_MAX_CHANNELS>  m_callbacks;  /**< Python callable of each subscription slot. */
        std::array<std::string, SMP_MAX_CHANNELS> m_names;      /**< Channel name of each subscription slot. */
        size_t                                    m_usedSlots;  /**< Number of subscription slots in use. */
        py::object                                m_onSynced;   /**< Python callable for the synced event. */
        py::object                                m_onDeSynced; /**< Python callable for the desynced event. */

        PyServer(const PyServer&);            /**< Not allowed. The library server points to this object. */
        PyServer& operator=(const PyServer&); /**< Not allowed. The library server points to this object. */
    };

    /**
     * Give the Server type garbage collector support, as it holds Python objects
     * which can refer back to it (for example bound methods used as callbacks).
     *
     * @param[in] heapType Type object of the Server class.
     */
    void enableGarbageCollection(PyHeapTypeObject* heapType)
    {
        PyTypeObject* type = &heapType->ht_type;

        type->tp_flags |= Py_TPFLAGS_HAVE_GC;

        type->tp_traverse = [](PyObject* self, visitproc visit, void* arg) -> int {
            int result = 0;

            Py_VISIT(Py_TYPE(self));

            if (true == py::detail::is_holder_constructed(self))
            {
                result = py::cast<PyServer&>(py::handle(self)).traverse(visit, arg);
            }

            return result;
        };

        type->tp_clear = [](PyObject* self) -> int {
            if (true == py::detail::is_holder_constructed(self))
            {
                py::cast<PyServer&>(py::handle(self)).clear();
            }

            return 0;
        };
    }

} /* namespace */

/******************************************************************************
 * Functions
 *****************************************************************************/

/* clang-format off */
PYBIND11_MODULE(_core, m)
{
    m.doc() = "Native SerialMuxProt server: the C++ library wrapped with pybind11.";

    m.attr("MAX_CHANNELS")         = py::int_(static_cast<size_t>(SMP_MAX_CHANNELS));
    m.attr("MAX_DATA_LEN")         = py::int_(static_cast<size_t>(MAX_DATA_LEN));
    m.attr("CHANNEL_NAME_MAX_LEN") = py::int_(static_cast<size_t>(CHANNEL_NAME_MAX_LEN));

    py::class_<PyServer> server(
        m, "Server", py::custom_type_setup(&enableGarbageCollection),
        "SerialMuxProt Server.\n\n"
        "Server(stream)\n"
        "Server(max_configured_channels, stream)\n\n"
        "stream is any object with the methods available() -> int,\n"
        "read_bytes(length) -> bytes or (count, bytes), and write(payload) -> int.\n"
        "The server keeps a reference to it.");

    server.attr("__module__") = "SerialMuxProt";

    server
        .def(py::init<py::object>(), py::arg("stream"))
        .def(py::init(&PyServer::create), py::arg("max_configured_channels"), py::arg("stream"))
        .def("process", &PyServer::process, py::arg("current_timestamp"),
             "Manage the server functions. Call this function cyclic with the time in milliseconds.\n"
             "Exceptions raised by the stream or by a callback are raised here.")
        .def("send_data", &PyServer::sendData, py::arg("channel_name"), py::arg("payload"),
             "Send a bytes-like payload on a channel. Returns True if the frame was sent.")
        .def("create_channel", &PyServer::createChannel, py::arg("name"), py::arg("dlc"),
             "Create a channel with a payload length of dlc bytes.\n"
             "Returns the channel number, or 0 if the channel was not created.")
        .def("subscribe_to_channel", &PyServer::subscribeToChannel, py::arg("name"), py::arg("callback"),
             "Subscribe to a channel. callback(payload: bytes) is called for each received frame.\n"
             "Subscribing again to the same channel replaces the callback.\n"
             "If the server is synced, the request is written to the stream and exceptions raised by\n"
             "the stream are raised here. The subscription is kept and requested again with the next sync.")
        .def("get_tx_channel_number", &PyServer::getTxChannelNumber, py::arg("channel_name"),
             "Get the number of a created channel by its name, or 0 if there is none.")
        .def("is_synced", &PyServer::isSynced, "Returns the current sync state of the server.")
        .def("get_number_tx_channels", &PyServer::getNumberOfTxChannels, "Get the number of created channels.")
        .def("get_number_rx_channels", &PyServer::getNumberOfRxChannels, "Get the number of subscribed channels.")
        .def("register_on_synced_callback", &PyServer::registerOnSyncedCallback, py::arg("callback"),
             "Register callback() to be called when the server gets synced.")
        .def("register_on_desynced_callback", &PyServer::registerOnDeSyncedCallback, py::arg("callback"),
             "Register callback() to be called when the server loses the sync.");
}
/* clang-format on */
