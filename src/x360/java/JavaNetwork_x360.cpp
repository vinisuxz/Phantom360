// JavaNetwork_X360.cpp -- java/JavaNetwork.h over the XSDK BSD sockets (XAM).
//
// XSDK exposes TCP/UDP IPv4 sockets with poll/select and getaddrinfo (no
// gethostbyname/inet_aton). Connect is a plain blocking connect(); reads and
// writes are poll()-sliced so interruptRead()/close() from another thread end
// them within kPollSliceMs. HTTP(S) helpers (readUrl/postUrl/getResponseCode)
// report "unavailable" like the Wii backend; the Microsoft login goes through
// PlatformAuth instead.
#include "java/JavaNetwork.h"

#ifdef X360_PLATFORM

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <istream>
#include <ostream>
#include <streambuf>

#include <netdb.h>
#include <arpa/inet.h>
#include <cerrno>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>

#include "platform/Log.h"

namespace JavaNetwork
{
namespace
{

constexpr int kPollSliceMs = 100;
constexpr int kWriteStallTimeoutMs = 12000;
constexpr int kWriteChunkBytes = 4096;

bool transientError(int code)
{
	return code == EINTR || code == EAGAIN || code == EWOULDBLOCK;
}

// Resolves host:port to an IPv4 sockaddr_in. Numeric hosts work through getaddrinfo too.
bool resolveIPv4(const std::string &host, int port, sockaddr_in &out)
{
	if (host.empty() || port < 1 || port > 65535)
		return false;
	addrinfo hints{};
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	addrinfo *result = nullptr;
	const std::string service = std::to_string(port);
	if (getaddrinfo(host.c_str(), service.c_str(), &hints, &result) != 0 || result == nullptr)
		return false;
	bool ok = false;
	for (addrinfo *it = result; it != nullptr; it = it->ai_next)
	{
		if (it->ai_family == AF_INET && it->ai_addrlen >= sizeof(sockaddr_in))
		{
			std::memcpy(&out, it->ai_addr, sizeof(sockaddr_in));
			ok = true;
			break;
		}
	}
	freeaddrinfo(result);
	return ok;
}

class X360Socket final : public Socket
{
public:
	~X360Socket() override { releaseSocket(); }

	bool connect(const std::string &host, int port) override
	{
		releaseSocket();
		closing.store(false, std::memory_order_release);
		readTimeoutMs.store(0, std::memory_order_release);
		receivedBytes.store(0, std::memory_order_release);
		sentBytes.store(0, std::memory_order_release);
		remoteAddress = host + ":" + std::to_string(port);

		sockaddr_in target{};
		if (!resolveIPv4(host, port, target))
		{
			MC_LOG_WARN("network", "X360 DNS failed for %s\n", host.c_str());
			return false;
		}
		const int s = ::socket(AF_INET, SOCK_STREAM, 0);
		if (s < 0)
			return false;
		const int one = 1;
		(void)::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
		const auto connectStart = std::chrono::steady_clock::now();
		const unsigned ip = ntohl(target.sin_addr.s_addr);
		if (::connect(s, reinterpret_cast<sockaddr *>(&target), sizeof(target)) < 0)
		{
			const int err = errno;
			MC_LOG_WARN("network", "X360 connect to %s (%u.%u.%u.%u) failed (errno %d) after %d ms\n", remoteAddress.c_str(),
			            (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, err,
			            static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - connectStart).count()));
			::close(s);
			return false;
		}
		fd.store(s, std::memory_order_release);
		return true;
	}

	int read(char *buffer, int length) override
	{
		if (buffer == nullptr || length <= 0)
			return -1;
		const int timeout = readTimeoutMs.load(std::memory_order_acquire);
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(0, timeout));
		for (;;)
		{
			const int s = fd.load(std::memory_order_acquire);
			if (s < 0 || closing.load(std::memory_order_acquire) ||
			    readInterrupted.load(std::memory_order_acquire))
				return -1;
			pollfd p{};
			p.fd = s;
			p.events = POLLIN;
			const int ready = ::poll(&p, 1, kPollSliceMs);
			if (ready < 0)
			{
				if (transientError(errno))
					continue;
				return -1;
			}
			if (ready == 0)
			{
				if (timeout > 0 && std::chrono::steady_clock::now() >= deadline)
					return -1;
				continue;
			}
			if ((p.revents & POLLIN) != 0)
			{
				const int count = static_cast<int>(::recv(s, buffer, static_cast<size_t>(length), 0));
				if (count > 0)
				{
					receivedBytes.fetch_add(static_cast<std::size_t>(count), std::memory_order_relaxed);
					return count;
				}
				if (count == 0)
					return -1;
				if (transientError(errno))
					continue;
				return -1;
			}
			if ((p.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)
				return -1;
		}
	}

