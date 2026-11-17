/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_IMAGES_H
#define ENIGMA_MAGICBOX_IMAGES_H
#include <atomic>
#include <cstdint>
#include <functional>
#include <lib/base/message.h>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace MagicBox
{
struct Image
{
	std::string name, url, filename, sha256, notes;
	std::uint64_t bytes = 0;
	bool compatible = false;
};
bool trustedImageURL(const std::string &url);
std::vector<Image> parseImages(const std::string &catalog);
std::string fileSHA256(const std::string &path);
class ImageDownload : public sigc::trackable
{
  public:
	struct Result
	{
		bool passed = false;
		std::string path, error;
	};
	ImageDownload();
	~ImageDownload();
	bool start(Image image, const std::string &directory, std::function<void(Result)> completed);
	void cancel()
	{
		m_stop = true;
	}
	bool busy() const
	{
		return m_busy;
	}
	std::uint64_t downloaded() const
	{
		return m_downloaded;
	}

  private:
	eFixedMessagePump<int> m_pump;
	std::thread m_worker;
	std::atomic<bool> m_stop{false}, m_busy{false};
	std::atomic<unsigned> m_downloaded{0};
	std::mutex m_mutex;
	Result m_result;
	std::function<void(Result)> m_completed;
	void receive(const int &);
};
} // namespace MagicBox
#endif
