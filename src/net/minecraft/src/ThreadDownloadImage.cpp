#ifdef X360_PLATFORM
#include "x360/render/X360Perf.h"
#endif
#include "platform/Log.h"
#include "ThreadDownloadImage.h"

#include <fstream>
#include <atomic>
#include <iostream>
#include <mutex>
#include <sstream>

#include "ImageBuffer.h"
#include "ThreadDownloadImageData.h"
#include "java/JavaNetwork.h"
#include "java/BufferedImage.h"

ThreadDownloadImage::ThreadDownloadImage(ThreadDownloadImageData *threaddownloadimagedata, const std::string &s, ImageBuffer *imagebuffer)
	: location(s)
	, buffer(imagebuffer)
	, imageData(threaddownloadimagedata)
{
}

ThreadDownloadImage::~ThreadDownloadImage()
{
	if (worker.joinable())
		worker.join();
	delete buffer;
	buffer = nullptr;
}

void ThreadDownloadImage::start()
{
#ifdef WII_PLATFORM
	// The Wii backend currently exposes multiplayer TCP only. readUrl() returns
	// false immediately, so execute it inline instead of invoking std::thread,
	// which is an ENOSYS stub in devkitPPC.
	run();
#else
	worker = std::thread(&ThreadDownloadImage::run, this);
#endif
}

void ThreadDownloadImage::run()
{
#ifdef X360_PLATFORM
	// One download at a time: a lobby spawns a dozen players at once and the
	// console socket layer and PNG decoder are not built for a dozen threads.
	static std::mutex downloadMutex;
	static std::atomic<int> logged{0};
	std::lock_guard<std::mutex> downloadLock(downloadMutex);
	const bool logThis = logged.fetch_add(1) < 24;
	if (x360perf::flag("noskins"))
		return;
#endif
	try
	{
		std::vector<unsigned char> data;
		if (!JavaNetwork::readUrl(location, data))
		{
#ifdef X360_PLATFORM
			if (logThis)
				MC_LOG_INFO("skins", "download FAILED %s\n", location.c_str());
#endif
			return;
		}
#ifdef X360_PLATFORM
		if (logThis)
			MC_LOG_INFO("skins", "download ok %zu bytes %s\n", data.size(), location.c_str());
#endif
		std::string bytes(reinterpret_cast<const char *>(data.data()), data.size());
		std::istringstream input(bytes, std::ios::binary);
		BufferedImage *downloaded = new BufferedImage(BufferedImage::ImageIO_read(input));
		BufferedImage *parsed = buffer == nullptr ? downloaded : buffer->parseUserSkin(downloaded);
		if (parsed != downloaded)
			delete downloaded;

		// Publish the fully-built image atomically. If a retry ever replaces an
		// existing image, release the previous allocation instead of leaking it.
		BufferedImage *old = imageData->image.exchange(parsed);
		if (old != parsed)
			delete old;
	}
	catch (std::exception &exception)
	{
		MC_LOG_ERROR("game", "%s\n", exception.what());
	}
}