	bool write(const char *buffer, int length) override
	{
		if (buffer == nullptr || length <= 0)
			return false;
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kWriteStallTimeoutMs);
		int offset = 0;
		while (offset < length)
		{
			const int s = fd.load(std::memory_order_acquire);
			if (s < 0 || closing.load(std::memory_order_acquire))
				return false;
			if (std::chrono::steady_clock::now() >= deadline)
			{
				MC_LOG_ERROR("network", "X360 write stalled for %d bytes\n", length - offset);
				return false;
			}
			pollfd p{};
			p.fd = s;
			p.events = POLLOUT;
			const int ready = ::poll(&p, 1, kPollSliceMs);
			if (ready < 0)
			{
				if (transientError(errno))
					continue;
				return false;
			}
			if (ready == 0)
				continue;
			if ((p.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)
				return false;
			const int chunk = std::min(kWriteChunkBytes, length - offset);
			const int count = static_cast<int>(::send(s, buffer + offset, static_cast<size_t>(chunk), 0));
			if (count > 0)
			{
				sentBytes.fetch_add(static_cast<std::size_t>(count), std::memory_order_relaxed);
				offset += count;
				continue;
			}
			if (count == 0 || !transientError(errno))
				return false;
		}
		return true;
	}

	bool flush() override
	{
		return fd.load(std::memory_order_acquire) >= 0 && !closing.load(std::memory_order_acquire);
	}

	void setReadTimeout(int timeoutMs) override { readTimeoutMs.store(std::max(0, timeoutMs), std::memory_order_release); }
	void interruptRead() override { readInterrupted.store(true, std::memory_order_release); }
	void close() override { releaseSocket(); }

	std::string getRemoteSocketAddress() const override { return remoteAddress; }
	std::size_t getReceivedByteCount() const override { return receivedBytes.load(std::memory_order_relaxed); }
	std::size_t getSentByteCount() const override { return sentBytes.load(std::memory_order_relaxed); }

private:
	void releaseSocket()
	{
		closing.store(true, std::memory_order_release);
		readInterrupted.store(true, std::memory_order_release);
		const int s = fd.exchange(-1, std::memory_order_acq_rel);
		if (s >= 0)
		{
			::shutdown(s, 2);
			::close(s);
		}
	}

	std::atomic<int> fd{-1};
	std::atomic_bool closing{true};
	std::atomic_bool readInterrupted{false};
	std::atomic<int> readTimeoutMs{0};
	std::atomic<std::size_t> receivedBytes{0};
	std::atomic<std::size_t> sentBytes{0};
	std::string remoteAddress;
};

class SocketInputBuffer final : public std::streambuf
{
public:
	explicit SocketInputBuffer(Socket &value) : socket(value) { setg(buffer, buffer, buffer); }

protected:
	int_type underflow() override
	{
		if (gptr() < egptr())
			return traits_type::to_int_type(*gptr());
		int count = socket.read(buffer, sizeof(buffer));
		if (count <= 0)
			return traits_type::eof();
		setg(buffer, buffer, buffer + count);
		return traits_type::to_int_type(*gptr());
	}

private:
	Socket &socket;
	char buffer[512];
};

class SocketOutputBuffer final : public std::streambuf
{
public:
	explicit SocketOutputBuffer(Socket &value) : socket(value)
	{
		setp(buffer, buffer + sizeof(buffer));
	}
	~SocketOutputBuffer() override { sync(); }

protected:
	std::streamsize xsputn(const char *data, std::streamsize length) override
	{
		std::streamsize written = 0;
		while (written < length)
		{
			std::streamsize space = epptr() - pptr();
			if (space == 0)
			{
				if (!flushBuffer())
					return written;
				space = epptr() - pptr();
			}

			const std::streamsize remaining = length - written;
			const std::streamsize count = remaining < space ? remaining : space;
			std::memcpy(pptr(), data + written, static_cast<std::size_t>(count));
			pbump(static_cast<int>(count));
			written += count;
		}
		return written;
	}

	int_type overflow(int_type value) override
	{
		if (traits_type::eq_int_type(value, traits_type::eof()))
			return traits_type::not_eof(value);
		if (!flushBuffer())
			return traits_type::eof();
		*pptr() = traits_type::to_char_type(value);
		pbump(1);
		return value;
	}

	int sync() override
	{
		return flushBuffer() && socket.flush() ? 0 : -1;
	}

private:
	bool flushBuffer()
	{
		const std::streamsize count = pptr() - pbase();
		if (count > 0 && !socket.write(pbase(), static_cast<int>(count)))
			return false;
		pbump(-static_cast<int>(count));
		return true;
	}

	Socket &socket;
	char buffer[5120];
};

class SocketInputStream final : public std::istream
{
public:
	explicit SocketInputStream(Socket &socket) : std::istream(nullptr), buffer(socket)
	{
		rdbuf(&buffer);
	}
private:
	SocketInputBuffer buffer;
};

class SocketOutputStream final : public std::ostream
{
public:
	explicit SocketOutputStream(Socket &socket) : std::ostream(nullptr), buffer(socket)
	{
		rdbuf(&buffer);
	}
private:
	SocketOutputBuffer buffer;
};

class X360UdpSocket final : public UdpSocket
{
public:
	~X360UdpSocket() override { close(); }

	bool connect(const std::string &host, int port) override
	{
		close();
		addrinfo hints{};
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;
		addrinfo *result = nullptr;
		const std::string service = std::to_string(port);
		if (host.empty() || port < 1 || port > 65535 ||
		    getaddrinfo(host.c_str(), service.c_str(), &hints, &result) != 0 || result == nullptr)
			return false;
		const int s = ::socket(AF_INET, SOCK_DGRAM, 0);
		bool ok = s >= 0 && ::connect(s, result->ai_addr, result->ai_addrlen) == 0;
		freeaddrinfo(result);
		if (!ok)
		{
			if (s >= 0)
				::close(s);
			return false;
		}
		fd_.store(s, std::memory_order_release);
		return true;
	}

	int recvPacket(void *buffer, int maxLength) override
	{
		const int s = fd_.load(std::memory_order_acquire);
		if (buffer == nullptr || maxLength <= 0 || s < 0)
			return -1;
		const int timeoutMs = readTimeoutMs_.load(std::memory_order_acquire);
		pollfd p{};
		p.fd = s;
		p.events = POLLIN;
		const int ready = ::poll(&p, 1, timeoutMs > 0 ? timeoutMs : 50);
		if (ready == 0)
			return 0;
		if (ready < 0)
			return -1;
		const int r = static_cast<int>(::recv(s, buffer, static_cast<size_t>(maxLength), 0));
		return r > 0 ? r : (r == 0 ? 0 : -1);
	}

	bool sendPacket(const void *data, int length) override
	{
		const int s = fd_.load(std::memory_order_acquire);
		if (data == nullptr || length <= 0 || s < 0)
			return false;
		return ::send(s, data, static_cast<size_t>(length), 0) == length;
	}

	void setReadTimeout(int timeoutMs) override { readTimeoutMs_.store(timeoutMs > 0 ? timeoutMs : 0, std::memory_order_release); }

	void close() override
	{
		const int s = fd_.exchange(-1, std::memory_order_acq_rel);
		if (s >= 0)
			::close(s);
	}

private:
	std::atomic<int> fd_{-1};
	std::atomic<int> readTimeoutMs_{50};
};

}

std::unique_ptr<Socket> createSocket() { return std::make_unique<X360Socket>(); }
std::unique_ptr<UdpSocket> createUdpSocket() { return std::make_unique<X360UdpSocket>(); }
std::unique_ptr<std::istream> createInputStream(Socket &socket) { return std::make_unique<SocketInputStream>(socket); }
std::unique_ptr<std::ostream> createOutputStream(Socket &socket) { return std::make_unique<SocketOutputStream>(socket); }

bool readUrl(const std::string &, std::vector<unsigned char> &) { return false; }
int getResponseCode(const std::string &) { return -1; }
bool postUrl(const std::string &, const std::string &, const std::string &,
             std::vector<unsigned char> &) { return false; }

}

#endif // X360_PLATFORM
